// Hor+ widescreen for NFS2SEN.EXE 1.4.0 (software renderer), shared by DDNGL.dll (NFS2SEN-GL.EXE)
// and ddnfs.dll (NFS2SEN.EXE, project ddnfs-43 compiles this file by path).
//
// The software exe projects camera-space vertices in fixed point (no float projection at all):
//   sx = x * focalX / z + centreX,  sy = y * focalY / z + centreY
// focalX is the int at 0x4CA478 (asm zaps dword_4DAC24), written by the projection setup 0x491F58
// (asm sub_4A05C8: focalX = (w/2)*cos(fov/2)/sin(fov/2) from the 1024-step sine table; 90 degrees ->
// 320) and directly by the zoomed (TV) camera at 0x43C3E0 (asm loc_44DD72 area). The 640x480 picture is
// shown stretched to the chosen aspect, so focalX is multiplied by k = (4/3) / aspect: the scene keeps
// its proportions and the horizontal FOV grows (16:9 -> 106 degrees). focalY is not touched (the setup
// derives it from the UNSCALED focalX in eax, which the stub keeps).
// The game also culls with fixed cones, which would drop scenery/cars at the new side edges:
//   - track blocks (0x4363FD): skipped when its 4 camera-space corners (stride 0x20: x +0, z +8) all have
//     x > z or all -x > z; the whole test is replaced by k*x > z (same exits);
//   - cars (0x45A2BB): skipped when |x|/2 > depth; becomes k*|x|/2 > depth.
// The sky (rings of 16 segments + caps, 0x472B00..0x473160) is projected by 0x449F10 with every z replaced
// by a constant ([0x51B868], see 0x4732A0), so its screen x is focalX*R*sin(angle)/zc: it can never reach
// beyond focalX*R/zc from the centre (about 1.5*focalX). With k < 0.75 (wider than 16:9) that no longer
// covers the screen sides (stale picture left there), so the sky alone gets focalX*s, s = 0.75/k (it is as
// wide as at 16:9: a bit wider than the scene, which is not noticeable on a sky).
// Same places as the 3dfx exe (nfs-recompiled glidedash/aspect.c), different addresses/layout here.
// Every site is matched byte for byte before anything is written; another exe is left untouched.
#include <windows.h>
#include "horplus.h"

int g_hpKFixed = 0x10000;        // k in 16.16
unsigned g_hpFocalAddr;          // int focalX (0x4CA478)
unsigned g_hpCull, g_hpKeep;     // track test exits (block skipped / block drawn)
unsigned g_hpQuadCull, g_hpQuadKeep;   // per-quad test exits (0x436C26 / 0x436C7F)
int g_hpSkyFixed = 0x10000;      // extra horizontal scale of the sky (16.16), see horplusInstall

void hpFocalStub(void);
void hpCarStub(void);
void hpTrackStub(void);
void hpSkyStub(void);
void hpQuadStub(void);

