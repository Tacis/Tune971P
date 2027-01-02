#include "report.h"
#include "resource.h"
#include "text.h"
#include "util.h"
#include <physicalmonitorenumerationapi.h>
#include <lowlevelmonitorconfigurationapi.h>
#include <cstdarg>
#include <cwchar>

static const wchar_t *Say(const wchar_t *english, const wchar_t *ukrainian)
{
    return g_language == English ? english : ukrainian;
}

static std::wstring Line(const wchar_t *format, ...)
{
    wchar_t buf[512];
    va_list args;
    va_start(args, format);
    int n = _vsnwprintf(buf, 511, format, args);
    va_end(args);
    buf[n < 0 || n > 511 ? 511 : n] = 0;
    return std::wstring(buf) + L"\r\n";
}

static const size_t Column = 14;

// The name of something, and what it is
static std::wstring Row(const wchar_t *english, const wchar_t *ukrainian, const std::wstring &text)
{
    std::wstring s = Say(english, ukrainian);
    s.resize(s.size() < Column ? Column : s.size() + 1, L' ');
    return s + text + L"\r\n";
}

static const wchar_t *CodeName(int code)
{
    static const struct { int code; const wchar_t *name[2]; } names[] = {
        { 0x02, { L"new control value", L"нове значення" } },
        { 0x04, { L"factory reset", L"заводські налаштування" } },
        { 0x05, { L"reset brightness and contrast", L"скинути яскравість і контраст" } },
        { 0x08, { L"reset colors", L"скинути кольори" } },
        { 0x0E, { L"clock (coarse)", L"частота (грубо)" } },
        { 0x10, { L"brightness", L"яскравість" } },
        { 0x12, { L"contrast", L"контраст" } },
        { 0x16, { L"red", L"червоний" } },
        { 0x18, { L"green", L"зелений" } },
        { 0x1A, { L"blue", L"синій" } },
        { 0x1E, { L"auto adjust", L"автоналаштування" } },
        { 0x20, { L"horizontal position", L"положення по горизонталі" } },
        { 0x30, { L"vertical position", L"положення по вертикалі" } },
        { 0x3E, { L"phase (fine)", L"фаза (точно)" } },
        { 0x60, { L"input, 1 = VGA, 3 = DVI", L"вхід, 1 = VGA, 3 = DVI" } },
        { 0x87, { L"sharpness", L"різкість" } },
        { 0xAC, { L"horizontal frequency", L"частота рядків" } },
        { 0xAE, { L"vertical frequency, 0.01 Hz", L"частота кадрів, 0,01 Гц" } },
        { 0xB0, { L"store / restore settings", L"зберегти / відновити налаштування" } },
        { 0xB6, { L"display technology, 3 = LCD", L"технологія екрана, 3 = LCD" } },
        { 0xC0, { L"hours of use", L"години роботи" } },
        { 0xC6, { L"application enable key", L"ключ для програм" } },
        { 0xC8, { L"maker of the controller chip", L"виробник чипа" } },
        { 0xC9, { L"firmware level", L"версія прошивки" } },
        { 0xCC, { L"language of the menu", L"мова меню" } },
        { 0xD6, { L"power", L"живлення" } },
        { 0xDC, { L"MagicBright", L"MagicBright" } },
        { 0xDF, { L"MCCS version", L"версія MCCS" } },
        { 0xE0, { L"color tone", L"відтінок" } },
        { 0xE1, { L"power", L"живлення" } },
        { 0xE2, { L"automatic input", L"автоматичний вибір входу" } },
        { 0xE8, { L"button on the stand", L"кнопка на підставці" } },
        { 0xF0, { L"MagicColor", L"MagicColor" } },
        { 0xF2, { L"gamma", L"гама" } },
        { 0xF3, { L"fast response (RTA)", L"швидкий відгук (RTA)" } },
        { 0xF5, { L"menu lock", L"блокування меню" } },
        { 0xF8, { L"rotation", L"поворот" } } };
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++)
        if (names[i].code == code)
            return names[i].name[g_language];
    return L"";
}

// The numbers in the MCCS standard for code C8
static const wchar_t *ChipMaker(int number)
{
    static const wchar_t *const names[] = { L"", L"Conexant", L"Genesis", L"Macronix", L"MRT", L"Mstar", L"Myson", L"Philips",
        L"PixelWorks", L"RealTek", L"Sage", L"Silicon Image", L"SmartASIC", L"STMicroelectronics", L"Topro", L"Trumpion", L"Welltrend",
        L"Samsung", L"Novatek", L"STK" };
    return number > 0 && number < (int)(sizeof(names) / sizeof(names[0])) ? names[number] : L"";
}

