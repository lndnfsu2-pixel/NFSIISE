# Makes <game>\launcher\logo.png from the official logo the user supplies (black background removed, cropped).
# The logo belongs to EA and stays out of this repository; without logo.png the launcher draws a text logo.
param([string]$Src = 'B:\DEV\need-for-speed-II-special-edition-logo.webp', [string]$Game = 'B:\DEV\NFSIISE 1.4.0')
Add-Type -AssemblyName PresentationCore, System.Drawing
Add-Type -ReferencedAssemblies System.Drawing -TypeDefinition @'
using System; using System.Drawing; using System.Drawing.Imaging; using System.Collections.Generic;
public static class LogoKey {
    // Pixels darker than Lo that connect to the border (or to a large dark area) are background.
    // Background-adjacent pixels get alpha from brightness so the edges stay smooth.
    public static Bitmap Run(Bitmap src, int lo, int hi, int minArea, float[] keep) {
        int w = src.Width, h = src.Height;
        var bmp = new Bitmap(w, h, PixelFormat.Format32bppArgb);
        using (var g = Graphics.FromImage(bmp)) g.DrawImage(src, 0, 0, w, h);
        var d = bmp.LockBits(new Rectangle(0, 0, w, h), ImageLockMode.ReadWrite, PixelFormat.Format32bppArgb);
        var px = new int[w * h];
        System.Runtime.InteropServices.Marshal.Copy(d.Scan0, px, 0, px.Length);
        Func<int, int> mx = c => Math.Max((c >> 16) & 255, Math.Max((c >> 8) & 255, c & 255));
        var comp = new int[w * h]; int id = 0; var bg = new bool[w * h];
        var q = new Queue<int>(); var members = new List<int>();
        for (int i = 0; i < px.Length; i++) {
            if (comp[i] != 0 || mx(px[i]) >= lo) continue;
            id++; members.Clear(); bool border = false; q.Enqueue(i); comp[i] = id;
            while (q.Count > 0) {
                int p = q.Dequeue(); members.Add(p); int x = p % w, y = p / w;
                if (x == 0 || y == 0 || x == w - 1 || y == h - 1) border = true;
                int[] nb = { x > 0 ? p - 1 : -1, x < w - 1 ? p + 1 : -1, y > 0 ? p - w : -1, y < h - 1 ? p + w : -1 };
                foreach (int n in nb) if (n >= 0 && comp[n] == 0 && mx(px[n]) < lo) { comp[n] = id; q.Enqueue(n); }
            }
            if (border || members.Count >= minArea) foreach (int p in members) bg[p] = true;
        }
        // areas that are part of the artwork although they are as dark as the background
        // (top bar of the "II": its chrome fades to black) stay opaque
        var keepMask = new bool[w * h];
        if (keep != null && keep.Length >= 6) {
            var pts = new PointF[keep.Length / 2];
            for (int i = 0; i < pts.Length; i++) pts[i] = new PointF(keep[2 * i] * w, keep[2 * i + 1] * h);
            using (var path = new System.Drawing.Drawing2D.GraphicsPath()) {
                path.AddPolygon(pts);
                var bb = path.GetBounds();
                for (int y = Math.Max(0, (int)bb.Top); y < Math.Min(h, (int)bb.Bottom + 1); y++)
                    for (int x = Math.Max(0, (int)bb.Left); x < Math.Min(w, (int)bb.Right + 1); x++)
                        if (path.IsVisible(x + 0.5f, y + 0.5f)) { bg[y * w + x] = false; keepMask[y * w + x] = true; }
            }
        }
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
            int p = y * w + x; int c = px[p];
            if (bg[p]) { px[p] = 0; continue; }
            bool edge = false;
            for (int dy = -2; dy <= 2 && !edge; dy++) for (int dx = -2; dx <= 2; dx++) {
                int xx = x + dx, yy = y + dy;
                if (xx >= 0 && yy >= 0 && xx < w && yy < h && bg[yy * w + xx]) { edge = true; break; }
            }
            if (!edge || keepMask[p]) continue;
            int m = mx(c); if (m >= hi) continue;
            double a = Math.Max(0, (m - lo * 0.5) / (hi - lo * 0.5));
            int r = (c >> 16) & 255, gg = (c >> 8) & 255, b = c & 255;
            if (a > 0) { r = Math.Min(255, (int)(r / a)); gg = Math.Min(255, (int)(gg / a)); b = Math.Min(255, (int)(b / a)); }
            px[p] = ((int)(a * 255) << 24) | (r << 16) | (gg << 8) | b;
        }
        int x0 = w, y0 = h, x1 = -1, y1 = -1;
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++)
            if (((px[y * w + x] >> 24) & 255) > 8) { x0 = Math.Min(x0, x); x1 = Math.Max(x1, x); y0 = Math.Min(y0, y); y1 = Math.Max(y1, y); }
        System.Runtime.InteropServices.Marshal.Copy(px, 0, d.Scan0, px.Length);
        bmp.UnlockBits(d);
        var crop = bmp.Clone(new Rectangle(x0, y0, x1 - x0 + 1, y1 - y0 + 1), PixelFormat.Format32bppArgb);
        bmp.Dispose();
        return crop;
    }
}
'@
# decode (webp/png/jpg) through WIC, which also reads webp on Windows 10/11
$dec = [System.Windows.Media.Imaging.BitmapDecoder]::Create([uri](Resolve-Path $Src).Path, 'None', 'OnLoad')
$enc = New-Object System.Windows.Media.Imaging.PngBitmapEncoder
$enc.Frames.Add($dec.Frames[0])
$ms = New-Object IO.MemoryStream; $enc.Save($ms); $ms.Position = 0
$img = New-Object System.Drawing.Bitmap $ms
# top bar of the "II" (fractions of the 1920x1080 source)
$keep = [float[]]@(786,241, 1384,241, 1262,297, 1000,300, 805,262)
for ($k = 0; $k -lt $keep.Count; $k += 2) { $keep[$k] /= 1920; $keep[$k + 1] /= 1080 }
$out = [LogoKey]::Run($img, 22, 90, 120, [float[]]$keep)
$dst = Join-Path $Game 'launcher'
New-Item -ItemType Directory -Force $dst | Out-Null
$out.Save((Join-Path $dst 'logo.png'), [System.Drawing.Imaging.ImageFormat]::Png)
Write-Host "logo: $($out.Width)x$($out.Height) -> $dst\logo.png"
$out.Dispose(); $img.Dispose()