__asm__(
    ".intel_syntax noprefix\n"
    ".text\n"
    // Replaces "mov [focalX], eax" (5 bytes): stores round(eax * k); eax, edx, ecx kept (the setup
    // computes focalY from eax right after).
    ".globl _hpFocalStub\n"
    "_hpFocalStub:\n"
    "  push eax\n  push edx\n  push ecx\n"
    "  imul dword ptr [_g_hpKFixed]\n"
    "  add eax, 0x8000\n"
    "  adc edx, 0\n"
    "  shrd eax, edx, 16\n"
    "  mov ecx, dword ptr [_g_hpFocalAddr]\n"
    "  mov dword ptr [ecx], eax\n"
    "  pop ecx\n  pop edx\n  pop eax\n"
    "  ret\n"
    // Replaces "sar edx,1Fh; sub eax,edx; sar eax,1" (eax = edx = |x| >= 0): eax = |x|*k/2, edx = 0
    // (the sign the original left in edx).
    ".globl _hpCarStub\n"
    "_hpCarStub:\n"
    "  imul dword ptr [_g_hpKFixed]\n"
    "  shrd eax, edx, 17\n"
    "  xor edx, edx\n"
    "  ret\n"
    // Jumped to from 0x4363FD; [esp] = the corner buffer of the game function.
    ".globl _hpTrackStub\n"
    "_hpTrackStub:\n"
    "  pushad\n"
    "  lea eax, [esp+32]\n"
    "  push eax\n"
    "  call _hpTrackOutside\n"
    "  add esp, 4\n"
    "  test eax, eax\n"
    "  popad\n"
    "  jnz 1f\n"
    "  jmp dword ptr [_g_hpKeep]\n"
    "1:\n"
    "  jmp dword ptr [_g_hpCull]\n"
    // Replaces "imul dword [focalX]" (6 bytes) in the sky projection: edx:eax = eax * focalX * s.
    // Jumped to from 0x436C01 (per-quad cull of the track/scenery draw-list builder 0x436BA0);
    // ebx = the item, vertex record pointers at +0xC..+0x18. Registers are all preserved
    // (the original test only clobbered dead ones).
    ".globl _hpQuadStub\n"
    "_hpQuadStub:\n"
    "  pushad\n"
    "  push ebx\n"
    "  call _hpQuadOutside\n"
    "  add esp, 4\n"
    "  test eax, eax\n"
    "  popad\n"
    "  jnz 2f\n"
    "  jmp dword ptr [_g_hpQuadKeep]\n"
    "2:\n"
    "  jmp dword ptr [_g_hpQuadCull]\n"
    ".globl _hpSkyStub\n"
    "_hpSkyStub:\n"
    "  push ecx\n"
    "  push eax\n"
    "  mov eax, dword ptr [_g_hpFocalAddr]\n"
    "  mov eax, dword ptr [eax]\n"
    "  imul dword ptr [_g_hpSkyFixed]\n"
    "  shrd eax, edx, 16\n"
    "  mov ecx, eax\n"
    "  pop eax\n"
    "  imul ecx\n"
    "  pop ecx\n"
    "  ret\n"
    ".att_syntax\n");

// p = the 4 transformed corners (x, y, z, ... stride 8 ints).
int __cdecl hpTrackOutside(const int *p)
{
    int right = 1, left = 1;
    for (int i = 0; i < 4; ++i, p += 8)
    {
        const int x = (int)(((long long)p[0] * g_hpKFixed) >> 16);
        const int z = p[2];
        if (!(x > z))
            right = 0;
        if (!(-x > z))
            left = 0;
    }
    return right || left;
}

// item of the draw-list builder: 4 pointers to vertex records (x +0, z +8, camera space) at +0xC
int __cdecl hpQuadOutside(const unsigned char *item)
{
    int right = 1, left = 1;
    for (int i = 0; i < 4; ++i)
    {
        const int *v = *(const int *const *)(item + 0xC + 4 * i);
        const int x = (int)(((long long)v[0] * g_hpKFixed) >> 16);
        const int z = v[2];
        if (!(x > z))
            right = 0;
        if (!(-x > z))
            left = 0;
    }
    return right || left;
}

// --- patching ---

// Pattern bytes, -1 = any byte.
static int match(const unsigned char *code, const short *pattern, int length)
{
    for (int i = 0; i < length; ++i)
        if (pattern[i] >= 0 && code[i] != (unsigned char)pattern[i])
            return 0;
    return 1;
}

static int readable(const void *address, int length)
{
    unsigned char buffer[160];
    SIZE_T got = 0;
    return length <= (int)sizeof(buffer)
        && ReadProcessMemory(GetCurrentProcess(), address, buffer, length, &got) && (int)got == length;
}

static int isBranch(const unsigned char *at, unsigned char opcode, const void *target)
{
    return at[0] == opcode && *(const int *)(at + 1) == (int)((const unsigned char *)target - (at + 5));
}

static void writeBranch(unsigned char *at, unsigned char opcode, const void *target, int totalLength)
{
    DWORD old;
    if (!VirtualProtect(at, totalLength, PAGE_EXECUTE_READWRITE, &old))
        return;
    at[0] = opcode;   // E8 call / E9 jmp
    *(int *)(at + 1) = (int)((const unsigned char *)target - (at + 5));
    for (int i = 5; i < totalLength; ++i)
        at[i] = 0x90;
    VirtualProtect(at, totalLength, old, &old);
}

