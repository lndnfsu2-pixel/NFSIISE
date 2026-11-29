// Dashboard overlay for the 3dfx executable of NFS II SE, drawn with Glide 2.x calls.
//
// The dashboards live in GAMEDATA\DASHHUD\PC\DSHnn.QFS (RefPack-compressed FSH/SHPI):
//   'dash'  640x480 8-bit image, index 0xFF transparent (windscreen)
//   'mirr'  rear-view mirror frame (not drawn: the game's own 3D mirror is kept bare)
//   'NNcw'/'NNcc' steering wheel rotated NN degrees clockwise / counter-clockwise (00 04 12 18 27 38)
//   '!pal'  256 BGRA colours (code 0x2A)
//   'bit1'/'bit2' needle hub caps (tach / speedo)
//   'dash' attachment of type 0x7C: needle geometry (int32 pairs, count 29 at +4, data at +8):
//           tach pivot + 11 points (0..10000 rpm), speedo pivot + 16 points (0..450 km/h)
// Textures are uploaded to TMU1 (the game only uses TMU0) as ARGB1555 tiles (256x256, or one
// smaller square for small sprites) with a one-texel border, and drawn after the 3D scene,
// before the HUD (see dashClipWindow), with the Glide state saved/restored.
//
// Game state is read from NFS2SEA.EXE memory (fixed addresses: the exe always loads at
// 0x400000; found by matching NFS2SEN.EXE code, checked in game, see PORTING_NOTES.md).

#include <windows.h>
#include "dash.h"

typedef struct { float sow, tow, oow; } TmuVertex;
typedef struct { float x, y, z, r, g, b, ooz, a, oow; TmuVertex tmu[2]; } GrVertex;
typedef struct { int smallLod, largeLod, aspectRatio, format; void* data; } GrTexInfo;

enum { TILE = 256, MAX_TILES = 16, WHEEL_FRAMES = 11 };
enum { GR_TMU0 = 0, GR_TMU1 = 1, GR_LOD_256 = 0, GR_ASPECT_1x1 = 3, GR_TEXFMT_ARGB_1555 = 0xB, GR_MIPMAPLEVELMASK_BOTH = 3 };

typedef struct
{
    int count;                 // tiles
    int size, lod;             // tile edge in texels (power of two) and its GrLOD_t
    int x[MAX_TILES], y[MAX_TILES], w[MAX_TILES], h[MAX_TILES];   // destination rectangle (game pixels)
    unsigned address[MAX_TILES];
} Sprite;

static struct
{
    int screenW, screenH, originLowerLeft;
    int trianglesThisFrame, prevTriangles;
    int loadedDash;           // dsh index currently uploaded, -1 = none
    int failedDash;            // dsh index whose file could not be loaded (not retried), -1 = none
    int contextSerial, uploadedSerial;
    unsigned char* file;       // decompressed FSH
    unsigned fileSize;
    unsigned palette[256];     // 0x00RRGGBB
    Sprite dash, wheels[WHEEL_FRAMES], bits[2];
    int needles;               // needle geometry present (analog gauges)
    int tach[12][2], speedo[17][2];   // pivot, then points
    unsigned nextAddress;
    unsigned short* scratch;   // one tile
} g = { .screenW = 640, .screenH = 480, .loadedDash = -1, .failedDash = -1, .uploadedSerial = -1 };

static const char* const kWheelNames[11] = { "38cc", "27cc", "18cc", "12cc", "04cc", "00cc", "04cw", "12cw", "18cw", "27cw", "38cw" };

// ---------------------------------------------------------------------------
// real Glide functions
// ---------------------------------------------------------------------------
#define GLIDE(ret, name, decorated, args) \
    static ret (__stdcall *name) args; \
    static void load_##name(void) { if (!name) name = (ret (__stdcall *) args)glideFunction(decorated); }

GLIDE(void, grGlideGetState, "_grGlideGetState@4", (void*))
GLIDE(void, grGlideSetState, "_grGlideSetState@4", (const void*))
GLIDE(void, grDrawTriangle, "_grDrawTriangle@12", (const GrVertex*, const GrVertex*, const GrVertex*))
GLIDE(unsigned, grTexMinAddress, "_grTexMinAddress@4", (int))
GLIDE(unsigned, grTexMaxAddress, "_grTexMaxAddress@4", (int))
GLIDE(void, grTexDownloadMipMap, "_grTexDownloadMipMap@16", (int, unsigned, unsigned, GrTexInfo*))
GLIDE(void, grTexSource, "_grTexSource@16", (int, unsigned, unsigned, GrTexInfo*))
GLIDE(void, grTexCombine, "_grTexCombine@28", (int, int, int, int, int, int, int))
GLIDE(void, grTexFilterMode, "_grTexFilterMode@12", (int, int, int))
GLIDE(void, grTexClampMode, "_grTexClampMode@12", (int, int, int))
GLIDE(void, grTexMipMapMode, "_grTexMipMapMode@12", (int, int, int))
GLIDE(void, grColorCombine, "_grColorCombine@20", (int, int, int, int, int))
GLIDE(void, grAlphaCombine, "_grAlphaCombine@20", (int, int, int, int, int))
GLIDE(void, grAlphaBlendFunction, "_grAlphaBlendFunction@16", (int, int, int, int))
GLIDE(void, grAlphaTestFunction, "_grAlphaTestFunction@4", (int))
GLIDE(void, grDepthBufferMode, "_grDepthBufferMode@4", (int))
GLIDE(void, grDepthMask, "_grDepthMask@4", (int))
GLIDE(void, grCullMode, "_grCullMode@4", (int))
GLIDE(void, grFogMode, "_grFogMode@4", (int))
GLIDE(void, grChromakeyMode, "_grChromakeyMode@4", (int))
GLIDE(void, grClipWindow, "_grClipWindow@16", (int, int, int, int))
GLIDE(void, grDepthBiasLevel, "_grDepthBiasLevel@4", (int))

