// DDNGL.dll: DirectDraw wrapper for NFSIISEN (NFS2SEN-GL.EXE), presenting with OpenGL.
// Based on zaps166 NFSIISEN src/ddraw.c (ddnfs.dll, SDL_Renderer): same COM objects and
// behaviour towards the game, but the frame is shown by glrender.c and, in 8-bit mode, the
// main 3D view is drawn with OpenGL from the polygons recorded by glpoly.c.
// If OpenGL cannot be initialised, it falls back to SDL_Renderer like ddnfs.dll.
#define DIRECTDRAW_VERSION 0x0500
#include <windows.h>
#include <ddraw.h>
#include "common.h"
#include "horplus.h"
#include "winmode.h"
#include "brightness.h"
#include "cheats.h"     // cheats.txt (cheats.c, shared with ddnfs.dll / glidedash / nfs2se.exe)

typedef struct DirectDrawPalette
{
    uint32_t (STDCALL *QueryInterface)(struct DirectDrawPalette **this, REFIID riid, void **ppvObject);
    uint32_t (STDCALL *AddRef)(struct DirectDrawPalette **this);
    uint32_t (STDCALL *Release)(struct DirectDrawPalette **this);
    uint32_t (STDCALL *GetCaps)(struct DirectDrawPalette **this, LPDWORD lpdwCaps);
    uint32_t (STDCALL *GetEntries)(struct DirectDrawPalette **this, DWORD dwFlags, DWORD dwBase, DWORD dwNumEntries, LPPALETTEENTRY lpEntries);
    uint32_t (STDCALL *Initialize)(struct DirectDrawPalette **this, LPDIRECTDRAW lpDD, DWORD dwFlags, LPPALETTEENTRY lpDDColorTable);
    uint32_t (STDCALL *SetEntries)(struct DirectDrawPalette **this, DWORD dwFlags, DWORD dwStartingEntry, DWORD dwCount, LPPALETTEENTRY lpEntries);
    /* my vars */
    uint32_t ref;
    uint8_t rgba[256 * 4];
} DirectDrawPalette;

typedef struct DirectDrawSurface
{
    uint32_t (STDCALL *QueryInterface)(struct DirectDrawSurface **this, REFIID riid, void **ppvObject);
    uint32_t (STDCALL *AddRef)(struct DirectDrawSurface **this);
    uint32_t (STDCALL *Release)(struct DirectDrawSurface **this);
    uint32_t (STDCALL *AddAttachedSurface)(struct DirectDrawSurface **this, LPDIRECTDRAWSURFACE2 a);
    uint32_t (STDCALL *AddOverlayDirtyRect)(struct DirectDrawSurface **this, LPRECT a);
    uint32_t (STDCALL *Blt)(struct DirectDrawSurface **this, LPRECT a, LPDIRECTDRAWSURFACE2 b, LPRECT c, DWORD d, LPDDBLTFX e);
    uint32_t (STDCALL *BltBatch)(struct DirectDrawSurface **this, LPDDBLTBATCH a, DWORD b, DWORD c);
    uint32_t (STDCALL *BltFast)(struct DirectDrawSurface **this, DWORD a, DWORD b, LPDIRECTDRAWSURFACE2 c, LPRECT d, DWORD e);
    uint32_t (STDCALL *DeleteAttachedSurface)(struct DirectDrawSurface **this, DWORD a, LPDIRECTDRAWSURFACE2 b);
    uint32_t (STDCALL *EnumAttachedSurfaces)(struct DirectDrawSurface **this, LPVOID a, LPDDENUMSURFACESCALLBACK b);
    uint32_t (STDCALL *EnumOverlayZOrders)(struct DirectDrawSurface **this, DWORD a, LPVOID b, LPDDENUMSURFACESCALLBACK c);
    uint32_t (STDCALL *Flip)(struct DirectDrawSurface **this, LPDIRECTDRAWSURFACE2 a, DWORD b);
    uint32_t (STDCALL *GetAttachedSurface)(struct DirectDrawSurface **this, LPDDSCAPS a, LPDIRECTDRAWSURFACE2 **b);
    uint32_t (STDCALL *GetBltStatus)(struct DirectDrawSurface **this, DWORD a);
    uint32_t (STDCALL *GetCaps)(struct DirectDrawSurface **this, LPDDSCAPS a);
    uint32_t (STDCALL *GetClipper)(struct DirectDrawSurface **this, LPDIRECTDRAWCLIPPER *a);
    uint32_t (STDCALL *GetColorKey)(struct DirectDrawSurface **this, DWORD a, LPDDCOLORKEY b);
    uint32_t (STDCALL *GetDC)(struct DirectDrawSurface **this, HDC *a);
    uint32_t (STDCALL *GetFlipStatus)(struct DirectDrawSurface **this, DWORD a);
    uint32_t (STDCALL *GetOverlayPosition)(struct DirectDrawSurface **this, LPLONG a, LPLONG b);
    uint32_t (STDCALL *GetPalette)(struct DirectDrawSurface **this, LPDIRECTDRAWPALETTE *a);
    uint32_t (STDCALL *GetPixelFormat)(struct DirectDrawSurface **this, LPDDPIXELFORMAT a);
    uint32_t (STDCALL *GetSurfaceDesc)(struct DirectDrawSurface **this, LPDDSURFACEDESC a);
    uint32_t (STDCALL *Initialize)(struct DirectDrawSurface **this, LPDIRECTDRAW a, LPDDSURFACEDESC b);
    uint32_t (STDCALL *IsLost)(struct DirectDrawSurface **this);
    uint32_t (STDCALL *Lock)(struct DirectDrawSurface **this, LPRECT a, LPDDSURFACEDESC b, DWORD c, HANDLE d);
    uint32_t (STDCALL *ReleaseDC)(struct DirectDrawSurface **this, HDC a);
    uint32_t (STDCALL *Restore)(struct DirectDrawSurface **this);
    uint32_t (STDCALL *SetClipper)(struct DirectDrawSurface **this, LPDIRECTDRAWCLIPPER a);
    uint32_t (STDCALL *SetColorKey)(struct DirectDrawSurface **this, DWORD a, LPDDCOLORKEY b);
    uint32_t (STDCALL *SetOverlayPosition)(struct DirectDrawSurface **this, LONG a, LONG b);
    uint32_t (STDCALL *SetPalette)(struct DirectDrawSurface **this, LPDIRECTDRAWPALETTE a);
    uint32_t (STDCALL *Unlock)(struct DirectDrawSurface **this, LPVOID a);
    uint32_t (STDCALL *UpdateOverlay)(struct DirectDrawSurface **this, LPRECT a, LPDIRECTDRAWSURFACE2 b, LPRECT c, DWORD d, LPDDOVERLAYFX e);
    uint32_t (STDCALL *UpdateOverlayDisplay)(struct DirectDrawSurface **this, DWORD a);
    uint32_t (STDCALL *UpdateOverlayZOrder)(struct DirectDrawSurface **this, DWORD a, LPDIRECTDRAWSURFACE2 b);
    uint32_t (STDCALL *GetDDInterface)(struct DirectDrawSurface **this, LPVOID *a);
    uint32_t (STDCALL *PageLock)(struct DirectDrawSurface **this, DWORD a);
    uint32_t (STDCALL *PageUnlock)(struct DirectDrawSurface **this, DWORD a);
    /* my vars */
    uint32_t ref;
    uint8_t *imgData;       // 8 BPP: 640x480 indices (shared with the attached back buffer)
    uint16_t *img16;        // 16 BPP: 640x480 RGB565 (shared with the attached back buffer)
    DirectDrawPalette *palette;
    BOOL isAttached;
} DirectDrawSurface;

