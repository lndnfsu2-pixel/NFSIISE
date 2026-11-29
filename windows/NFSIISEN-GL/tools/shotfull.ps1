param([string]$Name = 'NFS2SEN-GL', [string]$Out = 'full', [int]$X = 0, [int]$Y = 0, [int]$W = 0, [int]$H = 0)
# Full resolution capture of the game client area (or a region of it), saved to ..\shots\<Out>.png
Add-Type -ReferencedAssemblies System.Drawing @'
using System; using System.Runtime.InteropServices; using System.Drawing;
public static class SF {
  [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr h, ref POINT p);
  [DllImport("user32.dll")] public static extern void SetProcessDPIAware();
  [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L, T, R, B; }
  [StructLayout(LayoutKind.Sequential)] public struct POINT { public int X, Y; }
  public static void Shot(IntPtr h, string path, int x, int y, int w, int hh) {
    RECT r; GetClientRect(h, out r); POINT p = new POINT(); ClientToScreen(h, ref p);
    if (w <= 0) { w = r.R - r.L; hh = r.B - r.T; }
    using (var bmp = new Bitmap(w, hh)) { using (var g = Graphics.FromImage(bmp)) g.CopyFromScreen(p.X + x, p.Y + y, 0, 0, new Size(w, hh));
      bmp.Save(path, System.Drawing.Imaging.ImageFormat.Png); }
  }
}
'@
[SF]::SetProcessDPIAware()
$p = Get-Process $Name -ErrorAction SilentlyContinue | Select -First 1
if (-not $p) { 'GAME NOT RUNNING'; exit 1 }
$path = Join-Path (Join-Path $PSScriptRoot '..\shots') "$Out.png"
[SF]::Shot($p.MainWindowHandle, $path, $X, $Y, $W, $H)
"ok -> $path"