static void loadGlide(void)
{
    load_grGlideGetState(); load_grGlideSetState(); load_grDrawTriangle(); load_grTexMinAddress();
    load_grTexMaxAddress(); load_grTexDownloadMipMap(); load_grTexSource(); load_grTexCombine();
    load_grTexFilterMode(); load_grTexClampMode(); load_grTexMipMapMode(); load_grColorCombine();
    load_grAlphaCombine(); load_grAlphaBlendFunction(); load_grAlphaTestFunction(); load_grDepthBufferMode();
    load_grDepthMask(); load_grCullMode(); load_grFogMode(); load_grChromakeyMode(); load_grClipWindow();
    load_grDepthBiasLevel();
}

// ---------------------------------------------------------------------------
// QFS / FSH
// ---------------------------------------------------------------------------
static unsigned char* readFile(const char* path, unsigned* size)
{
    HANDLE f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE)
        return NULL;
    *size = GetFileSize(f, NULL);
    unsigned char* data = (unsigned char*)VirtualAlloc(NULL, *size + 16, MEM_COMMIT, PAGE_READWRITE);
    DWORD got = 0;
    if (data)
        ReadFile(f, data, *size, &got, NULL);
    CloseHandle(f);
    return data;
}

// RefPack (EA "QFS") decompression; returns a VirtualAlloc'ed buffer.
static unsigned char* unpack(const unsigned char* s, unsigned srcSize, unsigned* outSize)
{
    if (srcSize < 5 || s[0] != 0x10 || s[1] != 0xFB)
        return NULL;
    unsigned size = ((unsigned)s[2] << 16) | ((unsigned)s[3] << 8) | s[4];
    unsigned char* d = (unsigned char*)VirtualAlloc(NULL, size + 16, MEM_COMMIT, PAGE_READWRITE);
    if (!d)
        return NULL;
    unsigned sp = 5, dp = 0;
    while (sp < srcSize && dp < size)
    {
        unsigned c = s[sp++], lit, cnt = 0, off = 0;
        if (!(c & 0x80)) { unsigned b = s[sp++]; lit = c & 3; cnt = ((c & 0x1C) >> 2) + 3; off = ((c & 0x60) << 3) + b + 1; }
        else if (!(c & 0x40)) { unsigned b = s[sp++], e = s[sp++]; lit = b >> 6; cnt = (c & 0x3F) + 4; off = ((b & 0x3F) << 8) + e + 1; }
        else if (!(c & 0x20)) { unsigned b = s[sp++], e = s[sp++], f = s[sp++]; lit = c & 3; cnt = ((c & 0x0C) << 6) + f + 5; off = ((c & 0x10) << 12) + (b << 8) + e + 1; }
        else
        {
            lit = (c & 0x1F) * 4 + 4;
            if (lit > 0x70)
            {
                lit = c & 3;
                while (lit-- && dp < size) d[dp++] = s[sp++];
                break;
            }
        }
        while (lit-- && dp < size) d[dp++] = s[sp++];
        if (off > dp) break;
        while (cnt-- && dp < size) { d[dp] = d[dp - off]; ++dp; }
    }
    *outSize = size;
    return d;
}

static unsigned rd32(const unsigned char* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((unsigned)p[3] << 24); }
static unsigned rd16(const unsigned char* p) { return p[0] | (p[1] << 8); }

// Returns the offset of the first block of the named FSH entry, or 0.
static unsigned findEntry(const char* name)
{
    if (!g.file || g.fileSize < 16 || rd32(g.file) != 0x49504853 /* SHPI */)
        return 0;
    unsigned count = rd32(g.file + 8);
    for (unsigned i = 0; i < count; ++i)
    {
        const unsigned char* e = g.file + 16 + 8 * i;
        if (e[0] == (unsigned char)name[0] && e[1] == (unsigned char)name[1] && e[2] == (unsigned char)name[2] && e[3] == (unsigned char)name[3])
            return rd32(e + 4);
    }
    return 0;
}

static int loadFile(int dashIndex)
{
    char path[MAX_PATH];
    GetModuleFileNameA(NULL, path, MAX_PATH);
    int n = lstrlenA(path);
    while (n > 0 && path[n - 1] != '\\')
        --n;
    wsprintfA(path + n, "gamedata\\dashhud\\pc\\dsh%02d.qfs", dashIndex);
    unsigned packedSize = 0;
    unsigned char* packed = readFile(path, &packedSize);
    if (!packed)
    {
        dashLogf("glidedash: cannot open %s", path);
        return 0;
    }
    if (g.file)
        VirtualFree(g.file, 0, MEM_RELEASE);
    g.file = unpack(packed, packedSize, &g.fileSize);
    VirtualFree(packed, 0, MEM_RELEASE);
    if (!g.file || !findEntry("dash"))
    {
        dashLogf("glidedash: %s is not a dashboard file", path);
        return 0;
    }
    unsigned pal = findEntry("!pal");
    if (pal && g.file[pal] == 0x2A)
        for (int i = 0; i < 256; ++i)
            g.palette[i] = ((unsigned)g.file[pal + 16 + 4 * i + 2] << 16) | ((unsigned)g.file[pal + 16 + 4 * i + 1] << 8) | g.file[pal + 16 + 4 * i];
    dashLogf("glidedash: loaded %s (%d bytes)", path, (int)g.fileSize);
    return 1;
}

