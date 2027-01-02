#include "util.h"
#include <shlobj.h>
#include <cstdarg>
#include <cstdio>
#include <climits>
#ifdef _MSC_VER
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "advapi32.lib")
#endif

Config g_config;

static const wchar_t RunKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
static const wchar_t RunName[] = L"Tune971P";

std::wstring Fmt(const wchar_t *format, ...)
{
    wchar_t buf[512];
    va_list args;
    va_start(args, format);
    int n = _vsnwprintf(buf, 511, format, args);
    va_end(args);
    buf[n < 0 || n > 511 ? 511 : n] = 0;
    return buf;
}

std::string Narrow(const std::wstring &text)
{
    std::string s;
    for (size_t i = 0; i < text.size(); i++)
        s += text[i] < 128 ? (char)text[i] : '?';
    return s;
}

static std::wstring DataDir()
{
    static std::wstring dir;
    if (dir.empty()) {
        wchar_t path[MAX_PATH];
        if (FAILED(SHGetFolderPathW(NULL, CSIDL_APPDATA, NULL, 0, path)))
            GetTempPathW(MAX_PATH, path);
        dir = path;
        if (!dir.empty() && dir[dir.size() - 1] != L'\\')
            dir += L'\\';
        dir += L"Tune971P";
    }
    return dir;
}

static HANDLE CreateDataFile(const std::wstring &path)
{
    CreateDirectoryW(DataDir().c_str(), NULL);
    return CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
}

std::wstring ReportPath()
{
    return DataDir() + L"\\Monitor report.txt";
}

bool SaveReport(const std::wstring &text)
{
    std::string bytes = "\xEF\xBB\xBF";         // tells Notepad that it is UTF-8
    int n = WideCharToMultiByte(CP_UTF8, 0, text.c_str(), (int)text.size(), NULL, 0, NULL, NULL);
    bytes.resize(3 + n);
    WideCharToMultiByte(CP_UTF8, 0, text.c_str(), (int)text.size(), &bytes[3], n, NULL, NULL);
    HANDLE f = CreateDataFile(ReportPath());
    if (f == INVALID_HANDLE_VALUE)
        return false;
    DWORD written = 0;
    BOOL ok = WriteFile(f, bytes.c_str(), (DWORD)bytes.size(), &written, NULL);
    CloseHandle(f);
    return ok && written == bytes.size();
}

// ---------------------------------------------------------------------------------------------
// Settings

static std::wstring IniPath()
{
    return DataDir() + L"\\Tune971P.ini";
}

static int ReadNumber(const wchar_t *key, int missing)
{
    wchar_t text[32], *end;
    GetPrivateProfileStringW(L"Window", key, L"", text, 32, IniPath().c_str());
    long v = wcstol(text, &end, 10);
    return end == text || v < -100000 || v > 100000 ? missing : (int)v;
}

void LoadConfig()
{
    g_config.x = ReadNumber(L"X", INT_MIN);
    g_config.y = ReadNumber(L"Y", INT_MIN);
    g_config.together = ReadNumber(L"Together", 0) != 0;
    g_config.trayHintShown = ReadNumber(L"TrayHintShown", 0) != 0;
    g_config.language = ReadNumber(L"Language", -1);
    g_config.untestedWindows = ReadNumber(L"UntestedWindows", 0) != 0;
}

// Written as a new file that then replaces the old one, so it is never half a file.
void SaveConfig()
{
    const Config &c = g_config;
    char text[200];
    int n = snprintf(text, sizeof(text), "[Window]\r\nX=%d\r\nY=%d\r\nTogether=%d\r\nTrayHintShown=%d\r\nLanguage=%d\r\n"
                     "UntestedWindows=%d\r\n",
                     c.x, c.y, c.together ? 1 : 0, c.trayHintShown ? 1 : 0, c.language, c.untestedWindows ? 1 : 0);
    std::wstring path = IniPath(), fresh = path + L".new";
    HANDLE f = CreateDataFile(fresh);
    if (f == INVALID_HANDLE_VALUE)
        return;
    DWORD written = 0;
    BOOL ok = n > 0 && n < (int)sizeof(text) && WriteFile(f, text, (DWORD)n, &written, NULL) && written == (DWORD)n;
    CloseHandle(f);
    if (ok)
        MoveFileExW(fresh.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING);
}

// ---------------------------------------------------------------------------------------------
// Start with Windows

static std::wstring RunCommand()
{
    wchar_t path[MAX_PATH];
    GetModuleFileNameW(NULL, path, MAX_PATH);
    return std::wstring(L"\"") + path + L"\" /tray";
}

bool AutostartOn()
{
    wchar_t value[MAX_PATH + 16] = L"";
    DWORD size = sizeof(value) - sizeof(wchar_t);
    return RegGetValueW(HKEY_CURRENT_USER, RunKey, RunName, RRF_RT_REG_SZ, NULL, value, &size) == ERROR_SUCCESS
        && _wcsicmp(value, RunCommand().c_str()) == 0;
}

bool SetAutostart(bool on)
{
    HKEY key;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, RunKey, 0, KEY_SET_VALUE, &key) != ERROR_SUCCESS)
        return false;
    LONG result;
    if (on) {
        std::wstring command = RunCommand();
        result = RegSetValueExW(key, RunName, 0, REG_SZ, (const BYTE *)command.c_str(),
                                (DWORD)((command.size() + 1) * sizeof(wchar_t)));
    } else {
        result = RegDeleteValueW(key, RunName);
        if (result == ERROR_FILE_NOT_FOUND)
            result = ERROR_SUCCESS;
    }
    RegCloseKey(key);
    return result == ERROR_SUCCESS;
}

void UpdateAutostart()
{
    DWORD size = 0;
    if (RegGetValueW(HKEY_CURRENT_USER, RunKey, RunName, RRF_RT_REG_SZ, NULL, NULL, &size) == ERROR_SUCCESS && !AutostartOn())
        SetAutostart(true);
}
