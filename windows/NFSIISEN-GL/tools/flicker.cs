// flicker.exe <prefix> <count> [threshold]: finds one-frame "spikes" in a dupshot burst (prefix_NNN.bmp):
// pixels whose luma differs from both neighbouring frames while those two agree (something vanished or
// appeared for exactly one frame). Prints the spike count and bounding box per frame and writes
// prefix_spike_NNN.png (frame with the spike pixels in magenta) for the 8 worst frames.
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Imaging;
using System.Runtime.InteropServices;

static class Flicker
{
    static byte[] Luma(string path, out int w, out int h)
    {
        using (var b = new Bitmap(path))
        {
            w = b.Width; h = b.Height;
            var d = b.LockBits(new Rectangle(0, 0, w, h), ImageLockMode.ReadOnly, PixelFormat.Format24bppRgb);
            var raw = new byte[d.Stride * h];
            Marshal.Copy(d.Scan0, raw, 0, raw.Length);
            b.UnlockBits(d);
            var l = new byte[w * h];
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x)
                {
                    int o = y * d.Stride + x * 3;
                    l[y * w + x] = (byte)((raw[o] * 29 + raw[o + 1] * 150 + raw[o + 2] * 77) >> 8);
                }
            return l;
        }
    }

    static int Main(string[] a)
    {
        string prefix = a[0];
        int n = int.Parse(a[1]);
        int t = a.Length > 2 ? int.Parse(a[2]) : 40;
        int w = 0, h = 0;
        var frames = new byte[n][];
        for (int i = 0; i < n; ++i) frames[i] = Luma(string.Format("{0}_{1:D3}.bmp", prefix, i), out w, out h);
        var results = new List<Tuple<int, int, Rectangle>>();
        for (int k = 1; k + 1 < n; ++k)
        {
            byte[] p = frames[k - 1], c = frames[k], q = frames[k + 1];
            int cnt = 0, x0 = w, y0 = h, x1 = -1, y1 = -1;
            for (int i = 0; i < w * h; ++i)
            {
                int dp = c[i] - p[i], dq = c[i] - q[i], pq = p[i] - q[i];
                if (Math.Abs(dp) > t && Math.Abs(dq) > t && Math.Abs(pq) < t / 2 && (dp > 0) == (dq > 0))
                {
                    ++cnt;
                    int x = i % w, y = i / w;
                    if (x < x0) x0 = x; if (x > x1) x1 = x; if (y < y0) y0 = y; if (y > y1) y1 = y;
                }
            }
            results.Add(Tuple.Create(k, cnt, cnt > 0 ? new Rectangle(x0, y0, x1 - x0 + 1, y1 - y0 + 1) : Rectangle.Empty));
            Console.WriteLine("frame {0:D3}: {1,7} spike px  box {2}", k, cnt, cnt > 0 ? (x0 + "," + y0 + " " + (x1 - x0 + 1) + "x" + (y1 - y0 + 1)) : "-");
        }
        results.Sort((x, y) => y.Item2.CompareTo(x.Item2));
        for (int r = 0; r < Math.Min(8, results.Count) && results[r].Item2 > 0; ++r)
        {
            int k = results[r].Item1;
            using (var b = new Bitmap(string.Format("{0}_{1:D3}.bmp", prefix, k)))
            using (var o = new Bitmap(b))
            {
                byte[] p = frames[k - 1], c = frames[k], q = frames[k + 1];
                for (int i = 0; i < w * h; ++i)
                {
                    int dp = c[i] - p[i], dq = c[i] - q[i], pq = p[i] - q[i];
                    if (Math.Abs(dp) > t && Math.Abs(dq) > t && Math.Abs(pq) < t / 2 && (dp > 0) == (dq > 0))
                        o.SetPixel(i % w, i / w, Color.Magenta);
                }
                o.Save(string.Format("{0}_spike_{1:D3}.png", prefix, k), ImageFormat.Png);
            }
        }
        return 0;
    }
}
