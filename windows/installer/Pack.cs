// pack.exe <game dir> <cd dir> <zaps NFSIISE zip> <zaps NFSIISEN zip> <out dir>
// Builds the installer payload from a working game folder: our own files go in as they are, files derived
// from EA originals go in as deltas against the user's CD (or zaps166's release), CD/zaps files are referenced only.
using System;
using System.Collections.Generic;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Text;

namespace NFS2Installer
{
    static class Pack
    {
        // our own files, copied from the game folder as they are
        static readonly string[] OwnFiles = {
            "ddnfs.dll", "DDNFS.txt", "DDNGL.dll", "DDNGL.txt", "dgVoodoo.conf", "Glide2x.dll", "Glide2x_real.dll",
            "glidedash.txt", "NFS2SE Launcher.exe", "nfs2se.conf.template", "nfs2se.exe", "SDL2.dll", "WSOCK32.dll",
            "wsockipx.txt", "LICENSE.txt", "CREDITS.txt", @"launcher\logo.png", @"lang\pt-br\LEIA-ME.txt",
            @"tools\shims-sdb\NFS2SEA.SDB", @"tools\shims-sdb\NFS2SEN.SDB", @"tools\shims-sdb\LEIA-ME.txt",
            @"tools\pt-br\instalar-pt-br.bat", @"tools\pt-br\desinstalar-pt-br.bat", @"tools\pt-br\pt-br.ps1",
        };
        static readonly string[] OwnDirs = { @"launcher\shots" };

        // kind member target
        static readonly string[,] ZapsFiles = {
            { "se", "text.eng", "text.eng" }, { "se", "text.fre", "text.fre" }, { "se", "text.ger", "text.ger" },
            { "se", "text.ita", "text.ita" }, { "se", "text.spa", "text.spa" }, { "se", "text.swe", "text.swe" },
            { "se", "README.md", "README.md" },
            { "sen", "nfs2sen.exe", "NFS2SEN.EXE" }, { "sen", "dsnfs.dll", "dsnfs.dll" }, { "sen", "eacnfs.dll", "eacnfs.dll" },
            { "sen", "eacnfs.dll", "EACSND.DLL" }, { "sen", "install.win", "install.win" },
        };

        // target (game folder) <- candidate bases "kind:path" (smallest delta wins)
        static readonly string[][] Patches = {
            new[] { "NFS2SEA.EXE", @"cd:NFS2SEA.EXE" },
            new[] { "NFS2SEN-GL.EXE", "sen:nfs2sen.exe" },
            new[] { @"lang\pt-br\TEXT-TCP.POR", "se:text.swe" },
            new[] { @"lang\pt-br\TEXT.POR", @"cd:FEDATA\PC\TEXT\TEXT.SWE" },
            new[] { @"lang\pt-br\TEXTSIM.POR", @"cd:GAMEDATA\DASHHUD\PC\TEXTSIM.SWE" },
            new[] { @"lang\pt-br\PAUSEPT.QFS", @"cd:GAMEDATA\PAUSE\PAUSESW.QFS", @"cd:GAMEDATA\PAUSE\PAUSEEN.QFS" },
            new[] { @"lang\pt-br\PAUS3PT.QFS", @"cd:GAMEDATA\PAUSE\PAUS3SW.QFS", @"cd:GAMEDATA\PAUSE\PAUS3EN.QFS" },
            new[] { @"lang\pt-br\WPOSTPT.QFS", @"cd:FEDATA\PC\ART\WPOST.QFS" },
            new[] { @"lang\pt-br\TITLEPT.QFS", @"cd:FEDATA\PC\ART\TITLE.QFS" },
            new[] { @"lang\pt-br\HUDPT.FSH", @"cd:GAMEDATA\DASHHUD\PC\HUD05.FSH" },
            new[] { @"lang\pt-br\FXTEXTPT.FSH", @"cd:GAMEDATA\RENDER\PC\FXTEXT.FSH" },
            new[] { @"lang\pt-br\TRK-LASTREC.QFS", @"cd:FEDATA\PC\ART\TRACK\LASTREC.QFS" },
            new[] { @"lang\pt-br\TRK-MEDREC.QFS", @"cd:FEDATA\PC\ART\TRACK\MEDREC.QFS" },
            new[] { @"lang\pt-br\TRK-MONOREC.QFS", @"cd:FEDATA\PC\ART\TRACK\MONOREC.QFS" },
            new[] { @"lang\pt-br\TRK-MYSTREC.QFS", @"cd:FEDATA\PC\ART\TRACK\MYSTREC.QFS" },
            new[] { @"lang\pt-br\TRK-NORTREC.QFS", @"cd:FEDATA\PC\ART\TRACK\NORTREC.QFS" },
            new[] { @"lang\pt-br\TRK-OVALREC.QFS", @"cd:FEDATA\PC\ART\TRACK\OVALREC.QFS" },
            new[] { @"lang\pt-br\TRK-OZREC.QFS", @"cd:FEDATA\PC\ART\TRACK\OZREC.QFS" },
            new[] { @"lang\pt-br\TRK-PACREC.QFS", @"cd:FEDATA\PC\ART\TRACK\PACREC.QFS" },
            new[] { @"lang\pt-br\TRK-MEDINFO.QFS", @"cd:FEDATA\PC\ART\TRACK\MEDINFO.QFS" },
            new[] { @"lang\pt-br\TRK-MONOINFO.QFS", @"cd:FEDATA\PC\ART\TRACK\MONOINFO.QFS" },
            new[] { @"lang\pt-br\TRK-NORTINFO.QFS", @"cd:FEDATA\PC\ART\TRACK\NORTINFO.QFS" },
            new[] { @"lang\pt-br\TRK-OVALINFO.QFS", @"cd:FEDATA\PC\ART\TRACK\OVALINFO.QFS" },
        };

