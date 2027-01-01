// sim.c - a stand-in for dxva2.dll that behaves like two 971P monitors. For tests without the real ones: put it next to
// Tune971P.exe. It also answers the questions about displays that the exe asks user32 and advapi32.
//
//   SIM=22     two monitors of the second revision over DVI (the default)
//   SIM=2v     second revision over DVI and first revision over VGA;  n = no monitor, d = one that does not answer,
//              x = a monitor of another make
//   SIM_ERRORS=10   every tenth message is lost
//   SIM_SILENT=5000 the monitors give no answer until 5000 ms after the exe has looked for them for the first time
//   SIM_HIDDEN=5000 Windows does not show them for so long
//   SIM_LOG=file    writes down every message
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { HANDLE h; WCHAR text[128]; } PM;
#pragma pack(push, 1)
typedef struct { HANDLE h; WCHAR text[128]; } PMPACKED;     // PHYSICAL_MONITOR is packed
#pragma pack(pop)

typedef struct
{
    char kind;                          // '2', '1', 'v', 'd', 'x'
    int mode, custom[2], tone, rgb[3], magic, gamma, sharp, rta, key, saved;
    ULONGLONG busyUntil;
} Sim;

static Sim sim[4];
static int count, errors, silent, hidden;
static char logName[300];
static CRITICAL_SECTION cs;
static ULONGLONG t0, firstLook;

static const int preset[7][2] = { {0,0}, {22,75}, {50,75}, {75,75}, {90,80}, {100,88}, {0,0} };
static const int tones[4][3] = { {32,32,32}, {40,32,24}, {26,32,40}, {32,32,32} };

static void Note(const char *f, ...)
{
    va_list a;
    FILE *o;
    if (!logName[0] || !(o = fopen(logName, "a")))
        return;
    fprintf(o, "%6llu  ", GetTickCount64() - t0);
    va_start(a, f);
    vfprintf(o, f, a);
    va_end(a);
    fputc('\n', o);
    fclose(o);
}

static void Defaults(Sim *s)
{
    s->mode = 6; s->custom[0] = 100; s->custom[1] = 75; s->tone = 3; s->magic = 0; s->gamma = 0; s->sharp = 15; s->rta = 1; s->key = 0;
    memcpy(s->rgb, tones[0], sizeof(s->rgb));
}

static Sim *Of(HANDLE h) { INT_PTR n = (INT_PTR)h - 0x500; return n >= 0 && n < count ? &sim[n] : NULL; }

static BOOL Fail(DWORD e) { SetLastError(e); return FALSE; }

static BOOL Reach(Sim *s, int ms)
{
    Sleep(ms);
    if (!s) return Fail(0xC026258C);
    if (s->kind == 'd' || GetTickCount64() < s->busyUntil || GetTickCount64() < firstLook + silent) return Fail(0xC0262582);    // I2C error
    if (errors && rand() % 100 < errors) return Fail(0xC026258B);                           // checksum
    return TRUE;
}

static int Light(Sim *s, int i) { return s->mode >= 1 && s->mode <= 5 ? preset[s->mode][i] : s->custom[i]; }

