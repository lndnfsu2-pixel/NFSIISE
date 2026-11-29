# Builds ddnfs.dll (zaps166 NFSIISEN DirectDraw wrapper + 4:3 / AspectRatio options) into .\build\ddnfs.dll.
# The Hor+ widescreen patch (horplus.c) is shared with NFSIISEN-GL and compiled from there.
# Install by hand: the original ddnfs.dll of the game folder is kept as ddnfs.dll.original.
. B:\DEV\buildenv.ps1
$sdl = 'B:\DEV\src-zaps\deps\SDL2-2.30.1-mingw\SDL2-2.30.1\i686-w64-mingw32'
$shared = 'B:\DEV\src-zaps\NFSIISEN-GL\src'
New-Item -ItemType Directory -Force "$PSScriptRoot\build" | Out-Null
# version information (Properties > Details)
i686-w64-mingw32-windres "$PSScriptRoot\version.rc" -O coff -o "$PSScriptRoot\build\version.o"
i686-w64-mingw32-clang "$PSScriptRoot\ddraw.c" "$shared\horplus.c" "$shared\winmode.c" "$shared\detail.c" "$shared\brightness.c" "$shared\cheats.c" "$PSScriptRoot\build\version.o" -O2 -s -shared '-Wl,--kill-at' -DNDEBUG -DDIRECTDRAW_VERSION=0x500 `
    "-I$shared" "-I$sdl\include" "-I$sdl\include\SDL2" "-L$sdl\lib" -lSDL2 -luser32 -o "$PSScriptRoot\build\ddnfs.dll" 2>&1 | Tee-Object "$PSScriptRoot\build\build.log"
