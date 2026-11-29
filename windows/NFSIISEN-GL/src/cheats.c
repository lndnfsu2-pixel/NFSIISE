// "Cheats from file" (see cheats.h). No C runtime: kernel32 only (CreateFileA/ReadFile/WriteFile).
//
// cheats.txt, next to the exe (Key=Value, ';' or '#' comments, keys case-insensitive, missing = off):
//   PIONEER SLIP MAD RAIN CHASE KCJONES ROADRAGE RUSHHOUR SLOT HOLLYWOOD BOMBER FZR2000 TOMBSTONE = 0|1
//   SPECIAL = none | madland | schoolzone | vip | rexhour | go18 .. go51
//   TRAFFIC = 0 (game rules) | 1 (traffic in every mode, also full grid) | 2 (never); see trafficSet
//
// What the game's cheat routine (SEA 0x404E34, SEN 0x404E04, asm sub_404E44; typed letters matched
// against a table of 17 codes, jump table SEA 0x404DF0 / SEN 0x404DC0) writes, replicated here:
//   BOMBER/TOMBSTONE/FZR2000  cfg+0x1D = max(cur, 1/2/3) (the game also selects car 0x0C/0D/0E in
//                             cfg+0x1F: not done, the cars only become selectable)
//   HOLLYWOOD                 cfg+0x1C |= 1 (the game also sets the track cfg+0x10 = 7 and rebuilds the
//                             track list, SEA 0x40EB00: not done; the main menu rebuilds it itself)
//   SLOT                      cfg+0x1E = 1 and a one-shot dword = 1 (read by car select)
//   PIONEER SLIP MAD RAIN CHASE KCJONES RUSHHOUR ROADRAGE   dword = 1 (MAD/KCJONES: SEA only,
//                             RAIN: SEN only; the code is matched but does nothing in the other exe)
//   RAIN in the 3dfx exes (not the game's cheat, which is a no-op there): the 3dfx rain is a track
//                             feature from a static table of 9 entries x 24 bytes (SEA 0x4D3220, asm
//                             byte_4D5404, indexed by track id: 0 oval/Proving Grounds, 1 oz, 2 last,
//                             3 nort, 4 pac, 5 med, 6 myst, 7 mono): +0 type (0 none, 1 rain, 2 snow,
//                             3/4 other DRPn/SPLn sprites of GAMEDATA\TRACKS\SE\SKY.FSH), +2/+4/+6
//                             section start/end/ramp (all 0 = whole track), +8..+0x14 time fade window.
//                             Read when the track loads (SEA 0x436261, asm sub_437D10), so writing it in
//                             the main menu works. RAIN=1: type 0 and type 1 entries become type 1 over
//                             the whole track (time window kept); other types and RAIN=0 = original.
//   GOnn (18..51)             both override bytes = nn; 18 22 24 25 29 30 32 become 20
//   REXHOUR                   override 0x2B + RUSHHOUR flag
//   MADLAND/SCHOOLZONE/VIP    override 0x2A/0x14/0x23 + RUSHHOUR flag + PIONEER flag
// (the game also plays a sound, and PIONEER shows a message: not done.)
// cfg = the config.dat block (saved on frontend exit, so cfg writes persist). The RAM flags and
// override bytes are cleared at every frontend start, so everything is written again each frame
// while the main menu runs: its idle timer (SEA 0x4E3914, SEN 0x4D4914, asm dword_4E5914) is zeroed
// when the menu starts and grows at every menu poll. Gate of the game's routine: cfg+9 <= 1 and
// cfg+0xA == 0 (same here).
#ifdef _WIN32
#include <windows.h>
#else
// Linux/macOS (nfs2se built with compile_nfs): the few kernel32 calls used below, on POSIX.
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <time.h>
#include <sys/mman.h>
typedef uint32_t DWORD;
typedef long LONG;
typedef intptr_t HANDLE;
#define MAX_PATH 4096
#define INVALID_HANDLE_VALUE ((HANDLE)-1)
#define GENERIC_READ 1
#define FILE_APPEND_DATA 2
#define CHEATS_POSIX_RWX (PROT_READ | PROT_WRITE | PROT_EXEC)
static DWORD GetModuleFileNameA(void *m, char *path, DWORD size)
{
    (void)m;
    ssize_t n = readlink("/proc/self/exe", path, size - 1);
    if (n <= 0)
    {
        path[0] = '.'; path[1] = '/';   // fall back to the current directory (game folder)
        n = 2;
    }
    path[n] = 0;
    return (DWORD)n;
}
static HANDLE cheatsOpen(const char *path, int mode)
{
    int fd = mode == FILE_APPEND_DATA ? open(path, O_WRONLY | O_APPEND | O_CREAT, 0644) : open(path, O_RDONLY);
    return fd < 0 ? INVALID_HANDLE_VALUE : (HANDLE)fd;
}
#define CreateFileA(p, mode, share, sa, disp, fl, t) cheatsOpen(p, mode)
static int ReadFile(HANDLE f, void *b, DWORD n, DWORD *got, void *o)
{
    (void)o;
    ssize_t r = read((int)f, b, n);
    *got = r > 0 ? (DWORD)r : 0;
    return r >= 0;
}
static int WriteFile(HANDLE f, const void *b, DWORD n, DWORD *w, void *o)
{
    (void)o;
    ssize_t r = write((int)f, b, n);
    *w = r > 0 ? (DWORD)r : 0;
    return r >= 0;
}
#define CloseHandle(f) close((int)(f))
#define lstrlenA(t) ((int)strlen(t))
static DWORD GetTickCount(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (DWORD)(ts.tv_sec * 1000u + ts.tv_nsec / 1000000u);
}
#define GetModuleHandleA(m) ((void *)0x400000u)   // only checked when sigAddr != 0 (Windows exes)
#define PAGE_EXECUTE_READWRITE CHEATS_POSIX_RWX
static int VirtualProtect(void *at, size_t n, int prot, DWORD *old)
{
    long pg = sysconf(_SC_PAGESIZE);
    uintptr_t a = (uintptr_t)at & ~(uintptr_t)(pg - 1);
    size_t len = ((uintptr_t)at + n) - a;
    // the code stays writable afterwards: restoring needs the original flags, which POSIX does not
    // report; the asm text of nfs2se is ours, so RWX there is harmless
    *old = (DWORD)prot;
    return mprotect((void *)a, len, prot) == 0;
}
#define MEM_COMMIT 0
#define MEM_RESERVE 0
static void *VirtualAlloc(void *at, size_t n, int type, int prot)
{
    (void)at; (void)type;
    void *p = mmap(NULL, n, prot, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    return p == MAP_FAILED ? NULL : p;
}
#define FlushInstructionCache(p, a, n) ((void)0)   // x86: coherent
#define GetCurrentProcess() 0
#define InterlockedExchange(p, v) __sync_lock_test_and_set((p), (v))
#endif
#include "cheats.h"

#define P8(a)  ((volatile uint8_t *)(uintptr_t)(a))
#define P32(a) ((volatile uint32_t *)(uintptr_t)(a))

// Start of the cheat routine (same bytes in both, except the cfg+9 / cfg+0xA addresses).
static const uint8_t kSigSEA[] = {
    0x53,0x51,0x52,0x56,0x57,0x55,0x89,0xC5,0x85,0xC0,0x0F,0x84,0x8F,0x00,0x00,0x00,
    0x8A,0x25,0x79,0x0B,0x51,0x00,0x84,0xE4,0x74,0x09,0x80,0xFC,0x01,0x0F,0x85,0x7C,
    0x00,0x00,0x00,0x80,0x3D,0x7A,0x0B,0x51,0x00,0x00,0x0F,0x85,0x6F,0x00,0x00,0x00 };
static const uint8_t kSigSEN[] = {
    0x53,0x51,0x52,0x56,0x57,0x55,0x89,0xC5,0x85,0xC0,0x0F,0x84,0x8F,0x00,0x00,0x00,
    0x8A,0x25,0xC9,0x00,0x4E,0x00,0x84,0xE4,0x74,0x09,0x80,0xFC,0x01,0x0F,0x85,0x7C,
    0x00,0x00,0x00,0x80,0x3D,0xCA,0x00,0x4E,0x00,0x00,0x0F,0x85,0x6F,0x00,0x00,0x00 };
// "mov [timer], ebx" where the main menu handler zeroes the timer (SEA 0x40D3FF, SEN 0x40D60F)
static const uint8_t kSig2SEA[] = { 0x89,0x1D,0x14,0x39,0x4E,0x00 };
static const uint8_t kSig2SEN[] = { 0x89,0x1D,0x14,0x49,0x4D,0x00 };

const CheatAddrs cheatsSEA =
{
    "NFS2SEA", 0x404E34u, kSigSEA, sizeof(kSigSEA), 0x40D3FFu, kSig2SEA, sizeof(kSig2SEA),
    P8(0x510B79), P8(0x510B7A), P8(0x510B8C), P8(0x510B8D), P8(0x510B8E),
    P32(0x4E3914), P32(0x4CFFA8), P8(0x4CFEF4), P8(0x4CFEF5),
    { P32(0x4E3508), P32(0x4E3514), P32(0x4E350C), NULL, P32(0x4E34F8),
      P32(0x4E3504), P32(0x4E34FC), P32(0x4E3500) },
    P8(0x4D3220),
    0x40625Au, 0x4062E5u
};

const CheatAddrs cheatsSEN =
{
    "NFS2SEN", 0x404E04u, kSigSEN, sizeof(kSigSEN), 0x40D60Fu, kSig2SEN, sizeof(kSig2SEN),
    P8(0x4E00C9), P8(0x4E00CA), P8(0x4E00DC), P8(0x4E00DD), P8(0x4E00DE),
    P32(0x4D4914), P32(0x4C1E84), P8(0x4C1DD0), P8(0x4C1DD1),
    { P32(0x4D4500), P32(0x4D4514), NULL, P32(0x4D450C), P32(0x4D44F8),
      NULL, P32(0x4D4504), P32(0x4D4510) },
    NULL,  // no weather table: the software rain is the RAIN flag above
    0x4065BAu, 0x406645u
};

enum
{
    K_PIONEER, K_SLIP, K_MAD, K_RAIN, K_CHASE, K_KCJONES, K_RUSHHOUR, K_ROADRAGE,  // = CHEAT_FLAG_*
    K_SLOT, K_HOLLYWOOD, K_BOMBER, K_FZR2000, K_TOMBSTONE, K_COUNT
};
static const char *const kKeys[K_COUNT] =
{
    "PIONEER", "SLIP", "MAD", "RAIN", "CHASE", "KCJONES", "RUSHHOUR", "ROADRAGE",
    "SLOT", "HOLLYWOOD", "BOMBER", "FZR2000", "TOMBSTONE"
};

enum { SP_NONE, SP_MADLAND, SP_SCHOOLZONE, SP_VIP, SP_REXHOUR, SP_GO };

static struct
{
    const CheatAddrs *a;
    void (*log)(const char *fmt, ...);
    int state;            // 0 = not checked, 1 = enabled, -1 = disabled
    int on[K_COUNT];
    int special, goCar;   // SP_*, override byte for SP_GO
    int any;              // something to write
    uint32_t lastTimer;
    DWORD lastChange;
    int active, entries;
    int weatherOk;        // weather table matched (kWeather0) and saved in weatherOrig
    int weatherOn;        // what is in the table now
    int traffic;          // TRAFFIC= 0 game rules, 1 every mode, 2 never
} s;

// --- 3dfx weather table (RAIN) -----------------------------------------------------------------
enum { WEATHER_TRACKS = 9, WEATHER_SIZE = 24 };
static uint8_t weatherOrig[WEATHER_TRACKS * WEATHER_SIZE];
// entry 0 (Proving Grounds: rain over the whole track, fade window 0xF00..0x17C0) and entry 1 (none)
static const uint8_t kWeather0[2 * WEATHER_SIZE] = {
    1,0, 0,0, 0,0, 0,0, 0x00,0x0F,0,0, 0xC0,0x12,0,0, 0x00,0x14,0,0, 0xC0,0x17,0,0,
    0,0, 0,0, 0,0, 0,0, 0,0,0,0, 0,0,0,0, 0,0,0,0, 0,0,0,0 };

static void weatherInit(void)
{
    unsigned i;
    volatile uint8_t *w = s.a->weather;
    if (!w)
        return;
    for (i = 0; i < sizeof(kWeather0); ++i)
        if (w[i] != kWeather0[i])
            return;
    for (i = 0; i < sizeof(weatherOrig); ++i)
        weatherOrig[i] = w[i];
    s.weatherOk = 1;
}

static void weatherSet(int on)
{
    int t;
    unsigned i;
    if (!s.weatherOk || s.weatherOn == on)
        return;
    s.weatherOn = on;
    for (t = 0; t < WEATHER_TRACKS; ++t)
    {
        volatile uint8_t *e = s.a->weather + t * WEATHER_SIZE;
        const uint8_t *o = weatherOrig + t * WEATHER_SIZE;
        for (i = 0; i < WEATHER_SIZE; ++i)
            e[i] = o[i];
        if (on)                      // every track, also over its own effect (types 2/3/4)
        {
            e[0] = 1;                // rain
            for (i = 2; i < 8; ++i)  // section start/end/ramp = 0: whole track
                e[i] = 0;
        }
    }
}

// --- TRAFFIC= (race builder patch) ------------------------------------------------------------
// The race builder (SEA 0x405DE4.., SEN 0x406144.., asm sub_405DD4) adds traffic cars only when
//   cfg+0x58 == 0 (opponents menu "traffic" on) && cfg+0x56 != 2 (opponents number not "full grid")
//   && cfg+0xA == 0 (race type single race) && cfg+0x10 != 0 (track not Proving Grounds)
// then 4 cars (RUSHHOUR: 11, 10 with an opponent, -1 in split screen: always 12 cars in total).
// TRAFFIC=1: the first three tests become NOPs (traffic in every mode, menu setting ignored, the
//   game greys it out with full grid / tournament / knockout) and the loop is capped at 12 cars
//   in total (full grid = 8 racers + 4 traffic, knockout 9 + 3, RUSHHOUR 12 - racers).
// TRAFFIC=2: no traffic at all. TRAFFIC=0 / missing: original bytes. Proving Grounds stays without.
enum { TR_TEST_LEN = 34, TR_LOOP_LEN = 10, TR_MAX_CARS = 12 };
static struct
{
    int ok;                 // 1 = bytes matched, -1 = not found, 0 = not checked
    int mode;               // what is in the code now
    uint8_t test[TR_TEST_LEN], loop[TR_LOOP_LEN];
    uint8_t *stub;
} tr;

static void logLine(const char *text);

static int trafficMatch(const uint8_t *t, const uint8_t *l)
{
    return t[0] == 0x84 && t[1] == 0xC0 && t[2] == 0x0F && t[3] == 0x85 &&               // test al,al; jnz
           t[8] == 0x80 && t[9] == 0x3D && t[14] == 2 && t[15] == 0x0F && t[16] == 0x84 &&  // cmp [],2; jz
           t[21] == 0x80 && t[22] == 0x3D && t[27] == 0 && t[28] == 0x0F && t[29] == 0x85 && // cmp [],0; jnz
           t[34] == 0x80 && t[35] == 0x3D &&                                              // cmp [track],0
           l[0] == 0x31 && l[1] == 0xDB && l[2] == 0x85 && l[3] == 0xFF && l[4] == 0x0F && l[5] == 0x8E;
}

static int32_t rel32(const uint8_t *p) { return (int32_t)(p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24); }
static void putRel(uint8_t *p, uintptr_t from, uintptr_t to)
{
    uint32_t r = (uint32_t)(to - from);
    p[0] = (uint8_t)r; p[1] = (uint8_t)(r >> 8); p[2] = (uint8_t)(r >> 16); p[3] = (uint8_t)(r >> 24);
}

static void codeWrite(uintptr_t at, const uint8_t *b, unsigned n)
{
    DWORD old;
    unsigned i;
    if (!VirtualProtect((void *)at, n, PAGE_EXECUTE_READWRITE, &old))
        return;
    for (i = 0; i < n; ++i)
        ((volatile uint8_t *)at)[i] = b[i];
    VirtualProtect((void *)at, n, old, &old);
    FlushInstructionCache(GetCurrentProcess(), (void *)at, n);
}

static void trafficSet(int mode)
{
    unsigned i;
    const CheatAddrs *a = s.a;
    if (!a->trafficTest || !a->trafficLoop || tr.ok < 0)
        return;
    if (!tr.ok)
    {
        const uint8_t *t = (const uint8_t *)a->trafficTest, *l = (const uint8_t *)a->trafficLoop;
        if (!trafficMatch(t, l) || t[2 + 6 + rel32(t + 4)] != 0xC7)    // skip target: mov dword [ecx],0Dh
        {
            tr.ok = -1;
            logLine("cheats: traffic code not found, TRAFFIC disabled");
            return;
        }
        for (i = 0; i < TR_TEST_LEN; ++i) tr.test[i] = t[i];
        for (i = 0; i < TR_LOOP_LEN; ++i) tr.loop[i] = l[i];
        tr.ok = 1;
    }
    if (mode == tr.mode)
        return;
    uintptr_t skip = a->trafficTest + 8 + (uintptr_t)rel32(tr.test + 4);
    uint8_t t[TR_TEST_LEN], l[TR_LOOP_LEN];
    for (i = 0; i < TR_TEST_LEN; ++i) t[i] = tr.test[i];
    for (i = 0; i < TR_LOOP_LEN; ++i) l[i] = tr.loop[i];
    if (mode == 1)
    {
        if (!tr.stub)
        {
            tr.stub = (uint8_t *)VirtualAlloc(NULL, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
            if (!tr.stub)
                return;
            static const uint8_t k[] = {
                0xB8, TR_MAX_CARS, 0, 0, 0,     // mov eax, 12
                0x29, 0xF0,                     // sub eax, esi      (esi = cars added so far)
                0x39, 0xC7,                     // cmp edi, eax
                0x7E, 0x02,                     // jle +2
                0x89, 0xC7,                     // mov edi, eax      (traffic = min(traffic, 12 - cars))
                0x31, 0xDB,                     // xor ebx, ebx      (original loop entry)
                0x85, 0xFF,                     // test edi, edi
                0x0F, 0x8E, 0, 0, 0, 0,         // jle skip
                0xE9, 0, 0, 0, 0 };             // jmp loop body
            for (i = 0; i < sizeof(k); ++i)
                tr.stub[i] = k[i];
            putRel(tr.stub + 19, (uintptr_t)tr.stub + 23, skip);
            putRel(tr.stub + 24, (uintptr_t)tr.stub + 28, a->trafficLoop + TR_LOOP_LEN);
            FlushInstructionCache(GetCurrentProcess(), tr.stub, 64);
        }
        for (i = 2; i < TR_TEST_LEN; ++i)                  // keep test al,al; NOP the three checks
            t[i] = 0x90;
        l[0] = 0xE9;                                       // jmp stub
        putRel(l + 1, a->trafficLoop + 5, (uintptr_t)tr.stub);
        for (i = 5; i < TR_LOOP_LEN; ++i)
            l[i] = 0x90;
    }
    else if (mode == 2)
    {
        t[2] = 0xE9;                                       // jnz skip -> jmp skip
        putRel(t + 3, a->trafficTest + 7, skip);
        t[7] = 0x90;
    }
    codeWrite(a->trafficTest, t, TR_TEST_LEN);
    codeWrite(a->trafficLoop, l, TR_LOOP_LEN);
    tr.mode = mode;
}

// --- small string helpers (no CRT) ---------------------------------------------------------
static char up(char c) { return (c >= 'a' && c <= 'z') ? (char)(c - 32) : c; }

static int keyIs(const char *p, int n, const char *key)
{
    int i = 0;
    for (; i < n && key[i]; ++i)
        if (up(p[i]) != key[i])
            return 0;
    return i == n && !key[i];
}

static char *put(char *d, char *end, const char *t)
{
    while (*t && d < end)
        *d++ = *t++;
    return d;
}

static char *putNum(char *d, char *end, unsigned v)
{
    char t[12];
    int n = 0;
    do t[n++] = (char)('0' + v % 10); while ((v /= 10) && n < 11);
    while (n && d < end)
        *d++ = t[--n];
    return d;
}

static void logLine(const char *text)
{
    int i;
    if (s.log)
    {
        s.log("%s", text);
        return;
    }
    char path[MAX_PATH + 16];
    DWORD n = GetModuleFileNameA(NULL, path, MAX_PATH);
    while (n && path[n - 1] != '\\' && path[n - 1] != '/')
        --n;
    const char *name = "cheats.log";
    for (i = 0; name[i]; ++i)
        path[n++] = name[i];
    path[n] = 0;
    HANDLE f = CreateFileA(path, FILE_APPEND_DATA, FILE_SHARE_READ, NULL, OPEN_ALWAYS, 0, NULL);
    if (f == INVALID_HANDLE_VALUE)
        return;
    DWORD w;
    WriteFile(f, text, (DWORD)lstrlenA(text), &w, NULL);
    WriteFile(f, "\r\n", 2, &w, NULL);
    CloseHandle(f);
}

// --- cheats.txt -------------------------------------------------------------------------------
static void parseLine(const char *p, const char *e)
{
    int i, j;
    while (p < e && (*p == ' ' || *p == '\t'))
        ++p;
    const char *k = p;
    while (p < e && *p != '=' && *p != ' ' && *p != '\t')
        ++p;
    int kn = (int)(p - k);
    while (p < e && (*p == ' ' || *p == '\t'))
        ++p;
    if (!kn || p >= e || *p != '=')
        return;
    ++p;
    while (p < e && (*p == ' ' || *p == '\t'))
        ++p;
    const char *v = p;
    while (p < e && *p != ' ' && *p != '\t')
        ++p;
    int vn = (int)(p - v);

    if (keyIs(k, kn, "TRAFFIC"))
    {
        s.traffic = (vn >= 1 && v[0] >= '0' && v[0] <= '2') ? v[0] - '0' : 0;
        return;
    }
    if (keyIs(k, kn, "SPECIAL"))
    {
        s.special = SP_NONE;
        if (keyIs(v, vn, "MADLAND")) s.special = SP_MADLAND;
        else if (keyIs(v, vn, "SCHOOLZONE")) s.special = SP_SCHOOLZONE;
        else if (keyIs(v, vn, "VIP")) s.special = SP_VIP;
        else if (keyIs(v, vn, "REXHOUR")) s.special = SP_REXHOUR;
        else if (vn == 4 && up(v[0]) == 'G' && up(v[1]) == 'O' &&
                 v[2] >= '0' && v[2] <= '9' && v[3] >= '0' && v[3] <= '9')
        {
            int n = (v[2] - '0') * 10 + (v[3] - '0');
            if (n >= 18 && n <= 51)
            {
                // same table as the game's GOnn handler
                if (n == 18 || n == 22 || n == 24 || n == 25 || n == 29 || n == 30 || n == 32)
                    n = 20;
                s.special = SP_GO;
                s.goCar = n;
            }
        }
        return;
    }
    for (i = 0; i < K_COUNT; ++i)
        if (keyIs(k, kn, kKeys[i]))
        {
            int val = 0;
            for (j = 0; j < vn && v[j] >= '0' && v[j] <= '9'; ++j)
                val = val * 10 + (v[j] - '0');
            s.on[i] = val != 0;
            return;
        }
}

static void readFile(void)
{
    int i;
    for (i = 0; i < K_COUNT; ++i)
        s.on[i] = 0;
    s.special = SP_NONE;
    s.any = 0;
    s.traffic = 0;

    char path[MAX_PATH + 16];
    DWORD n = GetModuleFileNameA(NULL, path, MAX_PATH);
    while (n && path[n - 1] != '\\' && path[n - 1] != '/')
        --n;
    const char *name = "cheats.txt";
    for (i = 0; name[i]; ++i)
        path[n++] = name[i];
    path[n] = 0;

    HANDLE f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE)
        return;
    static char text[4096];
    DWORD got = 0;
    if (!ReadFile(f, text, sizeof(text) - 1, &got, NULL))
        got = 0;
    CloseHandle(f);

    const char *p = text, *end = text + got;
    while (p < end)
    {
        const char *e = p;
        while (e < end && *e != '\n' && *e != '\r' && *e != ';' && *e != '#')
            ++e;
        parseLine(p, e);
        while (e < end && *e != '\n')
            ++e;
        p = e + 1;
    }
    for (i = 0; i < K_COUNT; ++i)
        s.any |= s.on[i];
    s.any |= s.special != SP_NONE;
}

// --- game writes ------------------------------------------------------------------------------
static void setFlag(int i)
{
    if (s.a->flags[i])
        *s.a->flags[i] = 1;
}

static void apply(void)
{
    int i;
    const CheatAddrs *a = s.a;
    for (i = 0; i < CHEAT_FLAG_COUNT; ++i)
        if (s.on[i])
            setFlag(i);

    uint8_t level = 0;
    if (s.on[K_BOMBER]) level = 1;
    if (s.on[K_TOMBSTONE]) level = 2;
    if (s.on[K_FZR2000]) level = 3;
    if (*a->cfg1D < level)
        *a->cfg1D = level;
    if (s.on[K_HOLLYWOOD])
        *a->cfg1C |= 1;
    if (s.on[K_SLOT])
    {
        *a->slotOnce = 1;
        *a->cfg1E = 1;
    }

    int car = -1;
    switch (s.special)
    {
    case SP_MADLAND:    car = 0x2A; setFlag(CHEAT_FLAG_PIONEER); setFlag(CHEAT_FLAG_RUSHHOUR); break;
    case SP_SCHOOLZONE: car = 0x14; setFlag(CHEAT_FLAG_PIONEER); setFlag(CHEAT_FLAG_RUSHHOUR); break;
    case SP_VIP:        car = 0x23; setFlag(CHEAT_FLAG_PIONEER); setFlag(CHEAT_FLAG_RUSHHOUR); break;
    case SP_REXHOUR:    car = 0x2B; setFlag(CHEAT_FLAG_RUSHHOUR); break;
    case SP_GO:         car = s.goCar; break;
    }
    if (car >= 0)
    {
        *a->override0 = (uint8_t)car;
        *a->override1 = (uint8_t)car;
    }
}

static void logApplied(int gateOpen)
{
    int i;
    static const char *const kSpecial[] = { "", "MADLAND", "SCHOOLZONE", "VIP", "REXHOUR", "GO" };
    char buf[400], *d = buf, *end = buf + sizeof(buf) - 1;
    d = put(d, end, "cheats: main menu entry ");
    d = putNum(d, end, (unsigned)s.entries);
    d = put(d, end, gateOpen ? ", applied:" : ", not applied (cfg+9/cfg+0xA gate closed):");
    int n = 0;
    for (i = 0; i < K_COUNT; ++i)
        if (s.on[i])
        {
            d = put(d, end, " ");
            d = put(d, end, kKeys[i]);
            if (i == K_RAIN && s.weatherOk)
                d = put(d, end, "(weather table)");
            else if (i < CHEAT_FLAG_COUNT && !s.a->flags[i])
                d = put(d, end, "(no-op)");
            ++n;
        }
    if (s.special != SP_NONE)
    {
        d = put(d, end, " SPECIAL=");
        d = put(d, end, kSpecial[s.special]);
        if (s.special == SP_GO)
            d = putNum(d, end, (unsigned)s.goCar);
        ++n;
    }
    if (!n)
        d = put(d, end, " nothing (cheats.txt missing or all off)");
    if (tr.ok > 0 && tr.mode)
        d = put(d, end, tr.mode == 1 ? " | TRAFFIC=1 (every mode)" : " | TRAFFIC=2 (none)");
    if (gateOpen)
    {
        d = put(d, end, " | cfg+1D=");
        d = putNum(d, end, *s.a->cfg1D);
        d = put(d, end, " cfg+1C=");
        d = putNum(d, end, *s.a->cfg1C);
    }
    *d = 0;
    logLine(buf);
}

static void frame(const CheatAddrs *addrs, void (*log)(const char *fmt, ...))
{
    unsigned i;
    if (s.state == 0)
    {
        s.a = addrs;
        s.log = log;
        int ok = !addrs->sigAddr || (uintptr_t)GetModuleHandleA(NULL) == 0x400000u;
        if (ok && addrs->sigAddr)
        {
            const volatile uint8_t *p = (const volatile uint8_t *)addrs->sigAddr;
            for (i = 0; i < addrs->sigLen && ok; ++i)
                ok = p[i] == addrs->sig[i];
        }
        if (ok && addrs->sig2Addr)
        {
            const volatile uint8_t *p = (const volatile uint8_t *)addrs->sig2Addr;
            for (i = 0; i < addrs->sig2Len && ok; ++i)
                ok = p[i] == addrs->sig2[i];
        }
        char buf[120], *d = buf, *end = buf + sizeof(buf) - 1;
        d = put(d, end, "cheats: ");
        d = put(d, end, addrs->name);
        d = put(d, end, ok ? " code found, cheats.txt enabled" : " code not found, cheats.txt disabled");
        *d = 0;
        logLine(buf);
        if (!ok)
        {
            s.state = -1;
            return;
        }
        s.state = 1;
        weatherInit();
        if (addrs->weather && !s.weatherOk)
            logLine("cheats: weather table not found, RAIN disabled");
        s.lastTimer = *addrs->menuTimer;
        s.lastChange = GetTickCount() - 10000;
    }

    // main menu running = its idle timer changed during the last second (the menu polls at ~6 Hz)
    DWORD now = GetTickCount();
    uint32_t t = *s.a->menuTimer;
    int entry = 0;
    if (t != s.lastTimer)
    {
        s.lastTimer = t;
        s.lastChange = now;
        if (!s.active)
        {
            s.active = 1;
            entry = 1;
        }
    }
    else if (s.active && now - s.lastChange > 1000)
        s.active = 0;
    if (!s.active)
        return;

    if (entry)
    {
        ++s.entries;
        readFile();
        trafficSet(s.traffic);   // not behind the cheat gate: also for tournament / knockout
    }
    const CheatAddrs *a = s.a;
    int gateOpen = *a->cfg9 <= 1 && *a->cfgA == 0;
    if (gateOpen && s.any)
        apply();
    weatherSet(gateOpen && s.on[K_RAIN]);
    if (entry)
        logApplied(gateOpen);
}

// The software exe presents from more than one thread (ddnfs.dll notes): one caller at a time,
// a concurrent call is simply skipped (the next frame writes again).
void cheatsFrame(const CheatAddrs *addrs, void (*log)(const char *fmt, ...))
{
    static volatile LONG busy;
    if (s.state < 0 || InterlockedExchange(&busy, 1))
        return;
    frame(addrs, log);
    InterlockedExchange(&busy, 0);
}