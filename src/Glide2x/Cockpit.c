// SPDX-License-Identifier: MIT
//
// In-car cockpit (dashboard, steering wheel, gauge needles) for the 3dfx game code.
// Included by OpenGL2.c (uses its static state). Ported from glidedash/dash.c (Glide proxy
// for the original NFS2SEA.EXE).
//
// The 3dfx executable has no dashboard code: its bumper camera (mode 1) is the in-car view
// without a dash. The software executable's dashboards are in
// gamedata\dashhud\pc\dshNN.qfs (RefPack-compressed FSH/SHPI):
//   'dash'  640x480 8-bit image, index 0xFF transparent (windscreen)
//   'mirr'  rear-view mirror frame, positioned by its header (x at +12, y at +14)
//   'NNcw'/'NNcc' steering wheel rotated NN degrees clockwise / counter-clockwise
//   '!pal'  256 BGRA colours (code 0x2A)
//   'bit1'/'bit2' needle hub caps (tach / speedo)
//   'dash' attachment of type 0x7C: needle geometry (int32 pairs, count 29 at +4, data at +8):
//           tach pivot + 11 points (0..10000 rpm), speedo pivot + 16 points (0..450 km/h)
//
// Frame layout of a race frame (bumper view):
//   clear, sky, 3D scene; grClipWindow(486,40,636,110) + clear: rear-view mirror;
//   grClipWindow(0,0,640,480): HUD; grBufferSwap.
// The dashboard is drawn at that mid-frame full-screen clip, so the HUD stays on top.
// In the in-car view the main 3D scene (not the mirror, not the HUD) is moved up by
// CockpitHorizonShift pixels (of 480) so the road shows above the dashboard.
//
// Game variables (labels of NFS2SE.asm; they are NOT the addresses of NFS2SEA.EXE, the asm was
// generated from another build of the 3dfx exe; matched by code, see PORTING_NOTES.md):
//   dword_4D5C74 view 0: car being viewed (array stride 0x110, view 1 at +0x110)
//   byte_4D5C7C  view 0: camera mode (1 = bumper/in-car, 2/3 = chase)   [SEA 0x4D3A90/0x4D3A98]
//   dword_5128C8 look-back key held, per view                           [SEA 0x510698]
//   dword_540F28 in-race pause menu open                                [SEA 0x53ECF8]
//   dword_51205C player car model with a dashboard (0..11), else -1     [SEA 0x50FE2C]
//   dword_51222C mirrored track (steering frames swapped)               [SEA 0x50FFFC]
//   dword_512208 game mode, 1 = split screen                            [SEA 0x50FFD8]

#ifdef NFS_CPP
	extern uint8_t *dword_4D5C74, *byte_4D5C7C;
	extern int32_t *dword_5128C8, *dword_540F28, *dword_51205C, *dword_51222C, *dword_512208;
	#define GAME_VAR(name) (name)
#else
	extern uint8_t dword_4D5C74, byte_4D5C7C;
	extern int32_t dword_5128C8, dword_540F28, dword_51205C, dword_51222C, dword_512208;
	#define GAME_VAR(name) (&name)
#endif

extern BOOL cockpitEnabled;
extern int32_t cockpitHorizonShift;

enum { COCKPIT_WHEEL_FRAMES = 11, COCKPIT_RACE_TRIANGLES = 150 };

enum
{
	CAR_OVERRIDE_A = 0x17C, // > 0: camera override (crash/reset)
	CAR_SPEED      = 0x2B8, // 16.16 m/s
	CAR_STEER      = 0x2E4, // signed
	CAR_OVERRIDE_B = 0x2E8, // != 0: camera override
	CAR_RPM        = 0x2F0,
};

