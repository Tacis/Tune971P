// report.h - everything the monitor can tell about itself, as text. It only asks; nothing is changed.
#pragma once
#include "ddc.h"

// Takes half a minute. Stops early and returns what it has when *stop becomes true.
std::wstring Interview(const Display &display, const volatile LONG *stop);
std::wstring InterviewTitle();
std::wstring NoMonitors();
