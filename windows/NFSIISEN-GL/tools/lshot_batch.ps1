# Launcher screenshots in batch: runs lshot.ps1 once per option value with the common base settings
# (16:9, DetailLevel 3, CarDetailDistance 25, Sharpen 0, filter 16x, AA 4x, cockpit on, horizon 76, BrakeGlow 2).
# Tag = launcher image name (<option>_<value>_<exe>); files <Tag>_<shot>.png in shots\lshot2. Tags that already have
# their last shot are skipped (-Redo to force). -Part A|B|C|D, -Only <regex> to pick jobs, -List to print them.
param([string]$Part = 'A', [string]$Only = '', [switch]$Redo, [switch]$List, [int]$Cam = 3, [int]$MaxSeconds = 600)
$tools = $PSScriptRoot
$out = Join-Path (Split-Path $tools) 'shots\lshot2'
$base = @{
  sw      = 'ddnfs|AspectRatio|16:9;ddnfs|KeepAspectRatio|1;ddnfs|DetailLevel|3;ddnfs|CarDetailDistance|25'
  swgl    = 'ddngl|AspectRatio|16:9;ddngl|KeepAspectRatio|1;ddngl|DetailLevel|3;ddngl|CarDetailDistance|25;ddngl|Sharpen|0;ddngl|TextureFilter|16;ddngl|FullScreenSize|'
  glide   = 'gd|AspectRatio|16:9;gd|DetailLevel|3;gd|Cockpit|1;gd|HorizonShift|76;gd|FullScreenSize|;dgv:Glide|Antialiasing|4x;dgv:Glide|TMUFiltering|appdriven;dgv:General|ScalingMode|stretched_ar'
  glidegl = 'conf|AspectRatio|16:9;conf|KeepAspectRatio|1;conf|DetailLevel|3;conf|Anisotropy|16;conf|LinearTextureFiltering|1;conf|TextureUpscale|1;conf|BrakeGlow|2;conf|Cockpit|1;conf|CockpitHorizonShift|76;conf|Sharpen|0;conf|FullScreenSize|;conf|FixedRenderingSize|0'
}
$jobs = New-Object Collections.Generic.List[object]
function J($part, $tag, $exe, $set = '', $shots = 'a:6.5 go:9', $extra = @{}) {
  $jobs.Add([pscustomobject]@{ Part = $part; Tag = $tag; Exe = $exe; Set = $set; Shots = $shots; Extra = $extra })
}
$all = 'sw', 'swgl', 'glide', 'glidegl'
$ini = @{ sw = 'ddnfs'; swgl = 'ddngl'; glide = 'gd'; glidegl = 'conf' }
# A: base race of each exe + options that had no picture
foreach ($e in $all) { J A "exe_$e" $e }
foreach ($e in 'sw', 'swgl') { foreach ($v in 15, 60, 200) { J A "cardist_${v}_$e" $e "$($ini[$e])|CarDetailDistance|$v" } }
foreach ($e in 'swgl', 'glidegl') { foreach ($v in 25, 50, 75, 100) { J A "sharpen_${v}_$e" $e "$($ini[$e])|Sharpen|$v" } }
# burst g1..g5 (toolspick.ps1 keeps the frame closest to exe_glidegl_go: these runs drift in time)
foreach ($v in 2, 4) { J A "texscale_${v}_glidegl" glidegl "conf|TextureUpscale|$v" 'g1:7.5 g2:8.2 g3:8.9 g4:9.6 g5:10.3' }
foreach ($v in 'off', '2x', '8x', '16x') { J A "aa_${v}_glide" glide "dgv:Glide|Antialiasing|$v" }
foreach ($v in 2, 1, 0) { J A "brakeglow_${v}_glidegl" glidegl "conf|BrakeGlow|$v" 'go:8.5 brake:9.4' @{ BrakeAt = 9 } }
foreach ($e in 'swgl', 'glide', 'glidegl') {
  foreach ($v in 'native', '640x480', '1920x1080') {
    $s = if ($v -eq 'native') { '' } else { "$($ini[$e])|FullScreenSize|$v" }
    J A "fssize_${v}_$e" $e $s 'a:6.5 go:9' @{ Full = $true }
  }
}
# B: draw distance and texture filter
foreach ($e in $all) { foreach ($v in 0, 1, 2) { J B "detail_${v}_$e" $e "$($ini[$e])|DetailLevel|$v" } }
J B 'filter_0_glide' glide 'dgv:Glide|TMUFiltering|pointsampled'
foreach ($v in '0', '1', '2', '4', '8') { $n = if ([int]$v -ge 2) { "af$v" } else { $v }; J B "filter_${n}_swgl" swgl "ddngl|TextureFilter|$v" }
J B 'filter_0_glidegl' glidegl 'conf|LinearTextureFiltering|0;conf|Anisotropy|0'
J B 'filter_1_glidegl' glidegl 'conf|Anisotropy|0'
J B 'filter_tri_glidegl' glidegl 'conf|Anisotropy|1'
foreach ($v in 2, 4, 8) { J B "filter_af${v}_glidegl" glidegl "conf|Anisotropy|$v" }
# C: cockpit camera (bumper view) and horizon shift
foreach ($e in 'glide', 'glidegl') {
  $k = if ($e -eq 'glide') { 'gd|Cockpit' } else { 'conf|Cockpit' }
  foreach ($v in 1, 0) { J C "cockpit_${v}_$e" $e "$k|$v" 'go:9' @{ Cam = $Cam } }
  $h = if ($e -eq 'glide') { 'gd|HorizonShift' } else { 'conf|CockpitHorizonShift' }
  foreach ($v in 0, 30, 50, 60, 90, 110) { J C "horizon_${v}_$e" $e "$h|$v" 'go:9' @{ Cam = $Cam } }
}
# D: picture shape and window on the desktop
$asp = @{ '43' = @('4:3', '1', 1.3333); '43s' = @('4:3', '0', 0); '1610' = @('16:10', '1', 1.6); '219' = @('21:9', '1', 2.3333) }
foreach ($e in $all) {
  foreach ($a in '43', '43s', '1610', '219') {
    $r, $keep, $shape = $asp[$a]
    $s = if ($e -eq 'glide') {
      "gd|AspectRatio|$r;dgv:General|ScalingMode|" + $(if ($a -eq '43') { 'stretched_4_3' } elseif ($a -eq '43s') { 'stretched' } else { 'stretched_ar' })
    } else { "$($ini[$e])|AspectRatio|$r;$($ini[$e])|KeepAspectRatio|$keep" }
    # nfs2se.exe menus fill the window except in 21:9 (bars above and below): detection frame only there
    $x = if ($e -eq 'glidegl' -and $a -ne '219') { @{} } else { @{ Aspect = $shape } }
    J D "aspect_${a}_$e" $e $s 'a:6.5 go:9' $x
  }
  J D "display_window_$e" $e '' 'a:6.5 go:9' @{ Desktop = $true }
}

