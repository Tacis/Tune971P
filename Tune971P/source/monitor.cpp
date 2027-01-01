#include "monitor.h"
#include "resource.h"
#include "util.h"
#include <process.h>
#include <algorithm>

// The numbers of the settings in DDC/CI. The numbers from DC upwards are Samsung's own, the others belong to the standard.
static const BYTE Codes[ControlCount] = { 0x10, 0x12, 0xDC, 0xF3, 0xF0, 0xE0, 0x16, 0x18, 0x1A, 0x87, 0xF2, 0xE8 };
static const BYTE CodeReset = 0x04, CodeAutoAdjust = 0x1E;

static const DWORD Settle = 350;        // the monitor needs a moment before it tells the new values
static const DWORD SaveAfter = 2000;    // nothing changed for so long: store it in the monitor
static const DWORD LookAfter = 2000;    // before the first new attempt to find a monitor; before the next ones longer
static const int   None = -1;
static const unsigned Everything = (1u << ControlCount) - 1;     // bits of all settings

static bool IsSlider(int c)
{
    return c == Brightness || c == Contrast || c == Red || c == Green || c == Blue || c == Sharpness;
}

struct Lock
{
    CRITICAL_SECTION &section;
    Lock(CRITICAL_SECTION &s) : section(s) { EnterCriticalSection(&section); }
    ~Lock() { LeaveCriticalSection(&section); }
};

struct Monitors::Private
{
    // shared between the window and the thread, guarded by lock
    mutable CRITICAL_SECTION lock;
    Snapshot now;
    struct Work
    {
        int  wanted[ControlCount];      // to be written, or None
        int  expected[ControlCount];    // written, and not yet read back; or None
        unsigned unread;                // bit per Control: to be read
        bool reset, autoAdjust, unsaved;
        Work() : unread(0), reset(false), autoAdjust(false), unsaved(false)
        {
            std::fill(wanted, wanted + ControlCount, None);
            std::fill(expected, expected + ControlCount, None);
        }
    };
    std::vector<Work> work;             // one for each monitor
    bool interview;
    ULONGLONG lookAt;                   // when to look for monitors, 0 = never
    ULONGLONG quietSince;               // the last change

    // only for the thread
    std::vector<Display> displays;      // the 971P ones, same order as now.monitors

    volatile LONG stop;
    HANDLE wake, thread;
    HWND window;
    UINT message;

    enum What { Nothing, LookAround, WriteOne, ResetOne, AdjustOne, Ask, ReadOne, SaveOne };
    struct Job
    {
        What what;
        int  monitor, control, value;
        Job() : what(Nothing), monitor(0), control(0), value(0) {}
    };

    void Tell(WPARAM what) { PostMessageW(window, message, what, 0); }
    bool Missing() const;               // Windows shows no 971P, or one of them gives no answer
    DWORD Next(Job &job);
    void Run();
    void Look();
    void Write(int m, int c, int value);
    void Read(int m, int c);
    void DoInterview();
    static unsigned __stdcall Entry(void *self)
    {
        ((Private *)self)->Run();
        return 0;
    }
};

Monitors::Monitors() : p(new Private())
{
    InitializeCriticalSection(&p->lock);
    p->now.looking = true;
    p->now.busy = p->now.saved = p->now.interviewing = false;
    p->now.refused = None;
    p->now.attempt = 0;
    p->interview = false;
    p->lookAt = p->quietSince = 0;
    p->stop = 0;
    p->wake = CreateEventW(NULL, FALSE, FALSE, NULL);
    p->thread = NULL;
    p->window = NULL;
    p->message = 0;
}

Monitors::~Monitors()
{
    Stop();
    CloseHandle(p->wake);
    DeleteCriticalSection(&p->lock);
    delete p;
}

bool Monitors::Start(HWND window, UINT message)
{
    p->window = window;
    p->message = message;
    p->lookAt = 1;
    p->thread = (HANDLE)_beginthreadex(NULL, 0, Private::Entry, p, 0, NULL);
    return p->thread != NULL;
}

bool Monitors::Stop()
{
    if (!p->thread)
        return true;
    InterlockedExchange(&p->stop, 1);
    SetEvent(p->wake);
    if (WaitForSingleObject(p->thread, 5000) != WAIT_OBJECT_0)
        return false;
    CloseHandle(p->thread);
    p->thread = NULL;
    return true;
}

Snapshot Monitors::Data() const
{
    Lock hold(p->lock);
    return p->now;
}

void Monitors::Set(unsigned which, Control c, int value)
{
    {
        Lock hold(p->lock);
        for (int m = 0; m < (int)p->work.size(); m++) {
            Setting &s = p->now.monitors[m].setting[c];
            if (!(which >> m & 1) || !s.known)
                continue;
            s.value = std::min(value, IsSlider(c) ? s.maximum : value);
            p->work[m].wanted[c] = s.value;     // replaces an older wish that was not sent yet
            p->now.busy = true;
        }
        p->now.saved = false;
        p->now.refused = None;
        p->quietSince = GetTickCount64();
    }
    SetEvent(p->wake);
}

