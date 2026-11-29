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

int memcmp(const void* a, const void* b, size_t size)
{
    const unsigned char* x = (const unsigned char*)a;
    const unsigned char* y = (const unsigned char*)b;
    for (; size--; ++x, ++y)
        if (*x != *y)
            return *x - *y;
    return 0;
}

int _fltused = 0x9875;
