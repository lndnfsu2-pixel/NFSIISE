// Hor+ widescreen for NFS2SEN.EXE 1.4.0 (shared by DDNGL.dll and ddnfs.dll, see horplus.c).
#pragma once

// Value of the first "AspectRatio=" line of a config text ("16:9", "21:9", "1.78", ...).
// 0 = no line, invalid or 4:3 (original projection).
float horplusParseAspect(const char *configText);

// Patches the projection and the side culling of NFS2SEN.EXE in memory for the given aspect
// (> 0). Every site is checked byte for byte first; returns 1 when patched (or already patched).
// log may be NULL (printf style).
int horplusInstall(float aspect, void (*log)(const char *fmt, ...));

// Largest rectangle with the given aspect centred in w x h (aspect <= 0: the whole area).
// Within 1 % of the window shape the whole area is used (no 1-pixel bars).
void horplusFit(int w, int h, float aspect, int *x, int *y, int *rw, int *rh);
