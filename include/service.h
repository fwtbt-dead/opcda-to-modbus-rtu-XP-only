#ifndef SERVICE_H
#define SERVICE_H

#include <windows.h>
#include <string>

void ServiceMain(DWORD argc, LPTSTR* argv);
void ServiceCtrlHandler(DWORD ctrl);

bool InstallService(const std::string& configPath, bool notify = true);
bool UninstallService();
bool StartServiceCmd();
bool StopServiceCmd();
bool StatusService();

// Query the service state without any UI/logging side effects.
bool GetServiceStateText(std::string& text);
void SetNoDialog(bool noDialog);

extern SERVICE_STATUS g_ServiceStatus;
extern SERVICE_STATUS_HANDLE g_StatusHandle;
extern bool g_ServiceRunning;

#endif