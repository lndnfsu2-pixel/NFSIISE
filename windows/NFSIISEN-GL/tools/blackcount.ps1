param([int]$N = 120, [int]$DelayMs = 15)
# Samples the centre of the primary screen N times and counts (almost) black frames.
Add-Type -ReferencedAssemblies System.Drawing @'
using System; using System.Drawing; using System.Runtime.InteropServices;
public static class BC {
  [DllImport("user32.dll")] public static extern void SetProcessDPIAware();
  public static double Luma(int x, int y, int w, int h) {
    using (var b = new Bitmap(w, h)) { using (var g = Graphics.FromImage(b)) g.CopyFromScreen(x, y, 0, 0, new Size(w, h));
      double s = 0; int n = 0;
      for (int i = 0; i < w; i += 8) for (int j = 0; j < h; j += 8) { var c = b.GetPixel(i, j); s += c.R + c.G + c.B; n++; }
      return s / n / 3; }
  }
}
'@
[BC]::SetProcessDPIAware()
$vals = @(); for ($i = 0; $i -lt $N; $i++) { $vals += [BC]::Luma(1520, 880, 800, 400); Start-Sleep -Milliseconds $DelayMs }
$black = ($vals | Where-Object { $_ -lt 8 }).Count
"samples $N, black $black, min {0:N1}, avg {1:N1}" -f ($vals | Measure-Object -Minimum).Minimum, ($vals | Measure-Object -Average).Average
