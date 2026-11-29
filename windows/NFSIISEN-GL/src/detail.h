// Draw distance / car LOD levels for NFS2SEN.EXE 1.4.0 and NFS2SEN-GL.EXE (same code addresses).
// Shared by DDNGL.dll and ddnfs.dll (see detail.c). The same four levels exist in nfs2se.exe
// (NFSIISE src/Wrapper.c) and NFS2SEA.EXE (nfs-recompiled glidedash/lod.c): keep the tables equal.
#pragma once

enum { DETAIL_LOW = 0, DETAIL_MEDIUM = 1, DETAIL_HIGH = 2, DETAIL_MAX = 3 };

// "DetailLevel=0..3" from the config text (0 low, 1 medium = original 3dfx values, 2 high, 3 maximum).
// Older "HighDetail=0|1" is read as 1|3. Missing = 3.
// Also reads "CarDetailDistance=metres" (detailed car model distance apart from the level; 0/missing = level).
int detailParseLevel(const char *configText);

// Writes the level into the exe's code (checked against the original bytes first; a different exe
// is left alone). log may be NULL. Call once, before a race loads.
void detailInstall(int level, void (*log)(const char *fmt, ...));
