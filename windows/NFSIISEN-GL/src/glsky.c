// Glide-style sky for the OpenGL path (DDNGL.txt "GlideSky=1", env NFS2_GL_SKY=0|1 overrides).
//
// The 3dfx exe draws the same horizon (gradient bands + mountain strip) as the software exe and,
// on top of the gradient, a cloud ceiling: a 13x13 grid around the camera, y = offset +
// height*cos(pi*r/2000), each of its 12x12 quads mapping the whole SKY.FSH "CLD<track>" texture,
// added to the sky (GL_ONE, GL_ONE). Only the camera rotation is applied (no translation).
// Parameters come from GAMEDATA\TRACKS\SE\3TRxx.HRZ (see PORTING_NOTES.md, "Céu Glide").
//
// Here: the software sky band (flat item, colour byte set at 0x4734D8) and the earth band
// (0x473500) are patched to write the sentinel 0xFF, so OpenGL shows through them; the mountain
// strip stays software (its transparent texels keep the sentinel). Every frame the entry of the
// software sky function (0x472A70, eax = view) records the main view's rotation matrix and
// projection; glrender.c draws the sky colour, the gradient/earth bands (flat projection like the
// game) and the dome before the 3D polygons.
#include <windows.h>
#include "common.h"

GlSky g_sky;

#define ADDR_SKY_ENTRY   0x00472A70u
#define ADDR_MAIN_VIEW   0x004E0B5Cu
#define ADDR_TRACK       0x004DF53Cu
#define ADDR_SKYCOL      0x004734D8u   // mov ecx,eax  (sky flat colour index)
#define ADDR_EARTHCOL    0x00473500u   // mov edx,eax  (earth flat colour index)

static const uint8_t kSkyPrologue[11] = { 0x53, 0x51, 0x52, 0x57, 0x55, 0x81, 0xEC, 0x88, 0x02, 0x00, 0x00 };

static int parseHrz(const char *text, size_t size, float *out, int max)
{
    int n = 0;
    size_t i = 0;
    while (i < size && n < max)
    {
        if (text[i] == '/' && i + 1 < size && text[i + 1] == '*')
        {
            i += 2;
            while (i + 1 < size && !(text[i] == '*' && text[i + 1] == '/'))
                ++i;
            i += 2;
            continue;
        }
        if ((text[i] >= '0' && text[i] <= '9') || (text[i] == '-' && i + 1 < size && text[i + 1] >= '0' && text[i + 1] <= '9'))
        {
            int neg = text[i] == '-';
            if (neg)
                ++i;
            long v = 0;
            while (i < size && text[i] >= '0' && text[i] <= '9')
                v = v * 10 + (text[i++] - '0');
            out[n++] = (float)(neg ? -v : v);
            continue;
        }
        ++i;
    }
    return n;
}

// EA "refpack" decompression (QFS files).
static uint8_t *unpackQfs(const uint8_t *in, size_t inSize, size_t *outSize)
{
    if (inSize < 8 || in[1] != 0xFB)
        return NULL;
    size_t p = (in[0] & 0x01) ? 5 : 2;
    const size_t size = ((size_t)in[p] << 16) | ((size_t)in[p + 1] << 8) | in[p + 2];
    p += 3;
    uint8_t *out = SDL_malloc(size + 8);
    if (!out)
        return NULL;
    size_t o = 0;
    while (p < inSize && o < size)
    {
        const unsigned b0 = in[p];
        unsigned plain, len = 0, off = 0;
        if (b0 < 0x80) { if (p + 2 > inSize) break; plain = b0 & 3; len = ((b0 & 0x1C) >> 2) + 3; off = ((b0 & 0x60) << 3) + in[p + 1] + 1; p += 2; }
        else if (b0 < 0xC0) { if (p + 3 > inSize) break; plain = (in[p + 1] >> 6) & 3; len = (b0 & 0x3F) + 4; off = ((in[p + 1] & 0x3Fu) << 8) + in[p + 2] + 1; p += 3; }
        else if (b0 < 0xE0) { if (p + 4 > inSize) break; plain = b0 & 3; len = ((b0 & 0x0Cu) << 6) + in[p + 3] + 5; off = ((b0 & 0x10u) << 12) + ((unsigned)in[p + 1] << 8) + in[p + 2] + 1; p += 4; }
        else if (b0 < 0xFC) { plain = ((b0 & 0x1F) << 2) + 4; p += 1; len = 0; }
        else { plain = b0 & 3; p += 1; len = 0; }
        if (p + plain > inSize || o + plain + len > size || off > o + plain)
            break;
        SDL_memcpy(out + o, in + p, plain);
        o += plain; p += plain;
        for (unsigned k = 0; k < len; ++k, ++o)
            out[o] = out[o - off];
        if (b0 >= 0xFC)
            break;
    }
    *outSize = o;
    return out;
}

