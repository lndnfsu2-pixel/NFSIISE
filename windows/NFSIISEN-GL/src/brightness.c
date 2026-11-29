// F10 brightness (see brightness.h). No CRT (DDNGL.dll): SDL_pow for the gamma table.
//
// In-race key dispatcher of NFS2SEN.EXE (0x45EC75..0x45ED42, same order as the 3dfx build's
// sub_471B80): each key is `mov eax, <interface bit>; mov edx, edi; call 0x44A0E0 (bit test,
// edx = edge flag); test eax, eax; jz; call handler`. F10 is interface bit 9 (I_GAMMA); the 3dfx
// build handles it right after F9 (bit 0x15), the software exe has no check for it. The F9 bit
// test call (0x45ED34) is redirected to brightnessStub, which polls F10 (brightnessPoll) and
// then jumps to the original bit test for F9. The stub keeps ecx/edx for the caller.
#include <windows.h>
#include <SDL2/SDL.h>
#include "brightness.h"

#define SITE_CALL     0x0045ED34u   // E8 rel32 -> 0x44A0E0 (F9 bit test)
#define BIT_TEST      0x0044A0E0u

volatile int brightnessActive;
uint8_t brightnessLUT[256];

static float s_gamma = 1.0f;
static void (*s_log)(const char *fmt, ...);
void *brightnessBitTest = (void *)BIT_TEST;

void brightnessStub(void);
__asm__(
    ".text\n"
    ".globl _brightnessStub\n"
    "_brightnessStub:\n"
    "    push %ecx\n"
    "    push %edx\n"
    "    call _brightnessPoll\n"
    "    pop %edx\n"
    "    pop %ecx\n"
    "    mov $0x15, %eax\n"               // F9, as the original code had loaded it
    "    jmp *_brightnessBitTest\n");

static void brightnessKey(int shift)
{
    // integer tenths: avoids float drift around the wrap points (10..23 = 1.0..2.3)
    int t = (int)(s_gamma * 10.0f + 0.5f) + (shift ? -1 : 1);
    if (t > 23) t = 10;
    if (t < 10) t = 23;
    s_gamma = t / 10.0f;
    for (int i = 0; i < 256; ++i)
    {
        const double v = SDL_pow(i / 255.0, 1.0 / s_gamma) * 255.0 + 0.5;
        brightnessLUT[i] = v >= 255.0 ? 255 : (uint8_t)v;
    }
    brightnessActive = t != 10;
    if (s_log)
        s_log("brightness: gamma %d.%d", t / 10, t % 10);
}

// Called by the stub on every pass of the in-race key dispatcher. F10 is a Windows system key
// (WM_SYSKEYDOWN) and the exe builds its key state from WM_KEYDOWN, so its own binding (interface
// bit 9) never fires: read the key directly, on the press only, when the game window has the focus.
void brightnessPoll(void)
{
    static int wasDown;
    const int down = (GetAsyncKeyState(VK_F10) & 0x8000) != 0;
    if (down && !wasDown)
    {
        DWORD pid = 0;
        GetWindowThreadProcessId(GetForegroundWindow(), &pid);
        if (pid == GetCurrentProcessId())
            brightnessKey((GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0);
    }
    wasDown = down;
}

void brightnessInstall(void (*log)(const char *fmt, ...))
{
    static const uint8_t orig[] = { 0xB8, 0x15, 0x00, 0x00, 0x00, 0x89, 0xFA, 0xE8 };
    uint8_t *p = (uint8_t *)(SITE_CALL - 7);
    s_log = log;
    MEMORY_BASIC_INFORMATION mbi;
    if (!VirtualQuery(p, &mbi, sizeof mbi) || mbi.State != MEM_COMMIT)
        return;
    for (unsigned i = 0; i < sizeof orig; ++i)
        if (p[i] != orig[i])
        {
            if (log) log("brightness: F9 key check not found, F10 not installed");
            return;
        }
    int32_t *rel = (int32_t *)(SITE_CALL + 1);
    if ((uint32_t)(SITE_CALL + 5 + *rel) != BIT_TEST)
    {
        if (log) log("brightness: unexpected call target, F10 not installed");
        return;
    }
    DWORD old;
    if (!VirtualProtect(rel, 4, PAGE_EXECUTE_READWRITE, &old))
        return;
    *rel = (int32_t)((uint32_t)brightnessStub - (SITE_CALL + 5));
    VirtualProtect(rel, 4, old, &old);
    FlushInstructionCache(GetCurrentProcess(), NULL, 0);
    if (log) log("brightness: F10 / Shift+F10 installed");
}
