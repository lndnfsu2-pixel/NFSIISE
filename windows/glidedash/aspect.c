// Hor+ widescreen for NFS2SEA.EXE (glidedash.txt "AspectRatio=16:9", "21:9", ...).
//
// The game projects its camera-space vertices itself, to 640x480 screen coordinates:
//   sx = x * focalX / z + 320,  sy = y * focalY / z + 240
// focalX is the float at 0x4D30B0 (written by the projection setup 0x431xxx, from a 90 degree horizontal
// FOV: 320 / tan(45) = 320 for the full screen view). The 640x480 picture is shown stretched to the chosen
// aspect (dgVoodoo, see dgVoodooSync below), so focalX is multiplied by k = (4/3) / aspect: the scene keeps
// its proportions and the horizontal FOV grows (Hor+, 16:9 -> 2*atan(4/3) = 106 degrees).
// The game also culls with a fixed 90 degree cone, which would drop scenery/cars at the new side edges:
//   - track blocks: a block is skipped when its 4 corners (camera space) all have x > z (or -x > z);
//     the test becomes k*x > z (hook at 0x445FE0, whole test replaced, same jump targets);
//   - cars: a car is skipped when |x|/2 > depth (63 degree cone); becomes k*|x|/2 > depth (0x46B019).
// Every place is matched byte for byte (addresses read from the original code) before anything is written.
// nfs2se.exe (zaps' asm) has the same code: sub_433910 (focal), loc_44DD72 (zoom focal), sub_447870 (track
// blocks), sub_46C820 (cars); see PORTING_NOTES.md.
#include <windows.h>
#include "dash.h"

static float g_kFloat = 1.0f;
static int g_kFixed = 0x10000;              // k in 16.16
static unsigned g_focalAddr;                // float focalX (0x4D30B0)
static unsigned g_cullTarget, g_keepTarget; // track test exits (block skipped / block drawn)

// --- stubs called from the patched game code (game registers, no C calling convention) ---

// Replaces "mov edx,[ebp+24h]; fstp dword [focalX]" at the end of the projection setup.
__attribute__((naked)) static void focalSetupStub(void)
{
    __asm__ volatile(
        "fmuls %[k]\n\t"
        "pushl %%eax\n\t"
        "movl %[fa], %%eax\n\t"
        "fstps (%%eax)\n\t"
        "popl %%eax\n\t"
        "movl 0x24(%%ebp), %%edx\n\t"
        "ret\n\t"
        :: [k] "m"(g_kFloat), [fa] "m"(g_focalAddr));
}

// Replaces "fxch st1; fstp dword [focalX]" where the zoomed (TV) camera sets the focal directly.
__attribute__((naked)) static void focalZoomStub(void)
{
    __asm__ volatile(
        "fxch %%st(1)\n\t"
        "fmuls %[k]\n\t"
        "pushl %%eax\n\t"
        "movl %[fa], %%eax\n\t"
        "fstps (%%eax)\n\t"
        "popl %%eax\n\t"
        "ret\n\t"
        :: [k] "m"(g_kFloat), [fa] "m"(g_focalAddr));
}

// Replaces "sar edx,1Fh; sub eax,edx; sar eax,1" (eax = |x| >= 0): eax = |x| * k / 2.
__attribute__((naked)) static void carStub(void)
{
    __asm__ volatile(
        "imull %[k]\n\t"
        "shrdl $17, %%edx, %%eax\n\t"
        "ret\n\t"
        :: [k] "m"(g_kFixed));
}

// Track block test: p = the 4 transformed corners (x, y, z, ... stride 0x30 bytes).
static int __attribute__((used)) __cdecl trackBlockOutside(const int* p)
{
    int right = 1, left = 1;
    for (int i = 0; i < 4; ++i, p += 12)
    {
        const int x = (int)(((long long)p[0] * g_kFixed) >> 16);
        const int z = p[2];
        if (!(x > z))
            right = 0;
        if (!(-x > z))
            left = 0;
    }
    return right || left;
}

// Jumped to (not called) from 0x445FE0; [esp] = corner buffer of the game function.
__attribute__((naked)) static void trackStub(void)
{
    __asm__ volatile(
        "pushal\n\t"
        "leal 32(%%esp), %%eax\n\t"
        "pushl %%eax\n\t"
        "call _trackBlockOutside\n\t"
        "addl $4, %%esp\n\t"
        "testl %%eax, %%eax\n\t"
        "popal\n\t"
        "jnz 1f\n\t"
        "jmp *%[keep]\n"
        "1:\n\t"
        "jmp *%[cull]\n\t"
        :: [keep] "m"(g_keepTarget), [cull] "m"(g_cullTarget));
}

