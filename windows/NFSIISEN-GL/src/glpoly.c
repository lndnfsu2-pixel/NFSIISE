// OpenGL 3D path, game side: inline hook of the software polygon entry of NFS2SEN.EXE.
// Port of nfs-recompiled src/nfs2se/glpoly.cpp (commit 1ea0a10) to the native 32-bit exe.
//
// Polygon entry (0x49291C here, 0x48E45C in the original nfs2sen.exe), Watcom register
// calling convention, callee pops the two stack arguments (ret 8):
//   eax      -> FSH shape record used as texture:
//                 +0x00 byte  record type (0x7B = 8-bit palette indexed)
//                 +0x04 word  width, +0x06 word height
//                 +0x10       texels, row stride = width; 0xFF = transparent, 0xFE = shadow
//   edx      -> number of vertices
//   ebx      -> int32 (u, v) per vertex, 16.16 fixed point texel coordinates
//   ecx      -> int32 (x, y) per vertex, screen pixels (640x480 for the main view)
//   [esp+4]  -> doubled signed area / winding (0 = compute)
//   [esp+8]  -> span mode, index into the span function tables A / B
// The function clips, builds an edge table and scan converts it, calling the current span
// function for every scanline: span(eax = u 16.16, edx = v 16.16, ecx = count, ebx = dest).
// Span functions keep esi/edi/ebp and clobber eax/ebx/ecx/edx. Polygons are painted back
// to front (no z buffer). The x87 stack is NOT empty while a span runs: everything here is
// compiled with SSE math only (-mfpmath=sse) and the span replacement never touches x87.
//
// OpenGL path (unless NFS2_SOFTWARE_3D=1):
//  * polygons drawn into the main view are recorded and drawn by glrender.c with OpenGL at
//    window resolution;
//  * the software rasterizer still runs, with the span functions replaced by sentinel spans
//    that run the original span on a scratch line (so the transparency rules of every mode
//    are kept) and write the sentinel index 0xFF wherever the original would have written a
//    pixel. 0xFF is the transparent colour of all the game art, so 2D elements drawn later
//    (dashboard, HUD, ...) never produce it; the composite shows the GL scene through it;
//  * polygons of other buffers (rear-view mirror) stay software rendered.
#include <windows.h>
#include "common.h"

GeomState g_geom;

static uint32_t s_originalSpans[16];
static uint32_t s_mainViewBase;
static uint32_t s_frameSerial = 1;
static uint32_t s_skyRestoredSerial;   // see glpolySkyFrameStart
static uint8_t s_scratch[8192 + 128];

// Span modes of table A (see glpoly.cpp of nfs-recompiled for the classification).
static const uint8_t kModeFlags[8] = {
    0, GEOM_TRANSPARENT, GEOM_TRANSPARENT | GEOM_SHADOW, 0,
    0, GEOM_TRANSPARENT, GEOM_TRANSPARENT | GEOM_SHADOW, GEOM_TRANSLUCENT,
};
static const uint8_t kModeRemap[8] = { 0, 0, 0, 0, 1, 1, 1, 0 };
static const uint8_t kModeFullSpan[8] = { 1, 0, 0, 1, 1, 0, 0, 1 };

// ------------------------------------------------------------------------------------
// assembly glue (Watcom register convention <-> cdecl)
// ------------------------------------------------------------------------------------
uint32_t polyHook(uint32_t eax, uint32_t edx, uint32_t ebx, uint32_t ecx, uint32_t area, uint32_t mode, uint32_t ret);
void sentinelSpan(uint32_t n, uint32_t u, uint32_t v, int32_t count, uint8_t *dest);
extern void polyThunk(void);
extern uint32_t callPoly(uint32_t eax, uint32_t edx, uint32_t ebx, uint32_t ecx, uint32_t area, uint32_t mode);
extern void callSpan(uint32_t fn, uint32_t u, uint32_t v, int32_t count, uint8_t *dest);
extern void spanStub0(void);   // 16 stubs, 16 bytes apart
void *g_polyTrampoline;

__asm__(
    ".intel_syntax noprefix\n"
    ".text\n"
    // entry from the game: [esp]=ret [esp+4]=area [esp+8]=mode
    ".globl _polyThunk\n"
    "_polyThunk:\n"
    "  push ebp\n  push esi\n  push edi\n  push ebx\n  push ecx\n  push edx\n"
    "  push dword ptr [esp+24]\n"          // return address (identifies the caller)
    "  push dword ptr [esp+36]\n"          // mode
    "  push dword ptr [esp+36]\n"          // area
    "  push ecx\n  push ebx\n  push edx\n  push eax\n"
    "  call _polyHook\n"
    "  add esp, 28\n"
    "  pop edx\n  pop ecx\n  pop ebx\n  pop edi\n  pop esi\n  pop ebp\n"
    "  ret 8\n"
    // cdecl callPoly(eax, edx, ebx, ecx, area, mode) -> original function
    ".globl _callPoly\n"
    "_callPoly:\n"
    "  push ebx\n  push esi\n  push edi\n  push ebp\n"
    "  push dword ptr [esp+40]\n"          // mode
    "  push dword ptr [esp+40]\n"          // area
    "  mov eax, dword ptr [esp+28]\n"
    "  mov edx, dword ptr [esp+32]\n"
    "  mov ebx, dword ptr [esp+36]\n"
    "  mov ecx, dword ptr [esp+40]\n"
    "  call dword ptr [_g_polyTrampoline]\n"   // ret 8 pops area/mode
    "  pop ebp\n  pop edi\n  pop esi\n  pop ebx\n"
    "  ret\n"
    // cdecl callSpan(fn, u, v, count, dest)
    ".globl _callSpan\n"
    "_callSpan:\n"
    "  push ebx\n  push esi\n  push edi\n  push ebp\n"
    "  mov eax, dword ptr [esp+24]\n"
    "  mov edx, dword ptr [esp+28]\n"
    "  mov ecx, dword ptr [esp+32]\n"
    "  mov ebx, dword ptr [esp+36]\n"
    "  call dword ptr [esp+20]\n"
    "  pop ebp\n  pop edi\n  pop esi\n  pop ebx\n"
    "  ret\n"
    // span replacement stubs: span(eax=u, edx=v, ecx=count, ebx=dest)
    "spanCommon:\n"                        // [esp]=n [esp+4]=ret
    "  push ebx\n  push ecx\n  push edx\n  push eax\n"
    "  push dword ptr [esp+16]\n"
    "  call _sentinelSpan\n"
    "  add esp, 24\n"
    "  ret\n"
    ".balign 16\n"
    ".globl _spanStub0\n"
    "_spanStub0:\n"
    "  push 0\n  jmp spanCommon\n  .balign 16\n"
    "  push 1\n  jmp spanCommon\n  .balign 16\n"
    "  push 2\n  jmp spanCommon\n  .balign 16\n"
    "  push 3\n  jmp spanCommon\n  .balign 16\n"
    "  push 4\n  jmp spanCommon\n  .balign 16\n"
    "  push 5\n  jmp spanCommon\n  .balign 16\n"
    "  push 6\n  jmp spanCommon\n  .balign 16\n"
    "  push 7\n  jmp spanCommon\n  .balign 16\n"
    "  push 8\n  jmp spanCommon\n  .balign 16\n"
    "  push 9\n  jmp spanCommon\n  .balign 16\n"
    "  push 10\n  jmp spanCommon\n  .balign 16\n"
    "  push 11\n  jmp spanCommon\n  .balign 16\n"
    "  push 12\n  jmp spanCommon\n  .balign 16\n"
    "  push 13\n  jmp spanCommon\n  .balign 16\n"
    "  push 14\n  jmp spanCommon\n  .balign 16\n"
    "  push 15\n  jmp spanCommon\n  .balign 16\n"
    ".att_syntax\n");

static uint32_t spanStub(int i) { return (uint32_t)(uintptr_t)&spanStub0 + 16u * (uint32_t)i; }

// ------------------------------------------------------------------------------------
// span replacement
// ------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------
// translucent sprites over the OpenGL scene (tyre smoke)
// ------------------------------------------------------------------------------------
// The smoke puffs are not polygons: the sprite routine near 0x492DE8 draws them scanline by
// scanline with the span 0x491431, dest = T[texel][dest] (T = 256 row pointers at
// ADDR_TRANSLUCENT_ROWS, an additive table built at 0x46AD..: dest + pal[texel]/4). Over the
// sentinel (0xFF, where OpenGL draws the 3D) that gave T[texel][0xFF] = black squares. The span
// is replaced: on sentinel pixels it leaves 0xFF and accumulates the effect in g_overlay
// (per pixel: colour = dest * mul + add, with T fitted to "a*dest + b" for each texel and the
// current palette); glrender.c applies the overlay on top of the 3D. A 3D polygon drawn later
// over the pixel resets it (sentinelSpan).
#define ADDR_TRANSLUCENT_ROWS 0x004CC93Cu   // 256 pointers to 256-byte rows (span mode 7 / sprites)
#define ADDR_SPRITE_SRC       0x004CC944u   // sprite source base
#define ADDR_SPRITE_COLUMNS   0x004CC940u   // int32 source offset per destination column
#define ADDR_LINE_PITCH       0x004CA6E4u
#define ADDR_SPRITE_TRANSLUCENT 0x00491431u

