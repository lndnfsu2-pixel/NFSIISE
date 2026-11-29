// Hang watchdog for NFS2SEA.EXE (glidedash.txt HangWatchdog=<seconds>, 0 = off, default 20).
//
// NFS2SEA sometimes hangs on a black screen right after grSstWinOpen (~1 start in 3). In dgVoodoo's
// exclusive full screen that black window covers everything (Task Manager cannot be reached) and on
// 2026-11-22 it forced a hard reset. This thread watches grBufferSwap: when the Glide window is open,
// the game window is in the foreground and no frame was swapped for HangWatchdog seconds, it writes
// where the main thread is stuck to glidedash_hang.log (always, without GLIDEDASH_LOG), minimizes the
// window and terminates the process. A game that was alt-tabbed away (not foreground) is left alone.
// If the main thread is stuck inside the kernel/driver, TerminateProcess may not complete, but the
// log still tells where it hung.

#include <windows.h>
#include "dash.h"

int dashConfig(const char* key, int fallback);

static volatile LONG g_open;        // between grSstWinOpen and grSstWinClose
static volatile DWORD g_lastSwap;   // GetTickCount of the last grBufferSwap (or of grSstWinOpen)
static volatile LONG g_swaps;
static DWORD g_mainThreadId;          // thread that called grSstWinOpen
static volatile DWORD g_frameThreadId; // thread that calls grBufferSwap (may differ)
static DWORD g_limitMs;
static LONG g_started;

static void hangLog(const char* fmt, ...)
{
    char buf[512];
    va_list args;
    va_start(args, fmt);
    wvsprintfA(buf, fmt, args);
    va_end(args);
    HANDLE f = CreateFileA("glidedash_hang.log", FILE_APPEND_DATA, FILE_SHARE_READ, NULL, OPEN_ALWAYS, 0, NULL);
    if (f != INVALID_HANDLE_VALUE)
    {
        DWORD written;
        WriteFile(f, buf, (DWORD)lstrlenA(buf), &written, NULL);
        WriteFile(f, "\r\n", 2, &written, NULL);
        CloseHandle(f);
    }
    dashLog(buf);
}

// "module+offset" for an address, or "?" when it is not inside a loaded module.
static void describe(DWORD address, char* out)
{
    HMODULE module = NULL;
    char path[MAX_PATH];
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           (LPCSTR)address, &module) && module && GetModuleFileNameA(module, path, MAX_PATH))
    {
        const char* name = path;
        for (const char* p = path; *p; ++p)
            if (*p == '\\')
                name = p + 1;
        wsprintfA(out, "%s+%x", name, address - (DWORD)module);
    }
    else
        lstrcpyA(out, "?");
}

static volatile LONG g_foregroundAtFrame;   // the game owned the foreground at the last grBufferSwap

static int ownsForeground(void)
{
    HWND window = GetForegroundWindow();
    DWORD pid = 0;
    if (window)
        GetWindowThreadProcessId(window, &pid);
    return window && pid == GetCurrentProcessId();
}

// Foreground for the hang decision: ours, or Windows' "Ghost" window (class "Ghost", owned by dwm/explorer) that replaces
// a window whose thread stopped answering, when the game was in front at its last frame.
static int hungInForeground(void)
{
    if (ownsForeground())
        return 1;
    char name[16];
    HWND window = GetForegroundWindow();
    return g_foregroundAtFrame && window && GetClassNameA(window, name, sizeof name) && !lstrcmpA(name, "Ghost");
}