// Needle colours per dashboard model: needle RGB, needle edge RGB. Not present in NFS2SE.asm
// (unreferenced data of the 3dfx exe, NFS2SEA.EXE 0x4D75DC / NFS2SEN.EXE 0x4C6C50).
static const uint8_t g_needleColours[12][6] = {
	{0x22, 0x23, 0x31, 0xb1, 0xb1, 0xbe}, {0x35, 0xa5, 0xb7, 0x0c, 0x57, 0x6a},
	{0xf9, 0xf5, 0xeb, 0x91, 0x92, 0x9a}, {0xbe, 0x36, 0x30, 0x5f, 0x1a, 0x1d},
	{0x00, 0x02, 0x02, 0x38, 0x38, 0x3e}, {0x00, 0x02, 0x02, 0x38, 0x38, 0x3e},
	{0xea, 0xeb, 0xec, 0x93, 0x94, 0x94}, {0x2c, 0x34, 0x47, 0x79, 0x82, 0x94},
	{0xf9, 0xf5, 0xeb, 0x91, 0x92, 0x9a}, {0xf9, 0xf5, 0xeb, 0x91, 0x92, 0x9a},
	{0xb8, 0x72, 0x23, 0xdd, 0x97, 0x4a}, {0xc8, 0x87, 0x4f, 0xc1, 0x63, 0x51},
};

static const char *const g_wheelNames[COCKPIT_WHEEL_FRAMES] = {
	"38cc", "27cc", "18cc", "12cc", "04cc", "00cc", "04cw", "12cw", "18cw", "27cw", "38cw"
};

typedef struct
{
	GLuint id;      // 0 = not loaded
	int32_t x, y, w, h;
} CockpitSprite;

static struct
{
	int32_t loadedDash;   // dsh index whose file is in 'file', -1 = none
	int32_t failedDash;   // dsh index that could not be loaded (not retried), -1 = none
	uint8_t *file;        // decompressed FSH
	uint32_t fileSize;
	uint32_t palette[256]; // 0x00RRGGBB
	float uploadedGamma;  // gamma the textures were made for, 0 = not uploaded
	CockpitSprite dash, mirror, wheels[COCKPIT_WHEEL_FRAMES], bits[2];
	BOOL needles;
	int32_t tach[12][2], speedo[17][2]; // pivot, then points

	// per frame
	uint32_t triangles, prevTriangles;
	BOOL shiftDecided, mirrorStarted, hudStarted, drawn;
	float shift;
} g_cockpit = { .loadedDash = -1, .failedDash = -1 };

typedef struct
{
	BOOL show;
	int32_t dashIndex, steer, rpm, speed;
	BOOL mirrored;
} CockpitState;

/* QFS / FSH */

static uint32_t cockpitRd32(const uint8_t *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }
static uint32_t cockpitRd16(const uint8_t *p) { return p[0] | (p[1] << 8); }

// RefPack (EA "QFS") decompression; returns a malloc'ed buffer.
static uint8_t *cockpitUnpack(const uint8_t *s, uint32_t srcSize, uint32_t *outSize)
{
	uint32_t size, sp = 5, dp = 0;
	uint8_t *d;
	if (srcSize < 5 || s[0] != 0x10 || s[1] != 0xFB)
		return NULL;
	size = ((uint32_t)s[2] << 16) | ((uint32_t)s[3] << 8) | s[4];
	d = (uint8_t *)malloc(size + 16);
	if (!d)
		return NULL;
	while (sp < srcSize && dp < size)
	{
		uint32_t c = s[sp++], lit, cnt = 0, off = 0;
		if (!(c & 0x80))
		{
			uint32_t b = s[sp++];
			lit = c & 3; cnt = ((c & 0x1C) >> 2) + 3; off = ((c & 0x60) << 3) + b + 1;
		}
		else if (!(c & 0x40))
		{
			uint32_t b = s[sp++], e = s[sp++];
			lit = b >> 6; cnt = (c & 0x3F) + 4; off = ((b & 0x3F) << 8) + e + 1;
		}
		else if (!(c & 0x20))
		{
			uint32_t b = s[sp++], e = s[sp++], f = s[sp++];
			lit = c & 3; cnt = ((c & 0x0C) << 6) + f + 5; off = ((c & 0x10) << 12) + (b << 8) + e + 1;
		}
		else
		{
			lit = (c & 0x1F) * 4 + 4;
			if (lit > 0x70)
			{
				lit = c & 3;
				while (lit-- && dp < size && sp < srcSize)
					d[dp++] = s[sp++];
				break;
			}
		}
		while (lit-- && dp < size && sp < srcSize)
			d[dp++] = s[sp++];
		if (off > dp)
			break;
		while (cnt-- && dp < size)
		{
			d[dp] = d[dp - off];
			++dp;
		}
	}
	*outSize = size;
	return d;
}

