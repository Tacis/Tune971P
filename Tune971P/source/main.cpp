// main.cpp - the window and the icon in the notification area.
#include "classic.h"
#include "install.h"
#include "monitor.h"
#include "resource.h"
#include "system.h"
#include "text.h"
#include "util.h"
#include <shellapi.h>
#include <windowsx.h>
#include <dbt.h>
#include <climits>

using namespace classic;

static const wchar_t AppTitle[] = APP_TITLE;
static const UINT WM_MONITORS = WM_APP + 1, WM_TRAY = WM_APP + 2;
static UINT g_taskbarCreated, g_showMessage;

enum { IdTogether = 102, IdStart, IdReset, IdAuto, IdAsk, IdAgain, IdOpen, IdClose, IdLanguage,
       IdControl = 200,                 // + Control: sliders and lists
       IdMode = 300,                    // + number in Modes
       IdItem = 400 };                  // + value: items of the lists
enum { Timer = 1 };

struct Choice
{
    int value;
    TextId text;
};

static const Choice Modes[] = {
    { ModeText, TextModeText }, { ModeInternet, TextModeInternet }, { ModeGame, TextModeGame }, { ModeSport, TextModeSport },
    { ModeMovie, TextModeMovie }, { ModeDynamic, TextModeDynamic }, { ModeCustom, TextModeCustom } };
static const Choice MagicColors[] = { { 0, TextMagicOff }, { 2, TextMagicFull }, { 3, TextMagicIntelligent }, { 1, TextMagicDemo } };
static const Choice Tones[] = { { 1, TextToneWarm }, { 3, TextToneNormal }, { 2, TextToneCool }, { 0, TextToneCustom } };
static const Choice Gammas[] = { { 0, TextGamma1 }, { 1, TextGamma2 }, { 2, TextGamma3 } };
static const Choice StandButtons[] = { { 0, TextMagicBright }, { 1, TextMagicColor }, { 2, TextStandAuto }, { 3, TextStandInput },
                                       { 4, TextTone }, { 5, TextStandFast } };
static const int ModeCount = sizeof(Modes) / sizeof(Modes[0]);
static const int ModeX[] = { 21, 83, 167, 239 }, ModeWidth[] = { 60, 82, 70, 60 };     // the four columns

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
            mode[i] = AddButton(IdMode + i, L"", RadioButton, 0, 0, ModeWidth[i % 4], 17);

        control[MagicColor] = AddButton(IdControl + MagicColor, L"", DropList, 0, 0, ListWidth, 21);
        control[Tone] = AddButton(IdControl + Tone, L"", DropList, 0, 0, ListWidth, 21);
        AddSliderFor(Red);
        AddSliderFor(Green);
        AddSliderFor(Blue);
        control[Gamma] = AddButton(IdControl + Gamma, L"", DropList, 0, 0, ListWidth, 21);
        AddSliderFor(Sharpness);
        control[FastResponse] = AddButton(IdControl + FastResponse, L"", CheckBox, 0, 0, 200, 17);
        control[StandButton] = AddButton(IdControl + StandButton, L"", DropList, 0, 0, ListWidth, 21);
        reset = AddButton(IdReset, L"", PushButton, 0, 0, 94, 23);
        automatic = AddButton(IdAuto, L"", PushButton, 0, 0, 94, 23);
        ask = AddButton(IdAsk, L"", PushButton, 0, 0, 100, 23);
        together = AddButton(IdTogether, L"", CheckBox, 0, 0, 290, 17);
        start = AddButton(IdStart, L"", CheckBox, 0, 0, 220, 17);
        language = AddButton(IdLanguage, L"", PushButton, 0, 0, 76, 23);
        again = AddButton(IdAgain, L"", PushButton, 0, 0, 100, 23);
        SetChecked(start, AutostartOn());
        SetChecked(together, g_config.together);

        MakeIcons();
        data = monitors.Data();
        NameButtons();
        Arrange();
        PlaceOnScreen();
        UpdateTray();
        SetTimer(hwnd, Timer, 2000, NULL);
        if (!monitors.Start(hwnd, WM_MONITORS))
            return false;
        if (!hidden)
            ShowUp();
        return true;
    }

