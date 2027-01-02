#include "system.h"
#include "classic.h"
#include "resource.h"
#include "text.h"
#include <shellapi.h>
#include <cwchar>
#ifdef _MSC_VER
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "shell32.lib")
#endif

using namespace classic;

// ---------------------------------------------------------------------------------------------
// Which Windows is it

// "ru-RU", and also "ru-UA" and the like, which have no number of their own
static bool IsRussian(const wchar_t *locale)
{
    return _wcsnicmp(locale, L"ru", 2) == 0 && (!locale[2] || locale[2] == L'-');
}

bool RussianWindows()
{
    wchar_t name[LOCALE_NAME_MAX_LENGTH];

    // 1. The display language. A new one counts from the next time the user signs in.
    if (PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_RUSSIAN)
        return true;

    // 2. The regional format. A new one counts at once.
    if (GetUserDefaultLocaleName(name, LOCALE_NAME_MAX_LENGTH) && IsRussian(name))
        return true;
    DWORD size = sizeof(name);
    if (RegGetValueW(HKEY_CURRENT_USER, L"Control Panel\\International", L"LocaleName", RRF_RT_REG_SZ, NULL, name, &size) == ERROR_SUCCESS
            && IsRussian(name))
        return true;

    // 3. The system locale. A new one counts after a restart, but it is in the registry before.
    if (GetSystemDefaultLocaleName(name, LOCALE_NAME_MAX_LENGTH) && IsRussian(name))
        return true;
    size = sizeof(name);
    return RegGetValueW(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\Nls\\Language", L"Default", RRF_RT_REG_SZ, NULL, name,
                        &size) == ERROR_SUCCESS
        && PRIMARYLANGID(wcstoul(name, NULL, 16)) == LANG_RUSSIAN;
}

bool TestedWindows()
{
    // GetVersionEx does not tell the truth to every program, this one does
    typedef LONG (WINAPI *Function)(OSVERSIONINFOEXW *);
    Function function = (Function)(void *)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion");
    OSVERSIONINFOEXW v;
    ZeroMemory(&v, sizeof(v));
    v.dwOSVersionInfoSize = sizeof(v);
    return function && function(&v) == 0 && v.dwBuildNumber >= 22000 && v.wProductType == VER_NT_WORKSTATION;
}

// ---------------------------------------------------------------------------------------------
// The two messages

// A heading, a text, and two or three buttons
class Notice : public Window
{
public:
    Notice(TextId h, TextId t, TextId button1, TextId button2, TextId button3) : heading(h), text(t), headingHeight(0), textHeight(0)
    {
        names[0] = button1;
        names[1] = button2;
        names[2] = button3;
    }

    int Run(int defaultButton)                  // returns the number of the button from 1, 0 = closed
    {
        if (!Create(NULL, APP_TITLE, 100, 100, false, WS_EX_TOPMOST | WS_EX_APPWINDOW))
            return 0;
        for (int i = 0; i < 3; i++)
            buttons[i] = names[i] == TextNone ? NULL : AddButton(Id + i + 1, L"", PushButton, 0, 0, ButtonWidth(i), 23);
        SetDefault(Id + defaultButton);
        Arrange();
        MessageBeep(MB_ICONWARNING);
        return RunModal(NULL);
    }

protected:
    enum { TextX = 57, TextWidth = 370, Gap = 6,
           Id = 10 };               // the buttons are 11, 12 and 13: 1 and 2 would be OK and Cancel, and Esc presses Cancel

    int ButtonWidth(int i) const { return names[i] == TextLanguageSettings ? 124 : 84; }

    int Height(HDC dc, HFONT f, const std::wstring &s) const
    {
        RECT r = { 0, 0, S(TextWidth), 0 };
        HGDIOBJ old = SelectObject(dc, f);
        DrawTextW(dc, s.c_str(), -1, &r, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
        SelectObject(dc, old);
        return MulDiv(r.bottom, 96, dpi) + 2;
    }

    void Arrange()
    {
        HDC dc = GetDC(hwnd);
        headingHeight = Height(dc, bold, T(heading));
        textHeight = Height(dc, font, T(text));
        ReleaseDC(hwnd, dc);
        int width = TextX + TextWidth + 14, y = 12 + headingHeight + 8 + textHeight + 14, row = -Gap;
        Resize(width, y + 23 + 11);
        for (int i = 0; i < 3; i++)
            if (buttons[i])
                row += ButtonWidth(i) + Gap;
        for (int i = 0, x = (width - row) / 2; i < 3; i++)
            if (buttons[i]) {
                SetButtonText(buttons[i], T(names[i]));
                Place(buttons[i], x, y, true);
                x += ButtonWidth(i) + Gap;
            }
        Redraw();
    }

    void Paint(HDC dc)
    {
        MessageIcon(dc, S(11), S(12), S(32), WarningIcon);
        Text(dc, R(TextX, 12, TextWidth, headingHeight), T(heading), bold, Black, DT_LEFT | DT_WORDBREAK);
        Text(dc, R(TextX, 12 + headingHeight + 8, TextWidth, textHeight + 4), T(text), font, Black, DT_LEFT | DT_WORDBREAK);
    }

    void Command(int id) { EndModal(id - Id); }
    void CloseClicked() { EndModal(0); }

private:
    TextId heading, text, names[3];
    HWND buttons[3];
    int headingHeight, textHeight;
};

class RussianNotice : public Notice
{
public:
    RussianNotice() : Notice(TextRussianTitle, TextRussian, TextLanguageSettings, TextOtherLanguage, TextClose) {}

protected:
    void Command(int id)
    {
        if (id == Id + 1) {                     // the window stays, it names the places, but not on top of the settings
            SetWindowPos(hwnd, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            if ((INT_PTR)ShellExecuteW(hwnd, L"open", L"ms-settings:regionlanguage", NULL, NULL, SW_SHOWNORMAL) <= 32)
                ShellExecuteW(hwnd, L"open", L"control.exe", L"intl.cpl", NULL, SW_SHOWNORMAL);     // before Windows 10
        } else if (id == Id + 2) {
            SwitchLanguage();
            Arrange();
        } else {
            EndModal(0);
        }
    }
};

void ShowRussianMessage()
{
    RussianNotice notice;
    notice.Run(3);
}

bool AcceptUntestedWindows()
{
    Notice notice(TextUntestedTitle, TextUntested, TextRun, TextNone, TextClose);
    return notice.Run(1) == 1;
}
