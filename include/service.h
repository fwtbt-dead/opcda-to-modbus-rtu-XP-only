#ifndef SERVICE_H
#define SERVICE_H

#include <windows.h>
#include <string>

void ServiceMain(DWORD argc, LPTSTR* argv);
void ServiceCtrlHandler(DWORD ctrl);
void InstallService(const std::string& configPath);
void UninstallService();
void StartServiceCmd();
void StopServiceCmd();
void StatusService();

extern SERVICE_STATUS g_ServiceStatus;
extern SERVICE_STATUS_HANDLE g_StatusHandle;
extern bool g_ServiceRunning;

#endif