typedef struct DirectDraw
{
    uint32_t (STDCALL *QueryInterface)(struct DirectDraw **this, REFIID riid, void **ppvObject);
    uint32_t (STDCALL *AddRef)(struct DirectDraw **this);
    uint32_t (STDCALL *Release)(struct DirectDraw **this);
    uint32_t (STDCALL *Compact)(struct DirectDraw **this);
    uint32_t (STDCALL *CreateClipper)(struct DirectDraw **this, DWORD a, LPDIRECTDRAWCLIPPER *b, IUnknown *c);
    uint32_t (STDCALL *CreatePalette)(struct DirectDraw **this, DWORD a, LPPALETTEENTRY b, LPDIRECTDRAWPALETTE **c, IUnknown *d);
    uint32_t (STDCALL *CreateSurface)(struct DirectDraw **this, LPDDSURFACEDESC a, LPDIRECTDRAWSURFACE **b, IUnknown *c);
    uint32_t (STDCALL *DuplicateSurface)(struct DirectDraw **this, LPDIRECTDRAWSURFACE a, LPDIRECTDRAWSURFACE *b);
    uint32_t (STDCALL *EnumDisplayModes)(struct DirectDraw **this, DWORD a, LPDDSURFACEDESC b, LPVOID c, LPDDENUMMODESCALLBACK d);
    uint32_t (STDCALL *EnumSurfaces)(struct DirectDraw **this, DWORD a, LPDDSURFACEDESC b, LPVOID c, LPDDENUMSURFACESCALLBACK d);
    uint32_t (STDCALL *FlipToGDISurface)(struct DirectDraw **this);
    uint32_t (STDCALL *GetCaps)(struct DirectDraw **this, LPDDCAPS a, LPDDCAPS b);
    uint32_t (STDCALL *GetDisplayMode)(struct DirectDraw **this, LPDDSURFACEDESC a);
    uint32_t (STDCALL *GetFourCCCodes)(struct DirectDraw **this, LPDWORD a, LPDWORD b);
    uint32_t (STDCALL *GetGDISurface)(struct DirectDraw **this, LPDIRECTDRAWSURFACE *a);
    uint32_t (STDCALL *GetMonitorFrequency)(struct DirectDraw **this, LPDWORD a);
    uint32_t (STDCALL *GetScanLine)(struct DirectDraw **this, LPDWORD a);
    uint32_t (STDCALL *GetVerticalBlankStatus)(struct DirectDraw **this, BOOL *a);
    uint32_t (STDCALL *Initialize)(struct DirectDraw **this, GUID *a);
    uint32_t (STDCALL *RestoreDisplayMode)(struct DirectDraw **this);
    uint32_t (STDCALL *SetCooperativeLevel)(struct DirectDraw **this, HWND a, DWORD b);
    uint32_t (STDCALL *SetDisplayMode)(struct DirectDraw **this, DWORD a, DWORD b, DWORD c, WORD d, DWORD e);
    uint32_t (STDCALL *WaitForVerticalBlank)(struct DirectDraw **this, DWORD a, HANDLE b);
    uint32_t (STDCALL *GetAvailableVidMem)(struct DirectDraw **this, LPDWORD a, LPDWORD b);
    /* my vars */
    uint32_t ref;
    SDL_Window *win;
    DirectDrawPalette *palette;
} DirectDraw;

// --- display modes (identical to ddnfs.dll) -------------------------------------------
static const uint8_t g_displayMode8[108] = { // 640x480 8 BPP (Indexed)
    0x6C, 0x00, 0x00, 0x00, 0x0E, 0x10, 0x04, 0x00, 0xE0, 0x01, 0x00, 0x00, 0x80, 0x02, 0x00, 0x00, 0x80, 0x02, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x20, 0x00, 0x00, 0x00, 0x60, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x08, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};
static const uint8_t g_displayMode16[108] = { // 640x480 16 BPP (RGB565)
    0x6C, 0x00, 0x00, 0x00, 0x0E, 0x10, 0x04, 0x00, 0xE0, 0x01, 0x00, 0x00, 0x80, 0x02, 0x00, 0x00, 0x00, 0x05, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x20, 0x00, 0x00, 0x00, 0x40, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x10, 0x00, 0x00, 0x00, 0x00, 0xF8, 0x00, 0x00, 0xE0, 0x07, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};
static const uint8_t *g_currentDisplayMode = g_displayMode16;

// --- presentation -----------------------------------------------------------------
static int s_useGL;                 // 1: OpenGL presentation, 0: SDL_Renderer fallback
static int s_hookInstalled;
static SDL_Renderer *s_renderer;    // fallback only
static SDL_Texture *s_tex8, *s_tex16;
static uint32_t s_presents8, s_presents16, s_skipped;

static HWND s_hwnd;     // game window
static HWND s_child;    // our OpenGL child window