protected:
    enum { Width = 320, ListX = 131, ListWidth = 169 };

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

    std::wstring NameOf(const MonitorData &d) const { return Fmt(T(d.name), d.number); }
    const wchar_t *AllName() const { return T(data.monitors.size() == 2 ? TextBothMonitors : TextAllMonitors); }

    // The texts that do not depend on the monitor
    void NameButtons()
    {
        for (int i = 0; i < ModeCount; i++)
            SetButtonText(mode[i], T(Modes[i].text));
        SetButtonText(control[FastResponse], T(TextFastResponse));
        SetButtonText(reset, T(TextReset));
        SetButtonText(automatic, T(TextAutoAdjust));
        SetButtonText(ask, T(TextAsk));
        SetButtonText(start, T(TextStart));
        SetButtonText(language, T(TextOtherLanguage));
        SetButtonText(again, T(TextLookAgain));
    }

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
            Place(mode[i], ModeX[i % 4], y + 74 + i / 4 * 20, talking && ModeOffered(i));
        Place(again, Width - 110, y + 64, !talking && !data.looking);
        if (talking)
            y += 126;
        else
            y += 64;

        yMore = y;
        Place(control[Tone], ListX, y + 18, talking);
        Place(control[Red], 88, y + 44, talking);
        Place(control[Green], 88, y + 69, talking);
        Place(control[Blue], 88, y + 94, talking);
        Place(control[MagicColor], ListX, y + 121, talking);
        y += 158;
        Place(control[Sharpness], 88, y + 16, talking);
        Place(control[Gamma], ListX, y + 43, talking);
        Place(control[StandButton], ListX, y + 69, talking);
        Place(control[FastResponse], 21, y + 97, talking && d->setting[FastResponse].known);
        yBelow = y;
        y += talking && !d->setting[FastResponse].known ? 104 : 126;
        Place(reset, 10, y, talking);
        Place(ask, 110, y, talking);
        Place(automatic, Width - 104, y, talking && d->analog);
        Place(together, 11, y + 31, talking && several);
        SetButtonText(together, T(data.monitors.size() == 2 ? TextTogether : TextAllTogether));
        if (several)
            y += 20;
        Place(start, 11, y + 31, talking);
        if (talking)
            Place(language, Width - 86, y + 28, true);
        else
            Place(language, 10, yMain + 64, !data.looking);
        y += 56;
        if (!talking)
            y = yMore + (data.looking ? 0 : 31);        // room for the two buttons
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
            const int listLabel = ListX - 21;
            Label(dc, Brightness, T(TextBrightness), 12, yMain);
            Label(dc, Contrast, T(TextContrast), 12, yMain + 27);
            GroupBox(dc, R(10, yMain + 56, Width - 20, 62), T(TextMagicBright), font, Px());
            int y = yMore;
            GroupBox(dc, R(10, y, Width - 20, 150), T(TextColor), font, Px());
            Text(dc, R(21, y + 18, listLabel, 21), T(TextTone), font, Black, left);
            Label(dc, Red, T(TextRed), 21, y + 44);
            Label(dc, Green, T(TextGreen), 21, y + 69);
            Label(dc, Blue, T(TextBlue), 21, y + 94);
            Text(dc, R(21, y + 121, listLabel, 21), T(TextMagicColor), font, Black, left);
            y = yBelow;
            GroupBox(dc, R(10, y, Width - 20, d->setting[FastResponse].known ? 118 : 96), T(TextOther), font, Px());
            Label(dc, Sharpness, T(TextSharpness), 21, y + 16);
            Text(dc, R(21, y + 43, listLabel, 21), T(TextGamma), font, Black, left);
            Text(dc, R(21, y + 69, listLabel, 21), T(TextStandButton), font, Black, left);
        } else {
            std::wstring title, text;
            Explain(d, title, text);
            Text(dc, R(12, yMain, Width - 24, 16), title, bold, Black, left);
            Text(dc, R(12, yMain + 18, Width - 24, 42), text, font, Black, DT_LEFT | DT_WORDBREAK);
        }

        SunkenThin(dc, R(2, yStatus, 166, 20), Px());
        SunkenThin(dc, R(170, yStatus, Width - 172, 20), Px());
        Text(dc, R(8, yStatus, 158, 20), Who(), font, Black, left | DT_END_ELLIPSIS);
        Text(dc, R(176, yStatus, Width - 182, 20), What(), font, Black, left | DT_END_ELLIPSIS);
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
            title = T(TextLooking);
            text = data.attempt ? Fmt(T(TextTryingAgain), data.attempt, Attempts) : std::wstring(T(TextOneMoment));
        } else if (!d && !data.monitors.empty()) {
            title = T(TextNotA971P);
            text = T(TextMoveWindow);
        } else if (!d) {
            title = T(TextNotFound);
            text = T(TextIsItOn);
        } else {
            title = T(TextSilent);
            text = T(TextMaybeOff);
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
        return (data.monitors.size() > 1 ? NameOf(*d) : std::wstring(L"SyncMaster 971P")) + (d->analog ? L", VGA" : L", DVI");
    }

    // Right part of the status bar
    std::wstring What() const
    {
        const MonitorData *d = Shown();
        if (data.interviewing)
            return T(TextAsking);
        if (!d || !d->answering)
            return data.looking || !d ? L"" : T(TextNoAnswer);
        if (data.refused >= 0) {
            if (data.refused != MagicColor && d->setting[MagicColor].known && d->setting[MagicColor].value)
                return T(TextMagicLocks);
            if (d->setting[Mode].value == ModeDynamic)
                return T(TextDynamicLocks);
            return T(TextNotAccepted);
        }
        return T(data.busy ? TextWorking : data.saved ? TextSaved : TextReady);
    }

    // --- new values ---------------------------------------------------------------------------

    static const wchar_t *Name(const Choice *list, int count, int value)
    {
        for (int i = 0; i < count; i++)
            if (list[i].value == value)
                return T(list[i].text);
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
            MenuItem item = { IdItem + list[i].value, T(list[i].text), true, false, d->setting[c].value == list[i].value };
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
            if (ShowBox(hwnd, T(TextResetTitle), T(!several ? TextResetThis : data.monitors.size() == 2 ? TextResetBoth : TextResetAll),
                        QuestionIcon, T(TextResetButton), T(TextCancel), 2) == 1) {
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
                ShowBox(hwnd, AppTitle, T(TextStartFailed), WarningIcon, T(TextOk));
            }
            break;
        case IdLanguage:
            SwitchLanguage();
            NameButtons();
            Arrange();
            ShowValues();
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
                    ShowBox(hwnd, AppTitle, T(TextAnswersNotSaved), WarningIcon, T(TextOk));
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
            if (w != Timer || quitting)
                return true;
            if (RussianWindows())                   // somebody has switched it while the app runs: it leaves without a word
                Quit();
            else if (!trayAdded)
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
        int size = GetSystemMetrics(SM_CXSMICON);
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
                MenuItem name = { -1, g_config.together ? std::wstring(AllName()) : NameOf(*d), false, false, false };
                items.push_back(name);
            }
            for (int i = 0; i < ModeCount; i++) {
                MenuItem item = { IdMode + i, T(Modes[i].text), true, false, d->setting[Mode].value == Modes[i].value };
                if (ModeOffered(i))
                    items.push_back(item);
            }
            MenuItem line = { 0, L"", false, false, false };
            items.push_back(line);
        }
        MenuItem open = { IdOpen, T(TextOpen), true, true, false }, close = { IdClose, T(TextClose), true, false, false };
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
            lstrcpynW(n.szInfoTitle, T(TextHintTitle), 64);
            lstrcpynW(n.szInfo, T(TextHint), 256);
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
    HWND control[ControlCount], mode[ModeCount], reset, automatic, ask, together, start, language, again;
    int yMain, yMore, yBelow, yStatus;              // where the parts of the window begin
    bool trayAdded, quitting, asked;
    HICON trayIcon, titleIcon;
    int titleSize;
    ULONGLONG lastRefresh;
};

