// Windowed mode (Windowed=1 in DDNGL.txt / DDNFS.txt). Win32 only (no CRT, no SDL).
#include "winmode.h"

static int s_active;
static int s_reqW, s_reqH;      // WindowSize (0 = default)
static WNDPROC s_prevProc;

static int keyAtLineStart(const char *t, const char *key, const char **val)
{
    for (const char *p = t; *p; ++p)
    {
        if (p != t && p[-1] != '\n')
            continue;
        const char *a = p, *k = key;
        while (*k && *a == *k) { ++a; ++k; }
        if (!*k) { *val = a; return 1; }
    }
    return 0;
}

static int readInt(const char **p)
{
    int v = 0, n = 0;
    while (**p >= '0' && **p <= '9' && n < 6) { v = v * 10 + (**p - '0'); ++*p; ++n; }
    return v;
}

int winmodeParse(const char *text)
{
    const char *v;
    s_active = 0;
    s_reqW = s_reqH = 0;
    if (!text || !keyAtLineStart(text, "Windowed=", &v) || *v != '1')
        return 0;
    s_active = 1;
    if (keyAtLineStart(text, "WindowSize=", &v))
    {
        while (*v == ' ' || *v == '\t') ++v;
        int w = readInt(&v);
        if (*v == 'x' || *v == 'X')
        {
            ++v;
            int h = readInt(&v);
            if (w >= 160 && h >= 120) { s_reqW = w; s_reqH = h; }
        }
    }
    return 1;
}

int winmodeActive(void) { return s_active; }

// The exe may re-apply its full-screen position/style/topmost state (activation, display mode
// changes): refuse the style and the topmost requests; positions are accepted (the user drags and
// resizes the window; the exe itself does not move it back, checked with the log).
static LRESULT CALLBACK winProc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_STYLECHANGING && (wp == GWL_STYLE))
    {
        STYLESTRUCT *s = (STYLESTRUCT *)lp;
        s->styleNew = (s->styleNew & ~WS_POPUP) | WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN;
    }
    else if (msg == WM_STYLECHANGING && wp == GWL_EXSTYLE)
    {
        STYLESTRUCT *s = (STYLESTRUCT *)lp;
        s->styleNew &= ~WS_EX_TOPMOST;
    }
    else if (msg == WM_WINDOWPOSCHANGING)
    {
        WINDOWPOS *p = (WINDOWPOS *)lp;
        if (p->hwndInsertAfter == HWND_TOPMOST)
            p->flags |= SWP_NOZORDER;
    }
    // The exe paints/answers the non-client area itself (black frame without caption): let Windows draw it.
    if (msg == WM_NCPAINT || msg == WM_NCACTIVATE || msg == WM_NCHITTEST || msg == WM_NCLBUTTONDOWN || msg == WM_NCCALCSIZE)
        return DefWindowProcA(h, msg, wp, lp);
    return CallWindowProcA(s_prevProc, h, msg, wp, lp);
}

void winmodeApply(HWND hwnd, float aspect)
{
    if (!s_active || !hwnd)
        return;
    MONITORINFO mi = { sizeof(mi) };
    RECT area = { 0, 0, 1280, 720 };
    if (GetMonitorInfoA(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &mi))
        area = mi.rcWork;
    const int aw = area.right - area.left, ah = area.bottom - area.top;
    if (aspect <= 0.0f)
    {
        RECT m = mi.rcMonitor;
        aspect = (m.bottom > m.top) ? (float)(m.right - m.left) / (float)(m.bottom - m.top) : 16.0f / 9.0f;
    }
    int cw = s_reqW, ch = s_reqH;
    if (cw <= 0 || ch <= 0)
    {
        ch = (mi.rcMonitor.bottom - mi.rcMonitor.top) * 2 / 3;
        if (ch <= 0) ch = 720;
        cw = (int)((float)ch * aspect + 0.5f);
    }
    const DWORD style = WS_OVERLAPPEDWINDOW | WS_VISIBLE | WS_CLIPCHILDREN;
    RECT r = { 0, 0, cw, ch };
    AdjustWindowRectEx(&r, style, FALSE, 0);
    int ww = r.right - r.left, wh = r.bottom - r.top;
    if (ww > aw) ww = aw;      // never bigger than the work area
    if (wh > ah) wh = ah;
    const int x = area.left + (aw - ww) / 2, y = area.top + (ah - wh) / 2;

    SetWindowLongA(hwnd, GWL_STYLE, (LONG)style);
    SetWindowLongA(hwnd, GWL_EXSTYLE, (LONG)(GetWindowLongA(hwnd, GWL_EXSTYLE) & ~WS_EX_TOPMOST));
    SetWindowPos(hwnd, HWND_NOTOPMOST, x, y, ww, wh, SWP_FRAMECHANGED | SWP_SHOWWINDOW);
    if (!s_prevProc)
        s_prevProc = (WNDPROC)SetWindowLongA(hwnd, GWL_WNDPROC, (LONG)winProc);
}
