// OpenGL presentation: recorded 3D polygons at window resolution + software frame composite.
//
// Textures stay 8-bit on the GPU (GL_LUMINANCE index textures, uploaded once per FSH shape);
// the palette (256x1 RGBA) and the colour remap tables (256x256 atlas) are textures too, so
// palette changes never re-convert anything on the CPU. Bilinear filtering is done in the
// fragment shader on the palette-converted texels (4 taps, premultiplied alpha, so the
// 0xFF transparent texels do not bleed). The software frame is uploaded as an index texture
// as well; in 8-bit mode with geometry its sentinel pixels (0xFF) are transparent and show
// the OpenGL scene drawn below.
#include <windows.h>
#include <GL/gl.h>
#include <GL/glext.h>
#include "common.h"
#include "horplus.h"
#include "winmode.h"
#include "brightness.h"

#define GAME_W 640
#define GAME_H 480

// --- GL entry points (all through SDL_GL_GetProcAddress, no opengl32 import) -----------
#define GL_FUNCS(X) \
    X(PFNGLGETSTRINGPROC_, glGetString) \
    X(PFNGLVIEWPORTPROC_, glViewport) \
    X(PFNGLCLEARCOLORPROC_, glClearColor) \
    X(PFNGLCLEARPROC_, glClear) \
    X(PFNGLGENTEXTURESPROC_, glGenTextures) \
    X(PFNGLDELETETEXTURESPROC_, glDeleteTextures) \
    X(PFNGLBINDTEXTUREPROC_, glBindTexture) \
    X(PFNGLTEXIMAGE2DPROC_, glTexImage2D) \
    X(PFNGLTEXSUBIMAGE2DPROC_, glTexSubImage2D) \
    X(PFNGLTEXPARAMETERIPROC_, glTexParameteri) \
    X(PFNGLENABLEPROC_, glEnable) \
    X(PFNGLDISABLEPROC_, glDisable) \
    X(PFNGLSCISSORPROC_, glScissor) \
    X(PFNGLBLENDFUNCPROC_, glBlendFunc) \
    X(PFNGLBLENDFUNCSEPARATEPROC, glBlendFuncSeparate) \
    X(PFNGLCOLORMASKPROC_, glColorMask) \
    X(PFNGLPIXELSTOREIPROC_, glPixelStorei) \
    X(PFNGLDRAWARRAYSPROC_, glDrawArrays) \
    X(PFNGLGETERRORPROC_, glGetError) \
    X(PFNGLREADPIXELSPROC_, glReadPixels) \
    X(PFNGLACTIVETEXTUREPROC, glActiveTexture) \
    X(PFNGLCREATESHADERPROC, glCreateShader) \
    X(PFNGLSHADERSOURCEPROC, glShaderSource) \
    X(PFNGLCOMPILESHADERPROC, glCompileShader) \
    X(PFNGLGETSHADERIVPROC, glGetShaderiv) \
    X(PFNGLGETSHADERINFOLOGPROC, glGetShaderInfoLog) \
    X(PFNGLCREATEPROGRAMPROC, glCreateProgram) \
    X(PFNGLATTACHSHADERPROC, glAttachShader) \
    X(PFNGLBINDATTRIBLOCATIONPROC, glBindAttribLocation) \
    X(PFNGLLINKPROGRAMPROC, glLinkProgram) \
    X(PFNGLGETPROGRAMIVPROC, glGetProgramiv) \
    X(PFNGLGETPROGRAMINFOLOGPROC, glGetProgramInfoLog) \
    X(PFNGLUSEPROGRAMPROC, glUseProgram) \
    X(PFNGLGETUNIFORMLOCATIONPROC, glGetUniformLocation) \
    X(PFNGLUNIFORM1IPROC, glUniform1i) \
    X(PFNGLUNIFORM1FPROC, glUniform1f) \
    X(PFNGLUNIFORM2FPROC, glUniform2f) \
    X(PFNGLUNIFORM4FPROC, glUniform4f) \
    X(PFNGLENABLEVERTEXATTRIBARRAYPROC, glEnableVertexAttribArray) \
    X(PFNGLVERTEXATTRIBPOINTERPROC, glVertexAttribPointer) \
    X(PFNGLGENBUFFERSPROC, glGenBuffers) \
    X(PFNGLBINDBUFFERPROC, glBindBuffer) \
    X(PFNGLBUFFERDATAPROC, glBufferData)

typedef const GLubyte *(APIENTRY *PFNGLGETSTRINGPROC_)(GLenum);
typedef void (APIENTRY *PFNGLVIEWPORTPROC_)(GLint, GLint, GLsizei, GLsizei);
typedef void (APIENTRY *PFNGLCLEARCOLORPROC_)(GLfloat, GLfloat, GLfloat, GLfloat);
typedef void (APIENTRY *PFNGLCLEARPROC_)(GLbitfield);
typedef void (APIENTRY *PFNGLGENTEXTURESPROC_)(GLsizei, GLuint *);
typedef void (APIENTRY *PFNGLDELETETEXTURESPROC_)(GLsizei, const GLuint *);
typedef void (APIENTRY *PFNGLBINDTEXTUREPROC_)(GLenum, GLuint);
typedef void (APIENTRY *PFNGLTEXIMAGE2DPROC_)(GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void *);
typedef void (APIENTRY *PFNGLTEXSUBIMAGE2DPROC_)(GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const void *);
typedef void (APIENTRY *PFNGLTEXPARAMETERIPROC_)(GLenum, GLenum, GLint);
typedef void (APIENTRY *PFNGLENABLEPROC_)(GLenum);
typedef void (APIENTRY *PFNGLDISABLEPROC_)(GLenum);
typedef void (APIENTRY *PFNGLSCISSORPROC_)(GLint, GLint, GLsizei, GLsizei);
typedef void (APIENTRY *PFNGLBLENDFUNCPROC_)(GLenum, GLenum);
typedef void (APIENTRY *PFNGLCOLORMASKPROC_)(GLboolean, GLboolean, GLboolean, GLboolean);
typedef void (APIENTRY *PFNGLPIXELSTOREIPROC_)(GLenum, GLint);
typedef void (APIENTRY *PFNGLDRAWARRAYSPROC_)(GLenum, GLint, GLsizei);
typedef GLenum (APIENTRY *PFNGLGETERRORPROC_)(void);
typedef void (APIENTRY *PFNGLREADPIXELSPROC_)(GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void *);

#define DECL(type, name) static type p_##name;
GL_FUNCS(DECL)
#undef DECL

// --- state ------------------------------------------------------------------------
typedef struct { float x, y, w, u, v, transparent, shadow, remap, alpha, tu0, tv0, tu1, tv1; } Vtx;
typedef struct { uint32_t glName; float w, h; int additive; uint32_t first, count; int16_t cx0, cy0, cx1, cy1; } Batch;
static int s_vpX, s_vpY, s_vpW = GAME_W, s_vpH = GAME_H;   // current viewport (window pixels)
// FullScreenSize=WxH (DDNGL.txt, full screen only): the picture is drawn into an off-screen framebuffer of
// that size (fitted to the picture shape) and scaled into the window with a linear blit. 0 = window size.
static int s_fsW, s_fsH;
// TextureFilter=0 (point) | 1 (bilinear) | 2,4,8,16 (distance/anisotropic filter, samples along the longer
// footprint axis; 4 = the former default); -1 = not set (NFS2_GL_* env flags as before).
// Sharpen=0..100: CAS on the final picture (needs the off-screen framebuffer: also used without FullScreenSize).
static int s_texFilter = -1, s_afMax = 4, s_sharpen;
static GLuint s_progCas;
static GLint s_uPolyAfMax, s_uCasTexel, s_uCasSharpen;
static GLuint s_fbo, s_fboTex;
static int s_fboW, s_fboH, s_fboOn;                         // s_fboOn: this present draws into s_fbo
static int s_outX, s_outY, s_outW, s_outH;                   // where the framebuffer goes in the window
static PFNGLGENFRAMEBUFFERSPROC p_glGenFramebuffers;
static PFNGLBINDFRAMEBUFFERPROC p_glBindFramebuffer;
static PFNGLFRAMEBUFFERTEXTURE2DPROC p_glFramebufferTexture2D;
static PFNGLCHECKFRAMEBUFFERSTATUSPROC p_glCheckFramebufferStatus;
static PFNGLBLITFRAMEBUFFERPROC p_glBlitFramebuffer;

static SDL_Window *s_win;
static SDL_GLContext s_ctx;
static CRITICAL_SECTION s_presentLock;
static GLuint s_progPoly, s_progFrame8, s_progFrame16, s_progOverlay;
static GLuint s_texOverlay, s_texBackground, s_progBackground;
static int s_alphaBits;
static int s_noBase;   // NFS2_GL_NOBASE=1: no integer base pass (diagnostics)
static int s_dropCarSlivers;  // NFS2_GL_DROPSLIVERS=1: skip the thin edge-on car polygons (drawGeometry); off: walls too
static uint8_t *s_overlayBytes;
static int s_overlayPrevY0 = OVERLAY_H, s_overlayPrevY1;
static GLint s_uPolyTexSize, s_uPolyLinear, s_uFrameSentinel, s_uFrameLinear, s_uFrameEdge;
static GLuint s_texPalette, s_texRemap, s_texShade, s_texFrame8, s_texFrame16;
static GLuint s_vbo;
static Vtx *s_vtx; static uint32_t s_vtxCap;
static Batch *s_batches; static uint32_t s_batchCap;
static int s_linear3D = 1, s_linear2D = 1, s_mip3D = 1;
static uint32_t s_presentCount;

// statistics, logged every 5 s
static uint32_t s_statStart, s_statFrames, s_statFramesGeom, s_statDrawCalls;

static const char *kVS =
    "#version 120\n"
    "attribute vec3 aPos; attribute vec2 aUV; attribute vec4 aP; attribute vec4 aC;\n"
    "varying vec2 vUV; varying vec4 vP; varying vec4 vC;\n"
    "void main() {\n"
    "  vUV = aUV; vP = aP; vC = aC;\n"
    // aPos.z = camera depth of the vertex (1 when unknown): w = depth makes the texture
    // coordinates perspective-correct, the position stays x/w = the projected one
    "  gl_Position = vec4((aPos.x / 320.0 - 1.0) * aPos.z, (1.0 - aPos.y / 240.0) * aPos.z, 0.0, aPos.z);\n"
    "}\n";