static void reportThread(DWORD threadId, const char* label)
{
    HANDLE thread = OpenThread(THREAD_GET_CONTEXT | THREAD_SUSPEND_RESUME | THREAD_QUERY_INFORMATION, FALSE, threadId);
    if (!thread)
    {
        hangLog("watchdog: OpenThread(%d) failed %d", (int)threadId, (int)GetLastError());
        return;
    }
    CONTEXT context;
    context.ContextFlags = CONTEXT_CONTROL | CONTEXT_INTEGER;
    if (SuspendThread(thread) != (DWORD)-1)
    {
        if (GetThreadContext(thread, &context))
        {
            char where[MAX_PATH + 16];
            describe(context.Eip, where);
            hangLog("watchdog: %s thread %d eip=%x (%s) esp=%x eax=%x ecx=%x edx=%x", label, (int)threadId,
                    (unsigned)context.Eip, where, (unsigned)context.Esp, (unsigned)context.Eax, (unsigned)context.Ecx, (unsigned)context.Edx);
            // return addresses on the stack (values that point into a module), innermost first
            const DWORD* stack = (const DWORD*)context.Esp;
            int shown = 0;
            for (int i = 0; i < 512 && shown < 16; ++i)
            {
                MEMORY_BASIC_INFORMATION info;
                if (!VirtualQuery(stack + i, &info, sizeof info) || info.State != MEM_COMMIT || (info.Protect & (PAGE_NOACCESS | PAGE_GUARD)))
                    break;
                DWORD value = stack[i];
                if (value < 0x10000 || !VirtualQuery((void*)value, &info, sizeof info) || info.State != MEM_COMMIT
                    || !(info.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)))
                    continue;
                describe(value, where);
                hangLog("watchdog:   [esp+%x] %x %s", i * 4, (unsigned)value, where);
                ++shown;
            }
        }
        else
            hangLog("watchdog: GetThreadContext failed %d", (int)GetLastError());
        ResumeThread(thread);
    }
    else
        hangLog("watchdog: SuspendThread failed %d (thread stuck in the kernel?)", (int)GetLastError());
    CloseHandle(thread);
}

static DWORD WINAPI watchdogThread(LPVOID unused)
{
    (void)unused;
    DWORD longest = 0;
    for (;;)
    {
        Sleep(500);
        if (!g_open)
            continue;
        const DWORD gap = GetTickCount() - g_lastSwap;
        if (gap >= longest + 2000 && gap >= 3000 && gap < g_limitMs)   // new record, in 2 s steps
        {
            longest = gap;   // only in glidedash.log (GLIDEDASH_LOG=1): helps to tune HangWatchdog
            dashLogf("watchdog: no frame for %d ms (frames so far %d)", (int)gap, (int)g_swaps);
        }
        if (gap < g_limitMs)
            continue;
        if (!hungInForeground())
        {
            g_lastSwap = GetTickCount();   // alt-tabbed / minimized: the game may legitimately stop drawing
            continue;
        }
        SYSTEMTIME now;
        GetLocalTime(&now);
        hangLog("watchdog: %04d-%02d-%02d %02d:%02d:%02d no frame for %d s after %d frames, terminating NFS2SEA",
                now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond, (int)(gap / 1000), (int)g_swaps);
        if (g_frameThreadId)
            reportThread(g_frameThreadId, "frame");
        if (g_mainThreadId != g_frameThreadId)
            reportThread(g_mainThreadId, "window-open");
        HWND window = GetForegroundWindow();
        if (window)
            ShowWindowAsync(window, SW_MINIMIZE);   // async: the window's own thread is the one that hangs
        Sleep(300);
        TerminateProcess(GetCurrentProcess(), 0xDEAD);
        return 0;
    }
}

void watchdogWindowOpened(void)
{
    g_lastSwap = GetTickCount();
    g_open = 1;
    if (InterlockedExchange(&g_started, 1))
        return;
    const int seconds = dashConfig("HangWatchdog", 20);
    if (seconds <= 0)
    {
        dashLog("watchdog: off (HangWatchdog=0)");
        return;
    }
    g_limitMs = (DWORD)seconds * 1000;
    g_mainThreadId = GetCurrentThreadId();
    HANDLE thread = CreateThread(NULL, 0, watchdogThread, NULL, 0, NULL);
    dashLogf("watchdog: %d s, main thread %d%s", seconds, (int)g_mainThreadId, thread ? "" : " (CreateThread failed)");
    if (thread)
        CloseHandle(thread);
}

void watchdogFrame(void)
{
    g_lastSwap = GetTickCount();
    g_foregroundAtFrame = ownsForeground();
    const DWORD thread = GetCurrentThreadId();
    if (thread != g_frameThreadId)
    {
        g_frameThreadId = thread;
        dashLogf("watchdog: frames on thread %d", (int)thread);
    }
    InterlockedIncrement(&g_swaps);
}

void watchdogWindowClosed(void)
{
    g_open = 0;
}
