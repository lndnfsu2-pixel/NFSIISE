# Builds the 32-bit Glide proxy (Glide2x.dll) with llvm-mingw, without any C runtime.
# Usage: . B:\DEV\buildenv.ps1; .\build.ps1
$here = $PSScriptRoot
New-Item -ItemType Directory -Force "$here\build" | Out-Null
# version information (Properties > Details); -s below drops the symbol table (both lower antivirus heuristics)
& i686-w64-mingw32-windres "$here\version.rc" -O coff -o "$here\build\version.o"
if ($LASTEXITCODE) { "windres failed"; return }
& i686-w64-mingw32-clang -O2 -Wall -Wextra -fno-builtin -fno-stack-protector -mno-stack-arg-probe `
    -shared -nostdlib -s "-Wl,-e,_DllMain@12" "-Wl,--enable-stdcall-fixup" "-Wl,--disable-dynamicbase" "-Wl,--image-base,0x62800000" `
    -o "$here\build\Glide2x.dll" "$here\proxy.c" "$here\dash.c" "$here\rt.c" "$here\lod.c" "$here\aspect.c" "$here\watchdog.c" "B:\DEV\src-zaps\NFSIISEN-GL\src\cheats.c" "-IB:\DEV\src-zaps\NFSIISEN-GL\src" "$here\build\version.o" "$here\glide2x.def" `
    -lkernel32 -luser32
"rc=$LASTEXITCODE"