BOOL WINAPI GetVCPFeatureAndVCPFeatureReply(HANDLE h, BYTE code, DWORD *type, DWORD *now, DWORD *max)
{
    Sim *s = Of(h);
    int v = 0, m = 0;
    if (!Reach(s, 40)) { Note("%d get %02X lost", (int)((INT_PTR)h - 0x500), code); return FALSE; }
    int second = s->kind == '2';
    switch (code) {
    case 0x10: v = Light(s, 0); m = 100; break;
    case 0x12: v = Light(s, 1); m = 100; break;
    case 0x16: case 0x18: case 0x1A: v = s->rgb[(code - 0x16) / 2]; m = 64; break;
    case 0x87: v = s->sharp; m = 25; break;
    case 0xDC: v = s->mode | 0x100; m = 6; break;           // a careless upper byte
    case 0xE0: v = s->tone; m = 3; break;
    case 0xE8: v = s->key; m = second ? 5 : 4; break;
    case 0xF0: v = s->magic; m = 3; break;
    case 0xF2: v = s->gamma; m = 2; break;
    case 0xF3: if (!second) return Fail(0xC0262584); v = s->rta; m = 1; break;
    case 0x60: v = s->kind == 'v' ? 1 : 3; m = 3; break;
    case 0xB6: v = 3; m = 0xFF; break;
    case 0xC8: v = 5; m = 0xFFFF; break;
    case 0xC9: v = 0x0100; m = 0xFFFF; break;
    case 0xDF: v = 0x0200; m = 0xFFFF; break;
    case 0xD6: v = 1; m = 4; break;
    default: return Fail(0xC0262584);
    }
    *now = v; *max = m;
    if (type) *type = 0;
    Note("%d get %02X = %d of %d", (int)((INT_PTR)h - 0x500), code, v, m);
    return TRUE;
}

BOOL WINAPI SetVCPFeature(HANDLE h, BYTE code, DWORD value)
{
    Sim *s = Of(h);
    int v = (int)value, locked;
    if (!Reach(s, 20)) { Note("%d set %02X = %d lost", (int)((INT_PTR)h - 0x500), code, v); return FALSE; }
    Note("%d set %02X = %d", (int)((INT_PTR)h - 0x500), code, v);
    locked = s->magic >= 2;
    switch (code) {
    case 0x04: Defaults(s); s->busyUntil = GetTickCount64() + 1200; break;
    case 0x10: case 0x12:
        if (s->mode == 0xF0 || (locked && code == 0x12)) break;
        if (s->mode != 6) { s->custom[0] = Light(s, 0); s->custom[1] = Light(s, 1); s->mode = 6; }
        s->custom[code == 0x12] = v > 100 ? 100 : v; break;
    case 0x16: case 0x18: case 0x1A: if (!locked) { s->rgb[(code - 0x16) / 2] = v > 64 ? 64 : v; s->tone = 0; } break;
    case 0x87: if (!locked) s->sharp = v > 25 ? 25 : v; break;
    case 0xDC: if ((v >= 1 && v <= 6) || (v == 0xF0 && s->kind == '2')) s->mode = v; break;
    case 0xE0: if (!locked && v >= 0 && v <= 3) { s->tone = v; if (v) memcpy(s->rgb, tones[v], sizeof(s->rgb)); } break;
    case 0xE8: s->key = v; break;
    case 0xF0: s->magic = v; break;
    case 0xF2: s->gamma = v; break;
    case 0xF3: if (s->kind == '2') s->rta = v; break;
    }
    return TRUE;
}

BOOL WINAPI SaveCurrentSettings(HANDLE h)
{
    Sim *s = Of(h);
    if (!Reach(s, 50)) return FALSE;
    s->saved++;
    Note("%d SAVE", (int)((INT_PTR)h - 0x500));
    return TRUE;
}

static const char *Caps(Sim *s)
{
    return s->kind == '2' ? "(type(LCD)vcp(04 05 08 10 12 16 18 1A 60(1 3) 87 B0(1 2) B6 C6 C8 C9 D6(1 4) DC(1 2 3 4 5 6 F0) DF E8(0 1 2 3 4 5) F0(0 1 2 3) F2 F3 F8 E0(0 1 2 3)))"
        : "(type(LCD)vcp(04 05 08 10 12 16 18 1A 60(1 3) 87 B0(1 2) B6 C6 C8 C9 D6(1 4) DC(1 2 3 4 5 6) DF E8(0 1 2 3 4) F0(0 1 2 3) F2 F8 E0(0 1 2 3)))";
}

BOOL WINAPI GetCapabilitiesStringLength(HANDLE h, DWORD *n)
{
    Sim *s = Of(h);
    if (!Reach(s, 200)) return FALSE;
    *n = (DWORD)strlen(Caps(s)) + 1;
    return TRUE;
}

