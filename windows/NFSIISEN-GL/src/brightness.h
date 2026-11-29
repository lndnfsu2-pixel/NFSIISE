// F10 brightness for NFS2SEN.EXE 1.4.0 / NFS2SEN-GL.EXE, shared by DDNGL.dll and ddnfs.dll (brightness.c).
// The 3dfx build (NFS2SEA.EXE / zaps' nfs2se.exe) has F10 = brightness (Shift+F10 = darker); the
// software exe binds F10 but nothing reads it. Same steps as the 3dfx build: gamma 1.0..2.3 by 0.1,
// wrapping around; here it starts at 1.0 (the original software look).
#pragma once
#include <stdint.h>

// Hooks the in-race key dispatcher (checked against the original bytes; a different exe is left
// alone). log may be NULL. Call once, before a race.
void brightnessInstall(void (*log)(const char *fmt, ...));

// Non-zero when the gamma is not 1.0; then brightnessLUT maps a colour channel 0..255.
extern volatile int brightnessActive;
extern uint8_t brightnessLUT[256];