float *g_overlay;                       // OVERLAY_W x OVERLAY_H x (add r, g, b, mul)
int g_overlayY0 = OVERLAY_H, g_overlayY1 = 0;
const uint8_t *g_paletteRGBA;           // palette of the last present (glrender.c)
static float s_tFit[256][4];            // per texel: a, b.r, b.g, b.b
static uint32_t s_tFitRows, s_tFitPalHash, s_tFitSerial = ~0u;
uint32_t g_statOverlayPixels;

static void overlayClearPixels(uint8_t *dest, int32_t count, const uint8_t *written)
{
    if (g_overlayY0 >= g_overlayY1 || !s_mainViewBase || MEM32(ADDR_DRAW_BASE) != s_mainViewBase)
        return;
    const uint32_t pitch = MEM32(ADDR_LINE_PITCH);
    const uint32_t off = (uint32_t)(uintptr_t)dest - s_mainViewBase;
    if (!pitch || off >= pitch * OVERLAY_H)
        return;
    const int y = (int)(off / pitch), x0 = (int)(off % pitch);
    if (y < g_overlayY0 || y >= g_overlayY1)
        return;
    float *row = g_overlay + (size_t)y * OVERLAY_W * 4;
    for (int32_t i = 0; i < count && x0 + i < OVERLAY_W; ++i)
        if (!written || written[i] != 0xFF)
        {
            float *p = row + (x0 + i) * 4;
            p[0] = p[1] = p[2] = 0.f;
            p[3] = 1.f;
        }
}

// Fits every row of the translucency table to "a*dest + b" with the current palette.
static int updateTranslucentFit(void)
{
    const uint8_t *pal = g_paletteRGBA;
    const uint32_t rows = MEM32(ADDR_TRANSLUCENT_ROWS);
    if (!pal || rows < 0x10000u)
        return 0;
    if (s_tFitSerial == s_frameSerial && s_tFitRows == rows)
        return 1;
    uint32_t h = 2166136261u;
    for (int i = 0; i < 1024; ++i)
        h = (h ^ pal[i]) * 16777619u;
    s_tFitSerial = s_frameSerial;
    if (h == s_tFitPalHash && rows == s_tFitRows)
        return 1;
    s_tFitPalHash = h;
    s_tFitRows = rows;
    for (int t = 0; t < 256; ++t)
    {
        const uint8_t *row = (const uint8_t *)(uintptr_t)((const uint32_t *)(uintptr_t)rows)[t];
        float sx[3] = { 0 }, sy[3] = { 0 }, sxx[3] = { 0 }, sxy[3] = { 0 };
        const int count = 254;
        for (int d = 0; d < count; ++d)
            for (int c = 0; c < 3; ++c)
            {
                const float x = pal[4 * d + c] * (1.f / 255.f), y = pal[4 * row[d] + c] * (1.f / 255.f);
                sx[c] += x; sy[c] += y; sxx[c] += x * x; sxy[c] += x * y;
            }
        float cov = 0.f, var = 0.f;
        for (int c = 0; c < 3; ++c)
        {
            cov += sxy[c] - sx[c] * sy[c] / count;
            var += sxx[c] - sx[c] * sx[c] / count;
        }
        float a = var > 1e-6f ? cov / var : 1.f;
        a = a < 0.f ? 0.f : a > 1.f ? 1.f : a;
        s_tFit[t][0] = a;
        for (int c = 0; c < 3; ++c)
            s_tFit[t][1 + c] = (sy[c] - a * sx[c]) / count;
    }
    logPrintf("overlay: translucency table fitted (texel 0x40: dest * %.2f + %.3f %.3f %.3f)", (double)s_tFit[0x40][0],
              (double)s_tFit[0x40][1], (double)s_tFit[0x40][2], (double)s_tFit[0x40][3]);
    return 1;
}

// Replacement of the sprite span 0x491431 (cdecl: destination offset, source offset, count).
__attribute__((force_align_arg_pointer))
void spriteTranslucent(uint32_t destOff, uint32_t srcOff, int32_t count)
{
    uint8_t *dst = (uint8_t *)(uintptr_t)(destOff + MEM32(ADDR_DRAW_BASE));
    const uint8_t *src = (const uint8_t *)(uintptr_t)(srcOff + MEM32(ADDR_SPRITE_SRC));
    const int32_t *col = (const int32_t *)(uintptr_t)MEM32(ADDR_SPRITE_COLUMNS);
    const uint32_t *rows = (const uint32_t *)(uintptr_t)MEM32(ADDR_TRANSLUCENT_ROWS);
    // overlay only on the main view of a frame drawn with OpenGL
    float *orow = NULL;
    int x0 = 0;
    if (g_geom.enabled && g_geom.recordedSincePresent && s_mainViewBase && MEM32(ADDR_DRAW_BASE) == s_mainViewBase &&
        updateTranslucentFit())
    {
        const uint32_t pitch = MEM32(ADDR_LINE_PITCH);
        const uint32_t off = (uint32_t)(uintptr_t)dst - s_mainViewBase;
        if (!g_overlay)
        {
            g_overlay = SDL_malloc(sizeof(float) * 4 * OVERLAY_W * OVERLAY_H);
            if (g_overlay)
                for (int i = 0; i < OVERLAY_W * OVERLAY_H; ++i)
                {
                    g_overlay[4 * i] = g_overlay[4 * i + 1] = g_overlay[4 * i + 2] = 0.f;
                    g_overlay[4 * i + 3] = 1.f;
                }
        }
        if (g_overlay && pitch && off < pitch * OVERLAY_H)
        {
            const int y = (int)(off / pitch);
            x0 = (int)(off % pitch);
            orow = g_overlay + (size_t)y * OVERLAY_W * 4;
            if (y < g_overlayY0) g_overlayY0 = y;
            if (y + 1 > g_overlayY1) g_overlayY1 = y + 1;
        }
    }
    for (int32_t i = 0; i < count; ++i)
    {
        const uint8_t t = src[col[i]];
        const uint8_t d = dst[i];
        if (d == 0xFF && orow && x0 + i < OVERLAY_W)
        {
            // dest*mul + add  ->  a*(dest*mul + add) + b
            float *p = orow + (x0 + i) * 4;
            const float a = s_tFit[t][0];
            p[0] = a * p[0] + s_tFit[t][1];
            p[1] = a * p[1] + s_tFit[t][2];
            p[2] = a * p[2] + s_tFit[t][3];
            p[3] *= a;
            ++g_statOverlayPixels;
            continue;
        }
        dst[i] = ((const uint8_t *)(uintptr_t)rows[t])[d];
    }
}

// Called by glrender.c once the overlay has been drawn: resets the touched rows.
void glpolyOverlayConsumed(void)
{
    if (!g_overlay)
        return;
    for (int y = g_overlayY0; y < g_overlayY1; ++y)
    {
        float *p = g_overlay + (size_t)y * OVERLAY_W * 4;
        for (int x = 0; x < OVERLAY_W; ++x, p += 4)
        {
            p[0] = p[1] = p[2] = 0.f;
            p[3] = 1.f;
        }
    }
    g_overlayY0 = OVERLAY_H;
    g_overlayY1 = 0;
}

static uint32_t s_spanPixels;   // pixels the software rasterizer wrote for the current polygon

// What lies under the 3D: the sky (2D, drawn by the game before the 3D every frame) and
// other 2D pixels are overwritten by the sentinel. Their colour is kept in g_background at
// that moment, so where the exact geometry at window resolution does not cover a pixel the
// software covered (edges of transparent textures: trees, flags, poles; silhouettes) the
// GL background pass shows this frame's sky, not a stale colour from frames ago (thin dark
// or light outlines with 640x480 steps; holes in the flags).
static inline void keepUnder(const uint8_t *dest, int32_t count, const uint8_t *written)
{
    uint8_t *bg = g_background;
    if (!bg || !s_mainViewBase)
        return;
    const uint32_t off = (uint32_t)((uintptr_t)dest - s_mainViewBase);
    if (off >= OVERLAY_W * OVERLAY_H || off + (uint32_t)count > OVERLAY_W * OVERLAY_H)
        return;
    for (int32_t i = 0; i < count; ++i)
        if (dest[i] != 0xFF && (!written || written[i] != 0xFF))
            bg[off + (uint32_t)i] = dest[i];
}

void sentinelSpan(uint32_t n, uint32_t u, uint32_t v, int32_t count, uint8_t *dest)
{
    if (count <= 0)
        return;
    s_spanPixels += (uint32_t)count;
    if (count > 4000)
        count = 4000;
    if (n < 8 && kModeFullSpan[n])
    {
        // opaque modes cover the whole span
        keepUnder(dest, count, NULL);
        for (int32_t i = 0; i < count; ++i)
            dest[i] = 0xFF;
        overlayClearPixels(dest, count, NULL);
        return;
    }
    uint8_t *scratch = s_scratch + 64 + ((uintptr_t)dest & 3);
    for (int32_t i = -4; i < count + 4; ++i)
        scratch[i] = 0xFF;
    callSpan(s_originalSpans[n], u, v, count, scratch);
    keepUnder(dest, count, scratch);
    for (int32_t i = 0; i < count; ++i)
        if (scratch[i] != 0xFF)
            dest[i] = 0xFF;
    overlayClearPixels(dest, count, scratch);
}