static std::wstring DescribeEdid(const std::vector<BYTE> &e)
{
    if (e.size() < 128)
        return Row(L"EDID", L"EDID", Say(L"not available", L"недоступний"));
    std::wstring s;
    s += Row(L"Made", L"Виготовлено", Fmt(Say(L"week %d of %d", L"%d-й тиждень %d року"), e[16], 1990 + e[17]));
    s += Row(L"Serial", L"Серійний №", Fmt(L"%lu", (unsigned long)(e[12] | e[13] << 8 | e[14] << 16 | (unsigned long)e[15] << 24)));
    for (int i = 54; i <= 108; i += 18)
        if (!e[i] && !e[i + 1] && (e[i + 3] == 0xFC || e[i + 3] == 0xFF)) {
            std::wstring text;
            for (int k = i + 5; k < i + 18 && e[k] != '\n'; k++)
                text += e[k] < 32 || e[k] > 126 ? L'?' : (wchar_t)e[k];
            s += e[i + 3] == 0xFC ? Row(L"Name", L"Назва", text) : Row(L"Number", L"Номер", text);
        }
    s += L"EDID\r\n";
    for (size_t i = 0; i < e.size(); i += 16) {
        std::wstring row(Column - 1, L' ');
        for (size_t k = i; k < i + 16 && k < e.size(); k++)
            row += Fmt(L" %02X", e[k]);
        s += row + L"\r\n";
    }
    return s;
}

std::wstring InterviewTitle()
{
    return Line(Say(APP_TITLE L" " APP_VERSION L", what the monitors say", APP_TITLE L" " APP_VERSION L", що кажуть монітори")) + L"\r\n";
}

std::wstring NoMonitors()
{
    return Line(Say(L"Windows reports no monitors.", L"Windows не бачить жодного монітора."));
}

std::wstring Interview(const Display &d, const volatile LONG *stop)
{
    std::wstring s;
    s += Row(L"Monitor", L"Монітор", d.id + (d.Is971P() ? L" = Samsung SyncMaster 971P" : L""));
    s += Row(L"Connected", L"Під'єднано", (d.Analog() ? L"VGA" : Say(L"digital", L"цифровий вхід")) + (L", " + d.adapter));
    s += Row(L"Instance", L"Екземпляр", d.instance);
    s += Row(L"Desktop", L"Стільниця", Fmt(Say(L"%ld x %ld at %ld, %ld", L"%ld x %ld, зліва %ld, згори %ld"),
                                           d.place.right - d.place.left, d.place.bottom - d.place.top, d.place.left, d.place.top));
    s += DescribeEdid(d.edid);
    if (!d.handle)
        return s + Line(Say(L"Windows offers no way to talk to this monitor.", L"Windows не дає змоги спілкуватися з цим монітором."));

    const std::wstring indent(Column, L' ');
    DWORD length = 0;
    bool caps = false;
    s += Line(Say(L"Says it can do", L"Каже, що вміє"));
    for (int attempt = 0; attempt < 3 && !caps && !*stop; attempt++) {
        if (GetCapabilitiesStringLength(d.handle, &length) && length && length < 65536) {
            std::vector<char> text(length + 1, 0);
            caps = CapabilitiesRequestAndCapabilitiesReply(d.handle, &text[0], length) != FALSE;
            if (caps) {
                s += indent;
                for (size_t i = 0; text[i]; i++)
                    s += text[i] < 32 || text[i] > 126 ? L'?' : (wchar_t)text[i];
                s += L"\r\n";
            }
        }
        Sleep(100);
    }
    const wchar_t *silence = Say(L"no answer, error %08lX", L"немає відповіді, помилка %08lX");
    if (!caps)
        s += indent + Line(silence, GetLastError());

    s += Row(L"Settings", L"Налаштування", Say(L"code, value, maximum", L"код, значення, максимум"));
    int answers = 0, silent = 0;
    for (int code = 0; code < 256 && !*stop; code++) {
        int value = 0, maximum = 0;
        DWORD error = 0;
        Answer a = ReadCode(d.handle, (BYTE)code, value, maximum, &error);
        if (a == Answered) {
            const wchar_t *extra = code == 0xC8 ? ChipMaker(value & 0xFF) : L"";
            s += indent + Line(L"%02X  %5d  %5d   %ls%ls%ls", code, value, maximum, CodeName(code), *extra ? L": " : L"", extra);
            answers++;
            silent = 0;
        } else if (a == NoAnswer) {
            s += indent + Line(L"%02X  %ls   %ls", code, Fmt(silence, error).c_str(), CodeName(code));
            if (++silent == 12 && !answers) {       // nobody there: do not spend minutes on it
                s += indent + Line(Say(L"The monitor does not answer at all.", L"Монітор зовсім не відповідає."));
                break;
            }
        }
    }
    return s;
}
