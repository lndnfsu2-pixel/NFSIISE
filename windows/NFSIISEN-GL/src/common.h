// Shared declarations of DDNGL.dll (NFSIISEN DirectDraw wrapper presenting with OpenGL).
// Built without a C runtime: only kernel32 + SDL2 are imported, every helper comes from SDL.
#ifndef DDNGL_COMMON_H
#define DDNGL_COMMON_H

#include <stdint.h>
#include <SDL2/SDL.h>

#define STDCALL __attribute__((stdcall))

// --- addresses in NFSIISEN 1.4.0 NFS2SEN.EXE (see ADDRESSES.md) -----------------------
#define ADDR_POLY_ENTRY   0x0049291Cu   // textured polygon entry (orig nfs2sen 0x48E45C)
#define ADDR_SPAN_TABLE_A 0x004CC984u   // 8 span functions (orig 0x4CA740)
#define ADDR_SPAN_TABLE_B 0x004CC9A4u   // 8 span functions, shade 15/16 (orig 0x4CA760)
#define ADDR_CUR_SPAN     0x004CC980u   // current span function (orig 0x4CA73C)
#define ADDR_CLIP_XMIN    0x004CA6C8u   // orig 0x4C84DC
#define ADDR_CLIP_YMIN    0x004CA6CCu   // orig 0x4C84E0
#define ADDR_CLIP_XMAX    0x004CA6D0u   // orig 0x4C84E4
#define ADDR_CLIP_YMAX    0x004CA6D4u   // orig 0x4C84E8
#define ADDR_SHADE        0x004CA6D8u   // byte, orig 0x4C84EC
#define ADDR_DRAW_BASE    0x004CA6DCu   // draw buffer base, orig 0x4C84F0
#define ADDR_REMAP_TABLE  0x004CC73Cu   // 256 byte colour remap table, orig 0x4CA480
#define ADDR_SHADE_TABLE  0x004CC83Cu   // 256 byte destination table of the 0xFE texels (shadow / smoke)

#define MEM32(a) (*(volatile uint32_t *)(uintptr_t)(a))
#define MEM8(a)  (*(volatile uint8_t *)(uintptr_t)(a))

// --- log.c -------------------------------------------------------------------------
void logOpen(void);
void logPrintf(const char *fmt, ...);

// --- glpoly.c (game side: hook + polygon recording) ---------------------------------
typedef struct
{
    float x, y;     // game screen pixels (fractional when the vertex record was found)
    float u, v;     // texel units
    float w;        // camera depth (perspective-correct texturing), 1 for every vertex when unknown
    float ix, iy;   // the integer position given to the software rasterizer
} GeomVertex;

enum { GEOM_TRANSPARENT = 1, GEOM_SHADOW = 2, GEOM_TRANSLUCENT = 4, GEOM_PRECISE = 8 };

typedef struct
{
    uint32_t first;     // index into the vertex array
    uint16_t count;
    uint16_t texture;   // index into the texture cache
    int16_t  remapRow;  // row in the remap atlas, -1 = none
    int16_t  shadeRow;  // row of the 0xFE destination tables (shadeData), -1 = none
    uint8_t  flags;     // GEOM_*
    uint8_t  mode;
    int16_t  clipX0, clipY0, clipX1, clipY1;   // game clip rectangle (scissor), screen pixels
    // camera space plane of the polygon (from the vertex records; hasPlane = 0 when unknown): unit normal,
    // n.p = d, and its area. Used to keep coplanar decals (tail light panels...) over their base face.
    float    nx, ny, nz, d, area;
    uint8_t  hasPlane;
    uint32_t ret;       // caller of the polygon entry (diagnostics)
} GeomPoly;

typedef struct
{
    uint32_t shape;     // game address of the FSH record (key)
    uint32_t hash;
    uint16_t width, height;
    uint32_t glName;
    uint32_t lastUsed;
    uint8_t *pending;   // texels waiting for upload (malloc), or NULL
} TexEntry;

