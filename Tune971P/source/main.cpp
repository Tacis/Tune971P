// main.cpp - the window and the icon in the notification area.
#include "classic.h"
#include "install.h"
#include "monitor.h"
#include "resource.h"
#include "util.h"
#include <shellapi.h>
#include <windowsx.h>
#include <dbt.h>
#include <climits>

using namespace classic;

static const wchar_t AppTitle[] = APP_TITLE;
static const UINT WM_MONITORS = WM_APP + 1, WM_TRAY = WM_APP + 2;
static UINT g_taskbarCreated, g_showMessage;

enum { IdTogether = 102, IdStart, IdReset, IdAuto, IdAsk, IdAgain, IdOpen, IdClose,
       IdControl = 200,                 // + Control: sliders and lists
       IdMode = 300,                    // + number in Modes
       IdItem = 400 };                  // + value: items of the lists
enum { TimerTray = 1 };

struct Choice
{
    int value;
    const wchar_t *text;
};

static const Choice Modes[] = {
    { ModeText, L"Text" }, { ModeInternet, L"Internet" }, { ModeGame, L"Game" }, { ModeSport, L"Sport" },
    { ModeMovie, L"Movie" }, { ModeDynamic, L"Dynamic" }, { ModeCustom, L"Custom" } };
static const Choice MagicColors[] = { { 0, L"Off" }, { 2, L"Full" }, { 3, L"Intelligent" }, { 1, L"Demo, left half only" } };
static const Choice Tones[] = { { 1, L"Warm" }, { 3, L"Normal" }, { 2, L"Cool" }, { 0, L"Custom" } };
static const Choice Gammas[] = { { 0, L"Mode 1" }, { 1, L"Mode 2" }, { 2, L"Mode 3" } };
static const Choice StandButtons[] = { { 0, L"MagicBright" }, { 1, L"MagicColor" }, { 2, L"Auto adjust" }, { 3, L"Input" },
                                       { 4, L"Color tone" }, { 5, L"Fast response" } };
static const int ModeCount = sizeof(Modes) / sizeof(Modes[0]);

class MainWindow : public Window
{
public:
    MainWindow() : here(-1), moving(false), moved(false), trayAdded(false), quitting(false), asked(false), trayIcon(NULL),
                   titleIcon(NULL), titleSize(0), lastRefresh(0)
    {
        for (int i = 0; i < ControlCount; i++)
            control[i] = NULL;
    }

    ~MainWindow()
    {
        DestroyIcon(trayIcon);
        DestroyIcon(titleIcon);
    }

    bool Open(bool hidden)
    {
        if (!Create(NULL, AppTitle, Width, 200, true, WS_EX_APPWINDOW))
            return false;
        AddSliderFor(Brightness);
        AddSliderFor(Contrast);
        for (int i = 0; i < ModeCount; i++)
            mode[i] = AddButton(IdMode + i, Modes[i].text, RadioButton, 0, 0, 70, 17);

        control[MagicColor] = AddButton(IdControl + MagicColor, L"", DropList, 0, 0, 153, 21);
        control[Tone] = AddButton(IdControl + Tone, L"", DropList, 0, 0, 153, 21);
        AddSliderFor(Red);
        AddSliderFor(Green);
        AddSliderFor(Blue);
        control[Gamma] = AddButton(IdControl + Gamma, L"", DropList, 0, 0, 153, 21);
        AddSliderFor(Sharpness);
        control[FastResponse] = AddButton(IdControl + FastResponse, L"Fast response (RTA)", CheckBox, 0, 0, 200, 17);
        control[StandButton] = AddButton(IdControl + StandButton, L"", DropList, 0, 0, 153, 21);
        reset = AddButton(IdReset, L"Factory reset...", PushButton, 0, 0, 94, 23);
        automatic = AddButton(IdAuto, L"Auto adjust", PushButton, 0, 0, 94, 23);
        ask = AddButton(IdAsk, L"Ask the monitor...", PushButton, 0, 0, 100, 23);
        together = AddButton(IdTogether, L"", CheckBox, 0, 0, 290, 17);
        start = AddButton(IdStart, L"Start with Windows, next to the clock", CheckBox, 0, 0, 290, 17);
        again = AddButton(IdAgain, L"Look again", PushButton, 0, 0, 84, 23);
        SetChecked(start, AutostartOn());
        SetChecked(together, g_config.together);

        MakeIcons();
        data = monitors.Data();
        Arrange();
        PlaceOnScreen();
        UpdateTray();
        SetTimer(hwnd, TimerTray, 2000, NULL);
        if (!monitors.Start(hwnd, WM_MONITORS))
            return false;
        if (!hidden)
            ShowUp();
        return true;
    }

protected:
    enum { Width = 320 };

