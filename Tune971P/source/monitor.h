// monitor.h - all 971P monitors of this PC. A thread of its own does the talking, because one question takes about
// 60 ms and a reset two seconds. The window only looks at the copy that Data() returns.
#pragma once
#include "ddc.h"
#include "text.h"
#include <windows.h>
#include <string>
#include <vector>

// What can be set, in the order in which it is read: first what the upper part of the window needs.
enum Control { Brightness, Contrast, Mode, FastResponse, MagicColor, Tone, Red, Green, Blue, Sharpness, Gamma, StandButton,
               ControlCount };

enum { ModeText = 1, ModeInternet, ModeGame, ModeSport, ModeMovie, ModeCustom, ModeDynamic = 0xF0 };    // MagicBright

struct Setting
{
    bool known;                         // the monitor has it, and has told its value
    int  value, maximum;
};

struct MonitorData
{
    std::wstring key;                   // the same after a restart
    TextId name;                        // "Left monitor", or "Monitor %d"
    int number;
    std::wstring id;                    // "SAM0248"
    bool analog;                        // VGA; otherwise DVI
    RECT place;                         // on the desktop
    bool answering;
    Setting setting[ControlCount];

    bool Second() const { return setting[FastResponse].known; }     // the second revision, see Dynamic
};

enum { Attempts = 3 };                  // so often it looks again by itself when a monitor is not there or does not answer

struct Snapshot
{
    bool looking;                       // a monitor has been found, but not asked yet; or the search goes on
    int  attempt;                       // it looks again by itself for the 1st, 2nd ... time; 0 = the first look
    bool busy;                          // something is being read or written
    bool saved;                         // the last change is stored in the monitor
    int  refused;                       // Control that the monitor did not change, or -1
    bool interviewing;
    std::vector<MonitorData> monitors;
};

class Monitors
{
public:
    Monitors();
    ~Monitors();

    // Posts message to the window: wParam 0 = something changed, 1 = the interview is ready
    bool Start(HWND window, UINT message);
    bool Stop();                        // false when a call into Windows hangs

    Snapshot Data() const;
    // which: a bit for each monitor, 1 = the first one in Data(), 2 = the second one ...
    void Set(unsigned which, Control control, int value);
    void Reset(unsigned which);         // factory settings
    void AutoAdjust(unsigned which);    // VGA only
    void Refresh();                     // read everything again; somebody may have used the button on the stand
    void LookAgain(int milliseconds);   // the displays have changed; wait until Windows has settled
    void Interview();                   // see report.h; the text goes to ReportPath()

private:
    struct Private;
    Private *p;
    Monitors(const Monitors &);
    void operator=(const Monitors &);
};
