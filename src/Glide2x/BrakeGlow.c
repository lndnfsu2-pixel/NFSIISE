// SPDX-License-Identifier: MIT
//
// Brake light glow (BrakeGlow=0/1/2 in nfs2se.conf). Included by OpenGL2.c.
//
// The 3dfx game swaps a car's tail light textures when it brakes: in the car files
// gamedata\carmodel\pc\*.qfs (FSH) the entries 'l0NN' are the lights off and 'l1NN' the same
// lights on. The game resamples them to 32x32 (etc.) 8-bit textures and downloads them with
// grTexDownloadMipMap, without any name. At the first download this file reads every car file,
// keeps the 'l0NN'/'l1NN' images and, for each downloaded 8-bit texture, finds the one it was
// made from by comparing palette indices. A texture that matches an 'l1NN' best is "lit".
//
// Drawing a lit texture:
//   1  lamp texels = what lights up: bright red AND brighter than the lights-off image (bgLampMask,
//      or only bright red when the two images are almost the same); they get alpha 254 when the
//      palette is applied and the fragment shader shows them
//      half in the texture's own colour instead of the vertex
//      shading, with a bit less fog;
//   2  also an additive red halo on each red lamp: the connected red areas of the texture
//      (found when the palette is applied) are placed on screen through the triangle that
//      contains their centre; the halos are drawn when the texture changes.

#include <math.h>

extern int32_t brakeGlow;

enum { BG_BACK = 1, BG_LAMP = 2 }; // BgImage.flags: transparent green background / lamp texel (glows)

typedef struct
{
	uint16_t w, h;
	uint8_t lit;      // 'l1NN' (lights on) or 'l0NN'
	char nn[2];       // NN: pairs 'l0NN' with 'l1NN'
	uint8_t *px;      // w*h palette indices
	uint8_t *flags;   // w*h BG_BACK | BG_LAMP
	uint32_t *rgb;    // w*h colours (only while the car file is loaded)
	uint32_t lampCount, opaqueCount;
} BgImage;

static BgImage *g_bgImages;
static int32_t g_bgImageCount, g_bgImageCap;
static BOOL g_bgLoaded;
static uint16_t g_bgLit[TextureMem >> 2]; // image index + 1 of a lit brake light texture, 0 = not one
static BOOL g_bgActive;     // the bound texture is a lit brake light
static GLuint g_bgCurTexId;  // GL texture bound by grTexSource
static GLuint g_bgHaloTex;

static inline int32_t bgLuma(uint32_t c) { return ((int32_t)((c >> 16) & 0xFF) * 3 + (int32_t)((c >> 8) & 0xFF) * 6 + (int32_t)(c & 0xFF)) / 10; }

// Bright red texel: candidate lamp (the darker red housing and the orange indicators are not).
static inline BOOL bgBrightRed(uint32_t c)
{
	const uint32_t r = (c >> 16) & 0xFF, g = (c >> 8) & 0xFF, b = c & 0xFF, m = g > b ? g : b;
	return r >= 200 && m * 100 <= r * 42;
}

static void bgAddImage(const uint8_t *e, const uint8_t *name, uint32_t avail, const uint32_t *palette)
{
	const uint32_t w = cockpitRd16(e + 4), h = cockpitRd16(e + 6), n = w * h;
	uint32_t i;
	BgImage *img;
	if (!palette || e[0] != 0x7B || w == 0 || h == 0 || w > 512 || h > 512 || 16 + n > avail)
		return;
	if (g_bgImageCount == g_bgImageCap)
	{
		BgImage *p = (BgImage *)realloc(g_bgImages, (g_bgImageCap + 64) * sizeof(BgImage));
		if (!p)
			return;
		g_bgImages = p;
		g_bgImageCap += 64;
	}
	img = &g_bgImages[g_bgImageCount];
	img->w = w;
	img->h = h;
	img->lit = name[1] == '1';
	img->nn[0] = name[2];
	img->nn[1] = name[3];
	img->px = (uint8_t *)malloc(2 * n);
	img->rgb = (uint32_t *)malloc(4 * n);
	if (!img->px || !img->rgb)
	{
		free(img->px);
		free(img->rgb);
		return;
	}
	img->flags = img->px + n;
	memcpy(img->px, e + 16, n);
	img->lampCount = img->opaqueCount = 0;
	for (i = 0; i < n; ++i)
	{
		const uint32_t c = palette[img->px[i]], r = (c >> 16) & 0xFF, g = (c >> 8) & 0xFF, b = c & 0xFF;
		img->rgb[i] = c;
		img->flags[i] = (r < 40 && g > 200 && b < 40) ? BG_BACK : 0;
		img->opaqueCount += !img->flags[i];
	}
	++g_bgImageCount;
}