// The first 8 textures of SE\TRxx0.QFS: the 3dfx horizon (mountain) strip, RGB565 with the
// colour key 0x07C0 (pure green) = transparent. Converted to premultiplied RGBA.
static void loadHorizon(int track)
{
    for (int k = 0; k < 8; ++k)
    {
        SDL_free(g_sky.hz[k]);
        g_sky.hz[k] = NULL;
    }
    char path[64];
    SDL_snprintf(path, sizeof(path), "GAMEDATA\\TRACKS\\SE\\TR%02d0.QFS", track);
    size_t fsize = 0, size = 0;
    uint8_t *file = SDL_LoadFile(path, &fsize);
    uint8_t *d = file ? unpackQfs(file, fsize, &size) : NULL;
    SDL_free(file);
    int loaded = 0;
    if (d && size > 16 && SDL_memcmp(d, "SHPI", 4) == 0)
    {
        const int count = *(int32_t *)(d + 8);
        for (int k = 0; k < 8 && k < count && 16 + 8 * (k + 1) <= (int)size; ++k)
        {
            const uint32_t off = *(const uint32_t *)(d + 16 + 8 * k + 4);
            if (off + 16 > size)
                break;
            const uint8_t *h = d + off;
            const int w = *(const uint16_t *)(h + 4), hh = *(const uint16_t *)(h + 6);
            if (h[0] != 0x78 || w <= 0 || hh <= 0 || w > 512 || hh > 512 || off + 16 + (size_t)w * hh * 2 > size)
                break;
            uint8_t *rgba = SDL_malloc((size_t)w * hh * 4);
            if (!rgba)
                break;
            const uint16_t *px = (const uint16_t *)(h + 16);
            for (int i = 0; i < w * hh; ++i)
            {
                const unsigned c = px[i];
                if (c == 0x07C0)
                {
                    rgba[4 * i] = rgba[4 * i + 1] = rgba[4 * i + 2] = rgba[4 * i + 3] = 0;
                    continue;
                }
                rgba[4 * i] = (uint8_t)(((c >> 11) & 31) * 255 / 31);
                rgba[4 * i + 1] = (uint8_t)(((c >> 5) & 63) * 255 / 63);
                rgba[4 * i + 2] = (uint8_t)((c & 31) * 255 / 31);
                rgba[4 * i + 3] = 255;
            }
            g_sky.hz[k] = rgba;
            g_sky.hzW[k] = w;
            g_sky.hzH[k] = hh;
            ++loaded;
        }
    }
    SDL_free(d);
    g_sky.hzDirty = 1;
    logPrintf("sky: %s: %d horizon textures", path, loaded);
}

// The software horizon strip (2D items type 0x15, textures at 0x51B790[0..7] = PC\TRxx0.QFS
// 0000-0007, 80x150, only used there) is made fully transparent: the OpenGL strip replaces it.
static void hideSoftwareHorizon(void)
{
    // 0x51B790[k] = pointer to a 12-byte texture record (stride 0xC, filled at 0x473545); the
    // shape (FSH record type 0x7B) is one of its dwords: the first that looks like one is used.
    for (int k = 0; k < 8; ++k)
    {
        const uint32_t rec = MEM32(0x0051B790u + 4u * k);
        if (rec < 0x10000u || IsBadReadPtr((const void *)(uintptr_t)rec, 12))
            continue;
        uint32_t shape = 0;
        int field = -1;
        for (int f = 0; f < 3 && !shape; ++f)
        {
            const uint32_t s = MEM32(rec + 4u * f);
            if (s >= 0x10000u && !IsBadReadPtr((const void *)(uintptr_t)s, 16) && MEM8(s) == 0x7B)
                shape = s, field = f;
        }
        if (!shape)
        {
            if (g_sky.hiddenLogs++ < 8)
                logPrintf("sky: horizon record %d at 0x%08x: %08x %08x %08x (no 8-bit shape)", k, rec, MEM32(rec), MEM32(rec + 4), MEM32(rec + 8));
            continue;
        }
        (void)field;
        const int w = *(volatile uint16_t *)(uintptr_t)(shape + 4), h = *(volatile uint16_t *)(uintptr_t)(shape + 6);
        if (w <= 0 || h <= 0 || w > 512 || h > 512)
            continue;
        uint8_t *texels = (uint8_t *)(uintptr_t)(shape + 0x10);
        if (texels[0] == 0xFF && texels[w * h - 1] == 0xFF && texels[(w * h) / 2] == 0xFF)
            continue;
        g_sky.hzShape[k] = shape;
        SDL_memset(texels, 0xFF, (size_t)w * h);
        if (g_sky.hiddenLogs++ < 8)
            logPrintf("sky: software horizon texture %d (0x%08x, %dx%d) hidden", k, shape, w, h);
    }
}

