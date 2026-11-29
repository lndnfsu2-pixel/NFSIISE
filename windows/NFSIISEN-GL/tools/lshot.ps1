param([ValidateSet('sw', 'swgl', 'glide', 'glidegl')][string]$Exe, [string]$Tag, [string[]]$Set = @(),
      [double]$Aspect = 0, [int]$LoadWait = 24, [string]$Shots = 'count:0 go:9', [string]$Out = '',
      [string]$GameDir = 'B:\DEV\NFSIISE 1.4.0', [switch]$Menu, [int]$Tries = 3, [int]$Cam = 0, [double]$BrakeAt = 0, [switch]$Keep,
      [ValidateSet('', 'dup', 'pw', 'gdi')][string]$Method = '', [switch]$Full, [switch]$Desktop, [string]$ConfigDat = '', [ValidateSet('', 'pad', 'key')][string]$Throttle = '', [switch]$UserPresent)
# Hang safety (2026-11-22: NFS2SEA hung in exclusive full screen, the PC needed the reset button and this script sat 5 h inside
# one capture): every capture has a time limit, a game window that stops answering is not captured (no PrintWindow /
# SetForegroundWindow on it) and ends the run without further tries, the game is waited for after the kill, and
# NFS2SEA in full screen refuses to start without -UserPresent (someone at the PC to press Ctrl+Alt+Del).
# Launcher screenshots: starts one of the 4 exes with temporary settings, enters a race on the track the exe
# has selected and saves full-resolution PNGs of the game window (window mode, 2560x1440) to <Out>\<Tag>_<name>.png. Settings are
# restored afterwards. -Set "file|key|value": file = ddngl, ddnfs, gd (glidedash.txt), conf (nfs2se.conf),
# dgv:<Section> (dgVoodoo.conf). -Shots "name:seconds ...": seconds after the race view loaded; throttle is held
# from 4 s (after GO) until the last shot. -Aspect: picture shape inside the 16:9 screen (0 = fills it).
# -Menu: only capture the main menu (track icon check). -Full: full screen instead of a window (capture = dupshot).
# -Desktop: the race shots are the whole monitor (window on the desktop). -ConfigDat: config.dat copied to
# FEDATA\PC\CONFIG before every start (not for nfs2se.exe; default = shots\lshot2\_state\config_mystic_mclaren.dat).
# Capture: chain of methods, the first that gives a valid picture wins and is kept for the run (log: <Out>\_lshot.log):
#   dup = tools\dupshot\dupshot.exe (DXGI desktop duplication, client area in screen coordinates),
#   pw  = PrintWindow(PW_CLIENTONLY | PW_RENDERFULLCONTENT), gdi = Graphics.CopyFromScreen.
# Invalid = almost all black / one colour, or (race shots) identical to the previous one. Menu/HUD detection tries the
# other methods before concluding "not found". -Method forces the first method to try.
$ErrorActionPreference = 'Stop'
$tools = $PSScriptRoot
if (-not $Out) { $Out = Join-Path (Split-Path $tools) 'shots\lshot' }
if (-not $ConfigDat) { $ConfigDat = Join-Path (Split-Path $tools) 'shots\lshot2\_state\config_mystic_mclaren.dat' }
New-Item -ItemType Directory -Force $Out | Out-Null
$exeFile = @{ sw = 'NFS2SEN.EXE'; swgl = 'NFS2SEN-GL.EXE'; glide = 'NFS2SEA.EXE'; glidegl = 'nfs2se.exe' }[$Exe]
$proc = [IO.Path]::GetFileNameWithoutExtension($exeFile)
$files = @{ ddngl = "$GameDir\DDNGL.txt"; ddnfs = "$GameDir\DDNFS.txt"; gd = "$GameDir\glidedash.txt"
            conf = "$env:APPDATA\.nfs2se\nfs2se.conf"; dgv = "$GameDir\dgVoodoo.conf" }
$logFile = Join-Path $Out '_lshot.log'
function Log($s) { $l = "$(Get-Date -Format 'HH:mm:ss') [$Tag/$Exe] $s"; Add-Content -LiteralPath $logFile -Value $l; $l }
Add-Type -AssemblyName System.Drawing