#define TEX_CAP 4096    // power of two
#define REMAP_ROWS 256
#define SHADE_ROWS 256   // distinct 0xFE destination tables per frame

typedef struct
{
    int enabled;                 // OpenGL 3D path active (hook installed, GL ready)
    int newFrame;                // set at present: the next polygon starts a new frame
    uint32_t recordedSincePresent;
    GeomVertex *vertices; uint32_t vertexCount, vertexCap;
    GeomPoly *polys;      uint32_t polyCount, polyCap;
    TexEntry textures[TEX_CAP];
    uint32_t textureCount;
    uint32_t remapHash[REMAP_ROWS];
    uint8_t  remapData[REMAP_ROWS][256];
    uint8_t  remapPending[REMAP_ROWS];
    uint32_t remapCount;
    uint32_t shadeHash[SHADE_ROWS];
    uint8_t  shadeData[SHADE_ROWS][256];
    uint32_t shadeCount;            // rows of the current frame (reset when a new frame starts)
    // statistics
    uint32_t statGlPolys, statSwPolys, statCulled;
} GeomState;

extern GeomState g_geom;
int  glpolyInstall(void);           // installs the inline hook; 0 on failure
#include "detail.h"            // detail.c: draw distance / car LOD levels (DDNGL.txt DetailLevel)
void glpolyPresented(void);         // called after a frame has been presented
uint32_t glpolyFrameSerial(void);
uint32_t glpolyMainViewBase(void);  // address of the main view buffer (0 until known)

// translucent sprites drawn over the OpenGL scene (glpoly.c), applied by glrender.c
#define OVERLAY_W 640
#define OVERLAY_H 480
extern float *g_overlay;            // OVERLAY_W x OVERLAY_H x (add r, g, b, mul), NULL until first used
extern int g_overlayY0, g_overlayY1; // rows touched this frame (empty when Y0 >= Y1)
extern const uint8_t *g_paletteRGBA;
extern uint32_t g_statOverlayPixels;
extern uint8_t *g_background;        // 640x480 indices under the 3D (stale software pixels), NULL until a 3D frame
void glpolyOverlayConsumed(void);

// --- glrender.c --------------------------------------------------------------------
int  glrInit(SDL_Window *win);      // creates the context etc.; 0 on failure
void glrPresent8(const uint8_t *frame, const uint8_t *paletteRGBA, int useGeometry);
// Scroll Lock (diagnostics): 0 normal, 1 magenta where no OpenGL polygon covers the 3D area, 2 also keep the
// car slivers, 3 also never drop the polygons the rasterizer skipped (glrender.c).
extern int g_diagState;
void glrPresent16(const uint16_t *frame);
void glrShutdown(void);
float glrDisplayAspect(void);       // picture shape: 4/3, the AspectRatio value (Hor+) or 0 (stretched)
void glrUploadPendingTextures(void);
void glrDeleteTexture(uint32_t name);

// --- glsky.c (Glide-style sky, DDNGL.txt GlideSky=1) ----------------------------------
typedef struct
{
    int installed, loaded, ready, valid, track, dome;
    uint32_t serial;          // glpolyFrameSerial() of the last snapshot
    float m[9];               // main view rotation (row vectors: out_j = sum_i v_i * m[3i+j])
    float fx, fy, cx, cy;     // projection of the software exe (fy < 0: camera y up)
    int clip[4];
    float hrz[27];            // 3TRxx.HRZ values
    float domeGain;
    uint16_t *cld;            // SKY.FSH CLD<track>, RGB565
    int cldW, cldH, cldDirty;
    uint8_t *hz[8];           // SE\TRxx0.QFS 0000-0007: 3dfx horizon strip, premultiplied RGBA
    int hzW[8], hzH[8], hzDirty, hiddenLogs;
    uint32_t hzShape[8];      // software horizon shapes (PC\TRxx0.QFS 0000-0007), blanked
} GlSky;
extern GlSky g_sky;
void glskyInstall(void);
void glpolySkyFrameStart(void);   // glpoly.c: stale sentinels restored before the sky band is drawn

#endif
