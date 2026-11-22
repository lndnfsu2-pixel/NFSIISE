// SPDX-License-Identifier: MIT
//
// cheats.txt for nfs2se.exe: the shared module of NFSIISEN-GL (src/cheats.c, also used by the
// NFS2SEN/NFS2SEN-GL DirectDraw wrappers and the NFS2SEA glidedash proxy) with an address table made
// of NFS2SE.asm labels (they are not the addresses of NFS2SEA.EXE; matched by the code of the cheat
// routine sub_404E44 and its jump table off_404E00, see NFSIISEN-GL PORTING_NOTES.md "Cheats").
// cheatsFrameNfs2se() is called at every grBufferSwap (Glide2x/OpenGL2.c). Log: cheats.log.

#include "../../NFSIISEN-GL/src/cheats.c"

extern uint8_t byte_512DA9, byte_512DAA, byte_512DBC, byte_512DBD, byte_512DBE;
extern uint8_t byte_4D1FE8, byte_4D1FE9;
extern uint32_t dword_4D209C, dword_4E5914;
extern uint32_t dword_4E5508, dword_4E5514, dword_4E550C, dword_4E5500, dword_4E5504, dword_4E54F8, dword_4E54FC;
extern uint8_t byte_4D5404;
extern uint8_t nfs2TrafficTest, loc_4062F5;   // TRAFFIC= patch points in sub_405DD4 (race builder)

void cheatsFrameNfs2se(void)
{
	static CheatAddrs a;
	if (!a.name)
	{
		a.name = "nfs2se";
		a.cfg9 = &byte_512DA9;     // cfg = asm 0x512DA0 (config.dat block)
		a.cfgA = &byte_512DAA;
		a.cfg1C = &byte_512DBC;    // HOLLYWOOD bit 0
		a.cfg1D = &byte_512DBD;    // car unlock level (BOMBER 1, TOMBSTONE 2, FZR2000 3)
		a.cfg1E = &byte_512DBE;    // SLOT
		a.menuTimer = &dword_4E5914;
		a.slotOnce = &dword_4D209C;
		a.override0 = &byte_4D1FE8;
		a.override1 = &byte_4D1FE9;
		a.flags[CHEAT_FLAG_PIONEER] = &dword_4E5508;
		a.flags[CHEAT_FLAG_SLIP] = &dword_4E5514;
		a.flags[CHEAT_FLAG_MAD] = &dword_4E550C;
		a.flags[CHEAT_FLAG_RAIN] = NULL;           // the game's flag does nothing in the 3dfx code;
		a.weather = &byte_4D5404;                  // RAIN uses the per-track weather table instead
		a.flags[CHEAT_FLAG_CHASE] = &dword_4E5500;
		a.flags[CHEAT_FLAG_KCJONES] = &dword_4E5504;
		a.flags[CHEAT_FLAG_RUSHHOUR] = &dword_4E54F8;
		a.flags[CHEAT_FLAG_ROADRAGE] = &dword_4E54FC;
		a.trafficTest = (uintptr_t)&nfs2TrafficTest;
		a.trafficLoop = (uintptr_t)&loc_4062F5;
	}
	cheatsFrame(&a, NULL);
}
