#include "ddc.h"
#include "util.h"
#include <physicalmonitorenumerationapi.h>
#include <lowlevelmonitorconfigurationapi.h>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#ifdef _MSC_VER
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "dxva2.lib")
#endif

// ---------------------------------------------------------------------------------------------
// Which displays are there

bool Display::Is971P() const
{
    // Samsung gave the 971P these two numbers, one for each input. The first revision (LS19MBP...) and the second one
    // (LS19MBX...) share them.
    return id == L"SAM0247" || id == L"SAM0248";
}

bool Display::Analog() const
{
    return edid.size() > 20 ? (edid[20] & 0x80) == 0 : id == L"SAM0247";
}

// "\\?\DISPLAY#SAM0248#5&2a3a2c7&0&UID4352#{...}": the id is between the first two #, the instance follows.
static bool SplitName(const std::wstring &name, std::wstring &id, std::wstring &instance)
{
    size_t a = name.find(L'#'), b = a == std::wstring::npos ? a : name.find(L'#', a + 1);
    size_t c = b == std::wstring::npos ? b : name.find(L'#', b + 1);
    if (c == std::wstring::npos)
        return false;
    id = name.substr(a + 1, b - a - 1);
    instance = name.substr(b + 1, c - b - 1);
    return true;
}

static std::vector<BYTE> ReadEdid(const std::wstring &id, const std::wstring &instance)
{
    std::wstring key = L"SYSTEM\\CurrentControlSet\\Enum\\DISPLAY\\" + id + L"\\" + instance + L"\\Device Parameters";
    std::vector<BYTE> edid(1024);
    DWORD size = (DWORD)edid.size();
    if (RegGetValueW(HKEY_LOCAL_MACHINE, key.c_str(), L"EDID", RRF_RT_REG_BINARY, NULL, &edid[0], &size) != ERROR_SUCCESS)
        size = 0;
    edid.resize(size);
    return edid;
}

static BOOL CALLBACK AddDisplays(HMONITOR monitor, HDC, LPRECT, LPARAM param)
{
    std::vector<Display> &found = *(std::vector<Display> *)param;
    MONITORINFOEXW info;
    info.cbSize = sizeof(info);
    if (!GetMonitorInfoW(monitor, (MONITORINFO *)&info))
        return TRUE;

    // One desktop can be shown on several monitors at once ("duplicate"), so there may be more than one.
    std::vector<Display> here;
    for (DWORD i = 0; i < 16; i++) {
        DISPLAY_DEVICEW d;
        ZeroMemory(&d, sizeof(d));
        d.cb = sizeof(d);
        if (!EnumDisplayDevicesW(info.szDevice, i, &d, 1 /* EDD_GET_DEVICE_INTERFACE_NAME */))
            break;
        Display display;
        if (!(d.StateFlags & DISPLAY_DEVICE_ACTIVE) || !SplitName(d.DeviceID, display.id, display.instance))
            continue;
        display.handle = NULL;
        display.adapter = info.szDevice;
        display.place = info.rcMonitor;
        display.edid = ReadEdid(display.id, display.instance);
        here.push_back(display);
    }

    DWORD count = 0;
    if (GetNumberOfPhysicalMonitorsFromHMONITOR(monitor, &count) && count) {
        std::vector<PHYSICAL_MONITOR> physical(count);
        if (GetPhysicalMonitorsFromHMONITOR(monitor, count, &physical[0])) {
            for (DWORD i = 0; i < count; i++) {     // in the same order as above
                HANDLE h = physical[i].hPhysicalMonitor;
                if (i < here.size())
                    here[i].handle = h;
                else
                    DestroyPhysicalMonitor(h);
            }
        }
    }
    found.insert(found.end(), here.begin(), here.end());
    return TRUE;
}

std::vector<Display> FindDisplays()
{
    std::vector<Display> found;
    EnumDisplayMonitors(NULL, NULL, AddDisplays, (LPARAM)&found);
    return found;
}