BOOL WINAPI CapabilitiesRequestAndCapabilitiesReply(HANDLE h, char *t, DWORD n)
{
    Sim *s = Of(h);
    if (!Reach(s, 400) || n < strlen(Caps(s)) + 1) return FALSE;
    strcpy(t, Caps(s));
    return TRUE;
}

BOOL WINAPI GetNumberOfPhysicalMonitorsFromHMONITOR(HMONITOR m, DWORD *n) { *n = 1; return (INT_PTR)m >= 0x7000; }
BOOL WINAPI GetPhysicalMonitorsFromHMONITOR(HMONITOR m, DWORD n, PMPACKED *p)
{
    if (n < 1) return FALSE;
    p[0].h = (HANDLE)((INT_PTR)m - 0x7000 + 0x500);
    lstrcpyW(p[0].text, L"Generic PnP Monitor");
    return TRUE;
}
BOOL WINAPI DestroyPhysicalMonitor(HANDLE h) { (void)h; return TRUE; }
BOOL WINAPI DestroyPhysicalMonitors(DWORD n, PMPACKED *p) { (void)n; (void)p; return TRUE; }

// --- what user32 and advapi32 would say about these displays ------------------------------------------------------

static BOOL (WINAPI *realInfo)(HMONITOR, MONITORINFO *);
static LSTATUS (WINAPI *realReg)(HKEY, LPCWSTR, LPCWSTR, DWORD, LPDWORD, PVOID, LPDWORD);

static BOOL WINAPI MyEnum(HDC dc, LPCRECT clip, MONITORENUMPROC f, LPARAM p)
{
    RECT r = { 0, 0, 0, 0 };
    (void)dc; (void)clip;
    if (!firstLook) firstLook = GetTickCount64();
    Note("look");
    if (GetTickCount64() < firstLook + hidden) return TRUE;
    for (int i = count - 1; i >= 0; i--)                    // Windows does not sort them either
        if (!f((HMONITOR)(INT_PTR)(0x7000 + i), NULL, &r, p)) return FALSE;
    return TRUE;
}

static BOOL WINAPI MyInfo(HMONITOR m, MONITORINFO *mi)
{
    INT_PTR i = (INT_PTR)m - 0x7000;
    if (i < 0 || i >= count) return realInfo(m, mi);
    RECT r = { (LONG)i * 1280, 0, (LONG)i * 1280 + 1280, 1024 };
    mi->rcMonitor = mi->rcWork = r;
    mi->dwFlags = i == 0;
    if (mi->cbSize >= sizeof(MONITORINFOEXW)) wsprintfW(((MONITORINFOEXW *)mi)->szDevice, L"\\\\.\\DISPLAY%d", (int)i + 1);
    return TRUE;
}

static HMONITOR WINAPI MyFromWindow(HWND w, DWORD flags)
{
    RECT r;
    (void)flags;
    GetWindowRect(w, &r);
    int i = (r.left + r.right) / 2 / 1280;
    return (HMONITOR)(INT_PTR)(0x7000 + (i < 0 ? 0 : i >= count ? count - 1 : i));
}

static BOOL WINAPI MyDevices(LPCWSTR dev, DWORD n, DISPLAY_DEVICEW *d, DWORD flags)
{
    int i = dev ? _wtoi(dev + 11) - 1 : -1;
    (void)flags;
    if (i < 0 || i >= count || n > 1) return FALSE;
    d->StateFlags = n == 1 ? DISPLAY_DEVICE_ACTIVE : 0;     // an inactive entry first, as Windows 11 has them
    lstrcpyW(d->DeviceString, L"Generic PnP Monitor");
    wsprintfW(d->DeviceID, L"\\\\?\\DISPLAY#%s#5&1f2e3d&0&UID%d#{e6f07b5f-ee97-4a90-b076-33f57bf4eaa7}",
              sim[i].kind == 'x' ? L"GSM5678" : sim[i].kind == 'v' || sim[i].kind == '1' ? L"SAM0247" : L"SAM0248", 4352 + i);
    return TRUE;
}