// aP = (transparent, shade row or -1, remap row or -1, alpha scale). fetch() returns
// premultiplied colours. Span order of the game: texel -> remap (modes 4-6) -> 0xFF is not
// written (transparent modes) / 0xFE replaces the destination by the shade table (modes 2, 6),
// fitted to "dest * (1 - a) + rgb" per table (uShade row: rgb, a).
static const char *kFSPoly =
    "#version 120\n"
    "uniform sampler2D uTex; uniform sampler2D uPal; uniform sampler2D uRemap; uniform sampler2D uShade;\n"
    "uniform vec2 uTexSize; uniform float uLinear; uniform float uAfMax;\n"
    "varying vec2 vUV; varying vec4 vP; varying vec4 vC;\n"
    "vec4 fetch(vec2 t) {\n"
    "  t = clamp(t, vC.xy, vC.zw);\n"   // texel range of the polygon (vC = floor of min / max uv)
    "  float i = floor(texture2D(uTex, (t + 0.5) / uTexSize).r * 255.0 + 0.5);\n"
    "  if (vP.z >= 0.0) i = floor(texture2D(uRemap, vec2((i + 0.5) / 256.0, (vP.z + 0.5) / 256.0)).r * 255.0 + 0.5);\n"
    "  if (vP.y >= 0.0 && i == 254.0) return texture2D(uShade, vec2((vP.y + 0.5) / 256.0, 0.5));\n"
    "  if ((vP.x > 0.5 || vP.y >= 0.0) && i == 255.0) return vec4(0.0);\n"
    "  return vec4(texture2D(uPal, vec2((i + 0.5) / 256.0, 0.5)).rgb, 1.0);\n"
    "}\n"
    // uLinear: 0 nearest, 1 bilinear, 2 bilinear + minification filter. The textures are
    // palette indices (no hardware mipmaps: an average of indices is not a colour), so
    // when one pixel covers more than one texel the pixel footprint (screen derivatives
    // of the texel coordinates) is box filtered with up to 4x4 point samples of the
    // palette-converted colours: same effect as a mipmap (no shimmer on distant textures).
    "vec4 bilinear(vec2 uv) {\n"
    "  vec2 p = uv - 0.5; vec2 b = floor(p); vec2 f = p - b;\n"
    "  vec4 c00 = fetch(b), c10 = fetch(b + vec2(1.0, 0.0)), c01 = fetch(b + vec2(0.0, 1.0)), c11 = fetch(b + vec2(1.0, 1.0));\n"
    "  return mix(mix(c00, c10, f.x), mix(c01, c11, f.x), f.y);\n"
    "}\n"
    "void main() {\n"
    "  vec4 c;\n"
    "  if (uLinear > 1.5) {\n"
    "    vec2 dx = dFdx(vUV), dy = dFdy(vUV);\n"
    // samples along each screen axis: up to uAfMax (TextureFilter 2..16) along the longer footprint axis
    // (anisotropic: the road seen at a grazing angle), up to 4 along the shorter one
    "    vec2 len = vec2(length(dx), length(dy));\n"
    "    vec2 cap = len.x >= len.y ? vec2(uAfMax, min(uAfMax, 4.0)) : vec2(min(uAfMax, 4.0), uAfMax);\n"
    "    vec2 nf = clamp(ceil(len - 0.25), vec2(1.0), cap);\n"
    "    if (nf.x * nf.y < 1.5) {\n"
    "      c = bilinear(vUV);\n"
    "    } else {\n"
    "      c = vec4(0.0);\n"
    "      for (int j = 0; j < 16; ++j) {\n"
    "        if (float(j) >= nf.y) break;\n"
    "        for (int i = 0; i < 16; ++i) {\n"
    "          if (float(i) >= nf.x) break;\n"
    "          vec2 o = (vec2(float(i), float(j)) + 0.5) / nf - 0.5;\n"
    "          c += fetch(floor(vUV + dx * o.x + dy * o.y));\n"
    "        }\n"
    "      }\n"
    "      c /= nf.x * nf.y;\n"
    "    }\n"
    "  } else if (uLinear > 0.5) {\n"
    "    c = bilinear(vUV);\n"
    "  } else {\n"
    "    c = fetch(floor(vUV));\n"
    "  }\n"
    "  if (c.a < 0.02) discard;\n"
    "  gl_FragColor = c * vP.w;\n"
    "}\n";

static const char *kFSFrame8 =
    "#version 120\n"
    "uniform sampler2D uFrame; uniform sampler2D uPal; uniform float uSentinel; uniform float uLinear; uniform float uEdge;\n"
    "varying vec2 vUV; varying vec4 vP;\n"
    "vec4 fetch(vec2 t) {\n"
    "  t = clamp(t, vec2(0.0), vec2(639.0, 479.0));\n"
    "  float i = floor(texture2D(uFrame, (t + 0.5) / vec2(640.0, 480.0)).r * 255.0 + 0.5);\n"
    "  if (uSentinel > 0.5 && i == 255.0) return vec4(0.0);\n"
    "  return vec4(texture2D(uPal, vec2((i + 0.5) / 256.0, 0.5)).rgb, 1.0);\n"
    "}\n"
    "void main() {\n"
    "  vec4 c;\n"
    "  if (uLinear > 0.5) {\n"
    "    vec2 p = vUV - 0.5; vec2 b = floor(p); vec2 f = p - b;\n"
    "    vec4 c00 = fetch(b), c10 = fetch(b + vec2(1.0, 0.0)), c01 = fetch(b + vec2(0.0, 1.0)), c11 = fetch(b + vec2(1.0, 1.0));\n"
    "    c00.rgb *= c00.a; c10.rgb *= c10.a; c01.rgb *= c01.a; c11.rgb *= c11.a;\n"
    "    c = mix(mix(c00, c10, f.x), mix(c01, c11, f.x), f.y);\n"
    "  } else {\n"
    "    c = fetch(floor(vUV)); c.rgb *= c.a;\n"
    "  }\n"
    "  if (uEdge > 0.5) {\n"   // NFS2_GL_MASKEDGE=1: outline of the sentinel mask (diagnostics)
    "    vec2 q = floor(vUV); float s = fetch(q).a, n = fetch(q + vec2(1.0, 0.0)).a + fetch(q - vec2(1.0, 0.0)).a + fetch(q + vec2(0.0, 1.0)).a + fetch(q - vec2(0.0, 1.0)).a;\n"
    "    if (uEdge > 1.5) c = vec4(0.0);\n"   // 2: OpenGL only (software frame hidden)
    "    if (s < 0.5 && n > 0.5) c = vec4(0.0, 1.0, 0.0, 1.0);\n"
    "  }\n"
    "  gl_FragColor = c;\n"
    "}\n";

// translucent sprites over the 3D (glpoly.c g_overlay): rgb = added colour, a = factor of the destination
static const char *kFSOverlay =
    "#version 120\n"
    "uniform sampler2D uFrame;\n"
    "varying vec2 vUV; varying vec4 vP;\n"
    "void main() { gl_FragColor = texture2D(uFrame, vUV / vec2(640.0, 480.0)); }\n";

// background under the 3D, only on sentinel pixels (blended with 1 - destination alpha)
static const char *kFSBackground =
    "#version 120\n"
    "uniform sampler2D uFrame; uniform sampler2D uPal; uniform sampler2D uBack;\n"
    "varying vec2 vUV; varying vec4 vP;\n"
    "void main() {\n"
    "  vec2 t = (clamp(floor(vUV), vec2(0.0), vec2(639.0, 479.0)) + 0.5) / vec2(640.0, 480.0);\n"
    "  if (floor(texture2D(uFrame, t).r * 255.0 + 0.5) != 255.0) discard;\n"
    "  float b = floor(texture2D(uBack, t).r * 255.0 + 0.5);\n"
    "  gl_FragColor = vec4(texture2D(uPal, vec2((b + 0.5) / 256.0, 0.5)).rgb, 1.0);\n"
    "}\n";

static const char *kFSFrame16 =
    "#version 120\n"
    "uniform sampler2D uFrame;\n"
    "varying vec2 vUV; varying vec4 vP;\n"
    "void main() { gl_FragColor = vec4(texture2D(uFrame, vUV / vec2(640.0, 480.0)).rgb, 1.0); }\n";
// Sharpen: Contrast Adaptive Sharpening (AMD FidelityFX CAS, MIT) from the off-screen framebuffer into the
// window (the framebuffer texture is bottom-up). The 3x3 neighbourhood decides how much of the 4 direct
// neighbours is subtracted: low-contrast detail is sharpened, strong edges do not ring.
static const char *kFSCas =
    "#version 120\n"
    "uniform sampler2D uFrame; uniform vec2 uTexel; uniform float uSharpen;\n"
    "varying vec2 vUV; varying vec4 vP;\n"
    "void main() {\n"
    "  vec2 uv = vec2(vUV.x / 640.0, 1.0 - vUV.y / 480.0);\n"
    "  vec3 a = texture2D(uFrame, uv + vec2(-uTexel.x, uTexel.y)).rgb;\n"
    "  vec3 b = texture2D(uFrame, uv + vec2(0.0, uTexel.y)).rgb;\n"
    "  vec3 c = texture2D(uFrame, uv + vec2(uTexel.x, uTexel.y)).rgb;\n"
    "  vec3 d = texture2D(uFrame, uv + vec2(-uTexel.x, 0.0)).rgb;\n"
    "  vec3 e = texture2D(uFrame, uv).rgb;\n"
    "  vec3 f = texture2D(uFrame, uv + vec2(uTexel.x, 0.0)).rgb;\n"
    "  vec3 g = texture2D(uFrame, uv + vec2(-uTexel.x, -uTexel.y)).rgb;\n"
    "  vec3 h = texture2D(uFrame, uv + vec2(0.0, -uTexel.y)).rgb;\n"
    "  vec3 i = texture2D(uFrame, uv + vec2(uTexel.x, -uTexel.y)).rgb;\n"
    "  vec3 mn = min(min(min(d, e), min(f, b)), h);\n"
    "  mn += min(mn, min(min(a, c), min(g, i)));\n"
    "  vec3 mx = max(max(max(d, e), max(f, b)), h);\n"
    "  mx += max(mx, max(max(a, c), max(g, i)));\n"
    "  vec3 amp = sqrt(clamp(min(mn, 2.0 - mx) / max(mx, vec3(1.0 / 1024.0)), 0.0, 1.0));\n"
    "  vec3 w = amp * (-1.0 / mix(8.0, 5.0, uSharpen));\n"
    "  gl_FragColor = vec4(clamp(((b + d + f + h) * w + e) / (1.0 + 4.0 * w), 0.0, 1.0), 1.0);\n"
    "}\n";

