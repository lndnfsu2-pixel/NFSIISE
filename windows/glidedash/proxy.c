// glidedash: Glide 2.x proxy DLL for the original 3dfx executable of NFS II SE (NFS2SEA.EXE).
//
// The game loads "glide2x.dll" and resolves ~50 functions with GetProcAddress. This DLL takes
// that name, forwards every call to the real Glide implementation (Glide2x_real.dll next to it,
// e.g. dgVoodoo2's Glide2x.dll renamed) and hooks grBufferSwap so extra 2D elements (the in-car
// dashboard, which the 3dfx executable does not have) can be drawn on top of each frame with
// plain Glide calls.
//
// No C runtime: the game runs with Windows compatibility shims (EmulateHeap, ...) and a modern
// CRT inside the process crashed in AcGenral.dll. Only kernel32/user32 are used; see rt.c for
// the few libc functions the compiler may emit. Build: 32-bit, see build.ps1.

#include <windows.h>
#include "dash.h"
#include "cheats.h"   // B:\DEV\src-zaps\NFSIISEN-GL\src (cheats.txt, shared with the other exes)

#define X(i, name, cname) name,
static const char* const g_names[] = {
#include "functions.inc"
};
#undef X
enum { FUNCTION_COUNT = sizeof(g_names) / sizeof(g_names[0]) };

void* g_table[FUNCTION_COUNT];
static HMODULE g_real;
static HMODULE g_self;

void dashLog(const char* text)
{
    static int enabled = -1;
    if (enabled < 0)
        enabled = GetEnvironmentVariableA("GLIDEDASH_LOG", NULL, 0) != 0;
    if (!enabled)
        return;
    HANDLE f = CreateFileA("glidedash.log", FILE_APPEND_DATA, FILE_SHARE_READ, NULL, OPEN_ALWAYS, 0, NULL);
    if (f == INVALID_HANDLE_VALUE)
        return;
    DWORD written;
    WriteFile(f, text, (DWORD)lstrlenA(text), &written, NULL);
    WriteFile(f, "\r\n", 2, &written, NULL);
    CloseHandle(f);
}

void dashLogf(const char* fmt, ...)
{
    char buf[512];
    va_list args;
    va_start(args, fmt);
    wvsprintfA(buf, fmt, args);
    va_end(args);
    dashLog(buf);
}

// Value text of "Key=value" in glidedash.txt next to this DLL ('#'/';' lines are comments),
// spaces skipped, up to the end of the line; NULL when the file or the key is missing.
const char* dashConfigText(const char* key)
{
    static char text[2048];
    static int loaded;
    if (!loaded)
    {
        loaded = 1;
        char path[MAX_PATH];
        GetModuleFileNameA(g_self, path, MAX_PATH);
        int n = lstrlenA(path);
        while (n > 0 && path[n - 1] != '\\')
            --n;
        lstrcpyA(path + n, "glidedash.txt");
        HANDLE f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
        if (f != INVALID_HANDLE_VALUE)
        {
            DWORD got = 0;
            ReadFile(f, text, sizeof(text) - 1, &got, NULL);
            text[got] = 0;
            CloseHandle(f);
        }
    }
    const int keyLen = lstrlenA(key);
    for (const char* line = text; *line; )
    {
        while (*line == ' ' || *line == '\t')
            ++line;
        if (CompareStringA(LOCALE_INVARIANT, NORM_IGNORECASE, line, keyLen, key, keyLen) == CSTR_EQUAL)
        {
            const char* p = line + keyLen;
            while (*p == ' ' || *p == '\t')
                ++p;
            if (*p == '=')
            {
                ++p;
                while (*p == ' ' || *p == '\t')
                    ++p;
                return p;
            }
        }
        while (*line && *line != '\n')
            ++line;
        if (*line)
            ++line;
    }
    return NULL;
}

// Setting "Key=number" from glidedash.txt. Returns 'fallback' when the file or the key is missing.
int dashConfig(const char* key, int fallback)
{
    const char* p = dashConfigText(key);
    if (!p || *p < '0' || *p > '9')
        return fallback;
    int value = 0;
    for (; *p >= '0' && *p <= '9'; ++p)
        value = value * 10 + (*p - '0');
    return value;
}

void* __cdecl resolve(int index)
{
    if (!g_real)
    {
        char path[MAX_PATH];
        GetModuleFileNameA(g_self, path, MAX_PATH);
        int n = lstrlenA(path);
        while (n > 0 && path[n - 1] != '\\')
            --n;
        lstrcpyA(path + n, "Glide2x_real.dll");
        g_real = LoadLibraryA(path);
        dashLogf("glidedash: real Glide %s -> %p", path, (void*)g_real);
        if (!g_real)
        {
            MessageBoxA(NULL, "Glide2x_real.dll nao encontrado (renomeie o Glide2x.dll do dgVoodoo2).", "glidedash", MB_ICONERROR);
            ExitProcess(1);
        }
    }
    if (!g_table[index])
    {
        g_table[index] = (void*)GetProcAddress(g_real, g_names[index]);
        if (!g_table[index])
        {
            MessageBoxA(NULL, g_names[index], "glidedash: funcao ausente no Glide real", MB_ICONERROR);
            ExitProcess(1);
        }
    }
    return g_table[index];
}

// Any export of the real Glide DLL (not only the ones the game uses).
void* glideFunction(const char* name)
{
    resolve(0);
    void* f = (void*)GetProcAddress(g_real, name);
    if (!f)
        dashLogf("glidedash: real Glide has no %s", name);
    return f;
}