// ---------------------------------------------------------------------------
// textures
// ---------------------------------------------------------------------------
static int g_gammaMilli = 1000;   // last grGammaCorrectionValue of the game, x1000
static int g_lutGamma = -1;       // gamma the LUT below was built for
static unsigned char g_gammaLut[256];
static int g_keyIndex = -1;       // palette index made transparent in the sprite being uploaded

// x^p for x in (0, 1], without libm: exp(p * ln x).
static float powUnit(float x, float p)
{
    if (x <= 0.0f)
        return 0.0f;
    float ln = 0.0f;
    while (x < 1.0f) { x *= 2.0f; ln -= 0.69314718f; }        // x = m * 2^e, m in [1, 2)
    const float z = (x - 1.0f) / (x + 1.0f), z2 = z * z;      // ln m = 2 atanh z, z in [0, 1/3]
    float term = z, sum = 0.0f;
    for (int k = 1; k < 20; k += 2) { sum += term / (float)k; term *= z2; }
    float y = p * (ln + 2.0f * sum);                           // <= 0
    float scale = 1.0f;
    while (y < -0.69314718f) { y += 0.69314718f; scale *= 0.5f; }
    float e = 1.0f, t = 1.0f;
    for (int k = 1; k < 12; ++k) { t *= y / (float)k; e += t; }
    return scale * e;
}

// The game sets grGammaCorrectionValue(1.5), which brightens the whole frame (output = in^(1/g)).
// The dashboard art was made for the software renderer without that, so pre-darken it: in^g.
static void buildGammaLut(void)
{
    if (g_lutGamma == g_gammaMilli)
        return;
    const float p = (float)g_gammaMilli / 1000.0f;
    for (int i = 0; i < 256; ++i)
        g_gammaLut[i] = (unsigned char)(int)(255.0f * powUnit((float)i / 255.0f, p) + 0.5f);
    g_lutGamma = g_gammaMilli;
}

static void uploadTile(unsigned address, const unsigned char* pixels, int imgW, int imgH, int srcX, int srcY, int size, int lod)
{
    buildGammaLut();
    // tile texel (tx, ty) = image pixel (srcX - 1 + tx, srcY - 1 + ty), edge clamped; outside = transparent
    for (int ty = 0; ty < size; ++ty)
    {
        int sy = srcY - 1 + ty;
        for (int tx = 0; tx < size; ++tx)
        {
            int sx = srcX - 1 + tx;
            unsigned short texel = 0;
            if (sx >= -1 && sy >= -1 && sx <= imgW && sy <= imgH)
            {
                int cx = sx < 0 ? 0 : (sx >= imgW ? imgW - 1 : sx);
                int cy = sy < 0 ? 0 : (sy >= imgH ? imgH - 1 : sy);
                unsigned idx = pixels[cy * imgW + cx];
                if (idx != 0xFF && (int)idx != g_keyIndex)
                {
                    unsigned c = g.palette[idx];
                    unsigned r = g_gammaLut[(c >> 16) & 0xFF], gr = g_gammaLut[(c >> 8) & 0xFF], b = g_gammaLut[c & 0xFF];
                    texel = (unsigned short)(0x8000 | ((r >> 3) << 10) | ((gr >> 3) << 5) | (b >> 3));
                }
            }
            g.scratch[ty * size + tx] = texel;
        }
    }
    GrTexInfo info = { lod, lod, GR_ASPECT_1x1, GR_TEXFMT_ARGB_1555, g.scratch };
    grTexDownloadMipMap(GR_TMU1, address, GR_MIPMAPLEVELMASK_BOTH, &info);
}

// Uploads the image of an FSH entry at g.nextAddress: one square tile of the smallest power of
// two that holds it (plus the border), or 256x256 tiles for big images.
static int uploadSprite(Sprite* sprite, const char* name, int useHeaderPosition)
{
    sprite->count = 0;
    unsigned entry = findEntry(name);
    if (!entry || g.file[entry] != 0x7B)
        return 0;
    int w = (int)rd16(g.file + entry + 4), h = (int)rd16(g.file + entry + 6);
    int px = useHeaderPosition ? (short)rd16(g.file + entry + 12) : 0;
    int py = useHeaderPosition ? (short)rd16(g.file + entry + 14) : 0;
    const unsigned char* pixels = g.file + entry + 16;
    // 'mirr': its inside is filled with a key colour (yellow in DSH01) where the software
    // renderer draws the rear view; take the colour at the centre and make it transparent.
    g_keyIndex = (name[0] == 'm' && name[1] == 'i') ? pixels[(h / 2) * w + w / 2] : -1;
    sprite->size = TILE;
    sprite->lod = GR_LOD_256;
    while (sprite->size > 8 && (w + 2) <= sprite->size / 2 && (h + 2) <= sprite->size / 2)
    {
        sprite->size /= 2;
        ++sprite->lod;                           // GR_LOD_128 = 1 ... GR_LOD_8 = 5
    }
    const int step = sprite->size - 2;
    int index = 0;
    for (int y = 0; y < h; y += step)
    {
        for (int x = 0; x < w; x += step)
        {
            if (index >= MAX_TILES)
                break;
            sprite->x[index] = px + x;
            sprite->y[index] = py + y;
            sprite->w[index] = (w - x) < step ? (w - x) : step;
            sprite->h[index] = (h - y) < step ? (h - y) : step;
            sprite->address[index] = g.nextAddress;
            g.nextAddress += (unsigned)(sprite->size * sprite->size * 2);
            uploadTile(sprite->address[index], pixels, w, h, x, y, sprite->size, sprite->lod);
            ++index;
        }
    }
    sprite->count = index;
    return 1;
}