// ---------------------------------------------------------------------------------------------

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, LPWSTR commandLine, int)
{
    LoadConfig();
    ChooseLanguage();
    if (wcsstr(commandLine, L"/install"))
        return (int)InstallNow();               // started by InstallAndRestart with administrator rights
    Setup(instance);
    const bool tray = wcsstr(commandLine, L"/tray") != NULL;    // Windows starts the app: nobody waits for a message or a question
    if (RussianWindows()) {
        if (!tray)
            ShowRussianMessage();
        return 0;
    }
    std::wstring arguments = commandLine;
    bool accepted = arguments.find(L"/accepted") != std::wstring::npos;     // answered before the installation
    if (!tray && !accepted && !g_config.untestedWindows && !TestedWindows()) {
        if (!AcceptUntestedWindows())
            return 0;
        accepted = true;
        arguments += L" /accepted";
    }
    bool installed = IsInstalled();
#ifndef _DEBUG                                  // a debug build runs where Visual Studio has put it
    if (!installed && !tray) {
        if (InstallAndRestart(arguments.c_str()))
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

    LoadConfig();                               // again: a copy that was closed above has just saved its settings
    if (accepted && !g_config.untestedWindows) {
        g_config.untestedWindows = true;        // so it is asked only once
        SaveConfig();
    }
    if (installed)                              // a copy that only runs from somewhere must not take the entry over
        UpdateAutostart();
    int code = 0;
    {
        MainWindow window;
        if (!window.Open(tray))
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
