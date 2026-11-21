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
//   'mirr'  rear-view mirror frame (not drawn: the game's own 3D mirror is kept bare)
//   'NNcw'/'NNcc' steering wheel rotated NN degrees clockwise / counter-clockwise
//   '!pal'  256 BGRA colours (code 0x2A)
//   'bit1'/'bit2' needle hub caps (tach / speedo)
//   'dash' attachment of type 0x7C: needle geometry (int32 pairs, count 29 at +4, data at +8):
//           tach pivot + 11 points (0..10000 rpm), speedo pivot + 16 points (0..450 km/h)
// Digital dashboard (dsh04, Ford Indigo; NFS2SEN.EXE load 0x4657A0, draw 0x4644B0):
//   'dig0'..'dig9', 'digN', 'digR' 10x14 characters, 'digC' 4x4 degree sign, 'tach' 1x1 bar colour;
//   the 0x7C attachment has 6 points: rpm bar top-left / bottom-right, then the right edges (top y)
//   of the strings "%d\xB0" (62, coolant temperature, constant), "%d" (speed) and "%c" (gear,
//   "RN123456"[gear]); strings are right-aligned, one character width apart (NFS2SEN 0x464770).
// Car colour (NFS2SEN 0x465B1A -> 0x446A90 = NFS2SE.asm sub_458430): in dsh05 (Mustang) and in
// dsh07hd.fsh (Lotus GT1 hood humps 'ext0'/'ext1', drawn after 'dash') the palette entries with
// R < 0x56, G >= 0x80, B < 0x56 are recoloured with the player's car colour.
//
// Frame layout of a race frame (bumper view):
//   clear, sky, 3D scene; grClipWindow(486,40,636,110) + clear: rear-view mirror;
//   grClipWindow(0,0,640,480): HUD; grBufferSwap.
// The dashboard is drawn at the mirror's clip window (so the mirror covers it), else at the
// mid-frame full-screen clip; the HUD stays on top either way.
// F355 (dsh02) gear indicator: sprites 'r   ', 'n   ', '1   '..'6   ' at their header position,
// the one for the current gear is drawn (NFS2SEN load 0x465A0F, redraw 0x4655BF).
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
//   dword_512004 speed unit factor 16.16 (0x23CA5 mph, 0x39999 km/h)    [SEN 0x4DF364]
//   dword_51220C player index; dword_512270 player records (stride 0x40,
//                +0 car model, +0xC colour index)                       [SEN 0x4DF52C, 0x4DF590]

#ifdef NFS_CPP
	extern uint8_t *dword_4D5C74, *byte_4D5C7C;
	extern int32_t *dword_5128C8, *dword_540F28, *dword_51205C, *dword_51222C, *dword_512208;
	#define GAME_VAR(name) (name)
#else
	extern uint8_t dword_4D5C74, byte_4D5C7C;
	extern int32_t dword_5128C8, dword_540F28, dword_51205C, dword_51222C, dword_512208;
	extern int32_t dword_512004, dword_51220C, dword_512270;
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
	CAR_GEAR       = 0x2DA, // byte: 0 = R, 1 = N, 2.. = 1st..
	CAR_SPECS      = 0x2EC, // pointer; +0xF0 = rpm limit of the tachometer
	CAR_RPM        = 0x2F0,
};

enum { COCKPIT_DIGITS = 13 }; // dig0..dig9, digN, digR, digC
enum { COCKPIT_GEARS = 8 };   // F355: R, N, 1..6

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

typedef struct
{
	uint8_t *file;          // decompressed FSH, NULL = none
	uint32_t fileSize;
	uint32_t base[256];     // palette of the file, 0x00RRGGBB
	uint32_t palette[256];  // with the car colour applied
} CockpitFsh;