// Needle geometry: attachment block of type 0x7C after the 'dash' image.
static void loadNeedles(void)
{
    g.needles = 0;
    unsigned block = findEntry("dash");
    for (int guard = 0; block && guard < 8; ++guard)
    {
        const unsigned header = rd32(g.file + block), next = header >> 8;
        if ((header & 0xFF) == 0x7C)
        {
            if (rd32(g.file + block + 4) != 29 || block + 8 + 29 * 8 > g.fileSize)
                return;                          // digital dash (DSH04) or unknown layout
            const unsigned char* d = g.file + block + 8;
            for (int i = 0; i < 12; ++i)
            {
                g.tach[i][0] = (int)rd32(d + 8 * i);
                g.tach[i][1] = (int)rd32(d + 8 * i + 4);
            }
            for (int i = 0; i < 17; ++i)
            {
                g.speedo[i][0] = (int)rd32(d + 0x60 + 8 * i);
                g.speedo[i][1] = (int)rd32(d + 0x60 + 8 * i + 4);
            }
            g.needles = 1;
            return;
        }
        if (!next || block + next >= g.fileSize)
            return;
        block += next;
    }
}

static int prepare(int dashIndex)
{
    loadGlide();
    if (!g.scratch)
        g.scratch = (unsigned short*)VirtualAlloc(NULL, TILE * TILE * 2, MEM_COMMIT, PAGE_READWRITE);
    if (!g.scratch)
        return 0;
    if (g.loadedDash == dashIndex && g.uploadedSerial == g.contextSerial)
        return 1;
    if (dashIndex == g.failedDash)
        return 0;
    if (g.loadedDash != dashIndex && !loadFile(dashIndex))
    {
        g.loadedDash = -1;
        g.failedDash = dashIndex;
        return 0;
    }
    // TMU1 (4 MB): dash 6 tiles + 11 wheel frames x 2 = 28 tiles of 128 KB, + hub caps
    g.nextAddress = grTexMinAddress(GR_TMU1);
    uploadSprite(&g.dash, "dash", 0);
    for (int i = 0; i < WHEEL_FRAMES; ++i)
        uploadSprite(&g.wheels[i], kWheelNames[i], 1);
    uploadSprite(&g.bits[0], "bit1", 1);
    uploadSprite(&g.bits[1], "bit2", 1);
    loadNeedles();
    if (g.nextAddress > grTexMaxAddress(GR_TMU1))
        dashLog("glidedash: TMU1 overflow, some sprites will be wrong");
    g.loadedDash = dashIndex;
    g.uploadedSerial = g.contextSerial;
    dashLogf("glidedash: dsh%02d uploaded to TMU1, %d bytes (min 0x%x max 0x%x), needles %d",
             dashIndex, (int)(g.nextAddress - grTexMinAddress(GR_TMU1)), grTexMinAddress(GR_TMU1), grTexMaxAddress(GR_TMU1), g.needles);
    return 1;
}

static void drawSprite(const Sprite* sprite)
{
    const float sx = (float)g.screenW / 640.0f, sy = (float)g.screenH / 480.0f;
    for (int i = 0; i < sprite->count; ++i)
    {
        GrTexInfo info = { sprite->lod, sprite->lod, GR_ASPECT_1x1, GR_TEXFMT_ARGB_1555, NULL };
        grTexSource(GR_TMU1, sprite->address[i], GR_MIPMAPLEVELMASK_BOTH, &info);
        float x0 = sprite->x[i] * sx, y0 = sprite->y[i] * sy;
        float x1 = (sprite->x[i] + sprite->w[i]) * sx, y1 = (sprite->y[i] + sprite->h[i]) * sy;
        if (g.originLowerLeft)
        {
            y0 = (float)g.screenH - y0;
            y1 = (float)g.screenH - y1;
        }
        float s0 = 1.0f, t0 = 1.0f, s1 = 1.0f + sprite->w[i], t1 = 1.0f + sprite->h[i];
        GrVertex v[4];
        memset(v, 0, sizeof(v));
        const float xs[4] = { x0, x1, x1, x0 }, ys[4] = { y0, y0, y1, y1 };
        const float ss[4] = { s0, s1, s1, s0 }, ts[4] = { t0, t0, t1, t1 };
        for (int k = 0; k < 4; ++k)
        {
            v[k].x = xs[k]; v[k].y = ys[k];
            v[k].r = v[k].g = v[k].b = v[k].a = 255.0f;
            v[k].oow = 1.0f; v[k].ooz = 65535.0f;
            v[k].tmu[0].sow = ss[k]; v[k].tmu[0].tow = ts[k]; v[k].tmu[0].oow = 1.0f;
            v[k].tmu[1].sow = ss[k]; v[k].tmu[1].tow = ts[k]; v[k].tmu[1].oow = 1.0f;
        }
        grDrawTriangle(&v[0], &v[1], &v[2]);
        grDrawTriangle(&v[0], &v[2], &v[3]);
    }
}

