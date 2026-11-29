param([string]$Name = 'NFS2SEA', [string]$Keys = '', [string]$Out = 'shot', [double]$Delay = 0.6, [double]$Hold = 0.08, [double]$Before = 0)
# Keys: space-separated tokens. Token = key[:holdSeconds] | wait:seconds. Keys: up down left right enter esc space a z x c f1..f10 1..9 tab
Add-Type -ReferencedAssemblies System.Drawing @'
using System; using System.Runtime.InteropServices; using System.Drawing;
public static class G {
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
  [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr h, int c);
  [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr h, ref POINT p);
  [DllImport("user32.dll")] public static extern void keybd_event(byte vk, byte scan, uint flags, UIntPtr extra);
  [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
  [DllImport("user32.dll")] public static extern void SetProcessDPIAware();
  [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L, T, R, B; }
  [StructLayout(LayoutKind.Sequential)] public struct POINT { public int X, Y; }
  public static void Key(byte vk, byte scan, bool ext, int holdMs) {
    uint e = ext ? 1u : 0u;
    keybd_event(vk, scan, 8 | e, UIntPtr.Zero); System.Threading.Thread.Sleep(holdMs);
    keybd_event(vk, scan, 8 | 2 | e, UIntPtr.Zero);
  }
  [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
  [DllImport("user32.dll")] public static extern void mouse_event(uint f, int dx, int dy, uint d, UIntPtr e);
  public static void Click(IntPtr h, int sx, int sy, bool click) {
    RECT r; GetClientRect(h, out r); POINT p = new POINT(); ClientToScreen(h, ref p);
    int w = r.R - r.L; double k = w / (double)Math.Min(w, 800);
    SetCursorPos(p.X + (int)(sx * k), p.Y + (int)(sy * k)); System.Threading.Thread.Sleep(250);
    if (click) { mouse_event(2, 0, 0, 0, UIntPtr.Zero); System.Threading.Thread.Sleep(120); mouse_event(4, 0, 0, 0, UIntPtr.Zero); }
  }
  public static void Shot(IntPtr h, string path) {
    RECT r; GetClientRect(h, out r); POINT p = new POINT(); ClientToScreen(h, ref p);
    int w = r.R - r.L, hh = r.B - r.T; if (w < 10 || hh < 10) return;
    using (var bmp = new Bitmap(w, hh)) { using (var g = Graphics.FromImage(bmp)) g.CopyFromScreen(p.X, p.Y, 0, 0, new Size(w, hh));
      int tw = Math.Min(w, 800); int th = hh * tw / w;
      using (var sm = new Bitmap(bmp, new Size(tw, th))) sm.Save(path, System.Drawing.Imaging.ImageFormat.Png); }
  }
}
'@
[G]::SetProcessDPIAware()
$map = @{ up = @(0x26, 0x48, 1); down = @(0x28, 0x50, 1); left = @(0x25, 0x4B, 1); right = @(0x27, 0x4D, 1); enter = @(0x0D, 0x1C, 0); esc = @(0x1B, 0x01, 0); space = @(0x20, 0x39, 0); tab = @(0x09, 0x0F, 0)
  a = @(0x41, 0x1E, 0); z = @(0x5A, 0x2C, 0); x = @(0x58, 0x2D, 0); c = @(0x43, 0x2E, 0); s = @(0x53, 0x1F, 0); d = @(0x44, 0x20, 0); y = @(0x59, 0x15, 0); n = @(0x4E, 0x31, 0); q = @(0x51, 0x10, 0); r = @(0x52, 0x13, 0); t = @(0x54, 0x14, 0)
  f1 = @(0x70, 0x3B, 0); f2 = @(0x71, 0x3C, 0); f3 = @(0x72, 0x3D, 0); f4 = @(0x73, 0x3E, 0); f5 = @(0x74, 0x3F, 0); f6 = @(0x75, 0x40, 0); f7 = @(0x76, 0x41, 0); f8 = @(0x77, 0x42, 0); f9 = @(0x78, 0x43, 0); f10 = @(0x79, 0x44, 0); f11 = @(0x7A, 0x57, 0); f12 = @(0x7B, 0x58, 0) }
1..9 | % { $map["$_"] = @((0x30 + $_), (0x01 + $_), 0) }
$p = Get-Process $Name -ErrorAction SilentlyContinue | Select -First 1
if (-not $p) { 'GAME NOT RUNNING'; exit 1 }
$h = $p.MainWindowHandle
[G]::ShowWindow($h, 9) | Out-Null; [G]::SetForegroundWindow($h) | Out-Null; Start-Sleep -Milliseconds 300
if ([G]::GetForegroundWindow() -ne $h) { 'WARN: game window not foreground' }
if ($Before -gt 0) { Start-Sleep -Milliseconds ([int]($Before * 1000)) }
foreach ($tok in ($Keys -split '\s+' | ? { $_ })) {
  $k, $arg = $tok -split ':', 2
  if ($k -eq 'wait') { Start-Sleep -Milliseconds ([int]([double]$arg * 1000)); continue }
  if ($k -eq 'altenter') { [G]::keybd_event(0x12, 0x38, 8, [UIntPtr]::Zero); [G]::Key(0x0D, 0x1C, $false, 100); [G]::keybd_event(0x12, 0x38, 10, [UIntPtr]::Zero); Start-Sleep -Milliseconds ([int]($Delay * 1000)); continue }
  if ($k -eq 'move' -or $k -eq 'click') { $xy = $arg -split ','; [G]::Click($h, [int]$xy[0], [int]$xy[1], ($k -eq 'click')); Start-Sleep -Milliseconds ([int]($Delay * 1000)); continue }
  if ($k -eq 'shot') { [G]::Shot($h, "$PSScriptRoot\$arg.png"); continue }
  $m = $map[$k]; if (-not $m) { "unknown key $k"; continue }
  $hold = if ($arg) { [double]$arg } else { $Hold }
  [G]::Key([byte]$m[0], [byte]$m[1], [bool]$m[2], [int]($hold * 1000))
  Start-Sleep -Milliseconds ([int]($Delay * 1000))
}
[G]::Shot($h, "$PSScriptRoot\$Out.png")
if ($p.HasExited) { 'GAME EXITED' } else { "ok -> $Out.png" }