// 0x491FE1: mov ecx,eax; mov edx,ebx; mov eax,ebx; sar edx,1Fh; idiv ecx; mov [focalX],eax; test esi,esi; jz
static const short kFocalSetup[] = { 0x89, 0xC1, 0x89, 0xDA, 0x89, 0xD8, 0xC1, 0xFA, 0x1F, 0xF7, 0xF9,
                                     0xA3, -1, -1, -1, -1, 0x85, 0xF6, 0x74 };
// 0x43C3C2: mov edx,[halfW]; imul edx,esi; mov ecx,60000h; mov eax,edx; sar edx,1Fh; idiv ecx;
//           mov edx,[halfH]; imul edx,esi; mov [focalX],eax; mov eax,edx
static const short kFocalZoom[] = { 0x8B, 0x15, -1, -1, -1, -1, 0x0F, 0xAF, 0xD6, 0xB9, 0x00, 0x00, 0x06, 0x00,
                                    0x89, 0xD0, 0xC1, 0xFA, 0x1F, 0xF7, 0xF9, 0x8B, 0x15, -1, -1, -1, -1,
                                    0x0F, 0xAF, 0xD6, 0xA3, -1, -1, -1, -1, 0x89, 0xD0 };
// 0x45A2A9: mov eax,[ebx+X]; test eax,eax; jle near; mov edx,eax; mov eax,edx; sar edx,1Fh; sub eax,edx;
//           sar eax,1; cmp eax,[ebx+D]
static const short kCar[] = { 0x8B, 0x83, -1, -1, -1, -1, 0x85, 0xC0, 0x0F, 0x8E, -1, -1, -1, -1, 0x89, 0xC2,
                              0x89, 0xD0, 0xC1, 0xFA, 0x1F, 0x2B, 0xC2, 0xD1, 0xF8, 0x3B, 0x83, -1, -1, -1, -1 };
// 0x4363FD: the whole track block test (0x66 bytes), jump displacements wildcarded.
static const short kTrack[] = {
    0x8B, 0x04, 0x24, 0x3B, 0x44, 0x24, 0x08, 0x7E, -1, 0x8B, 0x44, 0x24, 0x20, 0x3B, 0x44, 0x24,
    0x28, 0x7E, -1, 0x8B, 0x44, 0x24, 0x40, 0x3B, 0x44, 0x24, 0x48, 0x7E, -1, 0x8B, 0x44, 0x24,
    0x60, 0x3B, 0x44, 0x24, 0x68, 0x0F, 0x8F, -1, -1, -1, -1, 0x8B, 0x04, 0x24, 0x8B, 0x4C,
    0x24, 0x08, 0xF7, 0xD8, 0x39, 0xC8, 0x7E, -1, 0x8B, 0x44, 0x24, 0x20, 0x8B, 0x5C, 0x24, 0x28,
    0xF7, 0xD8, 0x39, 0xD8, 0x7E, -1, 0x8B, 0x44, 0x24, 0x40, 0x8B, 0x54, 0x24, 0x48, 0xF7, 0xD8,
    0x39, 0xD0, 0x7E, -1, 0x8B, 0x44, 0x24, 0x60, 0x8B, 0x4C, 0x24, 0x68, 0xF7, 0xD8, 0x39, 0xC8,
    0x0F, 0x8F, -1, -1, -1, -1 };

// 0x436C01: per-quad test of the draw-list builder 0x436BA0 (all 4 x > z: skip to +0x25; all 4 -x > z:
// skip; else keep at +0x7E), rel8 displacements wildcarded.
static const short kQuad[] = {
    0x8B, 0x2A, 0x3B, 0x6A, 0x08, 0x7E, -1, 0x8B, 0x53, 0x10, 0x8B, 0x2A, 0x3B, 0x6A, 0x08, 0x7E,
    -1, 0x8B, 0x53, 0x14, 0x8B, 0x2A, 0x3B, 0x6A, 0x08, 0x7E, -1, 0x8B, 0x53, 0x18, 0x8B, 0x2A,
    0x3B, 0x6A, 0x08, 0x7E, -1, 0x83, 0xC6, 0x08 };