// ---------------------------------------------------------------------------
// hooks
// ---------------------------------------------------------------------------

void dashWindowOpened(int resolution, int origin)
{
    // GrScreenResolution_t: 7 = 640x480, 8 = 800x600, 0xC = 1024x768
    g.screenW = 640; g.screenH = 480;
    if (resolution == 8) { g.screenW = 800; g.screenH = 600; }
    else if (resolution == 0xC) { g.screenW = 1024; g.screenH = 768; }
    g.originLowerLeft = origin == 1;
    ++g.contextSerial;
    dashLogf("glidedash: grSstWinOpen resolution=%d origin=%d", resolution, origin);
}

static int g_frame;
static int g_frames3D;          // consecutive frames with a 3D scene

void dashGamma(float value)
{
    const int milli = (int)(value * 1000.0f);
    if (milli < 200 || milli > 5000)
        return;
    if (milli != g_gammaMilli)
        g.uploadedSerial = -1;                   // re-upload the textures with the new curve
    g_gammaMilli = milli;
    dashLogf("glidedash: gamma %d/1000", g_gammaMilli);
}

// Numeric environment variable; 'fallback' when unset, 'whenOne' when set to 1 / non-numeric.
static int envNumber(const char* name, int fallback, int whenOne)
{
    char text[16];
    if (!GetEnvironmentVariableA(name, text, sizeof(text)))
        return fallback;
    int value = 0;
    for (const char* p = text; *p >= '0' && *p <= '9'; ++p)
        value = value * 10 + (*p - '0');
    return value <= 1 ? whenOne : value;
}

// GLIDEDASH_TRACE=1 (or =n): logs the Glide calls of race frames 200..201 (or n..n+1) with a 3D scene.
static int traceFrame(void)
{
    static int frame = -2;
    if (frame == -2)
        frame = envNumber("GLIDEDASH_TRACE", -1, 200);
    return frame;
}

void dashEvent(const char* name, int a, int b, int c, int d)
{
    const int trace = traceFrame();
    if (trace >= 0 && g_frames3D >= trace && g_frames3D < trace + 2)
        dashLogf("trace: frame %d tri=%d %s(%d, %d, %d, %d)", g_frame, g.trianglesThisFrame, name, a, b, c, d);
}

// Reads game memory without faulting on a bad address.
static int readMem(unsigned address, void* out, unsigned size)
{
    SIZE_T got = 0;
    return ReadProcessMemory(GetCurrentProcess(), (const void*)address, out, size, &got) && got == size;
}

// GLIDEDASH_PROBE=addr[+off][,...] (hex): every 30 frames with a 3D scene, logs the dword at
// each address; "addr+off" dereferences addr first (pointer + offset). Used to verify addresses.
static void probe(void)
{
    static int state = -1;
    static char spec[512];
    if (state < 0)
        state = GetEnvironmentVariableA("GLIDEDASH_PROBE", spec, sizeof(spec)) ? 1 : 0;
    if (!state || g_frames3D % 30 != 0)
        return;
    char line[1024];
    int n = wsprintfA(line, "probe f%d:", g_frame);
    const char* p = spec;
    while (*p && n < 900)
    {
        unsigned addr = 0, off = 0;
        int hasOff = 0;
        while (*p && *p != ',' && *p != '+')
        {
            char c = *p++;
            addr = addr * 16 + (unsigned)(c <= '9' ? c - '0' : (c | 0x20) - 'a' + 10);
        }
        if (*p == '+')
        {
            ++p;
            hasOff = 1;
            while (*p && *p != ',')
            {
                char c = *p++;
                off = off * 16 + (unsigned)(c <= '9' ? c - '0' : (c | 0x20) - 'a' + 10);
            }
        }
        if (*p == ',')
            ++p;
        unsigned value = 0, base = addr;
        int ok = 1;
        if (hasOff)
            ok = readMem(addr, &base, 4), base += off;
        ok = ok && readMem(base, &value, 4);
        n += ok ? wsprintfA(line + n, " %x=%d(0x%x)", base, (int)value, value) : wsprintfA(line + n, " %x=?", base);
    }
    dashLog(line);
}