// OpenGL draws into a child window of the game window instead of the game window itself:
//  * an OpenGL window exactly covering the monitor gets promoted to fullscreen presentation
//    by the driver/DWM, which froze the output on NVIDIA (image stopped updating). The child
//    is one line shorter than the game window when that one covers the monitor (the line
//    shows the game window's black background);
//  * SDL subclasses the window it renders to; resizing the game window itself left it with
//    an empty client area. The game window is not touched at all now.
// The child is disabled and transparent to hit testing, so the mouse still reaches the game.
static LRESULT CALLBACK childProc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg)
    {
    case WM_NCHITTEST:   return HTTRANSPARENT;
    case WM_ERASEBKGND:  return 1;
    case WM_PAINT:       ValidateRect(h, NULL); return 0;
    case WM_SETCURSOR:   return 0;
    }
    return DefWindowProcA(h, msg, wp, lp);
}

// With the 4:3 image the game still maps the mouse from its whole client area to 640x480
// (WM_MOUSE* coordinates scaled by GetClientRect). The game window is subclassed and the
// mouse coordinates are moved from the 4:3 picture to the whole client area, so the game's
// cursor follows the real one.
static void updateChild(void);
static WNDPROC s_gameProc;
static LRESULT CALLBACK gameProc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg >= WM_MOUSEFIRST && msg <= WM_MBUTTONDBLCLK && msg != WM_MOUSEWHEEL && glrDisplayAspect() > 0.0f)
    {
        RECT c;
        GetClientRect(h, &c);
        const int w = c.right - c.left, hh = c.bottom - c.top;
        if (w > 0 && hh > 0)
        {
            int vw, vh, vx, vy;
            horplusFit(w, hh, glrDisplayAspect(), &vx, &vy, &vw, &vh);   // same rectangle as the picture
            int x = (short)LOWORD(lp), y = (short)HIWORD(lp);
            x = (x - vx) * w / vw;
            y = (y - vy) * hh / vh;
            x = x < 0 ? 0 : x >= w ? w - 1 : x;
            y = y < 0 ? 0 : y >= hh ? hh - 1 : y;
            lp = MAKELPARAM(x, y);
        }
    }
    LRESULT res = CallWindowProcA(s_gameProc, h, msg, wp, lp);
    if (msg == WM_SIZE && wp != SIZE_MINIMIZED)
        updateChild();   // windowed mode: the user resized the window, the GL child follows the client area
    return res;
}

static void childRect(int *w, int *h)
{
    RECT c = { 0, 0, 640, 480 };
    GetClientRect(s_hwnd, &c);
    *w = c.right - c.left;
    *h = c.bottom - c.top;
    RECT r;
    MONITORINFO mi = { sizeof(mi) };
    if (GetWindowRect(s_hwnd, &r) && GetMonitorInfoA(MonitorFromWindow(s_hwnd, MONITOR_DEFAULTTONEAREST), &mi) &&
        !SDL_getenv("NFS2_GL_FULL_CHILD"))
    {
        const RECT m = mi.rcMonitor;
        if (r.left <= m.left && r.top <= m.top && r.right >= m.right && r.bottom >= m.bottom && *h > 1)
            *h -= 1;
    }
    if (*w < 1) *w = 1;
    if (*h < 1) *h = 1;
}

static HWND createChild(HWND parent)
{
    WNDCLASSA wc = { 0 };
    wc.style = CS_OWNDC;
    wc.lpfnWndProc = childProc;
    wc.hInstance = GetModuleHandleA(NULL);
    wc.lpszClassName = "DDNGL_GL";
    RegisterClassA(&wc);
    int w, h;
    childRect(&w, &h);
    HWND child = CreateWindowExA(WS_EX_NOPARENTNOTIFY, "DDNGL_GL", "", WS_CHILD | WS_VISIBLE | WS_DISABLED | WS_CLIPSIBLINGS,
                                 0, 0, w, h, parent, NULL, wc.hInstance, NULL);
    logPrintf("OpenGL child window %p %dx%d", (void *)child, w, h);
    return child;
}

// Keeps the child matching the game window (the game may resize it).
static void updateChild(void)
{
    if (!s_child)
        return;
    int w, h;
    childRect(&w, &h);
    RECT r;
    GetWindowRect(s_child, &r);
    if (r.right - r.left != w || r.bottom - r.top != h)
    {
        SetWindowPos(s_child, NULL, 0, 0, w, h, SWP_NOZORDER | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS);
        logPrintf("OpenGL child window resized to %dx%d", w, h);
    }
}
static void presentFallback(DirectDrawSurface *s)
{
    if (!s_renderer)
        return;
    if (s->imgData)
    {
        if (!s_tex8)
            s_tex8 = SDL_CreateTexture(s_renderer, SDL_PIXELFORMAT_RGB24, SDL_TEXTUREACCESS_STREAMING, 640, 480);
        uint8_t *rgb = NULL;
        int pitch = 0;
        if (!s_tex8 || SDL_LockTexture(s_tex8, NULL, (void **)&rgb, &pitch) != 0)
            return;
        for (int y = 0; y < 480; ++y)
            for (int x = 0; x < 640; ++x)
            {
                const uint8_t *c = &s->palette->rgba[4 * s->imgData[y * 640 + x]];
                uint8_t *d = rgb + y * pitch + 3 * x;
                d[0] = c[0]; d[1] = c[1]; d[2] = c[2];
            }
        SDL_UnlockTexture(s_tex8);
        SDL_RenderCopy(s_renderer, s_tex8, NULL, NULL);
    }
    else
    {
        if (!s_tex16)
            s_tex16 = SDL_CreateTexture(s_renderer, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING, 640, 480);
        if (!s_tex16)
            return;
        SDL_UpdateTexture(s_tex16, NULL, s->img16, 640 * 2);
        SDL_RenderCopy(s_renderer, s_tex16, NULL, NULL);
    }
    SDL_RenderPresent(s_renderer);
}