static void loadTrack(int track)
{
    g_sky.track = track;
    g_sky.ready = 0;
    char path[64];
    SDL_snprintf(path, sizeof(path), "GAMEDATA\\TRACKS\\SE\\3TR%02d.HRZ", track);
    size_t size = 0;
    char *text = SDL_LoadFile(path, &size);
    if (!text)
    {
        logPrintf("sky: %s not found, Glide sky off for this track", path);
        return;
    }
    float f[40];
    const int n = parseHrz(text, size, f, 40);
    SDL_free(text);
    if (n < 27)
    {
        logPrintf("sky: %s has %d values (27 expected), Glide sky off", path, n);
        return;
    }
    SDL_memcpy(g_sky.hrz, f, sizeof(float) * 27);
    // 3dfx exe: dome on tracks 2-7 only (byte_4EFC40); track 7 uses half intensity
    g_sky.dome = track >= 2 && track <= 7;
    g_sky.domeGain = track == 7 ? 0.5f : 1.0f;
    SDL_free(g_sky.cld);
    g_sky.cld = NULL;
    if (g_sky.dome)
    {
        size_t fsize = 0;
        uint8_t *fsh = SDL_LoadFile("GAMEDATA\\TRACKS\\SE\\SKY.FSH", &fsize);
        char name[5];
        SDL_snprintf(name, sizeof(name), "CLD%d", track);
        if (fsh && fsize > 16 && SDL_memcmp(fsh, "SHPI", 4) == 0)
        {
            const int count = *(int32_t *)(fsh + 8);
            for (int e = 0; e < count && 16 + 8 * (e + 1) <= (int)fsize; ++e)
            {
                const uint8_t *dir = fsh + 16 + 8 * e;
                if (SDL_memcmp(dir, name, 4) != 0)
                    continue;
                const uint32_t off = *(const uint32_t *)(dir + 4);
                if (off + 16 > fsize)
                    break;
                const uint8_t *h = fsh + off;
                const int w = *(const uint16_t *)(h + 4), hh = *(const uint16_t *)(h + 6);
                if (h[0] != 0x78 || w <= 0 || hh <= 0 || off + 16 + (size_t)w * hh * 2 > fsize)
                {
                    logPrintf("sky: %s entry %s type %02x %dx%d not usable", "SKY.FSH", name, h[0], w, hh);
                    break;
                }
                g_sky.cld = SDL_malloc((size_t)w * hh * 2);
                if (g_sky.cld)
                {
                    SDL_memcpy(g_sky.cld, h + 16, (size_t)w * hh * 2);
                    g_sky.cldW = w;
                    g_sky.cldH = hh;
                    g_sky.cldDirty = 1;
                }
                break;
            }
        }
        SDL_free(fsh);
        if (!g_sky.cld)
        {
            logPrintf("sky: SKY.FSH %s not found, no cloud dome", name);
            g_sky.dome = 0;
        }
    }
    loadHorizon(track);
    g_sky.ready = 1;
    logPrintf("sky: track %d: dome %d (gain %.1f, offset %.0f height %.0f), radius %.0f angle %.0f flat %.0f base %.0f height %.0f mid %.0f, sky top %.0f,%.0f,%.0f",
              track, g_sky.dome, (double)g_sky.domeGain, (double)f[0], (double)f[1], (double)f[4], (double)f[5],
              (double)f[6], (double)f[7], (double)f[8], (double)f[9], (double)f[18], (double)f[19], (double)f[20]);
}

__attribute__((force_align_arg_pointer))
void __cdecl skySnapshot(uint32_t view)
{
    if (view != ADDR_MAIN_VIEW)
        return;
    const int track = (int)MEM32(ADDR_TRACK);
    if (track != g_sky.track || !g_sky.loaded)
    {
        g_sky.loaded = 1;
        loadTrack(track);
    }
    if (g_sky.ready && g_sky.hz[0])
        hideSoftwareHorizon();
    const int32_t *m = (const int32_t *)(uintptr_t)(view + 0x44);
    for (int i = 0; i < 9; ++i)
        g_sky.m[i] = (float)m[i] * (1.0f / 65536.0f);
    const float fyRaw = (float)(int32_t)MEM32(0x004CA47Cu);
    static int loggedFy;
    if (!loggedFy++)
        logPrintf("sky: focal x %d y %d (raw), centre %d,%d", (int32_t)MEM32(0x004CA478u), (int32_t)fyRaw,
                  (int32_t)MEM32(0x004CA470u), (int32_t)MEM32(0x004CA474u));
    // Focal, centre and clip are NOT read here: when the sky of the main view is set up, the
    // projection globals still hold the previous view's (the 150x70 rear-view mirror), so the
    // horizon came out tiny in a corner. glpoly.c records them from the main view's polygons.
    if (g_sky.cx == 0.f)
    {
        g_sky.cx = 320.f; g_sky.cy = 240.f;
        g_sky.clip[0] = 0; g_sky.clip[1] = 0; g_sky.clip[2] = 640; g_sky.clip[3] = 480;
    }
    g_sky.serial = glpolyFrameSerial();
    g_sky.valid = g_sky.ready;
    // stale sentinels must be restored before the (now sentinel) sky band is drawn this frame
    glpolySkyFrameStart();
}

