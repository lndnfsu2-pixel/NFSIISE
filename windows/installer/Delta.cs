// Minimal binary delta (copy/insert) used to rebuild modified game files from the user's own originals.
// A delta holds only the bytes that are NEW in the target; everything else is copied from the base file.
// Format (little endian): "NFD1", int baseLen, 16 bytes base MD5, int targetLen, 16 bytes target MD5, then ops:
//   0x01 int srcOffset int length   -> copy from base
//   0x02 int length bytes[length]   -> insert literal bytes
//   0x00                            -> end
using System;
using System.Collections.Generic;
using System.IO;
using System.Security.Cryptography;

namespace NFS2Installer
{
    static class Delta
    {
        const int K = 16;

        public static byte[] Md5(byte[] d) { using (var m = MD5.Create()) return m.ComputeHash(d); }
        public static string Hex(byte[] h) { return BitConverter.ToString(h).Replace("-", ""); }

        static ulong Key(byte[] d, int i)
        {
            ulong h = 1469598103934665603UL;
            for (int k = 0; k < K; k++) { h ^= d[i + k]; h *= 1099511628211UL; }
            return h;
        }

        public static byte[] Create(byte[] src, byte[] dst)
        {
            var index = new Dictionary<ulong, int>();
            for (int i = 0; i + K <= src.Length; i++) { ulong k = Key(src, i); if (!index.ContainsKey(k)) index[k] = i; }

            var ms = new MemoryStream();
            var w = new BinaryWriter(ms);
            w.Write(new byte[] { (byte)'N', (byte)'F', (byte)'D', (byte)'1' });
            w.Write(src.Length); w.Write(Md5(src)); w.Write(dst.Length); w.Write(Md5(dst));

            var lit = new MemoryStream();
            Action flush = () => { if (lit.Length > 0) { w.Write((byte)2); w.Write((int)lit.Length); w.Write(lit.ToArray()); lit.SetLength(0); } };
            int pos = 0, nextSrc = -1;
            while (pos < dst.Length)
            {
                int bestOff = -1, bestLen = 0;
                // 1) continue where the last copy ended (files with the same layout)
                if (nextSrc >= 0 && nextSrc < src.Length)
                {
                    int l = 0; while (pos + l < dst.Length && nextSrc + l < src.Length && dst[pos + l] == src[nextSrc + l]) l++;
                    if (l >= 8) { bestOff = nextSrc; bestLen = l; }
                }
                // 2) hash lookup
                if (bestLen < K && pos + K <= dst.Length)
                {
                    int off;
                    if (index.TryGetValue(Key(dst, pos), out off))
                    {
                        int l = 0; while (pos + l < dst.Length && off + l < src.Length && dst[pos + l] == src[off + l]) l++;
                        if (l >= K && l > bestLen) { bestOff = off; bestLen = l; }
                    }
                }
                if (bestLen > 0)
                {
                    flush();
                    w.Write((byte)1); w.Write(bestOff); w.Write(bestLen);
                    pos += bestLen; nextSrc = bestOff + bestLen;
                }
                else
                {
                    lit.WriteByte(dst[pos]); pos++;
                    if (nextSrc >= 0) nextSrc++; // same-layout files: keep alignment across a changed byte
                }
            }
            flush();
            w.Write((byte)0);
            w.Flush();
            return ms.ToArray();
        }

        public static string BaseMd5(byte[] delta)
        {
            var b = new byte[16]; Array.Copy(delta, 8, b, 0, 16); return Hex(b);
        }

        public static byte[] Apply(byte[] src, byte[] delta)
        {
            var r = new BinaryReader(new MemoryStream(delta));
            if (r.ReadByte() != 'N' || r.ReadByte() != 'F' || r.ReadByte() != 'D' || r.ReadByte() != '1') throw new InvalidDataException("bad delta");
            int srcLen = r.ReadInt32(); byte[] srcMd5 = r.ReadBytes(16);
            int dstLen = r.ReadInt32(); byte[] dstMd5 = r.ReadBytes(16);
            if (src.Length != srcLen || Hex(Md5(src)) != Hex(srcMd5))
                throw new InvalidDataException("base file differs from the expected original (other CD version?)");
            var dst = new byte[dstLen]; int pos = 0;
            for (;;)
            {
                byte op = r.ReadByte();
                if (op == 0) break;
                if (op == 1) { int off = r.ReadInt32(), len = r.ReadInt32(); Array.Copy(src, off, dst, pos, len); pos += len; }
                else if (op == 2) { int len = r.ReadInt32(); r.ReadBytes(len).CopyTo(dst, pos); pos += len; }
                else throw new InvalidDataException("bad delta op");
            }
            if (pos != dstLen || Hex(Md5(dst)) != Hex(dstMd5)) throw new InvalidDataException("delta result MD5 mismatch");
            return dst;
        }
    }
}
