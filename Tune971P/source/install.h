// install.h - the app lives in C:\Program Files\Tune971P. Started from anywhere else, it first offers to install
// itself there. That takes administrator rights once; afterwards the app runs without them. With Cancel it just runs.
#pragma once
#include <windows.h>

bool  IsInstalled();                                // this is the copy in Program Files
bool  InstallAndRestart(const wchar_t *arguments);  // asks, installs, and starts the installed copy; false = run from here
DWORD InstallNow();                                 // the part for the administrator; returns a Windows error code
void  CloseRunningCopies();                         // they save their settings and end