void Monitors::Reset(unsigned which)
{
    {
        Lock hold(p->lock);
        for (int m = 0; m < (int)p->work.size(); m++)
            if (which >> m & 1)
                p->work[m].reset = p->now.busy = true;
        p->now.refused = None;
    }
    SetEvent(p->wake);
}

void Monitors::AutoAdjust(unsigned which)
{
    {
        Lock hold(p->lock);
        for (int m = 0; m < (int)p->work.size(); m++)
            if ((which >> m & 1) && p->now.monitors[m].analog)
                p->work[m].autoAdjust = p->now.busy = true;
    }
    SetEvent(p->wake);
}

void Monitors::Refresh()
{
    {
        Lock hold(p->lock);
        for (size_t m = 0; m < p->work.size(); m++)
            p->work[m].unread = Everything;
        p->now.saved = false;
        p->now.busy = !p->work.empty();
    }
    SetEvent(p->wake);
}

void Monitors::LookAgain(int milliseconds)
{
    {
        Lock hold(p->lock);
        p->lookAt = GetTickCount64() + milliseconds;
        p->now.attempt = 0;
        p->now.looking = p->Missing();
    }
    SetEvent(p->wake);
}

void Monitors::Interview()
{
    {
        Lock hold(p->lock);
        p->interview = p->now.interviewing = true;
    }
    SetEvent(p->wake);
}

// ---------------------------------------------------------------------------------------------
// The thread

static bool FurtherLeft(const Display &a, const Display &b)
{
    return a.place.left != b.place.left ? a.place.left < b.place.left : a.place.top < b.place.top;
}

// Two equal monitors are easier to tell apart by where they stand than by a number.
static std::wstring PlaceName(const std::vector<Display> &d, size_t i)
{
    if (d.size() == 1)
        return L"Monitor";
    bool row = true, column = true;
    for (size_t k = 1; k < d.size(); k++) {
        row = row && d[k].place.left >= d[k - 1].place.right;
        column = column && d[k].place.left < d[0].place.right && d[0].place.left < d[k].place.right
            && d[k].place.top != d[0].place.top;
    }
    if (row && d.size() == 2)
        return i ? L"Right monitor" : L"Left monitor";
    if (row && d.size() == 3)
        return i == 0 ? L"Left monitor" : i == 1 ? L"Middle monitor" : L"Right monitor";
    if (column && d.size() == 2)
        return d[i].place.top < d[1 - i].place.top ? L"Upper monitor" : L"Lower monitor";
    return Fmt(L"Monitor %d", (int)i + 1);
}

void Monitors::Private::Look()
{
    CloseDisplays(displays);
    std::vector<Display> all = FindDisplays(), others;
    for (size_t i = 0; i < all.size(); i++)
        (all[i].Is971P() ? displays : others).push_back(all[i]);
    CloseDisplays(others);
    std::stable_sort(displays.begin(), displays.end(), FurtherLeft);

    Lock hold(lock);
    std::vector<MonitorData> before;
    std::vector<Work> workBefore;
    before.swap(now.monitors);
    workBefore.swap(work);
    now.looking = displays.empty();             // Next() decides whether to look again
    for (size_t i = 0; i < displays.size(); i++) {
        MonitorData d;
        d.key = displays[i].id + L"\\" + displays[i].instance;
        d.name = PlaceName(displays, i);
        d.id = displays[i].id;
        d.analog = displays[i].Analog();
        d.place = displays[i].place;
        d.answering = false;
        ZeroMemory(d.setting, sizeof(d.setting));
        Work w;
        bool old = false;
        for (size_t k = 0; k < before.size() && !old; k++)
            if (before[k].key == d.key && before[k].answering) {    // show what it had until it has answered again
                std::copy(before[k].setting, before[k].setting + ControlCount, d.setting);
                d.answering = old = true;
                w = workBefore[k];              // the user may be changing this one while the other one is looked for
            }
        if (!old)
            now.looking = true;
        now.monitors.push_back(d);
        w.unread = Everything;
        work.push_back(w);
    }
    now.refused = None;
    now.saved = false;
    now.busy = !displays.empty();
}

void Monitors::Private::Write(int m, int c, int value)
{
    bool ok = WriteCode(displays[m].handle, Codes[c], value);
    Lock hold(lock);
    Work &w = work[m];
    w.unread = Everything;        // one setting often changes others
    w.unsaved = true;
    std::fill(w.expected, w.expected + ControlCount, None);     // this change may have undone the ones before
    w.expected[c] = value;
    if (!ok && w.wanted[c] == None)
        now.refused = c;
}