void CloseDisplays(std::vector<Display> &displays)
{
    for (size_t i = 0; i < displays.size(); i++)
        if (displays[i].handle)
            DestroyPhysicalMonitor(displays[i].handle);
    displays.clear();
}

// ---------------------------------------------------------------------------------------------
// Questions and commands. The little computer in the monitor is slow and sometimes misses a message, so there is a
// pause after each one, and a few attempts.

static const DWORD CodeNotSupported = 0xC0262584;   // ERROR_GRAPHICS_DDCCI_VCP_NOT_SUPPORTED

Answer ReadCode(HANDLE monitor, BYTE code, int &value, int &maximum, DWORD *error)
{
    DWORD e = ERROR_INVALID_HANDLE;
    for (int attempt = 0; attempt < 4 && monitor; attempt++) {
        if (attempt)
            Sleep(60 * attempt);
        DWORD now = 0, max = 0;
        MC_VCP_CODE_TYPE type;
        if (GetVCPFeatureAndVCPFeatureReply(monitor, code, &type, &now, &max)) {
            Sleep(20);
            value = (int)now;
            maximum = (int)max;
            return Answered;
        }
        e = GetLastError();
        if (e == CodeNotSupported) {
            Sleep(20);
            break;
        }
    }
    if (error)
        *error = e;
    return e == CodeNotSupported ? UnknownCode : NoAnswer;
}

bool WriteCode(HANDLE monitor, BYTE code, int value)
{
    for (int attempt = 0; attempt < 4 && monitor; attempt++) {
        if (attempt)
            Sleep(60 * attempt);
        BOOL ok = SetVCPFeature(monitor, code, (DWORD)value);
        Sleep(50);
        if (ok)
            return true;
    }
    return false;
}

void SaveSettings(HANDLE monitor)
{
    if (monitor)
        SaveCurrentSettings(monitor);           // there is no answer to this one
    Sleep(200);
}

// ---------------------------------------------------------------------------------------------
// Interview

static std::string Line(const char *format, ...)
{
    char buf[512];
    va_list args;
    va_start(args, format);
    int n = vsnprintf(buf, sizeof(buf), format, args);
    va_end(args);
    buf[n < 0 || n > 511 ? 511 : n] = 0;
    return std::string(buf) + "\r\n";
}

static const char *CodeName(int code)
{
    static const struct { int code; const char *name; } names[] = {
        { 0x02, "new control value" }, { 0x04, "factory reset" }, { 0x05, "reset brightness and contrast" },
        { 0x08, "reset colors" }, { 0x0E, "clock (coarse)" }, { 0x10, "brightness" }, { 0x12, "contrast" },
        { 0x16, "red" }, { 0x18, "green" }, { 0x1A, "blue" }, { 0x1E, "auto adjust" }, { 0x20, "horizontal position" },
        { 0x30, "vertical position" }, { 0x3E, "phase (fine)" }, { 0x60, "input, 1 = VGA, 3 = DVI" }, { 0x87, "sharpness" },
        { 0xAC, "horizontal frequency" }, { 0xAE, "vertical frequency, 0.01 Hz" }, { 0xB0, "store / restore settings" },
        { 0xB6, "display technology, 3 = LCD" }, { 0xC0, "hours of use" }, { 0xC6, "application enable key" },
        { 0xC8, "maker of the controller chip" }, { 0xC9, "firmware level" }, { 0xCC, "language of the menu" },
        { 0xD6, "power" }, { 0xDC, "MagicBright" }, { 0xDF, "MCCS version" }, { 0xE0, "color tone" }, { 0xE1, "power" },
        { 0xE2, "automatic input" }, { 0xE8, "button on the stand" }, { 0xF0, "MagicColor" }, { 0xF2, "gamma" },
        { 0xF3, "fast response (RTA)" }, { 0xF5, "menu lock" }, { 0xF8, "rotation" } };
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++)
        if (names[i].code == code)
            return names[i].name;
    return "";
}

