// SPDX-License-Identifier: MIT
// Texture upscaling for nfs2se.conf "TextureUpscale=2|4" (included by OpenGL2.c).
// Own implementation of the xBR 2x level-2 rules (edge detection by Hyllian: weighted YUV distances in
// a 5x5 neighbourhood, then the corner sub-pixel is blended toward the edge colour; shallow/steep edges
// also blend the neighbouring sub-pixel). 4x = 2x applied twice. RGBA8 in/out, edges clamped.
// Fully transparent texels first get the colour of their opaque neighbours ("alpha bleeding"), so the
// blended / mipmapped edges of cut-out textures do not turn dark.

#include <stdlib.h>
#include <string.h>

typedef struct { int y, u, v, a; } XbrYuv;

static uint32_t *g_xbrBuf[2];
static size_t g_xbrBufSize[2];
static XbrYuv *g_xbrYuv;
static size_t g_xbrYuvSize;

static void *xbrGrow(void **p, size_t *have, size_t need)
{
	if (*have < need)
	{
		free(*p);
		*p = malloc(need);
		*have = *p ? need : 0;
	}
	return *p;
}

static inline XbrYuv xbrToYuv(uint32_t c)
{
	const int r = c & 0xFF, g = (c >> 8) & 0xFF, b = (c >> 16) & 0xFF;
	XbrYuv o;
	o.y = (299 * r + 587 * g + 114 * b) / 1000;
	o.u = (-169 * r - 331 * g + 500 * b) / 1000;
	o.v = (500 * r - 419 * g - 81 * b) / 1000;
	o.a = (int)(c >> 24);
	return o;
}

static inline int xbrDf(const XbrYuv *a, const XbrYuv *b)
{
	return 48 * abs(a->y - b->y) + 7 * abs(a->u - b->u) + 6 * abs(a->v - b->v) + 48 * abs(a->a - b->a);
}

// dst = dst + (src - dst) * w / 256, per channel (alpha too)
static inline uint32_t xbrBlend(uint32_t dst, uint32_t src, int w)
{
	uint32_t out = 0;
	for (int s = 0; s < 32; s += 8)
	{
		const int d = (int)((dst >> s) & 0xFF), c = (int)((src >> s) & 0xFF);
		out |= (uint32_t)((d + (((c - d) * w) >> 8)) & 0xFF) << s;
	}
	return out;
}

// Colour of transparent texels = average of their non-transparent 8-neighbours (2 passes).
static uint8_t *g_xbrMask;
static size_t g_xbrMaskSize;

static void xbrBleed(uint32_t *px, int w, int h)
{
	// mask: 2 = has a real colour (opaque or bled in an earlier pass), 1 = bled in this pass, 0 = unknown
	uint8_t *m = (uint8_t *)xbrGrow((void **)&g_xbrMask, &g_xbrMaskSize, (size_t)w * h);
	if (!m)
		return;
	int any = 0;
	for (int i = 0; i < w * h; ++i)
	{
		m[i] = (px[i] >> 24) ? 2 : 0;
		any |= !m[i];
	}
	for (int pass = 0; any && pass < 3; ++pass)
	{
		int changed = 0;
		for (int y = 0; y < h; ++y)
			for (int x = 0; x < w; ++x)
			{
				if (m[y * w + x])
					continue;
				int r = 0, g = 0, b = 0, n = 0;
				for (int dy = -1; dy <= 1; ++dy)
					for (int dx = -1; dx <= 1; ++dx)
					{
						const int xx = x + dx, yy = y + dy;
						if ((dx | dy) == 0 || xx < 0 || yy < 0 || xx >= w || yy >= h || m[yy * w + xx] != 2)
							continue;
						const uint32_t q = px[yy * w + xx];
						r += q & 0xFF; g += (q >> 8) & 0xFF; b += (q >> 16) & 0xFF; ++n;
					}
				if (n)
				{
					px[y * w + x] = (uint32_t)(r / n) | ((uint32_t)(g / n) << 8) | ((uint32_t)(b / n) << 16);   // alpha stays 0
					m[y * w + x] = 1;
					++changed;
				}
			}
		for (int i = 0; i < w * h; ++i)
			if (m[i] == 1)
				m[i] = 2;
		if (!changed)
			break;
	}
}

// Rotations of the local frame (corner = local right + down) to the 4 corners.
static const int g_xbrRot[4][4] = {
	// ax = rx*dx + ry*dy, ay = sx*dx + sy*dy  ->  {rx, ry, sx, sy}
	{ 1, 0, 0, 1 },   // bottom-right
	{ 0, -1, 1, 0 },  // bottom-left
	{ -1, 0, 0, -1 }, // top-left
	{ 0, 1, -1, 0 },  // top-right
};

