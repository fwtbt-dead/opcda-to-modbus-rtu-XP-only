#ifndef GUI_H
#define GUI_H

#include <windows.h>
#include <string>

void GuiInit(HINSTANCE hInst, const std::string& configPath);
int GuiMessageLoop();
HWND GuiGetMainHwnd();
int GuiCreateAndRun(HINSTANCE hInst, int nCmdShow);

#endif