static GLuint compile(GLenum type, const char *src)
{
    GLuint s = p_glCreateShader(type);
    p_glShaderSource(s, 1, &src, NULL);
    p_glCompileShader(s);
    GLint ok = 0;
    p_glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok)
    {
        char log[1024];
        p_glGetShaderInfoLog(s, sizeof(log), NULL, log);
        logPrintf("gl: shader compile error: %s", log);
        return 0;
    }
    return s;
}

static GLuint programVS(const char *vs, const char *fs)
{
    GLuint v = compile(GL_VERTEX_SHADER, vs), f = compile(GL_FRAGMENT_SHADER, fs);
    if (!v || !f)
        return 0;
    GLuint p = p_glCreateProgram();
    p_glAttachShader(p, v);
    p_glAttachShader(p, f);
    p_glBindAttribLocation(p, 0, "aPos");
    p_glBindAttribLocation(p, 1, "aUV");
    p_glBindAttribLocation(p, 2, "aP");
    p_glBindAttribLocation(p, 3, "aC");
    p_glLinkProgram(p);
    GLint ok = 0;
    p_glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok)
    {
        char log[1024];
        p_glGetProgramInfoLog(p, sizeof(log), NULL, log);
        logPrintf("gl: program link error: %s", log);
        return 0;
    }
    p_glUseProgram(p);
    GLint loc;
    if ((loc = p_glGetUniformLocation(p, "uTex")) >= 0) p_glUniform1i(loc, 0);
    if ((loc = p_glGetUniformLocation(p, "uFrame")) >= 0) p_glUniform1i(loc, 0);
    if ((loc = p_glGetUniformLocation(p, "uPal")) >= 0) p_glUniform1i(loc, 1);
    if ((loc = p_glGetUniformLocation(p, "uRemap")) >= 0) p_glUniform1i(loc, 2);
    if ((loc = p_glGetUniformLocation(p, "uShade")) >= 0) p_glUniform1i(loc, 3);
    if ((loc = p_glGetUniformLocation(p, "uBack")) >= 0) p_glUniform1i(loc, 4);
    return p;
}

static GLuint program(const char *fs) { return programVS(kVS, fs); }

// Glide sky (glsky.c): aPos = camera space (x, y up, z) projected like the game
// (sx = fx*x/z + cx, sy = fy*y/z + cy) with w = z, or game pixels when uFlat = 1; aP = colour.
static const char *kVSSky =
    "#version 120\n"
    "attribute vec3 aPos; attribute vec2 aUV; attribute vec4 aP; attribute vec4 aC;\n"
    "uniform vec4 uProj; uniform float uFlat;\n"
    "varying vec2 vUV; varying vec4 vC;\n"
    "void main() {\n"
    "  vUV = aUV; vC = aP;\n"
    "  if (uFlat > 0.5) gl_Position = vec4(aPos.x / 320.0 - 1.0, 1.0 - aPos.y / 240.0, 0.0, 1.0);\n"
    "  else gl_Position = vec4((uProj.x * aPos.x + uProj.z * aPos.z) / 320.0 - aPos.z,\n"
    "                          aPos.z - (uProj.y * aPos.y + uProj.w * aPos.z) / 240.0, 0.0, aPos.z);\n"
    "}\n";
static const char *kFSSky =
    "#version 120\n"
    "uniform sampler2D uTex; uniform float uTextured;\n"
    "varying vec2 vUV; varying vec4 vC;\n"
    "void main() {\n"
    "  if (uTextured > 1.5) gl_FragColor = texture2D(uTex, vUV) * vec4(vC.rgb, 1.0);\n"   // premultiplied, cut-out
    "  else if (uTextured > 0.5) gl_FragColor = vec4(texture2D(uTex, vUV).rgb * vC.rgb, 1.0);\n"
    "  else gl_FragColor = vec4(vC.rgb, 1.0);\n"
    "}\n";
static GLuint s_progSky, s_texCloud, s_texHz[8];
static GLint s_uSkyProj, s_uSkyFlat, s_uSkyTextured;

static GLuint makeTexture(GLint filter, GLint wrap)
{
    GLuint t;
    p_glGenTextures(1, &t);
    p_glBindTexture(GL_TEXTURE_2D, t);
    p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
    p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
    p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap);
    p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrap);
    return t;
}

static int envFlag(const char *name, int def)
{
    const char *v = SDL_getenv(name);
    return v ? (v[0] != '0') : def;
}

// Shape of the presented picture (0 = stretched to the whole window), from DDNGL.txt in the game folder:
//   "AspectRatio=16:9" (21:9, 16:10, 1.78, ...): Hor+ widescreen, the projection of the exe is patched
//   (horplus.c) and the picture is shown with that shape (black bars when the window differs);
//   no AspectRatio line or "4:3": original projection, "KeepAspectRatio=1" (default) 4:3 with black
//   bars, 0 stretched. NFS2_GL_ASPECT=0|1 overrides KeepAspectRatio.
// First called from SetCooperativeLevel (before any race), which also installs the patch.
float glrDisplayAspect(void)
{
    static int done;
    static float shape;
    if (done)
        return shape;
    done = 1;
    int aspect = 1;
    float wide = 0.0f;
    size_t size = 0;
    char *text = SDL_LoadFile("DDNGL.txt", &size);
    if (text)
    {
        // first "KeepAspectRatio=" at the start of a line (lines starting with '#' are comments)
        for (const char *p = text; (p = SDL_strstr(p, "KeepAspectRatio=")) != NULL; p += 16)
            if (p == text || p[-1] == '\n')
            {
                aspect = p[16] != '0';
                break;
            }
        wide = horplusParseAspect(text);
        winmodeParse(text);   // Windowed= / WindowSize= (winmode.c)
        for (const char *p = text; (p = SDL_strstr(p, "FullScreenSize=")) != NULL; p += 15)
            if (p == text || p[-1] == '\n')
            {
                const char *v = p + 15;
                int w = 0, h = 0;
                while (*v >= '0' && *v <= '9' && w < 100000) w = w * 10 + (*v++ - '0');
                if (*v == 'x' || *v == 'X')
                    for (++v; *v >= '0' && *v <= '9' && h < 100000; ++v) h = h * 10 + (*v - '0');
                if (w >= 320 && h >= 240 && w <= 16384 && h <= 16384 && !winmodeActive())
                {
                    s_fsW = w; s_fsH = h;
                    logPrintf("FullScreenSize: %dx%d", w, h);
                }
                break;
            }
        for (const char *p = text; (p = SDL_strstr(p, "TextureFilter=")) != NULL; p += 14)
            if (p == text || p[-1] == '\n')
            {
                const int v = SDL_atoi(p + 14);
                if (v == 0 || v == 1 || v == 2 || v == 4 || v == 8 || v == 16)
                    s_texFilter = v;
                break;
            }
        for (const char *p = text; (p = SDL_strstr(p, "Sharpen=")) != NULL; p += 8)
            if (p == text || p[-1] == '\n')
            {
                s_sharpen = SDL_clamp(SDL_atoi(p + 8), 0, 100);
                break;
            }
        SDL_free(text);
    }
    aspect = envFlag("NFS2_GL_ASPECT", aspect);
    if (wide > 0.0f && horplusInstall(wide, logPrintf))
    {
        shape = wide;
        logPrintf("aspect: AspectRatio %d/1000 (Hor+)", (int)(wide * 1000.0f + 0.5f));
    }
    else
    {
        shape = aspect ? 4.0f / 3.0f : 0.0f;
        logPrintf("aspect: %s%s", aspect ? "4:3 (black bars)" : "stretched", wide > 0.0f ? " (AspectRatio NOT applied)" : "");
    }
    return shape;
}

