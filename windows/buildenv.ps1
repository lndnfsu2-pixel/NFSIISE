# Ambiente de build do nfs-recompiled no Windows (llvm-mingw + CMake + Ninja). Uso: . B:\DEV\buildenv.ps1
$LLVM = "$env:LOCALAPPDATA\Microsoft\WinGet\Packages\MartinStorsjo.LLVM-MinGW.UCRT_Microsoft.Winget.Source_8wekyb3d8bbwe\llvm-mingw-20261020-ucrt-x86_64\bin"
$WGL = "$env:LOCALAPPDATA\Microsoft\WinGet\Links"
$env:Path = "$LLVM;$WGL;C:\Program Files\Git\cmd;" + [Environment]::GetEnvironmentVariable('Path', 'Machine') + ';' + [Environment]::GetEnvironmentVariable('Path', 'User')
$CMAKE_ARGS = @('-G', 'Ninja', "-DCMAKE_MAKE_PROGRAM=$WGL\ninja.exe", "-DCMAKE_C_COMPILER=$LLVM\clang.exe", "-DCMAKE_CXX_COMPILER=$LLVM\clang++.exe", "-DCMAKE_ASM_COMPILER=$LLVM\clang.exe")