static void present(DirectDrawSurface *s, const char *source)
{
    cheatsFrame(&cheatsSEN, logPrintf);   // game thread, every present: cheats.txt while the main menu runs
    if (!s_useGL)
    {
        presentFallback(s);
        return;
    }
    // The game unlocks the primary surface many times per frame (in a race ~8 unlocks per
    // rendered frame, with an unchanged image): with vsync every present waits for a refresh,
    // which slowed the game down. Presents of an unchanged image are skipped
    // (NFS2_GL_ALL_PRESENTS=1 disables the check).
    static int allPresents = -1;
    if (allPresents < 0)
        allPresents = SDL_getenv("NFS2_GL_ALL_PRESENTS") != NULL;
    if (!allPresents)
    {
        const uint32_t *w = s->imgData ? (const uint32_t *)s->imgData : (const uint32_t *)s->img16;
        const uint32_t words = s->imgData ? 640 * 480 / 4 : 640 * 480 / 2;
        uint32_t h1 = 0x811C9DC5u, h2 = 0;
        if (w)
            for (uint32_t i = 0; i < words; i += 2)
            {
                h1 = (h1 ^ w[i]) * 16777619u;
                h2 = (h2 + w[i + 1]) * 2654435761u;
            }
        if (s->imgData && s->palette)
        {
            const uint32_t *pw = (const uint32_t *)s->palette->rgba;
            for (int i = 0; i < 256; ++i)
                h2 = (h2 ^ pw[i]) * 16777619u;
        }
        static uint32_t last1, last2, prev1, prev2, pendingRec, pendingUnlocks, unlocksWithoutPolys = 30;
        static const void *lastBuf, *prevBuf;
        static int pending;
        const int sameAsPresented = h1 == last1 && h2 == last2 && lastBuf == (const void *)w;
        const int sameAsPrevUnlock = h1 == prev1 && h2 == prev2 && prevBuf == (const void *)w;
        prev1 = h1; prev2 = h2; prevBuf = w;
        {
            // NFS2_GL_TRACEU=n (diagnostics): every unlock: image changed?, polygons recorded since the last present
            static int traceU = -1;
            if (traceU < 0)
                traceU = SDL_getenv("NFS2_GL_TRACEU") ? SDL_atoi(SDL_getenv("NFS2_GL_TRACEU")) : 0;
            if (traceU > 0 && g_geom.polyCount)
            {
                --traceU;
                static uint32_t prevU;
                // rows of the image that changed since the previous unlock (first / last row)
                static uint8_t prevImg[640 * 480];
                int r0 = -1, r1 = -1;
                if (s->imgData)
                {
                    for (int y = 0; y < 480; ++y)
                        if (SDL_memcmp(prevImg + y * 640, (const uint8_t *)s->imgData + y * 640, 640) != 0)
                        {
                            if (r0 < 0) r0 = y;
                            r1 = y;
                        }
                    SDL_memcpy(prevImg, s->imgData, sizeof(prevImg));
                }
                {
                    // NFS2_GL_DUMPU=start: unlock images start..start+11 as dumpu_NNN.bmp (8-bit, game palette)
                    static int dumpStart = -2, dumpIdx;
                    if (dumpStart == -2)
                        dumpStart = SDL_getenv("NFS2_GL_DUMPU") ? SDL_atoi(SDL_getenv("NFS2_GL_DUMPU")) : -1;
                    if (dumpStart >= 0 && s->imgData && dumpIdx >= dumpStart && dumpIdx < dumpStart + 12)
                    {
                        char name[64];
                        SDL_snprintf(name, sizeof(name), "dumpu_%03d.bmp", dumpIdx - dumpStart);
                        SDL_RWops *f = SDL_RWFromFile(name, "wb");
                        if (f)
                        {
                            uint8_t hdr[54 + 1024];
                            SDL_memset(hdr, 0, sizeof(hdr));
                            const uint32_t off = 54 + 1024, size = off + 640 * 480;
                            hdr[0] = 'B'; hdr[1] = 'M'; SDL_memcpy(hdr + 2, &size, 4); SDL_memcpy(hdr + 10, &off, 4);
                            const uint32_t hs = 40, wd = 640, ht = 480; const uint16_t planes = 1, bpp = 8;
                            SDL_memcpy(hdr + 14, &hs, 4); SDL_memcpy(hdr + 18, &wd, 4); SDL_memcpy(hdr + 22, &ht, 4);
                            SDL_memcpy(hdr + 26, &planes, 2); SDL_memcpy(hdr + 28, &bpp, 2);
                            for (int i = 0; i < 256; ++i)
                            {
                                const uint8_t *c = s->palette ? s->palette->rgba + 4 * i : NULL;
                                hdr[54 + 4 * i] = c ? c[2] : (uint8_t)i; hdr[55 + 4 * i] = c ? c[1] : (uint8_t)i; hdr[56 + 4 * i] = c ? c[0] : (uint8_t)i;
                            }
                            hdr[54 + 4 * 255] = 255; hdr[55 + 4 * 255] = 0; hdr[56 + 4 * 255] = 255;   // sentinel = magenta
                            SDL_RWwrite(f, hdr, sizeof(hdr), 1);
                            for (int y = 479; y >= 0; --y)
                                SDL_RWwrite(f, (const uint8_t *)s->imgData + y * 640, 640, 1);
                            SDL_RWclose(f);
                        }
                    }
                    ++dumpIdx;
                }
                logPrintf("traceu: %s vsPresent %d vsPrev %d rows %d-%d rec %u total %u pending %d", source,
                          !sameAsPresented, h1 != prevU, r0, r1, g_geom.recordedSincePresent, g_geom.polyCount, pending);
                prevU = h1;
            }
        }
        // "In a race": polygons recorded within the last 30 unlocks. (Not g_geom.polyCount: the texture cleanup
        // every 600 presents empties the polygon list, and a HUD-only unlock before the next 3D frame was then
        // presented without any OpenGL geometry: the whole sentinel area showed black for one frame.)
        if (s->imgData && g_geom.enabled && (g_geom.recordedSincePresent || unlocksWithoutPolys < 30))
        {
            // 3D frame. The game renders it into its own buffer (polygons recorded), then copies it into the
            // primary surface in strips of rows, one unlock per strip (rows 0-36, 37-106, 107-169, ...). Presenting
            // at the first strip drew the new OpenGL geometry over a sentinel mask that was mostly the previous
            // frame: moving objects were one frame off their mask (dark outlines on poles, lamps and trees,
            // parts of the AI cars such as the tail lights cut off for a frame). The frame is presented once the
            // copy is complete: the first unlock that changes nothing, or when the next frame's polygons start.
            if (g_geom.recordedSincePresent && !pending)
            {
                pending = 1;
                pendingRec = g_geom.recordedSincePresent;
                pendingUnlocks = 0;
            }
            if (pending)
            {
                const int nextFrame = g_geom.recordedSincePresent > pendingRec;
                if (!nextFrame && !sameAsPrevUnlock && ++pendingUnlocks < 12)
                {
                    ++s_skipped;
                    return;
                }
                pending = 0;
                unlocksWithoutPolys = 0;
            }
            else if (sameAsPresented || ++unlocksWithoutPolys < 30)
            {
                // between 3D frames the game also unlocks with only the HUD changed (clock): skipped while
                // 3D frames keep coming; after 30 unlocks without polygons (pause menu, end of race) every
                // changed image is presented
                ++s_skipped;
                return;
            }
        }
        else if (sameAsPresented)
        {
            ++s_skipped;
            return;
        }
        last1 = h1; last2 = h2; lastBuf = w;
    }
    static uint32_t n;
    if ((++n & 63) == 1)
        updateChild();   // the game may resize its window
    if (s->imgData)
    {
        if (++s_presents8 == 1)
            logPrintf("first 8-bit present (thread %u)", (unsigned)GetCurrentThreadId());
        static uint8_t grey[256 * 4];
        if (!s->palette && !grey[3])
            for (int i = 0; i < 256; ++i)
                grey[4 * i] = grey[4 * i + 1] = grey[4 * i + 2] = (uint8_t)i, grey[4 * i + 3] = 255;
        static int trace = -1;
        if (trace < 0)
            trace = SDL_getenv("NFS2_GL_TRACE") ? SDL_atoi(SDL_getenv("NFS2_GL_TRACE")) : 0;
        if (trace > 0 && g_geom.polyCount)
        {
            --trace;
            logPrintf("trace: present from %s, thread %u, new polys %u", source, (unsigned)GetCurrentThreadId(), g_geom.recordedSincePresent);
        }
        glrPresent8(s->imgData, s->palette ? s->palette->rgba : grey, g_geom.enabled);
    }
    else if (s->img16)
    {
        if (++s_presents16 == 1)
            logPrintf("first 16-bit present (thread %u)", (unsigned)GetCurrentThreadId());
        glrPresent16(s->img16);
    }
}