int glrInit(SDL_Window *win)
{
    s_win = win;
    InitializeCriticalSection(&s_presentLock);
    s_ctx = SDL_GL_CreateContext(win);
    if (!s_ctx)
    {
        logPrintf("gl: SDL_GL_CreateContext failed: %s", SDL_GetError());
        return 0;
    }
    SDL_GL_MakeCurrent(win, s_ctx);
#define LOAD(type, name) \
    p_##name = (type)SDL_GL_GetProcAddress(#name); \
    if (!p_##name) { logPrintf("gl: missing %s", #name); return 0; }
    GL_FUNCS(LOAD)
#undef LOAD
    logPrintf("GL_VENDOR   = %s", (const char *)p_glGetString(GL_VENDOR));
    logPrintf("GL_RENDERER = %s", (const char *)p_glGetString(GL_RENDERER));
    logPrintf("GL_VERSION  = %s", (const char *)p_glGetString(GL_VERSION));
    logPrintf("GLSL        = %s", (const char *)p_glGetString(GL_SHADING_LANGUAGE_VERSION));
    HMODULE nv = GetModuleHandleA("nvoglv32.dll");
    char path[MAX_PATH] = "";
    if (nv)
        GetModuleFileNameA(nv, path, sizeof(path));
    logPrintf("nvoglv32.dll loaded: %s %s", nv ? "yes" : "no", path);

    const int vsync = envFlag("NFS2_VSYNC", 1);
    if (SDL_GL_SetSwapInterval(vsync) != 0)
        logPrintf("gl: SDL_GL_SetSwapInterval(%d) failed: %s", vsync, SDL_GetError());
    logPrintf("gl: vsync %s", vsync ? "on" : "off");
    glrDisplayAspect();   // DDNGL.txt already read (TextureFilter / Sharpen)
    s_linear3D = !envFlag("NFS2_GL_NEAREST", s_texFilter == 0);
    s_linear2D = !envFlag("NFS2_GL_NEAREST2D", 0) && s_linear3D;
    s_mip3D = envFlag("NFS2_GL_MIP", s_texFilter != 1);
    s_afMax = s_texFilter >= 2 ? s_texFilter : 4;
    logPrintf("gl: TextureFilter %d (anisotropic samples %d), Sharpen %d", s_texFilter, s_afMax, s_sharpen);

    s_progPoly = program(kFSPoly);
    s_progFrame8 = program(kFSFrame8);
    s_progFrame16 = program(kFSFrame16);
    s_progOverlay = program(kFSOverlay);
    s_progBackground = program(kFSBackground);
    s_progSky = programVS(kVSSky, kFSSky);
    s_uSkyProj = p_glGetUniformLocation(s_progSky, "uProj");
    s_uSkyFlat = p_glGetUniformLocation(s_progSky, "uFlat");
    s_uSkyTextured = p_glGetUniformLocation(s_progSky, "uTextured");
    s_noBase = envFlag("NFS2_GL_NOBASE", 0);
    s_dropCarSlivers = envFlag("NFS2_GL_DROPSLIVERS", 0);
    // optional (FullScreenSize): without them the picture is drawn at window size
    p_glGenFramebuffers = (PFNGLGENFRAMEBUFFERSPROC)SDL_GL_GetProcAddress("glGenFramebuffers");
    p_glBindFramebuffer = (PFNGLBINDFRAMEBUFFERPROC)SDL_GL_GetProcAddress("glBindFramebuffer");
    p_glFramebufferTexture2D = (PFNGLFRAMEBUFFERTEXTURE2DPROC)SDL_GL_GetProcAddress("glFramebufferTexture2D");
    p_glCheckFramebufferStatus = (PFNGLCHECKFRAMEBUFFERSTATUSPROC)SDL_GL_GetProcAddress("glCheckFramebufferStatus");
    p_glBlitFramebuffer = (PFNGLBLITFRAMEBUFFERPROC)SDL_GL_GetProcAddress("glBlitFramebuffer");
    SDL_GL_GetAttribute(SDL_GL_ALPHA_SIZE, &s_alphaBits);
    logPrintf("gl: framebuffer alpha bits %d (background under the 3D %s)", s_alphaBits, s_alphaBits > 0 ? "on" : "off");
    if (!s_progPoly || !s_progFrame8 || !s_progFrame16)
        return 0;
    s_uPolyTexSize = p_glGetUniformLocation(s_progPoly, "uTexSize");
    s_uPolyLinear = p_glGetUniformLocation(s_progPoly, "uLinear");
    s_uPolyAfMax = p_glGetUniformLocation(s_progPoly, "uAfMax");
    if (s_sharpen > 0)
    {
        s_progCas = program(kFSCas);
        s_uCasTexel = p_glGetUniformLocation(s_progCas, "uTexel");
        s_uCasSharpen = p_glGetUniformLocation(s_progCas, "uSharpen");
    }
    s_uFrameSentinel = p_glGetUniformLocation(s_progFrame8, "uSentinel");
    s_uFrameLinear = p_glGetUniformLocation(s_progFrame8, "uLinear");
    s_uFrameEdge = p_glGetUniformLocation(s_progFrame8, "uEdge");

    p_glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    s_texPalette = makeTexture(GL_NEAREST, GL_CLAMP_TO_EDGE);
    p_glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 256, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    s_texRemap = makeTexture(GL_NEAREST, GL_CLAMP_TO_EDGE);
    p_glTexImage2D(GL_TEXTURE_2D, 0, GL_LUMINANCE8, 256, REMAP_ROWS, 0, GL_LUMINANCE, GL_UNSIGNED_BYTE, NULL);
    s_texShade = makeTexture(GL_NEAREST, GL_CLAMP_TO_EDGE);
    p_glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, SHADE_ROWS, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    s_texFrame8 = makeTexture(GL_NEAREST, GL_CLAMP_TO_EDGE);
    p_glTexImage2D(GL_TEXTURE_2D, 0, GL_LUMINANCE8, GAME_W, GAME_H, 0, GL_LUMINANCE, GL_UNSIGNED_BYTE, NULL);
    s_texFrame16 = makeTexture(GL_LINEAR, GL_CLAMP_TO_EDGE);
    p_glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, GAME_W, GAME_H, 0, GL_RGB, GL_UNSIGNED_SHORT_5_6_5, NULL);
    s_texBackground = makeTexture(GL_NEAREST, GL_CLAMP_TO_EDGE);
    p_glTexImage2D(GL_TEXTURE_2D, 0, GL_LUMINANCE8, GAME_W, GAME_H, 0, GL_LUMINANCE, GL_UNSIGNED_BYTE, NULL);
    s_texOverlay = makeTexture(GL_LINEAR, GL_CLAMP_TO_EDGE);
    s_overlayBytes = SDL_malloc(OVERLAY_W * OVERLAY_H * 4);
    if (s_overlayBytes)
        for (int i = 0; i < OVERLAY_W * OVERLAY_H; ++i)
        {
            s_overlayBytes[4 * i] = s_overlayBytes[4 * i + 1] = s_overlayBytes[4 * i + 2] = 0;
            s_overlayBytes[4 * i + 3] = 255;
        }
    p_glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, OVERLAY_W, OVERLAY_H, 0, GL_RGBA, GL_UNSIGNED_BYTE, s_overlayBytes);
    p_glGenBuffers(1, &s_vbo);
    p_glBindBuffer(GL_ARRAY_BUFFER, s_vbo);
    p_glEnableVertexAttribArray(0);
    p_glEnableVertexAttribArray(1);
    p_glEnableVertexAttribArray(2);
    p_glEnableVertexAttribArray(3);
    GLenum err = p_glGetError();
    logPrintf("gl: init done (glGetError=0x%x, linear3D=%d linear2D=%d mip3D=%d)", err, s_linear3D, s_linear2D, s_mip3D);
    SDL_GL_MakeCurrent(win, NULL);
    return 1;
}

void glrDeleteTexture(uint32_t name)
{
    GLuint n = name;
    if (n)
        p_glDeleteTextures(1, &n);
}

// Uploads the textures recorded since the last present.
void glrUploadPendingTextures(void)
{
    GeomState *g = &g_geom;
    for (uint32_t i = 0; i < TEX_CAP; ++i)
    {
        TexEntry *t = &g->textures[i];
        if (!t->pending)
            continue;
        if (!t->glName)
            t->glName = makeTexture(GL_NEAREST, GL_REPEAT);
        else
            p_glBindTexture(GL_TEXTURE_2D, t->glName);
        p_glTexImage2D(GL_TEXTURE_2D, 0, GL_LUMINANCE8, t->width, t->height, 0, GL_LUMINANCE, GL_UNSIGNED_BYTE, t->pending);
        SDL_free(t->pending);
        t->pending = NULL;
    }
    for (uint32_t r = 0; r < g->remapCount; ++r)
    {
        if (!g->remapPending[r])
            continue;
        p_glBindTexture(GL_TEXTURE_2D, s_texRemap);
        p_glTexSubImage2D(GL_TEXTURE_2D, 0, 0, (GLint)r, 256, 1, GL_LUMINANCE, GL_UNSIGNED_BYTE, g->remapData[r]);
        g->remapPending[r] = 0;
    }
}

// Removes textures not used for a while (track changes, menus) and rebuilds the table.
static void cleanupTextures(uint32_t serial, int force)
{
    GeomState *g = &g_geom;
    static TexEntry keep[TEX_CAP];
    uint32_t kept = 0;
    for (uint32_t i = 0; i < TEX_CAP; ++i)
    {
        TexEntry *t = &g->textures[i];
        if (!t->shape)
            continue;
        if (!force && serial - t->lastUsed < 600)
            keep[kept++] = *t;
        else
        {
            glrDeleteTexture(t->glName);
            SDL_free(t->pending);
        }
    }
    memset(g->textures, 0, sizeof(g->textures));
    g->textureCount = 0;
    for (uint32_t k = 0; k < kept; ++k)
    {
        uint32_t slot = (keep[k].shape >> 4) & (TEX_CAP - 1);
        while (g->textures[slot].shape)
            slot = (slot + 1) & (TEX_CAP - 1);
        g->textures[slot] = keep[k];
        ++g->textureCount;
    }
    if (force || g->remapCount >= REMAP_ROWS)
        g->remapCount = 0;
}

static int growVtx(uint32_t need)
{
    if (need <= s_vtxCap)
        return 1;
    uint32_t n = s_vtxCap ? s_vtxCap : 16384;
    while (n < need) n *= 2;
    Vtx *p = SDL_realloc(s_vtx, n * sizeof(Vtx));
    if (!p) return 0;
    s_vtx = p; s_vtxCap = n;
    return 1;
}

static int growBatch(uint32_t need)
{
    if (need <= s_batchCap)
        return 1;
    uint32_t n = s_batchCap ? s_batchCap : 1024;
    while (n < need) n *= 2;
    Batch *p = SDL_realloc(s_batches, n * sizeof(Batch));
    if (!p) return 0;
    s_batches = p; s_batchCap = n;
    return 1;
}

static void setAttribs(void)
{
    p_glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vtx), (const void *)0);
    p_glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(Vtx), (const void *)12);
    p_glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(Vtx), (const void *)20);
    p_glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, sizeof(Vtx), (const void *)36);
}

static void drawFrameQuad(GLuint prog);

// NFS2_GL_BLACKDET=1 (diagnostics): reads 3 rows of the finished picture before the swap and logs the
// presenter's state when a picture comes out almost all black right after a normal one.
static int s_dbgGeometry, s_dbgSentinelPct;
static uint32_t s_dbgPolys, s_dbgRecorded;
static void blackDetect(void)
{
    static int on = -1, prevDark = 0, logged;
    if (on < 0)
        on = SDL_getenv("NFS2_GL_BLACKDET") != NULL;
    if (!on || logged >= 200 || s_outW <= 0 || s_outH <= 0)
        return;
    static uint8_t row[3][4 * 4096];
    const int w = s_outW > 4096 ? 4096 : s_outW;
    int dark = 0, total = 0;
    for (int r = 0; r < 3; ++r)
    {
        p_glReadPixels(s_outX, s_outY + s_outH * (r + 1) * 22 / 100, w, 1, GL_RGBA, GL_UNSIGNED_BYTE, row[r]);
        for (int x = 0; x < w; x += 4, ++total)
            if (row[r][4 * x] + row[r][4 * x + 1] + row[r][4 * x + 2] < 24)
                ++dark;
    }
    const int pct = total ? dark * 100 / total : 0;
    if (pct >= 90 && prevDark < 60)
    {
        ++logged;
        logPrintf("blackdet: present %u dark %d%% (prev %d%%) geometry %d polys %u recorded %u sentinel %d%%",
                  s_presentCount, pct, prevDark, s_dbgGeometry, s_dbgPolys, s_dbgRecorded, s_dbgSentinelPct);
    }
    prevDark = pct;
}