function Set-Conf($file, $section, $key, $value) {
  $lines = [Collections.Generic.List[string]](Get-Content -LiteralPath $file -Encoding Default)
  $inSec = -not $section; $done = $false
  for ($i = 0; $i -lt $lines.Count; $i++) {
    $l = $lines[$i]
    if ($l -match '^\s*\[(.+)\]') { if ($inSec -and $section -and -not $done) { $lines.Insert($i, "$key = $value"); $done = $true; break }; $inSec = ($matches[1] -eq $section); continue }
    if ($inSec -and $l -match "^\s*$([regex]::Escape($key))\s*=") {
      $lines[$i] = if ($section) { "$key = $value" } else { "$key=$value" }; $done = $true; break }
  }
  if (-not $done) { $lines.Add($(if ($section) { "$key = $value" } else { "$key=$value" })) }
  [IO.File]::WriteAllLines($file, $lines, [Text.Encoding]::Default)
}

Add-Type -ReferencedAssemblies System.Drawing @'
using System; using System.Runtime.InteropServices; using System.Drawing;
public static class LSW {
  [DllImport("user32.dll")] static extern bool GetClientRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] static extern bool ClientToScreen(IntPtr h, ref POINT p);
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
  [DllImport("user32.dll")] public static extern void SetProcessDPIAware();
  [DllImport("user32.dll")] static extern bool PrintWindow(IntPtr h, IntPtr hdc, uint flags);
  [DllImport("user32.dll")] static extern int GetSystemMetrics(int i);
  [DllImport("user32.dll")] static extern bool IsHungAppWindow(IntPtr h);
  [DllImport("user32.dll")] static extern IntPtr SendMessageTimeout(IntPtr h, uint msg, IntPtr w, IntPtr l, uint flags, uint ms, out IntPtr r);
  // window answers messages within 1 s (SMTO_ABORTIFHUNG): PrintWindow/SetForegroundWindow on a hung window can block forever
  public static bool Responds(IntPtr h) {
    if (h == IntPtr.Zero || IsHungAppWindow(h)) return false;
    IntPtr r; return SendMessageTimeout(h, 0, IntPtr.Zero, IntPtr.Zero, 2, 1000, out r) != IntPtr.Zero;
  }
  [StructLayout(LayoutKind.Sequential)] struct RECT { public int L, T, R, B; }
  [StructLayout(LayoutKind.Sequential)] struct POINT { public int X, Y; }
  // client area in screen coordinates: x, y, w, h
  public static int[] Rect(IntPtr h) {
    RECT r; GetClientRect(h, out r); POINT p = new POINT(); ClientToScreen(h, ref p);
    return new int[] { p.X, p.Y, r.R - r.L, r.B - r.T };
  }
  public static int[] Screen() { return new int[] { 0, 0, GetSystemMetrics(0), GetSystemMetrics(1) }; }
  public static Bitmap Gdi(int[] q) {
    if (q[2] < 10 || q[3] < 10) return null;
    var b = new Bitmap(q[2], q[3]); using (var g = Graphics.FromImage(b)) g.CopyFromScreen(q[0], q[1], 0, 0, new Size(q[2], q[3])); return b;
  }
  public static Bitmap Print(IntPtr h, int[] q) {   // PW_CLIENTONLY | PW_RENDERFULLCONTENT
    if (q[2] < 10 || q[3] < 10) return null;
    var b = new Bitmap(q[2], q[3]);
    using (var g = Graphics.FromImage(b)) { IntPtr dc = g.GetHdc(); bool ok = PrintWindow(h, dc, 3); g.ReleaseHdc(dc); if (!ok) { b.Dispose(); return null; } }
    return b;
  }
  // sampled signature + validity: not almost all black, more than a couple of colours
  public static string Sig(Bitmap b, out bool valid) {
    var sb = new System.Text.StringBuilder(); int dark = 0, n = 0; var cols = new System.Collections.Generic.HashSet<int>();
    for (int j = 1; j < 24; j++) for (int i = 1; i < 40; i++) {
      var c = b.GetPixel(b.Width * i / 40, b.Height * j / 24); n++;
      if (c.R + c.G + c.B < 30) dark++;
      cols.Add((c.R >> 3) << 10 | (c.G >> 3) << 5 | (c.B >> 3)); sb.Append(c.ToArgb().ToString("x"));
    }
    valid = dark < n * 0.97 && cols.Count > 3; return sb.ToString();
  }
}
'@
[LSW]::SetProcessDPIAware()
$script:methods = @('dup', 'pw', 'gdi')
$script:cur = if ($Method) { $Method } else { '' }
$script:lastSig = @{}
$dupExe = Join-Path $tools 'dupshot\dupshot.exe'
$dupTmp = Join-Path $Out '_dup.bmp'
function SnapWith($m, [switch]$Desk) {   # Bitmap of the game window's client area (or the monitor) with method $m, or $null
  $p = Get-Process $proc -ErrorAction SilentlyContinue | Select-Object -First 1
  if (-not $p) { return $null }
  $h = $p.MainWindowHandle
  if (-not [LSW]::Responds($h)) {   # hung (or no window yet): only gdi, which does not talk to the window
    if ($h -ne [IntPtr]::Zero -and -not $script:hungSince) { $script:hungSince = Get-Date }
    if ($script:hungSince -and ((Get-Date) - $script:hungSince).TotalSeconds -gt 30) { throw 'HUNG: game window not responding for 30 s' }
    if ($m -ne 'gdi') { return $null }
  } else {
    $script:hungSince = $null
    [LSW]::SetForegroundWindow($h) | Out-Null; Start-Sleep -Milliseconds 150
  }
  $q = if ($Desk) { [LSW]::Screen() } else { [LSW]::Rect($h) }
  if ($q[2] -lt 10 -or $q[3] -lt 10) { return $null }
  try {
    switch ($m) {
      'dup' {
        Remove-Item $dupTmp -ErrorAction SilentlyContinue
        $dp = Start-Process $dupExe -ArgumentList "`"$dupTmp`" $($q[0]) $($q[1]) $($q[2]) $($q[3])" -PassThru -WindowStyle Hidden
        if (-not $dp.WaitForExit(5000)) { $dp | Stop-Process -Force -ErrorAction SilentlyContinue; Log 'dupshot over 5 s: killed' | Out-Null; return $null }
        if (-not (Test-Path $dupTmp)) { return $null }
        $i = [Drawing.Bitmap]::FromFile($dupTmp); $b = New-Object Drawing.Bitmap $i; $i.Dispose(); return $b
      }
      'pw' { if ($Desk) { return $null }; return [LSW]::Print($h, $q) }
      'gdi' { return [LSW]::Gdi($q) }
    }
  } catch { return $null }
}
function Order { if ($script:cur) { @($script:cur) + @($script:methods | Where-Object { $_ -ne $script:cur }) } else { $script:methods } }
function Use($m, $why) { if ($script:cur -ne $m) { Log "capture method = $m ($why)" | Out-Null; $script:cur = $m } }
# first valid picture in the method chain; -Moving: a picture identical to the previous one of that method is stale
function Snap([switch]$Moving, [switch]$Desk) {
  $fallback = $null
  foreach ($m in (Order)) {
    $b = SnapWith $m -Desk:$Desk; if (-not $b) { continue }
    $v = $false; $s = [LSW]::Sig($b, [ref]$v)
    $stale = $Moving -and $script:lastSig[$m] -eq $s; $script:lastSig[$m] = $s
    if ($v -and -not $stale) { if ($fallback) { $fallback.Dispose() }; Use $m 'valid picture'; return $b }
    if (-not $fallback) { $fallback = $b } else { $b.Dispose() }
  }
  if ($fallback) { return $fallback }
  return New-Object Drawing.Bitmap 800, 450
}
# frame of the picture inside the window, scaled to 800x450 (same coordinates as race.ps1)
function Scale($b) {
  $W = $b.Width; $H = $b.Height; $pw = $W; $ph = $H
  if ($Aspect -gt 0) { if ($Aspect -gt $W / $H) { $ph = [int]($W / $Aspect) } else { $pw = [int]($H * $Aspect) } }
  $r = New-Object Drawing.Rectangle ([int](($W - $pw) / 2)), ([int](($H - $ph) / 2)), $pw, $ph
  $s = New-Object Drawing.Bitmap 800, 450
  $g = [Drawing.Graphics]::FromImage($s); $g.DrawImage($b, (New-Object Drawing.Rectangle 0, 0, 800, 450), $r, 'Pixel'); $g.Dispose(); $b.Dispose()
  return $s
}
# detection with every method: returns [Ok, 800x450 Bitmap]; the method that passes becomes the current one
function Probe([scriptblock]$test) {
  $last = $null
  foreach ($m in (Order)) {
    $raw = SnapWith $m; if (-not $raw) { continue }
    $b = Scale $raw
    if (& $test $b) { if ($last) { $last.Dispose() }; Use $m 'detection passed'; return @($true, $b) }
    if ($last) { $last.Dispose() }; $last = $b
  }
  if (-not $last) { $last = New-Object Drawing.Bitmap 800, 450 }
  return @($false, $last)
}
function Frac($bmp, $x0, $x1, $y0, $y1, [scriptblock]$px) {
  $sum = 0; $n = 0
  for ($x = $x0; $x -lt $x1; $x += 2) { for ($y = $y0; $y -lt $y1; $y += 2) { $c = $bmp.GetPixel($x, $y); if (& $px $c) { $sum++ }; $n++ } }
  return $sum / $n
}
function Lit($bmp, $x0, $x1, $y0, $y1) { (Frac $bmp $x0 $x1 $y0 $y1 { param($c) $c.R -gt 230 -and $c.G -gt 230 -and $c.B -gt 230 }) -gt 0.08 }
# "location" item (dark text) of the main menu; the "game setup" submenu has the orange panel too but not this item
function HasLocation($bmp) { (Frac $bmp 120 215 148 166 { param($c) $c.R -lt 90 -and $c.G -lt 90 }) -gt 0.03 }
function Skulls($bmp) { Frac $bmp 650 775 90 165 { param($c) $c.R -gt 110 -and $c.G -gt 60 -and $c.B -lt 50 -and $c.G -lt $c.R } }   # Mystic Peaks icon (skulls; reference ~0.25)
function IsMenu($bmp) {   # orange left panel of the main menu
  $o = 0; $n = 0
  for ($x = 10; $x -lt 110; $x += 5) { for ($y = 120; $y -lt 420; $y += 10) { $c = $bmp.GetPixel($x, $y); if ($c.R -gt 150 -and $c.G -gt 80 -and $c.B -lt 110 -and $c.R -gt $c.B + 60) { $o++ }; $n++ } }
  return ($o / $n) -gt 0.5
}
function IsHud($bmp) {   # red OMEGA timer box at the top of the race HUD
  $r = 0; $n = 0
  for ($x = 250; $x -lt 400; $x += 4) { for ($y = 3; $y -lt 28; $y += 3) { $c = $bmp.GetPixel($x, $y); if ($c.R -gt 170 -and $c.G -lt 70 -and $c.B -lt 70) { $r++ }; $n++ } }
  return ($r / $n) -gt 0.3
}
function Key($keys) { & "$tools\drive.ps1" -Name $proc -Keys $keys -Out '..\shots\lshot\_drive' | Out-Null }
function Pad { & "$tools\vpad\pad.ps1" @args }

if ($Full -and $Exe -eq 'glide' -and -not $UserPresent) {
  Log 'refused: NFS2SEA in full screen needs -UserPresent (it froze the PC on 2026-11-22)' | Out-Null
  throw 'NFS2SEA in full screen needs -UserPresent'
}
# kill the game and wait until it is really gone; NFS2SEA (dgVoodoo exclusive full screen) also gets 10 s for the
# display mode to come back before anything else starts (the 2026-11-22 hang started 4 s after such a kill)
function Stop-Game {
  $ps = @(Get-Process $proc -ErrorAction SilentlyContinue); if (-not $ps) { return }
  $ps | Stop-Process -Force -ErrorAction SilentlyContinue
  foreach ($p in $ps) { if (-not $p.WaitForExit(10000)) { Log "game process $($p.Id) did not exit 10 s after the kill" | Out-Null; throw 'HUNG: game cannot be closed' } }
  if ($Exe -eq 'glide') { Start-Sleep 10 }
}

$backup = @{}
foreach ($k in $files.Keys) { if (Test-Path $files[$k]) { $backup[$k] = [IO.File]::ReadAllBytes($files[$k]) } }
$vp = $null
try {
  # window mode, same size in all 4 versions (capture = the window's client area); -Full = full screen
  if ($Full) {
    $win = @{ sw = @('ddnfs|Windowed|0'); swgl = @('ddngl|Windowed|0'); glidegl = @('conf|StartInFullScreen|1'); glide = @('dgv:General|FullScreenMode|true') }[$Exe]
    if (-not $Method) { $script:cur = 'dup' }
  } else {
    $win = @{ sw = @('ddnfs|Windowed|1', 'ddnfs|WindowSize|2560x1440'); swgl = @('ddngl|Windowed|1', 'ddngl|WindowSize|2560x1440')
              glidegl = @('conf|StartInFullScreen|0', 'conf|WindowSize|2560x1440')
              glide = @('dgv:General|FullScreenMode|false', 'dgv:Glide|Resolution|h:2560, v:1440') }[$Exe]
  }
  $Set = @($Set | ForEach-Object { $_ -split ';' } | Where-Object { $_ })   # "a|b|c;d|e|f" (powershell -File passes one string)
  foreach ($s in @($win) + @($Set)) {
    $f, $key, $val = $s -split '\|', 3
    $sec = $null; if ($f -like 'dgv:*') { $sec = $f.Substring(4); $f = 'dgv' }
    Set-Conf $files[$f] $sec $key $val
  }
  Log "start: $($Set -join '; ')$(if ($Full) { ' [full screen]' })" | Out-Null
  $usePad = if ($Throttle) { $Throttle -eq 'pad' } else { $Exe -eq 'glidegl' }   # nfs2se.exe ignores the arrow keys
  $result = 'failed'
  for ($try = 1; $try -le $Tries; $try++) {
    Stop-Game; Start-Sleep 1; $script:hungSince = $null
    if ($Exe -ne 'glidegl' -and (Test-Path $ConfigDat)) { Copy-Item $ConfigDat "$GameDir\FEDATA\PC\CONFIG\config.dat" -Force }
    $glDat = Join-Path (Split-Path $ConfigDat) 'config_glidegl_mystic.dat'   # nfs2se.exe has its own save in %AppData%
    if ($Exe -eq 'glidegl' -and (Test-Path $glDat)) { Copy-Item $glDat "$env:APPDATA\.nfs2se\config\config.dat" -Force }
    if ($usePad) {
      Get-Process vpad -ErrorAction SilentlyContinue | Stop-Process -Force
      Remove-Item "$tools\vpad\cmd.txt*" -ErrorAction SilentlyContinue; New-Item "$tools\vpad\cmd.txt" -ItemType File | Out-Null
      $vp = Start-Process "$tools\vpad\vpad.exe" -ArgumentList "`"$tools\vpad\cmd.txt`"" -PassThru -WindowStyle Hidden; Start-Sleep 2
    }
    Start-Process -FilePath (Join-Path $GameDir $exeFile) -WorkingDirectory $GameDir | Out-Null
    Start-Sleep 14
    Key ''   # bring the game window to the front (no key)
    $ok = $false; $sub = 0
    $tMenu = (Get-Date).AddSeconds(150)   # no Esc ever: the intro ends by itself (Esc on the menu opens "exit")
    while ((Get-Date) -lt $tMenu) {
      $m, $b = Probe { param($x) IsMenu $x }
      if ($m) {
        if (HasLocation $b) {
          if (Lit $b 118 210 125 141) {
            $ok = $true; $b.Dispose(); Start-Sleep 4   # globe and track/car icons appear a moment later
            $b = Scale (Snap); Log "main menu ok, skulls=$([math]::Round((Skulls $b), 3)) (Mystic ~0.2-0.36) method=$($script:cur)" | Out-Null
            $b.Save("$Out\${Tag}_menu.png"); $b.Dispose(); break }
          $sub = 0
        } else { $sub++ }
      }
      $b.Save("$Out\${Tag}_wait.png"); $b.Dispose()
      if ($sub -ge 3) { break }   # orange panel without "location" = game setup submenu: kill and start again
      Start-Sleep 2   # no key at all: the intro ends by itself (Enter could land on the menu and open "game setup"; never Esc)
    }
    if ($sub -ge 3) { Log "submenu (game setup) instead of the main menu: restart (try $try)"; continue }
    if (-not $ok) { Log "main menu not found (try $try)"; continue }
    if ($Menu) { $result = 'ok'; break }
    $ok = $false
    for ($i = 0; $i -lt 10; $i++) {
      Key 'down:0.4 wait:1.2'
      $lit, $b = Probe { param($x) Lit $x 128 206 296 326 }; $b.Dispose()
      if ($lit) { $ok = $true; break }
    }
    if (-not $ok) { Log "RACE not highlighted (try $try)"; continue }
    Key 'enter:0.4'
    Start-Sleep 5
    $ok = $false; $tEnd = (Get-Date).AddSeconds($LoadWait + 20)
    while ((Get-Date) -lt $tEnd) {
      $hud, $b = Probe { param($x) IsHud $x }; if ($hud) { $b.Save("$Out\${Tag}_check.png") }; $b.Dispose()
      if ($hud) { $ok = $true; break }
    }
    if (-not $ok) { Log "race HUD not found (try $try)"; continue }
    $t0 = Get-Date; $gas = $false; $braked = $false
    if ($Cam -gt 0) {   # camera button: C on the keyboard; RB on the virtual pad for nfs2se.exe (its player one is all pad)
      Start-Sleep -Milliseconds 1500
      if ($usePad) { $cmds = @(1..$Cam | ForEach-Object { "tap RB 500"; "wait 1500" }); & "$tools\vpad\pad.ps1" @cmds } else { Key ((1..$Cam | ForEach-Object { "c:0.3 wait:0.5" }) -join " ") }
    }
    $list = @($Shots -split '\s+' | Where-Object { $_ } | ForEach-Object { $n, $sec = $_ -split ':'; [pscustomobject]@{ N = $n; T = [double]$sec } } | Sort-Object T)
    foreach ($sh in $list) {
      if (-not $gas -and $sh.T -gt 4) {
        while (((Get-Date) - $t0).TotalSeconds -lt 4) { Start-Sleep -Milliseconds 50 }
        if ($usePad) { Pad 'rt 1' } else { & "$tools\drive.ps1" -Name $proc -Keys '' -Out '..\shots\lshot\_drive' | Out-Null; Add-Type -Name K -Namespace LS -MemberDefinition '[DllImport("user32.dll")] public static extern void keybd_event(byte v, byte s, uint f, UIntPtr e);' -ErrorAction SilentlyContinue; [LS.K]::keybd_event(0x26, 0x48, 9, [UIntPtr]::Zero) }
        $gas = $true
      }
      if ($BrakeAt -gt 0 -and $sh.T -gt $BrakeAt -and -not $braked) {
        while (((Get-Date) - $t0).TotalSeconds -lt $BrakeAt) { Start-Sleep -Milliseconds 50 }
        if ($usePad) { Pad "rt 0" "lt 1" } else { [LS.K]::keybd_event(0x26, 0x48, 11, [UIntPtr]::Zero); [LS.K]::keybd_event(0x28, 0x50, 9, [UIntPtr]::Zero) }
        $braked = $true
      }
      while (((Get-Date) - $t0).TotalSeconds -lt $sh.T) { Start-Sleep -Milliseconds 50 }
      $pic = Snap -Moving -Desk:$Desktop; $pic.Save("$Out\${Tag}_$($sh.N).png", [Drawing.Imaging.ImageFormat]::Png); $pic.Dispose()
    }
    if ($gas -and -not $usePad) { [LS.K]::keybd_event(0x26, 0x48, 11, [UIntPtr]::Zero) }
    if ($braked -and -not $usePad) { [LS.K]::keybd_event(0x28, 0x50, 11, [UIntPtr]::Zero) }
    if ($gas -and $usePad) { Pad 'reset' }
    $result = 'ok'
    break
  }
  Log "$result (try $try) method=$($script:cur)"
}
catch {
  Log "STOP: $_ (no further tries)" | Out-Null
  if ('LS.K' -as [type]) { [LS.K]::keybd_event(0x26, 0x48, 11, [UIntPtr]::Zero); [LS.K]::keybd_event(0x28, 0x50, 11, [UIntPtr]::Zero) }   # release held arrows
  $hungExit = $true
}
finally {
  if (-not $Keep) { try { Stop-Game } catch { Log "STOP: $_" | Out-Null } }
  if ($vp) { Get-Process vpad -ErrorAction SilentlyContinue | Stop-Process -Force }
  Start-Sleep 1
  if (-not $Keep) { foreach ($k in $backup.Keys) { [IO.File]::WriteAllBytes($files[$k], $backup[$k]) } }
  Remove-Item $dupTmp -ErrorAction SilentlyContinue
}
if ($hungExit) { exit 3 }