static void copyPalette(DirectDrawPalette *p, LPPALETTEENTRY src, DWORD first, DWORD count)
{
    for (DWORD i = 0; i < count && first + i < 256; ++i)
    {
        uint8_t *d = &p->rgba[4 * (first + i)];
        d[0] = src[i].peRed;
        d[1] = src[i].peGreen;
        d[2] = src[i].peBlue;
        d[3] = 255;
    }
}

/**/

static STDCALL uint32_t Palette_QueryInterface(DirectDrawPalette **this, REFIID riid, void **ppvObject) { *ppvObject = this; return 0; }
static STDCALL uint32_t Palette_AddRef(DirectDrawPalette **this) { return 0; }
static STDCALL uint32_t Palette_Release(DirectDrawPalette **this)
{
    if (--(*this)->ref == 0)
    {
        SDL_free(*this);
        SDL_free(this);
    }
    return 0;
}
static STDCALL uint32_t Palette_GetCaps(DirectDrawPalette **this, LPDWORD lpdwCaps) { return 0; }
static STDCALL uint32_t Palette_GetEntries(DirectDrawPalette **this, DWORD dwFlags, DWORD dwBase, DWORD dwNumEntries, LPPALETTEENTRY lpEntries) { return 0; }
static STDCALL uint32_t Palette_Initialize(DirectDrawPalette **this, LPDIRECTDRAW lpDD, DWORD dwFlags, LPPALETTEENTRY lpDDColorTable) { return 0; }
static STDCALL uint32_t Palette_SetEntries(DirectDrawPalette **this, DWORD dwFlags, DWORD dwStartingEntry, DWORD dwCount, LPPALETTEENTRY lpEntries)
{
    copyPalette(*this, lpEntries, dwStartingEntry, dwCount);
    return 0;
}

/**/

