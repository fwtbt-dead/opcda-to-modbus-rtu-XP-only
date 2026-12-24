#include <windows.h>
#include "register_map.h"
#include "modbus_slave.h"
#include "opc_client.h"
#include "csv_parser.h"

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE, LPSTR, int nCmdShow) {
    // Minimal: create a window (placeholder)
    WNDCLASSA wc; memset(&wc,0,sizeof(wc));
    wc.lpfnWndProc = DefWindowProcA;
    wc.hInstance = hInst;
    wc.lpszClassName = "OpcModbusXP";
    RegisterClassA(&wc);
    HWND hwnd = CreateWindowA("OpcModbusXP", "opcda-to-modbus-rtu-XP-only", WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, 640, 480, NULL, NULL, hInst, NULL);
    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);
    MSG msg;
    while (GetMessage(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }
    return 0;
}