// Removes lamp islands (8-connected) smaller than 1/8 of the biggest one and under 16
// texels: stray bright red texels in an indicator or the housing (McLaren l100: 4 texels in the
// orange lamp). Returns how many texels were removed.
static uint32_t bgDropIslands(BgImage *img)
{
	const int32_t w = img->w, h = img->h, n = w * h;
	int32_t *label = (int32_t *)malloc(n * sizeof(int32_t)), *stack = (int32_t *)malloc(n * sizeof(int32_t));
	int32_t *sizes = NULL, count = 0, biggest = 0, i, removed = 0;
	if (!label || !stack)
	{
		free(label);
		free(stack);
		return 0;
	}
	for (i = 0; i < n; ++i)
		label[i] = -1;
	for (i = 0; i < n; ++i)
	{
		int32_t sp = 0, size = 0, *s;
		if (!(img->flags[i] & BG_LAMP) || label[i] >= 0)
			continue;
		label[i] = count;
		stack[sp++] = i;
		while (sp)
		{
			const int32_t p = stack[--sp], x = p % w, y = p / w;
			int32_t dx, dy;
			++size;
			for (dy = -1; dy <= 1; ++dy)
				for (dx = -1; dx <= 1; ++dx)
				{
					const int32_t qx = x + dx, qy = y + dy, q = qy * w + qx;
					if (qx < 0 || qy < 0 || qx >= w || qy >= h || label[q] >= 0 || !(img->flags[q] & BG_LAMP))
						continue;
					label[q] = count;
					stack[sp++] = q;
				}
		}
		s = (int32_t *)realloc(sizes, (count + 1) * sizeof(int32_t));
		if (!s)
			break;
		sizes = s;
		sizes[count++] = size;
		if (size > biggest)
			biggest = size;
	}
	for (i = 0; i < n; ++i)
		if (label[i] >= 0 && label[i] < count && sizes[label[i]] * 8 < biggest && sizes[label[i]] < 16)
		{
			img->flags[i] &= ~BG_LAMP;
			++removed;
		}
	free(sizes);
	free(label);
	free(stack);
	return (uint32_t)removed;
}

// Lamp texels of a lit image: bright red AND brighter than the same place of its lights-off image
// (scaled: the pairs often have different sizes; the lights-off one blurred 3x3). When that leaves
// less than a quarter of the bright red area (lit and unlit images almost the same, e.g. F355),
// the bright red texels themselves.
static void bgLampMask(BgImage *lit, const BgImage *off)
{
	const uint32_t n = lit->w * lit->h;
	uint32_t i, red = 0, diff = 0;
	int32_t x, y;
	for (i = 0; i < n; ++i)
		red += !(lit->flags[i] & BG_BACK) && bgBrightRed(lit->rgb[i]);
	if (off)
		for (y = 0; y < lit->h; ++y)
			for (x = 0; x < lit->w; ++x)
			{
				const uint32_t k = y * lit->w + x;
				int32_t ux, uy, sum = 0, cnt = 0, dx, dy;
				if ((lit->flags[k] & BG_BACK) || !bgBrightRed(lit->rgb[k]))
					continue;
				ux = ((2 * x + 1) * off->w) / (2 * lit->w);
				uy = ((2 * y + 1) * off->h) / (2 * lit->h);
				for (dy = -1; dy <= 1; ++dy)
					for (dx = -1; dx <= 1; ++dx)
					{
						const int32_t qx = ux + dx < 0 ? 0 : ux + dx >= off->w ? off->w - 1 : ux + dx;
						const int32_t qy = uy + dy < 0 ? 0 : uy + dy >= off->h ? off->h - 1 : uy + dy;
						sum += bgLuma(off->rgb[qy * off->w + qx]);
						++cnt;
					}
				if (bgLuma(lit->rgb[k]) - sum / cnt >= 12)
				{
					lit->flags[k] |= BG_LAMP;
					++diff;
				}
			}
	if (!off || diff * 4 < red)
	{
		diff = 0;
		for (i = 0; i < n; ++i)
		{
			lit->flags[i] &= ~BG_LAMP;
			if (!(lit->flags[i] & BG_BACK) && bgBrightRed(lit->rgb[i]))
			{
				lit->flags[i] |= BG_LAMP;
				++diff;
			}
		}
	}
	lit->lampCount = diff - bgDropIslands(lit);
}

