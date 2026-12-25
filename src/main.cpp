#include <windows.h>
#include <stdio.h>
#include "config.h"
#include "service.h"

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CLOSE:
            DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            RECT rc;
            GetClientRect(hwnd, &rc);
            HBRUSH br = CreateSolidBrush(RGB(240, 240, 240));
            FillRect(hdc, &rc, br);
            DeleteObject(br);
            SetBkMode(hdc, TRANSPARENT);
            DrawTextA(hdc, "opcda-to-modbus-rtu-XP-only", -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            EndPaint(hwnd, &ps);
            return 0;
        }
    }
    return DefWindowProcA(hwnd, msg, wParam, lParam);
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE, LPSTR lpCmdLine, int nCmdShow) {
    // Try SCM dispatcher FIRST, before any arg parsing
    {
        SERVICE_TABLE_ENTRYA table[] = {
            { "OpcdaModbusService", (LPSERVICE_MAIN_FUNCTIONA)ServiceMain },
            { NULL, NULL }
        };
        if (StartServiceCtrlDispatcherA(table)) {
            return 0;
        }
        // If not started by SCM (error 1063), fall through to command-line/GUI mode
    }

    static char args[32][256];
    int argc = 0;
    char* p = GetCommandLineA();
    if (*p == '"') { p++; while (*p && *p != '"') p++; if (*p) p++; }
    else { while (*p && *p != ' ') p++; }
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
    for (int i = 0; i < argc; ++i) {
        if (strcmp(args[i], "--service") == 0) serviceMode = true;
        else if (strcmp(args[i], "OpcdaModbusService") == 0) serviceMode = true;
        else if (strcmp(args[i], "--install-service") == 0) installService = true;
        else if (strcmp(args[i], "--uninstall-service") == 0) uninstallService = true;
        else if (strcmp(args[i], "--start-service") == 0) startService = true;
        else if (strcmp(args[i], "--stop-service") == 0) stopService = true;
        else if (strcmp(args[i], "--status-service") == 0) statusService = true;
    }

    std::string configPath = GetConfigPath(argc, NULL);

    if (installService) { InstallService(configPath); return 0; }
    if (uninstallService) { UninstallService(); return 0; }
    if (startService) { StartServiceCmd(); return 0; }
    if (stopService) { StopServiceCmd(); return 0; }
    if (statusService) { StatusService(); return 0; }

    // Always try SCM dispatcher first
    {
        FILE* f = fopen("C:\\scm_debug.log", "w");
        SERVICE_TABLE_ENTRYA table[] = {
            { "OpcdaModbusService", (LPSERVICE_MAIN_FUNCTIONA)ServiceMain },
            { NULL, NULL }
        };
        BOOL r = StartServiceCtrlDispatcherA(table);
        DWORD err = GetLastError();
        if (f) { fprintf(f, "StartServiceCtrlDispatcher returned %d, err=%lu\n", r, err); fflush(f); fclose(f); }
        if (r) return 0;
    }

    // GUI mode - create default config if missing
    {
        std::string cfgPath = GetConfigPath(argc, NULL);
        CreateDefaultConfig(cfgPath);
        FILE* cfgLog = fopen("C:\\config_create.log", "w");
        if (cfgLog) { fprintf(cfgLog, "Default config created at %s\n", cfgPath.c_str()); fclose(cfgLog); }
    }

    // GUI mode
    WNDCLASSA wc;
    memset(&wc, 0, sizeof(wc));
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.lpszClassName = "OpcModbusXP";
    wc.hCursor = LoadCursorA(NULL, IDC_ARROW);

    if (!RegisterClassA(&wc)) {
        MessageBoxA(NULL, "RegisterClassA failed", "Error", MB_OK);
        return 1;
    }

    HWND hwnd = CreateWindowA("OpcModbusXP", "opcda-to-modbus-rtu-XP-only",
        WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 640, 480,
        NULL, NULL, hInst, NULL);

    if (!hwnd) {
        MessageBoxA(NULL, "CreateWindowA failed", "Error", MB_OK);
        return 1;
    }

    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    MSG msg;
    while (GetMessage(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }
    return (int)msg.wParam;
}