// GLIDEDASH_SCAN=1: finds the camera-mode variable at run time. Snapshots the game's data
// (DGROUP + .bss) before the first C press and 30 frames after each of 6 presses (the camera
// cycles through 3 modes, twice), marks bytes that change while no key is pressed as
// unstable, and logs bytes following a, b, c, a, b, c, a with a, b, c distinct.
enum { SCAN_BEGIN = 0x4C6000, SCAN_END = 0x5B8600, SCAN_SIZE = SCAN_END - SCAN_BEGIN, SCAN_PRESSES = 6 };
static void scanCamera(void)
{
    static int state = -1, presses, waitFrames, wasDown;
    static unsigned char *snap[SCAN_PRESSES + 1], *unstable, *cur;
    if (state < 0)
    {
        state = GetEnvironmentVariableA("GLIDEDASH_SCAN", NULL, 0) ? 0 : 99;
        if (state == 0)
            dashLogf("scan: exe base %p", (void*)GetModuleHandleA(NULL));
    }
    if (state == 99)
        return;
    if (!snap[0])
    {
        for (int i = 0; i <= SCAN_PRESSES; ++i)
            snap[i] = (unsigned char*)VirtualAlloc(NULL, SCAN_SIZE, MEM_COMMIT, PAGE_READWRITE);
        unstable = (unsigned char*)VirtualAlloc(NULL, SCAN_SIZE, MEM_COMMIT, PAGE_READWRITE);
        cur = (unsigned char*)VirtualAlloc(NULL, SCAN_SIZE, MEM_COMMIT, PAGE_READWRITE);
        if (!snap[SCAN_PRESSES] || !unstable || !cur)
        {
            state = 99;
            return;
        }
    }
    const int down = (GetAsyncKeyState('C') & 0x8000) != 0;
    const int pressed = down && !wasDown;
    wasDown = down;
    if (state == 0 && g_frames3D == 60)
    {
        readMem(SCAN_BEGIN, snap[0], SCAN_SIZE);
        state = 1;
        dashLog("scan: baseline taken, press C six times");
        return;
    }
    if (state != 1)
        return;
    if (pressed)
    {
        // still in mode (presses): everything that changed since its snapshot is noise
        readMem(SCAN_BEGIN, cur, SCAN_SIZE);
        for (int i = 0; i < SCAN_SIZE; ++i)
            if (cur[i] != snap[presses][i])
                unstable[i] = 1;
        ++presses;
        waitFrames = 30;
        return;
    }
    if (waitFrames && --waitFrames == 0)
    {
        readMem(SCAN_BEGIN, snap[presses], SCAN_SIZE);
        dashLogf("scan: snapshot after press %d", presses);
        if (presses == SCAN_PRESSES)
        {
            int found = 0;
            for (int i = 0; i < SCAN_SIZE && found < 300; ++i)
            {
                const unsigned char a = snap[0][i], b = snap[1][i], c = snap[2][i];
                int cyclic = !unstable[i] && a != b && b != c && a != c;
                for (int k = 3; cyclic && k <= SCAN_PRESSES; ++k)
                    cyclic = snap[k][i] == snap[k - 3][i];
                if (cyclic)
                {
                    dashLogf("scan: candidate %x: %d -> %d -> %d", SCAN_BEGIN + i, a, b, c);
                    ++found;
                }
            }
            dashLogf("scan: done, %d candidates", found);
            state = 4;
        }
    }
}

// ---------------------------------------------------------------------------
// game state (NFS2SEA.EXE)
// ---------------------------------------------------------------------------
enum
{
    SEA_VIEW_CAR = 0x4D3A90,       // view 0: pointer to the car being viewed
    SEA_VIEW_MODE = 0x4D3A98,      // view 0: int8 camera mode; 1 = bumper (in-car), 2/3 = chase
    SEA_LOOK_BACK = 0x510698,      // look-back key held
    SEA_PAUSE_MENU = 0x53ECF8,     // in-race pause menu open
    SEA_DASH_MODEL = 0x50FE2C,     // player's car model if it has a dashboard (0..11), else -1
    SEA_MIRRORED = 0x50FFFC,       // mirrored track: steering frames swapped
    SEA_NEEDLE_COLOURS = 0x4D75DC, // 6 bytes per model: needle RGB, needle edge RGB
    CAR_OVERRIDE_A = 0x17C,        // > 0: camera override (crash/reset)
    CAR_SPEED = 0x2B8,             // 16.16 m/s
    CAR_STEER = 0x2E4,             // signed, about -124..124 on keyboard
    CAR_OVERRIDE_B = 0x2E8,        // != 0: camera override
    CAR_RPM = 0x2F0,
};

typedef struct
{
    int show, dashIndex;
    int steer, rpm, speed, mirrored;
    unsigned char colours[6];
} GameState;

static int readInt(unsigned address, int fallback)
{
    int value;
    return readMem(address, &value, 4) ? value : fallback;
}

static void readGame(GameState* s)
{
    memset(s, 0, sizeof(*s));
    static int forced = -1;
    if (forced < 0)
        forced = GetEnvironmentVariableA("GLIDEDASH_FORCE", NULL, 0) != 0;
    if (g.trianglesThisFrame <= 150 && g.prevTriangles <= 150)
        return;                                  // not a race frame (menus); prev: frame start
    unsigned char mode = 0;
    const unsigned car = (unsigned)readInt(SEA_VIEW_CAR, 0);
    const int model = readInt(SEA_DASH_MODEL, -1);
    readMem(SEA_VIEW_MODE, &mode, 1);
    s->dashIndex = model >= 0 && model < 12 ? model : -1;
    if (car)
    {
        s->steer = readInt(car + CAR_STEER, 0);
        s->rpm = readInt(car + CAR_RPM, 0);
        s->speed = readInt(car + CAR_SPEED, 0);
    }
    s->mirrored = readInt(SEA_MIRRORED, 0) != 0;
    if (s->dashIndex >= 0)
        readMem(SEA_NEEDLE_COLOURS + 6 * (unsigned)s->dashIndex, s->colours, 6);
    if (forced)
    {
        // GLIDEDASH_FORCE: in every 3D view, DSH01 when the car has no dashboard
        if (s->dashIndex < 0)
            s->dashIndex = 1;
        s->show = 1;
        return;
    }
    static int cockpit = -1;
    if (cockpit < 0)
        cockpit = dashConfig("Cockpit", 1) != 0;  // glidedash.txt: Cockpit=0 -> original 3dfx view
    s->show = cockpit && car && mode == 1 && s->dashIndex >= 0
              && readInt(SEA_LOOK_BACK, 0) == 0 && readInt(SEA_PAUSE_MENU, 0) == 0
              && readInt(car + CAR_OVERRIDE_A, 0) <= 0 && readInt(car + CAR_OVERRIDE_B, 0) == 0;
}