$sel = @($jobs | Where-Object { ($Part -eq '*' -or $_.Part -eq $Part) -and (-not $Only -or $_.Tag -match $Only) })
if ($List) { $sel | ForEach-Object { "$($_.Part) $($_.Tag) $($_.Set)" }; return }
# Safety (2026-11-22: NFS2SEA in full screen froze the PC; reset button needed): no NFS2SEA, no full screen, window
# mode only. Each race has a time limit; a race that fails, runs over time or leaves a game process behind stops the
# WHOLE batch (no further tries).
$procs = 'NFS2SEN', 'NFS2SEN-GL', 'NFS2SEA', 'nfs2se'
$i = 0
foreach ($j in $sel) {
  $i++
  if ($j.Exe -eq 'glide' -or $j.Extra.Full) { "skip $($j.Tag) (NFS2SEA / full screen: only with the user present)"; continue }
  $last = ($j.Shots -split '\s+')[-1].Split(':')[0]
  if (-not $Redo -and (Test-Path "$out\$($j.Tag)_$last.png")) { "skip $($j.Tag)"; continue }
  $set = $base[$j.Exe] + $(if ($j.Set) { ';' + $j.Set } else { '' })
  $a = @('-ExecutionPolicy', 'Bypass', '-File', "`"$tools\lshot.ps1`"", '-Exe', $j.Exe, '-Tag', $j.Tag, '-Out', "`"$out`"", '-Set', "`"$set`"", '-Shots', "`"$($j.Shots)`"")
  foreach ($k in $j.Extra.Keys) { $v = $j.Extra[$k]; if ($v -is [bool]) { if ($v) { $a += "-$k" } } else { $a += "-$k"; $a += "$v" } }
  "[$i/$($sel.Count)] $($j.Tag)"
  $p = Start-Process powershell -ArgumentList $a -PassThru -NoNewWindow
  if (-not $p.WaitForExit($MaxSeconds * 1000)) {
    "STOP: $($j.Tag) ran over $MaxSeconds s"
    $p | Stop-Process -Force -ErrorAction SilentlyContinue
    Get-Process $procs -ErrorAction SilentlyContinue | Stop-Process -Force -ErrorAction SilentlyContinue
    # lshot.ps1 was killed before its own restore: put the original settings back
    $bak = Join-Path $out '_state\bak'
    foreach ($f in 'DDNFS.txt', 'DDNGL.txt', 'glidedash.txt', 'dgVoodoo.conf') { Copy-Item (Join-Path $bak $f) "B:\DEV\NFSIISE 1.4.0\$f" -Force }
    Copy-Item (Join-Path $bak 'nfs2se.conf') "$env:APPDATA\.nfs2se\nfs2se.conf" -Force
    break
  }
  Start-Sleep 2
  $left = Get-Process $procs -ErrorAction SilentlyContinue
  if ($left) { "STOP: game still running after $($j.Tag): $($left.ProcessName -join ', ')"; break }
  if (-not (Test-Path "$out\$($j.Tag)_$last.png")) { "STOP: $($j.Tag) failed (no $last shot)"; break }
}
"batch $Part end"