static void patchSpanTables(int sentinel)
{
    for (int i = 0; i < 16; ++i)
    {
        volatile uint32_t *slot = &MEM32((i < 8 ? ADDR_SPAN_TABLE_A : ADDR_SPAN_TABLE_B) + 4u * (uint32_t)(i & 7));
        if (sentinel)
        {
            const uint32_t entry = *slot;
            if (entry && entry != spanStub(i))
            {
                s_originalSpans[i] = entry;
                *slot = spanStub(i);
            }
        }
        else if (s_originalSpans[i])
        {
            *slot = s_originalSpans[i];
        }
    }
}

// ------------------------------------------------------------------------------------
// recording
// ------------------------------------------------------------------------------------
static uint32_t hashBytes(const uint8_t *p, uint32_t size)
{
    uint32_t h = 2166136261u ^ size;
    const uint32_t step = size > 256 ? size / 256 : 1;
    for (uint32_t i = 0; i < size; i += step)
        h = (h ^ p[i]) * 16777619u;
    return h;
}

static uint32_t s_texHashSerial[TEX_CAP];   // frame of the last full hash of each cache slot

static uint32_t hashTexels(const uint8_t *p, uint32_t size)
{
    uint32_t h = 2166136261u ^ size, i = 0;
    for (; i + 4 <= size; i += 4)
    {
        uint32_t w;
        SDL_memcpy(&w, p + i, 4);
        h = (h ^ w) * 16777619u;
        h ^= h >> 15;
    }
    for (; i < size; ++i)
        h = (h ^ p[i]) * 16777619u;
    return h;
}

// Returns the cache index of the texture of this shape, or -1.
static int getTexture(uint32_t shape)
{
    if (!shape || MEM8(shape) != 0x7B)
        return -1;
    const int w = *(volatile uint16_t *)(uintptr_t)(shape + 4);
    const int h = *(volatile uint16_t *)(uintptr_t)(shape + 6);
    if (w <= 0 || h <= 0 || w > 1024 || h > 1024)
        return -1;
    const uint8_t *texels = (const uint8_t *)(uintptr_t)(shape + 0x10);
    const uint32_t size = (uint32_t)w * (uint32_t)h;
    uint32_t slot = (shape >> 4) & (TEX_CAP - 1);
    for (;;)
    {
        TexEntry *t = &g_geom.textures[slot];
        if (t->shape == shape)
            break;
        if (t->shape == 0)
        {
            if (g_geom.textureCount >= TEX_CAP * 3 / 4)
                return -1;   // full until the next cleanup at present time
            t->shape = shape;
            ++g_geom.textureCount;
            break;
        }
        slot = (slot + 1) & (TEX_CAP - 1);
    }
    TexEntry *t = &g_geom.textures[slot];
    // Every texel is hashed (once per texture and frame): animated textures (waving flags...)
    // change texels the old 256-sample hash skipped, and OpenGL kept an old frame of them.
    uint32_t hash = t->hash;
    if (s_texHashSerial[slot] != s_frameSerial || t->width != w || t->height != h)
    {
        hash = hashTexels(texels, size);
        s_texHashSerial[slot] = s_frameSerial;
    }
    if (t->width != w || t->height != h || t->hash != hash || (!t->glName && !t->pending))
    {
        if (!t->pending || t->width != w || t->height != h)
        {
            SDL_free(t->pending);
            t->pending = SDL_malloc(size);
            if (!t->pending)
                return -1;
        }
        SDL_memcpy(t->pending, texels, size);
        t->width = (uint16_t)w;
        t->height = (uint16_t)h;
        t->hash = hash;
    }
    t->lastUsed = s_frameSerial;
    return (int)slot;
}

static int getRemapRow(void)
{
    const uint8_t *table = (const uint8_t *)(uintptr_t)ADDR_REMAP_TABLE;
    uint32_t h = 2166136261u;
    for (int i = 0; i < 256; ++i)
        h = (h ^ table[i]) * 16777619u;
    for (uint32_t r = 0; r < g_geom.remapCount; ++r)
        if (g_geom.remapHash[r] == h && memcmp(g_geom.remapData[r], table, 256) == 0)
            return (int)r;
    if (g_geom.remapCount >= REMAP_ROWS)
        return -1;
    const uint32_t r = g_geom.remapCount++;
    g_geom.remapHash[r] = h;
    SDL_memcpy(g_geom.remapData[r], table, 256);
    g_geom.remapPending[r] = 1;
    return (int)r;
}

// Span modes 2 and 6 replace the destination pixel d of a 0xFE texel with table[d] (table at
// ADDR_SHADE_TABLE). The game rewrites that table: darkening for car shadows, lightening for
// the tyre smoke / dust. Each distinct table of the frame gets a row; glrender.c fits it to
// "dest * a + b" with the current palette and draws it with blending.
static int getShadeRow(void)
{
    const uint8_t *table = (const uint8_t *)(uintptr_t)ADDR_SHADE_TABLE;
    uint32_t h = 2166136261u;
    for (int i = 0; i < 256; ++i)
        h = (h ^ table[i]) * 16777619u;
    for (uint32_t r = 0; r < g_geom.shadeCount; ++r)
        if (g_geom.shadeHash[r] == h && memcmp(g_geom.shadeData[r], table, 256) == 0)
            return (int)r;
    if (g_geom.shadeCount >= SHADE_ROWS)
        return 0;   // reuse the first table of the frame rather than drawing black
    const uint32_t r = g_geom.shadeCount++;
    g_geom.shadeHash[r] = h;
    SDL_memcpy(g_geom.shadeData[r], table, 256);
    return (int)r;
}

// The main view and the rear-view mirror are rendered into different buffers. The main
// buffer is learnt the first time polygons are drawn with a full-screen clip rectangle
// (chase views); afterwards the in-car view, whose clip is reduced by the dashboard,
// is recognised by its buffer.
static int isMainView(void)
{
    const uint32_t base = MEM32(ADDR_DRAW_BASE);
    const int xmin = (int32_t)MEM32(ADDR_CLIP_XMIN);
    const int ymin = (int32_t)MEM32(ADDR_CLIP_YMIN);
    const int xmax = (int32_t)MEM32(ADDR_CLIP_XMAX);
    const int ymax = (int32_t)MEM32(ADDR_CLIP_YMAX);
    // Full screen (chase views) or one half of the split screen: both halves are drawn into
    // the main buffer with clip 0,0-640,240 and 0,240-640,480 and screen coordinates.
    if (xmax - xmin >= 600 && ymax - ymin >= 200)
    {
        if (s_mainViewBase != base)
            logPrintf("glpoly: main view buffer 0x%08x (clip %d,%d-%d,%d)", base, xmin, ymin, xmax, ymax);
        s_mainViewBase = base;
        return 1;
    }
    return base == s_mainViewBase && xmax - xmin >= 400;
}

static int grow(void **p, uint32_t *cap, uint32_t need, uint32_t elem)
{
    if (need <= *cap)
        return 1;
    uint32_t n = *cap ? *cap : 1024;
    while (n < need)
        n *= 2;
    void *q = SDL_realloc(*p, (size_t)n * elem);
    if (!q)
        return 0;
    *p = q;
    *cap = n;
    return 1;
}

// ------------------------------------------------------------------------------------
// precise vertices (sub-pixel position + depth for perspective-correct texturing)
// ------------------------------------------------------------------------------------
// The polygon entry only gets integer 640x480 screen positions, and the software rasterizer
// maps the texture affinely: at window resolution straight lines step and textures bend at
// the polygon diagonals. The 3D polygons come from three functions of the draw list, which
// get their vertex records in eax (see ADDRESSES.md):
//   0x471710 quad item:   record pointers at item+0x0C..+0x18 (calls from 0x4718EE/0x471963/0x471981)
//   0x471390 triangle:    record pointers at item+0x0C..+0x14 (call from 0x4714AB)
//   0x472290 track quad:  eax = array of 4 record pointers   (calls from 0x472605/0x472898/0x4728BC)
// A vertex record (0x20 bytes) holds the camera space x, y, z (+0, +4, +8) and the projected
// screen position (+0x10, +0x14) = x*focalX/z + centreX (integer division). Entry hooks keep
// the last eax of each function; the polygon hook matches every screen vertex to a record
// (the track quads move corners by one pixel to close cracks, kept as an offset) and records
// the exact projection and z instead.
#define ADDR_FOCAL_X  0x004CA478u
#define ADDR_FOCAL_Y  0x004CA47Cu
#define ADDR_CENTRE_X 0x004CA470u
#define ADDR_CENTRE_Y 0x004CA474u

volatile uint32_t g_quadItem, g_triItem, g_trackQuad;   // written by the entry hooks
static int s_preciseOn = 1, s_keepExpansion, s_affine;   // NFS2_GL_PRECISE=0 / NFS2_GL_EXPAND=1
static uint32_t s_statPrecise, s_statImprecise;

