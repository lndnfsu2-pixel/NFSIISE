# Car LOD + track draw distance for nfs2se.exe (zaps166 NFSIISE 1.4.0, Glide->OpenGL).
# Same values as DDNGL.dll HighDetail=1: car high model up to 200 m (150 m split), track 1000 m, 8000 polys.
# Usage: .\patch3dfx.ps1          apply (backup nfs2se.exe.original made once)
#        .\patch3dfx.ps1 -Revert  restore the original values
param([switch]$Revert, [string]$Exe = 'B:\DEV\NFSIISE 1.4.0\nfs2se.exe')

function M([double]$m) { [uint32]($m * 65536) }
# file offset of each 32-bit immediate, original, new
$patches = @(
    @(0x6B123, (M 25),    (M 200),  'car high model distance (25 m)'),
    @(0x6B143, (M 18.75), (M 150),  'car high model distance, split (18.75 m)'),
    @(0x46AB7, (M 500),   (M 1000), 'track block radius (500 m)'),
    @(0x46AD1, (M 110),   (M 1000), 'track high detail (110 m)'),
    @(0x46AF2, (M 150),   (M 1000), 'track medium detail (150 m)'),
    @(0x46FAE, (M 500),   (M 1000), 'track far clip (500 m)'),
    @(0x46FB8, (M 500),   (M 1000), 'track block radius init'),
    @(0x46FC2, (M 110),   (M 1000), 'track high detail init'),
    @(0x46FCC, (M 150),   (M 1000), 'track medium detail init'),
    @(0x46FD6, [uint32]2000, [uint32]8000, 'track polygons per frame (2000)')
)
$d = [IO.File]::ReadAllBytes($Exe)
$from = if ($Revert) { 2 } else { 1 }
$to   = if ($Revert) { 1 } else { 2 }
$todo = 0
foreach ($p in $patches) {
    $cur = [BitConverter]::ToUInt32($d, $p[0])
    if ($cur -eq $p[$to]) { continue }
    if ($cur -ne $p[$from]) { "unexpected 0x{0:X8} at 0x{1:X} ({2}): wrong exe, nothing changed" -f $cur, $p[0], $p[3]; exit 1 }
    $todo++
}
if ($todo -eq 0) { 'already ' + $(if ($Revert) { 'original' } else { 'patched' }); exit 0 }
$bak = "$Exe.original"
if (-not $Revert -and -not (Test-Path $bak)) { Copy-Item $Exe $bak; "backup: $bak" }
foreach ($p in $patches) {
    [BitConverter]::GetBytes([uint32]$p[$to]).CopyTo($d, $p[0])
    "{0}: 0x{1:X8}" -f $p[3], $p[$to]
}
[IO.File]::WriteAllBytes($Exe, $d)
'ok'