        // CD files that go to the game folder root; FEDATA and GAMEDATA go whole; the rest -> tools\cd-original
        static readonly string[] CdRoot = { "DSETUP.DLL", "README.TXT" };
        static readonly string[] CdSkip = { "NFS2SEA.EXE", "NFS2SEN.EXE", "EACSND.DLL" }; // replaced (patched / zaps)

        static int Main(string[] a)
        {
            if (a.Length != 5) { Console.WriteLine("pack <game> <cd> <zaps-se.zip> <zaps-sen.zip> <out>"); return 1; }
            string game = a[0], cd = a[1], out_ = a[4];
            var zips = new Dictionary<string, string> { { "se", a[2] }, { "sen", a[3] } };
            if (Directory.Exists(out_)) Directory.Delete(out_, true);
            Directory.CreateDirectory(Path.Combine(out_, "files"));
            Directory.CreateDirectory(Path.Combine(out_, "patches"));
            var m = new StringBuilder();
            m.AppendLine("# NFS2SE installer manifest");
            m.AppendLine("zapszip\tse\t" + Md5File(a[2]) + "\thttps://github.com/zaps166/NFSIISE/releases/download/v1.4.0/nfs2se-win32-v1.4.0.zip");
            m.AppendLine("zapszip\tsen\t" + Md5File(a[3]) + "\thttps://github.com/zaps166/NFSIISEN/releases/download/rel-03/Need.For.Speed.II.SE.zip");

            // CD
            int ncd = 0;
            foreach (var f in Directory.GetFiles(cd, "*", SearchOption.AllDirectories).OrderBy(x => x, StringComparer.OrdinalIgnoreCase))
            {
                string rel = f.Substring(cd.TrimEnd('\\').Length + 1);
                string top = rel.Split('\\')[0].ToUpperInvariant();
                if (CdSkip.Contains(rel.ToUpperInvariant())) { m.AppendLine("cdbase\t" + Md5File(f) + "\t" + rel); continue; }
                if (top == "FEDATA" || top == "GAMEDATA" || CdRoot.Contains(rel.ToUpperInvariant()))
                    m.AppendLine("cd\t" + Md5File(f) + "\t" + rel + "\t" + rel);
                else
                    m.AppendLine("cd\t" + Md5File(f) + "\t" + rel + "\t" + @"tools\cd-original\" + rel);
                ncd++;
            }

            // zaps
            foreach (int i in Enumerable.Range(0, ZapsFiles.GetLength(0)))
            {
                byte[] d = ZipMember(zips[ZapsFiles[i, 0]], ZapsFiles[i, 1]);
                m.AppendLine("zaps\t" + Delta.Hex(Delta.Md5(d)) + "\t" + ZapsFiles[i, 0] + "\t" + ZapsFiles[i, 1] + "\t" + ZapsFiles[i, 2]);
            }

            // our files
            var own = new List<string>(OwnFiles);
            foreach (var d in OwnDirs)
                foreach (var f in Directory.GetFiles(Path.Combine(game, d))) own.Add(f.Substring(game.Length + 1));
            foreach (var rel in own)
            {
                byte[] d = File.ReadAllBytes(Path.Combine(game, rel));
                if (rel == "DDNGL.txt" || rel == "DDNFS.txt") d = DefaultWindow(d); // machine-specific window settings
                string o = Path.Combine(out_, "files", rel);
                Directory.CreateDirectory(Path.GetDirectoryName(o));
                File.WriteAllBytes(o, d);
                m.AppendLine("file\t" + Delta.Hex(Delta.Md5(d)) + "\t" + rel);
            }

            // installer's own text templates (repo setup\ folder, next to build\pack.exe): kept in the compressed
            // payload rather than as strings in the setup program
            string tpl = Path.Combine(AppDomain.CurrentDomain.BaseDirectory, @"..\setup");
            Directory.CreateDirectory(Path.Combine(out_, "setup"));
            foreach (var f in Directory.GetFiles(tpl)) File.Copy(f, Path.Combine(out_, "setup", Path.GetFileName(f)));

            // deltas
            long total = 0;
            foreach (var p in Patches)
            {
                byte[] target = File.ReadAllBytes(Path.Combine(game, p[0]));
                byte[] best = null; string bestBase = null; string mode = "patch";
                // QFS made by NFS2Lang's packer: delta on the unpacked image, re-packed at install time
                byte[] rawTarget = Qfs.Unpack(target);
                bool qfs = rawTarget != target && Same(Qfs.Pack(rawTarget), target);
                for (int j = 1; j < p.Length; j++)
                {
                    byte[] src = Base(p[j], cd, zips);
                    if (src == null) continue;
                    byte[] dl = Delta.Create(src, target);
                    if (best == null || dl.Length < best.Length) { best = dl; bestBase = p[j]; mode = "patch"; }
                    if (qfs)
                    {
                        byte[] dq = Delta.Create(Qfs.Unpack(src), rawTarget);
                        if (dq.Length < best.Length) { best = dq; bestBase = p[j]; mode = "qpatch"; }
                    }
                }
                string name = p[0].Replace('\\', '_') + ".nfd";
                File.WriteAllBytes(Path.Combine(out_, "patches", name), best);
                total += best.Length;
                int c = bestBase.IndexOf(':');
                m.AppendLine(mode + "\t" + Delta.Hex(Delta.Md5(target)) + "\t" + bestBase.Substring(0, c) + "\t" + bestBase.Substring(c + 1) + "\t" + p[0] + "\t" + name);
                Console.WriteLine("{0,-28} {1,9} -> {4} {2,8} bytes (base {3})", p[0], target.Length, best.Length, bestBase, mode);
            }
            File.WriteAllText(Path.Combine(out_, "manifest.txt"), m.ToString());
            Console.WriteLine("cd files: {0}, own files: {1}, deltas: {2} bytes", ncd, own.Count, total);
            // payload.zip next to the out dir, entry names with '/'
            string zipPath = out_.TrimEnd('\\') + ".zip";
            if (File.Exists(zipPath)) File.Delete(zipPath);
            using (var z = ZipFile.Open(zipPath, ZipArchiveMode.Create))
                foreach (var f in Directory.GetFiles(out_, "*", SearchOption.AllDirectories))
                    z.CreateEntryFromFile(f, f.Substring(out_.TrimEnd('\\').Length + 1).Replace('\\', '/'), CompressionLevel.Optimal);
            Console.WriteLine("payload: {0} ({1} bytes)", zipPath, new FileInfo(zipPath).Length);
            return 0;
        }

        static byte[] DefaultWindow(byte[] d)
        {
            var lines = Encoding.ASCII.GetString(d).Split('\n');
            for (int i = 0; i < lines.Length; i++)
            {
                string l = lines[i].TrimEnd('\r');
                if (l.StartsWith("Windowed=")) lines[i] = "Windowed=0\r";
                else if (l.StartsWith("WindowSize=")) lines[i] = "WindowSize=\r";
            }
            return Encoding.ASCII.GetBytes(string.Join("\n", lines));
        }

        static byte[] Base(string spec, string cd, Dictionary<string, string> zips)
        {
            int c = spec.IndexOf(':'); string kind = spec.Substring(0, c), rel = spec.Substring(c + 1);
            if (kind == "cd") { string f = Path.Combine(cd, rel); return File.Exists(f) ? File.ReadAllBytes(f) : null; }
            return ZipMember(zips[kind], rel);
        }

        public static byte[] ZipMember(string zip, string name)
        {
            using (var z = ZipFile.OpenRead(zip))
                foreach (var e in z.Entries)
                    if (string.Equals(e.Name, name, StringComparison.OrdinalIgnoreCase))
                        using (var s = e.Open()) { var ms = new MemoryStream(); s.CopyTo(ms); return ms.ToArray(); }
            throw new FileNotFoundException(name + " not in " + zip);
        }

        static bool Same(byte[] x, byte[] y) { if (x.Length != y.Length) return false; for (int i = 0; i < x.Length; i++) if (x[i] != y[i]) return false; return true; }
        static string Md5File(string f) { return Delta.Hex(Delta.Md5(File.ReadAllBytes(f))); }
    }
}