// Wheel frame for the steering value (thresholds of the software renderer, NFS2SEN 0x463AC0).
static int wheelFrame(int steer, int mirrored)
{
    const int a = steer < 0 ? -steer : steer;
    const int level = a < 3 ? 0 : a < 10 ? 1 : a < 40 ? 2 : a < 60 ? 3 : a < 90 ? 4 : 5;
    int clockwise = steer > 0;
    if (mirrored)
        clockwise = !clockwise;
    return clockwise ? 5 + level : 5 - level;   // kWheelNames: 38cc .. 00cc (5) .. 38cw
}

static float squareRoot(float x)
{
    if (x <= 0.0f)
        return 0.0f;
    float r = x > 1.0f ? x : 1.0f;
    for (int i = 0; i < 20; ++i)
        r = 0.5f * (r + x / r);
    return r;
}

static void setVertex(GrVertex* v, float x, float y, const unsigned char* rgb)
{
    const float sx = (float)g.screenW / 640.0f, sy = (float)g.screenH / 480.0f;
    memset(v, 0, sizeof(*v));
    v->x = x * sx;
    v->y = g.originLowerLeft ? (float)g.screenH - y * sy : y * sy;
    v->r = (float)g_gammaLut[rgb[0]];
    v->g = (float)g_gammaLut[rgb[1]];
    v->b = (float)g_gammaLut[rgb[2]];
    v->a = 255.0f;
    v->oow = 1.0f;
    v->ooz = 65535.0f;
}

// Needle from the pivot towards the point interpolated between points[i] and points[i + 1]
// (value is 16.16 in point units), as long as pivot -> point 0, drawn as a quad.
static void drawNeedle(int (*geometry)[2], int points, int value, const unsigned char* rgb, float halfWidth)
{
    if (value < 0)
        value = 0;
    int i = value >> 16;
    float t = (float)(value & 0xFFFF) / 65536.0f;
    if (i >= points - 1)
    {
        i = points - 2;
        t = 1.0f;
    }
    const float cx = (float)geometry[0][0], cy = (float)geometry[0][1];
    const int* p0 = geometry[1 + i];
    const int* p1 = geometry[2 + i];
    float dx = (float)p0[0] + t * (float)(p1[0] - p0[0]) - cx;
    float dy = (float)p0[1] + t * (float)(p1[1] - p0[1]) - cy;
    const float len0x = (float)(geometry[1][0] - geometry[0][0]), len0y = (float)(geometry[1][1] - geometry[0][1]);
    const float length = squareRoot(len0x * len0x + len0y * len0y), d = squareRoot(dx * dx + dy * dy);
    if (d < 0.001f)
        return;
    dx = dx / d * length;
    dy = dy / d * length;
    const float nx = -dy / length * halfWidth, ny = dx / length * halfWidth;
    GrVertex v[4];
    setVertex(&v[0], cx + nx, cy + ny, rgb);
    setVertex(&v[1], cx + dx + nx * 0.4f, cy + dy + ny * 0.4f, rgb);
    setVertex(&v[2], cx + dx - nx * 0.4f, cy + dy - ny * 0.4f, rgb);
    setVertex(&v[3], cx - nx, cy - ny, rgb);
    grDrawTriangle(&v[0], &v[1], &v[2]);
    grDrawTriangle(&v[0], &v[2], &v[3]);
}

static int g_drawnThisFrame;

