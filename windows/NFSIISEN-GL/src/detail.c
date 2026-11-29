// Draw distance and car level of detail (NFS2SEN.EXE 1.4.0 / NFS2SEN-GL.EXE), shared by DDNGL.dll
// and ddnfs.dll. No CRT. The exe keeps these limits as 32-bit immediates (16.16 fixed point, metres);
// the in-game "car detail" / "view distance" options only scale down from them. We rewrite the
// immediates once at startup, before a race loads. Every site is checked against its original bytes.
//
// Sites (see ADDRESSES.md, "LOD e distância de desenho"):
//   view init (0x43551C, switch on the view type): case 0 = one player, cases 1-2 = split screen views
//   view distance option (0x434F60): split path first, then one player
//   car LOD setup (0x459FC0): high model distance (one player / split)
// Split screen views get the one player values at every level, like zaps' nfs2se.exe
// ("fix view distance for split screen"); the originals were 400/440/60/92 m and 700 polygons.
#include <windows.h>
#include <stdint.h>
#include "detail.h"

#define M(x) ((uint32_t)((x) * 65536.0))

enum { F_FAR, F_RADIUS, F_HIGH, F_MEDIUM, F_POLYS, F_B8, F_CAR, F_CARSPLIT, F_COUNT };

// low, medium (original 3dfx), high, maximum
static const uint32_t kLevels[4][F_COUNT] =
{
    { M(350),  M(350),  M(60),   M(90),   1200, 42, M(10),  M(7.5)   },
    { M(500),  M(500),  M(110),  M(150),  2000, 42, M(25),  M(18.75) },
    { M(750),  M(750),  M(300),  M(450),  4000, 42, M(60),  M(45)    },
    { M(1000), M(1000), M(1000), M(1000), 8000, 42, M(200), M(150)   },
};

typedef struct
{
    uint32_t addr;      // address of the 32-bit immediate
    uint32_t orig;      // value in NFS2SEN.EXE 1.4.0
    int field;
} DetailSite;

static const DetailSite kSites[] =
{
    { 0x0045A004u, M(15.0),  F_CAR      },   // car high model (NFS2SEN: 15 m, 3dfx: 25 m)
    { 0x0045A0F0u, M(11.25), F_CARSPLIT },
    { 0x00434F6Bu, M(440.0), F_RADIUS   },   // view distance option, split screen
    { 0x00434F8Au, M(60.0),  F_HIGH     },
    { 0x00434FB0u, M(92.0),  F_MEDIUM   },
    { 0x00434FD8u, M(500.0), F_RADIUS   },   // view distance option, one player
    { 0x00434FF2u, M(110.0), F_HIGH     },
    { 0x00435013u, M(150.0), F_MEDIUM   },
    { 0x00435522u, M(500.0), F_FAR      },   // view init, one player (+A4 .. +B4)
    { 0x0043552Cu, M(500.0), F_RADIUS   },
    { 0x00435536u, M(110.0), F_HIGH     },
    { 0x00435540u, M(150.0), F_MEDIUM   },
    { 0x0043554Au, 2000u,    F_POLYS    },
    { 0x00435593u, M(400.0), F_FAR      },   // view init, split screen views (+A4 .. +B8)
    { 0x0043559Du, M(440.0), F_RADIUS   },
    { 0x004355A7u, M(60.0),  F_HIGH     },
    { 0x004355B1u, M(92.0),  F_MEDIUM   },
    { 0x004355BBu, 700u,     F_POLYS    },
    { 0x004355C5u, 24u,      F_B8       },
};

static const char *findKey(const char *text, const char *key)
{
    int n = 0;
    while (key[n])
        ++n;
    for (const char *p = text; *p; ++p)
    {
        if (p != text && p[-1] != '\n')
            continue;
        int i = 0;
        while (i < n && p[i] == key[i])
            ++i;
        if (i == n)
            return p + n;
    }
    return NULL;
}

// CarDetailDistance=metres (1..1000): distance of the detailed car model, apart from the level's track
// distances (0 / missing = the level's value). Near (15-25 m): the AI cars ahead use the simple model, stable;
// far: more detail, but the software renderer's back-to-front sort flickers on the detailed model's overlay
// layers (tail panel and lamps in pieces, holes showing the asphalt), as in the original game.
static int s_carMetres;

int detailParseLevel(const char *text)
{
    if (!text)
        return DETAIL_MAX;
    s_carMetres = 0;
    const char *c = findKey(text, "CarDetailDistance=");
    if (c)
    {
        int m = 0;
        while (*c >= '0' && *c <= '9' && m < 100000)
            m = m * 10 + (*c++ - '0');
        if (m >= 1 && m <= 1000)
            s_carMetres = m;
    }
    const char *v = findKey(text, "DetailLevel=");
    if (v && *v >= '0' && *v <= '3')
        return *v - '0';
    v = findKey(text, "HighDetail=");
    if (v)
        return *v == '0' ? DETAIL_MEDIUM : DETAIL_MAX;
    return DETAIL_MAX;
}

void detailInstall(int level, void (*log)(const char *fmt, ...))
{
    static int done;
    if (done)
        return;
    done = 1;
    if (level < 0 || level > 3)
        level = DETAIL_MAX;
    const int n = (int)(sizeof(kSites) / sizeof(kSites[0]));
    for (int i = 0; i < n; ++i)
    {
        uint32_t cur = *(volatile uint32_t *)(uintptr_t)kSites[i].addr;
        if (cur != kSites[i].orig)
        {
            if (log)
                log("detail: unexpected value 0x%08x at 0x%08x: wrong exe, nothing patched", cur, kSites[i].addr);
            return;
        }
    }
    for (int i = 0; i < n; ++i)
    {
        DWORD old;
        void *p = (void *)(uintptr_t)kSites[i].addr;
        if (!VirtualProtect(p, 4, PAGE_EXECUTE_READWRITE, &old))
            continue;
        uint32_t value = kLevels[level][kSites[i].field];
        if (s_carMetres && kSites[i].field == F_CAR)
            value = (uint32_t)s_carMetres * 65536u;
        else if (s_carMetres && kSites[i].field == F_CARSPLIT)
            value = (uint32_t)s_carMetres * 49152u;   // 3/4, like the table
        *(volatile uint32_t *)p = value;
        VirtualProtect(p, 4, old, &old);
    }
    FlushInstructionCache(GetCurrentProcess(), NULL, 0);
    if (log)
        log("detail: DetailLevel=%d (0 low, 1 original, 2 high, 3 max), split screen = one player values; detailed car %d m%s",
            level, s_carMetres ? s_carMetres : (int)(kLevels[level][F_CAR] >> 16), s_carMetres ? " (CarDetailDistance)" : "");
}