// Fills rec[] with the vertex records of the function that called the polygon entry.
static int callerRecords(uint32_t ret, uint32_t rec[4])
{
    uint32_t base, n;
    if (ret == 0x4718EEu || ret == 0x471963u || ret == 0x471981u)
        base = g_quadItem + 0x0C, n = 4;
    else if (ret == 0x4714ABu)
        base = g_triItem + 0x0C, n = 3;
    else if (ret == 0x472605u || ret == 0x472898u || ret == 0x4728BCu)
        base = g_trackQuad, n = 4;
    else
        return 0;
    if (base < 0x10000u)
        return 0;
    for (uint32_t k = 0; k < n; ++k)
        rec[k] = MEM32(base + 4u * k);
    return (int)n;
}

// Which record each screen vertex belongs to. Distant polygons are thinner than a game pixel:
// several records share the same integer screen position, and a nearest-record search gave two
// corners the same record (the quad collapsed to a line: thin cracks across the distant road,
// holes in distant cars). The vertices follow their records one to one, so candidate mappings
// are tried: a permutation of the records (count == n), the track quads' corner pairs
// (count == 2n, each record twice in a row), a triangle of a quad item (count 3 of 4 records).
// Lowest total distance wins (every vertex within +-1 px); ties go to the front facing one
// (exact area sign of the polygons the game draws), then to the first found.
static int s_frontVotes;
static const int8_t kPerm4[24][4] = {
    {0,1,2,3},{1,2,3,0},{2,3,0,1},{3,0,1,2},{3,2,1,0},{2,1,0,3},{1,0,3,2},{0,3,2,1},   // rotations / reflections first
    {0,1,3,2},{0,2,1,3},{0,2,3,1},{0,3,1,2},{1,0,2,3},{1,2,0,3},{1,3,0,2},{1,3,2,0},
    {2,0,1,3},{2,0,3,1},{2,1,3,0},{2,3,1,0},{3,0,2,1},{3,1,0,2},{3,1,2,0},{3,2,0,1} };
static const int8_t kPerm3[6][3] = { {0,1,2},{1,2,0},{2,0,1},{2,1,0},{1,0,2},{0,2,1} };

static int assignRecords(int count, const int32_t *xy, int n, const int *valid, const int32_t *sx, const int32_t *sy,
                         const float *px, const float *py, int *map)
{
    int cand[64];
    int bestCost = 1 << 30, bestFront = -1, found = 0;
    static int oldMatch = -1;   // NFS2_GL_OLDMATCH=1 (diagnostics): nearest record per vertex, as before
    if (oldMatch < 0)
        oldMatch = SDL_getenv("NFS2_GL_OLDMATCH") != NULL;
    const int nperm = oldMatch ? 0 : n == 4 ? 24 : n == 3 ? 6 : 0;
    int shapes;   // 0: count == n, 1/2: corner pairs (offset 0/1), 3: 3 of 4 records
    if (count == n) shapes = 1;
    else if (count == 2 * n) shapes = 2;
    else if (count == 3 && n == 4) shapes = 1;
    else shapes = 0;
    if (!nperm || !shapes)
    {
        // other shapes (clipped polygons...): nearest record, as before
        for (int i = 0; i < count; ++i)
        {
            int best = -1, bestDist = 3;
            for (int r = 0; r < n; ++r)
            {
                if (!valid[r])
                    continue;
                const int dx = xy[2 * i] - sx[r], dy = xy[2 * i + 1] - sy[r];
                const int d = (dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy);
                if (dx >= -1 && dx <= 1 && dy >= -1 && dy <= 1 && d < bestDist)
                    best = r, bestDist = d;
            }
            if (best < 0)
                return 0;
            map[i] = best;
        }
        return 1;
    }
    for (int s = 0; s < shapes; ++s)
        for (int p = 0; p < nperm; ++p)
        {
            const int8_t *perm = n == 4 ? kPerm4[p] : kPerm3[p];
            int cost = 0, ok = 1;
            for (int i = 0; i < count && ok; ++i)
            {
                const int r = count == 2 * n ? perm[((i + s) / 2) % n] : perm[i];
                if (!valid[r]) { ok = 0; break; }
                const int dx = xy[2 * i] - sx[r], dy = xy[2 * i + 1] - sy[r];
                if (dx < -1 || dx > 1 || dy < -1 || dy > 1) { ok = 0; break; }
                cost += (dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy);
                cand[i] = r;
            }
            if (!ok || cost > bestCost)
                continue;
            float a = 0.f;
            for (int i = 0, j = count - 1; i < count; j = i++)
                a += (px[cand[j]] - px[cand[i]]) * (py[cand[j]] + py[cand[i]]);
            const int front = s_frontVotes == 0 ? 0 : (s_frontVotes > 0 ? a > 0.f : a < 0.f);
            if (cost < bestCost || front > bestFront)
            {
                bestCost = cost; bestFront = front; found = 1;
                for (int i = 0; i < count; ++i)
                    map[i] = cand[i];
            }
        }
    return found;
}

// out: x, y (game pixels, fractional) and w (depth) per vertex. Returns 0 when a vertex has no record.
static double s_cam[64][3];   // camera space position of each vertex of the last preciseVertices() call

// Plane of the polygon from s_cam (Newell): unit normal, offset and area; 0 when degenerate.
static int polyPlane(int count, GeomPoly *poly)
{
    double nx = 0, ny = 0, nz = 0, cx = 0, cy = 0, cz = 0;
    for (int i = 0, j = count - 1; i < count; j = i++)
    {
        const double *a = s_cam[j], *b = s_cam[i];
        nx += (a[1] - b[1]) * (a[2] + b[2]);
        ny += (a[2] - b[2]) * (a[0] + b[0]);
        nz += (a[0] - b[0]) * (a[1] + b[1]);
        cx += b[0]; cy += b[1]; cz += b[2];
    }
    const double len = SDL_sqrt(nx * nx + ny * ny + nz * nz);
    if (len <= 1e-6)
        return 0;
    poly->nx = (float)(nx / len); poly->ny = (float)(ny / len); poly->nz = (float)(nz / len);
    poly->d = (float)((nx * cx + ny * cy + nz * cz) / (len * count));
    poly->area = (float)(len * 0.5);
    return 1;
}

static int preciseVertices(int count, const int32_t *xy, uint32_t ret, float *out, int *which)
{
    uint32_t rec[4];
    const int n = s_preciseOn ? callerRecords(ret, rec) : 0;
    if (!n)
        return 0;
    const double fx = (double)(int32_t)MEM32(ADDR_FOCAL_X), fy = (double)(int32_t)MEM32(ADDR_FOCAL_Y);
    const double cx = (double)(int32_t)MEM32(ADDR_CENTRE_X), cy = (double)(int32_t)MEM32(ADDR_CENTRE_Y);
    float px[4], py[4], pz[4];
    double camX[4], camY[4], camZ[4];
    int32_t sx[4], sy[4];
    int valid[4];
    for (int r = 0; r < n; ++r)
    {
        valid[r] = 0;
        if (rec[r] < 0x10000u)
            continue;
        const int32_t z = (int32_t)MEM32(rec[r] + 8);
        sx[r] = (int32_t)MEM32(rec[r] + 0x10);
        sy[r] = (int32_t)MEM32(rec[r] + 0x14);
        if (z <= 0)
            continue;
        const double x = (double)(int32_t)MEM32(rec[r]) * fx / z + cx;
        const double y = (double)(int32_t)MEM32(rec[r] + 4) * fy / z + cy;
        // must be the projection the game used (same view, same focal)
        if (x - sx[r] < -1.5 || x - sx[r] > 1.5 || y - sy[r] < -1.5 || y - sy[r] > 1.5)
            continue;
        px[r] = (float)x; py[r] = (float)y; pz[r] = (float)z * (1.0f / 65536.0f);
        camX[r] = (double)(int32_t)MEM32(rec[r]); camY[r] = (double)(int32_t)MEM32(rec[r] + 4); camZ[r] = (double)z;
        valid[r] = 1;
    }
    int map[64];
    if (!assignRecords(count, xy, n, valid, sx, sy, px, py, map))
        return 0;
    for (int i = 0; i < count; ++i)
    {
        const int32_t x = xy[2 * i], y = xy[2 * i + 1];
        const int best = map[i];
        // The track quads move their corners one pixel outwards (crack filling of the software
        // rasterizer) with the texture coordinates of the corner: at window resolution that
        // shifts the texture by a game pixel at every seam. The exact corner is used instead
        // (neighbour polygons share the records, so the edges still meet).
        out[3 * i + 0] = px[best] + (s_keepExpansion ? (float)(x - sx[best]) : 0.f);
        out[3 * i + 1] = py[best] + (s_keepExpansion ? (float)(y - sy[best]) : 0.f);
        out[3 * i + 2] = pz[best];
        s_cam[i][0] = camX[best]; s_cam[i][1] = camY[best]; s_cam[i][2] = camZ[best];
        which[i] = best;
    }
    return 1;
}

// The game does not redraw every pixel each frame: beyond the end of the track data (the
// side edges of the Hor+ view) nothing is drawn and the software image keeps older pixels.
// With OpenGL the old pixels there are sentinels of earlier frames and showed the GL clear
// colour (black chunks). When a new 3D frame starts, sentinels still in the buffer are stale:
// they get back the last real colour of that pixel, as the software renderer would show.
uint8_t *g_background;   // 640x480 indices: last real colour of every pixel (what lies under the 3D)

