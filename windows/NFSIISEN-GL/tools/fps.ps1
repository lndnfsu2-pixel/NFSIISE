param([string]$Name = 'NFS2SEN', [double]$Seconds = 4, [switch]$Throttle)
# Measures real game frame rate: grabs a region of the client area repeatedly and counts distinct consecutive frames.
# Holds the accelerator (Up) during the measurement so the scene keeps changing.
Add-Type -ReferencedAssemblies System.Drawing @'
using System; using System.Runtime.InteropServices; using System.Drawing; using System.Drawing.Imaging;
public static class F {
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
  [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr h, ref POINT p);
  [DllImport("user32.dll")] public static extern void keybd_event(byte vk, byte scan, uint flags, UIntPtr extra);
  [DllImport("user32.dll")] public static extern void SetProcessDPIAware();
  [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L, T, R, B; }
  [StructLayout(LayoutKind.Sequential)] public struct POINT { public int X, Y; }
  public static string Measure(IntPtr h, double secs) {
    RECT r; GetClientRect(h, out r); POINT p = new POINT(); ClientToScreen(h, ref p);
    int w = r.R - r.L, hh = r.B - r.T;
    // region: middle band of the screen (road/scenery), avoiding HUD counters
    int rx = p.X + w * 3 / 8, ry = p.Y + hh * 3 / 8, rw = w / 4, rh = hh / 10;
    keybd_event(0x26, 0x48, 8 | 1, UIntPtr.Zero);
    var bmp = new Bitmap(rw, rh, PixelFormat.Format32bppArgb); var g = Graphics.FromImage(bmp);
    long prev = 0; int grabs = 0, changes = 0; var sw = System.Diagnostics.Stopwatch.StartNew();
    var buf = new byte[rw * rh * 4];
    while (sw.Elapsed.TotalSeconds < secs) {
      g.CopyFromScreen(rx, ry, 0, 0, new Size(rw, rh)); grabs++;
      var d = bmp.LockBits(new Rectangle(0, 0, rw, rh), ImageLockMode.ReadOnly, PixelFormat.Format32bppArgb);
      Marshal.Copy(d.Scan0, buf, 0, buf.Length); bmp.UnlockBits(d);
      long hsh = 1469598103934665603; for (int i = 0; i < buf.Length; i += 16) { hsh ^= buf[i]; hsh *= 1099511628211; }
      if (hsh != prev) changes++; prev = hsh;
    }
    keybd_event(0x26, 0x48, 8 | 2 | 1, UIntPtr.Zero);
    double t = sw.Elapsed.TotalSeconds;
    return string.Format("game ~{0:F1} distinct fps (sampler {1:F0} grabs/s over {2:F1}s, region {3}x{4})", changes / t, grabs / t, t, rw, rh);
  }
}
'@
[F]::SetProcessDPIAware()
$p = Get-Process $Name -ErrorAction SilentlyContinue | Select -First 1
if (-not $p) { 'GAME NOT RUNNING'; exit 1 }
[F]::SetForegroundWindow($p.MainWindowHandle) | Out-Null; Start-Sleep -Milliseconds 300
[F]::Measure($p.MainWindowHandle, $Seconds)