static const short kQuad2[] = {   // at +0x46 (0x436C47): the "-x > z" half, ends with jg to +0x25
    0x8B, 0x53, 0x0C, 0x8B, 0x0A, 0x8B, 0x6A, 0x08, 0xF7, 0xD9, 0x39, 0xE9, 0x7E, -1,
    0x8B, 0x53, 0x10, 0x8B, 0x0A, 0x8B, 0x42, 0x08, 0xF7, 0xD9, 0x39, 0xC1, 0x7E, -1,
    0x8B, 0x53, 0x14, 0x8B, 0x0A, 0x8B, 0x6A, 0x08, 0xF7, 0xD9, 0x39, 0xE9, 0x7E, -1,
    0x8B, 0x53, 0x18, 0x8B, 0x2A, 0x8B, 0x42, 0x08, 0xF7, 0xDD, 0x39, 0xC5, 0x7F, -1, 0x8B, 0x53, 0x0C };

// 0x449F2F (sky projection 0x449F10): mov eax,[esi]; imul dword [focalX]; idiv dword [esi+8]; add eax,[centreX]
static const short kSky[] = { 0x8B, 0x06, 0xF7, 0x2D, -1, -1, -1, -1, 0xF7, 0x7E, 0x08, 0x03, 0x05 };

#define COUNT(a)((int)(sizeof(a) / sizeof((a)[0])))

