#include "ddc.h"
#include "util.h"
#include <physicalmonitorenumerationapi.h>
#include <lowlevelmonitorconfigurationapi.h>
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