// --- patching ---

// Pattern bytes, -1 = any byte.
static int match(const unsigned char* code, const short* pattern, int length)
{
    for (int i = 0; i < length; ++i)
        if (pattern[i] >= 0 && code[i] != (unsigned char)pattern[i])
            return 0;
    return 1;
}

static int readable(const void* address, int length)
{
    unsigned char buffer[160];
    SIZE_T got = 0;
    return length <= (int)sizeof(buffer)
        && ReadProcessMemory(GetCurrentProcess(), address, buffer, length, &got) && (int)got == length;
}

static int isBranch(const unsigned char* at, unsigned char opcode, const void* target)
{
    return readable(at, 5) && at[0] == opcode && *(const int*)(at + 1) == (int)((const unsigned char*)target - (at + 5));
}

static void writeBranch(unsigned char* at, unsigned char opcode, const void* target, int totalLength)
{
    DWORD old;
    if (!VirtualProtect(at, totalLength, PAGE_EXECUTE_READWRITE, &old))
        return;
    at[0] = opcode;   // E8 call / E9 jmp
    *(int*)(at + 1) = (int)((const unsigned char*)target - (at + 5));
    for (int i = 5; i < totalLength; ++i)
        at[i] = 0x90;
    VirtualProtect(at, totalLength, old, &old);
}

// fld [focalY]; fmulp st2,st0; mov edx,[ebp+24h]; fstp [focalX]; fstp [focalY]; test edx,edx
static const short kFocalSetup[] = { 0xD9, 0x05, -1, -1, -1, -1, 0xDE, 0xCA, 0x8B, 0x55, 0x24, 0xD9, 0x1D, -1, -1, -1, -1,
                                     0xD9, 0x1D, -1, -1, -1, -1, 0x85, 0xD2 };
// mov [x],ecx; fxch st1; fstp [focalX]; fstp [focalY]
static const short kFocalZoom[] = { 0x89, 0x0D, -1, -1, -1, -1, 0xD9, 0xC9, 0xD9, 0x1D, -1, -1, -1, -1, 0xD9, 0x1D, -1, -1, -1, -1 };
// mov eax,[ebx+X]; test eax,eax; jle near; mov edx,eax; mov eax,edx; sar edx,1Fh; sub eax,edx; sar eax,1; cmp eax,[ebx+D]
static const short kCar[] = { 0x8B, 0x83, -1, -1, -1, -1, 0x85, 0xC0, 0x0F, 0x8E, -1, -1, -1, -1, 0x89, 0xC2, 0x89, 0xD0,
                              0xC1, 0xFA, 0x1F, 0x2B, 0xC2, 0xD1, 0xF8, 0x3B, 0x83, -1, -1, -1, -1 };
// The whole track block test (0x72 bytes), jump displacements wildcarded.
static const short kTrack[] = {
    0x8B, 0x04, 0x24, 0x3B, 0x44, 0x24, 0x08, 0x7E, -1, 0x8B, 0x44, 0x24, 0x30, 0x3B, 0x44, 0x24,
    0x38, 0x7E, -1, 0x8B, 0x44, 0x24, 0x60, 0x3B, 0x44, 0x24, 0x68, 0x7E, -1, 0x8B, 0x84, 0x24,
    0x90, 0x00, 0x00, 0x00, 0x3B, 0x84, 0x24, 0x98, 0x00, 0x00, 0x00, 0x0F, 0x8F, -1, -1, -1,
    -1, 0x8B, 0x04, 0x24, 0x8B, 0x4C, 0x24, 0x08, 0xF7, 0xD8, 0x39, 0xC8, 0x7E, -1, 0x8B, 0x44,
    0x24, 0x30, 0x8B, 0x5C, 0x24, 0x38, 0xF7, 0xD8, 0x39, 0xD8, 0x7E, -1, 0x8B, 0x44, 0x24, 0x60,
    0x8B, 0x54, 0x24, 0x68, 0xF7, 0xD8, 0x39, 0xD0, 0x7E, -1, 0x8B, 0x84, 0x24, 0x90, 0x00, 0x00,
    0x00, 0x8B, 0x8C, 0x24, 0x98, 0x00, 0x00, 0x00, 0xF7, 0xD8, 0x39, 0xC8, 0x0F, 0x8F, -1, -1,
    -1, -1 };

#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))

