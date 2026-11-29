# Builds the 32-bit WSOCK32.dll proxy (IPX over UDP for NFS2SEA.EXE) with llvm-mingw, without any C runtime.
# Usage: . B:\DEV\buildenv.ps1; .\build.ps1 [-Install]
#   -Install copies build\WSOCK32.dll to the game folder (B:\DEV\NFSIISE 1.4.0).
param([switch]$Install, [string]$GameDir = 'B:\DEV\NFSIISE 1.4.0')
$here = $PSScriptRoot
New-Item -ItemType Directory -Force "$here\build" | Out-Null
# version information (Properties > Details); -s below drops the symbol table (both lower antivirus heuristics)
& i686-w64-mingw32-windres "$here\version.rc" -O coff -o "$here\build\version.o"
if ($LASTEXITCODE) { "windres failed"; return }
& i686-w64-mingw32-clang -O2 -Wall -Wextra -fno-builtin -fno-stack-protector -mno-stack-arg-probe `
    -shared -nostdlib -s "-Wl,-e,_DllMain@12" "-Wl,--enable-stdcall-fixup" "-Wl,--disable-dynamicbase" "-Wl,--image-base,0x62a00000" `
    -o "$here\build\WSOCK32.dll" "$here\wsockipx.c" "$here\rt.c" "$here\build\version.o" "$here\wsock32.def" `
    -lkernel32 -luser32 -lws2_32
"rc=$LASTEXITCODE"
if ($LASTEXITCODE -eq 0 -and $Install) {
    Copy-Item "$here\build\WSOCK32.dll" "$GameDir\WSOCK32.dll" -Force
    "installed $GameDir\WSOCK32.dll"
}