static int configured(void)
{
    const char *e = SDL_getenv("NFS2_GL_SKY");
    if (e)
        return e[0] == '1';
    size_t size = 0;
    char *text = SDL_LoadFile("DDNGL.txt", &size);
    int on = 0;
    if (text)
    {
        const char *key = "GlideSky=";
        for (size_t i = 0; i + 9 < size; ++i)
            if ((i == 0 || text[i - 1] == '\n') && SDL_memcmp(text + i, key, 9) == 0)
            {
                on = text[i + 9] == '1';
                break;
            }
        SDL_free(text);
    }
    return on;
}

void glskyInstall(void)
{
    if (!configured())
    {
        logPrintf("sky: software sky (GlideSky=0)");
        return;
    }
    uint8_t *entry = (uint8_t *)(uintptr_t)ADDR_SKY_ENTRY;
    uint8_t *sky = (uint8_t *)(uintptr_t)ADDR_SKYCOL;
    uint8_t *earth = (uint8_t *)(uintptr_t)ADDR_EARTHCOL;
    if (SDL_memcmp(entry, kSkyPrologue, sizeof(kSkyPrologue)) != 0 || sky[0] != 0x89 || sky[1] != 0xC1
        || earth[0] != 0x89 || earth[1] != 0xC2 || sky[3] != 0xC0 || earth[3] != 0xC0)
    {
        logPrintf("sky: unexpected code at 0x%08x/0x%08x/0x%08x, Glide sky off", ADDR_SKY_ENTRY, ADDR_SKYCOL, ADDR_EARTHCOL);
        return;
    }
    // trampoline: pushad; push eax; call skySnapshot; add esp,4; popad; <prologue>; jmp back
    uint8_t *t = VirtualAlloc(NULL, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!t)
        return;
    uint8_t *p = t;
    *p++ = 0x60;
    *p++ = 0x50;
    *p++ = 0xE8;
    const int32_t call = (int32_t)((uintptr_t)&skySnapshot - ((uintptr_t)p + 4));
    SDL_memcpy(p, &call, 4); p += 4;
    *p++ = 0x83; *p++ = 0xC4; *p++ = 0x04;
    *p++ = 0x61;
    SDL_memcpy(p, kSkyPrologue, sizeof(kSkyPrologue)); p += sizeof(kSkyPrologue);
    *p++ = 0xE9;
    const int32_t back = (int32_t)((ADDR_SKY_ENTRY + sizeof(kSkyPrologue)) - ((uintptr_t)p + 4));
    SDL_memcpy(p, &back, 4); p += 4;
    FlushInstructionCache(GetCurrentProcess(), t, (SIZE_T)(p - t));
    DWORD old;
    if (!VirtualProtect(entry, sizeof(kSkyPrologue), PAGE_EXECUTE_READWRITE, &old))
        return;
    entry[0] = 0xE9;
    const int32_t j = (int32_t)((uintptr_t)t - (ADDR_SKY_ENTRY + 5));
    SDL_memcpy(entry + 1, &j, 4);
    for (size_t k = 5; k < sizeof(kSkyPrologue); ++k)
        entry[k] = 0x90;
    VirtualProtect(entry, sizeof(kSkyPrologue), old, &old);
    // sky and earth flat colours -> sentinel (mov cl,0FFh / mov dl,0FFh)
    if (VirtualProtect(sky, 2, PAGE_EXECUTE_READWRITE, &old))
    {
        sky[0] = 0xB1; sky[1] = 0xFF;
        VirtualProtect(sky, 2, old, &old);
    }
    if (VirtualProtect(earth, 2, PAGE_EXECUTE_READWRITE, &old))
    {
        earth[0] = 0xB2; earth[1] = 0xFF;
        VirtualProtect(earth, 2, old, &old);
    }
    FlushInstructionCache(GetCurrentProcess(), NULL, 0);
    g_sky.installed = 1;
    logPrintf("sky: Glide sky on (hook 0x%08x, sky/earth bands -> sentinel)", ADDR_SKY_ENTRY);
}