static void endPresent(void)
{
    // the destination alpha held the OpenGL coverage: make the picture opaque again
    p_glDisable(GL_SCISSOR_TEST);
    p_glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_TRUE);
    p_glClearColor(0.f, 0.f, 0.f, 1.f);
    p_glClear(GL_COLOR_BUFFER_BIT);
    p_glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    if (s_fboOn)
    {
        // FullScreenSize: scale the off-screen picture into the window (its black bars were cleared)
        if (s_progCas)
        {
            // Sharpen: CAS pass from the framebuffer texture into the picture rectangle
            p_glBindFramebuffer(GL_FRAMEBUFFER, 0);
            p_glViewport(s_outX, s_outY, s_outW, s_outH);
            p_glDisable(GL_BLEND);
            p_glActiveTexture(GL_TEXTURE0);
            p_glBindTexture(GL_TEXTURE_2D, s_fboTex);
            p_glUseProgram(s_progCas);
            p_glUniform2f(s_uCasTexel, 1.f / (float)s_fboW, 1.f / (float)s_fboH);
            p_glUniform1f(s_uCasSharpen, (float)s_sharpen / 100.f);
            drawFrameQuad(s_progCas);
            p_glBindTexture(GL_TEXTURE_2D, 0);
        }
        else
        {
            p_glBindFramebuffer(GL_READ_FRAMEBUFFER, s_fbo);
            p_glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
            p_glBlitFramebuffer(0, 0, s_fboW, s_fboH, s_outX, s_outY, s_outX + s_outW, s_outY + s_outH,
                                GL_COLOR_BUFFER_BIT, GL_LINEAR);
            p_glBindFramebuffer(GL_FRAMEBUFFER, 0);
        }
        s_fboOn = 0;
    }
    blackDetect();
    SDL_GL_SwapWindow(s_win);
    SDL_GL_MakeCurrent(s_win, NULL);
    LeaveCriticalSection(&s_presentLock);
    // The thread presenting with OpenGL came back with a dynamic priority of 21 (base 8);
    // the game busy-waits for its other threads and, pinned to one core, starved them
    // (loading never finished). Re-setting the priority drops the boost.
    HANDLE self = GetCurrentThread();
    SetThreadPriority(self, GetThreadPriority(self));
}

// FullScreenSize: (re)creates the off-screen framebuffer: the picture shape of the window (vw x vh)
// fitted into s_fsW x s_fsH. Returns 0 (draw straight into the window) when framebuffers are missing.
static int useFullScreenFbo(int vw, int vh)
{
    static int failed;
    if (failed || !p_glGenFramebuffers || !p_glBindFramebuffer || !p_glFramebufferTexture2D || !p_glBlitFramebuffer || vw <= 0 || vh <= 0)
        return 0;
    int fx, fy, fw = vw, fh = vh;   // Sharpen alone: same size as the picture in the window
    if (s_fsW > 0)
        horplusFit(s_fsW, s_fsH, (float)vw / (float)vh, &fx, &fy, &fw, &fh);
    if (s_fbo && fw == s_fboW && fh == s_fboH)
        return 1;
    if (!s_fboTex)
        s_fboTex = makeTexture(GL_LINEAR, GL_CLAMP_TO_EDGE);
    p_glBindTexture(GL_TEXTURE_2D, s_fboTex);
    p_glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, fw, fh, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    p_glBindTexture(GL_TEXTURE_2D, 0);
    if (!s_fbo)
        p_glGenFramebuffers(1, &s_fbo);
    p_glBindFramebuffer(GL_FRAMEBUFFER, s_fbo);
    p_glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, s_fboTex, 0);
    const GLenum status = p_glCheckFramebufferStatus ? p_glCheckFramebufferStatus(GL_FRAMEBUFFER) : GL_FRAMEBUFFER_COMPLETE;
    p_glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (status != GL_FRAMEBUFFER_COMPLETE)
    {
        logPrintf("FullScreenSize: framebuffer %dx%d incomplete (0x%x), drawing at window size", fw, fh, (unsigned)status);
        failed = 1;
        return 0;
    }
    s_fboW = fw; s_fboH = fh;
    logPrintf("FullScreenSize: picture %dx%d scaled to %dx%d", fw, fh, vw, vh);
    return 1;
}

static void setViewport(void)
{
    // The game presents from more than one thread (e.g. the first frames come from the
    // main thread, the rest from its game thread): the context is made current for every
    // present and released afterwards (endPresent), under a lock.
    static DWORD lastThread;
    static int threadLogs;
    EnterCriticalSection(&s_presentLock);
    if (GetCurrentThreadId() != lastThread && ++threadLogs <= 8)
    {
        logPrintf("gl: presenting from thread %u", (unsigned)GetCurrentThreadId());
    }
    lastThread = GetCurrentThreadId();
    if (SDL_GL_MakeCurrent(s_win, s_ctx) != 0)
        logPrintf("gl: SDL_GL_MakeCurrent failed: %s", SDL_GetError());
    int w = 0, h = 0;
    SDL_GL_GetDrawableSize(s_win, &w, &h);
    if (w <= 0 || h <= 0) { w = GAME_W; h = GAME_H; }
    p_glViewport(0, 0, w, h);
    static int clearGreen = -1;   // NFS2_GL_CLEARGREEN=1: diagnostics of gaps between the 3D polygons
    if (clearGreen < 0)
        clearGreen = SDL_getenv("NFS2_GL_CLEARGREEN") != NULL;
    p_glClearColor(0.f, clearGreen ? 1.f : 0.f, 0.f, 0.f);   // alpha 0 = no OpenGL coverage yet
    p_glClear(GL_COLOR_BUFFER_BIT);
    // 4:3, AspectRatio or stretched picture (glrDisplayAspect); the mouse is remapped to it in
    // ddraw_gl.c. The 3D polygons and the software frame both use this viewport, so they stay aligned.
    int vw, vh, vx, vy;
    horplusFit(w, h, glrDisplayAspect(), &vx, &vy, &vw, &vh);
    if ((s_fsW > 0 || s_progCas) && useFullScreenFbo(vw, vh))
    {
        // FullScreenSize: the window keeps the clear above (black bars); the picture is drawn off screen
        s_outX = vx; s_outY = vy; s_outW = vw; s_outH = vh;
        p_glClearColor(0.f, 0.f, 0.f, 1.f);   // the window itself only gets the blit: opaque black
        p_glClear(GL_COLOR_BUFFER_BIT);
        p_glClearColor(0.f, clearGreen ? 1.f : 0.f, 0.f, 0.f);
        p_glBindFramebuffer(GL_FRAMEBUFFER, s_fbo);
        vx = 0; vy = 0; vw = s_fboW; vh = s_fboH;
        p_glViewport(0, 0, vw, vh);
        p_glClear(GL_COLOR_BUFFER_BIT);   // same colour and alpha 0 (no coverage yet) as the window
        s_fboOn = 1;
    }
    p_glViewport(vx, vy, vw, vh);
    s_vpX = vx; s_vpY = vy; s_vpW = vw; s_vpH = vh;
}

// Scissor = the game's clip rectangle of the polygons (keeps the two split-screen views apart).
static void setScissor(const Batch *b)
{
    const int x0 = s_vpX + b->cx0 * s_vpW / GAME_W, x1 = s_vpX + (b->cx1 * s_vpW + GAME_W - 1) / GAME_W;
    const int y0 = s_vpY + (GAME_H - b->cy1) * s_vpH / GAME_H, y1 = s_vpY + ((GAME_H - b->cy0) * s_vpH + GAME_H - 1) / GAME_H;
    p_glScissor(x0, y0, x1 > x0 ? x1 - x0 : 0, y1 > y0 ? y1 - y0 : 0);
}

// The 0xFE texels of the shadow modes replace the destination palette index d by table[d]
// (car shadows darken, tyre smoke / dust lighten). OpenGL only has the destination colour, so
// every table of the frame is fitted, with the current palette, to pal[table[d]] ~ a*pal[d] + b
// (least squares over the palette, one a for the three channels) and drawn as premultiplied
// colour b with alpha 1 - a.
static void updateShadeRows(const uint8_t *paletteRGBA)
{
    static uint8_t rows[SHADE_ROWS][4];
    const uint32_t n = g_geom.shadeCount;
    if (!n)
        return;
    for (uint32_t r = 0; r < n; ++r)
    {
        const uint8_t *table = g_geom.shadeData[r];
        float sx[3] = { 0 }, sy[3] = { 0 }, sxx[3] = { 0 }, sxy[3] = { 0 };
        const int count = 254;   // 0xFE / 0xFF are never destination colours
        for (int d = 0; d < count; ++d)
            for (int c = 0; c < 3; ++c)
            {
                const float x = paletteRGBA[4 * d + c] * (1.f / 255.f);
                const float y = paletteRGBA[4 * table[d] + c] * (1.f / 255.f);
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
        for (int c = 0; c < 3; ++c)
        {
            float b = (sy[c] - a * sx[c]) / count;
            b = b < 0.f ? 0.f : b > 1.f ? 1.f : b;
            rows[r][c] = (uint8_t)(b * 255.f + 0.5f);
        }
        rows[r][3] = (uint8_t)((1.f - a) * 255.f + 0.5f);
        static uint32_t logged[16];
        static int nlogged;
        const uint32_t key = g_geom.shadeHash[r] ^ ((uint32_t)rows[r][0] << 24 | (uint32_t)rows[r][3]);
        int k;
        for (k = 0; k < nlogged && logged[k] != key; ++k) {}
        if (k == nlogged && nlogged < 16)
        {
            logged[nlogged++] = key;
            logPrintf("gl: shade table %08x -> dest * %.3f + (%u, %u, %u)/255 (table %02x %02x %02x %02x %02x %02x %02x %02x)",
                      g_geom.shadeHash[r], (double)a, rows[r][0], rows[r][1], rows[r][2],
                      table[0], table[1], table[2], table[3], table[16], table[32], table[64], table[128]);
        }
    }
    p_glActiveTexture(GL_TEXTURE3);
    p_glBindTexture(GL_TEXTURE_2D, s_texShade);
    p_glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, (GLsizei)n, 1, GL_RGBA, GL_UNSIGNED_BYTE, rows);
    p_glActiveTexture(GL_TEXTURE0);
}

// --- Glide sky (glsky.c) ---------------------------------------------------------
static void skyVtx(Vtx *v, float x, float y, float z, float u, float t, const float *c, float gain)
{
    v->x = x; v->y = y; v->w = z; v->u = u; v->v = t;
    v->transparent = c[0] * gain; v->shadow = c[1] * gain; v->remap = c[2] * gain; v->alpha = 1.f;
    v->tu0 = v->tv0 = v->tu1 = v->tv1 = 0.f;
}

static void skyRotate(const float *m, float x, float y, float z, float *o)
{
    for (int j = 0; j < 3; ++j)
        o[j] = x * m[j] + y * m[3 + j] + z * m[6 + j];
}