// Offset of the first block of the named FSH entry, or 0.
static uint32_t cockpitFindEntry(const char *name)
{
	uint32_t count, i;
	if (!g_cockpit.file || g_cockpit.fileSize < 16 || cockpitRd32(g_cockpit.file) != 0x49504853 /* SHPI */)
		return 0;
	count = cockpitRd32(g_cockpit.file + 8);
	for (i = 0; i < count && 16 + 8 * i + 8 <= g_cockpit.fileSize; ++i)
	{
		const uint8_t *e = g_cockpit.file + 16 + 8 * i;
		if (!memcmp(e, name, 4))
		{
			uint32_t offset = cockpitRd32(e + 4);
			return offset < g_cockpit.fileSize ? offset : 0;
		}
	}
	return 0;
}

static BOOL cockpitLoadFile(int32_t dashIndex)
{
	char name[64];
	char *path;
	FILE *f;
	long packedSize;
	uint8_t *packed;

	sprintf(name, ".\\gamedata\\dashhud\\pc\\dsh%02d.qfs", dashIndex);
	path = convertFilePath(name, true);
	f = fopen(path, "rb");
	if (!f)
	{
		fprintf(stderr, "Cockpit: cannot open %s\n", path);
		free(path);
		return false;
	}
	free(path);
	fseek(f, 0, SEEK_END);
	packedSize = ftell(f);
	fseek(f, 0, SEEK_SET);
	packed = (uint8_t *)malloc(packedSize > 0 ? packedSize : 1);
	if (!packed || fread(packed, 1, packedSize, f) != (size_t)packedSize)
	{
		free(packed);
		fclose(f);
		return false;
	}
	fclose(f);

	free(g_cockpit.file);
	g_cockpit.fileSize = 0;
	g_cockpit.file = cockpitUnpack(packed, packedSize, &g_cockpit.fileSize);
	free(packed);
	if (!g_cockpit.file || !cockpitFindEntry("dash"))
	{
		fprintf(stderr, "Cockpit: dsh%02d.qfs is not a dashboard file\n", dashIndex);
		return false;
	}

	{
		uint32_t pal = cockpitFindEntry("!pal"), i;
		if (pal && g_cockpit.file[pal] == 0x2A && pal + 16 + 4 * 256 <= g_cockpit.fileSize)
		{
			for (i = 0; i < 256; ++i)
			{
				const uint8_t *c = g_cockpit.file + pal + 16 + 4 * i;
				g_cockpit.palette[i] = ((uint32_t)c[2] << 16) | ((uint32_t)c[1] << 8) | c[0];
			}
		}
	}
	return true;
}

// Needle geometry: attachment block of type 0x7C after the 'dash' image.
static void cockpitLoadNeedles(void)
{
	uint32_t block = cockpitFindEntry("dash");
	int32_t guard, i;
	g_cockpit.needles = false;
	for (guard = 0; block && guard < 8; ++guard)
	{
		const uint32_t header = cockpitRd32(g_cockpit.file + block), next = header >> 8;
		if ((header & 0xFF) == 0x7C)
		{
			const uint8_t *d = g_cockpit.file + block + 8;
			if (cockpitRd32(g_cockpit.file + block + 4) != 29 || block + 8 + 29 * 8 > g_cockpit.fileSize)
				return; // digital dash (DSH04) or unknown layout
			for (i = 0; i < 12; ++i)
			{
				g_cockpit.tach[i][0] = (int32_t)cockpitRd32(d + 8 * i);
				g_cockpit.tach[i][1] = (int32_t)cockpitRd32(d + 8 * i + 4);
			}
			for (i = 0; i < 17; ++i)
			{
				g_cockpit.speedo[i][0] = (int32_t)cockpitRd32(d + 0x60 + 8 * i);
				g_cockpit.speedo[i][1] = (int32_t)cockpitRd32(d + 0x60 + 8 * i + 4);
			}
			g_cockpit.needles = true;
			return;
		}
		if (!next || block + next + 8 >= g_cockpit.fileSize)
			return;
		block += next;
	}
}

/* Textures */

static uint8_t g_cockpitGammaLut[256];

