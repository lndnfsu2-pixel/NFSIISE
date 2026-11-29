// Minimal replacements for the few C runtime symbols the compiler may emit
// (the DLL is linked with -nostdlib, like a tiny driver: kernel32 + SDL2 only).
// Compiled with -fno-builtin so these loops are not turned back into calls to themselves.
#include <windows.h>
#include <stddef.h>

void *memset(void *d, int c, size_t n)
{
    unsigned char *p = d;
    while (n--)
        *p++ = (unsigned char)c;
    return d;
}

void *memcpy(void *d, const void *s, size_t n)
{
    unsigned char *p = d;
    const unsigned char *q = s;
    while (n--)
        *p++ = *q++;
    return d;
}

void *memmove(void *d, const void *s, size_t n)
{
    unsigned char *p = d;
    const unsigned char *q = s;
    if (p < q)
        while (n--)
            *p++ = *q++;
    else
        while (n--)
            p[n] = q[n];
    return d;
}

int memcmp(const void *a, const void *b, size_t n)
{
    const unsigned char *p = a, *q = b;
    for (; n; --n, ++p, ++q)
        if (*p != *q)
            return *p - *q;
    return 0;
}

BOOL WINAPI DllMainCRTStartup(HINSTANCE inst, DWORD reason, LPVOID reserved)
{
    (void)inst; (void)reserved;
    // DDNGL.dll is a static import of NFS2SEN-GL.EXE, so this runs before the game's own code:
    // pin the process to one core here (the game needs it); no launcher .bat with /affinity is required.
    if (reason == DLL_PROCESS_ATTACH)
        SetProcessAffinityMask(GetCurrentProcess(), 1);
    return TRUE;
}
