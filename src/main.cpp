#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "config.h"
#include "service.h"
#include "gui.h"

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE, LPSTR lpCmdLine, int nCmdShow) {
    static char args[32][256];
    int argc = 0;
    char* p = GetCommandLineA();

    // Store the executable path as argv[0]
    {
        int i = 0;
        if (*p == '"') {
            p++;
            while (*p && *p != '"' && i < 255) args[argc][i++] = *p++;
            if (*p == '"') p++;
        } else {
            while (*p && *p != ' ' && i < 255) args[argc][i++] = *p++;
        }
        args[argc][i] = '\0';
        argc++;
    }

    while (*p && argc < 32) {
        while (*p == ' ') p++;
        if (!*p) break;
        if (*p == '"') {
            p++;
            int i = 0;
            while (*p && *p != '"' && i < 255) args[argc][i++] = *p++;
            args[argc][i] = '\0';
            if (*p == '"') p++;
        } else {
            int i = 0;
            while (*p && *p != ' ' && i < 255) args[argc][i++] = *p++;
            args[argc][i] = '\0';
        }
        argc++;
    }

    bool serviceMode = false, installService = false, uninstallService = false;
    bool startService = false, stopService = false, statusService = false;
    bool noDialog = false;
    for (int i = 0; i < argc; ++i) {
        if (strcmp(args[i], "--service") == 0) serviceMode = true;
        else if (strcmp(args[i], "OpcdaModbusService") == 0) serviceMode = true;
        else if (strcmp(args[i], "--install-service") == 0) installService = true;
        else if (strcmp(args[i], "--uninstall-service") == 0) uninstallService = true;
        else if (strcmp(args[i], "--start-service") == 0) startService = true;
        else if (strcmp(args[i], "--stop-service") == 0) stopService = true;
        else if (strcmp(args[i], "--status-service") == 0) statusService = true;
        else if (strcmp(args[i], "--no-dialog") == 0) noDialog = true;
    }
    SetNoDialog(noDialog);

    char* argvPtrs[32];
    for (int i = 0; i < argc; ++i) argvPtrs[i] = args[i];
    std::string configPath = GetConfigPath(argc, argvPtrs);

    if (installService) return InstallService(configPath) ? 0 : 1;
    if (uninstallService) return UninstallService() ? 0 : 1;
    if (startService) return StartServiceCmd() ? 0 : 1;
    if (stopService) return StopServiceCmd() ? 0 : 1;
    if (statusService) return StatusService() ? 0 : 1;

    // SCM dispatcher: when the Service Control Manager starts the service, this
    // blocks and ServiceMain runs. When started manually (or from the GUI), it
    // returns FALSE with error 1063 and we continue to the GUI.
    SERVICE_TABLE_ENTRYA table[] = {
        { "OpcdaModbusService", (LPSERVICE_MAIN_FUNCTIONA)ServiceMain },
        { NULL, NULL }
    };
    if (StartServiceCtrlDispatcherA(table)) return 0;

    if (serviceMode) {
        MessageBoxA(NULL,
            "The service was not started by the Service Control Manager.\n"
            "Use --install-service, --start-service or the GUI instead.",
            "opcda-to-modbus-rtu-XP-only", MB_OK | MB_ICONERROR);
        return 1;
    }

    // GUI mode: make sure a default INI exists next to the executable
    CreateDefaultConfig(configPath);

    GuiInit(hInst, configPath);
    return GuiCreateAndRun(hInst, nCmdShow);
}