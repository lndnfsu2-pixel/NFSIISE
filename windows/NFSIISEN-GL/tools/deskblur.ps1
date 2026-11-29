# deskblur.ps1 <tag> [dir]: for the launcher's "window" picture. Finds the game window in <tag>_go.png (whole monitor,
# lshot -Desktop) by matching the race HUD bar of <tag>_check.png, then writes <tag>_desk.png: the window sharp, the rest
# of the desktop blurred and darkened (no private windows in the picture), cropped to the window plus a margin.
param([string]$Tag, [string]$Dir = (Join-Path (Split-Path $PSScriptRoot) 'shots\lshot2'))
Add-Type -ReferencedAssemblies System.Drawing @'
using System; using System.Drawing; using System.Drawing.Imaging; using System.Runtime.InteropServices;
public static class DeskBlur {
  static byte[] Px(Bitmap b, out int stride) {
    var d = b.LockBits(new Rectangle(0, 0, b.Width, b.Height), ImageLockMode.ReadOnly, PixelFormat.Format24bppRgb);
    stride = d.Stride; var a = new byte[stride * b.Height]; Marshal.Copy(d.Scan0, a, 0, a.Length); b.UnlockBits(d); return a;
  }
  static Bitmap Scale(Image src, int w, int h) {
    var b = new Bitmap(w, h, PixelFormat.Format24bppRgb);
    using (var g = Graphics.FromImage(b)) { g.InterpolationMode = System.Drawing.Drawing2D.InterpolationMode.HighQualityBilinear; g.DrawImage(src, 0, 0, w, h); }
    return b;
  }
  // window client rectangle (full-resolution desktop pixels) for a client of size cw x ch
  public static Rectangle Find(Bitmap desk, Bitmap check, int cw, int ch) {
    const int f = 4;
    int dw = desk.Width / f, dh = desk.Height / f, tw = cw / f, th = ch / f;
    using (var d = Scale(desk, dw, dh)) using (var t = Scale(check, tw, th)) {
      int ds, ts; var D = Px(d, out ds); var T = Px(t, out ts);
      int bar = th / 10;   // top HUD bar (speed, OMEGA timer, position, lap): the same in every frame
      long best = long.MaxValue; int bx = 0, by = 0;
      for (int y = 0; y + th <= dh; y++) for (int x = 0; x + tw <= dw; x++) {
        long s = 0;
        for (int j = 0; j < bar && s < best; j += 2) for (int i = 0; i < tw; i += 2) {
          int p = (y + j) * ds + (x + i) * 3, q = j * ts + i * 3;
          s += Math.Abs(D[p] - T[q]) + Math.Abs(D[p + 1] - T[q + 1]) + Math.Abs(D[p + 2] - T[q + 2]);
        }
        if (s < best) { best = s; bx = x; by = y; }
      }
      return new Rectangle(bx * f, by * f, cw, ch);
    }
  }
  public static Bitmap Compose(Bitmap desk, Rectangle win, int margin) {
    var outR = Rectangle.Intersect(new Rectangle(win.X - margin, win.Y - margin * 2, win.Width + margin * 2, win.Height + margin * 3),
                                   new Rectangle(0, 0, desk.Width, desk.Height));
    var res = new Bitmap(outR.Width, outR.Height, PixelFormat.Format24bppRgb);
    using (var g = Graphics.FromImage(res)) {
      using (var small = Scale(desk.Clone(outR, PixelFormat.Format24bppRgb), Math.Max(1, outR.Width / 24), Math.Max(1, outR.Height / 24))) {
        g.InterpolationMode = System.Drawing.Drawing2D.InterpolationMode.HighQualityBicubic;
        g.DrawImage(small, new Rectangle(-12, -12, outR.Width + 24, outR.Height + 24));   // heavy blur
      }
      using (var dark = new SolidBrush(Color.FromArgb(110, 0, 0, 0))) g.FillRectangle(dark, 0, 0, outR.Width, outR.Height);
      // the window: client area plus its title bar (about 1.6% of the client height above it), sharp
      int bar = (int)(win.Height * 0.022);
      var wr = new Rectangle(win.X, win.Y - bar, win.Width, win.Height + bar);
      g.DrawImage(desk, new Rectangle(wr.X - outR.X, wr.Y - outR.Y, wr.Width, wr.Height), wr, GraphicsUnit.Pixel);
    }
    return res;
  }
}
'@
$go = [Drawing.Bitmap]::FromFile((Join-Path $Dir "${Tag}_go.png"))
$chk = [Drawing.Bitmap]::FromFile((Join-Path $Dir "${Tag}_check.png"))
$r = [DeskBlur]::Find($go, $chk, 2560, 1440)
"$Tag window at $($r.X),$($r.Y) ($($r.Width)x$($r.Height)) on $($go.Width)x$($go.Height)"
$res = [DeskBlur]::Compose($go, $r, 160)
$res.Save((Join-Path $Dir "${Tag}_desk.png"), [Drawing.Imaging.ImageFormat]::Png)
$res.Dispose(); $go.Dispose(); $chk.Dispose()