static LSTATUS WINAPI MyReg(HKEY k, LPCWSTR sub, LPCWSTR name, DWORD f, LPDWORD t, PVOID data, LPDWORD size)
{
    if (name && !lstrcmpW(name, L"EDID") && data) {
        BYTE e[128] = { 0, 255, 255, 255, 255, 255, 255, 0, 0x4C, 0x2D, 0x48, 0x02, 0x34, 0x32, 0x43, 0x41, 46, 17, 1, 3 };
        int v = wcsstr(sub, L"SAM0247") != NULL;
        e[10] = v ? 0x47 : 0x48;
        e[20] = v ? 0x0E : 0x80;
        e[93] = 0xFC; memcpy(e + 95, "SyncMaster\n  ", 13);
        e[111] = 0xFF; memcpy(e + 113, "HA1P400123\n  ", 13);
        if (wcsstr(sub, L"GSM")) e[8] = 0x1E;
        memcpy(data, e, 128); *size = 128;
        return 0;
    }
    return realReg(k, sub, name, f, t, data, size);
}

static void Patch(const char *name, void *mine, void **real)
{
    BYTE *b = (BYTE *)GetModuleHandleW(NULL);
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(b + ((IMAGE_DOS_HEADER *)b)->e_lfanew);
    IMAGE_IMPORT_DESCRIPTOR *d = (IMAGE_IMPORT_DESCRIPTOR *)(b + nt->OptionalHeader.DataDirectory[1].VirtualAddress);
    for (; d->Name; d++) {
        IMAGE_THUNK_DATA *names = (IMAGE_THUNK_DATA *)(b + d->OriginalFirstThunk), *slots = (IMAGE_THUNK_DATA *)(b + d->FirstThunk);
        for (; names->u1.AddressOfData; names++, slots++) {
            DWORD old;
            if ((names->u1.Ordinal >> 63) || strcmp(((IMAGE_IMPORT_BY_NAME *)(b + names->u1.AddressOfData))->Name, name))
                continue;
            if (real) *real = GetProcAddress(GetModuleHandleA((char *)b + d->Name), name);
            VirtualProtect(slots, sizeof(*slots), PAGE_READWRITE, &old);
            slots->u1.Function = (ULONGLONG)mine;
            VirtualProtect(slots, sizeof(*slots), old, &old);
        }
    }
}

BOOL WINAPI DllMain(HINSTANCE i, DWORD why, LPVOID r)
{
    (void)i; (void)r;
    if (why == DLL_PROCESS_ATTACH) {
        char t[32] = "";
        InitializeCriticalSection(&cs);
        t0 = GetTickCount64();
        srand(1);
        if (!GetEnvironmentVariableA("SIM", t, 32)) strcpy(t, "22");
        for (count = 0; t[count] && t[count] != 'n' && count < 4; count++) {
            sim[count].kind = t[count];
            Defaults(&sim[count]);
        }
        if (count > 1) { sim[1].custom[0] = 40; sim[1].mode = 1; }
        if (GetEnvironmentVariableA("SIM_ERRORS", t, 32)) errors = atoi(t);
        if (GetEnvironmentVariableA("SIM_SILENT", t, 32)) silent = atoi(t);
        if (GetEnvironmentVariableA("SIM_HIDDEN", t, 32)) hidden = atoi(t);
        GetEnvironmentVariableA("SIM_LOG", logName, 300);
        Patch("EnumDisplayMonitors", MyEnum, NULL);
        Patch("GetMonitorInfoW", MyInfo, (void **)&realInfo);
        Patch("EnumDisplayDevicesW", MyDevices, NULL);
        if (count) Patch("MonitorFromWindow", MyFromWindow, NULL);
        Patch("RegGetValueW", MyReg, (void **)&realReg);
    }
    return TRUE;
}
