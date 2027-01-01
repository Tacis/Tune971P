// ddc.h - the displays of this PC and the language they are spoken to (DDC/CI). Windows itself carries the messages
// over the video cable, so no driver is needed.
#pragma once
#include <windows.h>
#include <string>
#include <vector>

struct Display
{
    HANDLE handle;                      // of the "physical monitor", NULL if Windows gives none
    std::wstring adapter;               // "\\.\DISPLAY1"
    std::wstring id, instance;          // "SAM0248" and which one of them
    RECT place;                         // on the desktop
    std::vector<BYTE> edid;             // how the monitor describes itself, may be empty

    bool Is971P() const;
    bool Analog() const;                // connected over VGA
};

std::vector<Display> FindDisplays();
void CloseDisplays(std::vector<Display> &displays);

enum Answer { Answered, UnknownCode, NoAnswer };
Answer ReadCode(HANDLE monitor, BYTE code, int &value, int &maximum, DWORD *error = NULL);
bool   WriteCode(HANDLE monitor, BYTE code, int value);
void   SaveSettings(HANDLE monitor);    // the monitor keeps its settings when it loses its power

// Everything the monitor can tell about itself, as text. Takes half a minute; nothing is changed.
// Stops early and returns what it has when *stop becomes true.
std::string Interview(const Display &display, const volatile LONG *stop);