static struct
{
	int32_t loadedDash;   // dsh index whose file is in 'fsh', -1 = none
	int32_t failedDash;   // dsh index that could not be loaded (not retried), -1 = none
	CockpitFsh fsh, hood; // dshNN.qfs; dsh07hd.fsh (Lotus GT1 only)
	float uploadedGamma;  // gamma the textures were made for, 0 = not uploaded
	int32_t uploadedColour;
	CockpitSprite dash, wheels[COCKPIT_WHEEL_FRAMES], bits[2], hoodParts[2];
	CockpitSprite digits[COCKPIT_DIGITS], tachBar, gears[COCKPIT_GEARS];
	BOOL needles, digital;
	int32_t tach[12][2], speedo[17][2]; // pivot, then points
	int32_t lcd[6][2];                  // digital dash points (see top)

	// per frame
	uint32_t triangles, prevTriangles;
	BOOL shiftDecided, mirrorStarted, hudStarted, drawn;
	float shift;
} g_cockpit = { .loadedDash = -1, .failedDash = -1, .uploadedColour = -2 };

typedef struct
{
	BOOL show;
	int32_t dashIndex, steer, rpm, speed;
	int32_t gear, rpmLimit, speedFactor, colour;
	BOOL mirrored;
} CockpitState;

/* QFS / FSH */

static uint32_t cockpitRd32(const uint8_t *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }
static uint32_t cockpitRd16(const uint8_t *p) { return p[0] | (p[1] << 8); }

#ifndef NFS_CPP
// The game's own decompressor (NFS2SE.asm sub_49E8F0, Watcom registers: eax = packed data,
// edx = output; returns the size). It also knows EA's Huffman format "30 FB", used by
// dsh02.qfs (F355) and dsh09.qfs (Nazca C2).
extern void sub_49E8F0(void);
static uint32_t cockpitGameUnpack(const uint8_t *src, uint8_t *dst)
{
	uint32_t a = (uint32_t)(uintptr_t)src;
	__asm__ volatile("call _sub_49E8F0" : "+a"(a), "+d"(dst) : : "ebx", "ecx", "esi", "edi", "memory", "cc");
	return a;
}

// The game's car colour recolouring of a palette (NFS2SE.asm sub_458430, NFS2SEN 0x446A90;
// Watcom registers: eax unused, edx = colour index, ebx = R,G,B bytes, ecx = count). Entries
// with R < 0x56, G >= 0x80, B < 0x56 become shades of the colour (table dword_4D62C8).
extern void sub_458430(void);
static void cockpitGameRecolour(uint8_t *rgb, uint32_t count, int32_t colour)
{
	uint32_t a = 2, d = (uint32_t)colour, b = (uint32_t)(uintptr_t)rgb, c = count;
	__asm__ volatile("call _sub_458430" : "+a"(a), "+d"(d), "+b"(b), "+c"(c) : : "esi", "edi", "memory", "cc");
}
#endif