static void bgLoadCarFile(const char *path)
{
	FILE *f = fopen(path, "rb");
	long packedSize;
	uint8_t *packed, *file;
	uint32_t size = 0, count, i, palette[256], havePalette = 0;
	int32_t first = g_bgImageCount, j, k;
	if (!f)
		return;
	fseek(f, 0, SEEK_END);
	packedSize = ftell(f);
	fseek(f, 0, SEEK_SET);
	packed = (uint8_t *)malloc(packedSize > 0 ? packedSize : 1);
	if (!packed || fread(packed, 1, packedSize, f) != (size_t)packedSize)
	{
		free(packed);
		fclose(f);
		return;
	}
	fclose(f);
	if (packedSize >= 16 && !memcmp(packed, "SHPI", 4))
	{
		file = packed;
		size = packedSize;
		packed = NULL;
	}
	else
	{
		file = cockpitUnpack(packed, packedSize, &size);
		free(packed);
	}
	if (!file || size < 16 || memcmp(file, "SHPI", 4))
	{
		free(file);
		return;
	}
	count = cockpitRd32(file + 8);
	if (16 + 8 * count > size)
		count = (size - 16) / 8;
	// Palette: first entry of code 0x2A (car files: '0000', 256 BGRA colours)
	for (i = 0; i < count && !havePalette; ++i)
	{
		const uint32_t off = cockpitRd32(file + 16 + 8 * i + 4);
		if (off + 16 + 4 * 256 <= size && file[off] == 0x2A)
		{
			uint32_t c;
			for (c = 0; c < 256; ++c)
			{
				const uint8_t *p = file + off + 16 + 4 * c;
				palette[c] = ((uint32_t)p[2] << 16) | ((uint32_t)p[1] << 8) | p[0];
			}
			havePalette = 1;
		}
	}
	for (i = 0; i < count; ++i)
	{
		const uint8_t *entry = file + 16 + 8 * i;
		const uint32_t off = cockpitRd32(entry + 4);
		if (entry[0] != 'l' || (entry[1] != '0' && entry[1] != '1') || off + 16 > size)
			continue;
		bgAddImage(file + off, entry, size - off, havePalette ? palette : NULL);
	}
	free(file);
	// lamp masks of this car's lit images (pair 'l1NN' with 'l0NN'); the colours are not needed later
	for (j = first; j < g_bgImageCount; ++j)
	{
		const BgImage *off = NULL;
		if (!g_bgImages[j].lit)
			continue;
		for (k = first; k < g_bgImageCount; ++k)
			if (!g_bgImages[k].lit && g_bgImages[k].nn[0] == g_bgImages[j].nn[0] && g_bgImages[k].nn[1] == g_bgImages[j].nn[1])
				off = &g_bgImages[k];
		bgLampMask(&g_bgImages[j], off);
	}
	for (j = first; j < g_bgImageCount; ++j)
	{
		free(g_bgImages[j].rgb);
		g_bgImages[j].rgb = NULL;
	}
}

static void bgLoad(void)
{
	g_bgLoaded = true;
	if (!brakeGlow)
		return;
#ifdef WIN32
	{
		char *pattern = convertFilePath(".\\gamedata\\carmodel\\pc\\*.qfs", true);
		char dir[MAX_PATH], path[MAX_PATH];
		WIN32_FIND_DATAA fd;
		HANDLE h;
		char *slash;
		snprintf(dir, sizeof dir, "%s", pattern);
		slash = strrchr(dir, '\\');
		if (!slash || (strrchr(dir, '/') > slash))
			slash = strrchr(dir, '/');
		if (slash)
			slash[1] = '\0';
		else
			dir[0] = '\0';
		h = FindFirstFileA(pattern, &fd);
		free(pattern);
		if (h == INVALID_HANDLE_VALUE)
			return;
		do
		{
			snprintf(path, sizeof path, "%s%s", dir, fd.cFileName);
			bgLoadCarFile(path);
		} while (FindNextFileA(h, &fd));
		FindClose(h);
	}
#endif
}