// The game sets grGammaCorrectionValue (about 1.5) and the display shader brightens the whole
// frame with it (out = in^(1/g)). The dashboard art was made for the software renderer without
// that, so it is pre-darkened: in^g.
static void cockpitBuildGammaLut(float gamma)
{
	int32_t i;
	for (i = 0; i < 256; ++i)
		g_cockpitGammaLut[i] = (uint8_t)(255.0f * SDL_powf(i / 255.0f, gamma) + 0.5f);
}

static void cockpitDeleteSprite(CockpitSprite *sprite)
{
	if (sprite->id)
		glDeleteTextures(1, &sprite->id);
	sprite->id = 0;
}

// Uploads the image of an FSH entry as one RGBA texture of its own size.
static void cockpitUploadSprite(CockpitSprite *sprite, const char *name, BOOL useHeaderPosition)
{
	uint32_t entry = cockpitFindEntry(name);
	const uint8_t *pixels;
	uint32_t *rgba;
	int32_t w, h, x, y, keyIndex;

	cockpitDeleteSprite(sprite);
	if (!entry || entry + 16 > g_cockpit.fileSize || g_cockpit.file[entry] != 0x7B)
		return;
	w = (int32_t)cockpitRd16(g_cockpit.file + entry + 4);
	h = (int32_t)cockpitRd16(g_cockpit.file + entry + 6);
	if (w <= 0 || h <= 0 || entry + 16 + (uint32_t)(w * h) > g_cockpit.fileSize)
		return;
	sprite->x = useHeaderPosition ? (int16_t)cockpitRd16(g_cockpit.file + entry + 12) : 0;
	sprite->y = useHeaderPosition ? (int16_t)cockpitRd16(g_cockpit.file + entry + 14) : 0;
	sprite->w = w;
	sprite->h = h;
	pixels = g_cockpit.file + entry + 16;
	// 'mirr': its inside is filled with a key colour where the software renderer draws the
	// rear view; take the colour at the centre and make it transparent.
	keyIndex = !strcmp(name, "mirr") ? pixels[(h / 2) * w + w / 2] : -1;

	rgba = (uint32_t *)malloc(w * h * 4);
	if (!rgba)
		return;
	for (y = 0; y < h; ++y)
	{
		for (x = 0; x < w; ++x)
		{
			const uint32_t idx = pixels[y * w + x];
			uint32_t texel = 0;
			if (idx != 0xFF && (int32_t)idx != keyIndex)
			{
				const uint32_t c = g_cockpit.palette[idx];
				texel = 0xFF000000u
					| ((uint32_t)g_cockpitGammaLut[c & 0xFF] << 16)
					| ((uint32_t)g_cockpitGammaLut[(c >> 8) & 0xFF] << 8)
					| g_cockpitGammaLut[(c >> 16) & 0xFF];
			}
			rgba[y * w + x] = texel; // bytes R, G, B, A
		}
	}
	// Transparent texels take the colour of an opaque neighbour (alpha stays 0), so bilinear
	// filtering does not darken the edges.
	for (y = 0; y < h; ++y)
	{
		for (x = 0; x < w; ++x)
		{
			uint32_t *t = &rgba[y * w + x];
			if (*t >> 24)
				continue;
			if (x > 0 && (t[-1] >> 24) == 0xFF)
				*t = t[-1] & 0x00FFFFFF;
			else if (x + 1 < w && (t[1] >> 24) == 0xFF)
				*t = t[1] & 0x00FFFFFF;
			else if (y > 0 && (t[-w] >> 24) == 0xFF)
				*t = t[-w] & 0x00FFFFFF;
			else if (y + 1 < h && (t[w] >> 24) == 0xFF)
				*t = t[w] & 0x00FFFFFF;
		}
	}

	glGenTextures(1, &sprite->id);
	glBindTexture(GL_TEXTURE_2D, sprite->id);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, linearFiltering ? GL_LINEAR : GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
	glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
	free(rgba);
}

static void cockpitDeleteTextures(void)
{
	int32_t i;
	cockpitDeleteSprite(&g_cockpit.dash);
	cockpitDeleteSprite(&g_cockpit.mirror);
	for (i = 0; i < COCKPIT_WHEEL_FRAMES; ++i)
		cockpitDeleteSprite(&g_cockpit.wheels[i]);
	cockpitDeleteSprite(&g_cockpit.bits[0]);
	cockpitDeleteSprite(&g_cockpit.bits[1]);
	g_cockpit.uploadedGamma = 0.0f;
}