// Draws the dashboard once per frame, with the game's Glide state saved and restored.
static void drawOverlay(void)
{
    GameState s;
    if (g_drawnThisFrame)
        return;
    readGame(&s);
    if (!s.show || !prepare(s.dashIndex))
        return;
    g_drawnThisFrame = 1;

    static unsigned char state[2048];
    grGlideGetState(state);

    grClipWindow(0, 0, g.screenW, g.screenH);
    grDepthBufferMode(0);
    grDepthMask(0);
    grDepthBiasLevel(0);
    grCullMode(0);
    grFogMode(0);
    grChromakeyMode(0);
    grAlphaTestFunction(7);                      // always
    grColorCombine(3, 8, 1, 1, 0);               // texture only
    grAlphaCombine(3, 8, 1, 1, 0);
    grAlphaBlendFunction(1, 5, 4, 0);            // src alpha, 1 - src alpha
    grTexCombine(GR_TMU0, 3, 8, 3, 8, 0, 0);     // TMU0 passes TMU1 through
    grTexCombine(GR_TMU1, 1, 0, 1, 0, 0, 0);     // TMU1 = its texture
    grTexFilterMode(GR_TMU1, 1, 1);
    grTexClampMode(GR_TMU1, 1, 1);
    grTexMipMapMode(GR_TMU1, 0, 0);

    drawSprite(&g.dash);
    if (g.needles)
    {
        // needles: iterated (vertex) colour, no texture
        grColorCombine(1, 0, 0, 0, 0);           // local = iterated RGB
        grAlphaCombine(1, 0, 0, 0, 0);
        const int tach = s.rpm * 65;             // 16.16 index, one point per ~1000 rpm
        const int speedo = (int)(((long long)(s.speed < 0 ? 0 : s.speed) * 0x1EB8) >> 16);   // one point per 30 km/h
        drawNeedle(g.tach, 11, tach, s.colours + 3, 2.0f);
        drawNeedle(g.speedo, 16, speedo, s.colours + 3, 2.0f);
        drawNeedle(g.tach, 11, tach, s.colours, 1.0f);
        drawNeedle(g.speedo, 16, speedo, s.colours, 1.0f);
        grColorCombine(3, 8, 1, 1, 0);
        grAlphaCombine(3, 8, 1, 1, 0);
        drawSprite(&g.bits[0]);
        drawSprite(&g.bits[1]);
    }
    drawSprite(&g.wheels[wheelFrame(s.steer, s.mirrored)]);

    grGlideSetState(state);
}

// Race frame (GLIDEDASH_TRACE=n, seen in the bumper view at race speed):
//   clear, sky (depth off), 3D scene
//   grClipWindow(486,40,636,110) + clear: rear-view mirror scene (own sky, depth)
//   grClipWindow(0,0,640,480): HUD (clip boxes at the lower right: map), grBufferSwap
// The dashboard goes in right before that mid-frame full-screen clip, so the HUD stays on top.
static int g_hudStarted;                         // mid-frame full-screen clip seen: HUD from here on
static int g_mirrorStarted;                      // a smaller clip window seen: rear-view mirror

void dashClipWindow(int x0, int y0, int x1, int y1)
{
    const int fullScreen = x0 == 0 && y0 == 0 && x1 == g.screenW && y1 == g.screenH;
    if (!fullScreen && !g_hudStarted)
        g_mirrorStarted = 1;
    if (fullScreen && g.trianglesThisFrame > 150)
    {
        drawOverlay();
        g_hudStarted = 1;
    }
}

// ---------------------------------------------------------------------------
// scene shift
// ---------------------------------------------------------------------------
// The 3dfx bumper camera has the horizon in the middle of the screen, so the dashboard hides
// the road. The software renderer's cockpit view has it higher (about 76 px of 480). In the
// in-car view the main 3D scene (not the rear-view mirror, not the HUD) is moved up by that
// much; the band left empty at the bottom is under the dashboard.
// GLIDEDASH_SHIFT=n sets the amount in 640x480 pixels (0 = off).
// Note: the game's vertex x/y carry the usual Glide snapping bias (+3<<18), so only relative
// changes are made here.
enum { GAME_VERTEX_BYTES = 72 };                 // Glide 2 GrVertex: 9 floats + 3 TMUs x 3 floats

static int g_shiftDecided, g_shiftPixels;
static unsigned char g_shifted[3][GAME_VERTEX_BYTES];

static int shiftSetting(void)
{
    static int value = -1;
    if (value < 0)
    {
        value = envNumber("GLIDEDASH_SHIFT", dashConfig("HorizonShift", 76), 0);
        if (value == 1)
            value = 0;
    }
    return value;
}

void dashTriangle(const void** a, const void** b, const void** c)
{
    ++g.trianglesThisFrame;
    if (!g_shiftDecided)
    {
        g_shiftDecided = 1;
        GameState s;
        readGame(&s);
        g_shiftPixels = s.show ? shiftSetting() : 0;
    }
    if (!g_shiftPixels || g_mirrorStarted || g_hudStarted)
        return;
    const float dy = (float)g_shiftPixels * (float)g.screenH / 480.0f * (g.originLowerLeft ? 1.0f : -1.0f);
    const void** v[3] = { a, b, c };
    for (int i = 0; i < 3; ++i)
    {
        memcpy(g_shifted[i], *v[i], GAME_VERTEX_BYTES);
        ((float*)g_shifted[i])[1] += dy;
        *v[i] = g_shifted[i];
    }
}

void dashDraw(void)
{
    dashEvent("grBufferSwap", 0, 0, 0, 0);
    drawOverlay();                               // fallback: frame without the mid-frame clip
    static int raceLogged;
    if (!raceLogged && g.trianglesThisFrame > 1500)
    {
        raceLogged = 1;
        dashLogf("race: first frame with %d triangles (frame %d)", g.trianglesThisFrame, g_frame);
    }
    ++g_frame;
    g_frames3D = g.trianglesThisFrame > 150 ? g_frames3D + 1 : 0;
    g.prevTriangles = g.trianglesThisFrame;
    g.trianglesThisFrame = 0;
    g_drawnThisFrame = 0;
    g_shiftDecided = 0;
    g_hudStarted = 0;
    g_mirrorStarted = 0;
    if (g_frames3D)
    {
        probe();
        scanCamera();
    }
}