// Share (0..1000) of sampled texels of the downloaded n*n texture equal to the nearest image texel
// (tolerant: or one of its 8 neighbours, the game's resampling may round differently). Only the
// image's opaque texels count: textures that are mostly transparent green would match anything.
// lampScore: the same, only over the lamp texels (-1 = none sampled). Returns -1 when fewer than
// 16 opaque texels were sampled.
static int32_t bgScore(const uint8_t *d, uint32_t n, const BgImage *img, int32_t grid, BOOL tolerant, int32_t *lampScore)
{
	int32_t gx, gy, match = 0, total = 0, lampMatch = 0, lampTotal = 0;
	for (gy = 0; gy < grid; ++gy)
	{
		const uint32_t y = ((2 * gy + 1) * n) / (2 * grid);
		const int32_t fy = ((2 * y + 1) * img->h) / (2 * n);
		for (gx = 0; gx < grid; ++gx)
		{
			const uint32_t x = ((2 * gx + 1) * n) / (2 * grid);
			const int32_t fx = ((2 * x + 1) * img->w) / (2 * n);
			const uint8_t v = d[y * n + x], fl = img->flags[fy * img->w + fx];
			int32_t dx, dy, ok = 0, r = tolerant ? 1 : 0;
			if (fl & BG_BACK)
				continue;
			for (dy = -r; dy <= r && !ok; ++dy)
				for (dx = -r; dx <= r && !ok; ++dx)
				{
					const int32_t sx = fx + dx, sy = fy + dy;
					if (sx >= 0 && sy >= 0 && sx < img->w && sy < img->h && img->px[sy * img->w + sx] == v)
						ok = 1;
				}
			match += ok;
			++total;
			if (fl & BG_LAMP)
			{
				lampMatch += ok;
				++lampTotal;
			}
		}
	}
	if (lampScore)
		*lampScore = lampTotal ? lampMatch * 1000 / lampTotal : -1;
	if (total < (grid * grid >= 64 ? 16 : 2))
		return -1;
	return match * 1000 / total;
}

static void bgDownload(uint32_t startAddress, const TextureInfo *ti)
{
	int32_t i, best = -1, bestScore = 0, bestExact = -1, lampScore = -1;
	g_bgLit[startAddress >> 2] = 0;
	if (!brakeGlow || ti->fmt != GR_TEXFMT_P_8 || ti->size < 8 || ti->size > 128)
		return;
	if (!g_bgLoaded)
		bgLoad();
	for (i = 0; i < g_bgImageCount; ++i)
	{
		int32_t s, e;
		if (bgScore(ti->data, ti->size, &g_bgImages[i], 4, true, NULL) < 750)
			continue;
		s = bgScore(ti->data, ti->size, &g_bgImages[i], 16, true, NULL);
		if (s < bestScore)
			continue;
		// ties (lit and lights-off images almost the same, e.g. 112i): exact comparison decides
		e = bgScore(ti->data, ti->size, &g_bgImages[i], 16, false, NULL);
		if (s > bestScore || e > bestExact)
		{
			bestScore = s;
			bestExact = e;
			best = i;
		}
	}
	// 850: big images (95x66, 86x44) shrunk to 32x32 match only ~880 (the game rounds differently);
	// the best match must still be an 'l1NN' (lights-off textures keep matching their 'l0NN' best)
	if (best < 0 || bestScore < 850 || !g_bgImages[best].lit || g_bgImages[best].lampCount == 0)
		return;
	bgScore(ti->data, ti->size, &g_bgImages[best], 16, true, &lampScore);
	{
		const char *log = getenv("NFS_BRAKELOG"); // diagnostics: lit textures found
		FILE *lf = (log && *log) ? fopen(log, "a") : NULL;
		if (lf)
		{
			fprintf(lf, "0x%06X size %u image %d (%ux%u) score %d exact %d lamp %d (%u lamp texels)\n", startAddress, ti->size, best, g_bgImages[best].w, g_bgImages[best].h, bestScore, bestExact, lampScore, g_bgImages[best].lampCount);
			fclose(lf);
		}
	}
	if (lampScore < 0 || lampScore >= 400) // few lamp texels are sampled in small or edge lamps
		g_bgLit[startAddress >> 2] = (uint16_t)(best + 1);
}