static void restoreStaleSentinels(void)
{
    uint8_t *last = g_background;
    static uint32_t lastBase;
    const uint32_t pitch = MEM32(ADDR_LINE_PITCH);
    if (!s_mainViewBase || MEM32(ADDR_DRAW_BASE) != s_mainViewBase || pitch != OVERLAY_W)
        return;
    if (!last)
    {
        last = g_background = SDL_calloc(1, OVERLAY_W * OVERLAY_H);
        if (!last)
            return;
    }
    if (lastBase != s_mainViewBase)
    {
        SDL_memset(last, 0, OVERLAY_W * OVERLAY_H);
        lastBase = s_mainViewBase;
    }
    uint8_t *f = (uint8_t *)(uintptr_t)s_mainViewBase;
    for (int i = 0; i < OVERLAY_W * OVERLAY_H; ++i)
    {
        if (f[i] == 0xFF)
            f[i] = last[i];
        else
            last[i] = f[i];
    }
}

// The track quads (0x472290) give every corner twice, moved one pixel along each edge, with
// the texture coordinates moved half a texel inwards (crack filling of the software
// rasterizer). With the exact corners the two copies land on the same point but keep their
// different coordinates: the texture jumped by half a texel at every seam and on the
// diagonals (visible on the zebra crossing). Consecutive vertices of the same record become
// one vertex with the outer coordinates of the pair (per axis the one farthest from the
// centre of the polygon in texture space = the true corner of the texture rectangle).
static int mergeCornerPairs(GeomVertex *v, int count, const int *which)
{
    float cu = 0.f, cv = 0.f;
    for (int i = 0; i < count; ++i)
        cu += v[i].u, cv += v[i].v;
    cu /= (float)count;
    cv /= (float)count;
    // start at a vertex whose predecessor belongs to another record
    int start = 0;
    while (start < count && which[(start + count - 1) % count] == which[start])
        ++start;
    if (start == count)
        return count;   // all the same record: degenerate, keep as is
    GeomVertex out[64];
    int n = 0;
    for (int k = 0; k < count; ++k)
    {
        const int i = (start + k) % count;
        if (n && which[(i + count - 1) % count] == which[i])
        {
            GeomVertex *o = &out[n - 1];
            if (SDL_fabsf(v[i].u - cu) > SDL_fabsf(o->u - cu)) o->u = v[i].u;
            if (SDL_fabsf(v[i].v - cv) > SDL_fabsf(o->v - cv)) o->v = v[i].v;
            continue;
        }
        out[n++] = v[i];
    }
    if (n < 3)
        return count;
    for (int k = 0; k < n; ++k)
        v[k] = out[k];
    return n;
}

// The draw-list functions map a whole texture as 0..size-1 ("sar 16; dec; shl 16"), so the
// last texel row/column only touches the edge and the next polygon (same tiled texture)
// starts one texel early: at window resolution the texture jumps by a texel at every seam
// (zebra stripes, building windows). A polygon spanning exactly 0..size-1 gets 0..size.
static uint32_t s_statStretched;
static int s_watchLogUV;   // NFS2_GL_DIAG: logs the uv range of the first polygons
static void stretchFullTexture(GeomVertex *v, int count, int w, int h)
{
    float u0 = v[0].u, u1 = v[0].u, v0 = v[0].v, v1 = v[0].v;
    for (int i = 1; i < count; ++i)
    {
        u0 = SDL_min(u0, v[i].u); u1 = SDL_max(u1, v[i].u);
        v0 = SDL_min(v0, v[i].v); v1 = SDL_max(v1, v[i].v);
    }
    const int su = w > 1 && u0 == 0.f && u1 == (float)(w - 1);
    const int sv = h > 1 && v0 == 0.f && v1 == (float)(h - 1);
    s_statStretched += su || sv;
    if (s_watchLogUV && s_watchLogUV-- > 0)
        logPrintf("diag: uv range %.3f..%.3f x %.3f..%.3f texture %dx%d n %d", (double)u0, (double)u1, (double)v0, (double)v1, w, h, count);
    for (int i = 0; i < count; ++i)
    {
        if (su) v[i].u *= (float)w / (float)(w - 1);
        if (sv) v[i].v *= (float)h / (float)(h - 1);
    }
}

static int recordPolygon(uint32_t shape, int count, const int32_t *uv, const int32_t *xy, uint32_t mode, uint32_t ret)
{
    if (count < 3 || count > 64)
        return 0;
    const int tex = getTexture(shape);
    if (tex < 0)
        return 0;
    {
        // NFS2_GL_SWMODE=n (diagnostics): polygons of span mode n stay software rendered
        static int swMode = -2;
        if (swMode == -2)
        {
            const char *s = SDL_getenv("NFS2_GL_SWMODE");
            swMode = s ? SDL_atoi(s) : -1;
        }
        if ((int)mode == swMode)
            return 0;
    }
    GeomState *g = &g_geom;
    if (g->newFrame)
    {
        // the previous frame has been presented: this polygon starts a new one
        g->newFrame = 0;
        if (s_skyRestoredSerial != s_frameSerial)
            restoreStaleSentinels();
        g->vertexCount = 0;
        g->polyCount = 0;
        g->shadeCount = 0;
    }
    if (!grow((void **)&g->vertices, &g->vertexCap, g->vertexCount + (uint32_t)count, sizeof(GeomVertex)) ||
        !grow((void **)&g->polys, &g->polyCap, g->polyCount + 1, sizeof(GeomPoly)))
        return 0;
    GeomPoly *poly = &g->polys[g->polyCount];
    poly->first = g->vertexCount;
    poly->count = (uint16_t)count;
    poly->texture = (uint16_t)tex;
    poly->mode = (uint8_t)mode;
    poly->flags = mode < 8 ? kModeFlags[mode] : 0;
    poly->remapRow = (mode < 8 && kModeRemap[mode]) ? (int16_t)getRemapRow() : (int16_t)-1;
    poly->shadeRow = (poly->flags & GEOM_SHADOW) ? (int16_t)getShadeRow() : (int16_t)-1;
    poly->clipX0 = (int16_t)SDL_clamp((int32_t)MEM32(ADDR_CLIP_XMIN), 0, 640);
    poly->clipY0 = (int16_t)SDL_clamp((int32_t)MEM32(ADDR_CLIP_YMIN), 0, 480);
    poly->clipX1 = (int16_t)SDL_clamp((int32_t)MEM32(ADDR_CLIP_XMAX), 0, 640);
    poly->clipY1 = (int16_t)SDL_clamp((int32_t)MEM32(ADDR_CLIP_YMAX), 0, 480);
    poly->hasPlane = 0;
    poly->ret = ret;
    GeomVertex *v = &g->vertices[g->vertexCount];
    for (int i = 0; i < count; ++i)
    {
        v[i].x = (float)xy[2 * i];
        v[i].y = (float)xy[2 * i + 1];
        v[i].w = 1.0f;
        v[i].ix = v[i].x;
        v[i].iy = v[i].y;
        v[i].u = (float)uv[2 * i] * (1.0f / 65536.0f);
        v[i].v = (float)uv[2 * i + 1] * (1.0f / 65536.0f);
    }
    float precise[3 * 64];
    int which[64];
    if (preciseVertices(count, xy, ret, precise, which))
    {
        // Transparent polygons of the object draw list (quad / triangle items: flags, trees,
        // fences) keep the affine mapping of the software rasterizer: their art relies on it
        // (a row of prayer flags is one long quad going far in depth with the flags repeated
        // in the texture; with perspective the transparent texels landed elsewhere and the
        // flags were hollow, since OpenGL only shows where the software drew 3D). The track
        // quads (subdivided by the game, nearly perspective already) and opaque polygons keep
        // perspective-correct textures.
        // (A depth-ratio limit was tried: it left the flags hollow. The odd tail lights seen with
        // the Glide sky were a texture upload alignment bug, not this.)
        const int itemCaller = !(ret == 0x472605u || ret == 0x472898u || ret == 0x4728BCu);
        const int affine = s_affine || (itemCaller && (poly->flags & GEOM_TRANSPARENT));
        for (int i = 0; i < count; ++i)
        {
            v[i].x = precise[3 * i];
            v[i].y = precise[3 * i + 1];
            v[i].w = affine ? 1.0f : precise[3 * i + 2];
        }
        poly->hasPlane = (uint8_t)(itemCaller && polyPlane(count, poly));   // before the corner merge (s_cam order)
        if (!s_keepExpansion)
        {
            count = mergeCornerPairs(v, count, which);
            stretchFullTexture(v, count, g->textures[tex].width, g->textures[tex].height);
        }
        poly->count = (uint16_t)count;
        poly->flags |= GEOM_PRECISE;
        if (g_sky.installed)
        {
            // projection of the main view, for the Glide sky (glsky.c: not valid at sky set-up time)
            const float fyRaw = (float)(int32_t)MEM32(ADDR_FOCAL_Y);
            g_sky.fx = (float)(int32_t)MEM32(ADDR_FOCAL_X);
            g_sky.fy = fyRaw > 0.f ? -fyRaw : fyRaw;   // camera y up: screen y = cy - |fy|*y/z
            g_sky.cx = (float)(int32_t)MEM32(ADDR_CENTRE_X);
            g_sky.cy = (float)(int32_t)MEM32(ADDR_CENTRE_Y);
            g_sky.clip[0] = poly->clipX0; g_sky.clip[1] = poly->clipY0;
            g_sky.clip[2] = poly->clipX1; g_sky.clip[3] = poly->clipY1;
        }
        ++s_statPrecise;
    }
    else
        ++s_statImprecise;
    g->vertexCount += (uint32_t)count;
    ++g->polyCount;
    ++g->recordedSincePresent;
    return 1;
}