static void xbr2x(const uint32_t *src, int w, int h, uint32_t *dst)
{
	XbrYuv *yuv = (XbrYuv *)xbrGrow((void **)&g_xbrYuv, &g_xbrYuvSize, (size_t)w * h * sizeof(XbrYuv));
	if (!yuv)
		return;
	for (int i = 0; i < w * h; ++i)
		yuv[i] = xbrToYuv(src[i]);
	const int dw = w * 2;
	for (int y = 0; y < h; ++y)
		for (int x = 0; x < w; ++x)
		{
			uint32_t E[4];
			const uint32_t pe = src[y * w + x];
			E[0] = E[1] = E[2] = E[3] = pe;
			for (int k = 0; k < 4; ++k)
			{
				const int *R = g_xbrRot[k];
#define XI(dx, dy) (SDL_clamp(y + R[2] * (dx) + R[3] * (dy), 0, h - 1) * w + SDL_clamp(x + R[0] * (dx) + R[1] * (dy), 0, w - 1))
#define SUB(dx, dy) ((((R[2] * (dx) + R[3] * (dy)) > 0) ? 2 : 0) + (((R[0] * (dx) + R[1] * (dy)) > 0) ? 1 : 0))
				const int iE = XI(0, 0), iI = XI(1, 1), iH = XI(0, 1), iF = XI(1, 0), iG = XI(-1, 1), iC = XI(1, -1);
				const int iD = XI(-1, 0), iB = XI(0, -1);
				const uint32_t PE = src[iE], PH = src[iH], PF = src[iF];
				if (PE == PH || PE == PF)
					continue;
				const int iH5 = XI(0, 2), iF4 = XI(2, 0), iI5 = XI(1, 2), iI4 = XI(2, 1);
				const XbrYuv *E_ = &yuv[iE], *I_ = &yuv[iI], *H_ = &yuv[iH], *F_ = &yuv[iF], *G_ = &yuv[iG], *C_ = &yuv[iC];
				const XbrYuv *D_ = &yuv[iD], *B_ = &yuv[iB], *H5 = &yuv[iH5], *F4 = &yuv[iF4], *I5 = &yuv[iI5], *I4 = &yuv[iI4];
				const int e = xbrDf(E_, C_) + xbrDf(E_, G_) + xbrDf(I_, H5) + xbrDf(I_, F4) + 4 * xbrDf(H_, F_);
				const int i = xbrDf(H_, D_) + xbrDf(H_, I5) + xbrDf(F_, I4) + xbrDf(F_, B_) + 4 * xbrDf(E_, I_);
#define EQ(a, b) (xbrDf(a, b) < 155)
				const uint32_t px = xbrDf(E_, F_) <= xbrDf(E_, H_) ? PF : PH;
				const int n3 = SUB(1, 1), n2 = SUB(-1, 1), n1 = SUB(1, -1);
				if (e < i && ((!EQ(F_, B_) && !EQ(H_, D_)) || (EQ(E_, I_) && !EQ(F_, I4) && !EQ(H_, I5)) || EQ(E_, G_) || EQ(E_, C_)))
				{
					const int ke = xbrDf(F_, G_), ki = xbrDf(H_, C_);
					const uint32_t PC = src[iC], PB = src[iB], PG = src[iG], PD = src[iD];
					const int ex2 = PE != PC && PB != PC, ex3 = PE != PG && PD != PG;
					if (2 * ke <= ki && ex3 && ke >= 2 * ki && ex2)
					{
						E[n3] = xbrBlend(E[n3], px, 224);
						E[n2] = xbrBlend(E[n2], px, 64);
						E[n1] = E[n2];
					}
					else if (2 * ke <= ki && ex3)
					{
						E[n3] = xbrBlend(E[n3], px, 192);
						E[n2] = xbrBlend(E[n2], px, 64);
					}
					else if (ke >= 2 * ki && ex2)
					{
						E[n3] = xbrBlend(E[n3], px, 192);
						E[n1] = xbrBlend(E[n1], px, 64);
					}
					else
						E[n3] = xbrBlend(E[n3], px, 128);
				}
				else if (e <= i)
					E[n3] = xbrBlend(E[n3], px, 64);
#undef EQ
#undef SUB
#undef XI
			}
			uint32_t *o = dst + (size_t)(2 * y) * dw + 2 * x;
			o[0] = E[0]; o[1] = E[1]; o[dw] = E[2]; o[dw + 1] = E[3];
		}
}

// RGBA8 size x size -> scale x larger (2 or 4). Returns the scaled pixels (static buffer) or NULL.
static uint32_t *xbrScale(uint32_t *rgba, int size, int scale)
{
	xbrBleed(rgba, size, size);
	const uint32_t *in = rgba;
	int s = size;
	uint32_t *out = NULL;
	for (int step = 0; (1 << (step + 1)) <= scale; ++step)
	{
		out = (uint32_t *)xbrGrow((void **)&g_xbrBuf[step & 1], &g_xbrBufSize[step & 1], (size_t)s * s * 16);
		if (!out)
			return NULL;
		xbr2x(in, s, s, out);
		in = out;
		s *= 2;
	}
	return out;
}
