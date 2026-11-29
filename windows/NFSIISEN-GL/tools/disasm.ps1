# Disassemble <Len> bytes of a PE image at virtual address <Va> (hex) with llvm-objdump.
# Usage: tools\disasm.ps1 -Exe <path> -Va 49291C -Len 0x300 [-Out file]
param([string]$Exe, [string]$Va, [string]$Len = '0x200', [string]$Out)
. B:\DEV\buildenv.ps1
$tmp = Join-Path $env:TEMP ("dis_" + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory $tmp | Out-Null
& "$PSScriptRoot\pesig.exe" dump $Exe $Va $Len "$tmp\x.bin"
$base = [Convert]::ToUInt32($Va,16)
Push-Location $tmp
llvm-objcopy -I binary -O elf32-i386 --rename-section=.data=.text,code x.bin x.o
$lines = llvm-objdump -d -M intel --no-show-raw-insn x.o | Select-Object -Skip 6 | ForEach-Object { $_ -replace '<_binary_x_bin_start\+0x[0-9a-f]+>', '' } | ForEach-Object { if ($_ -match '^\s*([0-9a-f]+):(.*)$') { $a = [Convert]::ToUInt32($Matches[1],16) + $base; $r = $Matches[2]; if ($r -match '^(\s*(j\w+|call|loop\w*)\s+)0x([0-9a-f]+)\s*$') { $r = $Matches[1] + ('0x{0:x}' -f ([Convert]::ToUInt32($Matches[3],16) + $base)) }; '{0:x8}:{1}' -f $a, $r } else { $_ } }
Pop-Location
Remove-Item -Recurse -Force $tmp
if ($Out) { $lines | Set-Content $Out } else { $lines }