void Monitors::Private::Read(int m, int c)
{
    int value = 0, maximum = 0;
    Answer a = ReadCode(displays[m].handle, Codes[c], value, maximum);
    Lock hold(lock);
    Work &w = work[m];
    MonitorData &d = now.monitors[m];
    Setting &s = d.setting[c];
    w.unread &= ~(1u << c);
    if (w.wanted[c] != None)
        return;                                 // the user has moved on, the answer is old
    if (a == Answered) {
        d.answering = true;
        if (!IsSlider(c))
            value &= 0xFF;                      // the upper byte of these means nothing
        s.known = true;
        s.value = value;
        s.maximum = maximum > 0 ? maximum : IsSlider(c) ? 100 : 0;
        if (w.expected[c] != None && w.expected[c] != value)
            now.refused = c;
    } else if (a == UnknownCode) {
        s.known = false;
    } else if (c == Brightness) {
        // No answer even to the simplest question: do not ask the rest, it would take a minute.
        if (d.answering) {                      // it has just fallen silent: Next() will look for it again
            now.attempt = 0;
            now.looking = true;
        }
        d.answering = false;
        ZeroMemory(d.setting, sizeof(d.setting));
        w.unread = 0;
        w.unsaved = false;
    }
    w.expected[c] = None;
}

void Monitors::Private::DoInterview()
{
    std::vector<Display> all = FindDisplays();
    std::string text = "Tune 971P " + Narrow(APP_VERSION) + ", what the monitors say\r\n\r\n";
    for (size_t i = 0; i < all.size() && !stop; i++)
        text += ::Interview(all[i], &stop) + "\r\n";
    if (all.empty())
        text += "Windows reports no monitors.\r\n";
    CloseDisplays(all);
    bool ok = !stop && SaveReport(text);
    {
        Lock hold(lock);
        now.interviewing = false;
    }
    if (!stop)
        PostMessageW(window, message, 1, ok);
}

bool Monitors::Private::Missing() const
{
    bool missing = now.monitors.empty();
    for (size_t m = 0; m < now.monitors.size(); m++)
        missing = missing || !now.monitors[m].answering;
    return missing;
}

// Finds the next thing to do. A wish of the user always comes first. Returns the time to wait when there is nothing.
DWORD Monitors::Private::Next(Job &job)
{
    Lock hold(lock);
    ULONGLONG time = GetTickCount64(), quiet = time - quietSince;
    DWORD wait = INFINITE;
    job.what = Nothing;
    if (lookAt && time >= lookAt) {
        job.what = LookAround;
        lookAt = 0;
        return 0;
    }
    if (lookAt)
        wait = (DWORD)(lookAt - time);

    for (int m = 0; m < (int)work.size(); m++) {
        Work &w = work[m];
        job.monitor = m;
        for (int c = 0; c < ControlCount; c++)
            if (w.wanted[c] != None) {
                job.what = WriteOne;
                job.control = c;
                job.value = w.wanted[c];
                w.wanted[c] = None;
                return 0;
            }
        if (w.reset || w.autoAdjust) {
            job.what = w.reset ? ResetOne : AdjustOne;
            (w.reset ? w.reset : w.autoAdjust) = false;
            return 0;
        }
    }
    if (interview) {
        job.what = Ask;
        interview = false;
        return 0;
    }

    // Read: first what the main part of the window shows, on all monitors, then the rest
    for (int c = 0; c < ControlCount; c++)
        for (int m = 0; m < (int)work.size(); m++)
            if (work[m].unread & (1u << c)) {
                if (quiet < Settle)
                    return std::min(wait, (DWORD)(Settle - quiet));
                job.what = ReadOne;
                job.monitor = m;
                job.control = c;
                return 0;
            }

    now.busy = false;
    if (!lookAt) {                              // the last look is over
        now.looking = false;
        if (!Missing()) {
            now.attempt = 0;
        } else if (now.attempt < Attempts) {    // it may only be waking up: try again before the window asks the user to
            wait = LookAfter * ++now.attempt;
            lookAt = time + wait;
            now.looking = true;
        }
    }
    for (int m = 0; m < (int)work.size(); m++)
        if (work[m].unsaved) {
            if (quiet < SaveAfter)
                return std::min(wait, (DWORD)(SaveAfter - quiet));
            job.what = SaveOne;
            job.monitor = m;
            work[m].unsaved = false;
            return 0;
        }
    return wait;
}

void Monitors::Private::Run()
{
    while (!stop) {
        Job job;
        DWORD wait = Next(job);
        int m = job.monitor;
        switch (job.what) {
        case Nothing:
            Tell(0);
            WaitForSingleObject(wake, wait);
            continue;
        case LookAround:
            Look();
            break;
        case WriteOne:
            Write(m, job.control, job.value);
            continue;                           // the window knows it already
        case ResetOne:
        case AdjustOne: {
            bool ok = WriteCode(displays[m].handle, job.what == ResetOne ? CodeReset : CodeAutoAdjust, 1);
            for (int i = 0; ok && !stop && i < 40; i++)
                Sleep(50);                      // it is busy with itself for two seconds
            Lock hold(lock);
            work[m].unread = Everything;
            break;
        }
        case Ask:
            DoInterview();
            break;
        case ReadOne:
            Read(m, job.control);
            break;
        case SaveOne: {
            SaveSettings(displays[m].handle);
            Lock hold(lock);
            now.saved = true;
            for (size_t i = 0; i < work.size(); i++)
                if (work[i].unsaved)
                    now.saved = false;
            break;
        }
        }
        Tell(0);
    }
    CloseDisplays(displays);
}
