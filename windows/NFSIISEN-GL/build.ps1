# Builds DDNGL.dll and installs NFSIISEN OpenGL as a separate executable in the game folder:
#   NFS2SEN-GL.EXE  = copy of NFS2SEN.EXE with the import "DDNFS.dll" renamed to "DDNGL.dll"
#   DDNGL.dll       = this project (DirectDraw wrapper presenting with OpenGL)
#   (no launcher .bat: DDNGL.dll sets the 1-core affinity itself when it loads)
# The original NFS2SEN.EXE, ddnfs.dll, dsnfs.dll, eacnfs.dll and SDL2.dll are never written.
# Usage: .\build.ps1 [-GameDir <path>] [-NoInstall]
# Log: build\build.log
param([string]$GameDir = 'B:\DEV\NFSIISE 1.4.0', [switch]$NoInstall)
$ErrorActionPreference = 'Continue'
$root = $PSScriptRoot
$out = Join-Path $root 'build'
New-Item -ItemType Directory -Force $out | Out-Null
$log = Join-Path $out 'build.log'
"build $(Get-Date -Format s)" | Set-Content $log
function Log($m) { $m | Tee-Object -FilePath $log -Append }

. B:\DEV\buildenv.ps1
$sdl = 'B:\DEV\src-zaps\deps\SDL2-2.30.1-mingw\SDL2-2.30.1\i686-w64-mingw32'
if (-not (Test-Path "$sdl\include\SDL2\SDL.h")) { Log "SDL2 devel not found in $sdl"; exit 1 }

$cflags = @('--target=i686-w64-mingw32', '-O2', '-std=c11', '-Wall', '-Wno-unused-parameter', '-Wno-unused-function',
            '-msse2', '-mfpmath=sse', '-mstackrealign', '-fno-stack-protector', '-fno-asynchronous-unwind-tables',
            "-I$sdl\include", "-I$root\src")
$objs = @()
foreach ($src in 'crt', 'log', 'glpoly', 'glrender', 'ddraw_gl', 'detail', 'horplus', 'winmode', 'brightness', 'glsky', 'cheats') {
    $extra = if ($src -eq 'crt') { @('-fno-builtin', '-ffreestanding') } else { @() }
    $obj = Join-Path $out "$src.o"
    Log "cc $src.c"
    $r = & clang @cflags @extra -c (Join-Path $root "src\$src.c") -o $obj 2>&1
    $r | ForEach-Object { Log "  $_" }
    if ($LASTEXITCODE -ne 0) { Log "FAILED: $src.c"; exit 1 }
    $objs += $obj
}
# version information (Properties > Details; lowers antivirus heuristics)
$res = Join-Path $out 'version.o'
$r = & i686-w64-mingw32-windres (Join-Path $root 'src\version.rc') -O coff -o $res 2>&1
$r | ForEach-Object { Log "  $_" }
if ($LASTEXITCODE -ne 0) { Log 'FAILED: version.rc'; exit 1 }
$objs += $res
$dll = Join-Path $out 'DDNGL.dll'
Log 'link DDNGL.dll'
$r = & clang --target=i686-w64-mingw32 -shared -nostdlib -s -o $dll @objs "$sdl\lib\libSDL2.dll.a" -lkernel32 -luser32 `
        '-Wl,--kill-at' '-Wl,-e,_DllMainCRTStartup@12' '-Wl,--disable-dynamicbase' "-Wl,--out-implib,$out\libDDNGL.dll.a" 2>&1
$r | ForEach-Object { Log "  $_" }
if ($LASTEXITCODE -ne 0) { Log 'FAILED: link'; exit 1 }
$imports = llvm-readobj --coff-imports --coff-exports $dll | Select-String 'Name:'
$imports | ForEach-Object { Log "  $($_.Line.Trim())" }
if (-not (Test-Path $dll)) { Log 'DDNGL.dll disappeared after the build (antivirus?)'; exit 1 }

if ($NoInstall) { Log 'built (not installed)'; exit 0 }

# --- install -----------------------------------------------------------------------
$srcExe = Join-Path $GameDir 'NFS2SEN.EXE'
$dstExe = Join-Path $GameDir 'NFS2SEN-GL.EXE'
$bytes = [IO.File]::ReadAllBytes($srcExe)
$needle = [Text.Encoding]::ASCII.GetBytes("DDNFS.dll`0")
$hits = @()
for ($i = 0; $i -le $bytes.Length - $needle.Length; $i++) {
    $ok = $true
    for ($k = 0; $k -lt $needle.Length; $k++) { if ($bytes[$i + $k] -ne $needle[$k]) { $ok = $false; break } }
    if ($ok) { $hits += $i }
}
if ($hits.Count -ne 1) { Log "expected exactly one 'DDNFS.dll' in $srcExe, found $($hits.Count)"; exit 1 }
$repl = [Text.Encoding]::ASCII.GetBytes('DDNGL.dll')
[Array]::Copy($repl, 0, $bytes, $hits[0], $repl.Length)
[IO.File]::WriteAllBytes($dstExe, $bytes)
Log ("NFS2SEN-GL.EXE written (import name patched at file offset 0x{0:x})" -f $hits[0])
Copy-Item $dll (Join-Path $GameDir 'DDNGL.dll') -Force
Log 'DDNGL.dll installed'
$oldBat = Join-Path $GameDir 'Jogar NFS2SEN OpenGL.bat'
if (Test-Path $oldBat) { Remove-Item $oldBat -Force; Log 'old launcher .bat removed (no longer needed)' }
Log 'ok'