// NFS2_VIEWLOG=1: logs every distinct (draw base, clip rectangle) pair with the vertex range
// seen for it (diagnostics of the views: main, mirror, split screen).
static void viewLog(int count, const int32_t *xy)
{
    static int enabled = -1;
    static struct { uint32_t base; int x0, y0, x1, y1; int minx, miny, maxx, maxy; int w, h; uint32_t n; } seen[64];
    static int nseen;
    static uint32_t lastDump;
    if (enabled < 0)
        enabled = SDL_getenv("NFS2_VIEWLOG") != NULL;
    if (!enabled)
        return;
    const uint32_t base = MEM32(ADDR_DRAW_BASE);
    const int x0 = (int32_t)MEM32(ADDR_CLIP_XMIN), y0 = (int32_t)MEM32(ADDR_CLIP_YMIN);
    const int x1 = (int32_t)MEM32(ADDR_CLIP_XMAX), y1 = (int32_t)MEM32(ADDR_CLIP_YMAX);
    int i;
    for (i = 0; i < nseen; ++i)
        if (seen[i].base == base && seen[i].x0 == x0 && seen[i].y0 == y0 && seen[i].x1 == x1 && seen[i].y1 == y1)
            break;
    if (i == nseen)
    {
        if (nseen == 64)
            return;
        ++nseen;
        seen[i].base = base; seen[i].x0 = x0; seen[i].y0 = y0; seen[i].x1 = x1; seen[i].y1 = y1;
        seen[i].minx = seen[i].miny = 1 << 30; seen[i].maxx = seen[i].maxy = -(1 << 30);
        seen[i].n = 0;
        // bitmap descriptor of the draw target (0x4CA6BC): +4 width, +8 height
        seen[i].w = (int32_t)MEM32(0x4CA6C0); seen[i].h = (int32_t)MEM32(0x4CA6C4);
    }
    for (int k = 0; k < count && k < 64; ++k)
    {
        const int x = xy[2 * k], y = xy[2 * k + 1];
        if (x < seen[i].minx) seen[i].minx = x;
        if (x > seen[i].maxx) seen[i].maxx = x;
        if (y < seen[i].miny) seen[i].miny = y;
        if (y > seen[i].maxy) seen[i].maxy = y;
    }
    ++seen[i].n;
    const uint32_t now = SDL_GetTicks();
    if (now - lastDump > 5000)
    {
        lastDump = now;
        for (int k = 0; k < nseen; ++k)
            logPrintf("view: base 0x%08x size %dx%d clip %d,%d-%d,%d polys %u vtx x %d..%d y %d..%d", seen[k].base,
                      seen[k].w, seen[k].h, seen[k].x0, seen[k].y0, seen[k].x1, seen[k].y1, seen[k].n,
                      seen[k].minx, seen[k].maxx, seen[k].miny, seen[k].maxy);
    }
}

// NFS2_GL_DIAG=1: every 5 s logs the polygons per (caller, span mode, vertex count, shade level)
// and the rows / precise-vertex statistics; each new (caller, mode) once with its texture.
static int s_watchX = -1, s_watchY;   // NFS2_GL_WATCH pixel (diagnostics)
static int s_frontVotes;
void glpolyFrontStats(uint32_t *kept, uint32_t *pos, uint32_t *neg);
static uint32_t s_diagUV;   // uv array of the polygon being logged (NFS2_GL_WATCHUV)
static void diagLog(uint32_t shape, uint32_t count, uint32_t mode, uint32_t ret, uint32_t xy)
{
    static int enabled = -1;
    static struct { uint32_t ret, mode, count, shade, n; } seen[128];
    static int nseen;
    static uint32_t lastDump;
    if (enabled < 0)
    {
        enabled = SDL_getenv("NFS2_GL_DIAG") != NULL;
        if (enabled)
            s_watchLogUV = 300;
        const char *w = SDL_getenv("NFS2_GL_WATCH");
        if (!w || SDL_sscanf(w, "%d,%d", &s_watchX, &s_watchY) != 2)
            s_watchX = -1;
    }
    if (!enabled)
        return;
    const uint32_t shade = MEM8(ADDR_SHADE);
    int i;
    for (i = 0; i < nseen; ++i)
        if (seen[i].ret == ret && seen[i].mode == mode && seen[i].count == count && seen[i].shade == shade)
            break;
    if (i == nseen && nseen < 128)
    {
        seen[nseen].ret = ret; seen[nseen].mode = mode; seen[nseen].count = count; seen[nseen].shade = shade;
        seen[nseen++].n = 0;
        const int valid = shape >= 0x10000u;
        logPrintf("diag: new caller 0x%06x mode %u n %u shade %u span 0x%06x texture 0x%08x type %02x %ux%u base 0x%08x clip %d,%d-%d,%d",
                  ret, mode, count, shade, mode < 8 ? MEM32(ADDR_SPAN_TABLE_A + 4u * mode) : 0, shape,
                  valid ? MEM8(shape) : 0, valid ? *(volatile uint16_t *)(uintptr_t)(shape + 4) : 0,
                  valid ? *(volatile uint16_t *)(uintptr_t)(shape + 6) : 0, MEM32(ADDR_DRAW_BASE),
                  (int32_t)MEM32(ADDR_CLIP_XMIN), (int32_t)MEM32(ADDR_CLIP_YMIN), (int32_t)MEM32(ADDR_CLIP_XMAX),
                  (int32_t)MEM32(ADDR_CLIP_YMAX));
    }
    if (i < 128)
        ++seen[i].n;
    if (s_watchX >= 0 && count >= 3 && count <= 64)
    {
        // polygons whose bounding box holds the NFS2_GL_WATCH pixel (first 40 distinct ones)
        static uint32_t keys[40];
        static int nkeys;
        const int32_t *v = (const int32_t *)(uintptr_t)xy;
        int32_t x0 = v[0], x1 = v[0], y0 = v[1], y1 = v[1];
        for (uint32_t k = 1; k < count; ++k)
        {
            x0 = v[2 * k] < x0 ? v[2 * k] : x0; x1 = v[2 * k] > x1 ? v[2 * k] : x1;
            y0 = v[2 * k + 1] < y0 ? v[2 * k + 1] : y0; y1 = v[2 * k + 1] > y1 ? v[2 * k + 1] : y1;
        }
        const uint32_t key = shape ^ ret << 8 ^ mode;
        int k;
        {
            // NFS2_GL_WATCHUV=n (with NFS2_GL_WATCH set): screen + texture coordinates of the next n large
            // transparent item polygons (modes 1/5), and the opaque columns of their textures
            static int uvLeft = -1;
            if (uvLeft < 0)
                uvLeft = SDL_getenv("NFS2_GL_WATCHUV") ? SDL_atoi(SDL_getenv("NFS2_GL_WATCHUV")) : 0;
            if (uvLeft > 0 && (mode == 1 || mode == 5) && x1 - x0 >= 6 && y1 - y0 >= 20 && shape >= 0x10000u && MEM8(shape) == 0x7B)
            {
                // opaque texels per column of the texture (once per texture)
                static uint32_t dumped[32];
                static int ndumped;
                int seenTex = 0;
                for (int q = 0; q < ndumped; ++q)
                    seenTex |= dumped[q] == shape;
                if (!seenTex && ndumped < 32)
                {
                    dumped[ndumped++] = shape;
                    const int tw = *(volatile uint16_t *)(uintptr_t)(shape + 4), th = *(volatile uint16_t *)(uintptr_t)(shape + 6);
                    char cols[300];
                    int cl = 0;
                    for (int cx = 0; cx < tw && cx < 64 && cl < 280; ++cx)
                    {
                        int op = 0;
                        for (int cy = 0; cy < th; ++cy)
                            op += MEM8(shape + 0x10 + (uint32_t)(cy * tw + cx)) != 0xFF;
                        cols[cl++] = op == 0 ? '.' : op == th ? '#' : '+';
                    }
                    cols[cl] = 0;
                    logPrintf("diag: tex 0x%08x %dx%d columns %s", shape, tw, th, cols);
                }
                --uvLeft;
                const int32_t *uvp = (const int32_t *)(uintptr_t)s_diagUV;
                char line[700];
                int len = SDL_snprintf(line, sizeof(line), "diag: uvwatch ret 0x%06x mode %u shape 0x%08x tex %ux%u:", ret, mode, shape,
                                       *(volatile uint16_t *)(uintptr_t)(shape + 4), *(volatile uint16_t *)(uintptr_t)(shape + 6));
                for (uint32_t q = 0; q < count && q < 8 && len < 600; ++q)
                    len += SDL_snprintf(line + len, sizeof(line) - (size_t)len, " (%d,%d uv %.2f,%.2f)", v[2 * q], v[2 * q + 1],
                                        uvp ? (double)uvp[2 * q] / 65536.0 : -1.0, uvp ? (double)uvp[2 * q + 1] / 65536.0 : -1.0);
                logPrintf("%s", line);
            }
        }
        for (k = 0; k < nkeys && keys[k] != key; ++k) {}
        if (x0 <= s_watchX && x1 >= s_watchX && y0 <= s_watchY && y1 >= s_watchY && k == nkeys && nkeys < 40)
        {
            keys[nkeys++] = key;
            logPrintf("diag: at watch pixel: ret 0x%06x mode %u n %u texture 0x%08x type %02x base 0x%08x main 0x%08x bbox %d,%d-%d,%d v0 %d,%d v1 %d,%d v2 %d,%d",
                      ret, mode, count, shape, shape >= 0x10000u ? MEM8(shape) : 0, MEM32(ADDR_DRAW_BASE), s_mainViewBase,
                      x0, y0, x1, y1, v[0], v[1], v[2], v[3], v[4], v[5]);
        }
    }
    const uint32_t now = SDL_GetTicks();
    if (now - lastDump > 5000)
    {
        lastDump = now;
        logPrintf("diag: remap rows %u, shade rows %u, precise polygons %u, integer %u, stretched %u, overlay pixels %u",
                  g_geom.remapCount, g_geom.shadeCount, s_statPrecise, s_statImprecise, s_statStretched, g_statOverlayPixels);
        s_statStretched = 0;
        s_statPrecise = s_statImprecise = g_statOverlayPixels = 0;
        uint32_t kept, pos, neg;
        glpolyFrontStats(&kept, &pos, &neg);
        logPrintf("diag: unrasterized kept %u; drawn polygons with exact area + %u / - %u (votes %d)", kept, pos, neg, s_frontVotes);
        for (int k = 0; k < nseen; ++k)
            if (seen[k].n)
                logPrintf("diag: ret 0x%06x mode %u n %u shade %u: %u", seen[k].ret, seen[k].mode, seen[k].count, seen[k].shade, seen[k].n);
        for (int k = 0; k < nseen; ++k)
            seen[k].n = 0;
    }
}

