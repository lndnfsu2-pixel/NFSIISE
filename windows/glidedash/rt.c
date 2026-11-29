// Minimal runtime for a CRT-free build (compiled with -fno-builtin).
#include <stddef.h>

void* memset(void* dst, int value, size_t size)
{
    unsigned char* d = (unsigned char*)dst;
    while (size--)
        *d++ = (unsigned char)value;
    return dst;
}

void* memcpy(void* dst, const void* src, size_t size)
{
    unsigned char* d = (unsigned char*)dst;
    const unsigned char* s = (const unsigned char*)src;
    while (size--)
        *d++ = *s++;
    return dst;
}

void* memmove(void* dst, const void* src, size_t size)
{
    unsigned char* d = (unsigned char*)dst;
    const unsigned char* s = (const unsigned char*)src;
    if (d < s)
        while (size--)
            *d++ = *s++;
    else
        while (size--)
            d[size] = s[size];
    return dst;
}

int _fltused = 0x9875;
