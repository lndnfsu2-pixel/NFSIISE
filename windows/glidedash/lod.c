// Car LOD and track draw distance for NFS2SEA.EXE, written into the game's code when the proxy
// loads. glidedash.txt: DetailLevel=0..3 (0 low, 1 medium = original 3dfx values, 2 high, 3 maximum);
// the older HighDetail=0|1 is read as 1|3. Missing = 3.
// The same four levels exist in nfs2se.exe (NFSIISE src/Wrapper.c) and in NFS2SEN.EXE / NFS2SEN-GL.EXE
// (NFSIISEN-GL src/detail.c): keep the tables equal.
// Split screen views get the one player values at every level, like zaps' nfs2se.exe
// (the originals were 400/440/60/92 m and 700 polygons).
// Each place is the 32-bit immediate of an instruction (16.16 metres); the original value is
// checked before writing, so a different exe is left untouched.
#include <windows.h>
#include "dash.h"

#define M(m) ((unsigned)((m) * 65536.0))

enum { F_FAR, F_RADIUS, F_HIGH, F_MEDIUM, F_POLYS, F_B8, F_CAR, F_CARSPLIT, F_COUNT };

// low, medium (original), high, maximum
static const unsigned kLevels[4][F_COUNT] = {
    { M(350),  M(350),  M(60),   M(90),   1200, 42, M(10),  M(7.5)   },
    { M(500),  M(500),  M(110),  M(150),  2000, 42, M(25),  M(18.75) },
    { M(750),  M(750),  M(300),  M(450),  4000, 42, M(60),  M(45)    },
    { M(1000), M(1000), M(1000), M(1000), 8000, 42, M(200), M(150)   },
};

static const struct { unsigned rva, original; int field; } kSites[] = {
    { 0x6AD55, M(25),    F_CAR      },   // car high model distance (mov edx, imm; VA 0x46AD55)
    { 0x6AD75, M(18.75), F_CARSPLIT },
    { 0x44AEB, M(440),   F_RADIUS   },   // view distance option, split screen
    { 0x44B0A, M(60),    F_HIGH     },
    { 0x44B30, M(92),    F_MEDIUM   },
    { 0x44B58, M(500),   F_RADIUS   },   // view distance option, one player
    { 0x44B72, M(110),   F_HIGH     },
    { 0x44B93, M(150),   F_MEDIUM   },
    { 0x450A2, M(500),   F_FAR      },   // view init, one player (+A4 .. +B4)
    { 0x450AC, M(500),   F_RADIUS   },
    { 0x450B6, M(110),   F_HIGH     },
    { 0x450C0, M(150),   F_MEDIUM   },
    { 0x450CA, 2000,     F_POLYS    },
    { 0x45113, M(400),   F_FAR      },   // view init, split screen views (+A4 .. +B8)
    { 0x4511D, M(440),   F_RADIUS   },
    { 0x45127, M(60),    F_HIGH     },
    { 0x45131, M(92),    F_MEDIUM   },
    { 0x4513B, 700,      F_POLYS    },
    { 0x45145, 24,       F_B8       },
};

void lodApply(void)
{
    int level = dashConfig("DetailLevel", -1);
    if (level < 0 || level > 3)
        level = dashConfig("HighDetail", 1) ? 3 : 1;
    unsigned char* base = (unsigned char*)GetModuleHandleA(NULL);
    const int count = sizeof(kSites) / sizeof(kSites[0]);
    for (int i = 0; i < count; ++i)                      // all or nothing
    {
        unsigned current;
        SIZE_T got = 0;
        if (!ReadProcessMemory(GetCurrentProcess(), base + kSites[i].rva, &current, 4, &got) || got != 4)
            current = 0;
        int ok = current == kSites[i].original;
        for (int l = 0; l < 4 && !ok; ++l)               // DLL loaded again: any level's value
            ok = current == kLevels[l][kSites[i].field];
        if (!ok)
        {
            dashLogf("lod: unexpected value at %x: not NFS2SEA.EXE, nothing changed", kSites[i].rva);
            return;
        }
    }
    for (int i = 0; i < count; ++i)
    {
        unsigned* p = (unsigned*)(base + kSites[i].rva);
        DWORD old;
        if (VirtualProtect(p, 4, PAGE_EXECUTE_READWRITE, &old))
        {
            *p = kLevels[level][kSites[i].field];
            VirtualProtect(p, 4, old, &old);
        }
    }
    FlushInstructionCache(GetCurrentProcess(), base, 0x100000);
    dashLogf("lod: DetailLevel=%d (0 low, 1 original, 2 high, 3 max), split screen = one player values", level);
}
