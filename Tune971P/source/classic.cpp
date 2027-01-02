#include "classic.h"
#include <windowsx.h>
#include <dwmapi.h>
#ifdef _MSC_VER
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "dwmapi.lib")
#endif

namespace classic
{

static HINSTANCE g_instance;
static const WORD SliderMoved = 0x100;          // sent like BN_CLICKED
const wchar_t WindowClass[] = L"Tune971PWindow";
static const wchar_t ButtonClass[] = L"Tune971PButton", MenuClass[] = L"Tune971PMenu", SliderClass[] = L"Tune971PSlider";

int DpiOf(HWND window)
{
    typedef UINT (WINAPI *Function)(HWND);
    static const Function function = (Function)(void *)GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow");
    if (function)
        return (int)function(window);
    HDC dc = GetDC(NULL);                       // Windows 8.1 and older have only one for the whole desktop
    int dpi = GetDeviceCaps(dc, LOGPIXELSX);
    ReleaseDC(NULL, dc);
    return dpi;
}

// ---------------------------------------------------------------------------------------------
// Drawing

void Fill(HDC dc, int x, int y, int w, int h, COLORREF color)
{
    RECT r = { x, y, x + w, y + h };
    SetBkColor(dc, color);
    ExtTextOutW(dc, 0, 0, ETO_OPAQUE, &r, NULL, 0, NULL);
}

// One frame of px pixels; r is made smaller by it.
static void Frame(HDC dc, RECT &r, COLORREF topLeft, COLORREF bottomRight, int px)
{
    int w = r.right - r.left, h = r.bottom - r.top;
    Fill(dc, r.left, r.top, w - px, px, topLeft);
    Fill(dc, r.left, r.top, px, h - px, topLeft);
    Fill(dc, r.left, r.bottom - px, w, px, bottomRight);
    Fill(dc, r.right - px, r.top, px, h, bottomRight);
    InflateRect(&r, -px, -px);
}

void Raised(HDC dc, RECT r, int px)
{
    Frame(dc, r, White, DarkShadow, px);
    Frame(dc, r, Face, Shadow, px);
}

void Sunken(HDC dc, RECT r, int px)
{
    Frame(dc, r, Shadow, White, px);
    Frame(dc, r, DarkShadow, Face, px);
}

void SunkenThin(HDC dc, RECT r, int px)
{
    Frame(dc, r, Shadow, White, px);
}

void Text(HDC dc, RECT r, const std::wstring &text, HFONT font, COLORREF color, UINT format)
{
    HGDIOBJ old = SelectObject(dc, font);
    SetTextColor(dc, color);
    SetBkMode(dc, TRANSPARENT);
    DrawTextW(dc, text.c_str(), (int)text.size(), &r, format | DT_NOPREFIX);
    SelectObject(dc, old);
}

static SIZE TextSize(HDC dc, const std::wstring &text, HFONT font)
{
    SIZE s = { 0, 0 };
    HGDIOBJ old = SelectObject(dc, font);
    GetTextExtentPoint32W(dc, text.c_str(), (int)text.size(), &s);
    SelectObject(dc, old);
    return s;
}

void GroupBox(HDC dc, RECT r, const wchar_t *title, HFONT font, int px)
{
    SIZE s = TextSize(dc, title, font);
    RECT line = r;
    line.top += s.cy / 2;
    RECT inner = line;
    Frame(dc, inner, Shadow, White, px);        // outer line: dark above, light below ...
    RECT second = line;
    InflateRect(&second, -px, -px);
    Frame(dc, second, White, Shadow, px);       // ... and the other way round inside: an etched line
    int gap = s.cx / (int)(wcslen(title) ? wcslen(title) : 1) / 2;
    RECT t = { r.left + s.cy * 2 / 3, r.top, r.left + s.cy * 2 / 3 + s.cx, r.top + s.cy };
    Fill(dc, t.left - gap, t.top, s.cx + 2 * gap, s.cy, Face);
    Text(dc, t, title, font, Black, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_NOCLIP);
}

void MessageIcon(HDC dc, int x, int y, int size, BoxIcon icon)
{
    HBRUSH brush = CreateSolidBrush(icon == WarningIcon ? RGB(255, 222, 0) : White);
    HPEN pen = CreatePen(PS_SOLID, size > 40 ? 2 : 1, Black);
    HGDIOBJ oldBrush = SelectObject(dc, brush), oldPen = SelectObject(dc, pen);
    if (icon == WarningIcon) {
        POINT p[3] = { { x + size / 2, y + 1 }, { x + size - 1, y + size - 3 }, { x, y + size - 3 } };
        Polygon(dc, p, 3);
    } else {
        Ellipse(dc, x, y, x + size, y + size);
    }
    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);
    DeleteObject(brush);
    DeleteObject(pen);
    HFONT f = CreateFontW(-size * 3 / 4, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, DEFAULT_QUALITY, 0, L"Tahoma");
    RECT r = { x, y + (icon == WarningIcon ? size / 8 : 0), x + size, y + size };
    Text(dc, r, icon == QuestionIcon ? L"?" : icon == InfoIcon ? L"i" : L"!", f,
         icon == WarningIcon ? Black : RGB(0, 0, 160), DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOCLIP);
    DeleteObject(f);
}

static COLORREF Mix(COLORREF a, COLORREF b, int percentB)
{
    return RGB((GetRValue(a) * (100 - percentB) + GetRValue(b) * percentB) / 100,
               (GetGValue(a) * (100 - percentB) + GetGValue(b) * percentB) / 100,
               (GetBValue(a) * (100 - percentB) + GetBValue(b) * percentB) / 100);
}

// ---------------------------------------------------------------------------------------------
// Window

LRESULT CALLBACK WindowProc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    Window *self = (Window *)GetWindowLongPtrW(h, GWLP_USERDATA);
    if (m == WM_NCCREATE) {
        self = (Window *)((CREATESTRUCTW *)l)->lpCreateParams;
        self->hwnd = h;
        SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)self);
    }
    if (!self)
        return DefWindowProcW(h, m, w, l);
    LRESULT r = self->OnMessage(m, w, l);
    if (m == WM_NCDESTROY) {
        SetWindowLongPtrW(h, GWLP_USERDATA, 0);
        self->hwnd = NULL;
    }
    return r;
}

