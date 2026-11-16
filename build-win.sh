#!/usr/bin/env bash
# Windows build of zaps166 NFSIISE (nfs2se.exe) with llvm-mingw (i686) + NASM. Output: build/nfs2se.exe
# Run from Git Bash: bash build-win.sh   (EXTRA_CFLAGS=... for extra defines)
set -e
cd "$(dirname "$0")/src"
B=../build
NASM=/c/Users/Leandro/AppData/Local/bin/NASM/nasm.exe
SDL=B:/DEV/src-zaps/deps/SDL2-2.30.1-mingw/SDL2-2.30.1/i686-w64-mingw32
mkdir -p $B
rm -f $B/*.o $B/nfs2se.exe
CFLAGS="-Wall -m32 -std=gnu89 -O2 -mno-sse2 -mno-sse -mno-mmx -I$SDL/include -Wno-implicit-function-declaration $EXTRA_CFLAGS"
i686-w64-mingw32-windres Windows/nfs2se.rc $B/icon.o
for f in *.c; do i686-w64-mingw32-clang $CFLAGS -c $f -o $B/${f%.c}.o; done

# NASM instead of yasm: the label "aSp" collides with NASM 3 syntax, renamed.
if [ ! -f $B/NFS2SE.Win32.obj ] || [ Asm/NFS2SE.asm -nt $B/NFS2SE.Win32.obj ]; then
  sed 's/\baSp\b/aSp_str/g' Asm/NFS2SE.asm > $B/NFS2SE.asm
  $NASM -f win32 $B/NFS2SE.asm -o $B/NFS2SE.Win32.obj --prefix _
fi

# GNU ld's --enable-stdcall-fixup let the asm call _f for the C function _f@N; lld does not do
# that for object symbols, so generate jump stubs _f -> _f@N.
i686-w64-mingw32-nm $B/*.o 2>/dev/null | awk '$2=="T" && $3 ~ /@[0-9]+$/ {print $3}' | sort -u > $B/defs.txt
i686-w64-mingw32-nm $B/NFS2SE.Win32.obj | awk '$1=="U" {print $2}' | sort -u > $B/undef.txt
awk 'NR==FNR { s=$1; sub(/@[0-9]+$/, "", s); m[s]=$1; next }
     FNR==1 && NR!=FNR { print "section .text" }
     ($1 in m) { print "global " $1; print "extern " m[$1]; print $1 ": jmp " m[$1] }' \
    $B/defs.txt $B/undef.txt > $B/alias.asm
$NASM -f win32 $B/alias.asm -o $B/alias.obj

i686-w64-mingw32-clang -nostdlib -o $B/nfs2se.exe $B/*.o $B/NFS2SE.Win32.obj $B/alias.obj -L$SDL/lib \
  -Xlinker --stack=0x7D00,0x7D00 -Xlinker --heap=0x2000,0x1000 \
  -lws2_32 -lwinmm -lmingwex -lmsvcrt -lkernel32 -luser32 -lopengl32 -lSDL2 \
  -Wl,--subsystem,windows -s -Wl,-e,_start -Wl,--disable-dynamicbase
echo "OK: $B/nfs2se.exe"