// RefPack (EA "QFS") decompression; returns a malloc'ed buffer.
static uint8_t *cockpitUnpack(const uint8_t *s, uint32_t srcSize, uint32_t *outSize)
{
	uint32_t size, sp = 5, dp = 0;
	uint8_t *d;
#ifndef NFS_CPP
	if (srcSize >= 5 && s[1] == 0xFB && (s[0] & 0xFE) != 0x10 && (s[0] & 0xF0) == 0x30)
	{
		size = ((uint32_t)s[2] << 16) | ((uint32_t)s[3] << 8) | s[4];
		d = (uint8_t *)malloc(size + 16);
		if (!d)
			return NULL;
		if (cockpitGameUnpack(s, d) == 0 || memcmp(d, "SHPI", 4))
		{
			free(d);
			return NULL;
		}
		*outSize = size;
		return d;
	}
#endif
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
static uint32_t cockpitFindEntryIn(const CockpitFsh *fsh, const char *name)
{
	uint32_t count, i;
	if (!fsh->file || fsh->fileSize < 16 || cockpitRd32(fsh->file) != 0x49504853 /* SHPI */)
		return 0;
	count = cockpitRd32(fsh->file + 8);
	for (i = 0; i < count && 16 + 8 * i + 8 <= fsh->fileSize; ++i)
	{
		const uint8_t *e = fsh->file + 16 + 8 * i;
		if (!memcmp(e, name, 4))
		{
			uint32_t offset = cockpitRd32(e + 4);
			return offset < fsh->fileSize ? offset : 0;
		}
	}
	return 0;
}

static uint32_t cockpitFindEntry(const char *name)
{
	return cockpitFindEntryIn(&g_cockpit.fsh, name);
}

static void cockpitFreeFsh(CockpitFsh *fsh)
{
	free(fsh->file);
	fsh->file = NULL;
	fsh->fileSize = 0;
}

// Reads a .qfs (RefPack / Huffman) or plain .fsh file and its palette (entry 'palName', code 0x2A).
static BOOL cockpitReadFsh(CockpitFsh *fsh, const char *name, const char *palName)
{
	char *path;
	FILE *f;
	long packedSize;
	uint8_t *packed;

	cockpitFreeFsh(fsh);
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

	if (packedSize >= 16 && !memcmp(packed, "SHPI", 4))
	{
		fsh->file = packed; // not compressed
		fsh->fileSize = (uint32_t)packedSize;
	}
	else
	{
		fsh->file = cockpitUnpack(packed, packedSize, &fsh->fileSize);
		free(packed);
		if (!fsh->file)
			return false;
	}

	memset(fsh->base, 0, sizeof(fsh->base));
	{
		uint32_t pal = cockpitFindEntryIn(fsh, palName), i;
		if (pal && fsh->file[pal] == 0x2A && pal + 16 + 4 * 256 <= fsh->fileSize)
		{
			for (i = 0; i < 256; ++i)
			{
				const uint8_t *c = fsh->file + pal + 16 + 4 * i;
				fsh->base[i] = ((uint32_t)c[2] << 16) | ((uint32_t)c[1] << 8) | c[0];
			}
		}
	}
	memcpy(fsh->palette, fsh->base, sizeof(fsh->palette));
	return true;
}

static BOOL cockpitLoadFile(int32_t dashIndex)
{
	char name[64];

	sprintf(name, ".\\gamedata\\dashhud\\pc\\dsh%02d.qfs", dashIndex);
	if (!cockpitReadFsh(&g_cockpit.fsh, name, "!pal") || !cockpitFindEntry("dash"))
	{
		fprintf(stderr, "Cockpit: dsh%02d.qfs is not a dashboard file\n", dashIndex);
		cockpitFreeFsh(&g_cockpit.fsh);
		return false;
	}
	cockpitFreeFsh(&g_cockpit.hood);
	if (dashIndex == 7)
	{
		sprintf(name, ".\\gamedata\\dashhud\\pc\\dsh%02dhd.fsh", dashIndex);
		if (!cockpitReadFsh(&g_cockpit.hood, name, "0000"))
			cockpitFreeFsh(&g_cockpit.hood); // dashboard without the hood
	}
	return true;
}

// Car colour placeholder (see top): the game's own recolouring when the colour is known, else
// a neutral grey with the same shading.
static void cockpitApplyColour(CockpitFsh *fsh, int32_t colour)
{
	uint32_t i;
	memcpy(fsh->palette, fsh->base, sizeof(fsh->palette));
#ifndef NFS_CPP
	if (colour >= 0)
	{
		uint8_t rgb[256 * 3];
		for (i = 0; i < 256; ++i)
		{
			rgb[3 * i + 0] = (uint8_t)(fsh->base[i] >> 16);
			rgb[3 * i + 1] = (uint8_t)(fsh->base[i] >> 8);
			rgb[3 * i + 2] = (uint8_t)fsh->base[i];
		}
		cockpitGameRecolour(rgb, 256, colour);
		for (i = 0; i < 256; ++i)
			fsh->palette[i] = ((uint32_t)rgb[3 * i] << 16) | ((uint32_t)rgb[3 * i + 1] << 8) | rgb[3 * i + 2];
		return;
	}
#endif
	(void)colour;
	for (i = 0; i < 256; ++i)
	{
		const uint32_t c = fsh->base[i], r = c >> 16, g = (c >> 8) & 0xFF, b = c & 0xFF;
		if (r < 0x56 && g >= 0x80 && b < 0x56)
		{
			const uint32_t grey = g * 28 / 100;
			fsh->palette[i] = (grey << 16) | (grey << 8) | grey;
		}
	}
}

// Attachment geometry (block of type 0x7C after the 'dash' image): needles, or the points of
// the digital dashboard (dsh04).
static void cockpitLoadNeedles(void)
{
	const uint8_t *file = g_cockpit.fsh.file;
	const uint32_t fileSize = g_cockpit.fsh.fileSize;
	uint32_t block = cockpitFindEntry("dash");
	int32_t guard, i;
	g_cockpit.needles = false;
	g_cockpit.digital = false;
	for (guard = 0; block && guard < 8; ++guard)
	{
		const uint32_t header = cockpitRd32(file + block), next = header >> 8;
		if ((header & 0xFF) == 0x7C)
		{
			const uint8_t *d = file + block + 8;
			const uint32_t count = cockpitRd32(file + block + 4);
			if (count == 6 && block + 8 + 6 * 8 <= fileSize)
			{
				for (i = 0; i < 6; ++i)
				{
					g_cockpit.lcd[i][0] = (int32_t)cockpitRd32(d + 8 * i);
					g_cockpit.lcd[i][1] = (int32_t)cockpitRd32(d + 8 * i + 4);
				}
				g_cockpit.digital = true;
				return;
			}
			if (count != 29 || block + 8 + 29 * 8 > fileSize)
				return; // unknown layout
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
		if (!next || block + next + 8 >= fileSize)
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
static void cockpitUploadSpriteFrom(const CockpitFsh *fsh, CockpitSprite *sprite, const char *name, BOOL useHeaderPosition)
{
	uint32_t entry = cockpitFindEntryIn(fsh, name);
	const uint8_t *pixels;
	uint32_t *rgba;
	int32_t w, h, x, y, keyIndex;

	cockpitDeleteSprite(sprite);
	if (!entry || entry + 16 > fsh->fileSize || fsh->file[entry] != 0x7B)
		return;
	w = (int32_t)cockpitRd16(fsh->file + entry + 4);
	h = (int32_t)cockpitRd16(fsh->file + entry + 6);
	if (w <= 0 || h <= 0 || entry + 16 + (uint32_t)(w * h) > fsh->fileSize)
		return;
	sprite->x = useHeaderPosition ? (int16_t)cockpitRd16(fsh->file + entry + 12) : 0;
	sprite->y = useHeaderPosition ? (int16_t)cockpitRd16(fsh->file + entry + 14) : 0;
	sprite->w = w;
	sprite->h = h;
	pixels = fsh->file + entry + 16;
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
				const uint32_t c = fsh->palette[idx];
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
	for (i = 0; i < COCKPIT_WHEEL_FRAMES; ++i)
		cockpitDeleteSprite(&g_cockpit.wheels[i]);
	cockpitDeleteSprite(&g_cockpit.bits[0]);
	cockpitDeleteSprite(&g_cockpit.bits[1]);
	cockpitDeleteSprite(&g_cockpit.hoodParts[0]);
	cockpitDeleteSprite(&g_cockpit.hoodParts[1]);
	for (i = 0; i < COCKPIT_DIGITS; ++i)
		cockpitDeleteSprite(&g_cockpit.digits[i]);
	cockpitDeleteSprite(&g_cockpit.tachBar);
	for (i = 0; i < COCKPIT_GEARS; ++i)
		cockpitDeleteSprite(&g_cockpit.gears[i]);
	g_cockpit.uploadedGamma = 0.0f;
}

static void cockpitUploadSprite(CockpitSprite *sprite, const char *name, BOOL useHeaderPosition)
{
	cockpitUploadSpriteFrom(&g_cockpit.fsh, sprite, name, useHeaderPosition);
}

static BOOL cockpitPrepare(int32_t dashIndex, int32_t colour)
{
	static const char *const digitNames[COCKPIT_DIGITS] = {
		"dig0", "dig1", "dig2", "dig3", "dig4", "dig5", "dig6", "dig7", "dig8", "dig9", "digN", "digR", "digC"
	};
	const float gamma = g_gammaValue > 0.0f ? g_gammaValue : 1.0f;
	int32_t i;
	if (g_cockpit.loadedDash == dashIndex && g_cockpit.uploadedGamma == gamma && g_cockpit.uploadedColour == colour)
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
	// Only these files are recoloured by the software renderer (green is real green elsewhere,
	// e.g. the Indigo's LCD).
	if (dashIndex == 5)
		cockpitApplyColour(&g_cockpit.fsh, colour);
	else
		memcpy(g_cockpit.fsh.palette, g_cockpit.fsh.base, sizeof(g_cockpit.fsh.palette));
	if (g_cockpit.hood.file)
		cockpitApplyColour(&g_cockpit.hood, colour);
	cockpitUploadSprite(&g_cockpit.dash, "dash", false);
	for (i = 0; i < COCKPIT_WHEEL_FRAMES; ++i)
		cockpitUploadSprite(&g_cockpit.wheels[i], g_wheelNames[i], true);
	cockpitUploadSprite(&g_cockpit.bits[0], "bit1", true);
	cockpitUploadSprite(&g_cockpit.bits[1], "bit2", true);
	cockpitLoadNeedles();
	if (g_cockpit.hood.file)
	{
		cockpitUploadSpriteFrom(&g_cockpit.hood, &g_cockpit.hoodParts[0], "ext0", true);
		cockpitUploadSpriteFrom(&g_cockpit.hood, &g_cockpit.hoodParts[1], "ext1", true);
	}
	else
	{
		cockpitDeleteSprite(&g_cockpit.hoodParts[0]);
		cockpitDeleteSprite(&g_cockpit.hoodParts[1]);
	}
	for (i = 0; i < COCKPIT_DIGITS; ++i)
	{
		if (g_cockpit.digital)
			cockpitUploadSprite(&g_cockpit.digits[i], digitNames[i], false);
		else
			cockpitDeleteSprite(&g_cockpit.digits[i]);
	}
	if (g_cockpit.digital)
		cockpitUploadSprite(&g_cockpit.tachBar, "tach", false);
	else
		cockpitDeleteSprite(&g_cockpit.tachBar);
	for (i = 0; i < COCKPIT_GEARS; ++i)
	{
		// F355 gear indicator (absent elsewhere: the upload leaves the sprite empty)
		char gearName[8];
		sprintf(gearName, "%c   ", "rn123456"[i]);
		cockpitUploadSprite(&g_cockpit.gears[i], gearName, true);
	}
	g_cockpit.uploadedGamma = gamma;
	g_cockpit.uploadedColour = colour;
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

	// diagnostics: NFS_DASH=N shows dashboard N on any car and in any camera
	static int32_t forced = -2;
	if (forced == -2)
	{
		const char *e = getenv("NFS_DASH");
		forced = (e && *e) ? atoi(e) : -1;
		if (forced >= 12)
			forced = -1;
	}

	car = *(uint8_t *const *)GAME_VAR(dword_4D5C74);
	model = forced >= 0 ? forced : *GAME_VAR(dword_51205C);
	if (!car || model < 0 || model >= 12 || (*GAME_VAR(byte_4D5C7C) != 1 && forced < 0))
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
	s->gear = car[CAR_GEAR];
	{
		const uint8_t *specs = *(const uint8_t *const *)(car + CAR_SPECS);
		s->rpmLimit = specs ? *(const int32_t *)(specs + 0xF0) : 0;
	}
	s->mirrored = *GAME_VAR(dword_51222C) != 0;
	s->colour = -1;
#ifndef NFS_CPP
	s->speedFactor = dword_512004;
	{
		const int32_t player = dword_51220C;
		if (player >= 0 && player < 8)
		{
			const int32_t colour = *(const int32_t *)((const uint8_t *)&dword_512270 + 0x40 * player + 0xC);
			if (colour >= 0 && colour < 0x5A)
				s->colour = colour;
		}
	}
#else
	s->speedFactor = 0x39999; // km/h
#endif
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

// Sprite image stretched over the rectangle x0,y0 - x1,y1.
static void cockpitDrawSpriteRect(const CockpitSprite *sprite, int32_t x0, int32_t y0, int32_t x1, int32_t y1)
{
	float xs[4], ys[4];
	static const float ss[4] = {0.0f, 1.0f, 1.0f, 0.0f}, ts[4] = {0.0f, 0.0f, 1.0f, 1.0f};
	if (!sprite->id || x1 <= x0 || y1 <= y0)
		return;
	xs[0] = xs[3] = (float)x0;
	xs[1] = xs[2] = (float)x1;
	ys[0] = ys[1] = (float)y0;
	ys[2] = ys[3] = (float)y1;
	glBindTexture(GL_TEXTURE_2D, sprite->id);
	cockpitQuad(xs, ys, ss, ts, NULL);
	drawTriangles();
}

static void cockpitDrawSprite(const CockpitSprite *sprite)
{
	cockpitDrawSpriteRect(sprite, sprite->x, sprite->y, sprite->x + sprite->w, sprite->y + sprite->h);
}

// Right-aligned string of dashboard characters ('0'..'9', 'N', 'R', 0xB0 degree sign), as
// NFS2SEN 0x464770: 'right' is the right edge, 'top' the top of every character.
static void cockpitDrawDigits(const char *text, int32_t right, int32_t top)
{
	int32_t i = (int32_t)strlen(text);
	while (--i >= 0)
	{
		const uint8_t ch = (uint8_t)text[i];
		const CockpitSprite *sprite;
		if (ch >= '0' && ch <= '9')
			sprite = &g_cockpit.digits[ch - '0'];
		else if (ch == 'N')
			sprite = &g_cockpit.digits[10];
		else if (ch == 'R')
			sprite = &g_cockpit.digits[11];
		else if (ch == 0xB0)
			sprite = &g_cockpit.digits[12];
		else
			continue;
		right -= sprite->w;
		cockpitDrawSpriteRect(sprite, right, top, right + sprite->w, top + sprite->h);
	}
}

// Digital dashboard (dsh04): rpm bar, then temperature, speed and gear (NFS2SEN 0x4644B0).
static void cockpitDrawDigital(const CockpitState *s)
{
	static const char gears[] = "RN123456";
	char text[16];
	const int32_t (*p)[2] = g_cockpit.lcd;
	const int32_t barWidth = p[1][0] - p[0][0];
	int32_t fill = 0, speed;

	if (s->rpmLimit > 0 && s->rpm > 0 && s->rpm < 0x100000)
		fill = s->rpm * barWidth / s->rpmLimit;
	if (fill > barWidth)
		fill = barWidth;
	if (fill > 0)
		cockpitDrawSpriteRect(&g_cockpit.tachBar, p[0][0], p[0][1], p[0][0] + fill, p[1][1]);

	if (s->gear >= 0 && s->gear < (int32_t)sizeof(gears) - 1)
	{
		text[0] = gears[s->gear];
		text[1] = '\0';
		cockpitDrawDigits(text, p[4][0], p[4][1]);
	}

	// 16.16 m/s × 16.16 unit factor -> whole mph or km/h
	speed = s->speed < 0 ? -s->speed : s->speed;
	speed = (int32_t)(((int64_t)speed * s->speedFactor) >> 32);
	sprintf(text, "%d", speed);
	cockpitDrawDigits(text, p[3][0], p[3][1]);

	sprintf(text, "%d\xB0", 62); // coolant temperature: a constant in the software renderer
	cockpitDrawDigits(text, p[2][0], p[2][1]);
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
	if (!cockpitPrepare(s.dashIndex, s.colour))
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
	cockpitDrawSprite(&g_cockpit.hoodParts[0]);
	cockpitDrawSprite(&g_cockpit.hoodParts[1]);
	if (g_cockpit.digital)
		cockpitDrawDigital(&s);
	if (s.gear >= 0 && s.gear < COCKPIT_GEARS)
		cockpitDrawSprite(&g_cockpit.gears[s.gear]);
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
	{
		// Rear-view mirror: the dashboard goes under it (the mirror's clear and 3D cover the
		// dashboard art where they overlap).
		if (!g_cockpit.mirrorStarted && g_cockpit.triangles > COCKPIT_RACE_TRIANGLES)
			cockpitDraw();
		g_cockpit.mirrorStarted = true;
	}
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
