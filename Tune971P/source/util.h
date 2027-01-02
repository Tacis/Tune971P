// util.h - settings of the app and a few small helpers.
#pragma once
#include <windows.h>
#include <string>

std::wstring Fmt(const wchar_t *format, ...);           // printf into a string; use %ls for wide text
std::string  Narrow(const std::wstring &text);          // plain ASCII, everything else becomes '?'

std::wstring ReportPath();                              // what the monitors said about themselves
bool         SaveReport(const std::wstring &text);

struct Config
{
    int  x, y;                  // INT_MIN = not placed yet
    bool together;              // change all 971P monitors at once
    bool trayHintShown;
    int  language;              // as in text.h; -1 = the user has not switched it, so it goes by Windows
    bool untestedWindows;       // the user wants to run the app on a Windows that it was not tested on
};

extern Config g_config;
void LoadConfig();
void SaveConfig();

bool AutostartOn();
bool SetAutostart(bool on);
void UpdateAutostart();         // the entry may still name the place where the app was before
