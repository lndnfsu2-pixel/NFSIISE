// RefPack (QFS) unpack/pack, copied from NFS2Lang\tools\fsh.cs (the pt-BR QFS files were made with this Pack,
// so the installer can patch the unpacked image and re-pack it to the exact same bytes).
using System; using System.Collections.Generic; using System.IO;
namespace NFS2Installer {
public static class Qfs
{
    public static byte[] Unpack(byte[] d)
    {
        if (d.Length < 2 || (d[0] & 0xCE) != 0x00 || (d[0] & 0x10) == 0 || d[1] != 0xFB) return d; // not compressed (0x10FB; 0x30FB in dsh02/dsh09)
        int i = (d[0] & 1) != 0 ? 8 : 5;
        int size = (d[2] << 16) | (d[3] << 8) | d[4];
        var o = new byte[size]; int op = 0;
        while (i < d.Length)
        {
            int b0 = d[i++], plain, copy = 0, off = 0;
            if (b0 < 0x80) { int b1 = d[i++]; plain = b0 & 3; copy = ((b0 & 0x1C) >> 2) + 3; off = ((b0 & 0x60) << 3) + b1 + 1; }
            else if (b0 < 0xC0) { int b1 = d[i++], b2 = d[i++]; plain = (b1 >> 6) & 3; copy = (b0 & 0x3F) + 4; off = ((b1 & 0x3F) << 8) + b2 + 1; }
            else if (b0 < 0xE0) { int b1 = d[i++], b2 = d[i++], b3 = d[i++]; plain = b0 & 3; copy = ((b0 & 0x0C) << 6) + b3 + 5; off = ((b0 & 0x10) << 12) + (b1 << 8) + b2 + 1; }
            else if (b0 < 0xFC) plain = ((b0 & 0x1F) << 2) + 4;
            else { plain = b0 & 3; Array.Copy(d, i, o, op, plain); op += plain; break; }
            Array.Copy(d, i, o, op, plain); i += plain; op += plain;
            for (int k = 0; k < copy; k++, op++) o[op] = o[op - off];
        }
        if (op != size) throw new Exception("RefPack: " + op + " of " + size);
        return o;
    }

    // RefPack with back-references (hash of 3 bytes, window 128 KB)
    public static byte[] Pack(byte[] s)
    {
        var o = new MemoryStream();
        o.WriteByte(0x10); o.WriteByte(0xFB);
        o.WriteByte((byte)(s.Length >> 16)); o.WriteByte((byte)(s.Length >> 8)); o.WriteByte((byte)s.Length);
        var head = new Dictionary<int, List<int>>();
        int lit = 0, p = 0;
        Action<int> flushLit = (int upto) => { };
        while (p < s.Length)
        {
            int bestLen = 0, bestOff = 0;
            if (p + 3 <= s.Length)
            {
                int h = s[p] | (s[p + 1] << 8) | (s[p + 2] << 16);
                List<int> l;
                if (head.TryGetValue(h, out l))
                    for (int k = l.Count - 1, tries = 0; k >= 0 && tries < 64; k--, tries++)
                    {
                        int q = l[k], off = p - q; if (off > 131072) break;
                        int n = 0; while (p + n < s.Length && n < 1028 && s[q + n] == s[p + n]) n++;
                        bool ok = (n >= 3 && off <= 1024) || (n >= 4 && off <= 16384) || (n >= 5);
                        if (ok && n > bestLen) { bestLen = n; bestOff = off; }
                    }
                if (bestLen > 0 && bestOff > 1024 && bestLen < 4) bestLen = 0;
                if (bestLen > 0 && bestOff > 16384 && bestLen < 5) bestLen = 0;
                if (bestLen > 10 && bestOff <= 1024) bestLen = 10;
                if (bestLen > 67 && bestOff <= 16384) bestLen = 67;
            }
            if (bestLen == 0) { Add(head, s, p); p++; lit++; if (lit == 112) { EmitLit(o, s, p - lit, lit); lit = 0; } continue; }
            // literals before the copy: multiples of 4 as plain blocks, 0-3 carried in the copy command
            int big = lit & ~3; if (big > 0) { EmitLit(o, s, p - lit, big); lit -= big; }
            int start = p - lit, off1 = bestOff - 1;
            if (bestOff <= 1024 && bestLen <= 10)
            { o.WriteByte((byte)(((off1 >> 3) & 0x60) | ((bestLen - 3) << 2) | lit)); o.WriteByte((byte)off1); }
            else if (bestOff <= 16384 && bestLen <= 67)
            { o.WriteByte((byte)(0x80 | (bestLen - 4))); o.WriteByte((byte)((lit << 6) | (off1 >> 8))); o.WriteByte((byte)off1); }
            else
            {
                int c = bestLen - 5;
                o.WriteByte((byte)(0xC0 | ((off1 >> 12) & 0x10) | ((c >> 6) & 0x0C) | lit)); o.WriteByte((byte)(off1 >> 8)); o.WriteByte((byte)off1); o.WriteByte((byte)c);
            }
            o.Write(s, start, lit); lit = 0;
            for (int k = 0; k < bestLen; k++) Add(head, s, p + k);
            p += bestLen;
        }
        int b4 = lit & ~3; if (b4 > 0) { EmitLit(o, s, p - lit, b4); lit -= b4; }
        o.WriteByte((byte)(0xFC | lit)); o.Write(s, p - lit, lit);
        return o.ToArray();
    }
    static void Add(Dictionary<int, List<int>> head, byte[] s, int p)
    {
        if (p + 3 > s.Length) return;
        int h = s[p] | (s[p + 1] << 8) | (s[p + 2] << 16);
        List<int> l; if (!head.TryGetValue(h, out l)) head[h] = l = new List<int>();
        l.Add(p);
    }
    static void EmitLit(Stream o, byte[] s, int at, int n) { o.WriteByte((byte)(0xE0 | ((n - 4) >> 2))); o.Write(s, at, n); }
}
}