static BOOL cockpitPrepare(int32_t dashIndex)
{
	const float gamma = g_gammaValue > 0.0f ? g_gammaValue : 1.0f;
	int32_t i;
	if (g_cockpit.loadedDash == dashIndex && g_cockpit.uploadedGamma == gamma)
		return true;
	if (dashIndex == g_cockpit.failedDash)
		return false;
	if (g_cockpit.loadedDash != dashIndex)
	{
		cockpitDeleteTextures();
		if (!cockpitLoadFile(dashIndex))
		{
			g_cockpit.loadedDash = -1;
			g_cockpit.failedDash = dashIndex;
			return false;
		}
		g_cockpit.loadedDash = dashIndex;
	}
	cockpitBuildGammaLut(gamma);
	cockpitUploadSprite(&g_cockpit.dash, "dash", false);
	cockpitUploadSprite(&g_cockpit.mirror, "mirr", true);
	for (i = 0; i < COCKPIT_WHEEL_FRAMES; ++i)
		cockpitUploadSprite(&g_cockpit.wheels[i], g_wheelNames[i], true);
	cockpitUploadSprite(&g_cockpit.bits[0], "bit1", true);
	cockpitUploadSprite(&g_cockpit.bits[1], "bit2", true);
	cockpitLoadNeedles();
	g_cockpit.uploadedGamma = gamma;
	return true;
}

/* Game state */

static void cockpitReadGame(CockpitState *s)
{
	const uint8_t *car;
	int32_t model;

	memset(s, 0, sizeof(*s));
	if (!cockpitEnabled)
		return;
	if (g_cockpit.triangles <= COCKPIT_RACE_TRIANGLES && g_cockpit.prevTriangles <= COCKPIT_RACE_TRIANGLES)
		return; // not a race frame (menus)
	if (*GAME_VAR(dword_512208) == 1)
		return; // split screen: no dashboard (as in the software renderer)

	car = *(uint8_t *const *)GAME_VAR(dword_4D5C74);
	model = *GAME_VAR(dword_51205C);
	if (!car || model < 0 || model >= 12 || *GAME_VAR(byte_4D5C7C) != 1)
		return;
	if (GAME_VAR(dword_5128C8)[0] != 0 || *GAME_VAR(dword_540F28) != 0)
		return; // looking back or pause menu
	if (*(const int32_t *)(car + CAR_OVERRIDE_A) > 0 || *(const int32_t *)(car + CAR_OVERRIDE_B) != 0)
		return;

	s->show = true;
	s->dashIndex = model;
	s->steer = *(const int32_t *)(car + CAR_STEER);
	s->rpm = *(const int32_t *)(car + CAR_RPM);
	s->speed = *(const int32_t *)(car + CAR_SPEED);
	s->mirrored = *GAME_VAR(dword_51222C) != 0;
}

// Wheel frame for the steering value (thresholds of the software renderer, NFS2SEN 0x463AC0).
static int32_t cockpitWheelFrame(int32_t steer, BOOL mirrored)
{
	const int32_t a = steer < 0 ? -steer : steer;
	const int32_t level = a < 3 ? 0 : a < 10 ? 1 : a < 40 ? 2 : a < 60 ? 3 : a < 90 ? 4 : 5;
	BOOL clockwise = steer > 0;
	if (mirrored)
		clockwise = !clockwise;
	return clockwise ? 5 + level : 5 - level;
}

/* Drawing (game shader program, game pixel coordinates 640x480) */

static void cockpitVertex(uint32_t tri, uint32_t v, float x, float y, float s, float t, const uint8_t *rgb)
{
	g_vertices[tri].vertex[v].x = x;
	g_vertices[tri].vertex[v].y = y;
	g_vertices[tri].vertex[v].z = 0.5f; // inside the ortho depth range; depth test is off
	g_textureCoord[tri].vertex[v].s = s;
	g_textureCoord[tri].vertex[v].t = t;
	g_textureCoord[tri].vertex[v].r = 0.0f;
	g_textureCoord[tri].vertex[v].q = 1.0f;
	g_colorValues[tri].vertex[v].r = rgb ? g_cockpitGammaLut[rgb[0]] : 255;
	g_colorValues[tri].vertex[v].g = rgb ? g_cockpitGammaLut[rgb[1]] : 255;
	g_colorValues[tri].vertex[v].b = rgb ? g_cockpitGammaLut[rgb[2]] : 255;
	g_colorValues[tri].vertex[v].a = 255;
	g_fogCoord[tri].vertex[v] = 255;
}