// Before the 3D polygons: sky top colour, the 16 horizon segments (earth band + gradient from the
// per-segment base colour to the sky top, flat projection at the HRZ distance like the game) and
// the additive cloud dome. Alpha 1 = covered (the "under the 3D" pass leaves it alone).
static void drawSky(void)
{
    GlSky *s = &g_sky;
    if (!s->valid || !s_progSky || glpolyFrameSerial() - s->serial > 1u)
        return;
    const float *h = s->hrz;
    const float top[3] = { h[18] / 255.f, h[19] / 255.f, h[20] / 255.f };
    const float sun[3] = { h[21] / 255.f, h[22] / 255.f, h[23] / 255.f };
    const float opp[3] = { h[24] / 255.f, h[25] / 255.f, h[26] / 255.f };
    const float eTop[3] = { h[12] / 255.f, h[13] / 255.f, h[14] / 255.f };
    const float eBase[3] = { h[15] / 255.f, h[16] / 255.f, h[17] / 255.f };
    Batch clip;
    clip.cx0 = (int16_t)SDL_clamp(s->clip[0], 0, GAME_W); clip.cy0 = (int16_t)SDL_clamp(s->clip[1], 0, GAME_H);
    clip.cx1 = (int16_t)SDL_clamp(s->clip[2], 0, GAME_W); clip.cy1 = (int16_t)SDL_clamp(s->clip[3], 0, GAME_H);
    p_glEnable(GL_SCISSOR_TEST);
    setScissor(&clip);
    p_glClearColor(top[0], top[1], top[2], 1.f);
    p_glClear(GL_COLOR_BUFFER_BIT);
    if (!growVtx(2048))
    {
        p_glDisable(GL_SCISSOR_TEST);
        return;
    }
    // horizon bands
    const float R = h[4], D = h[6] > 1.f ? h[6] : 1000.f, base = h[7], height = h[8], mid = h[9];
    const float a0 = h[5] * (3.14159265f / 180.f);
    float sx[17][4], sy[17][4], zc[17], col[17][3];
    // (the first row only extends the earth colour a little below the base: a far row turned the
    // tiny camera roll into huge sideways offsets in the flat projection, a diagonal wedge)
    const float ys[4] = { base - 600.f, base, base + mid, base + height };
    for (int i = 0; i <= 16; ++i)
    {
        const float a = a0 + (float)i * (6.2831853f / 16.f);
        const float px = R * SDL_sinf(a), pz = R * SDL_cosf(a);
        for (int r = 0; r < 4; ++r)
        {
            float o[3];
            skyRotate(s->m, px, ys[r], pz, o);
            sx[i][r] = s->fx * o[0] / D + s->cx;
            sy[i][r] = s->fy * o[1] / D + s->cy;
            if (r == 2)
                zc[i] = o[2];
        }
        const int k = (i & 15) < 8 ? (i & 15) : 15 - (i & 15);
        for (int c = 0; c < 3; ++c)
            col[i][c] = sun[c] + (opp[c] - sun[c]) * (float)k / 7.f;
    }
    uint32_t n = 0;
    for (int i = 0; i < 16; ++i)
    {
        if (zc[i] < R * 0.25f || zc[i + 1] < R * 0.25f)   // as the 3dfx exe: an end too far to the side (or behind) drops the segment
            continue;
        const float *cb[3][2] = { { eBase, eBase }, { eBase, eTop }, { NULL, top } };
        for (int r = 0; r < 3; ++r)
        {
            const float *c0a = cb[r][0] ? cb[r][0] : col[i], *c0b = cb[r][0] ? cb[r][0] : col[i + 1];
            const float *c1 = cb[r][1];
            Vtx *v = &s_vtx[n];
            skyVtx(&v[0], sx[i][r], sy[i][r], 1.f, 0, 0, c0a, 1.f);
            skyVtx(&v[1], sx[i + 1][r], sy[i + 1][r], 1.f, 0, 0, c0b, 1.f);
            skyVtx(&v[2], sx[i + 1][r + 1], sy[i + 1][r + 1], 1.f, 0, 0, c1, 1.f);
            v[3] = v[0]; v[4] = v[2];
            skyVtx(&v[5], sx[i][r + 1], sy[i][r + 1], 1.f, 0, 0, c1, 1.f);
            n += 6;
        }
    }
    p_glUseProgram(s_progSky);
    p_glUniform4f(s_uSkyProj, s->fx, s->fy, s->cx, s->cy);
    p_glUniform1f(s_uSkyFlat, 1.f);
    p_glUniform1f(s_uSkyTextured, 0.f);
    p_glDisable(GL_BLEND);
    p_glBindBuffer(GL_ARRAY_BUFFER, s_vbo);
    if (n)
    {
        p_glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(n * sizeof(Vtx)), s_vtx, GL_STREAM_DRAW);
        setAttribs();
        p_glDrawArrays(GL_TRIANGLES, 0, (GLsizei)n);
    }
    // cloud dome: 13x13 grid, X/Z = -1000 + 150k (k 0..12), each quad maps the whole texture
    if (s->dome && s->cld)
    {
        if (!s_texCloud || s->cldDirty)
        {
            if (!s_texCloud)
                s_texCloud = makeTexture(GL_LINEAR, GL_REPEAT);
            p_glBindTexture(GL_TEXTURE_2D, s_texCloud);
            p_glPixelStorei(GL_UNPACK_ALIGNMENT, 2);
            p_glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, s->cldW, s->cldH, 0, GL_RGB, GL_UNSIGNED_SHORT_5_6_5, s->cld);
            p_glPixelStorei(GL_UNPACK_ALIGNMENT, 1);   // the 8-bit game textures (odd widths) rely on 1
            s->cldDirty = 0;
        }
        float g[13][13][3];
        for (int zi = 0; zi < 13; ++zi)
            for (int xi = 0; xi < 13; ++xi)
            {
                const float X = -1000.f + 150.f * (float)xi, Z = -1000.f + 150.f * (float)zi;
                const float Y = h[0] + h[1] * SDL_cosf(3.14159265f * SDL_sqrtf(X * X + Z * Z) / 2000.f);
                skyRotate(s->m, X, Y, Z, g[zi][xi]);
            }
        const float white[3] = { 1.f, 1.f, 1.f };
        n = 0;
        for (int zi = 0; zi < 12; ++zi)
            for (int xi = 0; xi < 12; ++xi)
            {
                const float *p00 = g[zi][xi], *p10 = g[zi][xi + 1], *p11 = g[zi + 1][xi + 1], *p01 = g[zi + 1][xi];
                if (p00[2] <= 0.f && p10[2] <= 0.f && p11[2] <= 0.f && p01[2] <= 0.f)
                    continue;
                Vtx *v = &s_vtx[n];
                skyVtx(&v[0], p00[0], p00[1], p00[2], 0.f, 0.f, white, s->domeGain);
                skyVtx(&v[1], p10[0], p10[1], p10[2], 1.f, 0.f, white, s->domeGain);
                skyVtx(&v[2], p11[0], p11[1], p11[2], 1.f, 1.f, white, s->domeGain);
                v[3] = v[0]; v[4] = v[2];
                skyVtx(&v[5], p01[0], p01[1], p01[2], 0.f, 1.f, white, s->domeGain);
                n += 6;
            }
        if (n)
        {
            p_glUniform1f(s_uSkyFlat, 0.f);
            p_glUniform1f(s_uSkyTextured, 1.f);
            p_glActiveTexture(GL_TEXTURE0);
            p_glBindTexture(GL_TEXTURE_2D, s_texCloud);
            p_glEnable(GL_BLEND);
            p_glBlendFunc(GL_ONE, GL_ONE);
            p_glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(n * sizeof(Vtx)), s_vtx, GL_STREAM_DRAW);
            setAttribs();
            p_glDrawArrays(GL_TRIANGLES, 0, (GLsizei)n);
            p_glDisable(GL_BLEND);
        }
    }
    // mountain strip (3dfx textures SE\TRxx0.QFS 0000-0007), between the pixmap bottom/top rows
    if (s->hz[0])
    {
        if (s->hzDirty)
        {
            for (int k = 0; k < 8; ++k)
            {
                if (!s->hz[k])
                    continue;
                if (!s_texHz[k])
                    s_texHz[k] = makeTexture(GL_LINEAR, GL_CLAMP_TO_EDGE);
                p_glBindTexture(GL_TEXTURE_2D, s_texHz[k]);
                p_glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, s->hzW[k], s->hzH[k], 0, GL_RGBA, GL_UNSIGNED_BYTE, s->hz[k]);
            }
            s->hzDirty = 0;
        }
        const int mirror = h[3] != 0.f;
        const float yr[2] = { base + h[11], base + h[10] };   // pixmap bottom, top
        float mx[17][2], my[17][2];
        for (int i = 0; i <= 16; ++i)
        {
            const float a = a0 + (float)i * (6.2831853f / 16.f);
            for (int r = 0; r < 2; ++r)
            {
                float o[3];
                skyRotate(s->m, R * SDL_sinf(a), yr[r], R * SDL_cosf(a), o);
                mx[i][r] = s->fx * o[0] / D + s->cx;
                my[i][r] = s->fy * o[1] / D + s->cy;
            }
        }
        const float white[3] = { 1.f, 1.f, 1.f };
        {
            static uint32_t lastLog;
            static int diag = -1;
            if (diag < 0)
                diag = SDL_getenv("NFS2_GL_DIAG") != NULL;
            const uint32_t now = SDL_GetTicks();
            if (diag && now - lastLog > 5000)
            {
                lastLog = now;
                char buf[600];
                int len = 0;
                for (int i = 0; i < 16; ++i)
                    len += SDL_snprintf(buf + len, sizeof(buf) - (size_t)len, " %d:z%.0f x%.0f..%.0f y%.0f..%.0f", i, (double)zc[i],
                                        (double)mx[i][0], (double)mx[i + 1][0], (double)my[i][0], (double)my[i][1]);
                logPrintf("sky dbg: tex %u %u, m %.2f %.2f %.2f / %.2f %.2f %.2f / %.2f %.2f %.2f;%s", s_texHz[0], s_texHz[7],
                          (double)s->m[0], (double)s->m[1], (double)s->m[2], (double)s->m[3], (double)s->m[4], (double)s->m[5],
                          (double)s->m[6], (double)s->m[7], (double)s->m[8], buf);
            }
        }
        p_glUniform1f(s_uSkyFlat, 1.f);
        p_glUniform1f(s_uSkyTextured, 2.f);
        p_glEnable(GL_BLEND);
        p_glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
        for (int i = 0; i < 16; ++i)
        {
            if (zc[i] < R * 0.25f || zc[i + 1] < R * 0.25f)   // as the 3dfx exe: an end too far to the side (or behind) drops the segment
                continue;
            const int flip = mirror && i > 7;
            const int t = flip ? (15 - i) % 8 : i % 8;
            if (!s_texHz[t])
                continue;
            const float u0 = flip ? 1.f : 0.f, u1 = flip ? 0.f : 1.f;
            Vtx v[6];
            skyVtx(&v[0], mx[i][0], my[i][0], 1.f, u0, 1.f, white, 1.f);
            skyVtx(&v[1], mx[i + 1][0], my[i + 1][0], 1.f, u1, 1.f, white, 1.f);
            skyVtx(&v[2], mx[i + 1][1], my[i + 1][1], 1.f, u1, 0.f, white, 1.f);
            v[3] = v[0]; v[4] = v[2];
            skyVtx(&v[5], mx[i][1], my[i][1], 1.f, u0, 0.f, white, 1.f);
            p_glBindTexture(GL_TEXTURE_2D, s_texHz[t]);
            p_glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof(v), v, GL_STREAM_DRAW);
            setAttribs();
            p_glDrawArrays(GL_TRIANGLES, 0, 6);
        }
        p_glDisable(GL_BLEND);
    }
    p_glDisable(GL_SCISSOR_TEST);
}