static STDCALL uint32_t Surface_QueryInterface(DirectDrawSurface **this, REFIID riid, void **ppvObject) { *ppvObject = this; return 0; }
static STDCALL uint32_t Surface_AddRef(DirectDrawSurface **this) { return 0; }
static STDCALL uint32_t Surface_Release(DirectDrawSurface **this)
{
    if (--(*this)->ref == 0)
    {
        if (!(*this)->isAttached)
        {
            // the attached back buffer shares the pixel buffers
            SDL_free((*this)->imgData);
            SDL_free((*this)->img16);
        }
        SDL_free(*this);
        SDL_free(this);
    }
    return 0;
}
static STDCALL uint32_t Surface_AddAttachedSurface(DirectDrawSurface **this, LPDIRECTDRAWSURFACE2 a) { return 0; }
static STDCALL uint32_t Surface_AddOverlayDirtyRect(DirectDrawSurface **this, LPRECT a) { return 0; }
static STDCALL uint32_t Surface_Blt(DirectDrawSurface **this, LPRECT a, LPDIRECTDRAWSURFACE2 b, LPRECT c, DWORD d, LPDDBLTFX e) { return 0; }
static STDCALL uint32_t Surface_BltBatch(DirectDrawSurface **this, LPDDBLTBATCH a, DWORD b, DWORD c) { return 0; }
static STDCALL uint32_t Surface_BltFast(DirectDrawSurface **this, DWORD a, DWORD b, LPDIRECTDRAWSURFACE2 c, LPRECT d, DWORD e) { return 0; }
static STDCALL uint32_t Surface_DeleteAttachedSurface(DirectDrawSurface **this, DWORD a, LPDIRECTDRAWSURFACE2 b) { return 0; }
static STDCALL uint32_t Surface_EnumAttachedSurfaces(DirectDrawSurface **this, LPVOID a, LPDDENUMSURFACESCALLBACK b) { return 0; }
static STDCALL uint32_t Surface_EnumOverlayZOrders(DirectDrawSurface **this, DWORD a, LPVOID b, LPDDENUMSURFACESCALLBACK c) { return 0; }
static STDCALL uint32_t Surface_Flip(DirectDrawSurface **this, LPDIRECTDRAWSURFACE2 a, DWORD b)
{
    present(*this, "Flip");
    return 0;
}
static STDCALL uint32_t Surface_GetAttachedSurface(DirectDrawSurface **this, LPDDSCAPS lpDDSCaps, LPDIRECTDRAWSURFACE2 **lplpDDAttachedSurface)
{
    DirectDrawSurface *surface = SDL_malloc(sizeof(DirectDrawSurface));
    SDL_memcpy(surface, *this, sizeof(DirectDrawSurface));
    surface->ref = 1;
    surface->isAttached = 1;
    *lplpDDAttachedSurface = SDL_malloc(sizeof(void *));
    **lplpDDAttachedSurface = (LPDIRECTDRAWSURFACE2)surface;
    return 0;
}
static STDCALL uint32_t Surface_GetBltStatus(DirectDrawSurface **this, DWORD a) { return 0; }
static STDCALL uint32_t Surface_GetCaps(DirectDrawSurface **this, LPDDSCAPS a) { return 0; }
static STDCALL uint32_t Surface_GetClipper(DirectDrawSurface **this, LPDIRECTDRAWCLIPPER *a) { return 0; }
static STDCALL uint32_t Surface_GetColorKey(DirectDrawSurface **this, DWORD a, LPDDCOLORKEY b) { return 0; }
static STDCALL uint32_t Surface_GetDC(DirectDrawSurface **this, HDC *a) { return 0; }
static STDCALL uint32_t Surface_GetFlipStatus(DirectDrawSurface **this, DWORD a) { return 0; }
static STDCALL uint32_t Surface_GetOverlayPosition(DirectDrawSurface **this, LPLONG a, LPLONG b) { return 0; }
static STDCALL uint32_t Surface_GetPalette(DirectDrawSurface **this, LPDIRECTDRAWPALETTE *a) { return 0; }
static STDCALL uint32_t Surface_GetPixelFormat(DirectDrawSurface **this, LPDDPIXELFORMAT a) { return 0; }
static STDCALL uint32_t Surface_GetSurfaceDesc(DirectDrawSurface **this, LPDDSURFACEDESC lpDDSurfaceDesc)
{
    SDL_memcpy(lpDDSurfaceDesc, g_currentDisplayMode, sizeof(DDSURFACEDESC));
    return 0;
}
static STDCALL uint32_t Surface_Initialize(DirectDrawSurface **this, LPDIRECTDRAW a, LPDDSURFACEDESC b) { return 0; }
static STDCALL uint32_t Surface_IsLost(DirectDrawSurface **this) { return 0; }
static STDCALL uint32_t Surface_Lock(DirectDrawSurface **this, LPRECT lpDestRect, LPDDSURFACEDESC lpDDSurfaceDesc, DWORD dwFlags, HANDLE hEvent)
{
    SDL_memcpy(lpDDSurfaceDesc, g_currentDisplayMode, sizeof(DDSURFACEDESC));
    lpDDSurfaceDesc->lpSurface = (*this)->imgData ? (void *)(*this)->imgData : (void *)(*this)->img16;
    return 0;
}
static STDCALL uint32_t Surface_ReleaseDC(DirectDrawSurface **this, HDC a) { return 0; }
static STDCALL uint32_t Surface_Restore(DirectDrawSurface **this) { return 0; }
static STDCALL uint32_t Surface_SetClipper(DirectDrawSurface **this, LPDIRECTDRAWCLIPPER a) { return 0; }
static STDCALL uint32_t Surface_SetColorKey(DirectDrawSurface **this, DWORD a, LPDDCOLORKEY b) { return 0; }
static STDCALL uint32_t Surface_SetOverlayPosition(DirectDrawSurface **this, LONG a, LONG b) { return 0; }
static STDCALL uint32_t Surface_SetPalette(DirectDrawSurface **this, LPDIRECTDRAWPALETTE a) { return 0; }
static STDCALL uint32_t Surface_Unlock(DirectDrawSurface **this, LPVOID lpSurfaceData)
{
    if ((*this)->isAttached == 0)
        present(*this, "Unlock");
    return 0;
}
static STDCALL uint32_t Surface_UpdateOverlay(DirectDrawSurface **this, LPRECT a, LPDIRECTDRAWSURFACE2 b, LPRECT c, DWORD d, LPDDOVERLAYFX e) { return 0; }
static STDCALL uint32_t Surface_UpdateOverlayDisplay(DirectDrawSurface **this, DWORD a) { return 0; }
static STDCALL uint32_t Surface_UpdateOverlayZOrder(DirectDrawSurface **this, DWORD a, LPDIRECTDRAWSURFACE2 b) { return 0; }
static STDCALL uint32_t Surface_GetDDInterface(DirectDrawSurface **this, LPVOID *a) { return 0; }
static STDCALL uint32_t Surface_PageLock(DirectDrawSurface **this, DWORD a) { return 0; }
static STDCALL uint32_t Surface_PageUnlock(DirectDrawSurface **this, DWORD a) { return 0; }

/**/

