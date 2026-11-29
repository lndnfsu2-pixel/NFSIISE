#ifndef GLIDEDASH_DASH_H_
#define GLIDEDASH_DASH_H_

// Called right before every grBufferSwap: ends the frame (draws the dashboard if not done yet).
void dashDraw(void);
// Game's grClipWindow, before forwarding: the dashboard is drawn at the mid-frame full-screen clip.
void dashClipWindow(int x0, int y0, int x1, int y1);

// Every grDrawTriangle of the game: counts it and, in the in-car view, may replace the
// vertex pointers by copies moved up (see dash.c, "scene shift").
void dashTriangle(const void** a, const void** b, const void** c);
void dashWindowOpened(int resolution, int origin);  // grSstWinOpen
void dashEvent(const char* name, int a, int b, int c, int d);   // state-changing Glide calls of the game
void dashGamma(float value);                        // grGammaCorrectionValue

void lodApply(void);   // lod.c: car LOD / track draw distance (glidedash.txt HighDetail)

// Helpers provided by proxy.c
void* glideFunction(const char* decoratedName);
int dashConfig(const char* key, int fallback);   // glidedash.txt "Key=value"
const char* dashConfigText(const char* key);     // raw value text (to end of line) or NULL
void aspectApply(void);   // aspect.c: Hor+ widescreen projection/culling (glidedash.txt AspectRatio)
void dgVoodooSync(HMODULE self);   // aspect.c: dgVoodoo.conf output shape for AspectRatio (before the real DLL loads)
void watchdogWindowOpened(void);   // watchdog.c: hang watchdog (HangWatchdog=)
void watchdogFrame(void);
void watchdogWindowClosed(void);
void dashLog(const char* text);
void dashLogf(const char* fmt, ...);   // wvsprintf formatting (%d %x %s %p, no floats)

#endif