// "16:9", "21:9", "1.78", "4:3" -> aspect (0 = missing / invalid / 4:3)
static float parseAspect(const char* p)
{
    if (!p)
        return 0.0f;
    float w = 0.0f, h = 0.0f, scale = 0.0f;
    float* cur = &w;
    for (; *p && *p != '\r' && *p != '\n' && *p != ' ' && *p != '#'; ++p)
    {
        if (*p >= '0' && *p <= '9')
        {
            if (scale > 0.0f) { *cur += (*p - '0') * scale; scale *= 0.1f; }
            else *cur = *cur * 10.0f + (*p - '0');
        }
        else if (*p == '.')
            scale = 0.1f;
        else if ((*p == ':' || *p == 'x' || *p == '/') && cur == &w)
            cur = &h, scale = 0.0f;
        else
            return 0.0f;
    }
    const float a = h > 0.0f ? w / h : (cur == &w ? w : 0.0f);
    if (a < 1.0f || a > 5.0f || (a > 1.3323f && a < 1.3343f))
        return 0.0f;
    return a;
}

float g_aspect;   // used by dgVoodooSync

void aspectApply(void)
{
    g_aspect = parseAspect(dashConfigText("AspectRatio"));
    if (g_aspect <= 0.0f)
    {
        dashLog("aspect: AspectRatio not set or 4:3, original projection");
        return;
    }
    unsigned char* base = (unsigned char*)GetModuleHandleA(NULL);
    // Known places in NFS2SEA.EXE (VA); the patterns are checked, so another exe is left untouched.
    unsigned char* focalSetup = base + 0x31EE3;   // 0x431EE3
    unsigned char* focalZoom = base + 0x4C344;    // 0x44C344
    unsigned char* track = base + 0x45FE0;        // 0x445FE0
    unsigned char* car = base + 0x6B007;          // 0x46B007
    g_kFloat = (4.0f / 3.0f) / g_aspect;
    g_kFixed = (int)(g_kFloat * 65536.0f + 0.5f);
    // The game loads this DLL twice (FreeLibrary + LoadLibrary at the same fixed base): the second time the
    // code already jumps to our stubs and only the variables need setting again. The bytes not covered by
    // the branches still hold fstp [focalY] (focalX = focalY - 4) and the track test jumps.
    if (isBranch(focalSetup + 8, 0xE8, focalSetupStub) && isBranch(focalZoom + 6, 0xE8, focalZoomStub)
        && isBranch(car + 18, 0xE8, carStub) && isBranch(track, 0xE9, trackStub))
    {
        g_focalAddr = *(unsigned*)(focalSetup + 19) - 4;
        g_cullTarget = (unsigned)(track + 0x31 + *(int*)(track + 0x2D));
        g_keepTarget = (unsigned)(track + 0x3E + (signed char)track[0x3D]);
        dashLogf("aspect: already patched (DLL loaded again), k=%d/65536 focal@%x", g_kFixed, g_focalAddr);
        return;
    }
    if (!readable(focalSetup, COUNT(kFocalSetup)) || !match(focalSetup, kFocalSetup, COUNT(kFocalSetup))
        || !readable(focalZoom, COUNT(kFocalZoom)) || !match(focalZoom, kFocalZoom, COUNT(kFocalZoom))
        || !readable(track, COUNT(kTrack)) || !match(track, kTrack, COUNT(kTrack))
        || !readable(car, COUNT(kCar)) || !match(car, kCar, COUNT(kCar))
        || *(unsigned*)(focalSetup + 13) != *(unsigned*)(focalZoom + 10)          // same focalX in both
        || *(unsigned*)(focalSetup + 19) != *(unsigned*)(focalSetup + 13) + 4      // focalY = focalX + 4 (reload)
        || *(int*)(car + 2) != *(int*)(car + 27) - 8)                             // x array = depth array - 8
    {
        dashLogf("aspect: code not recognised (not NFS2SEA.EXE?), nothing changed [%d%d%d%d]",
                 match(focalSetup, kFocalSetup, COUNT(kFocalSetup)), match(focalZoom, kFocalZoom, COUNT(kFocalZoom)),
                 match(track, kTrack, COUNT(kTrack)), match(car, kCar, COUNT(kCar)));
        g_aspect = 0.0f;
        return;
    }
    g_focalAddr = *(unsigned*)(focalSetup + 13);
    g_cullTarget = (unsigned)(track + 0x31 + *(int*)(track + 0x2D));   // jg rel32 after the 4th "x > z"
    g_keepTarget = (unsigned)(track + 0x3E + (signed char)track[0x3D]); // jle rel8 after the 1st "-x > z"

    writeBranch(focalSetup + 8, 0xE8, focalSetupStub, 9);   // mov edx,[ebp+24h] + fstp [focalX]
    writeBranch(focalZoom + 6, 0xE8, focalZoomStub, 8);     // fxch st1 + fstp [focalX]
    writeBranch(car + 18, 0xE8, carStub, 7);                // sar edx,1Fh; sub eax,edx; sar eax,1
    writeBranch(track, 0xE9, trackStub, 5);                 // rest of the old test is never reached
    // The game frees and loads Glide2x.dll again at start; the second load may land at another address,
    // which would leave the patched code jumping into unmapped memory. Pin this DLL: it stays loaded at
    // this address until the process ends (the later LoadLibrary only takes another reference).
    HMODULE self;
    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                            (LPCSTR)(void*)trackStub, &self))
        dashLog("aspect: could not pin the DLL");
    FlushInstructionCache(GetCurrentProcess(), base, 0x100000);
    dashLogf("aspect: Hor+ k=%d/65536 focal@%x cull->%x keep->%x", g_kFixed, g_focalAddr, g_cullTarget, g_keepTarget);
}