// The numbers in the MCCS standard for code C8
static const char *ChipMaker(int number)
{
    static const char *const names[] = { "", "Conexant", "Genesis", "Macronix", "MRT", "Mstar", "Myson", "Philips", "PixelWorks",
        "RealTek", "Sage", "Silicon Image", "SmartASIC", "STMicroelectronics", "Topro", "Trumpion", "Welltrend", "Samsung",
        "Novatek", "STK" };
    return number > 0 && number < (int)(sizeof(names) / sizeof(names[0])) ? names[number] : "";
}

static std::string DescribeEdid(const std::vector<BYTE> &e)
{
    if (e.size() < 128)
        return Line("EDID       not available");
    std::string s;
    s += Line("Made       week %d of %d", e[16], 1990 + e[17]);
    s += Line("Serial     %lu", (unsigned long)(e[12] | e[13] << 8 | e[14] << 16 | (unsigned long)e[15] << 24));
    for (int i = 54; i <= 108; i += 18)
        if (!e[i] && !e[i + 1] && (e[i + 3] == 0xFC || e[i + 3] == 0xFF)) {
            std::string text((const char *)&e[i + 5], 13);
            text = text.substr(0, text.find('\n'));
            for (size_t k = 0; k < text.size(); k++)
                if (text[k] < 32 || text[k] > 126)
                    text[k] = '?';
            s += Line("%s     %s", e[i + 3] == 0xFC ? "Name  " : "Number", text.c_str());
        }
    s += "EDID\r\n";
    for (size_t i = 0; i < e.size(); i += 16) {
        std::string row = "          ";
        for (size_t k = i; k < i + 16 && k < e.size(); k++) {
            char hex[8];
            sprintf(hex, " %02X", e[k]);
            row += hex;
        }
        s += row + "\r\n";
    }
    return s;
}

std::string Interview(const Display &d, const volatile LONG *stop)
{
    std::string s;
    s += Line("Monitor    %s%s", Narrow(d.id).c_str(), d.Is971P() ? " = Samsung SyncMaster 971P" : "");
    s += Line("Connected  %s, %s", d.Analog() ? "VGA" : "digital", Narrow(d.adapter).c_str());
    s += Line("Instance   %s", Narrow(d.instance).c_str());
    s += Line("Desktop    %ld x %ld at %ld, %ld", d.place.right - d.place.left, d.place.bottom - d.place.top, d.place.left, d.place.top);
    s += DescribeEdid(d.edid);
    if (!d.handle)
        return s + Line("Windows offers no way to talk to this monitor.");

    DWORD length = 0;
    bool caps = false;
    for (int attempt = 0; attempt < 3 && !caps && !*stop; attempt++) {
        if (GetCapabilitiesStringLength(d.handle, &length) && length && length < 65536) {
            std::vector<char> text(length + 1, 0);
            caps = CapabilitiesRequestAndCapabilitiesReply(d.handle, &text[0], length) != FALSE;
            if (caps)
                s += "Says it can do\r\n           " + std::string(&text[0]) + "\r\n";
        }
        Sleep(100);
    }
    if (!caps)
        s += Line("Says it can do\r\n           no answer, error %08lX", GetLastError());

    s += "Settings   code, value, maximum\r\n";
    int answers = 0, silent = 0;
    for (int code = 0; code < 256 && !*stop; code++) {
        int value = 0, maximum = 0;
        DWORD error = 0;
        Answer a = ReadCode(d.handle, (BYTE)code, value, maximum, &error);
        if (a == Answered) {
            const char *extra = code == 0xC8 ? ChipMaker(value & 0xFF) : "";
            s += Line("           %02X  %5d  %5d   %s%s%s", code, value, maximum, CodeName(code), *extra ? ": " : "", extra);
            answers++;
            silent = 0;
        } else if (a == NoAnswer) {
            s += Line("           %02X  no answer, error %08lX   %s", code, error, CodeName(code));
            if (++silent == 12 && !answers) {       // nobody there: do not spend minutes on it
                s += Line("           The monitor does not answer at all.");
                break;
            }
        }
    }
    return s;
}
