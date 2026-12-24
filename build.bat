@echo off
setlocal
set CXX=i686-w64-mingw32-g++
%CXX% -std=c++98 -O2 -Wall -Wextra -DWINVER=0x0501 -D_WIN32_WINNT=0x0501 -D_WIN32_IE=0x0600 ^
  -Iinclude src\*.cpp -o opcda_modbus.exe ^
  -mwindows -Wl,--subsystem,windows,5.00 -static-libgcc -static-libstdc++ ^
  -lole32 -loleaut32 -luuid -lcomctl32 -lcomdlg32
if %ERRORLEVEL% neq 0 exit /b %ERRORLEVEL%
echo Build OK