// ------------------------------------------------------------------ lamps of a lit texture
// Lamps (connected lamp areas) per lit texture, in Glide texture coordinates (0..256).
enum { BG_MAX_LAMPS = 4, BG_MAX_LAMP_TEX = 64 };
typedef struct { uint32_t addr; int32_t n; float s[BG_MAX_LAMPS], t[BG_MAX_LAMPS], r[BG_MAX_LAMPS]; } BgLamps;
static BgLamps g_bgLamps[BG_MAX_LAMP_TEX];
static int32_t g_bgLampTexCount;
static const BgLamps *g_bgCurLamps;

static BgLamps *bgLampsOf(uint32_t addr, BOOL create)
{
	int32_t i;
	for (i = 0; i < g_bgLampTexCount; ++i)
		if (g_bgLamps[i].addr == addr)
			return &g_bgLamps[i];
	if (!create)
		return NULL;
	if (g_bgLampTexCount == BG_MAX_LAMP_TEX)
		g_bgLampTexCount = 0; // reuse (new race)
	g_bgLamps[g_bgLampTexCount].addr = addr;
	g_bgLamps[g_bgLampTexCount].n = 0;
	return &g_bgLamps[g_bgLampTexCount++];
}

// grTexSource is converting a P_8 texture with the palette (before the upload): rgba = n*n pixels,
// bytes R G B A. Lamp texels (the image's mask, nearest texel) get alpha 254 instead of 255: the
// shader makes exactly those glow. The connected lamp areas give the halo positions.
static void bgConverted(uint32_t startAddress, uint32_t *rgba, uint32_t n)
{
	static uint8_t mask[128 * 128];
	static uint16_t stack[128 * 128];
	const BgImage *img;
	BgLamps *l;
	uint32_t i, x, y;
	if (!brakeGlow || !g_bgLit[startAddress >> 2] || n > 128)
		return;
	img = &g_bgImages[g_bgLit[startAddress >> 2] - 1];
	for (y = 0; y < n; ++y)
		for (x = 0; x < n; ++x)
		{
			const uint32_t fx = ((2 * x + 1) * img->w) / (2 * n), fy = ((2 * y + 1) * img->h) / (2 * n);
			uint32_t *p = &rgba[y * n + x];
			mask[y * n + x] = (img->flags[fy * img->w + fx] & BG_LAMP) && (*p >> 24) == 0xFF;
			if (mask[y * n + x])
				*p = (*p & 0x00FFFFFFu) | 0xFE000000u;
		}
	l = bgLampsOf(startAddress, true);
	l->n = 0;
	for (i = 0; i < n * n; ++i)
	{
		uint32_t sp = 0, cnt = 0;
		float sx = 0.0f, sy = 0.0f;
		if (!mask[i])
			continue;
		mask[i] = 0;
		stack[sp++] = (uint16_t)i;
		while (sp)
		{
			const uint32_t p = stack[--sp], px = p % n, py = p / n;
			++cnt; sx += px; sy += py;
			if (px > 0 && mask[p - 1]) { mask[p - 1] = 0; stack[sp++] = (uint16_t)(p - 1); }
			if (px + 1 < n && mask[p + 1]) { mask[p + 1] = 0; stack[sp++] = (uint16_t)(p + 1); }
			if (py > 0 && mask[p - n]) { mask[p - n] = 0; stack[sp++] = (uint16_t)(p - n); }
			if (py + 1 < n && mask[p + n]) { mask[p + n] = 0; stack[sp++] = (uint16_t)(p + n); }
		}
		if (cnt < 3)
			continue;
		{
			// keep the biggest BG_MAX_LAMPS areas
			const float r = sqrtf(cnt / 3.14159f) * 256.0f / n;
			int32_t k = l->n < BG_MAX_LAMPS ? l->n++ : -1;
			if (k < 0)
			{
				int32_t j;
				for (j = 0, k = 0; j < BG_MAX_LAMPS; ++j) if (l->r[j] < l->r[k]) k = j;
				if (l->r[k] >= r)
					continue;
			}
			l->s[k] = (sx / cnt + 0.5f) * 256.0f / n;
			l->t[k] = (sy / cnt + 0.5f) * 256.0f / n;
			l->r[k] = r;
		}
	}
}