// Quad p0 p1 p2 p3 (in order around) as two triangles.
static void cockpitQuad(const float *xs, const float *ys, const float *ss, const float *ts, const uint8_t *rgb)
{
	static const uint32_t order[2][3] = {{0, 1, 2}, {0, 2, 3}};
	uint32_t k, i;
	for (k = 0; k < 2; ++k)
	{
		for (i = 0; i < 3; ++i)
		{
			const uint32_t p = order[k][i];
			cockpitVertex(g_trianglesCount, i, xs[p], ys[p], ss ? ss[p] : 0.0f, ts ? ts[p] : 0.0f, rgb);
		}
		++g_trianglesCount;
	}
}

static void cockpitDrawSprite(const CockpitSprite *sprite)
{
	float xs[4], ys[4];
	static const float ss[4] = {0.0f, 1.0f, 1.0f, 0.0f}, ts[4] = {0.0f, 0.0f, 1.0f, 1.0f};
	if (!sprite->id)
		return;
	xs[0] = xs[3] = (float)sprite->x;
	xs[1] = xs[2] = (float)(sprite->x + sprite->w);
	ys[0] = ys[1] = (float)sprite->y;
	ys[2] = ys[3] = (float)(sprite->y + sprite->h);
	glBindTexture(GL_TEXTURE_2D, sprite->id);
	cockpitQuad(xs, ys, ss, ts, NULL);
	drawTriangles();
}

// Needle from the pivot towards the point interpolated between points[i] and points[i + 1]
// (value is 16.16 in point units), as long as pivot -> point 0, drawn as a tapered quad.
static void cockpitNeedle(int32_t (*geometry)[2], int32_t points, int32_t value, const uint8_t *rgb, float halfWidth)
{
	int32_t i;
	float t, cx, cy, dx, dy, len0x, len0y, length, d, nx, ny;
	float xs[4], ys[4];
	const int32_t *p0, *p1;

	if (value < 0)
		value = 0;
	i = value >> 16;
	t = (float)(value & 0xFFFF) / 65536.0f;
	if (i >= points - 1)
	{
		i = points - 2;
		t = 1.0f;
	}
	cx = (float)geometry[0][0];
	cy = (float)geometry[0][1];
	p0 = geometry[1 + i];
	p1 = geometry[2 + i];
	dx = (float)p0[0] + t * (float)(p1[0] - p0[0]) - cx;
	dy = (float)p0[1] + t * (float)(p1[1] - p0[1]) - cy;
	len0x = (float)(geometry[1][0] - geometry[0][0]);
	len0y = (float)(geometry[1][1] - geometry[0][1]);
	length = SDL_sqrtf(len0x * len0x + len0y * len0y);
	d = SDL_sqrtf(dx * dx + dy * dy);
	if (d < 0.001f || length < 0.001f)
		return;
	dx = dx / d * length;
	dy = dy / d * length;
	nx = -dy / length * halfWidth;
	ny = dx / length * halfWidth;
	xs[0] = cx + nx;               ys[0] = cy + ny;
	xs[1] = cx + dx + nx * 0.4f;   ys[1] = cy + dy + ny * 0.4f;
	xs[2] = cx + dx - nx * 0.4f;   ys[2] = cy + dy - ny * 0.4f;
	xs[3] = cx - nx;               ys[3] = cy - ny;
	cockpitQuad(xs, ys, NULL, NULL, rgb);
}