// Forwarding stubs: stdcall arguments stay untouched on the stack, eax/ecx/edx are scratch.
#define X(i, name, cname) \
    __attribute__((naked)) void stub_##cname(void) \
    { \
        __asm__("movl _g_table+4*" #i ", %eax\n" \
                "testl %eax, %eax\n" \
                "jnz 1f\n" \
                "pushl $" #i "\n" \
                "call _resolve\n" \
                "addl $4, %esp\n" \
                "1: jmp *%eax\n"); \
    }
#include "functions.inc"
#undef X

void __stdcall hook_grBufferSwap(int swapInterval)
{
    static void (__stdcall *real)(int);
    if (!real)
        real = (void (__stdcall *)(int))glideFunction("_grBufferSwap@4");
    watchdogFrame();
    dashDraw();
    cheatsFrame(&cheatsSEA, dashLogf);   // cheats.txt while the main menu runs (log: glidedash.log, GLIDEDASH_LOG=1)
    real(swapInterval);
}

void __stdcall hook_grDrawTriangle(const void* a, const void* b, const void* c)
{
    static void (__stdcall *real)(const void*, const void*, const void*);
    if (!real)
        real = (void (__stdcall *)(const void*, const void*, const void*))glideFunction("_grDrawTriangle@12");
    dashTriangle(&a, &b, &c);                    // counts, may substitute shifted copies
    real(a, b, c);
}

// Hooks that only notify dash.c (state tracking / tracing) and forward.
#define NOTIFY_HOOK(cname, decorated, params, args, eventArgs) \
    void __stdcall hook_##cname params \
    { \
        static void (__stdcall *real) params; \
        if (!real) \
            real = (void (__stdcall *) params)glideFunction(decorated); \
        dashEvent eventArgs; \
        real args; \
    }

NOTIFY_HOOK(grDepthBufferMode, "_grDepthBufferMode@4", (int mode), (mode), ("grDepthBufferMode", mode, 0, 0, 0))
NOTIFY_HOOK(grDepthMask, "_grDepthMask@4", (int enable), (enable), ("grDepthMask", enable, 0, 0, 0))
NOTIFY_HOOK(grFogMode, "_grFogMode@4", (int mode), (mode), ("grFogMode", mode, 0, 0, 0))
NOTIFY_HOOK(grRenderBuffer, "_grRenderBuffer@4", (int buffer), (buffer), ("grRenderBuffer", buffer, 0, 0, 0))
NOTIFY_HOOK(grBufferClear, "_grBufferClear@12", (int color, int alpha, int depth), (color, alpha, depth), ("grBufferClear", color, alpha, depth, 0))

void __stdcall hook_grClipWindow(int x0, int y0, int x1, int y1)
{
    static void (__stdcall *real)(int, int, int, int);
    if (!real)
        real = (void (__stdcall *)(int, int, int, int))glideFunction("_grClipWindow@16");
    dashEvent("grClipWindow", x0, y0, x1, y1);
    dashClipWindow(x0, y0, x1, y1);
    real(x0, y0, x1, y1);
}

void __stdcall hook_grGammaCorrectionValue(float value)
{
    static void (__stdcall *real)(float);
    if (!real)
        real = (void (__stdcall *)(float))glideFunction("_grGammaCorrectionValue@4");
    dashGamma(value);
    real(value);
}

int __stdcall hook_grLfbLock(int type, int buffer, int writeMode, int origin, int pixelPipeline, void* info)
{
    static int (__stdcall *real)(int, int, int, int, int, void*);
    if (!real)
        real = (int (__stdcall *)(int, int, int, int, int, void*))glideFunction("_grLfbLock@24");
    dashEvent("grLfbLock", type, buffer, writeMode, pixelPipeline);
    return real(type, buffer, writeMode, origin, pixelPipeline, info);
}

int __stdcall hook_grLfbWriteRegion(int buffer, int x, int y, int format, int w, int h, int stride, void* data)
{
    static int (__stdcall *real)(int, int, int, int, int, int, int, void*);
    if (!real)
        real = (int (__stdcall *)(int, int, int, int, int, int, int, void*))glideFunction("_grLfbWriteRegion@32");
    dashEvent("grLfbWriteRegion", x, y, w, h);
    return real(buffer, x, y, format, w, h, stride, data);
}

int __stdcall hook_grSstWinOpen(unsigned hwnd, int resolution, int refresh, int colorFormat, int origin, int colorBuffers, int auxBuffers)
{
    static int (__stdcall *real)(unsigned, int, int, int, int, int, int);
    if (!real)
        real = (int (__stdcall *)(unsigned, int, int, int, int, int, int))glideFunction("_grSstWinOpen@28");
    watchdogWindowOpened();   // before the real call: the start hang may be inside it
    const int result = real(hwnd, resolution, refresh, colorFormat, origin, colorBuffers, auxBuffers);
    dashWindowOpened(resolution, origin);
    return result;
}


void __stdcall hook_grSstWinClose(void)
{
    static void (__stdcall *real)(void);
    if (!real)
        real = (void (__stdcall *)(void))glideFunction("_grSstWinClose@0");
    watchdogWindowClosed();
    real();
}

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID reserved)
{
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH)
    {
        g_self = instance;
        DisableThreadLibraryCalls(instance);
        lodApply();
        aspectApply();
        dgVoodooSync(instance);
    }
    return TRUE;
}