float horplusParseAspect(const char *text)
{
    if (!text)
        return 0.0f;
    const char *p = NULL;
    for (const char *s = text; *s; )
    {
        const char *key = "AspectRatio=";
        int i = 0;
        while (key[i] && s[i] == key[i])
            ++i;
        if (!key[i])
        {
            p = s + i;
            break;
        }
        while (*s && *s != '\n')
            ++s;
        if (*s)
            ++s;
    }
    if (!p)
        return 0.0f;
    float w = 0.0f, h = 0.0f, scale = 0.0f;
    float *cur = &w;
    for (; *p && *p != '\r' && *p != '\n' && *p != ' ' && *p != '\t' && *p != '#'; ++p)
    {
        if (*p >= '0' && *p <= '9')
        {
            if (scale > 0.0f) { *cur += (float)(*p - '0') * scale; scale *= 0.1f; }
            else *cur = *cur * 10.0f + (float)(*p - '0');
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

void horplusFit(int w, int h, float aspect, int *x, int *y, int *rw, int *rh)
{
    *x = 0; *y = 0; *rw = w; *rh = h;
    if (aspect <= 0.0f || w <= 0 || h <= 0)
        return;
    const float window = (float)w / (float)h;
    if (window > aspect * 0.99f && window < aspect * 1.01f)
        return;
    if (window > aspect)
    {
        *rw = (int)((float)h * aspect + 0.5f);
        *x = (w - *rw) / 2;
    }
    else
    {
        *rh = (int)((float)w / aspect + 0.5f);
        *y = (h - *rh) / 2;
    }
}

int horplusInstall(float aspect, void (*log)(const char *fmt, ...))
{
    static int installed;
    if (aspect <= 0.0f)
        return 0;
    unsigned char *focalSetup = (unsigned char *)0x491FE1;
    unsigned char *focalZoom = (unsigned char *)0x43C3C2;
    unsigned char *track = (unsigned char *)0x4363FD;
    unsigned char *car = (unsigned char *)0x45A2A9;
    g_hpKFixed = (int)((4.0f / 3.0f) / aspect * 65536.0f + 0.5f);
    if (installed)
        return 1;
    if (!readable(focalSetup, COUNT(kFocalSetup)) || !readable(focalZoom, COUNT(kFocalZoom))
        || !readable(track, COUNT(kTrack)) || !readable(car, COUNT(kCar)))
    {
        if (log) log("horplus: code not readable (not NFS2SEN.EXE?), nothing changed");
        return 0;
    }
    if (isBranch(focalSetup + 11, 0xE8, hpFocalStub))
    {
        installed = 1;   // patched by an earlier load of this code
        return 1;
    }
    if (!match(focalSetup, kFocalSetup, COUNT(kFocalSetup)) || !match(focalZoom, kFocalZoom, COUNT(kFocalZoom))
        || !match(track, kTrack, COUNT(kTrack)) || !match(car, kCar, COUNT(kCar))
        || *(unsigned *)(focalSetup + 12) != *(unsigned *)(focalZoom + 31)   // same focalX in both
        || *(int *)(car + 2) != *(int *)(car + 27) - 8)                       // x array = depth array - 8
    {
        if (log)
            log("horplus: code not recognised (not NFS2SEN.EXE 1.4.0?), nothing changed [%d%d%d%d]",
                match(focalSetup, kFocalSetup, COUNT(kFocalSetup)), match(focalZoom, kFocalZoom, COUNT(kFocalZoom)),
                match(track, kTrack, COUNT(kTrack)), match(car, kCar, COUNT(kCar)));
        return 0;
    }
    g_hpFocalAddr = *(unsigned *)(focalSetup + 12);
    g_hpCull = (unsigned)(track + 0x2B + *(int *)(track + 0x27));          // jg rel32 after the 4th "x > z"
    g_hpKeep = (unsigned)(track + 0x38 + (signed char)track[0x37]);        // jle rel8 after the 1st "-x > z"

    writeBranch(focalSetup + 11, 0xE8, hpFocalStub, 5);   // mov [focalX],eax
    writeBranch(focalZoom + 30, 0xE8, hpFocalStub, 5);    // mov [focalX],eax
    writeBranch(car + 18, 0xE8, hpCarStub, 7);            // sar edx,1Fh; sub eax,edx; sar eax,1
    writeBranch(track, 0xE9, hpTrackStub, 5);             // rest of the old test is never reached
    // Per-quad cull of every track / scenery object polygon (fixed 90 degree cone): the 3dfx exe uses
    // screen outcodes there instead, so it widened with focalX by itself.
    int quad = 0;
    unsigned char *quadAt = (unsigned char *)0x436C01;
    char noQuad[4];
    if (GetEnvironmentVariableA("NFS2_HP_NOQUAD", noQuad, sizeof(noQuad)) == 0   // diagnostics: old 90 degree cull
        && readable(quadAt, 0x46 + COUNT(kQuad2)) && match(quadAt, kQuad, COUNT(kQuad))
        && match(quadAt + 0x46, kQuad2, COUNT(kQuad2))
        && quadAt + 7 + (signed char)quadAt[6] == quadAt + 0x46                    // jle -> "-x > z" half
        && quadAt + 0x46 + 0x38 + (signed char)quadAt[0x46 + 0x37] == quadAt + 0x25) // jg -> skip
    {
        g_hpQuadCull = (unsigned)(quadAt + 0x25);
        g_hpQuadKeep = (unsigned)(quadAt + 0x7E);
        writeBranch(quadAt, 0xE9, hpQuadStub, 5);
        quad = 1;
    }
    else if (log)
        log("horplus: per-quad cull (0x436C01) not recognised, scenery side cull left at 90 degrees");
    // Sky: only needed wider than 16:9 (k < 0.75).
    int sky = 0;
    if (g_hpKFixed < 0xC000)
    {
        unsigned char *skyAt = (unsigned char *)0x449F2F;
        if (readable(skyAt, COUNT(kSky)) && match(skyAt, kSky, COUNT(kSky)) && *(unsigned *)(skyAt + 4) == g_hpFocalAddr)
        {
            g_hpSkyFixed = (int)(aspect * 0.5625f * 65536.0f + 0.5f);   // 0.75 / k
            writeBranch(skyAt + 2, 0xE8, hpSkyStub, 6);   // imul dword [focalX]
            sky = 1;
        }
        else if (log)
            log("horplus: sky projection not recognised, sky not widened");
    }
    FlushInstructionCache(GetCurrentProcess(), NULL, 0);
    installed = 1;
    if (log)
        log("horplus: Hor+ aspect %d/1000, k=%d/65536, focal@%x cull->%x keep->%x sky %d/65536 quad %d", (int)(aspect * 1000.0f + 0.5f),
            g_hpKFixed, g_hpFocalAddr, g_hpCull, g_hpKeep, sky ? g_hpSkyFixed : 0x10000, quad);
    return 1;
}
