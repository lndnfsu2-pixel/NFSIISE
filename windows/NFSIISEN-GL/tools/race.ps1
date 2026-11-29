param([string]$Exe = 'NFS2SEN-GL.EXE', [hashtable]$Env = @{}, [string]$Tag = 'race', [string]$After = '', [int]$LoadWait = 25,
      [string]$GameDir = 'B:\DEV\NFSIISE 1.4.0', [switch]$Keep, [double]$Aspect = 0)
# Starts the game, skips the intro, selects RACE in the main menu with the keyboard (keys held
# 0.3 s: the menus run at ~6-15 fps and short presses are missed), waits for the race and takes
# screenshots (shots\<Tag>_*.png). -After: extra drive.ps1 keys in the race. Closes the game
# unless -Keep. -Aspect: shape of the picture when it has black bars on a 16:9 screen (4:3 = 1.333,
# 21:9 = 2.333); the menu positions checked below are remapped to it (0 = picture fills the window).
$name = [IO.Path]::GetFileNameWithoutExtension($Exe)
Get-Process $name -ErrorAction SilentlyContinue | Stop-Process -Force
Start-Sleep 1
foreach ($k in $Env.Keys) { Set-Item "env:$k" $Env[$k] }
$p = Start-Process -FilePath (Join-Path $GameDir $Exe) -WorkingDirectory $GameDir -PassThru
foreach ($k in $Env.Keys) { Remove-Item "env:$k" -ErrorAction SilentlyContinue }
Start-Sleep 16
$d = Join-Path $PSScriptRoot 'drive.ps1'
# Move down until RACE is highlighted (white text) - presses are sometimes missed.
Add-Type -AssemblyName System.Drawing
function Lit($png, $x0, $x1, $y0, $y1) {
  if ($Aspect -gt 0) {
    $pw = 800; $ph = 450
    if ($Aspect -gt 800 / 450) { $ph = 800 / $Aspect } else { $pw = 450 * $Aspect }
    $ox = (800 - $pw) / 2; $oy = (450 - $ph) / 2
    $x0 = [int]($ox + $x0 * $pw / 800); $x1 = [int]($ox + $x1 * $pw / 800)
    $y0 = [int]($oy + $y0 * $ph / 450); $y1 = [int]($oy + $y1 * $ph / 450)
  }
  $b = [System.Drawing.Bitmap]::FromFile($png); $sum = 0; $n = 0
  for ($x = $x0; $x -lt $x1; $x += 3) { for ($y = $y0; $y -lt $y1; $y += 3) { $c = $b.GetPixel($x, $y); if ($c.R -gt 230 -and $c.G -gt 230 -and $c.B -gt 230) { $sum++ }; $n++ } }
  $b.Dispose(); return ($sum / $n) -gt 0.08
}
$shot = Join-Path $PSScriptRoot "..\shots\${Tag}_menu_race.png"
# Skip the intro with Esc until the main menu shows ('game setup' highlighted). Esc on the
# main menu itself would open the exit dialog.
$menu = Join-Path $PSScriptRoot "..\shots\${Tag}_menu.png"
for ($i = 0; $i -lt 8; $i++) {
  & $d -Name $name -Out "..\shots\${Tag}_menu" | Out-Null
  if (Lit $menu 118 210 125 141) { break }
  & $d -Name $name -Keys 'esc:0.4 wait:4' -Out "..\shots\${Tag}_menu" | Out-Null
}
for ($i = 0; $i -lt 10; $i++) {
  & $d -Name $name -Keys 'down:0.4 wait:1.2' -Out "..\shots\${Tag}_menu_race" | Out-Null
  if (Lit $shot 128 206 296 326) { break }
}
& $d -Name $name -Keys 'enter:0.4' -Out "..\shots\${Tag}_menu_enter"
Start-Sleep $LoadWait
& $d -Name $name -Out "..\shots\${Tag}_start"
if ($After) { & $d -Name $name -Keys $After -Out "..\shots\${Tag}_after" }
if (-not $Keep) { Start-Sleep 1; Get-Process $name -ErrorAction SilentlyContinue | Stop-Process -Force }