    // --- looks --------------------------------------------------------------------------------

    void AddSliderFor(Control c) { control[c] = AddSlider(IdControl + c, 0, 0, 190, 24); }

    // The app belongs to the monitor that its window is on, as MagicTune did it: drag the window to the other monitor and
    // it shows and changes the settings of that one.
    int Beneath() const
    {
        MONITORINFO mi;
        mi.cbSize = sizeof(mi);
        if (GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &mi))
            for (size_t i = 0; i < data.monitors.size(); i++)
                if (EqualRect(&data.monitors[i].place, &mi.rcMonitor))
                    return (int)i;
        return -1;
    }

    const MonitorData *Shown() const { return here >= 0 && here < (int)data.monitors.size() ? &data.monitors[here] : NULL; }

    // The monitors that a change goes to, a bit for each. Two monitors that show the same picture have the same place.
    unsigned Targets() const
    {
        unsigned bits = 0;
        const MonitorData *d = Shown();
        for (size_t i = 0; d && i < data.monitors.size(); i++)
            if (g_config.together || EqualRect(&data.monitors[i].place, &d->place))
                bits |= 1u << i;
        return bits;
    }

    std::wstring AllName() const { return data.monitors.size() == 2 ? L"Both monitors" : L"All monitors"; }

    // Puts everything in its place. The window has two shapes: all settings, and only a message.
    void Arrange()
    {
        const MonitorData *d = Shown();
        bool talking = d && d->answering, several = data.monitors.size() > 1;
        int y = 10;

        yMain = y;
        Place(control[Brightness], 80, y, talking);
        Place(control[Contrast], 80, y + 27, talking);
        for (int i = 0; i < ModeCount; i++)
            Place(mode[i], 21 + i % 4 * 72, y + 74 + i / 4 * 20, talking && ModeOffered(i));
        Place(again, Width - 94, y + 58, !talking && !data.looking);
        if (talking)
            y += 126;
        else
            y += 58;

        yMore = y;
        Place(control[Tone], 124, y + 18, talking);
        Place(control[Red], 88, y + 44, talking);
        Place(control[Green], 88, y + 69, talking);
        Place(control[Blue], 88, y + 94, talking);
        Place(control[MagicColor], 124, y + 121, talking);
        y += 158;
        Place(control[Sharpness], 88, y + 16, talking);
        Place(control[Gamma], 124, y + 43, talking);
        Place(control[StandButton], 124, y + 69, talking);
        Place(control[FastResponse], 21, y + 97, talking && d->setting[FastResponse].known);
        yBelow = y;
        y += talking && !d->setting[FastResponse].known ? 104 : 126;
        Place(reset, 10, y, talking);
        Place(ask, 110, y, talking);
        Place(automatic, Width - 104, y, talking && d->analog);
        Place(together, 11, y + 31, talking && several);
        SetButtonText(together, data.monitors.size() == 2 ? L"Change both monitors together" : L"Change all 971P monitors together");
        if (several)
            y += 20;
        Place(start, 11, y + 31, talking);
        y += 54;
        if (!talking)
            y = yMore + (data.looking ? 0 : 31);        // room for "Look again"
        yStatus = y;
        Resize(Width, yStatus + 22);
        if (!moving)
            KeepOnScreen();
        Redraw();
    }

    bool ModeOffered(int i) const
    {
        const MonitorData *d = Shown();
        return Modes[i].value != ModeDynamic || (d && (d->Second() || d->setting[Mode].value == ModeDynamic));
    }

    void Paint(HDC dc)
    {
        const UINT left = DT_LEFT | DT_VCENTER | DT_SINGLELINE;
        const MonitorData *d = Shown();
        if (d && d->answering) {
            Label(dc, Brightness, L"Brightness", 12, yMain);
            Label(dc, Contrast, L"Contrast", 12, yMain + 27);
            GroupBox(dc, R(10, yMain + 56, Width - 20, 62), L"MagicBright", font, Px());
            int y = yMore;
            GroupBox(dc, R(10, y, Width - 20, 150), L"Color", font, Px());
            Text(dc, R(21, y + 18, 100, 21), L"Color tone", font, Black, left);
            Label(dc, Red, L"Red", 21, y + 44);
            Label(dc, Green, L"Green", 21, y + 69);
            Label(dc, Blue, L"Blue", 21, y + 94);
            Text(dc, R(21, y + 121, 100, 21), L"MagicColor", font, Black, left);
            y = yBelow;
            GroupBox(dc, R(10, y, Width - 20, d->setting[FastResponse].known ? 118 : 96), L"Other", font, Px());
            Label(dc, Sharpness, L"Sharpness", 21, y + 16);
            Text(dc, R(21, y + 43, 100, 21), L"Gamma", font, Black, left);
            Text(dc, R(21, y + 69, 100, 21), L"Button on the stand", font, Black, left);
        } else {
            std::wstring title, text;
            Explain(d, title, text);
            Text(dc, R(12, yMain, Width - 24, 16), title, bold, Black, left);
            Text(dc, R(12, yMain + 18, Width - 24, 42), text, font, Black, DT_LEFT | DT_WORDBREAK);
        }

        SunkenThin(dc, R(2, yStatus, 192, 20), Px());
        SunkenThin(dc, R(196, yStatus, Width - 198, 20), Px());
        Text(dc, R(8, yStatus, 184, 20), Who(), font, Black, left | DT_END_ELLIPSIS);
        Text(dc, R(202, yStatus, Width - 208, 20), What(), font, Black, left | DT_END_ELLIPSIS);
    }

    void Label(HDC dc, Control c, const wchar_t *name, int x, int y)
    {
        const MonitorData *d = Shown();
        Text(dc, R(x, y, 70, 20), name, font, Black, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        if (d->setting[c].known)
            Text(dc, R(Width - 48, y, 28, 20), Fmt(L"%d", SliderValue(control[c])), font, Black, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    }

    void Explain(const MonitorData *d, std::wstring &title, std::wstring &text) const
    {
        if (data.looking) {
            title = L"Looking for the 971P...";
            text = data.attempt ? Fmt(L"No answer yet. Trying again, %d of %d.", data.attempt, Attempts) : L"One moment, please.";
        } else if (!d && !data.monitors.empty()) {
            title = L"This monitor is not a 971P";
            text = L"Move this window to a 971P. It then shows the settings of that monitor.";
        } else if (!d) {
            title = L"No 971P found";
            text = L"Is it switched on and used by Windows? A monitor that is connected through a USB adapter cannot be reached.";
        } else {
            title = L"The 971P does not answer";
            text = L"It may be switched off. Otherwise the cable adapter or the graphics driver does not let the commands through.";
        }
    }

    // Left part of the status bar
    std::wstring Who() const
    {
        const MonitorData *d = Shown();
        if (!d)
            return L"";
        if (data.monitors.size() > 1 && g_config.together)
            return AllName();
        return (data.monitors.size() > 1 ? d->name : std::wstring(L"SyncMaster 971P")) + (d->analog ? L", VGA" : L", DVI");
    }

    // Right part of the status bar
    std::wstring What() const
    {
        const MonitorData *d = Shown();
        if (data.interviewing)
            return L"Asking, 30 seconds...";
        if (!d || !d->answering)
            return data.looking || !d ? L"" : L"No answer";
        if (data.refused >= 0) {
            if (data.refused != MagicColor && d->setting[MagicColor].known && d->setting[MagicColor].value)
                return L"MagicColor locks it";
            if (d->setting[Mode].value == ModeDynamic)
                return L"Dynamic locks it";
            return L"Not accepted";
        }
        return data.busy ? L"Working..." : data.saved ? L"Saved in the monitor" : L"Ready";
    }

    // --- new values ---------------------------------------------------------------------------

    static const wchar_t *Name(const Choice *list, int count, int value)
    {
        for (int i = 0; i < count; i++)
            if (list[i].value == value)
                return list[i].text;
        return L"";
    }

    void NewData()
    {
        const MonitorData *before = Shown();
        bool wasTalking = before && before->answering, wasFast = before && before->setting[FastResponse].known;
        bool wasLooking = data.looking, wasDynamic = ModeOffered(5);
        int wasHere = here;
        size_t count = data.monitors.size();
        data = monitors.Data();
        here = Beneath();
        const MonitorData *d = Shown();
        bool talking = d && d->answering;
        if (count != data.monitors.size() || wasHere != here || wasTalking != talking || wasLooking != data.looking
                || wasFast != (d && d->setting[FastResponse].known) || wasDynamic != ModeOffered(5))
            Arrange();
        ShowValues();
    }

    void ShowValues()
    {
        const MonitorData *d = Shown();
        for (int c = 0; d && c < ControlCount; c++) {
            const Setting &s = d->setting[c];
            if (!control[c])
                continue;
            EnableWindow(control[c], s.known);
            switch (c) {
            case Tone:         SetButtonText(control[c], s.known ? Name(Tones, 4, s.value) : L""); break;
            case MagicColor:   SetButtonText(control[c], s.known ? Name(MagicColors, 4, s.value) : L""); break;
            case Gamma:        SetButtonText(control[c], s.known ? Name(Gammas, 3, s.value) : L""); break;
            case StandButton:  SetButtonText(control[c], s.known ? Name(StandButtons, 6, s.value) : L""); break;
            case FastResponse: SetChecked(control[c], s.known && s.value); break;
            default:
                if (!SliderHeld(control[c]))
                    SetSlider(control[c], s.known ? s.value : 0, s.known ? s.maximum : 100);
            }
        }
        for (int i = 0; i < ModeCount; i++) {
            SetChecked(mode[i], d && d->setting[Mode].known && d->setting[Mode].value == Modes[i].value);
            EnableWindow(mode[i], d && d->setting[Mode].known);
        }
        EnableWindow(ask, !data.interviewing);
        if (IsWindowVisible(hwnd))
            Redraw();
    }

    // --- what the user does -------------------------------------------------------------------

    void Change(Control c, int value)
    {
        monitors.Set(Targets(), c, value);
        data = monitors.Data();
        ShowValues();
    }

    void Slid(int id) { Change((Control)(id - IdControl), SliderValue(control[id - IdControl])); }

    // The window was opened or came to another monitor. If that one could not be reached before, it gets a new chance by
    // itself, without a click on "Look again".
    void ReadAgain()
    {
        const MonitorData *d = Shown();
        if (data.looking || (d ? d->answering : !data.monitors.empty())) {
            monitors.Refresh();
        } else {
            monitors.LookAgain(0);
            NewData();
        }
    }

    void Choose(Control c, const Choice *list, int count)
    {
        const MonitorData *d = Shown();
        std::vector<MenuItem> items;
        for (int i = 0; i < count; i++) {
            MenuItem item = { IdItem + list[i].value, list[i].text, true, false, d->setting[c].value == list[i].value };
            if (c != StandButton || list[i].value != 5 || d->Second())  // the first revision has no fast response to switch
                items.push_back(item);
        }
        int id = ShowList(control[c], items);
        if (id)
            Change(c, id - IdItem);
    }

    void Command(int id)
    {
        if (id >= IdMode && id < IdMode + ModeCount) {
            Change(Mode, Modes[id - IdMode].value);
            return;
        }
        const MonitorData *d = Shown();
        bool several = g_config.together && data.monitors.size() > 1;
        switch (id) {
        case IdControl + Tone:
            Choose(Tone, Tones, 4);
            break;
        case IdControl + MagicColor:
            Choose(MagicColor, MagicColors, 4);
            break;
        case IdControl + Gamma:
            Choose(Gamma, Gammas, 3);
            break;
        case IdControl + StandButton:
            Choose(StandButton, StandButtons, 6);
            break;
        case IdControl + FastResponse:
            Change(FastResponse, Checked(control[FastResponse]) ? 1 : 0);
            break;
        case IdReset:
            if (ShowBox(hwnd, L"Factory reset", (several ? AllName() + L" go" : std::wstring(L"This monitor goes")) + L" back to the "
                        L"settings from the factory. Your colors and your Custom mode are lost.", QuestionIcon, L"Reset", L"Cancel", 2) == 1) {
                monitors.Reset(Targets());
                NewData();
            }
            break;
        case IdTogether:
            g_config.together = Checked(together);
            SaveConfig();
            Redraw();
            break;
        case IdAuto:
            if (d && d->analog)
                monitors.AutoAdjust(Targets());
            break;
        case IdAsk:
            asked = true;
            monitors.Interview();
            NewData();
            break;
        case IdAgain:
            monitors.LookAgain(0);
            NewData();
            break;
        case IdStart:
            if (!SetAutostart(Checked(start))) {
                SetChecked(start, AutostartOn());
                ShowBox(hwnd, AppTitle, L"Windows did not accept the start-up entry.", WarningIcon, L"OK");
            }
            break;
        }
    }

    bool Message(UINT m, WPARAM w, LPARAM l, LRESULT &result)
    {
        if (m == g_taskbarCreated && m) {           // Explorer was restarted: the icon is gone
            trayAdded = false;
            UpdateTray();
            return true;
        }
        if (m == g_showMessage && m) {              // the app was started a second time
            ShowUp();
            return true;
        }
        switch (m) {
        case WM_MONITORS:
            if (quitting)
                return true;
            NewData();
            if (w == 1 && asked) {
                asked = false;
                if (l)
                    ShellExecuteW(hwnd, L"open", L"notepad.exe", (L"\"" + ReportPath() + L"\"").c_str(), NULL, SW_SHOWNORMAL);
                else
                    ShowBox(hwnd, AppTitle, L"The answers could not be saved.", WarningIcon, L"OK");
            }
            return true;

        case WM_TRAY:
            switch (LOWORD(l)) {
            case NIN_SELECT:
            case NIN_KEYSELECT:
            case NIN_BALLOONUSERCLICK:
                ShowUp();
                break;
            case WM_CONTEXTMENU: {
                POINT p = { GET_X_LPARAM(w), GET_Y_LPARAM(w) };
                TrayMenu(p);
                break;
            }
            }
            return true;

        case WM_ACTIVATE:                           // the button on the stand may have been used meanwhile
            if (LOWORD(w) != WA_INACTIVE && !HIWORD(w) && GetTickCount64() - lastRefresh > 3000) {
                lastRefresh = GetTickCount64();
                ReadAgain();
            }
            return false;

        case WM_ENTERSIZEMOVE:
            moving = true;
            moved = false;
            return false;

        case WM_MOVE:                               // the values of the other monitor are known already, so show them at once
            if (Beneath() != here) {
                moved = true;
                NewData();
            }
            return false;

        case WM_EXITSIZEMOVE:
            moving = false;
            if (moved) {
                Arrange();
                ReadAgain();
            }
            RememberPlace();
            return false;

        case WM_TIMER:
            if (w == TimerTray && !trayAdded)
                UpdateTray();
            return true;

        case WM_DISPLAYCHANGE:
            monitors.LookAgain(2000);
            return true;

        case WM_DEVICECHANGE:
            if (w == DBT_DEVNODES_CHANGED && data.monitors.empty())
                monitors.LookAgain(2000);
            result = TRUE;
            return true;

        case WM_POWERBROADCAST:
            if (w == PBT_APMRESUMEAUTOMATIC)
                monitors.LookAgain(5000);
            result = TRUE;
            return true;

        case WM_DPICHANGED:
            PostMessageW(hwnd, WM_MONITORS, 2, 0);
            return false;

        case WM_QUERYENDSESSION:
            result = TRUE;
            return true;

        case WM_ENDSESSION:
            if (w)
                Quit();
            return true;

        case WM_DESTROY:
            PostQuitMessage(0);
            return false;
        }
        return false;
    }

    void CloseClicked() { HideToTray(); }
    void MinimizeClicked() { HideToTray(); }

    HICON TitleIcon(int size)
    {
        if (!titleIcon || titleSize != size) {
            DestroyIcon(titleIcon);
            titleIcon = (HICON)LoadImageW(GetModuleHandleW(NULL), MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, size, size, 0);
            titleSize = size;
        }
        return titleIcon;
    }

private:
    // --- notification area --------------------------------------------------------------------

    void MakeIcons()
    {
        int size = GetSystemMetricsForDpi(SM_CXSMICON, GetDpiForSystem());
        trayIcon = (HICON)LoadImageW(GetModuleHandleW(NULL), MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, size, size, 0);
    }

    NOTIFYICONDATAW TrayData() const
    {
        NOTIFYICONDATAW n;
        ZeroMemory(&n, sizeof(n));
        n.cbSize = sizeof(n);
        n.hWnd = hwnd;
        n.uID = 1;
        return n;
    }

    void UpdateTray()
    {
        if (trayAdded || quitting)
            return;
        NOTIFYICONDATAW n = TrayData();
        n.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP | NIF_SHOWTIP;
        n.uCallbackMessage = WM_TRAY;
        n.hIcon = trayIcon;
        lstrcpynW(n.szTip, AppTitle, 128);
        trayAdded = Shell_NotifyIconW(NIM_ADD, &n) != FALSE;
        if (trayAdded) {
            n.uVersion = NOTIFYICON_VERSION_4;
            Shell_NotifyIconW(NIM_SETVERSION, &n);
        }
    }

    // The modes are here too, so that changing them takes two clicks and no window.
    void TrayMenu(POINT p)
    {
        const MonitorData *d = Shown();
        std::vector<MenuItem> items;
        if (d && d->answering && d->setting[Mode].known) {
            if (data.monitors.size() > 1) {
                MenuItem name = { -1, g_config.together ? AllName() : d->name, false, false, false };
                items.push_back(name);
            }
            for (int i = 0; i < ModeCount; i++) {
                MenuItem item = { IdMode + i, Modes[i].text, true, false, d->setting[Mode].value == Modes[i].value };
                if (ModeOffered(i))
                    items.push_back(item);
            }
            MenuItem line = { 0, L"", false, false, false };
            items.push_back(line);
        }
        MenuItem open = { IdOpen, L"Open", true, true, false }, close = { IdClose, L"Close", true, false, false };
        items.push_back(open);
        items.push_back(close);
        int id = ShowMenu(hwnd, p, items);
        if (id == IdOpen)
            ShowUp();
        else if (id == IdClose)
            Quit();
        else if (id >= IdMode && id < IdMode + ModeCount)
            Change(Mode, Modes[id - IdMode].value);
    }

    // --- window -------------------------------------------------------------------------------

    void PlaceOnScreen()
    {
        RECT r;
        GetWindowRect(hwnd, &r);
        int w = r.right - r.left, h = r.bottom - r.top;
        POINT p = { g_config.x, g_config.y };
        if (p.x != INT_MIN) {
            POINT middle = { p.x + w / 2, p.y + 10 };
            if (!MonitorFromPoint(middle, MONITOR_DEFAULTTONULL))
                p.x = INT_MIN;                      // that monitor is gone
        }
        if (p.x == INT_MIN) {                       // first time: above the notification area
            POINT zero = { 0, 0 };
            MONITORINFO mi;
            mi.cbSize = sizeof(mi);
            GetMonitorInfoW(MonitorFromPoint(zero, MONITOR_DEFAULTTOPRIMARY), &mi);
            p.x = mi.rcWork.right - w - S(12);
            p.y = mi.rcWork.bottom - h - S(12);
        }
        SetWindowPos(hwnd, NULL, p.x, p.y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        KeepOnScreen();
    }

    // The window grows downwards; near the bottom of the screen it has to move up.
    void KeepOnScreen()
    {
        RECT r;
        GetWindowRect(hwnd, &r);
        MONITORINFO mi;
        mi.cbSize = sizeof(mi);
        if (!GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &mi))
            return;
        int y = r.top;
        if (y + r.bottom - r.top > mi.rcWork.bottom)
            y = mi.rcWork.bottom - (r.bottom - r.top);
        if (y < mi.rcWork.top)
            y = mi.rcWork.top;                      // small screen: the title bar has to stay reachable
        if (y != r.top)
            SetWindowPos(hwnd, NULL, r.left, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    }

    void ShowUp()
    {
        if (!IsWindowVisible(hwnd)) {
            ShowWindow(hwnd, SW_SHOW);
            Redraw();
        }
        if (IsIconic(hwnd))
            ShowWindow(hwnd, SW_RESTORE);
        SetForegroundWindow(GetLastActivePopup(hwnd));
    }

    void RememberPlace()
    {
        RECT r;
        if (!IsIconic(hwnd) && GetWindowRect(hwnd, &r)) {
            g_config.x = r.left;
            g_config.y = r.top;
        }
    }

    void HideToTray()
    {
        RememberPlace();
        ShowWindow(hwnd, SW_HIDE);
        if (!g_config.trayHintShown) {
            g_config.trayHintShown = true;
            NOTIFYICONDATAW n = TrayData();
            n.uFlags = NIF_INFO | NIF_SHOWTIP;
            n.dwInfoFlags = NIIF_INFO;
            lstrcpynW(n.szInfoTitle, L"Still running here", 64);
            lstrcpynW(n.szInfo, L"Click the icon to open the window. Right-click it to change the mode or to close the app.", 256);
            Shell_NotifyIconW(NIM_MODIFY, &n);
        }
        SaveConfig();
    }

    void Quit()
    {
        if (quitting)
            return;
        quitting = true;
        if (IsWindowVisible(hwnd))
            RememberPlace();
        ShowWindow(hwnd, SW_HIDE);
        NOTIFYICONDATAW n = TrayData();
        Shell_NotifyIconW(NIM_DELETE, &n);
        SaveConfig();
        if (!monitors.Stop())                       // the graphics driver hangs: do not wait for it for ever
            TerminateProcess(GetCurrentProcess(), 0);
        DestroyWindow(hwnd);
    }

    Monitors monitors;
    Snapshot data;
    int here;                                       // number of the monitor that the window is on, or -1
    bool moving, moved;                             // the user is dragging the window; it came to another monitor
    HWND control[ControlCount], mode[ModeCount], reset, automatic, ask, together, start, again;
    int yMain, yMore, yBelow, yStatus;              // where the parts of the window begin
    bool trayAdded, quitting, asked;
    HICON trayIcon, titleIcon;
    int titleSize;
    ULONGLONG lastRefresh;
};

// ---------------------------------------------------------------------------------------------

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, LPWSTR commandLine, int)
{
    if (wcsstr(commandLine, L"/install"))
        return (int)InstallNow();               // started by InstallAndRestart with administrator rights
    Setup(instance);
    bool installed = IsInstalled();
#ifndef _DEBUG                                  // a debug build runs where Visual Studio has put it
    // Not when Windows starts the app (/tray): nobody waits for a question then
    if (!installed && !wcsstr(commandLine, L"/tray")) {
        if (InstallAndRestart(commandLine))
            return 0;
        CloseRunningCopies();                   // this one runs now, not the version that was running
    }
#endif
    g_showMessage = RegisterWindowMessageW(L"Tune971P.Show");
    HANDLE single = CreateMutexW(NULL, FALSE, L"Tune971P.Running");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        // It runs already: bring its window up instead of starting twice
        AllowSetForegroundWindow(ASFW_ANY);
        for (HWND other = NULL; (other = FindWindowExW(NULL, other, WindowClass, AppTitle)) != NULL; )
            PostMessageW(other, g_showMessage, 0, 0);
        return 0;
    }
    g_taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");

    LoadConfig();
    if (installed)                              // a copy that only runs from somewhere must not take the entry over
        UpdateAutostart();
    int code = 0;
    {
        MainWindow window;
        if (!window.Open(wcsstr(commandLine, L"/tray") != NULL))
            return 1;
        MSG msg;
        while (GetMessageW(&msg, NULL, 0, 0) > 0) {
            if (!TranslateDialogKeys(&msg)) {
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
        }
        code = (int)msg.wParam;
    }
    CloseHandle(single);
    return code;
}