// --- dgVoodoo.conf: show the 640x480 Glide picture with the chosen aspect ---
// dgVoodoo reads its config when the real Glide DLL is loaded (after our DllMain), so the two lines that
// decide the output shape are set here: [General] ScalingMode and [Glide] Resolution.
//   AspectRatio set:  ScalingMode = stretched_ar, Resolution = h:W, v:H (largest W:H = aspect inside the
//                     desktop) -> the picture fills the screen, or gets black bars (21:9 on 16:9).
//   AspectRatio missing / 4:3, and the file still has our values: back to stretched_4_3 / max (original).
// The first change keeps a copy as dgVoodoo.conf.glidedash-bak.

static int startsWith(const char* s, const char* prefix)
{
    for (; *prefix; ++s, ++prefix)
    {
        char a = *s, b = *prefix;
        if (a >= 'A' && a <= 'Z') a += 32;
        if (b >= 'A' && b <= 'Z') b += 32;
        if (a != b)
            return 0;
    }
    return 1;
}

// Finds "Key ... = value" inside [section]; returns the value start and its length (to end of line).
static char* findValue(char* text, const char* section, const char* key, int* length)
{
    int inSection = 0;
    for (char* line = text; *line; )
    {
        if (*line == '[')
            inSection = startsWith(line + 1, section) && line[1 + lstrlenA(section)] == ']';
        else if (inSection && startsWith(line, key) && (line[lstrlenA(key)] == ' ' || line[lstrlenA(key)] == '='))
        {
            char* p = line + lstrlenA(key);
            while (*p == ' ' || *p == '\t') ++p;
            if (*p == '=')
            {
                ++p;
                while (*p == ' ' || *p == '\t') ++p;
                char* e = p;
                while (*e && *e != '\r' && *e != '\n') ++e;
                while (e > p && (e[-1] == ' ' || e[-1] == '\t')) --e;
                *length = (int)(e - p);
                return p;
            }
        }
        while (*line && *line != '\n') ++line;
        if (*line) ++line;
    }
    return NULL;
}

// Replaces text[at .. at+oldLength) by value (text has room).
static void replaceAt(char* text, int* size, char* at, int oldLength, const char* value)
{
    const int newLength = lstrlenA(value);
    char* tail = at + oldLength;
    const int tailLength = *size - (int)(tail - text);
    char* dst = at + newLength;
    if (dst < tail)
        for (int i = 0; i < tailLength; ++i) dst[i] = tail[i];
    else
        for (int i = tailLength - 1; i >= 0; --i) dst[i] = tail[i];
    for (int i = 0; i < newLength; ++i) at[i] = value[i];
    *size += newLength - oldLength;
    text[*size] = 0;
}

static int sameText(const char* a, int aLength, const char* b)
{
    return aLength == lstrlenA(b) && startsWith(a, b);
}

