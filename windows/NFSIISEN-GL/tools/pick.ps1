# pick.ps1 <tag> <reference.png> [dir]: of the burst shots <tag>_g1..g9.png, copies the one closest to the reference
# picture (same place on the track; HUD and map ignored) to <tag>_go.png. For options whose runs drift in time.
param([string]$Tag, [string]$Ref, [string]$Dir = (Join-Path (Split-Path $PSScriptRoot) 'shots\lshot2'))
Add-Type -AssemblyName System.Drawing
function Small($p) {
  $im = [Drawing.Image]::FromFile($p); $b = New-Object Drawing.Bitmap 160, 90
  $g = [Drawing.Graphics]::FromImage($b); $g.DrawImage($im, 0, 0, 160, 90); $g.Dispose(); $im.Dispose(); return $b
}
$r = Small (Join-Path $Dir $Ref)
$best = $null; $bestS = [double]::MaxValue
foreach ($f in Get-ChildItem $Dir -Filter "${Tag}_g?.png") {
  $b = Small $f.FullName; $s = 0
  for ($y = 10; $y -lt 90; $y += 2) { for ($x = 0; $x -lt 160; $x += 2) {
    if ($x -gt 130 -and $y -gt 60) { continue }   # map
    $p = $b.GetPixel($x, $y); $q = $r.GetPixel($x, $y)
    $s += [math]::Abs($p.R - $q.R) + [math]::Abs($p.G - $q.G) + [math]::Abs($p.B - $q.B) } }
  $b.Dispose(); "$($f.Name) $s"
  if ($s -lt $bestS) { $bestS = $s; $best = $f }
}
$r.Dispose()
if ($best) { Copy-Item $best.FullName (Join-Path $Dir "${Tag}_go.png") -Force; "picked $($best.Name)" }