// Draws the recorded polygons (painter's order, batched by texture and blend mode).
static void drawGeometry(void)
{
    GeomState *g = &g_geom;
    uint32_t total = 0;
    for (uint32_t i = 0; i < g->polyCount; ++i)
        total += (uint32_t)(g->polys[i].count - 2) * 3u;
    if (!total || !growVtx(2 * total) || !growBatch(2 * g->polyCount))
        return;
    uint32_t nv = 0, nb = 0;
    // Pass 0 ("base"): the polygons with exact vertices once more at the integer positions the
    // software rasterizer used, so the sentinel pixels of its 640x480 coverage that the exact
    // geometry leaves uncovered (silhouette fringes, distant slivers) still get the right
    // colour. Pass 1 draws the exact geometry over it. Blended modes are only drawn once.
    for (int pass = 0; pass < 2; ++pass)
    for (uint32_t i = 0; i < g->polyCount; ++i)
    {
        const GeomPoly *p = &g->polys[i];
        const TexEntry *t = &g->textures[p->texture];
        if (!t->glName)
            continue;
        if (pass == 0 && (s_noBase || !(p->flags & GEOM_PRECISE) || (p->flags & (GEOM_SHADOW | GEOM_TRANSLUCENT))))
            continue;
        if (s_dropCarSlivers && g_diagState < 2 && p->mode == 4 && p->hasPlane)
        {
            // Car slivers: the low detail car models have side faces that, seen nearly edge-on, project as a
            // thin stalk sticking out of the car (above the roof, beside the body) in some frames; 1 game pixel
            // in the software renderer, a visible stalk at window resolution. A car polygon narrower than a
            // game pixel and taller than 3 is not drawn (the ground under it is 3D too, so the sentinel pixels
            // show the road). NFS2_GL_CARSLIVERS=1 keeps them.
            // Only polygons of car size (camera space area under 8 m², coordinates in 16.16 metres): trackside
            // walls are item polygons too, and a wall seen edge-on at the end of a curve has the same screen shape;
            // dropping it left a hole showing the sky beside the road ahead.
            if (p->area >= 8.f * 65536.f * 65536.f)
                goto keepSliver;
            const GeomVertex *sv = &g->vertices[p->first];
            float x0 = sv[0].x, x1 = sv[0].x, y0 = sv[0].y, y1 = sv[0].y;
            for (int k = 1; k < p->count; ++k)
            {
                x0 = SDL_min(x0, sv[k].x); x1 = SDL_max(x1, sv[k].x);
                y0 = SDL_min(y0, sv[k].y); y1 = SDL_max(y1, sv[k].y);
            }
            if (x1 - x0 < 1.0f && y1 - y0 > 3.0f)
            {
                static int logged = -1;   // NFS2_GL_SLIVERLOG=n: log the first n dropped polygons
                if (logged < 0)
                    logged = SDL_getenv("NFS2_GL_SLIVERLOG") ? SDL_atoi(SDL_getenv("NFS2_GL_SLIVERLOG")) : 0;
                if (logged > 0)
                {
                    --logged;
                    logPrintf("sliver: dropped area %.2f m2, %.1f px tall, ret 0x%x", p->area / (65536.f * 65536.f), y1 - y0, p->ret);
                }
                continue;
            }
        }
    keepSliver:;
        const int additive = (p->flags & GEOM_TRANSLUCENT) != 0;
        if (!nb || s_batches[nb - 1].glName != t->glName || s_batches[nb - 1].additive != additive ||
            s_batches[nb - 1].cx0 != p->clipX0 || s_batches[nb - 1].cy0 != p->clipY0 ||
            s_batches[nb - 1].cx1 != p->clipX1 || s_batches[nb - 1].cy1 != p->clipY1)
        {
            Batch *b = &s_batches[nb++];
            b->glName = t->glName; b->w = t->width; b->h = t->height; b->additive = additive;
            b->first = nv; b->count = 0;
            b->cx0 = p->clipX0; b->cy0 = p->clipY0; b->cx1 = p->clipX1; b->cy1 = p->clipY1;
        }
        const float tr = (p->flags & GEOM_TRANSPARENT) ? 1.f : 0.f;
        const float sh = (float)p->shadeRow;
        const float rm = (float)p->remapRow;
        // Translucent mode (smoke, glows): the game blends through a lookup table where dark
        // texels leave the destination unchanged; additive blending approximates it.
        const float al = additive ? 0.6f : 1.f;
        const GeomVertex *src = &g->vertices[p->first];
        // texel range of the polygon: the bilinear taps stay inside it (no wrap to the opposite
        // edge of the texture at the polygon seams; the software rasterizer samples nearest)
        float u0 = src[0].u, u1 = src[0].u, v0 = src[0].v, v1 = src[0].v;
        for (int k = 1; k < p->count; ++k)
        {
            u0 = SDL_min(u0, src[k].u); u1 = SDL_max(u1, src[k].u);
            v0 = SDL_min(v0, src[k].v); v1 = SDL_max(v1, src[k].v);
        }
        u0 = SDL_floorf(u0); v0 = SDL_floorf(v0); u1 = SDL_floorf(u1 - 0.001f); v1 = SDL_floorf(v1 - 0.001f);
        u1 = SDL_max(u1, u0); v1 = SDL_max(v1, v0);
        for (int k = 1; k + 1 < p->count; ++k)
        {
            const GeomVertex *tri[3] = { &src[0], &src[k], &src[k + 1] };
            for (int j = 0; j < 3; ++j)
            {
                Vtx *v = &s_vtx[nv++];
                v->x = pass ? tri[j]->x : tri[j]->ix; v->y = pass ? tri[j]->y : tri[j]->iy; v->w = tri[j]->w; v->u = tri[j]->u; v->v = tri[j]->v;
                v->transparent = tr; v->shadow = sh; v->remap = rm; v->alpha = al;
                v->tu0 = u0; v->tv0 = v0; v->tu1 = u1; v->tv1 = v1;
            }
        }
        s_batches[nb - 1].count = nv - s_batches[nb - 1].first;
    }
    p_glUseProgram(s_progPoly);
    p_glUniform1f(s_uPolyLinear, s_linear3D ? (s_mip3D ? 2.f : 1.f) : 0.f);
    p_glUniform1f(s_uPolyAfMax, (float)s_afMax);
    p_glBindBuffer(GL_ARRAY_BUFFER, s_vbo);
    p_glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(nv * sizeof(Vtx)), s_vtx, GL_STREAM_DRAW);
    setAttribs();
    p_glActiveTexture(GL_TEXTURE2);
    p_glBindTexture(GL_TEXTURE_2D, s_texRemap);
    p_glActiveTexture(GL_TEXTURE3);
    p_glBindTexture(GL_TEXTURE_2D, s_texShade);
    p_glActiveTexture(GL_TEXTURE0);
    p_glEnable(GL_BLEND);
    p_glEnable(GL_SCISSOR_TEST);
    int additive = -1;
    const Batch *clip = NULL;
    for (uint32_t i = 0; i < nb; ++i)
    {
        const Batch *b = &s_batches[i];
        if (b->additive != additive)
        {
            additive = b->additive;
            p_glBlendFunc(GL_ONE, additive ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA);
        }
        if (!clip || clip->cx0 != b->cx0 || clip->cy0 != b->cy0 || clip->cx1 != b->cx1 || clip->cy1 != b->cy1)
        {
            clip = b;
            setScissor(b);
        }
        p_glBindTexture(GL_TEXTURE_2D, b->glName);
        p_glUniform2f(s_uPolyTexSize, b->w, b->h);
        p_glDrawArrays(GL_TRIANGLES, (GLint)b->first, (GLsizei)b->count);
    }
    p_glDisable(GL_SCISSOR_TEST);
    s_statDrawCalls += nb;
}

static void drawFrameQuad(GLuint prog)
{
    static const Vtx quad[6] = {
        { 0, 0, 1, 0, 0, 0, 0, 0, 1 }, { 640, 0, 1, 640, 0, 0, 0, 0, 1 }, { 0, 480, 1, 0, 480, 0, 0, 0, 1 },
        { 640, 0, 1, 640, 0, 0, 0, 0, 1 }, { 640, 480, 1, 640, 480, 0, 0, 0, 1 }, { 0, 480, 1, 0, 480, 0, 0, 0, 1 },
    };
    p_glUseProgram(prog);
    p_glBindBuffer(GL_ARRAY_BUFFER, s_vbo);
    p_glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STREAM_DRAW);
    setAttribs();
    p_glDrawArrays(GL_TRIANGLES, 0, 6);
}

static void stats(int geometry)
{
    ++s_statFrames;
    if (geometry)
        ++s_statFramesGeom;
    const uint32_t now = GetTickCount();
    if (!s_statStart)
        s_statStart = now;
    if (now - s_statStart >= 5000)
    {
        const float secs = (float)(now - s_statStart) / 1000.f;
        logPrintf("stats: %.1f presents/s, %u with GL geometry, GL polys %u (%.0f/frame), software polys %u, not rasterized %u, draw calls %.0f/frame, textures %u",
                  (double)((float)s_statFrames / secs), s_statFramesGeom, g_geom.statGlPolys,
                  (double)(s_statFramesGeom ? (float)g_geom.statGlPolys / (float)s_statFramesGeom : 0.f),
                  g_geom.statSwPolys, g_geom.statCulled,
                  (double)(s_statFramesGeom ? (float)s_statDrawCalls / (float)s_statFramesGeom : 0.f),
                  g_geom.textureCount);
        s_statStart = now;
        s_statFrames = s_statFramesGeom = s_statDrawCalls = 0;
        g_geom.statGlPolys = g_geom.statSwPolys = g_geom.statCulled = 0;
    }
}