Window::Window()
    : hwnd(NULL), dpi(96), font(NULL), bold(NULL), large(NULL), width(100), height(100), hasMinimize(false),
      active(false), hot(-1), pressed(-1), defaultId(0), modalDone(false), modalResult(0)
{
}

Window::~Window()
{
    if (hwnd)
        DestroyWindow(hwnd);
    DeleteObject(font);
    DeleteObject(bold);
    DeleteObject(large);
}

bool Window::Create(HWND owner, const wchar_t *title, int w, int h, bool minimizeButton, DWORD exStyle)
{
    width = w;
    height = h;
    hasMinimize = minimizeButton;
    DWORD style = WS_POPUP | WS_SYSMENU | WS_CLIPCHILDREN | (minimizeButton ? WS_MINIMIZEBOX : 0);
    // Placed on the monitor of the owner first, to learn its dpi
    RECT o = { 0, 0, 0, 0 };
    if (owner)
        GetWindowRect(owner, &o);
    if (!CreateWindowExW(exStyle, WindowClass, title, style, o.left, o.top, 10, 10, owner, NULL, g_instance, this))
        return false;
    int square = 1;     // DWMWCP_DONOTROUND: no round corners from Windows 11
    DwmSetWindowAttribute(hwnd, 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */, &square, sizeof(square));
    SetDpi(DpiOf(hwnd));
    SIZE s = OuterSize(dpi);
    SetWindowPos(hwnd, NULL, 0, 0, s.cx, s.cy, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    return true;
}

SIZE Window::OuterSize(int forDpi) const
{
    int px = (forDpi + 24) / 96 < 1 ? 1 : (forDpi + 24) / 96, border = px * 2 + 1;
    SIZE s = { MulDiv(width, forDpi, 96) + 2 * border, MulDiv(height, forDpi, 96) + MulDiv(18, forDpi, 96) + 2 * border };
    return s;
}

void Window::Resize(int w, int h)
{
    width = w;
    height = h;
    SIZE s = OuterSize(dpi);
    SetWindowPos(hwnd, NULL, 0, 0, s.cx, s.cy, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
}

RECT Window::R(int x, int y, int w, int h) const
{
    RECT r = { S(x), S(y), S(x + w), S(y + h) };
    return r;
}

void Window::SetDpi(int newDpi)
{
    dpi = newDpi;
    DeleteObject(font);
    DeleteObject(bold);
    DeleteObject(large);
    // Small text without smoothing at normal size, as Windows 2000 did it; with ClearType on dense screens.
    // Large text is always smoothed.
    BYTE quality = dpi <= 120 ? NONANTIALIASED_QUALITY : CLEARTYPE_QUALITY;
    font = CreateFontW(-MulDiv(8, dpi, 72), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, quality, 0, L"Tahoma");
    bold = CreateFontW(-MulDiv(8, dpi, 72), 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, quality, 0, L"Tahoma");
    large = CreateFontW(-MulDiv(12, dpi, 72), 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Tahoma");
    for (size_t i = 0; i < children.size(); i++) {
        const Child &c = children[i];
        SetWindowPos(c.hwnd, NULL, Border() + S(c.x), Border() + Caption() + S(c.y), S(c.w), S(c.h), SWP_NOZORDER | SWP_NOACTIVATE);
        InvalidateRect(c.hwnd, NULL, FALSE);
    }
}

HWND Window::AddSlider(int id, int x, int y, int w, int h)
{
    HWND s = CreateWindowExW(0, SliderClass, L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 0, 0, 0, 0, hwnd,
                             (HMENU)(INT_PTR)id, g_instance, NULL);
    Child c = { s, x, y, w, h };
    children.push_back(c);
    SetDpi(dpi);
    return s;
}

void Window::Place(HWND child, int x, int y, bool show)
{
    for (size_t i = 0; i < children.size(); i++) {
        Child &c = children[i];
        if (c.hwnd != child)
            continue;
        bool shown = (GetWindowLongW(child, GWL_STYLE) & WS_VISIBLE) != 0;
        if (c.x == x && c.y == y && shown == show)
            return;
        c.x = x;
        c.y = y;
        SetWindowPos(child, NULL, Border() + S(x), Border() + Caption() + S(y), S(c.w), S(c.h),
                     SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOCOPYBITS | (show ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));
        InvalidateRect(child, NULL, FALSE);
    }
}

HWND Window::AddButton(int id, const wchar_t *text, ButtonKind kind, int x, int y, int w, int h)
{
    HWND b = CreateWindowExW(0, ButtonClass, text, WS_CHILD | WS_VISIBLE | WS_TABSTOP, 0, 0, 0, 0, hwnd,
                             (HMENU)(INT_PTR)id, g_instance, (void *)(INT_PTR)kind);
    Child c = { b, x, y, w, h };
    children.push_back(c);
    SetDpi(dpi);
    return b;
}

RECT Window::CaptionButton(int index) const
{
    RECT c;
    GetClientRect(hwnd, &c);
    int w = S(16), h = S(14), b = Border(), y = b + (Caption() - h) / 2;
    int right = c.right - b - S(2) - (index == 1 ? w + S(2) : 0);
    RECT r = { right - w, y, right, y + h };
    return r;
}

int Window::ButtonAt(POINT p) const
{
    for (int i = 0; i < (hasMinimize ? 2 : 1); i++) {
        RECT r = CaptionButton(i);
        if (PtInRect(&r, p))
            return i;
    }
    return -1;
}

void Window::PaintFrame(HDC dc, int w, int h)
{
    int px = Px(), b = Border(), cap = Caption();
    RECT r = { 0, 0, w, h };
    Fill(dc, 0, 0, w, h, Face);
    Frame(dc, r, Face, DarkShadow, px);
    Frame(dc, r, White, Shadow, px);

    // Title bar, from left to right in 64 steps
    COLORREF from = active ? RGB(10, 36, 106) : RGB(128, 128, 128), to = active ? RGB(166, 202, 240) : RGB(192, 192, 192);
    int cw = w - 2 * b;
    for (int i = 0; i < 64; i++) {
        int x0 = cw * i / 64, x1 = cw * (i + 1) / 64;
        Fill(dc, b + x0, b, x1 - x0, cap, Mix(from, to, i * 100 / 63));
    }
    int x = b + S(3);
    int iconSize = S(16) > cap ? cap : S(16);
    if (HICON icon = TitleIcon(iconSize)) {
        DrawIconEx(dc, x, b + (cap - iconSize) / 2, icon, iconSize, iconSize, 0, NULL, DI_NORMAL);
        x += iconSize + S(3);
    }
    wchar_t title[128];
    GetWindowTextW(hwnd, title, 128);
    RECT t = { x, b, CaptionButton(hasMinimize ? 1 : 0).left - S(4), b + cap };
    Text(dc, t, title, bold, active ? White : Face, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

    for (int i = 0; i < (hasMinimize ? 2 : 1); i++) {
        RECT q = CaptionButton(i);
        bool down = pressed == i && hot == i;
        Fill(dc, q.left, q.top, q.right - q.left, q.bottom - q.top, Face);
        if (down) {
            RECT e = q;
            Frame(dc, e, DarkShadow, White, px);
            Frame(dc, e, Shadow, Face, px);
        } else {
            Raised(dc, q, px);
        }
        int push = down ? px : 0;
        if (i == 0) {
            int n = S(7), g = S(8), th = S(2) < 2 ? 2 : S(2);
            int gx = (q.left + q.right - g) / 2 + push, gy = (q.top + q.bottom - n) / 2 + push - (n % 2 ? 0 : px);
            for (int row = 0; row < n; row++) {
                int a = row * (g - th) / (n - 1);
                Fill(dc, gx + a, gy + row, th, 1, Black);
                Fill(dc, gx + g - th - a, gy + row, th, 1, Black);
            }
        } else {
            Fill(dc, q.left + S(4) + push, q.bottom - S(5) + push, S(6), S(2) < 2 ? 2 : S(2), Black);
        }
    }
}

LRESULT Window::OnMessage(UINT m, WPARAM w, LPARAM l)
{
    LRESULT result = 0;
    if (Message(m, w, l, result))
        return result;

    switch (m) {
    case WM_ERASEBKGND:
        return 1;

    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        RECT c;
        GetClientRect(hwnd, &c);
        HDC mem = CreateCompatibleDC(dc);
        HBITMAP bmp = CreateCompatibleBitmap(dc, c.right, c.bottom);
        HGDIOBJ old = SelectObject(mem, bmp);
        PaintFrame(mem, c.right, c.bottom);
        SetViewportOrgEx(mem, Border(), Border() + Caption(), NULL);
        Paint(mem);
        SetViewportOrgEx(mem, 0, 0, NULL);
        BitBlt(dc, 0, 0, c.right, c.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old);
        DeleteObject(bmp);
        DeleteDC(mem);
        EndPaint(hwnd, &ps);
        return 0;
    }

    case WM_NCACTIVATE:
        active = w != 0;
        Redraw();
        return DefWindowProcW(hwnd, m, w, -1);

    case WM_ACTIVATE:
        if (LOWORD(w) != WA_INACTIVE && !GetFocus())
            SetFocus(hwnd);
        break;

    case WM_NCHITTEST: {
        POINT p = { GET_X_LPARAM(l), GET_Y_LPARAM(l) };
        ScreenToClient(hwnd, &p);
        return p.y < Border() + Caption() && ButtonAt(p) < 0 ? HTCAPTION : HTCLIENT;    // the title bar moves the window
    }

    case WM_NCLBUTTONDBLCLK:
        return 0;

    case WM_LBUTTONDOWN: {
        POINT p = { GET_X_LPARAM(l), GET_Y_LPARAM(l) };
        pressed = hot = ButtonAt(p);
        if (pressed >= 0) {
            SetCapture(hwnd);
            Redraw();
        }
        return 0;
    }

    case WM_MOUSEMOVE:
        if (pressed >= 0) {
            POINT p = { GET_X_LPARAM(l), GET_Y_LPARAM(l) };
            int now = ButtonAt(p);
            if (now != hot) {
                hot = now;
                Redraw();
            }
        }
        return 0;

    case WM_LBUTTONUP:
        if (pressed >= 0) {
            int done = pressed == hot ? pressed : -1;
            pressed = hot = -1;
            ReleaseCapture();
            Redraw();
            if (done == 0)
                SendMessageW(hwnd, WM_CLOSE, 0, 0);
            else if (done == 1)
                MinimizeClicked();
        }
        return 0;

    case WM_CAPTURECHANGED:
        if (pressed >= 0) {
            pressed = hot = -1;
            Redraw();
        }
        return 0;

    case WM_SYSCOMMAND:
        if ((w & 0xFFF0) == SC_MINIMIZE) {
            MinimizeClicked();
            return 0;
        }
        break;

    case WM_CLOSE:
        CloseClicked();
        return 0;

    case WM_COMMAND:
        if (LOWORD(w) == IDCANCEL && l == 0) {          // Esc
            if (!hasMinimize)
                CloseClicked();
        } else if (HIWORD(w) == SliderMoved) {
            Slid(LOWORD(w));
        } else if (HIWORD(w) == BN_CLICKED) {
            Command(LOWORD(w));
        }
        return 0;

    case DM_GETDEFID:
        return defaultId ? MAKELRESULT(defaultId, DC_HASDEFID) : 0;

    case WM_GETDPISCALEDSIZE:
        *(SIZE *)l = OuterSize((int)w);
        return TRUE;

    case WM_DPICHANGED: {
        const RECT *r = (const RECT *)l;
        SetDpi(HIWORD(w));
        SIZE s = OuterSize(dpi);
        SetWindowPos(hwnd, NULL, r->left, r->top, s.cx, s.cy, SWP_NOZORDER | SWP_NOACTIVATE);
        SetDpi(dpi);
        Redraw();
        return 0;
    }
    }
    return DefWindowProcW(hwnd, m, w, l);
}

void Window::Show(HWND nextTo, bool activate)
{
    RECT r, o;
    GetWindowRect(hwnd, &r);
    HMONITOR mon = MonitorFromWindow(nextTo ? nextTo : hwnd, nextTo ? MONITOR_DEFAULTTONEAREST : MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi;
    mi.cbSize = sizeof(mi);
    GetMonitorInfoW(mon, &mi);
    o = mi.rcWork;
    if (nextTo && IsWindowVisible(nextTo) && !IsIconic(nextTo))
        GetWindowRect(nextTo, &o);
    int w = r.right - r.left, h = r.bottom - r.top;
    int x = (o.left + o.right - w) / 2, y = (o.top + o.bottom - h) / 2;
    if (x + w > mi.rcWork.right) x = mi.rcWork.right - w;
    if (y + h > mi.rcWork.bottom) y = mi.rcWork.bottom - h;
    if (x < mi.rcWork.left) x = mi.rcWork.left;
    if (y < mi.rcWork.top) y = mi.rcWork.top;
    SetWindowPos(hwnd, NULL, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    if (!activate) {
        ShowWindow(hwnd, SW_SHOWNOACTIVATE);
        return;
    }
    ShowWindow(hwnd, SW_SHOW);
    SetForegroundWindow(hwnd);
    HWND first = GetNextDlgTabItem(hwnd, NULL, FALSE);
    if (defaultId && GetDlgItem(hwnd, defaultId))
        first = GetDlgItem(hwnd, defaultId);
    if (first)
        SetFocus(first);
}

int Window::RunModal(HWND owner)
{
    bool ownerEnabled = owner && IsWindowEnabled(owner);
    if (ownerEnabled)
        EnableWindow(owner, FALSE);
    modalDone = false;
    modalResult = 0;
    Show(owner);
    MSG msg;
    bool quit = false;
    while (!modalDone && hwnd) {
        BOOL got = GetMessageW(&msg, NULL, 0, 0);
        if (got <= 0) {
            quit = got == 0;
            break;
        }
        if (!TranslateDialogKeys(&msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    if (ownerEnabled)
        EnableWindow(owner, TRUE);
    if (hwnd)
        DestroyWindow(hwnd);
    if (owner && IsWindowVisible(owner))
        SetForegroundWindow(owner);
    if (quit)
        PostQuitMessage((int)msg.wParam);
    return modalResult;
}

void Window::EndModal(int result)
{
    modalResult = result;
    modalDone = true;
    PostMessageW(hwnd, WM_NULL, 0, 0);
}

bool TranslateDialogKeys(MSG *msg)
{
    HWND top = msg->hwnd ? GetAncestor(msg->hwnd, GA_ROOT) : NULL;
    wchar_t name[32];
    if (!top || !GetClassNameW(top, name, 32) || wcscmp(name, WindowClass) != 0)
        return false;
    return IsDialogMessageW(top, msg) != FALSE;
}

// ---------------------------------------------------------------------------------------------
// Buttons, check boxes, radio buttons

struct ButtonState
{
    ButtonKind kind;
    bool checked, held, inside;
};

static void DrawLabel(HDC dc, RECT r, const wchar_t *text, HFONT font, bool enabled, UINT format, int px)
{
    if (!enabled) {                     // grey text with a white shade: the classic "engraved" look
        RECT s = r;
        OffsetRect(&s, px, px);
        Text(dc, s, text, font, White, format);
    }
    Text(dc, r, text, font, enabled ? Black : Shadow, format);
}

static void PaintButton(HWND h, HDC dc, const ButtonState &b, Window *parent, HFONT font, int dpi, int px)
{
    RECT r;
    GetClientRect(h, &r);
    wchar_t text[256];
    GetWindowTextW(h, text, 256);
    bool enabled = IsWindowEnabled(h) != FALSE, focus = GetFocus() == h, down = b.held && b.inside;
    Fill(dc, 0, 0, r.right, r.bottom, Face);

    if (b.kind == DropList) {
        Fill(dc, 0, 0, r.right, r.bottom, enabled ? White : Face);
        Sunken(dc, r, px);
        RECT in = r, q;
        InflateRect(&in, -2 * px, -2 * px);
        q = in;
        q.left = q.right - MulDiv(16, dpi, 96);
        Fill(dc, q.left, q.top, q.right - q.left, q.bottom - q.top, Face);
        if (down)
            Frame(dc, q, Shadow, Shadow, px);
        else
            Raised(dc, q, px);
        int n = MulDiv(4, dpi, 96), push = down ? px : 0;
        int x = (q.left + q.right - 2 * n + 1) / 2 + push, y = (q.top + q.bottom - n) / 2 + push;
        for (int i = 0; i < n; i++)
            Fill(dc, x + i, y + i, 2 * (n - i) - 1, 1, enabled ? Black : Shadow);
        in.right -= MulDiv(16, dpi, 96);
        InflateRect(&in, -px, -px);
        if (focus)
            Fill(dc, in.left, in.top, in.right - in.left, in.bottom - in.top, Navy);
        RECT t = in;
        t.left += MulDiv(3, dpi, 96);
        Text(dc, t, text, font, focus ? White : enabled ? Black : Shadow, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        return;
    }

    if (b.kind == PushButton) {
        RECT e = r;
        if (focus)
            Frame(dc, e, Black, Black, px);
        if (down)
            Frame(dc, e, Shadow, Shadow, px);
        else
            Raised(dc, e, px);
        RECT t = r;
        if (down)
            OffsetRect(&t, px, px);
        DrawLabel(dc, t, text, font, enabled, DT_CENTER | DT_VCENTER | DT_SINGLELINE, px);
        if (focus) {
            RECT f = r;
            InflateRect(&f, -4 * px, -4 * px);
            SetTextColor(dc, Black);
            SetBkColor(dc, Face);
            DrawFocusRect(dc, &f);
        }
        return;
    }

    int n = MulDiv(13, dpi, 96), y = (r.bottom - n) / 2;
    RECT box = { 0, y, n, y + n };
    if (b.kind == CheckBox) {
        Fill(dc, box.left, box.top, n, n, down || !enabled ? Face : White);
        Sunken(dc, box, px);
        if (b.checked) {
            // the tick: 7 columns, 3 pixels high, down and then up
            for (int i = 0; i < 7 * n / 13; i++) {
                int turn = 2 * n / 13, off = i <= turn ? i : 2 * turn - i;
                Fill(dc, box.left + 3 * n / 13 + i, box.top + 5 * n / 13 + off, 1, 3 * n / 13, enabled ? Black : Shadow);
            }
        }
    } else {
        HPEN pens[4] = { CreatePen(PS_SOLID, px, Shadow), CreatePen(PS_SOLID, px, White),
                         CreatePen(PS_SOLID, px, DarkShadow), CreatePen(PS_SOLID, px, Face) };
        HBRUSH fill = CreateSolidBrush(down || !enabled ? Face : White);
        HGDIOBJ oldBrush = SelectObject(dc, fill), oldPen = SelectObject(dc, GetStockObject(NULL_PEN));
        Ellipse(dc, box.left, box.top, box.right + 1, box.bottom + 1);
        SelectObject(dc, GetStockObject(NULL_BRUSH));
        for (int ring = 0; ring < 2; ring++) {
            int d = ring * px;
            SelectObject(dc, pens[ring * 2]);
            Arc(dc, box.left + d, box.top + d, box.right - d, box.bottom - d, box.right, box.top, box.left, box.bottom);
            SelectObject(dc, pens[ring * 2 + 1]);
            Arc(dc, box.left + d, box.top + d, box.right - d, box.bottom - d, box.left, box.bottom, box.right, box.top);
        }
        if (b.checked) {
            HBRUSH dot = CreateSolidBrush(enabled ? Black : Shadow);
            SelectObject(dc, dot);
            SelectObject(dc, GetStockObject(NULL_PEN));
            int d = 4 * n / 13;
            Ellipse(dc, box.left + d, box.top + d, box.right - d + 1, box.bottom - d + 1);
            SelectObject(dc, oldBrush);
            DeleteObject(dot);
        }
        SelectObject(dc, oldBrush);
        SelectObject(dc, oldPen);
        DeleteObject(fill);
        for (int i = 0; i < 4; i++)
            DeleteObject(pens[i]);
    }
    RECT t = r;
    t.left = n + MulDiv(6, dpi, 96);
    DrawLabel(dc, t, text, font, enabled, DT_LEFT | DT_VCENTER | DT_SINGLELINE, px);
    if (focus) {
        SIZE s = TextSize(dc, text, font);
        RECT f = { t.left - MulDiv(2, dpi, 96), (r.bottom - s.cy) / 2 - 1, t.left + s.cx + MulDiv(2, dpi, 96), (r.bottom + s.cy) / 2 + 1 };
        SetTextColor(dc, Black);
        SetBkColor(dc, Face);
        DrawFocusRect(dc, &f);
    }
    (void)parent;
}

static void Click(HWND h, ButtonState &b)
{
    if (b.kind == CheckBox)
        b.checked = !b.checked;
    if (b.kind == RadioButton) {
        for (HWND s = GetWindow(GetParent(h), GW_CHILD); s; s = GetWindow(s, GW_HWNDNEXT)) {
            wchar_t name[32];
            GetClassNameW(s, name, 32);
            if (wcscmp(name, ButtonClass) != 0)
                continue;
            ButtonState *other = (ButtonState *)GetWindowLongPtrW(s, GWLP_USERDATA);
            if (other && other->kind == RadioButton && other->checked) {
                other->checked = false;
                InvalidateRect(s, NULL, FALSE);
            }
        }
        b.checked = true;
    }
    InvalidateRect(h, NULL, FALSE);
    SendMessageW(GetParent(h), WM_COMMAND, MAKEWPARAM(GetDlgCtrlID(h), BN_CLICKED), (LPARAM)h);
}

LRESULT CALLBACK ButtonProc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    ButtonState *b = (ButtonState *)GetWindowLongPtrW(h, GWLP_USERDATA);
    if (m == WM_NCCREATE) {
        b = new ButtonState();
        b->kind = (ButtonKind)(INT_PTR)((CREATESTRUCTW *)l)->lpCreateParams;
        SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)b);
    }
    if (!b)
        return DefWindowProcW(h, m, w, l);
    switch (m) {
    case WM_NCDESTROY:
        SetWindowLongPtrW(h, GWLP_USERDATA, 0);
        delete b;
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        Window *p = (Window *)GetWindowLongPtrW(GetParent(h), GWLP_USERDATA);
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        if (p) {
            RECT c;
            GetClientRect(h, &c);
            HDC mem = CreateCompatibleDC(dc);
            HBITMAP bmp = CreateCompatibleBitmap(dc, c.right, c.bottom);
            HGDIOBJ old = SelectObject(mem, bmp);
            PaintButton(h, mem, *b, p, p->font, p->dpi, p->Px());
            BitBlt(dc, 0, 0, c.right, c.bottom, mem, 0, 0, SRCCOPY);
            SelectObject(mem, old);
            DeleteObject(bmp);
            DeleteDC(mem);
        }
        EndPaint(h, &ps);
        return 0;
    }
    case WM_LBUTTONDOWN:
    case WM_LBUTTONDBLCLK:
        SetFocus(h);
        SetCapture(h);
        b->held = b->inside = true;
        InvalidateRect(h, NULL, FALSE);
        return 0;
    case WM_MOUSEMOVE:
        if (b->held && GetCapture() == h) {
            RECT c;
            GetClientRect(h, &c);
            POINT p = { GET_X_LPARAM(l), GET_Y_LPARAM(l) };
            bool in = PtInRect(&c, p) != FALSE;
            if (in != b->inside) {
                b->inside = in;
                InvalidateRect(h, NULL, FALSE);
            }
        }
        return 0;
    case WM_LBUTTONUP:
        if (b->held) {
            bool click = b->inside;
            b->held = false;
            ReleaseCapture();
            InvalidateRect(h, NULL, FALSE);
            if (click)
                Click(h, *b);
        }
        return 0;
    case WM_CAPTURECHANGED:
        b->held = false;
        InvalidateRect(h, NULL, FALSE);
        return 0;
    case WM_KEYDOWN:
        if (w == VK_SPACE && !b->held) {
            b->held = b->inside = true;
            InvalidateRect(h, NULL, FALSE);
        }
        return 0;
    case WM_KEYUP:
        if (w == VK_SPACE && b->held) {
            b->held = false;
            Click(h, *b);
        }
        return 0;
    case WM_GETDLGCODE:
        return DLGC_BUTTON | (b->kind == PushButton || b->kind == DropList ? DLGC_DEFPUSHBUTTON
                              : b->kind == RadioButton ? DLGC_RADIOBUTTON : 0);
    case BM_CLICK:
        Click(h, *b);
        return 0;
    case WM_SETFOCUS:
    case WM_KILLFOCUS:
    case WM_ENABLE:
        InvalidateRect(h, NULL, FALSE);
        return 0;
    case WM_SETTEXT: {
        LRESULT r = DefWindowProcW(h, m, w, l);
        InvalidateRect(h, NULL, FALSE);
        return r;
    }
    }
    return DefWindowProcW(h, m, w, l);
}

void SetButtonText(HWND button, const std::wstring &text)
{
    wchar_t now[256];
    GetWindowTextW(button, now, 256);
    if (text != now)
        SetWindowTextW(button, text.c_str());
}

bool Checked(HWND button)
{
    ButtonState *b = (ButtonState *)GetWindowLongPtrW(button, GWLP_USERDATA);
    return b && b->checked;
}

void SetChecked(HWND button, bool on)
{
    ButtonState *b = (ButtonState *)GetWindowLongPtrW(button, GWLP_USERDATA);
    if (b && b->checked != on) {
        b->checked = on;
        InvalidateRect(button, NULL, FALSE);
    }
}

// ---------------------------------------------------------------------------------------------
// Slider

struct SliderState
{
    int value, maximum;
    bool held;
};

static int SliderDpi(HWND h)
{
    return DpiOf(h);
}

// The middle of the thumb moves from left to right between these two places.
static void SliderTravel(HWND h, int &left, int &right)
{
    RECT r;
    GetClientRect(h, &r);
    int half = MulDiv(11, SliderDpi(h), 96) / 2 + MulDiv(2, SliderDpi(h), 96);
    left = half;
    right = r.right - half - 1;
}

static void PaintSlider(HWND h, HDC dc, const SliderState &s)
{
    int dpi = SliderDpi(h), px = (dpi + 24) / 96 < 1 ? 1 : (dpi + 24) / 96, left, right;
    bool enabled = IsWindowEnabled(h) != FALSE;
    RECT r;
    GetClientRect(h, &r);
    Fill(dc, 0, 0, r.right, r.bottom, Face);
    SliderTravel(h, left, right);

    // groove and marks
    int thumbW = MulDiv(11, dpi, 96) | 1, body = MulDiv(13, dpi, 96), top = MulDiv(1, dpi, 96);
    int middle = top + body / 2 + px;
    RECT groove = { left - thumbW / 2, middle - 2 * px, right + thumbW / 2 + 1, middle + 2 * px };
    Sunken(dc, groove, px);
    int marks = top + body + thumbW / 2 + 2 * px + 1;
    for (int i = 0; i <= 4; i++)
        Fill(dc, left + (right - left) * i / 4 - px / 2, marks, px, MulDiv(3, dpi, 96), enabled ? Black : Shadow);
    if (!enabled)
        return;

    // the thumb: a block that ends in a point, drawn line by line
    int x = left + (s.maximum > 0 ? MulDiv(right - left, s.value, s.maximum) : 0), half = thumbW / 2;
    Fill(dc, x - half, top, thumbW, body, Face);
    RECT t = { x - half, top, x + half + 1, top + body + 2 * px };
    Fill(dc, t.left, t.top, thumbW - px, px, White);
    Fill(dc, t.left, t.top, px, body, White);
    Fill(dc, t.right - px, t.top, px, body, DarkShadow);
    Fill(dc, t.right - 2 * px, t.top + px, px, body - px, Shadow);
    for (int i = 0; i <= half; i++) {
        int y = top + body + i;
        Fill(dc, t.left + i, y, thumbW - 2 * i, 1, Face);
        int edge = px < thumbW - 2 * i ? px : thumbW - 2 * i;
        Fill(dc, t.left + i, y, edge, 1, White);
        if (thumbW - 2 * i > 2 * px)
            Fill(dc, t.right - i - 2 * px, y, px, 1, Shadow);
        Fill(dc, t.right - i - edge, y, edge, 1, DarkShadow);
    }
    if (GetFocus() == h) {
        SetTextColor(dc, Black);
        SetBkColor(dc, Face);
        DrawFocusRect(dc, &r);
    }
}

static void MoveSlider(HWND h, SliderState &s, int value)
{
    value = value < 0 ? 0 : value > s.maximum ? s.maximum : value;
    if (value == s.value)
        return;
    s.value = value;
    InvalidateRect(h, NULL, FALSE);
    UpdateWindow(h);
    SendMessageW(GetParent(h), WM_COMMAND, MAKEWPARAM(GetDlgCtrlID(h), SliderMoved), (LPARAM)h);
}

static void SliderTo(HWND h, SliderState &s, int x)
{
    int left, right;
    SliderTravel(h, left, right);
    MoveSlider(h, s, x <= left ? 0 : MulDiv(x - left, s.maximum, right - left));
}

LRESULT CALLBACK SliderProc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    SliderState *s = (SliderState *)GetWindowLongPtrW(h, GWLP_USERDATA);
    if (m == WM_NCCREATE) {
        s = new SliderState();
        s->maximum = 100;
        SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)s);
    }
    if (!s)
        return DefWindowProcW(h, m, w, l);
    switch (m) {
    case WM_NCDESTROY:
        SetWindowLongPtrW(h, GWLP_USERDATA, 0);
        delete s;
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        RECT c;
        GetClientRect(h, &c);
        HDC mem = CreateCompatibleDC(dc);
        HBITMAP bmp = CreateCompatibleBitmap(dc, c.right, c.bottom);
        HGDIOBJ old = SelectObject(mem, bmp);
        PaintSlider(h, mem, *s);
        BitBlt(dc, 0, 0, c.right, c.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old);
        DeleteObject(bmp);
        DeleteDC(mem);
        EndPaint(h, &ps);
        return 0;
    }
    case WM_LBUTTONDOWN:
    case WM_LBUTTONDBLCLK:
        SetFocus(h);
        SetCapture(h);
        s->held = true;
        SliderTo(h, *s, GET_X_LPARAM(l));
        return 0;
    case WM_MOUSEMOVE:
        if (s->held)
            SliderTo(h, *s, GET_X_LPARAM(l));
        return 0;
    case WM_LBUTTONUP:
        if (s->held) {
            s->held = false;
            ReleaseCapture();
        }
        return 0;
    case WM_CAPTURECHANGED:
        s->held = false;
        return 0;
    case WM_MOUSEWHEEL: {
        int step = s->maximum > 50 ? 2 : 1, turn = GET_WHEEL_DELTA_WPARAM(w);
        MoveSlider(h, *s, s->value + (turn > 0 ? step : -step));
        return 0;
    }
    case WM_KEYDOWN: {
        int page = s->maximum / 10 < 1 ? 1 : s->maximum / 10;
        switch (w) {
        case VK_LEFT:
        case VK_DOWN:  MoveSlider(h, *s, s->value - 1); break;
        case VK_RIGHT:
        case VK_UP:    MoveSlider(h, *s, s->value + 1); break;
        case VK_NEXT:  MoveSlider(h, *s, s->value - page); break;
        case VK_PRIOR: MoveSlider(h, *s, s->value + page); break;
        case VK_HOME:  MoveSlider(h, *s, 0); break;
        case VK_END:   MoveSlider(h, *s, s->maximum); break;
        }
        return 0;
    }
    case WM_GETDLGCODE:
        return DLGC_WANTARROWS;
    case WM_SETFOCUS:
    case WM_KILLFOCUS:
    case WM_ENABLE:
        InvalidateRect(h, NULL, FALSE);
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

int SliderValue(HWND slider)
{
    SliderState *s = (SliderState *)GetWindowLongPtrW(slider, GWLP_USERDATA);
    return s ? s->value : 0;
}

bool SliderHeld(HWND slider)
{
    SliderState *s = (SliderState *)GetWindowLongPtrW(slider, GWLP_USERDATA);
    return s && s->held;
}

void SetSlider(HWND slider, int value, int maximum)
{
    SliderState *s = (SliderState *)GetWindowLongPtrW(slider, GWLP_USERDATA);
    if (!s || (s->value == value && s->maximum == maximum))
        return;
    s->maximum = maximum;
    s->value = value < 0 ? 0 : value > maximum ? maximum : value;
    InvalidateRect(slider, NULL, FALSE);
}

// ---------------------------------------------------------------------------------------------
// Menu

struct MenuState
{
    const std::vector<MenuItem> *items;
    std::vector<RECT> places;
    HFONT font, bold;
    int dpi, px, over, result;
    bool done, armed;
};

static bool Usable(const MenuItem &i) { return i.id != 0 && i.enabled; }

static LRESULT CALLBACK MenuProc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_NCCREATE)
        SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCTW *)l)->lpCreateParams);
    MenuState *s = (MenuState *)GetWindowLongPtrW(h, GWLP_USERDATA);
    if (!s)
        return DefWindowProcW(h, m, w, l);
    const std::vector<MenuItem> &items = *s->items;
    switch (m) {
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        RECT c;
        GetClientRect(h, &c);
        Fill(dc, 0, 0, c.right, c.bottom, Face);
        RECT e = c;
        Frame(dc, e, Face, DarkShadow, s->px);
        Frame(dc, e, White, Shadow, s->px);
        for (size_t i = 0; i < items.size(); i++) {
            RECT r = s->places[i];
            if (items[i].id == 0) {
                int y = (r.top + r.bottom) / 2 - s->px;
                Fill(dc, r.left + s->px, y, r.right - r.left - 2 * s->px, s->px, Shadow);
                Fill(dc, r.left + s->px, y + s->px, r.right - r.left - 2 * s->px, s->px, White);
                continue;
            }
            bool over = (int)i == s->over;
            if (over)
                Fill(dc, r.left, r.top, r.right - r.left, r.bottom - r.top, Navy);
            RECT t = r;
            t.left += MulDiv(18, s->dpi, 96);
            HFONT f = items[i].bold ? s->bold : s->font;
            if (over)
                Text(dc, t, items[i].text, f, items[i].enabled ? White : Shadow, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            else
                DrawLabel(dc, t, items[i].text.c_str(), f, items[i].enabled, DT_LEFT | DT_VCENTER | DT_SINGLELINE, s->px);
            if (items[i].chosen) {
                int d = MulDiv(5, s->dpi, 96), x = r.left + MulDiv(7, s->dpi, 96), y = (r.top + r.bottom - d) / 2;
                COLORREF dot = over ? White : Black;
                Fill(dc, x + d / 4, y, d - 2 * (d / 4), d, dot);
                Fill(dc, x, y + d / 4, d, d - 2 * (d / 4), dot);
            }
        }
        EndPaint(h, &ps);
        return 0;
    }
    case WM_MOUSEMOVE:
    case WM_LBUTTONDOWN:
    case WM_LBUTTONUP:
    case WM_RBUTTONUP: {
        POINT p = { GET_X_LPARAM(l), GET_Y_LPARAM(l) };
        int over = -1;
        for (size_t i = 0; i < items.size(); i++)
            if (Usable(items[i]) && PtInRect(&s->places[i], p))
                over = (int)i;
        if (over != s->over && (m != WM_MOUSEMOVE || over >= 0 || s->over >= 0)) {
            s->over = over;
            InvalidateRect(h, NULL, FALSE);
        }
        if (m == WM_MOUSEMOVE || m == WM_LBUTTONDOWN) {
            s->armed = true;
        } else if (over >= 0 && s->armed) {
            s->result = items[over].id;
            s->done = true;
        }
        return 0;
    }
    case WM_KEYDOWN: {
        int n = (int)items.size();
        if (w == VK_ESCAPE || w == VK_MENU)
            s->done = true;
        else if (w == VK_RETURN && s->over >= 0) {
            s->result = items[s->over].id;
            s->done = true;
        } else if (w == VK_DOWN || w == VK_UP) {
            int d = w == VK_DOWN ? 1 : n - 1, i = s->over < 0 ? (w == VK_DOWN ? n - 1 : 0) : s->over;
            for (int k = 0; k < n; k++) {
                i = (i + d) % n;
                if (Usable(items[i]))
                    break;
            }
            s->over = i;
            InvalidateRect(h, NULL, FALSE);
        }
        return 0;
    }
    case WM_ACTIVATE:
        if (LOWORD(w) == WA_INACTIVE)
            s->done = true;             // a click somewhere else
        return 0;
    case WM_CLOSE:
        s->done = true;
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

int ShowMenu(HWND owner, POINT at, const std::vector<MenuItem> &items, int width)
{
    MenuState s;
    s.items = &items;
    s.over = -1;
    s.result = 0;
    s.done = s.armed = false;
    HMONITOR mon = MonitorFromPoint(at, MONITOR_DEFAULTTONEAREST);
    HWND h = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, MenuClass, L"", WS_POPUP, at.x, at.y, 10, 10, owner, NULL, g_instance, &s);
    if (!h)
        return 0;
    int square = 1;
    DwmSetWindowAttribute(h, 33, &square, sizeof(square));
    s.dpi = DpiOf(h);
    s.px = (s.dpi + 24) / 96 < 1 ? 1 : (s.dpi + 24) / 96;
    BYTE quality = s.dpi <= 120 ? NONANTIALIASED_QUALITY : CLEARTYPE_QUALITY;
    s.font = CreateFontW(-MulDiv(8, s.dpi, 72), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, quality, 0, L"Tahoma");
    s.bold = CreateFontW(-MulDiv(8, s.dpi, 72), 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, quality, 0, L"Tahoma");

    HDC dc = GetDC(h);
    int w = MulDiv(80, s.dpi, 96), y = 3 * s.px;
    for (size_t i = 0; i < items.size(); i++)
        if (items[i].id) {
            int tw = TextSize(dc, items[i].text, items[i].bold ? s.bold : s.font).cx + MulDiv(18 + 22, s.dpi, 96);
            w = tw > w ? tw : w;
        }
    ReleaseDC(h, dc);
    for (size_t i = 0; i < items.size(); i++) {
        int rh = MulDiv(items[i].id ? 17 : 8, s.dpi, 96);
        RECT r = { 3 * s.px, y, 3 * s.px + w, y + rh };
        s.places.push_back(r);
        y += rh;
    }
    w += 6 * s.px;
    if (w < width) {
        for (size_t i = 0; i < s.places.size(); i++)
            s.places[i].right += width - w;
        w = width;
    }
    int hgt = y + 3 * s.px;
    MONITORINFO mi;
    mi.cbSize = sizeof(mi);
    GetMonitorInfoW(mon, &mi);
    int x = at.x + w > mi.rcMonitor.right ? at.x - w : at.x;
    y = at.y + hgt > mi.rcWork.bottom ? at.y - hgt : at.y;
    if (x < mi.rcMonitor.left) x = mi.rcMonitor.left;
    if (y < mi.rcMonitor.top) y = mi.rcMonitor.top;
    SetWindowPos(h, HWND_TOPMOST, x, y, w, hgt, SWP_SHOWWINDOW);
    SetForegroundWindow(h);
    SetFocus(h);

    MSG msg;
    while (!s.done) {
        BOOL got = GetMessageW(&msg, NULL, 0, 0);
        if (got <= 0) {
            if (got == 0)
                PostQuitMessage((int)msg.wParam);
            break;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    SetWindowLongPtrW(h, GWLP_USERDATA, 0);
    DestroyWindow(h);
    DeleteObject(s.font);
    DeleteObject(s.bold);
    return s.result;
}

int ShowList(HWND dropList, const std::vector<MenuItem> &items)
{
    RECT r;
    GetWindowRect(dropList, &r);
    POINT at = { r.left, r.bottom };
    int id = ShowMenu(GetAncestor(dropList, GA_ROOT), at, items, r.right - r.left);
    SetFocus(dropList);
    return id;
}

// ---------------------------------------------------------------------------------------------
// Message box

class Box : public Window
{
public:
    int Run(HWND owner, const wchar_t *title, const std::wstring &t, BoxIcon i, const wchar_t *b1, const wchar_t *b2, int def)
    {
        text = t;
        icon = i;
        if (!Create(owner, title, 100, 100, false, owner ? 0 : WS_EX_TOPMOST | WS_EX_APPWINDOW))
            return 0;
        HDC dc = GetDC(hwnd);
        HGDIOBJ old = SelectObject(dc, font);
        RECT r = { 0, 0, S(330), 0 };
        DrawTextW(dc, text.c_str(), -1, &r, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
        SelectObject(dc, old);
        ReleaseDC(hwnd, dc);
        textW = MulDiv(r.right, 96, dpi) + 4;
        textH = MulDiv(r.bottom, 96, dpi) + 2;
        const int bw = 84, gap = 6;
        int buttons = b2 ? 2 * bw + gap : bw;
        int w = 11 + 32 + 14 + textW + 14;
        if (w < buttons + 40)
            w = buttons + 40;
        int body = textH > 32 ? textH : 32;
        Resize(w, 12 + body + 14 + 23 + 11);
        AddButton(1, b1, PushButton, (w - buttons) / 2, 12 + body + 14, bw, 23);
        if (b2)
            AddButton(2, b2, PushButton, (w - buttons) / 2 + bw + gap, 12 + body + 14, bw, 23);
        SetDefault(def);
        MessageBeep(icon == WarningIcon ? MB_ICONWARNING : MB_OK);
        return RunModal(owner);
    }

protected:
    void Paint(HDC dc)
    {
        MessageIcon(dc, S(11), S(12), S(32), icon);
        int y = textH < 32 ? 12 + (32 - textH) / 2 : 12;
        RECT r = { S(57), S(y), S(57) + S(330), S(y + textH + 4) };   // as wide as it was measured, so it breaks the same way
        Text(dc, r, text, font, Black, DT_LEFT | DT_WORDBREAK);
    }
    void Command(int id) { EndModal(id); }
    void CloseClicked() { EndModal(0); }

private:
    std::wstring text;
    BoxIcon icon;
    int textW, textH;
};

int ShowBox(HWND owner, const wchar_t *title, const std::wstring &text, BoxIcon icon, const wchar_t *button1,
               const wchar_t *button2, int defaultButton)
{
    Box box;
    return box.Run(owner, title, text, icon, button1, button2, defaultButton);
}

// ---------------------------------------------------------------------------------------------

void Setup(HINSTANCE instance)
{
    g_instance = instance;
    WNDCLASSEXW c;
    ZeroMemory(&c, sizeof(c));
    c.cbSize = sizeof(c);
    c.hInstance = instance;
    c.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
    c.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1));
    c.lpfnWndProc = WindowProc;
    c.lpszClassName = WindowClass;
    RegisterClassExW(&c);
    c.hIcon = NULL;
    c.style = CS_DBLCLKS;
    c.lpfnWndProc = ButtonProc;
    c.lpszClassName = ButtonClass;
    RegisterClassExW(&c);
    c.lpfnWndProc = SliderProc;
    c.lpszClassName = SliderClass;
    RegisterClassExW(&c);
    c.style = CS_SAVEBITS | CS_DROPSHADOW;
    c.lpfnWndProc = MenuProc;
    c.lpszClassName = MenuClass;
    RegisterClassExW(&c);
}

}
