// Windowed mode for the NFS II SE DirectDraw wrappers (shared by DDNGL.dll and ddnfs.dll, see winmode.c).
#pragma once
#include <windows.h>

// Reads "Windowed=" / "WindowSize=" from the config text (lines starting with '#' are comments).
// Returns 1 when Windowed=1. Missing key or anything else = 0 (full screen, nothing is touched).
int winmodeParse(const char *configText);

// Turns the game window into a normal captioned, resizable, centred window (client area =
// WindowSize, or about 2/3 of the monitor height with the given picture aspect; aspect <= 0 =
// monitor aspect) and keeps the game from moving it back to full screen. Call before creating
// the SDL window / GL child. Only does anything when winmodeParse() returned 1.
void winmodeApply(HWND hwnd, float aspect);

// 1 when Windowed=1 was applied.
int winmodeActive(void);
