// system.h - the Windows that the app runs on: its language and its version, and what the app says about them.
#pragma once

bool RussianWindows();          // in any of the three places that the message names
void ShowRussianMessage();

bool TestedWindows();           // 64-bit Windows 11
bool AcceptUntestedWindows();   // asks; true = run anyway