static STDCALL uint32_t DDraw_QueryInterface(DirectDraw **this, REFIID riid, void **ppvObject)
{
    ++(*this)->ref;
    *ppvObject = this;
    return 0;
}
static STDCALL uint32_t DDraw_AddRef(DirectDraw **this) { return 0; }
static STDCALL uint32_t DDraw_Release(DirectDraw **this)
{
    if (--(*this)->ref == 0)
    {
        logPrintf("DirectDraw released (8-bit presents %u, 16-bit presents %u, skipped unchanged %u)", s_presents8, s_presents16, s_skipped);
        g_geom.enabled = 0;
        glrShutdown();
        if (s_renderer)
        {
            if (s_tex8) SDL_DestroyTexture(s_tex8);
            if (s_tex16) SDL_DestroyTexture(s_tex16);
            SDL_DestroyRenderer(s_renderer);
            s_renderer = NULL;
            s_tex8 = s_tex16 = NULL;
        }
        SDL_DestroyWindow((*this)->win);
        if ((*this)->palette)
            (*this)->palette->Release(&(*this)->palette);   // the game doesn't free it
        SDL_free(*this);
        SDL_free(this);
        SDL_QuitSubSystem(SDL_INIT_VIDEO | SDL_INIT_EVENTS);
    }
    return 0;
}
static STDCALL uint32_t DDraw_Compact(DirectDraw **this) { return 0; }
static STDCALL uint32_t DDraw_CreateClipper(DirectDraw **this, DWORD a, LPDIRECTDRAWCLIPPER *b, IUnknown *c) { return 0; }
static STDCALL uint32_t DDraw_CreatePalette(DirectDraw **this, DWORD dwFlags, LPPALETTEENTRY lpColorTable, LPDIRECTDRAWPALETTE **lplpDDPalette, IUnknown *pUnkOuter)
{
    DirectDrawPalette *palette = SDL_calloc(1, sizeof(DirectDrawPalette));
    palette->ref = 1;
    *lplpDDPalette = SDL_malloc(sizeof(void *));
    **lplpDDPalette = (LPDIRECTDRAWPALETTE)palette;
    palette->QueryInterface = Palette_QueryInterface;
    palette->AddRef = Palette_AddRef;
    palette->Release = Palette_Release;
    palette->GetCaps = Palette_GetCaps;
    palette->GetEntries = Palette_GetEntries;
    palette->Initialize = Palette_Initialize;
    palette->SetEntries = Palette_SetEntries;
    copyPalette(palette, lpColorTable, 0, 256);
    (*this)->palette = palette;
    return 0;
}
static STDCALL uint32_t DDraw_CreateSurface(DirectDraw **this, LPDDSURFACEDESC lpDDSurfaceDesc, LPDIRECTDRAWSURFACE **lplpDDSurface, IUnknown *pUnkOuter)
{
    DirectDrawSurface *surface = SDL_calloc(1, sizeof(DirectDrawSurface));
    surface->ref = 1;
    *lplpDDSurface = SDL_malloc(sizeof(void *));
    **lplpDDSurface = (LPDIRECTDRAWSURFACE)surface;

    surface->QueryInterface = Surface_QueryInterface;
    surface->AddRef = Surface_AddRef;
    surface->Release = Surface_Release;
    surface->AddAttachedSurface = Surface_AddAttachedSurface;
    surface->AddOverlayDirtyRect = Surface_AddOverlayDirtyRect;
    surface->Blt = Surface_Blt;
    surface->BltBatch = Surface_BltBatch;
    surface->BltFast = Surface_BltFast;
    surface->DeleteAttachedSurface = Surface_DeleteAttachedSurface;
    surface->EnumAttachedSurfaces = Surface_EnumAttachedSurfaces;
    surface->EnumOverlayZOrders = Surface_EnumOverlayZOrders;
    surface->Flip = Surface_Flip;
    surface->GetAttachedSurface = Surface_GetAttachedSurface;
    surface->GetBltStatus = Surface_GetBltStatus;
    surface->GetCaps = Surface_GetCaps;
    surface->GetClipper = Surface_GetClipper;
    surface->GetColorKey = Surface_GetColorKey;
    surface->GetDC = Surface_GetDC;
    surface->GetFlipStatus = Surface_GetFlipStatus;
    surface->GetOverlayPosition = Surface_GetOverlayPosition;
    surface->GetPalette = Surface_GetPalette;
    surface->GetPixelFormat = Surface_GetPixelFormat;
    surface->GetSurfaceDesc = Surface_GetSurfaceDesc;
    surface->Initialize = Surface_Initialize;
    surface->IsLost = Surface_IsLost;
    surface->Lock = Surface_Lock;
    surface->ReleaseDC = Surface_ReleaseDC;
    surface->Restore = Surface_Restore;
    surface->SetClipper = Surface_SetClipper;
    surface->SetColorKey = Surface_SetColorKey;
    surface->SetOverlayPosition = Surface_SetOverlayPosition;
    surface->SetPalette = Surface_SetPalette;
    surface->Unlock = Surface_Unlock;
    surface->UpdateOverlay = Surface_UpdateOverlay;
    surface->UpdateOverlayDisplay = Surface_UpdateOverlayDisplay;
    surface->UpdateOverlayZOrder = Surface_UpdateOverlayZOrder;
    surface->GetDDInterface = Surface_GetDDInterface;
    surface->PageLock = Surface_PageLock;
    surface->PageUnlock = Surface_PageUnlock;

    if (g_currentDisplayMode == g_displayMode8)
        surface->imgData = SDL_calloc(1, 640 * 480);
    else
        surface->img16 = SDL_calloc(1, 640 * 480 * 2);
    surface->palette = (*this)->palette;   // created earlier by the game
    logPrintf("CreateSurface %s (flags 0x%x caps 0x%x)", surface->imgData ? "8 bpp" : "16 bpp",
              (unsigned)lpDDSurfaceDesc->dwFlags, (unsigned)lpDDSurfaceDesc->ddsCaps.dwCaps);
    return 0;
}
static STDCALL uint32_t DDraw_DuplicateSurface(DirectDraw **this, LPDIRECTDRAWSURFACE a, LPDIRECTDRAWSURFACE *b) { return 0; }
static STDCALL uint32_t DDraw_EnumDisplayModes(DirectDraw **this, DWORD dwFlags, LPDDSURFACEDESC lpDDSurfaceDesc, LPVOID lpContext, LPDDENUMMODESCALLBACK lpEnumModesCallback)
{
    lpEnumModesCallback((LPDDSURFACEDESC)g_displayMode16, lpContext);
    lpEnumModesCallback((LPDDSURFACEDESC)g_displayMode8, lpContext);
    return 0;
}
static STDCALL uint32_t DDraw_EnumSurfaces(DirectDraw **this, DWORD a, LPDDSURFACEDESC b, LPVOID c, LPDDENUMSURFACESCALLBACK d) { return 0; }
static STDCALL uint32_t DDraw_FlipToGDISurface(DirectDraw **this) { return 0; }
static STDCALL uint32_t DDraw_GetCaps(DirectDraw **this, LPDDCAPS lpDDDriverCaps, LPDDCAPS lpDDHELCaps)
{
    SDL_memset(lpDDDriverCaps, 0, sizeof(DDCAPS));
    SDL_memset(lpDDHELCaps, 0, sizeof(DDCAPS));
    return 0;
}
static STDCALL uint32_t DDraw_GetDisplayMode(DirectDraw **this, LPDDSURFACEDESC lpDDSurfaceDesc)
{
    SDL_memcpy(lpDDSurfaceDesc, g_currentDisplayMode, sizeof(DDSURFACEDESC));
    return 0;
}
static STDCALL uint32_t DDraw_GetFourCCCodes(DirectDraw **this, LPDWORD a, LPDWORD b) { return 0; }
static STDCALL uint32_t DDraw_GetGDISurface(DirectDraw **this, LPDIRECTDRAWSURFACE *a) { return 0; }
static STDCALL uint32_t DDraw_GetMonitorFrequency(DirectDraw **this, LPDWORD a) { return 0; }
static STDCALL uint32_t DDraw_GetScanLine(DirectDraw **this, LPDWORD a) { return 0; }
static STDCALL uint32_t DDraw_GetVerticalBlankStatus(DirectDraw **this, BOOL *a) { return 0; }
static STDCALL uint32_t DDraw_Initialize(DirectDraw **this, GUID *a) { return 0; }
static STDCALL uint32_t DDraw_RestoreDisplayMode(DirectDraw **this) { return 0; }
static STDCALL uint32_t DDraw_SetCooperativeLevel(DirectDraw **this, HWND hWnd, DWORD dwFlags)
{
    RECT r;
    GetWindowRect(hWnd, &r);
    logPrintf("SetCooperativeLevel (thread %u) hwnd %p flags 0x%x, window %ld,%ld-%ld,%ld style 0x%08lx", (unsigned)GetCurrentThreadId(),
              (void *)hWnd, (unsigned)dwFlags, r.left, r.top, r.right, r.bottom, GetWindowLongA(hWnd, GWL_STYLE));
    if ((*this)->win)
        return 0;
    const int wantGL = !SDL_getenv("NFS2_GL_DISABLE");
    s_hwnd = hWnd;
    winmodeApply(hWnd, glrDisplayAspect());   // Windowed=1: normal resizable window, before the GL child exists
    if (wantGL)
    {
        SDL_SetHint(SDL_HINT_VIDEO_FOREIGN_WINDOW_OPENGL, "1");
        SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 8);   // destination alpha = OpenGL coverage (glrender.c fallback pass)
        s_child = createChild(hWnd);
        if (!s_gameProc)
            s_gameProc = (WNDPROC)SetWindowLongA(hWnd, GWL_WNDPROC, (LONG)gameProc);
    }
    (*this)->win = SDL_CreateWindowFrom(s_child ? s_child : hWnd);
    if (!(*this)->win)
    {
        logPrintf("SDL_CreateWindowFrom failed: %s", SDL_GetError());
        return 0;
    }
    {
        size_t size = 0;
        char *text = SDL_LoadFile("DDNGL.txt", &size);
        detailInstall(detailParseLevel(text), logPrintf);   // DetailLevel=0..3 (detail.c, shared with ddnfs.dll)
        brightnessInstall(logPrintf);                         // F10 / Shift+F10 (brightness.c, shared with ddnfs.dll)
        SDL_free(text);
    }
    glrDisplayAspect();   // reads DDNGL.txt and installs the Hor+ patch (AspectRatio) before any race
    s_useGL = wantGL && glrInit((*this)->win);
    if (s_useGL)
    {
        if (SDL_getenv("NFS2_SOFTWARE_3D"))
            logPrintf("NFS2_SOFTWARE_3D set: 3D stays software rendered (OpenGL only presents)");
        else
        {
            if (!s_hookInstalled)
            {
                s_hookInstalled = glpolyInstall();
                if (s_hookInstalled)
                    glskyInstall();   // GlideSky=1 (glsky.c)
            }
            g_geom.enabled = s_hookInstalled;
        }
        logPrintf("presentation: OpenGL, 3D path %s", g_geom.enabled ? "OpenGL" : "software");
    }
    else
    {
        logPrintf("presentation: SDL_Renderer fallback (OpenGL unavailable)");
        s_renderer = SDL_CreateRenderer((*this)->win, -1, 0);
        if (!s_renderer)
            logPrintf("SDL_CreateRenderer failed: %s", SDL_GetError());
    }
    return 0;
}
static STDCALL uint32_t DDraw_SetDisplayMode(DirectDraw **this, DWORD dwWidth, DWORD dwHeight, DWORD dwBPP, WORD dwRefreshRate, DWORD dwFlags)
{
    logPrintf("SetDisplayMode %ux%u %u bpp", (unsigned)dwWidth, (unsigned)dwHeight, (unsigned)dwBPP);
    if (dwBPP == 16)
        g_currentDisplayMode = g_displayMode16;
    else if (dwBPP == 8)
        g_currentDisplayMode = g_displayMode8;
    return 0;
}
static STDCALL uint32_t DDraw_WaitForVerticalBlank(DirectDraw **this, DWORD a, HANDLE b) { return 0; }
static STDCALL uint32_t DDraw_GetAvailableVidMem(DirectDraw **this, LPDWORD a, LPDWORD b) { return 0; }