void dgVoodooSync(HMODULE self)
{
    char path[MAX_PATH], backup[MAX_PATH];
    GetModuleFileNameA(self, path, MAX_PATH);
    int n = lstrlenA(path);
    while (n > 0 && path[n - 1] != 0x5C) --n;   // backslash
    lstrcpyA(path + n, "dgVoodoo.conf");
    lstrcpyA(backup, path);
    lstrcatA(backup, ".glidedash-bak");

    static char text[64 * 1024];
    HANDLE f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE)
        return;
    DWORD got = 0;
    ReadFile(f, text, sizeof(text) - 256, &got, NULL);
    CloseHandle(f);
    if (got == 0 || got >= sizeof(text) - 256)
        return;
    text[got] = 0;
    int size = (int)got;

    int scalingLength = 0, resolutionLength = 0;
    char* scaling = findValue(text, "General", "ScalingMode", &scalingLength);
    char* resolution = findValue(text, "Glide", "Resolution", &resolutionLength);
    if (!scaling || !resolution)
    {
        dashLog("aspect: dgVoodoo.conf without ScalingMode/[Glide] Resolution, not changed");
        return;
    }
    // glidedash.txt FullScreenSize=WxH (full screen only): dgVoodoo renders at that size (fitted to the
    // picture shape) and scales it to the monitor. Missing / 0 = the desktop size.
    int fsW = 0, fsH = 0;
    const char* fs = dashConfigText("FullScreenSize");
    if (fs)
    {
        while (*fs >= '0' && *fs <= '9' && fsW < 100000) fsW = fsW * 10 + (*fs++ - '0');
        if (*fs == 'x' || *fs == 'X')
            for (++fs; *fs >= '0' && *fs <= '9' && fsH < 100000; ++fs) fsH = fsH * 10 + (*fs - '0');
        if (fsW < 320 || fsH < 240 || fsW > 16384 || fsH > 16384)
            fsW = fsH = 0;
    }
    int fullLength = 0;
    const char* full = findValue(text, "General", "FullScreenMode", &fullLength);
    if (full && sameText(full, fullLength, "false"))
        fsW = fsH = 0;   // window: dgVoodoo's own size rules
    const int stretched = sameText(scaling, scalingLength, "stretched");   // 4:3 stretched to the whole screen

    const char* wantScaling;
    char wantResolution[64];
    if (g_aspect > 0.0f)
    {
        DEVMODEA mode;
        memset(&mode, 0, sizeof(mode));
        mode.dmSize = sizeof(mode);
        int dw = 1920, dh = 1080;
        if (fsW > 0)
            dw = fsW, dh = fsH;
        else if (EnumDisplaySettingsA(NULL, ENUM_CURRENT_SETTINGS, &mode) && mode.dmPelsWidth && mode.dmPelsHeight)
            dw = (int)mode.dmPelsWidth, dh = (int)mode.dmPelsHeight;
        int w = (int)(dh * g_aspect + 0.5f), h = dh;
        if (w > dw)
            w = dw, h = (int)(dw / g_aspect + 0.5f);
        wantScaling = "stretched_ar";
        wsprintfA(wantResolution, "h:%d, v:%d", w & ~1, h & ~1);
    }
    else if (fsW > 0)
    {
        // 4:3: the 4:3 picture inside FullScreenSize, or all of it when stretched
        int w = fsW, h = fsH;
        if (!stretched)
        {
            w = fsH * 4 / 3, h = fsH;
            if (w > fsW)
                w = fsW, h = fsW * 3 / 4;
        }
        wantScaling = stretched ? "stretched" : "stretched_4_3";
        wsprintfA(wantResolution, "h:%d, v:%d", w & ~1, h & ~1);
    }
    else if (startsWith(resolution, "h:"))
    {
        wantScaling = stretched ? "stretched" : "stretched_4_3";   // values written by us before: back to the original
        lstrcpyA(wantResolution, "max");
    }
    else
        return;
    if (sameText(scaling, scalingLength, wantScaling) && sameText(resolution, resolutionLength, wantResolution))
        return;

    // Resolution comes after ScalingMode in the file: replace it first so 'scaling' stays valid.
    if (resolution > scaling)
    {
        replaceAt(text, &size, resolution, resolutionLength, wantResolution);
        replaceAt(text, &size, scaling, scalingLength, wantScaling);
    }
    else
    {
        replaceAt(text, &size, scaling, scalingLength, wantScaling);
        replaceAt(text, &size, resolution, resolutionLength, wantResolution);
    }
    CopyFileA(path, backup, TRUE);   // only if no backup yet
    f = CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    if (f == INVALID_HANDLE_VALUE)
    {
        dashLog("aspect: cannot write dgVoodoo.conf");
        return;
    }
    DWORD wrote = 0;
    WriteFile(f, text, (DWORD)size, &wrote, NULL);
    CloseHandle(f);
    dashLogf("aspect: dgVoodoo.conf ScalingMode=%s Resolution=%s", wantScaling, wantResolution);
}