// Polygons the software rasterizer skipped. Distant road slices and small parts of distant
// cars are almost edge-on: with the integer 640x480 corners their area is zero or has the
// wrong sign, so the game drops them as back faces (its neighbours cover those pixels at
// 640x480). With the exact geometry they are front facing and cover pixels at window
// resolution: dropping them left thin horizontal cracks in the distant road and holes in
// distant cars (which the integer "base" pass then filled with 640x480 steps: the zigzag).
// Front facing = the sign of the exact area of the polygons the game did draw (learned).
static int s_frontVotes;            // + / - votes of rasterized polygons
static uint32_t s_statKept, s_statPos, s_statNeg;
static int s_keepUnrasterized = -1; // NFS2_GL_KEEPTHIN=0 restores the old rule

static float exactArea(const GeomPoly *p)
{
    const GeomVertex *v = &g_geom.vertices[p->first];
    float a = 0.f;
    for (int i = 0, j = p->count - 1; i < p->count; j = i++)
        a += (v[j].x - v[i].x) * (v[j].y + v[i].y);
    return a * 0.5f;
}

static void learnFrontSign(const GeomPoly *p)
{
    if (!(p->flags & GEOM_PRECISE))
        return;
    const float a = exactArea(p);
    if (a > 2.f) { ++s_statPos; if (s_frontVotes < 100000) ++s_frontVotes; }
    else if (a < -2.f) { ++s_statNeg; if (s_frontVotes > -100000) --s_frontVotes; }
}

static int noThin(void)   // NFS2_GL_NOTHIN=1 (diagnostics): drop unrasterized slivers too
{
    static int v = -1;
    if (v < 0)
        v = SDL_getenv("NFS2_GL_NOTHIN") != NULL;
    return v;
}

static int noCull(void)   // NFS2_GL_NOCULL=1 (diagnostics): never drop the polygons the rasterizer skipped
{
    static int v = -1;
    if (v < 0)
        v = SDL_getenv("NFS2_GL_NOCULL") != NULL;
    return v;
}

static int keepUnrasterized(const GeomPoly *p)
{
    if (s_keepUnrasterized < 0)
    {
        const char *e = SDL_getenv("NFS2_GL_KEEPTHIN");
        s_keepUnrasterized = !(e && e[0] == '0');
    }
    if (!s_keepUnrasterized || !(p->flags & GEOM_PRECISE) || (s_frontVotes > -1000 && s_frontVotes < 1000))
        return 0;
    const float a = exactArea(p);
    if (s_frontVotes > 0 ? a <= 0.f : a >= 0.f)
        return 0;   // a real back face
    // must touch the clip rectangle
    const GeomVertex *v = &g_geom.vertices[p->first];
    float x0 = v[0].x, x1 = v[0].x, y0 = v[0].y, y1 = v[0].y;
    for (int i = 1; i < p->count; ++i)
    {
        x0 = SDL_min(x0, v[i].x); x1 = SDL_max(x1, v[i].x);
        y0 = SDL_min(y0, v[i].y); y1 = SDL_max(y1, v[i].y);
    }
    if (x1 <= p->clipX0 || x0 >= p->clipX1 || y1 <= p->clipY0 || y0 >= p->clipY1)
        return 0;
    ++s_statKept;
    return 1;
}

void glpolyFrontStats(uint32_t *kept, uint32_t *pos, uint32_t *neg)
{
    *kept = s_statKept; *pos = s_statPos; *neg = s_statNeg;
    s_statKept = s_statPos = s_statNeg = 0;
}

__attribute__((force_align_arg_pointer))
uint32_t polyHook(uint32_t eax, uint32_t edx, uint32_t ebx, uint32_t ecx, uint32_t area, uint32_t mode, uint32_t ret)
{
    if (edx >= 3 && edx <= 64)
        viewLog((int)edx, (const int32_t *)(uintptr_t)ecx);
    s_diagUV = ebx;
    diagLog(eax, edx, mode, ret, ecx);
    if (g_geom.enabled && isMainView() &&
        recordPolygon(eax, (int)edx, (const int32_t *)(uintptr_t)ebx, (const int32_t *)(uintptr_t)ecx, mode, ret))
    {
        ++g_geom.statGlPolys;
        s_spanPixels = 0;
        patchSpanTables(1);
        const uint32_t r = callPoly(eax, edx, ebx, ecx, area, mode);
        patchSpanTables(0);
        int thin = 0;
        if (!s_spanPixels)
        {
            // Slivers thinner than a game pixel get no span at 640x480 but cover pixels at
            // window resolution (distant road, wall edges): those are kept.
            const int32_t *v = (const int32_t *)(uintptr_t)ecx;
            int32_t x0 = v[0], x1 = v[0], y0 = v[1], y1 = v[1];
            for (uint32_t k = 1; k < edx; ++k)
            {
                x0 = v[2 * k] < x0 ? v[2 * k] : x0; x1 = v[2 * k] > x1 ? v[2 * k] : x1;
                y0 = v[2 * k + 1] < y0 ? v[2 * k + 1] : y0; y1 = v[2 * k + 1] > y1 ? v[2 * k + 1] : y1;
            }
            thin = !noThin() && (x1 - x0 <= 2 || y1 - y0 <= 2);
        }
        const GeomPoly *p = &g_geom.polys[g_geom.polyCount - 1];
        if (s_spanPixels)
            learnFrontSign(p);
        else if (!thin && !keepUnrasterized(p) && !noCull() && g_diagState < 3)
        {
            // the rasterizer drew nothing (back face, outside the clip rectangle):
            // OpenGL must not draw it either
            --g_geom.polyCount;
            g_geom.vertexCount -= g_geom.polys[g_geom.polyCount].count;
            ++g_geom.statCulled;
        }
        return r;
    }
    ++g_geom.statSwPolys;
    return callPoly(eax, edx, ebx, ecx, area, mode);
}

// NFS2_GL_WATCH=x,y (diagnostics): hardware write watchpoint on that pixel of the main view
// buffer; logs every distinct code address that writes it.
static volatile uint32_t s_watchAddr;
static HANDLE s_watchThread;
static LONG CALLBACK watchHandler(EXCEPTION_POINTERS *e)
{
    if (e->ExceptionRecord->ExceptionCode != EXCEPTION_SINGLE_STEP || !(e->ContextRecord->Dr6 & 1))
        return EXCEPTION_CONTINUE_SEARCH;
    static uint32_t seen[64];
    static int n;
    const uint32_t eip = (uint32_t)(uintptr_t)e->ExceptionRecord->ExceptionAddress;
    int k;
    for (k = 0; k < n && seen[k] != eip; ++k) {}
    if (k == n && n < 64)
    {
        seen[n++] = eip;
        logPrintf("watch: write by 0x%08x (value %02x, ret? 0x%08x)", eip, MEM8(s_watchAddr),
                  *(uint32_t *)(uintptr_t)e->ContextRecord->Esp);
    }
    e->ContextRecord->Dr6 = 0;
    return EXCEPTION_CONTINUE_EXECUTION;
}

