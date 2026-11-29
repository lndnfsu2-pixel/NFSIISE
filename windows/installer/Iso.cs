// The user's CD as a source of files: a folder / CD drive, or an .iso read directly (ISO 9660), so the
// installer never mounts anything or starts another program.
using System;
using System.Collections.Generic;
using System.IO;

namespace NFS2Installer
{
    abstract class CdSource : IDisposable
    {
        public abstract string Name { get; }
        public abstract bool FileExists(string rel);
        public abstract bool DirExists(string rel);
        public abstract Stream Open(string rel);
        public virtual void Dispose() { }

        public byte[] ReadAll(string rel)
        {
            using (var s = Open(rel)) { var ms = new MemoryStream(); s.CopyTo(ms); return ms.ToArray(); }
        }
        public string Md5(string rel)
        {
            using (var m = System.Security.Cryptography.MD5.Create()) using (var s = Open(rel))
                return BitConverter.ToString(m.ComputeHash(s)).Replace("-", "");
        }
        public bool LooksLikeCd()
        {
            return FileExists("NFS2SEA.EXE") && DirExists("FEDATA") && DirExists("GAMEDATA");
        }

        public static CdSource FromPath(string path)
        {
            if (path.EndsWith(".iso", StringComparison.OrdinalIgnoreCase) && File.Exists(path)) return new IsoSource(path);
            return new FolderSource(path);
        }
    }

    class FolderSource : CdSource
    {
        readonly string dir;
        public FolderSource(string d) { dir = d; }
        public override string Name { get { return dir; } }
        public override bool FileExists(string rel) { return File.Exists(Path.Combine(dir, rel)); }
        public override bool DirExists(string rel) { return Directory.Exists(Path.Combine(dir, rel)); }
        public override Stream Open(string rel) { return File.OpenRead(Path.Combine(dir, rel)); }
    }

    class IsoSource : CdSource
    {
        const int Sector = 2048;
        class Entry { public long Lba, Size; public bool Dir; }

        readonly string path;
        readonly FileStream fs;
        readonly Entry root;
        readonly Dictionary<long, Dictionary<string, Entry>> dirs = new Dictionary<long, Dictionary<string, Entry>>();

        public IsoSource(string iso)
        {
            path = iso;
            fs = new FileStream(iso, FileMode.Open, FileAccess.Read, FileShare.Read);
            // volume descriptors start at sector 16; type 1 = primary (8.3 names, as on the NFS II SE CD)
            for (long s = 16; s < 64; s++)
            {
                byte[] vd = Read(s * Sector, Sector);
                if (vd[1] != 'C' || vd[2] != 'D' || vd[3] != '0' || vd[4] != '0' || vd[5] != '1') break;
                if (vd[0] == 255) break;
                if (vd[0] == 1) { root = Record(vd, 156); break; }
            }
            if (root == null) { fs.Dispose(); throw new Exception(T.S("Não é uma imagem ISO 9660: ", "Not an ISO 9660 image: ") + iso); }
        }
        public override string Name { get { return path; } }
        public override void Dispose() { fs.Dispose(); }

        byte[] Read(long pos, int n)
        {
            var b = new byte[n];
            fs.Position = pos;
            int got = 0;
            while (got < n) { int r = fs.Read(b, got, n - got); if (r <= 0) break; got += r; }
            return b;
        }
        static Entry Record(byte[] b, int o)
        {
            return new Entry { Lba = BitConverter.ToUInt32(b, o + 2), Size = BitConverter.ToUInt32(b, o + 10), Dir = (b[o + 25] & 2) != 0 };
        }
        Dictionary<string, Entry> List(Entry d)
        {
            Dictionary<string, Entry> m;
            if (dirs.TryGetValue(d.Lba, out m)) return m;
            m = new Dictionary<string, Entry>(StringComparer.OrdinalIgnoreCase);
            byte[] data = Read(d.Lba * Sector, (int)d.Size);
            int o = 0;
            while (o < data.Length)
            {
                int len = data[o];
                if (len == 0) { o = (o / Sector + 1) * Sector; continue; } // records do not cross sectors
                int nl = data[o + 32];
                if (nl == 1 && (data[o + 33] == 0 || data[o + 33] == 1)) { o += len; continue; } // "." and ".."
                string name = System.Text.Encoding.ASCII.GetString(data, o + 33, nl);
                int semi = name.IndexOf(';'); if (semi >= 0) name = name.Substring(0, semi);
                if (name.EndsWith(".")) name = name.Substring(0, name.Length - 1);
                if (!m.ContainsKey(name)) m[name] = Record(data, o);
                o += len;
            }
            dirs[d.Lba] = m;
            return m;
        }
        Entry Find(string rel)
        {
            Entry e = root;
            foreach (var part in rel.Split(new[] { '\\', '/' }, StringSplitOptions.RemoveEmptyEntries))
            {
                if (!e.Dir) return null;
                if (!List(e).TryGetValue(part, out e)) return null;
            }
            return e;
        }
        public override bool FileExists(string rel) { var e = Find(rel); return e != null && !e.Dir; }
        public override bool DirExists(string rel) { var e = Find(rel); return e != null && e.Dir; }
        public override Stream Open(string rel)
        {
            var e = Find(rel);
            if (e == null || e.Dir) throw new FileNotFoundException(rel);
            return new MemoryStream(Read(e.Lba * Sector, (int)e.Size), false);
        }
    }
}