// ------------------------------------------------------------------ halos
typedef struct { float x, y, r, oow; uint8_t fog; } BgHalo;
enum { BG_MAX_HALOS = 64 };
static BgHalo g_bgHalos[BG_MAX_HALOS];
static int32_t g_bgHaloCount;

static void bgCreateHaloTexture(void)
{
	enum { S = 64 };
	static uint32_t px[S * S];
	int32_t x, y;
	for (y = 0; y < S; ++y)
		for (x = 0; x < S; ++x)
		{
			const float dx = (x + 0.5f) / S * 2.0f - 1.0f, dy = (y + 0.5f) / S * 2.0f - 1.0f;
			const float r2 = dx * dx + dy * dy, edge = expf(-5.0f);
			float a, w, gb;
			uint32_t c;
			// gaussian fade that reaches exactly 0 at the edge, times a smooth window: no visible rim
			a = (expf(-5.0f * r2) - edge) / (1.0f - edge);
			w = 1.0f - r2;
			if (a < 0.0f || w < 0.0f)
				a = w = 0.0f;
			a *= w * w;
			// colour gradient: the core keeps the vertex colour, the edge goes deeper red
			gb = 110.0f + 145.0f * a;
			c = (uint32_t)(gb + 0.5f);
			px[y * S + x] = 0xFFu | (c << 8) | (c << 16) | ((uint32_t)(a * 255.0f + 0.5f) << 24); // RGBA bytes: FF gb gb a
		}
	glGenTextures(1, &g_bgHaloTex);
	glBindTexture(GL_TEXTURE_2D, g_bgHaloTex);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, S, S, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
}

static void bgDeleteTextures(void)
{
	if (g_bgHaloTex)
		glDeleteTextures(1, &g_bgHaloTex);
	g_bgHaloTex = 0;
	g_bgHaloCount = 0;
}

static void bgHaloVertex(uint32_t tri, uint32_t v, float x, float y, float u, float t, const BgHalo *h)
{
	g_colorValues[tri].vertex[v].r = 255;
	g_colorValues[tri].vertex[v].g = 30;
	g_colorValues[tri].vertex[v].b = 12;
	g_colorValues[tri].vertex[v].a = (uint8_t)(170 * h->fog / 255); // fog fades the additive halo out
	g_fogCoord[tri].vertex[v] = 255;
	g_textureCoord[tri].vertex[v].s = u;
	g_textureCoord[tri].vertex[v].t = t;
	g_textureCoord[tri].vertex[v].r = 0.0f;
	g_textureCoord[tri].vertex[v].q = 1.0f;
	g_vertices[tri].vertex[v].x = x;
	g_vertices[tri].vertex[v].y = y;
	g_vertices[tri].vertex[v].z = h->oow * 1.18f; // nearer than the lamp, so the car body / road around it does not cut it in a straight line
}

