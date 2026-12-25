#include "service.h"
#include "config.h"
#include <stdio.h>
#include <tchar.h>

SERVICE_STATUS g_ServiceStatus;
SERVICE_STATUS_HANDLE g_StatusHandle;
bool g_ServiceRunning = false;
static std::string g_ConfigPath;

static void SetServiceStatus(DWORD state, DWORD exitCode, DWORD waitHint) {
    g_ServiceStatus.dwCurrentState = state;
    g_ServiceStatus.dwWin32ExitCode = exitCode;
    g_ServiceStatus.dwWaitHint = waitHint;
    if (state == SERVICE_START_PENDING || state == SERVICE_STOP_PENDING)
        g_ServiceStatus.dwControlsAccepted = 0;
    else
        g_ServiceStatus.dwControlsAccepted = SERVICE_ACCEPT_STOP | SERVICE_ACCEPT_SHUTDOWN;
    SetServiceStatus(g_StatusHandle, &g_ServiceStatus);
}

void ServiceCtrlHandler(DWORD ctrl) {
    switch (ctrl) {
        case SERVICE_CONTROL_STOP:
        case SERVICE_CONTROL_SHUTDOWN:
            SetServiceStatus(SERVICE_STOP_PENDING, 0, 5000);
            g_ServiceRunning = false;
            break;
        default:
            break;
    }
}

void ServiceMain(DWORD argc, LPTSTR* argv) {
    // ServiceMain entered
    g_StatusHandle = RegisterServiceCtrlHandlerA("OpcdaModbusService", (LPHANDLER_FUNCTION)ServiceCtrlHandler);
    if (!g_StatusHandle) {
        return;
    }

    memset(&g_ServiceStatus, 0, sizeof(g_ServiceStatus));
    g_ServiceStatus.dwServiceType = SERVICE_WIN32_OWN_PROCESS;
    g_ServiceStatus.dwServiceSpecificExitCode = 0;
    SetServiceStatus(SERVICE_START_PENDING, 0, 3000);

    // Parse config path from service args
    for (DWORD i = 1; i < argc; ++i) {
        if (_stricmp(argv[i], "--config") == 0 && i + 1 < argc) {
            g_ConfigPath = argv[i + 1];
            break;
        }
    }
    if (g_ConfigPath.empty()) {
        g_ConfigPath = GetConfigPath(0, NULL);
    }
    // Normalize config path relative to exe dir
    std::string exeDir = GetExeDir();
    g_ConfigPath = NormalizePath(g_ConfigPath, exeDir);

    AppConfig cfg;
    if (!cfg.load(g_ConfigPath)) {
        // Config not found - use defaults, but still run
    }

    g_ServiceRunning = true;
    SetServiceStatus(SERVICE_RUNNING, 0, 0);

    // Main service loop
    while (g_ServiceRunning) {
        Sleep(1000);
    }

    SetServiceStatus(SERVICE_STOPPED, 0, 0);
}

void InstallService(const std::string& configPath) {
    SC_HANDLE scm = OpenSCManagerA(NULL, NULL, SC_MANAGER_CREATE_SERVICE);
    if (!scm) {
        printf("OpenSCManager failed: %lu\n", GetLastError());
        return;
    }

    char path[MAX_PATH];
    GetModuleFileNameA(NULL, path, MAX_PATH);
    std::string binPath = std::string("\"") + path + "\" --config \"" + configPath + "\"";

    SC_HANDLE svc = CreateServiceA(scm, "OpcdaModbusService", "OPC DA to Modbus RTU",
        SERVICE_ALL_ACCESS, SERVICE_WIN32_OWN_PROCESS, SERVICE_AUTO_START,
        SERVICE_ERROR_NORMAL, binPath.c_str(), NULL, NULL, NULL, NULL, NULL);

    if (!svc) {
        printf("CreateService failed: %lu\n", GetLastError());
        CloseServiceHandle(scm);
        return;
    }

    printf("Service installed successfully.\n");
    CloseServiceHandle(svc);
    CloseServiceHandle(scm);
}

void UninstallService() {
    SC_HANDLE scm = OpenSCManagerA(NULL, NULL, SC_MANAGER_CONNECT);
    if (!scm) return;

    SC_HANDLE svc = OpenServiceA(scm, "OpcdaModbusService", SERVICE_STOP | DELETE);
    if (svc) {
        SERVICE_STATUS status;
        ControlService(svc, SERVICE_CONTROL_STOP, &status);
        Sleep(1000);
        DeleteService(svc);
        CloseServiceHandle(svc);
        printf("Service uninstalled.\n");
    } else {
        printf("Service not found: %lu\n", GetLastError());
    }
    CloseServiceHandle(scm);
}

void StartServiceCmd() {
    SC_HANDLE scm = OpenSCManagerA(NULL, NULL, SC_MANAGER_CONNECT);
    if (!scm) return;
    SC_HANDLE svc = OpenServiceA(scm, "OpcdaModbusService", SERVICE_START);
    if (svc) {
        if (StartServiceA(svc, 0, NULL)) {
            printf("Service started.\n");
        } else {
            printf("StartService failed: %lu\n", GetLastError());
        }
        CloseServiceHandle(svc);
    }
    CloseServiceHandle(scm);
}

void StopServiceCmd() {
    SC_HANDLE scm = OpenSCManagerA(NULL, NULL, SC_MANAGER_CONNECT);
    if (!scm) return;
    SC_HANDLE svc = OpenServiceA(scm, "OpcdaModbusService", SERVICE_STOP);
    if (svc) {
        SERVICE_STATUS status;
        if (ControlService(svc, SERVICE_CONTROL_STOP, &status)) {
            printf("Service stopped.\n");
        } else {
            printf("ControlService failed: %lu\n", GetLastError());
        }
        CloseServiceHandle(svc);
    }
    CloseServiceHandle(scm);
}

void StatusService() {
    SC_HANDLE scm = OpenSCManagerA(NULL, NULL, SC_MANAGER_CONNECT);
    if (!scm) return;
    SC_HANDLE svc = OpenServiceA(scm, "OpcdaModbusService", SERVICE_QUERY_STATUS);
    if (svc) {
        SERVICE_STATUS status;
        if (QueryServiceStatus(svc, &status)) {
            const char* states[] = {"", "STOPPED", "START_PENDING", "STOP_PENDING",
                                    "RUNNING", "CONTINUE_PENDING", "PAUSE_PENDING", "PAUSED"};
            printf("Service status: %s\n", states[status.dwCurrentState]);
        }
        CloseServiceHandle(svc);
    } else {
        printf("Service not installed.\n");
    }
    CloseServiceHandle(scm);
}