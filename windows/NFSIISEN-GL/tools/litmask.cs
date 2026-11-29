// Same rules as BrakeGlow.c bgLampMask + bgDropIslands, for checking masks offline.
using System;
using System.Collections.Generic;
using System.Drawing;
using System.IO;
using System.Linq;

static class LitMask
{
    static int Luma(Color c) { return (c.R * 3 + c.G * 6 + c.B) / 10; }
    static bool Back(Color c) { return c.R < 40 && c.G > 200 && c.B < 40; }
    static bool Red(Color c) { int m = Math.Max(c.G, c.B); return c.R >= 200 && m * 100 <= c.R * 42; }
    static int Main(string[] a)
    {
        int k = 6; var rows = new List<Bitmap[]>();
        foreach (var d in Directory.GetDirectories(a[0]))
            foreach (var lit in Directory.GetFiles(d, "*_l1*.png"))
            {
                string bn = Path.GetFileNameWithoutExtension(lit), nn = bn.Substring(bn.Length - 2);
                var unl = Directory.GetFiles(d, "*_l0" + nn + ".png").FirstOrDefault();
                var L = new Bitmap(lit); var U = unl != null ? new Bitmap(unl) : null;
                int w = L.Width, h = L.Height; var mask = new bool[w * h]; int red = 0, diff = 0;
                for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { var c = L.GetPixel(x, y); if (!Back(c) && Red(c)) red++; }
                if (U != null)
                    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++)
                    {
                        var c = L.GetPixel(x, y); if (Back(c) || !Red(c)) continue;
                        int ux = ((2 * x + 1) * U.Width) / (2 * w), uy = ((2 * y + 1) * U.Height) / (2 * h), sum = 0, cnt = 0;
                        for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++)
                        { int qx = Math.Min(U.Width - 1, Math.Max(0, ux + dx)), qy = Math.Min(U.Height - 1, Math.Max(0, uy + dy)); sum += Luma(U.GetPixel(qx, qy)); cnt++; }
                        if (Luma(c) - sum / cnt >= 12) { mask[y * w + x] = true; diff++; }
                    }
                if (U == null || diff * 4 < red)
                { diff = 0; for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { var c = L.GetPixel(x, y); mask[y * w + x] = !Back(c) && Red(c); } }
                // islands
                var lab = Enumerable.Repeat(-1, w * h).ToArray(); var sizes = new List<int>();
                for (int i = 0; i < w * h; i++)
                {
                    if (!mask[i] || lab[i] >= 0) continue;
                    int id = sizes.Count, size = 0; var st = new Stack<int>(); st.Push(i); lab[i] = id;
                    while (st.Count > 0) { int p = st.Pop(), px = p % w, py = p / w; size++; for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) { int qx = px + dx, qy = py + dy, q = qy * w + qx; if (qx < 0 || qy < 0 || qx >= w || qy >= h || lab[q] >= 0 || !mask[q]) continue; lab[q] = id; st.Push(q); } }
                    sizes.Add(size);
                }
                int big = sizes.Count > 0 ? sizes.Max() : 0, removed = 0;
                for (int i = 0; i < w * h; i++) if (lab[i] >= 0 && sizes[lab[i]] * 8 < big && sizes[lab[i]] < 16) { mask[i] = false; removed++; }
                Console.WriteLine("{0} l1{1}: islands {2} [{3}] removed {4}", Path.GetFileName(d), nn, sizes.Count, string.Join(",", sizes), removed);
                var M = new Bitmap(w, h);
                for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { var c = L.GetPixel(x, y); M.SetPixel(x, y, mask[y * w + x] ? Color.FromArgb(255, 255, 255) : Color.FromArgb(c.R / 4, c.G / 4, c.B / 4)); }
                rows.Add(new[] { L, M });
            }
        int W = rows.Max(r => (r[0].Width + r[1].Width) * k + 20), H = rows.Sum(r => r[0].Height * k + 6);
        var sheet = new Bitmap(W, H);
        using (var g = Graphics.FromImage(sheet))
        {
            g.Clear(Color.Magenta); g.InterpolationMode = System.Drawing.Drawing2D.InterpolationMode.NearestNeighbor; g.PixelOffsetMode = System.Drawing.Drawing2D.PixelOffsetMode.Half;
            int y = 0; foreach (var r in rows) { g.DrawImage(r[0], 0, y, r[0].Width * k, r[0].Height * k); g.DrawImage(r[1], r[0].Width * k + 20, y, r[1].Width * k, r[1].Height * k); y += r[0].Height * k + 6; }
        }
        sheet.Save(a[1]);
        return 0;
    }
}
