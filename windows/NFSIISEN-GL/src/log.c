// Small log file (NFS2SEN-GL.log next to the exe, or NFS2_GL_LOG=<path>).
#include <windows.h>
#include <stdarg.h>
#include "common.h"

static HANDLE s_log = INVALID_HANDLE_VALUE;
static CRITICAL_SECTION s_lock;

void logOpen(void)
{
    if (s_log != INVALID_HANDLE_VALUE)
        return;
    InitializeCriticalSection(&s_lock);
    const char *path = SDL_getenv("NFS2_GL_LOG");
    s_log = CreateFileA(path ? path : "NFS2SEN-GL.log", GENERIC_WRITE, FILE_SHARE_READ, NULL,
                        CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
}

void logPrintf(const char *fmt, ...)
{
    if (s_log == INVALID_HANDLE_VALUE)
        return;
    char buf[1024];
    int n = SDL_snprintf(buf, sizeof(buf), "[%8u] ", (unsigned)GetTickCount());
    va_list ap;
    va_start(ap, fmt);
    n += SDL_vsnprintf(buf + n, sizeof(buf) - (size_t)n - 2, fmt, ap);
    va_end(ap);
    if (n > (int)sizeof(buf) - 3)
        n = (int)sizeof(buf) - 3;
    buf[n++] = '\r';
    buf[n++] = '\n';
    DWORD written;
    EnterCriticalSection(&s_lock);
    WriteFile(s_log, buf, (DWORD)n, &written, NULL);
    FlushFileBuffers(s_log);
    LeaveCriticalSection(&s_lock);
}
