// "Cheats from file": cheats.txt next to the exe (written by the NFS2SE launcher), applied while the
// frontend main menu runs, with exactly the writes the game's own cheat handler makes when a code is
// typed. Shared by DDNGL.dll, ddnfs.dll (NFS2SEN code), glidedash Glide2x.dll (NFS2SEA.EXE) and
// nfs2se.exe (NFSIISE src/Cheats.c, asm symbols). No C runtime: kernel32 only. See cheats.c.
#pragma once
#include <stdint.h>

enum
{
    CHEAT_FLAG_PIONEER, CHEAT_FLAG_SLIP, CHEAT_FLAG_MAD, CHEAT_FLAG_RAIN, CHEAT_FLAG_CHASE,
    CHEAT_FLAG_KCJONES, CHEAT_FLAG_RUSHHOUR, CHEAT_FLAG_ROADRAGE, CHEAT_FLAG_COUNT
};

typedef struct
{
    const char *name;                       // for the log
    uintptr_t sigAddr;                      // cheat routine start, checked against sig (0 = no check)
    const uint8_t *sig; unsigned sigLen;
    uintptr_t sig2Addr;                     // main menu timer store, checked against sig2 (0 = none)
    const uint8_t *sig2; unsigned sig2Len;
    volatile uint8_t *cfg9, *cfgA;          // gate: cfg+9 is 0 or 1 and cfg+0xA is 0
    volatile uint8_t *cfg1C, *cfg1D, *cfg1E; // HOLLYWOOD bit0 / car unlock level / SLOT
    volatile uint32_t *menuTimer;           // main menu idle timer (grows while the main menu polls)
    volatile uint32_t *slotOnce;            // SLOT one-shot flag
    volatile uint8_t *override0, *override1; // GOnn / special car override bytes
    volatile uint32_t *flags[CHEAT_FLAG_COUNT]; // NULL = the cheat does nothing in this exe
    volatile uint8_t *weather;              // 3dfx only: per-track weather table (RAIN), NULL = none
    // TRAFFIC= (code patch in the race builder, bytes checked first; 0 = feature off):
    uintptr_t trafficTest;                  // "test al,al; jnz skip" after mov al,[cfg+0x58] (traffic on/off),
                                            // then cmp [cfg+0x56],2 / jz skip and cmp [cfg+0xA],0 / jnz skip
    uintptr_t trafficLoop;                  // "xor ebx,ebx; test edi,edi; jle skip": traffic car loop entry
} CheatAddrs;

extern const CheatAddrs cheatsSEA;   // NFS2SEA.EXE (3dfx)
extern const CheatAddrs cheatsSEN;   // NFS2SEN.EXE 1.4.0 / NFS2SEN-GL.EXE

// Call once per presented frame on the game thread. The first call checks the signature (a
// different exe disables the feature) and reads cheats.txt; it is read again at each main menu entry.
// log may be NULL: then lines go to cheats.log next to the exe.
void cheatsFrame(const CheatAddrs *addrs, void (*log)(const char *fmt, ...));