// Draws the dashboard once per frame; the game's GL state is restored afterwards.
static void cockpitDraw(void)
{
	CockpitState s;
	GLint viewport[4], scissor[4], texture = 0;
	float matrix[16];

	if (g_cockpit.drawn)
		return;
	cockpitReadGame(&s);
	if (!s.show)
		return;
	drawTriangles();
	if (!cockpitPrepare(s.dashIndex))
		return;
	g_cockpit.drawn = true;

	glGetIntegerv(GL_VIEWPORT, viewport);
	glGetIntegerv(GL_SCISSOR_BOX, scissor);
	glGetIntegerv(GL_TEXTURE_BINDING_2D, &texture);
	memcpy(matrix, g_matrix, sizeof(matrix));

	setClipWindow(0, 0, 640, 480);
	glDisable(GL_DEPTH_TEST);
	glDepthMask(GL_FALSE);
	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	glUniform1f(g_uFogEnabledLoc, 0.0f);
	glUniform1f(g_uTextureEnabledLoc, 1.0f);

	cockpitDrawSprite(&g_cockpit.dash);
	if (g_cockpit.needles)
	{
		const uint8_t *colours = g_needleColours[s.dashIndex];
		const int32_t tach = s.rpm * 65; // 16.16 index, one point per ~1000 rpm
		const int32_t speedo = (int32_t)(((int64_t)(s.speed < 0 ? 0 : s.speed) * 0x1EB8) >> 16); // one point per 30 km/h
		glUniform1f(g_uTextureEnabledLoc, 0.0f);
		cockpitNeedle(g_cockpit.tach, 11, tach, colours + 3, 2.0f);
		cockpitNeedle(g_cockpit.speedo, 16, speedo, colours + 3, 2.0f);
		cockpitNeedle(g_cockpit.tach, 11, tach, colours, 1.0f);
		cockpitNeedle(g_cockpit.speedo, 16, speedo, colours, 1.0f);
		drawTriangles();
		glUniform1f(g_uTextureEnabledLoc, 1.0f);
		cockpitDrawSprite(&g_cockpit.bits[0]);
		cockpitDrawSprite(&g_cockpit.bits[1]);
	}
	cockpitDrawSprite(&g_cockpit.wheels[cockpitWheelFrame(s.steer, s.mirrored)]);
	cockpitDrawSprite(&g_cockpit.mirror);

	glEnable(GL_DEPTH_TEST);
	glDepthMask(g_depthMask);
	glBlendFunc(GL_SRC_ALPHA, g_blendFuncDFactor);
	glUniform1f(g_uTextureEnabledLoc, g_textureEnabled);
	glUniform1f(g_uFogEnabledLoc, g_fogEnabled);
	glBindTexture(GL_TEXTURE_2D, texture);
	glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
	glScissor(scissor[0], scissor[1], scissor[2], scissor[3]);
	memcpy(g_matrix, matrix, sizeof(matrix));
	glUniformMatrix4fv(g_uMatrixLoc, 1, GL_FALSE, g_matrix);
}

/* Hooks */

// Game's grClipWindow (after it is applied).
static void cockpitClipWindow(uint32_t minX, uint32_t minY, uint32_t maxX, uint32_t maxY)
{
	const BOOL fullScreen = minX == 0 && minY == 0 && maxX == 640 && maxY == 480;
	if (!fullScreen && !g_cockpit.hudStarted)
		g_cockpit.mirrorStarted = true;
	if (fullScreen && g_cockpit.triangles > COCKPIT_RACE_TRIANGLES)
	{
		cockpitDraw();
		g_cockpit.hudStarted = true;
	}
}

// Every game triangle: returns the vertical offset for its vertices (scene shift).
static inline float cockpitTriangle(void)
{
	++g_cockpit.triangles;
	if (!g_cockpit.shiftDecided)
	{
		CockpitState s;
		g_cockpit.shiftDecided = true;
		cockpitReadGame(&s);
		g_cockpit.shift = s.show ? -(float)cockpitHorizonShift : 0.0f;
	}
	if (g_cockpit.mirrorStarted || g_cockpit.hudStarted)
		return 0.0f;
	return g_cockpit.shift;
}

// grBufferSwap, before the frame is shown.
static void cockpitFrameEnd(void)
{
	if (g_cockpit.triangles > COCKPIT_RACE_TRIANGLES)
		cockpitDraw(); // frame without the mid-frame full-screen clip
	g_cockpit.prevTriangles = g_cockpit.triangles;
	g_cockpit.triangles = 0;
	g_cockpit.drawn = false;
	g_cockpit.shiftDecided = false;
	g_cockpit.mirrorStarted = false;
	g_cockpit.hudStarted = false;
}
