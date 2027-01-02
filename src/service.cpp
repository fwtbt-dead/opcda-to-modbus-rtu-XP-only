#include "service.h"
#include "config.h"
#include <stdio.h>
#include <tchar.h>

static const char* kServiceName = "OpcdaModbusService";

SERVICE_STATUS g_ServiceStatus;
SERVICE_STATUS_HANDLE g_StatusHandle;
bool g_ServiceRunning = false;
static std::string g_ConfigPath;

static std::string Itos(DWORD n) {
    char buf[32];
    sprintf(buf, "%lu", n);
    return buf;
}

static std::string ExeLogPath() {
    return GetExeDir() + "\\opcda_modbus.log";
}

static void LogLine(const std::string& msg) {
    SYSTEMTIME st;
    GetLocalTime(&st);
    char ts[32];
    sprintf(ts, "%04u-%02u-%02u %02u:%02u:%02u",
            st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    std::string line = std::string("[") + ts + "] " + msg + "\n";
    FILE* f = fopen(ExeLogPath().c_str(), "a");
    if (!f) f = fopen("opcda_modbus.log", "a");
    if (f) {
        fwrite(line.data(), 1, line.size(), f);
        fclose(f);
    }
}

static bool ConsoleAttached() {
    HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
    if (h == NULL || h == INVALID_HANDLE_VALUE) return false;
    if (GetFileType(h) == FILE_TYPE_UNKNOWN) {
        DWORD err = GetLastError();
        if (err != ERROR_SUCCESS) return false;
    }
    return true;
}

static bool g_noDialog = false;

static void Report(const std::string& msg, bool error) {
    LogLine(msg);
    if (g_noDialog) return;
    if (ConsoleAttached()) {
        printf("%s\n", msg.c_str());
        fflush(stdout);
    } else {
        MessageBoxA(NULL, msg.c_str(), "opcda-to-modbus-rtu-XP-only",
            error ? MB_OK | MB_ICONERROR : MB_OK | MB_ICONINFORMATION);
    }
}

static std::string WinErrorText(DWORD err) {
    char* msg = NULL;
    DWORD n = FormatMessageA(FORMAT_MESSAGE_ALLOCATE_BUFFER |
                            FORMAT_MESSAGE_FROM_SYSTEM |
                            FORMAT_MESSAGE_IGNORE_INSERTS,
                            NULL, err, 0, (char*)&msg, 0, NULL);
    std::string result;
    if (n > 0 && msg != NULL) {
        result.assign(msg, n);
        while (!result.empty() &&
               (result[result.size() - 1] == '\n' ||
                result[result.size() - 1] == '\r' ||
                result[result.size() - 1] == ' '))
            result.erase(result.size() - 1);
    } else {
        char buf[64];
        sprintf(buf, "error %lu", err);
        result = buf;
    }
    if (msg) LocalFree(msg);
    return result;
}

static void SetSvcStatus(DWORD state, DWORD exitCode, DWORD waitHint) {
    g_ServiceStatus.dwCurrentState = state;
    g_ServiceStatus.dwWin32ExitCode = exitCode;
    g_ServiceStatus.dwWaitHint = waitHint;
    if (state == SERVICE_START_PENDING || state == SERVICE_STOP_PENDING)
        g_ServiceStatus.dwControlsAccepted = 0;
    else
        g_ServiceStatus.dwControlsAccepted = SERVICE_ACCEPT_STOP | SERVICE_ACCEPT_SHUTDOWN;
    if (g_StatusHandle) ::SetServiceStatus(g_StatusHandle, &g_ServiceStatus);
}

static std::string StateText(DWORD state) {
    switch (state) {
        case SERVICE_STOPPED: return "STOPPED";
        case SERVICE_START_PENDING: return "START_PENDING";
        case SERVICE_STOP_PENDING: return "STOP_PENDING";
        case SERVICE_RUNNING: return "RUNNING";
        case SERVICE_CONTINUE_PENDING: return "CONTINUE_PENDING";
        case SERVICE_PAUSE_PENDING: return "PAUSE_PENDING";
        case SERVICE_PAUSED: return "PAUSED";
        default: return "UNKNOWN";
    }
}

void ServiceCtrlHandler(DWORD ctrl) {
    switch (ctrl) {
        case SERVICE_CONTROL_STOP:
        case SERVICE_CONTROL_SHUTDOWN:
            SetSvcStatus(SERVICE_STOP_PENDING, 0, 5000);
            g_ServiceRunning = false;
            break;
        default:
            break;
    }
}

static bool ParseCmdline(const char* cmdline, char out[][256], int& argc) {
    argc = 0;
    const char* p = cmdline;
    if (!p) return false;
    while (*p == ' ') p++;
    if (*p == '"') {
        p++;
        int i = 0;
        while (*p && *p != '"' && i < 255) out[argc][i++] = *p++;
        out[argc][i] = '\0';
        if (*p == '"') p++;
    } else {
        int i = 0;
        while (*p && *p != ' ' && i < 255) out[argc][i++] = *p++;
        out[argc][i] = '\0';
    }
    argc++;
    while (*p && argc < 32) {
        while (*p == ' ') p++;
        if (!*p) break;
        if (*p == '"') {
            p++;
            int i = 0;
            while (*p && *p != '"' && i < 255) out[argc][i++] = *p++;
            out[argc][i] = '\0';
            if (*p == '"') p++;
        } else {
            int i = 0;
            while (*p && *p != ' ' && i < 255) out[argc][i++] = *p++;
            out[argc][i] = '\0';
        }
        argc++;
    }
    return true;
}

static bool FindConfigArg(const char* cmdline, std::string& out) {
    char args[32][256];
    int argc = 0;
    if (!ParseCmdline(cmdline, args, argc)) return false;
    for (int i = 0; i < argc; ++i) {
        if (_stricmp(args[i], "--config") == 0 && i + 1 < argc) {
            out = args[i + 1];
            return true;
        }
    }
    return false;
}

void ServiceMain(DWORD argc, LPTSTR* argv) {
    (void)argc;
    (void)argv;
    g_StatusHandle = RegisterServiceCtrlHandlerA(kServiceName, (LPHANDLER_FUNCTION)ServiceCtrlHandler);
    if (!g_StatusHandle) return;

    memset(&g_ServiceStatus, 0, sizeof(g_ServiceStatus));
    g_ServiceStatus.dwServiceType = SERVICE_WIN32_OWN_PROCESS;
    g_ServiceStatus.dwServiceSpecificExitCode = 0;
    SetSvcStatus(SERVICE_START_PENDING, 0, 3000);

    // The SCM may not forward the service command-line arguments to the main
    // function, so read them from the process command line instead.
    std::string cfgFromCmd;
    if (FindConfigArg(GetCommandLineA(), cfgFromCmd))
        g_ConfigPath = cfgFromCmd;
    if (g_ConfigPath.empty()) g_ConfigPath = GetConfigPath(0, NULL);
    g_ConfigPath = NormalizePath(g_ConfigPath, GetExeDir());

    AppConfig cfg;
    if (!cfg.load(g_ConfigPath)) {
        LogLine("Service: config not found, using defaults: " + g_ConfigPath);
    } else {
        LogLine("Service: config loaded: " + g_ConfigPath);
    }

    g_ServiceRunning = true;
    SetSvcStatus(SERVICE_RUNNING, 0, 0);
    LogLine("Service: running (pid " + Itos(GetCurrentProcessId()) + ")");

    while (g_ServiceRunning) Sleep(1000);

    SetSvcStatus(SERVICE_STOPPED, 0, 0);
    LogLine("Service: stopped");
}

bool InstallService(const std::string& configPath, bool notify) {
    SC_HANDLE scm = OpenSCManagerA(NULL, NULL, SC_MANAGER_CREATE_SERVICE);
    if (!scm) {
        if (notify) Report("OpenSCManager failed: " + WinErrorText(GetLastError()), true);
        return false;
    }

    char path[MAX_PATH];
    GetModuleFileNameA(NULL, path, MAX_PATH);

    SC_HANDLE existing = OpenServiceA(scm, kServiceName, SERVICE_QUERY_STATUS);
    if (existing) {
        CloseServiceHandle(existing);
        CloseServiceHandle(scm);
        if (notify) Report("Service is already installed.", false);
        return true;
    }

    std::string binPath = std::string("\"") + path + "\" --config \"" + configPath + "\"";

    SC_HANDLE svc = CreateServiceA(scm, kServiceName, "OPC DA to Modbus RTU",
        SERVICE_ALL_ACCESS, SERVICE_WIN32_OWN_PROCESS, SERVICE_AUTO_START,
        SERVICE_ERROR_NORMAL, binPath.c_str(), NULL, NULL, NULL, NULL, NULL);

    if (!svc) {
        DWORD err = GetLastError();
        SetLastError(err);
        if (notify) Report("CreateService failed: " + WinErrorText(err), true);
        CloseServiceHandle(scm);
        return false;
    }

    CloseServiceHandle(svc);
    CloseServiceHandle(scm);
    if (notify) Report("Service installed successfully.", false);
    return true;
}

bool UninstallService() {
    SC_HANDLE scm = OpenSCManagerA(NULL, NULL, SC_MANAGER_CONNECT);
    if (!scm) {
        Report("OpenSCManager failed: " + WinErrorText(GetLastError()), true);
        return false;
    }

    SC_HANDLE svc = OpenServiceA(scm, kServiceName, SERVICE_STOP | DELETE);
    if (!svc) {
        Report("Service not installed (or no permissions): " + WinErrorText(GetLastError()), true);
        CloseServiceHandle(scm);
        return false;
    }

    SERVICE_STATUS status;
    if (!ControlService(svc, SERVICE_CONTROL_STOP, &status)) {
        DWORD err = GetLastError();
        if (err != ERROR_SERVICE_CANNOT_ACCEPT_CTRL && err != ERROR_SERVICE_NOT_ACTIVE) {
            Report("Failed to stop service: " + WinErrorText(err), true);
            CloseServiceHandle(svc);
            CloseServiceHandle(scm);
            return false;
        }
    }

    for (int i = 0; i < 50; ++i) {
        if (QueryServiceStatus(svc, &status) && status.dwCurrentState == SERVICE_STOPPED) break;
        Sleep(200);
    }

    if (!DeleteService(svc)) {
        Report("DeleteService failed: " + WinErrorText(GetLastError()), true);
        CloseServiceHandle(svc);
        CloseServiceHandle(scm);
        return false;
    }

    CloseServiceHandle(svc);
    CloseServiceHandle(scm);
    Report("Service uninstalled.", false);
    return true;
}

bool StartServiceCmd() {
    SC_HANDLE scm = OpenSCManagerA(NULL, NULL, SC_MANAGER_CONNECT);
    if (!scm) {
        Report("OpenSCManager failed: " + WinErrorText(GetLastError()), true);
        return false;
    }
    SC_HANDLE svc = OpenServiceA(scm, kServiceName, SERVICE_START);
    if (!svc) {
        Report("Service not installed (or no permissions): " + WinErrorText(GetLastError()), true);
        CloseServiceHandle(scm);
        return false;
    }
    if (StartServiceA(svc, 0, NULL)) {
        CloseServiceHandle(svc);
        CloseServiceHandle(scm);
        Report("Service start request sent.", false);
        return true;
    }
    DWORD err = GetLastError();
    CloseServiceHandle(svc);
    CloseServiceHandle(scm);
    if (err == ERROR_SERVICE_ALREADY_RUNNING) {
        Report("Service is already running.", false);
        return true;
    }
    Report("StartService failed: " + WinErrorText(err), true);
    return false;
}

bool StopServiceCmd() {
    SC_HANDLE scm = OpenSCManagerA(NULL, NULL, SC_MANAGER_CONNECT);
    if (!scm) {
        Report("OpenSCManager failed: " + WinErrorText(GetLastError()), true);
        return false;
    }
    SC_HANDLE svc = OpenServiceA(scm, kServiceName, SERVICE_STOP);
    if (!svc) {
        Report("Service not installed (or no permissions): " + WinErrorText(GetLastError()), true);
        CloseServiceHandle(scm);
        return false;
    }
    SERVICE_STATUS status;
    if (ControlService(svc, SERVICE_CONTROL_STOP, &status)) {
        CloseServiceHandle(svc);
        CloseServiceHandle(scm);
        Report("Service stop request sent.", false);
        return true;
    }
    DWORD err = GetLastError();
    CloseServiceHandle(svc);
    CloseServiceHandle(scm);
    if (err == ERROR_SERVICE_NOT_ACTIVE) {
        Report("Service is already stopped.", false);
        return true;
    }
    Report("ControlService failed: " + WinErrorText(err), true);
    return false;
}

bool StatusService() {
    std::string text;
    if (!GetServiceStateText(text)) {
        Report("Service not installed.", false);
        return false;
    }
    Report("Service status: " + text, false);
    return true;
}

void SetNoDialog(bool noDialog) {
    g_noDialog = noDialog;
}

bool GetServiceStateText(std::string& text) {
    text.clear();
    SC_HANDLE scm = OpenSCManagerA(NULL, NULL, SC_MANAGER_CONNECT);
    if (!scm) return false;
    SC_HANDLE svc = OpenServiceA(scm, kServiceName, SERVICE_QUERY_STATUS);
    if (!svc) {
        CloseServiceHandle(scm);
        return false;
    }
    SERVICE_STATUS st;
    bool ok = QueryServiceStatus(svc, &st) != 0;
    if (ok) text = StateText(st.dwCurrentState);
    CloseServiceHandle(svc);
    CloseServiceHandle(scm);
    return ok;
}