static DWORD WINAPI watchThread(LPVOID p)
{
    (void)p;
    for (;;)
    {
        Sleep(1000);
        if (!s_watchAddr)
            continue;
        if (SuspendThread(s_watchThread) == (DWORD)-1)
            continue;
        CONTEXT c;
        SDL_memset(&c, 0, sizeof(c));
        c.ContextFlags = CONTEXT_DEBUG_REGISTERS;
        if (GetThreadContext(s_watchThread, &c))
        {
            c.Dr0 = s_watchAddr;
            c.Dr7 = (c.Dr7 & ~0x000F0003u) | 1u | (1u << 16);   // L0, write, length 1
            SetThreadContext(s_watchThread, &c);
        }
        ResumeThread(s_watchThread);
    }
    return 0;
}

static void watchUpdate(void)
{
    static int x = -2, y;
    if (x == -2 && s_mainViewBase)
    {
        const char *s = SDL_getenv("NFS2_GL_WATCH");
        x = -1;
        if (s && SDL_sscanf(s, "%d,%d", &x, &y) == 2)
        {
            AddVectoredExceptionHandler(1, watchHandler);
            DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &s_watchThread,
                            THREAD_ALL_ACCESS, FALSE, 0);
            CreateThread(NULL, 0, watchThread, NULL, 0, NULL);
            logPrintf("watch: pixel %d,%d", x, y);
        }
        else
            x = -1;
    }
    if (x >= 0 && s_mainViewBase)
        s_watchAddr = s_mainViewBase + (uint32_t)y * 640u + (uint32_t)x;
}

void glpolyPresented(void)
{
    watchUpdate();
    g_geom.newFrame = 1;
    g_geom.recordedSincePresent = 0;
    ++s_frameSerial;
}

uint32_t glpolyFrameSerial(void) { return s_frameSerial; }

// Glide sky (glsky.c): the sky band now writes the sentinel itself, so the stale-sentinel
// restore of a new frame runs when the sky is set up (before the band is drawn), not at the
// first polygon (it would turn the fresh sky sentinels back into old colours).
static uint32_t s_skyRestoredSerial;
void glpolySkyFrameStart(void)
{
    if (s_skyRestoredSerial == s_frameSerial)
        return;
    s_skyRestoredSerial = s_frameSerial;
    restoreStaleSentinels();
}

int glpolyInstall(void)
{
    static const uint8_t kPrologue[6] = { 0x56, 0x57, 0x55, 0x83, 0xEC, 0x3C };   // push esi/edi/ebp; sub esp,3Ch
    uint8_t *target = (uint8_t *)(uintptr_t)ADDR_POLY_ENTRY;
    if (memcmp(target, kPrologue, sizeof(kPrologue)) != 0)
    {
        logPrintf("glpoly: unexpected bytes at 0x%08x (%02x %02x %02x %02x %02x %02x): wrong exe, hook NOT installed",
                  ADDR_POLY_ENTRY, target[0], target[1], target[2], target[3], target[4], target[5]);
        return 0;
    }
    // sanity check of the span tables (code addresses inside the exe)
    for (int i = 0; i < 16; ++i)
    {
        const uint32_t e = MEM32((i < 8 ? ADDR_SPAN_TABLE_A : ADDR_SPAN_TABLE_B) + 4u * (uint32_t)(i & 7));
        if (e < 0x401000u || e >= 0x4B7000u)
        {
            logPrintf("glpoly: span table entry %d = 0x%08x outside the code: hook NOT installed", i, e);
            return 0;
        }
    }
    uint8_t *tramp = VirtualAlloc(NULL, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!tramp)
        return 0;
    memcpy(tramp, kPrologue, sizeof(kPrologue));
    tramp[6] = 0xE9;
    const uint32_t back = ADDR_POLY_ENTRY + 6u;
    const uint32_t rel = back - ((uint32_t)(uintptr_t)tramp + 11u);
    memcpy(tramp + 7, &rel, 4);
    FlushInstructionCache(GetCurrentProcess(), tramp, 16);
    g_polyTrampoline = tramp;

    DWORD old;
    if (!VirtualProtect(target, 6, PAGE_EXECUTE_READWRITE, &old))
        return 0;
    const uint32_t jrel = (uint32_t)(uintptr_t)&polyThunk - (ADDR_POLY_ENTRY + 5u);
    target[0] = 0xE9;
    memcpy(target + 1, &jrel, 4);
    target[5] = 0x90;
    VirtualProtect(target, 6, old, &old);
    FlushInstructionCache(GetCurrentProcess(), target, 6);
    logPrintf("glpoly: hook installed at 0x%08x -> %p (trampoline %p)", ADDR_POLY_ENTRY, (void *)&polyThunk, (void *)tramp);

    // entry hooks of the draw-list functions (precise vertices): "mov [slot],eax" + the moved
    // prologue (position independent push/sub) + jmp back. NFS2_GL_PRECISE=0 disables them.
    static const struct { uint32_t addr; uint8_t len; uint8_t bytes[10]; volatile uint32_t *slot; } kEntries[] = {
        { 0x471710u, 9,  { 0x53, 0x51, 0x52, 0x56, 0x57, 0x55, 0x83, 0xEC, 0x50 }, &g_quadItem },
        { 0x471390u, 9,  { 0x53, 0x51, 0x52, 0x56, 0x57, 0x55, 0x83, 0xEC, 0x38 }, &g_triItem },
        { 0x472290u, 10, { 0x51, 0x56, 0x57, 0x55, 0x81, 0xEC, 0xC0, 0x00, 0x00, 0x00 }, &g_trackQuad },
    };
    const char *pe = SDL_getenv("NFS2_GL_PRECISE");
    s_preciseOn = !(pe && pe[0] == '0');
    const char *ex = SDL_getenv("NFS2_GL_EXPAND");
    s_keepExpansion = ex && ex[0] == '1';
    const char *af = SDL_getenv("NFS2_GL_AFFINE");
    s_affine = af && af[0] == '1';
    uint8_t *code = tramp + 32;
    for (int e = 0; s_preciseOn && e < 3; ++e)
    {
        uint8_t *at = (uint8_t *)(uintptr_t)kEntries[e].addr;
        if (memcmp(at, kEntries[e].bytes, kEntries[e].len) != 0)
        {
            logPrintf("glpoly: unexpected bytes at 0x%08x: precise vertices off", kEntries[e].addr);
            s_preciseOn = 0;
            break;
        }
    }
    for (int e = 0; s_preciseOn && e < 3; ++e)
    {
        uint8_t *at = (uint8_t *)(uintptr_t)kEntries[e].addr;
        const uint32_t len = kEntries[e].len;
        uint8_t *p = code;
        *p++ = 0xA3;                                   // mov [slot], eax
        const uint32_t slot = (uint32_t)(uintptr_t)kEntries[e].slot;
        memcpy(p, &slot, 4); p += 4;
        memcpy(p, at, len); p += len;                  // moved prologue
        *p++ = 0xE9;                                   // jmp back
        const uint32_t r = (kEntries[e].addr + len) - ((uint32_t)(uintptr_t)p + 4u);
        memcpy(p, &r, 4); p += 4;
        FlushInstructionCache(GetCurrentProcess(), code, (SIZE_T)(p - code));
        if (!VirtualProtect(at, len, PAGE_EXECUTE_READWRITE, &old))
            break;
        const uint32_t j = (uint32_t)(uintptr_t)code - (kEntries[e].addr + 5u);
        at[0] = 0xE9;
        memcpy(at + 1, &j, 4);
        for (uint32_t k = 5; k < len; ++k)
            at[k] = 0x90;
        VirtualProtect(at, len, old, &old);
        FlushInstructionCache(GetCurrentProcess(), at, len);
        code = p + 4;
    }
    logPrintf("glpoly: precise vertices %s", s_preciseOn ? "on" : "off");

    // translucent sprite span (smoke over the 3D, see spriteTranslucent)
    {
        static const uint8_t kSprite[5] = { 0x53, 0x56, 0x57, 0x55, 0x8B };   // push ebx/esi/edi/ebp; mov
        uint8_t *at = (uint8_t *)(uintptr_t)ADDR_SPRITE_TRANSLUCENT;
        const char *so = SDL_getenv("NFS2_GL_SMOKE");
        if (so && so[0] == '0')
            logPrintf("glpoly: translucent sprite span not replaced (NFS2_GL_SMOKE=0)");
        else if (memcmp(at, kSprite, sizeof(kSprite)) != 0)
            logPrintf("glpoly: unexpected bytes at 0x%08x: translucent sprites not replaced", ADDR_SPRITE_TRANSLUCENT);
        else if (VirtualProtect(at, 5, PAGE_EXECUTE_READWRITE, &old))
        {
            const uint32_t j = (uint32_t)(uintptr_t)&spriteTranslucent - (ADDR_SPRITE_TRANSLUCENT + 5u);
            at[0] = 0xE9;
            memcpy(at + 1, &j, 4);
            VirtualProtect(at, 5, old, &old);
            FlushInstructionCache(GetCurrentProcess(), at, 5);
            logPrintf("glpoly: translucent sprite span 0x%08x replaced", ADDR_SPRITE_TRANSLUCENT);
        }
    }
    return 1;
}
uint32_t glpolyMainViewBase(void) { return s_mainViewBase; }