// Applies the translucent sprites drawn over the 3D this frame (glpoly.c g_overlay):
// colour = dest * a + rgb, blended as (ONE, SRC_ALPHA). Rows touched now or in the previous
// frame are uploaded so the texture goes back to identity where the smoke has gone.
static void drawOverlay(int geometry)
{
    const int cur0 = g_overlay && geometry ? g_overlayY0 : OVERLAY_H, cur1 = g_overlay && geometry ? g_overlayY1 : 0;
    const int y0 = cur0 < s_overlayPrevY0 ? cur0 : s_overlayPrevY0;
    const int y1 = cur1 > s_overlayPrevY1 ? cur1 : s_overlayPrevY1;
    if (y0 < y1 && s_overlayBytes && g_overlay)
    {
        for (int y = y0; y < y1; ++y)
        {
            const float *p = g_overlay + (size_t)y * OVERLAY_W * 4;
            uint8_t *q = s_overlayBytes + (size_t)y * OVERLAY_W * 4;
            for (int x = 0; x < OVERLAY_W * 4; ++x)
            {
                const float v = p[x] < 0.f ? 0.f : p[x] > 1.f ? 1.f : p[x];
                q[x] = (uint8_t)(v * 255.f + 0.5f);
            }
        }
        p_glBindTexture(GL_TEXTURE_2D, s_texOverlay);
        p_glTexSubImage2D(GL_TEXTURE_2D, 0, 0, y0, OVERLAY_W, y1 - y0, GL_RGBA, GL_UNSIGNED_BYTE,
                          s_overlayBytes + (size_t)y0 * OVERLAY_W * 4);
        if (cur0 < cur1)
        {
            p_glEnable(GL_BLEND);
            p_glBlendFuncSeparate(GL_ONE, GL_SRC_ALPHA, GL_ZERO, GL_ONE);   // keeps the coverage alpha
            drawFrameQuad(s_progOverlay);
        }
    }
    s_overlayPrevY0 = cur0;
    s_overlayPrevY1 = cur1;
    glpolyOverlayConsumed();
}

// Sentinel pixels that OpenGL left uncovered (destination alpha < 1: silhouettes against the 2D
// sky at sub-pixel precision, cut-out texture edges, areas the software rasterizer filled
// differently) show what lies under the 3D in the software buffer (g_background: the sky or
// older pixels, as the software renderer would show them) instead of the clear colour.
static void drawBackground(const uint8_t *frame)
{
    // (the game draws into its own 640x480 buffer and copies it to the surface: same layout)
    (void)frame;
    if (s_alphaBits <= 0 || !g_background)
        return;
    p_glActiveTexture(GL_TEXTURE4);
    p_glBindTexture(GL_TEXTURE_2D, s_texBackground);
    p_glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, GAME_W, GAME_H, GL_LUMINANCE, GL_UNSIGNED_BYTE, g_background);
    p_glActiveTexture(GL_TEXTURE0);
    p_glBindTexture(GL_TEXTURE_2D, s_texFrame8);
    p_glEnable(GL_BLEND);
    p_glBlendFuncSeparate(GL_ONE_MINUS_DST_ALPHA, GL_ONE, GL_ZERO, GL_ONE);
    drawFrameQuad(s_progBackground);
}

// Scroll Lock (diagnostics, game window focused): cycles g_diagState 0..3 (common.h). The game's own
// F-keys are all bound (F11 resets the car), Scroll Lock is not.
int g_diagState;
static void debugKeys(void)
{
    static int wasDown, init;
    if (!init)
    {
        init = 1;   // NFS2_GL_DIAG=n: start in that state
        g_diagState = SDL_getenv("NFS2_GL_DIAG") ? (SDL_atoi(SDL_getenv("NFS2_GL_DIAG")) & 3) : 0;
    }
    const int down = (GetAsyncKeyState(VK_SCROLL) & 0x8000) != 0;
    if (down && !wasDown)
    {
        DWORD pid = 0;
        GetWindowThreadProcessId(GetForegroundWindow(), &pid);
        if (pid == GetCurrentProcessId())
        {
            g_diagState = (g_diagState + 1) & 3;
            logPrintf("debug: Scroll Lock state %d (1+ holes magenta, 2+ car slivers kept, 3 no culling)", g_diagState);
        }
    }
    wasDown = down;
}

void glrPresent8(const uint8_t *frame, const uint8_t *paletteRGBA, int useGeometry)
{
    debugKeys();
    if (brightnessActive)
    {
        // F10 brightness (brightness.c): gamma on the palette, used by the 3D, the frame and the overlays
        static uint8_t adjusted[256 * 4];
        for (int i = 0; i < 256 * 4; i += 4)
        {
            adjusted[i] = brightnessLUT[paletteRGBA[i]];
            adjusted[i + 1] = brightnessLUT[paletteRGBA[i + 1]];
            adjusted[i + 2] = brightnessLUT[paletteRGBA[i + 2]];
            adjusted[i + 3] = paletteRGBA[i + 3];
        }
        paletteRGBA = adjusted;
    }
    g_paletteRGBA = paletteRGBA;
    // A frame presented without new polygons right after 3D frames (the game presenting
    // twice) keeps the previous geometry for a while; after that the sentinel is ignored.
    static int staleFrames, heldFrames, heldLogged;
    int geometry = 0;
    if (useGeometry && g_geom.recordedSincePresent)
        geometry = 1;
    else if (useGeometry && g_geom.polyCount && staleFrames + 1 < 40)
        geometry = 2;   // reuse: the polygon arrays are kept until the next polygon
    if (useGeometry && geometry != 1)
    {
        // A race frame with a large sentinel area and nothing (or almost nothing) to draw under it shows
        // that area black for one frame (sporadic black flash). Keep the previous picture instead, at most
        // 3 times in a row (menus may use palette index 255 themselves).
        uint32_t sentinels = 0;
        const uint32_t *p32 = (const uint32_t *)frame;
        for (int i = 0; i < GAME_W * GAME_H / 4; ++i)
            if (p32[i] == 0xFFFFFFFFu)
                ++sentinels;
        if (sentinels > GAME_W * GAME_H / 4 / 8 && (geometry == 0 || g_geom.polyCount < 32) && heldFrames < 3)
        {
            ++heldFrames;
            if (heldLogged < 100)
            {
                ++heldLogged;
                logPrintf("present: frame %u held (sentinel area %u%%, geometry %d, polys %u, stale %d)", s_presentCount,
                          sentinels * 400u / (GAME_W * GAME_H), geometry, g_geom.polyCount, staleFrames);
            }
            return;
        }
    }
    heldFrames = 0;
    ++s_presentCount;
    s_dbgGeometry = geometry;
    s_dbgPolys = g_geom.polyCount;
    s_dbgRecorded = g_geom.recordedSincePresent;
    if (geometry == 1)
        staleFrames = 0;
    else if (geometry == 2)
        ++staleFrames;
    else
    {
        g_geom.polyCount = 0;
        g_geom.vertexCount = 0;
    }
    setViewport();
    glrUploadPendingTextures();

    p_glActiveTexture(GL_TEXTURE1);
    p_glBindTexture(GL_TEXTURE_2D, s_texPalette);
    p_glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 256, 1, GL_RGBA, GL_UNSIGNED_BYTE, paletteRGBA);
    p_glActiveTexture(GL_TEXTURE0);

    if (geometry)
    {
        updateShadeRows(paletteRGBA);
        static int noGeom = -1;
        if (noGeom < 0)
            noGeom = SDL_getenv("NFS2_GL_NOGEOM") != NULL;
        if (noGeom)
        {
            p_glClearColor(1.f, 0.f, 1.f, 1.f);   // diagnostics: magenta where the 3D would be
            p_glClear(GL_COLOR_BUFFER_BIT);
        }
        else if (g_diagState >= 1)
        {
            p_glClearColor(1.f, 0.f, 1.f, 0.f);   // Scroll Lock: magenta where no polygon covers the 3D area
            p_glClear(GL_COLOR_BUFFER_BIT);
            drawGeometry();
        }
        else
        {
            drawSky();
            drawGeometry();
        }
    }
    drawOverlay(geometry);

    p_glBindTexture(GL_TEXTURE_2D, s_texFrame8);
    p_glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, GAME_W, GAME_H, GL_LUMINANCE, GL_UNSIGNED_BYTE, frame);
    if (geometry)
        drawBackground(frame);
    p_glBindTexture(GL_TEXTURE_2D, s_texFrame8);
    p_glUseProgram(s_progFrame8);
    p_glUniform1f(s_uFrameSentinel, geometry ? 1.f : 0.f);
    p_glUniform1f(s_uFrameLinear, s_linear2D ? 1.f : 0.f);
    static int maskEdge = -1;
    if (maskEdge < 0)
        maskEdge = SDL_getenv("NFS2_GL_MASKEDGE") ? SDL_atoi(SDL_getenv("NFS2_GL_MASKEDGE")) : 0;
    p_glUniform1f(s_uFrameEdge, geometry ? (float)maskEdge : 0.f);
    if (geometry)
    {
        p_glEnable(GL_BLEND);
        p_glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    }
    else
        p_glDisable(GL_BLEND);
    drawFrameQuad(s_progFrame8);
    p_glDisable(GL_BLEND);
    glpolyPresented();
    if ((s_presentCount % 600) == 0 || g_geom.textureCount >= TEX_CAP * 3 / 4 - 64)
    {
        // the table is rebuilt: recorded polygons would point to wrong slots
        cleanupTextures(glpolyFrameSerial(), g_geom.textureCount >= TEX_CAP * 3 / 4 - 64);
        g_geom.polyCount = 0;
        g_geom.vertexCount = 0;
    }
    endPresent();
    stats(geometry);
}

void glrPresent16(const uint16_t *frame)
{
    ++s_presentCount;
    setViewport();
    p_glBindTexture(GL_TEXTURE_2D, s_texFrame16);
    p_glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, GAME_W, GAME_H, GL_RGB, GL_UNSIGNED_SHORT_5_6_5, frame);
    p_glDisable(GL_BLEND);
    drawFrameQuad(s_progFrame16);
    endPresent();
    stats(0);
    g_geom.polyCount = 0;
    g_geom.vertexCount = 0;
    glpolyPresented();
}

void glrShutdown(void)
{
    if (s_ctx)
    {
        EnterCriticalSection(&s_presentLock);
        SDL_GL_MakeCurrent(s_win, s_ctx);
        cleanupTextures(0, 1);
        SDL_GL_MakeCurrent(s_win, NULL);
        SDL_GL_DeleteContext(s_ctx);
        LeaveCriticalSection(&s_presentLock);
        s_ctx = NULL;
    }
}