// Draws the collected halos (additive, depth tested, no depth write) and restores the state.
static void bgDrawHalos(void)
{
	int32_t i;
	if (g_bgHaloCount == 0)
		return;
	drawTriangles();
	if (!g_bgHaloTex)
		bgCreateHaloTexture();
	glBindTexture(GL_TEXTURE_2D, g_bgHaloTex);
	glUniform1f(g_uTextureEnabledLoc, 1.0f);
	glUniform1f(g_uBrakeGlowLoc, 0.0f);
	glBlendFunc(GL_SRC_ALPHA, GL_ONE);
	glDepthMask(GL_FALSE);
	for (i = 0; i < g_bgHaloCount; ++i)
	{
		const BgHalo *h = &g_bgHalos[i];
		const float cx = h->x, cy = h->y, r = h->r;
		const uint32_t t = g_trianglesCount;
		if (t + 2 > MaxTriangles)
			break;
		bgHaloVertex(t, 0, cx - r, cy - r, 0.0f, 0.0f, h);
		bgHaloVertex(t, 1, cx + r, cy - r, 1.0f, 0.0f, h);
		bgHaloVertex(t, 2, cx + r, cy + r, 1.0f, 1.0f, h);
		bgHaloVertex(t + 1, 0, cx - r, cy - r, 0.0f, 0.0f, h);
		bgHaloVertex(t + 1, 1, cx + r, cy + r, 1.0f, 1.0f, h);
		bgHaloVertex(t + 1, 2, cx - r, cy + r, 0.0f, 1.0f, h);
		g_trianglesCount += 2;
	}
	drawTriangles();
	g_bgHaloCount = 0;
	glDepthMask(g_depthMask);
	glBlendFunc(GL_SRC_ALPHA, g_blendFuncDFactor);
	glUniform1f(g_uTextureEnabledLoc, g_textureEnabled);
	glUniform1f(g_uBrakeGlowLoc, g_bgActive ? 1.0f : 0.0f);
	glBindTexture(GL_TEXTURE_2D, g_bgCurTexId);
}

// grTexSource: after the triangles of the previous texture were drawn and the new one is bound
// (and converted with the palette).
static void bgTexSource(uint32_t startAddress, GLuint texId)
{
	const BOOL active = brakeGlow && g_bgLit[startAddress >> 2];
	g_bgCurTexId = texId;
	g_bgCurLamps = active ? bgLampsOf(startAddress, false) : NULL;
	if (brakeGlow >= 2)
		bgDrawHalos();
	if (active != g_bgActive)
	{
		g_bgActive = active;
		glUniform1f(g_uBrakeGlowLoc, active ? 1.0f : 0.0f);
	}
}

// grDrawTriangle: one halo for each red lamp whose centre (texture coordinates) is inside this
// triangle, at the matching screen point; its size follows the triangle's texture-to-screen scale.
static void bgTriangle(const GrVertex *const *v, float shiftY)
{
	float x[3], y[3], s[3], t[3], det, areaUv, areaXy, scale;
	int32_t i, k;
	if (!g_bgActive || brakeGlow < 2 || !g_textureEnabled || !g_bgCurLamps)
		return;
	for (i = 0; i < 3; ++i)
	{
		x[i] = v[i]->x - VertexSnap;
		y[i] = v[i]->y - VertexSnap + shiftY;
		s[i] = v[i]->tmuvtx[0].sow / v[i]->oow;
		t[i] = v[i]->tmuvtx[0].tow / v[i]->oow;
	}
	det = (s[1] - s[0]) * (t[2] - t[0]) - (s[2] - s[0]) * (t[1] - t[0]);
	if (fabsf(det) < 1e-3f)
		return;
	areaUv = fabsf(det);
	areaXy = fabsf((x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]));
	scale = sqrtf(areaXy / areaUv);
	for (k = 0; k < g_bgCurLamps->n; ++k)
	{
		const float ps = g_bgCurLamps->s[k], pt = g_bgCurLamps->t[k];
		const float b1 = ((ps - s[0]) * (t[2] - t[0]) - (s[2] - s[0]) * (pt - t[0])) / det;
		const float b2 = ((s[1] - s[0]) * (pt - t[0]) - (ps - s[0]) * (t[1] - t[0])) / det;
		const float b0 = 1.0f - b1 - b2;
		BgHalo *h;
		float oow;
		if (b0 < -0.001f || b1 < -0.001f || b2 < -0.001f || g_bgHaloCount >= BG_MAX_HALOS)
			continue;
		h = &g_bgHalos[g_bgHaloCount++];
		h->x = b0 * x[0] + b1 * x[1] + b2 * x[2];
		h->y = b0 * y[0] + b1 * y[1] + b2 * y[2];
		h->r = g_bgCurLamps->r[k] * scale * 2.5f + 1.5f;
		oow = b0 * v[0]->oow + b1 * v[1]->oow + b2 * v[2]->oow;
		h->oow = oow;
		h->fog = 255 - g_fogTable[(uint16_t)(1.0f / oow)];
	}
}
