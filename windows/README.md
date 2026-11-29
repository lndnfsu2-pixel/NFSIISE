# NFS2SE for Windows: source code

Source of everything in the NFS2SE releases that isn't zaps166's or a third party's unmodified file.
No game files are included; you need your own original Need for Speed II: Special Edition CD.

| Folder | Builds | Notes |
|---|---|---|
| `launcher/` | `NFS2SE Launcher.exe` | C# WinForms, built with the .NET Framework 4 `csc.exe` that comes with Windows |
| `installer/` | `NFS2SE Setup.exe`, `NFS2SE Update.exe`, `NFS2SE-data.dat`, the release zips | C#; the payload holds our files plus binary deltas against the player's CD and zaps166's zips (never EA files) |
| `NFSIISEN-GL/` | `DDNGL.dll`, `NFS2SEN-GL.EXE` | DirectDraw wrapper that draws the software version's 3D with OpenGL (SDL2); based on ddnfs from zaps166's [NFSIISEN](https://github.com/zaps166/NFSIISEN). `src/cheats.c` is shared by all four versions |
| `ddnfs-43/` | `ddnfs.dll` | zaps166's ddnfs for `NFS2SEN.EXE`, 4:3 + brightness key; compiles files from `NFSIISEN-GL/src` |
| `glidedash/` | `Glide2x.dll` | Glide proxy for the original 3dfx `NFS2SEA.EXE` (in-car dashboard, LOD, aspect, cheats) in front of dgVoodoo 2 (`Glide2x_real.dll`); from the [nfs-recompiled](https://github.com/motor-dev/nfs-recompiled) work by motor-dev |
| `wsockipx/` | `WSOCK32.dll` | WinSock proxy that carries the game's IPX LAN mode over UDP |

`nfs2se.exe` (Glide → OpenGL, with the cockpit view, brake glow, xBR/anisotropy options and cheats) is built from the
[`cockpit` branch](https://github.com/lndnfsu2-pixel/NFSIISE/tree/cockpit) of this repository, whose `src/Asm` submodule is
[lndnfsu2-pixel/NFSIISE-ASM](https://github.com/lndnfsu2-pixel/NFSIISE-ASM/tree/cockpit) (`cockpit` branch: symbol exports).
Its `src/Cheats.c` includes `../../NFSIISEN-GL/src/cheats.c`, so put a copy of `windows/NFSIISEN-GL` next to that checkout.
On Windows it is built with `bash build-win.sh` from that branch.

## Building

The build scripts are the ones used for the releases and still carry the paths of the machine they were made on
(`B:\DEV\...`); change them to yours:
- **Toolchain:** [llvm-mingw](https://github.com/mstorsjo/llvm-mingw) UCRT (Clang), target **i686** (the game is 32-bit), plus
  CMake/Ninja/NASM. `buildenv.ps1` puts it on `PATH` (`. .\buildenv.ps1` before the other scripts).
- **SDL2:** the official 2.30.1 MinGW development package (`i686-w64-mingw32`).
- **`-GameDir` / `-Game`:** a game folder put together with the installer; some scripts copy the result there.
- `glidedash` and `ddnfs-43` compile `NFSIISEN-GL/src/cheats.c` / `horplus.c` from the `NFSIISEN-GL` folder.
- The installer is built last: `installer\build.ps1 -Cd <mounted CD or CD folder> -Game <game folder>` (the CD is only read to
  make the deltas and the manifest; nothing from it goes into the output).

Scripts need `powershell -ExecutionPolicy Bypass -File <script>` on machines with scripts disabled.

## Credits and licenses

- [NFSIISE](https://github.com/zaps166/NFSIISE) and [NFSIISEN](https://github.com/zaps166/NFSIISEN) by zaps166 (Błażej Szczygieł).
  NFSIISE is MIT (see `LICENSE` in the repository root); NFSIISEN has no license file, and `NFSIISEN-GL` / `ddnfs-43` are
  modified from it.
- Code from [nfs-recompiled](https://github.com/motor-dev/nfs-recompiled) by motor-dev (no license file) in `glidedash`.
- Our own code (launcher, installer, DDNGL, the ddnfs changes, glidedash, wsockipx, cheats): Copyright (C) 2026 lndnfsu2-pixel.
- "Need for Speed" is a trademark of Electronic Arts. This is an independent project, not affiliated with or endorsed by
  Electronic Arts or the original authors.
