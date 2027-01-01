// util.h - settings of the app and a few small helpers.
#pragma once
#include <windows.h>
#include <string>

std::wstring Fmt(const wchar_t *format, ...);           // printf into a string; use %ls for wide text
std::string  Narrow(const std::wstring &text);          // plain ASCII, everything else becomes '?'

std::wstring ReportPath();                              // what the monitors said about themselves
bool         SaveReport(const std::string &text);

struct Config
{
    int  x, y;                  // INT_MIN = not placed yet
    bool together;              // change all 971P monitors at once
    bool trayHintShown;
};

extern Config g_config;
void LoadConfig();
void SaveConfig();

bool AutostartOn();
bool SetAutostart(bool on);
void UpdateAutostart();         // the entry may still name the place where the app was before
