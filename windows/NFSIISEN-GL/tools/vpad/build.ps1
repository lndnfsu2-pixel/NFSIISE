# Builds vpad.exe (virtual Xbox 360 pad driven by a command file) with llvm-mingw.
. B:\DEV\buildenv.ps1
$vc = 'B:\DEV\src-zaps\deps\ViGEmClient'
Push-Location $PSScriptRoot
x86_64-w64-mingw32-clang++ -O2 -std=c++17 -static -DVIGEM_USE_CRASH_HANDLER=0 -I"$vc\include" -I"$vc\src" `
    vpad.cpp "$vc\src\ViGEmClient.cpp" -o vpad.exe -lsetupapi 2>&1 | Tee-Object build.log
Pop-Location