__declspec(dllexport) STDCALL uint32_t DirectDrawCreNFS(void *lpGUID, DirectDraw ***lplpDD, void *pUnkOuter)
{
    logOpen();
    logPrintf("DDNGL.dll (NFSIISEN OpenGL wrapper) - DirectDrawCreate");

    SetProcessAffinityMask(GetCurrentProcess(), 1); // Game can't run properly on multicore CPUs

    if (SDL_InitSubSystem(SDL_INIT_VIDEO) != 0)
    {
        logPrintf("SDL_InitSubSystem(VIDEO) failed: %s", SDL_GetError());
        ExitProcess(100);
    }
    SDL_version v;
    SDL_GetVersion(&v);
    logPrintf("SDL %d.%d.%d, video driver %s", v.major, v.minor, v.patch, SDL_GetCurrentVideoDriver());

    DirectDraw *ddraw = SDL_calloc(1, sizeof(DirectDraw));
    ddraw->ref = 1;
    *lplpDD = SDL_malloc(sizeof(void *));
    **lplpDD = ddraw;

    ddraw->QueryInterface = DDraw_QueryInterface;
    ddraw->AddRef = DDraw_AddRef;
    ddraw->Release = DDraw_Release;
    ddraw->Compact = DDraw_Compact;
    ddraw->CreateClipper = DDraw_CreateClipper;
    ddraw->CreatePalette = DDraw_CreatePalette;
    ddraw->CreateSurface = DDraw_CreateSurface;
    ddraw->DuplicateSurface = DDraw_DuplicateSurface;
    ddraw->EnumDisplayModes = DDraw_EnumDisplayModes;
    ddraw->EnumSurfaces = DDraw_EnumSurfaces;
    ddraw->FlipToGDISurface = DDraw_FlipToGDISurface;
    ddraw->GetCaps = DDraw_GetCaps;
    ddraw->GetDisplayMode = DDraw_GetDisplayMode;
    ddraw->GetFourCCCodes = DDraw_GetFourCCCodes;
    ddraw->GetGDISurface = DDraw_GetGDISurface;
    ddraw->GetMonitorFrequency = DDraw_GetMonitorFrequency;
    ddraw->GetScanLine = DDraw_GetScanLine;
    ddraw->GetVerticalBlankStatus = DDraw_GetVerticalBlankStatus;
    ddraw->Initialize = DDraw_Initialize;
    ddraw->RestoreDisplayMode = DDraw_RestoreDisplayMode;
    ddraw->SetCooperativeLevel = DDraw_SetCooperativeLevel;
    ddraw->SetDisplayMode = DDraw_SetDisplayMode;
    ddraw->WaitForVerticalBlank = DDraw_WaitForVerticalBlank;
    ddraw->GetAvailableVidMem = DDraw_GetAvailableVidMem;
    return 0;
}

__declspec(dllexport) STDCALL uint32_t DirectDrawEnumeraNFS(void *lpCallback, void *lpContext)
{
    return 0;
}
