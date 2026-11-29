// NFS II SE installer: copies the game from the user's own CD / ISO / folder, takes zaps166's files from his
// official release zips, adds our files and rebuilds the modified files from deltas. No game file is shipped.
//   GUI:    "NFS2SE Setup.exe"
//   silent: "NFS2SE Setup.exe" /silent /source <cd dir|iso> /zaps-se <zip> /zaps-sen <zip> /dest <dir>
//           [/ptbr] [/noshortcuts] [/noshims] [/log <file>]
//   RecompLauncher setup step: "NFS2SE Setup.exe" /prepare /source <cd dir|iso> /dest <dir> [/download-zaps] [/ptbr]
//   shot:   "NFS2SE Setup.exe" --shot <out.png>   (renders the window off screen)
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Net;
using System.Reflection;
using System.Text;
using System.Threading;
using System.Windows.Forms;
using Microsoft.Win32;

[assembly: AssemblyTitle("NFS2SE Setup")]
[assembly: AssemblyDescription("Need for Speed II SE installer (bring your own game)")]
[assembly: AssemblyProduct("NFS2SE Setup")]
[assembly: AssemblyCompany("lndnfsu2-pixel")]
[assembly: AssemblyCopyright("Copyright (C) 2026 lndnfsu2-pixel")]
[assembly: AssemblyVersion("1.2.0.0")]
[assembly: AssemblyFileVersion("1.2.0.0")]

namespace NFS2Installer
{
    static class T
    {
        public static bool Pt = System.Globalization.CultureInfo.CurrentUICulture.Name.StartsWith("pt");
        public static string S(string pt, string en) { return Pt ? pt : en; }
    }

    class Options
    {
        public string Source, ZapsSe, ZapsSen, Dest;
        public bool PtBr, Shortcuts = true, Shims = true;
        // /prepare (RecompLauncher setup step): no shortcuts/uninstaller/shims, keeps what the player already has
        // (saves, settings, the CD copy), may download zaps166's zips, and skips work already done.
        public bool Prepare, DownloadZaps;
        public string Data;
    }

    partial class Installer
    {
        public const string SeUrlPage = "https://github.com/zaps166/NFSIISE/releases/tag/v1.4.0";
        public const string SenUrlPage = "https://github.com/zaps166/NFSIISEN/releases/tag/rel-03";
        public const string SeZipName = "nfs2se-win32-v1.4.0.zip", SenZipName = "Need.For.Speed.II.SE.zip";

        public Action<string> Log = s => { };
        public Action<int, int> Progress = (a, b) => { };
        readonly ZipArchive payload;
        readonly List<string[]> manifest = new List<string[]>();

        // the files to install live next to the program (NFS2SE-data.dat), not inside it
        public const string DataName = "NFS2SE-data.dat";
        public static Stream OpenPayload()
        {
            string f = Path.Combine(Path.GetDirectoryName(Application.ExecutablePath), DataName);
            if (!File.Exists(f))
                throw new Exception(T.S("Falta o arquivo " + DataName + " ao lado deste programa: extraia o zip inteiro e rode de novo.",
                                        DataName + " is missing next to this program: extract the whole zip and run it again."));
            return File.OpenRead(f);
        }

        public Installer()
        {
            payload = new ZipArchive(OpenPayload(), ZipArchiveMode.Read);
            using (var r = new StreamReader(payload.GetEntry("manifest.txt").Open()))
                for (string l; (l = r.ReadLine()) != null;) if (l.Length > 0 && l[0] != '#') manifest.Add(l.Split('\t'));
            using (var s2 = payload.GetEntry("manifest.txt").Open()) { var ms = new MemoryStream(); s2.CopyTo(ms); BuildId = Hex(ms.ToArray()); }
        }

        public readonly string BuildId; // changes whenever any installed file changes

        // /prepare keeps these when they already exist (the player's settings)
        static readonly string[] KeepSettings = { "DDNFS.txt", "DDNGL.txt", "glidedash.txt", "dgVoodoo.conf", "wsockipx.txt" };

        public string ZipUrl(string kind) { return manifest.First(m => m[0] == "zapszip" && m[1] == kind)[3]; }
        string ZipMd5(string kind) { return manifest.First(m => m[0] == "zapszip" && m[1] == kind)[2]; }

        static byte[] Md5(byte[] d) { return Delta.Md5(d); }
        static string Hex(byte[] d) { return Delta.Hex(Md5(d)); }
        static string FileMd5(string f) { using (var m = System.Security.Cryptography.MD5.Create()) using (var s = File.OpenRead(f)) return BitConverter.ToString(m.ComputeHash(s)).Replace("-", ""); }

        // ---------- source (CD drive, folder or ISO)
        public static bool LooksLikeCd(string dir)
        {
            return dir != null && Directory.Exists(dir) && File.Exists(Path.Combine(dir, "NFS2SEA.EXE"))
                && Directory.Exists(Path.Combine(dir, "FEDATA")) && Directory.Exists(Path.Combine(dir, "GAMEDATA"));
        }
        public static IEnumerable<string> FindCdDrives()
        {
            foreach (var d in DriveInfo.GetDrives())
            {
                bool ok = false;
                try { ok = d.IsReady && LooksLikeCd(d.RootDirectory.FullName); } catch { }
                if (ok) yield return d.RootDirectory.FullName;
            }
        }

        // ---------- zaps166 zips
        public static string FindZip(string name)
        {
            var dirs = new List<string> { Path.GetDirectoryName(Application.ExecutablePath), Environment.CurrentDirectory };
            try { dirs.Add(Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), "Downloads")); } catch { }
            foreach (var d in dirs) { string f = Path.Combine(d, name); if (File.Exists(f)) return f; }
            return null;
        }
        public string Download(string kind, string dir)
        {
            ServicePointManager.SecurityProtocol = SecurityProtocolType.Tls12;
            string url = ZipUrl(kind), f = Path.Combine(dir, url.Substring(url.LastIndexOf('/') + 1));
            Log(T.S("Baixando ", "Downloading ") + url);
            using (var w = new WebClient()) w.DownloadFile(url, f);
            return f;
        }
        // /prepare: zips given, or next to the setup / in Downloads, or kept in {data}\cache\zaps from the last run;
        // downloaded from zaps166's GitHub only with /download-zaps (the player's tick in RecompLauncher)
        void ResolveZips(Options o)
        {
            string cache = Path.Combine(o.Data, @"cache\zaps");
            foreach (var k in new[] { "se", "sen" })
            {
                string name = k == "se" ? SeZipName : SenZipName;
                string z = k == "se" ? o.ZapsSe : o.ZapsSen;
                if (z == null || !File.Exists(z)) z = FindZip(name);
                if (z == null && File.Exists(Path.Combine(cache, name))) z = Path.Combine(cache, name);
                if (z == null && o.DownloadZaps) { Directory.CreateDirectory(cache); z = Download(k, cache); }
                if (z == null)
                    throw new Exception(T.S("Faltam os arquivos do zaps166 (" + name + "). Marque a opção de baixá-los e rode a instalação de novo.",
                                            "zaps166's files are missing (" + name + "). Turn on the option to download them and set up again."));
                if (k == "se") o.ZapsSe = z; else o.ZapsSen = z;
            }
        }

        static byte[] ZipMember(ZipArchive z, string name)
        {
            foreach (var e in z.Entries)
                if (string.Equals(e.Name, name, StringComparison.OrdinalIgnoreCase))
                    using (var s = e.Open()) { var ms = new MemoryStream(); s.CopyTo(ms); return ms.ToArray(); }
            throw new FileNotFoundException(name);
        }
        byte[] Payload(string path)
        {
            var e = payload.GetEntry(path.Replace('\\', '/'));
            if (e == null) throw new FileNotFoundException("payload: " + path);
            using (var s = e.Open()) { var ms = new MemoryStream(); s.CopyTo(ms); return ms.ToArray(); }
        }

        static void Write(string dest, string rel, byte[] d)
        {
            string f = Path.Combine(dest, rel);
            Directory.CreateDirectory(Path.GetDirectoryName(f));
            if (File.Exists(f)) File.SetAttributes(f, FileAttributes.Normal);
            File.WriteAllBytes(f, d);
        }

        // ---------- install
        public bool Run(Options o)
        {
            int warnings = 0;
            string marker = null, markerText = null;
            var written = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            CdSource cd = null;
            try
            {
                if (o.Prepare)
                {
                    // same release, same copy, same options and already finished: nothing to do
                    marker = Path.Combine(o.Data, "nfs2se-setup.done");
                    markerText = "build=" + BuildId + "\r\nsource=" + Path.GetFullPath(o.Source) + "\r\nptbr=" + (o.PtBr ? 1 : 0) + "\r\n";
                    if (File.Exists(marker) && File.ReadAllText(marker) == markerText && File.Exists(Path.Combine(o.Dest, "NFS2SE Launcher.exe")))
                    { Log(T.S("Já está instalado.", "Already set up.")); Progress(1, 1); return true; }
                    if (File.Exists(marker)) File.Delete(marker); // written again only once everything below has worked
                    ResolveZips(o);
                }
                if (o.Source.EndsWith(".iso", StringComparison.OrdinalIgnoreCase)) Log(T.S("Lendo a ISO...", "Reading the ISO..."));
                cd = CdSource.FromPath(o.Source);
                if (!cd.LooksLikeCd()) throw new Exception(T.S("A origem não parece o CD do Need for Speed II SE (faltam NFS2SEA.EXE, FEDATA ou GAMEDATA): ", "The source does not look like the Need for Speed II SE CD (missing NFS2SEA.EXE, FEDATA or GAMEDATA): ") + o.Source);

                // zips
                var zips = new Dictionary<string, ZipArchive>();
                foreach (var k in new[] { "se", "sen" })
                {
                    string z = k == "se" ? o.ZapsSe : o.ZapsSen;
                    if (z == null || !File.Exists(z)) throw new Exception(T.S("Falta o zip do zaps166: ", "Missing zaps166 zip: ") + (k == "se" ? SeZipName + " (" + SeUrlPage + ")" : SenZipName + " (" + SenUrlPage + ")"));
                    if (FileMd5(z) != ZipMd5(k)) { Log(T.S("AVISO: o zip ", "WARNING: zip ") + Path.GetFileName(z) + T.S(" não é a versão esperada; os arquivos serão conferidos um a um.", " is not the expected version; files are checked one by one.")); warnings++; }
                    zips[k] = ZipFile.OpenRead(z);
                }

                // patch bases must be the expected originals
                foreach (var m in manifest.Where(m => m[0] == "cdbase" && m[2].ToUpperInvariant() == "NFS2SEA.EXE"))
                    if (cd.Md5(m[2]) != m[1])
                        throw new Exception(T.S("O NFS2SEA.EXE deste CD é de outra versão; este instalador precisa do CD original do NFS II SE (versão em inglês/internacional).", "This CD's NFS2SEA.EXE is a different version; this installer needs the original NFS II SE CD (English/international)."));

                string dest = o.Dest;
                Directory.CreateDirectory(dest);
                var cds = manifest.Where(m => m[0] == "cd").ToList();
                int total = cds.Count + manifest.Count(m => m[0] != "cd"), done = 0;

                // 1) game files from the CD
                Log(T.S("Copiando os arquivos do CD (", "Copying the CD files (") + cds.Count + ")...");
                foreach (var m in cds)
                {
                    string to = Path.Combine(dest, m[3]);
                    // /prepare: a copy already there stays (it holds the saves, config.dat, and the pt-BR files)
                    if (o.Prepare && File.Exists(to)) { Progress(++done, total); continue; }
                    if (!cd.FileExists(m[2])) { Log(T.S("  falta no CD: ", "  missing on the CD: ") + m[2]); warnings++; continue; }
                    written.Add(m[3]);
                    Directory.CreateDirectory(Path.GetDirectoryName(to));
                    if (File.Exists(to)) File.SetAttributes(to, FileAttributes.Normal);
                    using (var i = cd.Open(m[2])) using (var w = File.Create(to)) i.CopyTo(w); // new file: not read-only like on the CD
                    Progress(++done, total);
                }

                // 2) zaps166's files
                Log(T.S("Extraindo os arquivos do zaps166...", "Extracting zaps166's files..."));
                foreach (var m in manifest.Where(m => m[0] == "zaps"))
                {
                    if (o.Prepare && File.Exists(Path.Combine(dest, m[4]))) { Progress(++done, total); continue; } // install.win holds the language
                    byte[] d = ZipMember(zips[m[2]], m[3]);
                    if (Hex(d) != m[1]) { Log(T.S("  AVISO: versão diferente de ", "  WARNING: different version of ") + m[3]); warnings++; }
                    Write(dest, m[4], d); written.Add(m[4]); Progress(++done, total);
                }

                // 3) our files
                Log(T.S("Instalando os arquivos modificados e o launcher...", "Installing the modified files and the launcher..."));
                foreach (var m in manifest.Where(m => m[0] == "file"))
                {
                    if (o.Prepare && KeepSettings.Contains(m[2], StringComparer.OrdinalIgnoreCase) && File.Exists(Path.Combine(dest, m[2]))) { Progress(++done, total); continue; }
                    Write(dest, m[2], Payload(@"files\" + m[2])); written.Add(m[2]); Progress(++done, total);
                }

                // 4) files rebuilt from deltas over the originals
                Log(T.S("Gerando os arquivos corrigidos a partir dos originais...", "Building the patched files from the originals..."));
                foreach (var m in manifest.Where(m => m[0] == "patch" || m[0] == "qpatch"))
                {
                    byte[] b = m[2] == "cd" ? cd.ReadAll(m[3]) : ZipMember(zips[m[2]], m[3]);
                    byte[] delta = Payload(@"patches\" + m[5]), r;
                    if (m[0] == "qpatch") r = Qfs.Pack(Delta.Apply(Qfs.Unpack(b), delta));
                    else r = Delta.Apply(b, delta);
                    if (Hex(r) != m[1]) throw new Exception("MD5: " + m[4]);
                    // the CD file it replaces (NFS2SEA.EXE) is kept as <name>.original so NFS2SE Update.exe can rebuild it later
                    if (m[2] == "cd" && string.Equals(m[3], m[4], StringComparison.OrdinalIgnoreCase)) Write(dest, m[4] + ".original", b);
                    Write(dest, m[4], r); written.Add(m[4]); Log("  " + m[4]); Progress(++done, total);
                }
                foreach (var z in zips.Values) z.Dispose();

                // 5) settings
                string ini = Path.Combine(dest, @"launcher\launcher.ini");
                if (!File.Exists(ini)) File.WriteAllText(ini, "Exe=glidegl\r\nUiLang=" + (o.PtBr || T.Pt ? "pt" : "en") + "\r\n");
                if (o.PtBr) { Log(T.S("Aplicando o português do Brasil (no lugar do sueco)...", "Applying Brazilian Portuguese (in the Swedish slot)...")); LangPack.Apply(dest); }

                // 6) verify everything
                Log(T.S("Conferindo os arquivos instalados...", "Verifying the installed files..."));
                int ok = 0, bad = 0;
                foreach (var m in manifest)
                {
                    string rel = null, md5 = m[1];
                    if (m[0] == "cd") rel = m[3];
                    else if (m[0] == "zaps") rel = m[4];
                    else if (m[0] == "file") rel = m[2];
                    else if (m[0] == "patch" || m[0] == "qpatch") rel = m[4];
                    if (rel == null) continue;
                    if (o.Prepare && !written.Contains(rel)) continue; // kept from before: the player's files
                    if (o.PtBr && LangPack.Changes(rel)) { ok++; continue; } // replaced on purpose by the language pack
                    string f = Path.Combine(dest, rel);
                    if (File.Exists(f) && FileMd5(f) == md5) ok++;
                    else
                    {
                        // the CD copy is checked against the CD itself (other pressings may differ from our list)
                        if (m[0] == "cd" && File.Exists(f) && cd.FileExists(m[2]) && FileMd5(f) == cd.Md5(m[2])) { ok++; continue; }
                        bad++; Log(T.S("  diferente/faltando: ", "  different/missing: ") + rel);
                    }
                }
                Log(T.S("Conferidos: ", "Verified: ") + ok + " OK, " + bad + T.S(" com problema.", " with problems."));
                if (bad > 0) throw new Exception(T.S("Alguns arquivos não foram instalados corretamente.", "Some files were not installed correctly."));

                // 7) shortcuts and uninstaller (not for RecompLauncher: it installs and removes the game).
                // The Windows compatibility databases are left to the player (tools\shims-sdb\LEIA-ME.txt).
                if (o.Prepare) { File.WriteAllText(marker, markerText); Progress(1, 1); }
                else
                {
                    WriteUninstaller(dest, o.Shortcuts);
                    if (o.Shortcuts) Shortcuts(dest);
                    Log(T.S("Opcional, só para os exes originais NFS2SEN/NFS2SEA: correções do Windows em tools\\shims-sdb (veja o LEIA-ME.txt).",
                            "Optional, only for the original NFS2SEN/NFS2SEA exes: Windows fixes in tools\\shims-sdb (see LEIA-ME.txt)."));
                }

                Log(T.S("Pronto! Abra o jogo pelo \"NFS2SE Launcher.exe\".", "Done! Start the game with \"NFS2SE Launcher.exe\".") + (warnings > 0 ? T.S(" (avisos: ", " (warnings: ") + warnings + ")" : ""));
                return true;
            }
            catch (Exception e) { Log(T.S("ERRO: ", "ERROR: ") + e.Message); return false; }
            finally { if (cd != null) cd.Dispose(); }
        }

        const string AppName = "Need for Speed II SE";
        static string StartMenuDir { get { return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.Programs), AppName); } }
        static string DesktopLink { get { return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.DesktopDirectory), AppName + ".lnk"); } }

        void Shortcuts(string dest)
        {
            try
            {
                Directory.CreateDirectory(StartMenuDir);
                MakeLink(DesktopLink, Path.Combine(dest, "NFS2SE Launcher.exe"), dest);
                MakeLink(Path.Combine(StartMenuDir, AppName + ".lnk"), Path.Combine(dest, "NFS2SE Launcher.exe"), dest);
                MakeLink(Path.Combine(StartMenuDir, T.S("Desinstalar", "Uninstall") + ".lnk"), Path.Combine(dest, "Desinstalar.cmd"), dest);
                Log(T.S("Atalhos criados (área de trabalho e menu Iniciar).", "Shortcuts created (desktop and Start menu)."));
            }
            catch (Exception e) { Log(T.S("Atalhos não criados: ", "Shortcuts not created: ") + e.Message); }
        }
        static void MakeLink(string lnk, string target, string dir)
        {
            var t = Type.GetTypeFromProgID("WScript.Shell");
            object sh = Activator.CreateInstance(t);
            object l = t.InvokeMember("CreateShortcut", BindingFlags.InvokeMethod, null, sh, new object[] { lnk });
            var lt = l.GetType();
            lt.InvokeMember("TargetPath", BindingFlags.SetProperty, null, l, new object[] { target });
            lt.InvokeMember("WorkingDirectory", BindingFlags.SetProperty, null, l, new object[] { dir });
            lt.InvokeMember("Save", BindingFlags.InvokeMethod, null, l, null);
        }

        void WriteUninstaller(string dest, bool links)
        {
            // text from the payload (setup\uninstall-*.cmd), filled in here
            string t = Encoding.ASCII.GetString(Payload(T.Pt ? @"setup\uninstall-pt.cmd" : @"setup\uninstall-en.cmd"));
            string lk = links ? "del \"" + DesktopLink + "\" 2>nul\r\nrd /s /q \"" + StartMenuDir + "\" 2>nul" : "";
            t = t.Replace("\r\n", "\n").Replace("\n", "\r\n").Replace("{LINKS}", lk).Replace("{DEST}", dest);
            File.WriteAllText(Path.Combine(dest, "Desinstalar.cmd"), t, Encoding.Default);
            try
            {
                using (var k = Registry.CurrentUser.CreateSubKey(@"Software\Microsoft\Windows\CurrentVersion\Uninstall\NFS2SE"))
                {
                    k.SetValue("DisplayName", AppName + " (NFSIISE)");
                    k.SetValue("InstallLocation", dest);
                    k.SetValue("DisplayIcon", Path.Combine(dest, "NFS2SE Launcher.exe"));
                    k.SetValue("UninstallString", "\"" + Path.Combine(dest, "Desinstalar.cmd") + "\"");
                    k.SetValue("NoModify", 1); k.SetValue("NoRepair", 1);
                }
            }
            catch { }
        }
    }

    // same as LangPack in NFS2Launcher\Model.cs (pt-BR in the Swedish slot)
    static class LangPack
    {
        static readonly string[,] Files = {
            { "TEXT-TCP.POR", "text.swe" }, { "TEXT.POR", @"FEDATA\PC\TEXT\TEXT.SWE" }, { "TEXTSIM.POR", @"GAMEDATA\DASHHUD\PC\TEXTSIM.SWE" },
            { "PAUSEPT.QFS", @"GAMEDATA\PAUSE\PAUSESW.QFS" }, { "PAUS3PT.QFS", @"GAMEDATA\PAUSE\PAUS3SW.QFS" }, { "WPOSTPT.QFS", @"FEDATA\PC\ART\WPOST.QFS" },
            { "TITLEPT.QFS", @"FEDATA\PC\ART\TITLE.QFS" }, { "HUDPT.FSH", @"GAMEDATA\DASHHUD\PC\HUD05.FSH" }, { "FXTEXTPT.FSH", @"GAMEDATA\RENDER\PC\FXTEXT.FSH" },
            { "TRK-LASTREC.QFS", @"FEDATA\PC\ART\TRACK\LASTREC.QFS" }, { "TRK-MEDREC.QFS", @"FEDATA\PC\ART\TRACK\MEDREC.QFS" },
            { "TRK-MONOREC.QFS", @"FEDATA\PC\ART\TRACK\MONOREC.QFS" }, { "TRK-MYSTREC.QFS", @"FEDATA\PC\ART\TRACK\MYSTREC.QFS" },
            { "TRK-NORTREC.QFS", @"FEDATA\PC\ART\TRACK\NORTREC.QFS" }, { "TRK-OVALREC.QFS", @"FEDATA\PC\ART\TRACK\OVALREC.QFS" },
            { "TRK-OZREC.QFS", @"FEDATA\PC\ART\TRACK\OZREC.QFS" }, { "TRK-PACREC.QFS", @"FEDATA\PC\ART\TRACK\PACREC.QFS" },
            { "TRK-MEDINFO.QFS", @"FEDATA\PC\ART\TRACK\MEDINFO.QFS" }, { "TRK-MONOINFO.QFS", @"FEDATA\PC\ART\TRACK\MONOINFO.QFS" },
            { "TRK-NORTINFO.QFS", @"FEDATA\PC\ART\TRACK\NORTINFO.QFS" }, { "TRK-OVALINFO.QFS", @"FEDATA\PC\ART\TRACK\OVALINFO.QFS" },
        };
        public static bool Changes(string rel)
        {
            for (int i = 0; i < Files.GetLength(0); i++) if (string.Equals(Files[i, 1], rel, StringComparison.OrdinalIgnoreCase)) return true;
            return string.Equals(rel, "install.win", StringComparison.OrdinalIgnoreCase);
        }
        public static void Apply(string dir)
        {
            string pack = Path.Combine(dir, @"lang\pt-br");
            for (int i = 0; i < Files.GetLength(0); i++)
            {
                string src = Path.Combine(pack, Files[i, 0]), dst = Path.Combine(dir, Files[i, 1]);
                if (File.Exists(dst) && !File.Exists(dst + ".original")) File.Copy(dst, dst + ".original");
                File.Copy(src, dst, true);
            }
            string vs = Path.Combine(dir, @"FEDATA\PC\AUDIO\ENGLISH\ENGLISH.VIV"), vd = Path.Combine(dir, @"FEDATA\PC\AUDIO\SWEDISH\SWEDISH.VIV");
            if (!File.Exists(vd) && File.Exists(vs))
            {
                Directory.CreateDirectory(Path.GetDirectoryName(vd));
                File.Copy(vs, vd);
                File.SetAttributes(vd, FileAttributes.Normal);
                File.WriteAllText(Path.Combine(pack, "voz-copiada.txt"), @"FEDATA\PC\AUDIO\SWEDISH\SWEDISH.VIV" + "\r\n");
            }
            // game language = Swedish slot (first line of install.win, as the launcher does)
            string iw = Path.Combine(dir, "install.win");
            var lines = File.ReadAllLines(iw);
            if (lines.Length > 0) { lines[0] = (lines[0].Length >= 3 ? lines[0].Substring(0, 3) : "4nn") + "swedish"; File.WriteAllLines(iw, lines); }
        }
    }

    class SetupForm : Form
    {
        readonly Installer inst;
        TextBox src, zse, zsen, dest, log;
        CheckBox pt, links;
        Button go, close;
        ProgressBar bar;

        public SetupForm(Installer i)
        {
            inst = i;
            Text = T.S("Instalador - Need for Speed II SE (NFSIISE)", "Setup - Need for Speed II SE (NFSIISE)");
            ClientSize = new Size(720, 700); FormBorderStyle = FormBorderStyle.FixedDialog; MaximizeBox = false;
            StartPosition = FormStartPosition.CenterScreen; Font = new Font("Segoe UI", 9f);
            try { Icon = Icon.ExtractAssociatedIcon(Application.ExecutablePath); } catch { }
            int y = 12;

            var logo = LoadLogo();
            if (logo != null)
            {
                var pb = new PictureBox { Image = logo, SizeMode = PictureBoxSizeMode.Zoom, Bounds = new Rectangle(12, y, 696, 110), BackColor = Color.Black };
                Controls.Add(pb); y += 118;
            }
            Label(T.S("Este instalador NÃO contém os arquivos do jogo: você precisa do seu CD original do Need for Speed II SE.",
                      "This installer does NOT contain the game files: you need your own original Need for Speed II SE CD."), ref y, true);

            // 1. source
            Label(T.S("1. CD original (unidade de CD, arquivo .ISO ou pasta com os arquivos do CD):", "1. Original CD (CD drive, .ISO file or folder with the CD files):"), ref y, false);
            src = Box(ref y, (s, e) => PickSource());
            var cd = Installer.FindCdDrives().FirstOrDefault();
            if (cd != null) src.Text = cd;

            // 2. zaps166
            y += 6;
            Label(T.S("2. Arquivos do zaps166 (necessários; baixe os dois zips do projeto dele e indique-os abaixo):",
                      "2. zaps166's files (required; download both zips from his project and point to them below):"), ref y, false);
            Link("NFSIISE  —  " + Installer.SeZipName + "   " + Installer.SeUrlPage, Installer.SeUrlPage, ref y);
            zse = Box(ref y, (s, e) => PickZip(zse, Installer.SeZipName));
            Link("NFSIISEN —  " + Installer.SenZipName + "   " + Installer.SenUrlPage, Installer.SenUrlPage, ref y);
            zsen = Box(ref y, (s, e) => PickZip(zsen, Installer.SenZipName));
            zse.Text = Installer.FindZip(Installer.SeZipName) ?? ""; zsen.Text = Installer.FindZip(Installer.SenZipName) ?? "";
            var dl = new Button { Text = T.S("Baixar os dois automaticamente do GitHub do zaps166", "Download both automatically from zaps166's GitHub"), Bounds = new Rectangle(12, y, 360, 26) };
            dl.Click += (s, e) => DownloadZips();
            Controls.Add(dl); y += 34;

            // 3. destination
            Label(T.S("3. Pasta de instalação (fora de \"Arquivos de Programas\": o jogo grava saves na própria pasta):",
                      "3. Install folder (outside \"Program Files\": the game writes its saves in its own folder):"), ref y, false);
            dest = Box(ref y, (s, e) => PickDest());
            dest.Text = Path.Combine(Path.GetPathRoot(Environment.SystemDirectory), @"Games\Need for Speed II SE");

            pt = Check(T.S("Jogo em português do Brasil (no lugar do sueco; dá para trocar depois no launcher)", "Game in Brazilian Portuguese (replaces Swedish; can be changed later in the launcher)"), T.Pt, ref y);
            links = Check(T.S("Criar atalhos na área de trabalho e no menu Iniciar", "Create desktop and Start menu shortcuts"), true, ref y);

            bar = new ProgressBar { Bounds = new Rectangle(12, y + 4, 696, 16) }; Controls.Add(bar); y += 26;
            log = new TextBox { Multiline = true, ReadOnly = true, ScrollBars = ScrollBars.Vertical, Bounds = new Rectangle(12, y, 696, ClientSize.Height - y - 48), BackColor = SystemColors.Window };
            Controls.Add(log);
            go = new Button { Text = T.S("Instalar", "Install"), Bounds = new Rectangle(ClientSize.Width - 212, ClientSize.Height - 38, 96, 28) };
            close = new Button { Text = T.S("Fechar", "Close"), Bounds = new Rectangle(ClientSize.Width - 108, ClientSize.Height - 38, 96, 28) };
            go.Click += (s, e) => Start(); close.Click += (s, e) => Close();
            Controls.Add(go); Controls.Add(close); AcceptButton = go;

            inst.Log = s => Ui(() => log.AppendText(s + "\r\n"));
            inst.Progress = (a, b) => Ui(() => { bar.Maximum = b; bar.Value = Math.Min(a, b); });
            Log(T.S("Créditos: NFSIISE e NFSIISEN por zaps166 (Błażej Szczygieł); código do nfs-recompiled por motor-dev. \"Need for Speed\" é marca da Electronic Arts.",
                    "Credits: NFSIISE and NFSIISEN by zaps166 (Błażej Szczygieł); code from nfs-recompiled by motor-dev. \"Need for Speed\" is a trademark of Electronic Arts."));
        }

        public static Image LoadLogo()
        {
            try
            {
                var z = new ZipArchive(Installer.OpenPayload(), ZipArchiveMode.Read);
                var e = z.GetEntry("files/launcher/logo.png");
                if (e == null) return null;
                var ms = new MemoryStream(); using (var es = e.Open()) es.CopyTo(ms);
                return Image.FromStream(ms);
            }
            catch { return null; }
        }

        void Ui(Action a) { if (InvokeRequired) BeginInvoke(a); else a(); }
        void Log(string s) { log.AppendText(s + "\r\n"); }

        void Label(string t, ref int y, bool bold)
        {
            var l = new Label { Text = t, Bounds = new Rectangle(12, y, 696, 34), Font = bold ? new Font(Font, FontStyle.Bold) : Font };
            Controls.Add(l); y += 36;
        }
        void Link(string t, string url, ref int y)
        {
            var l = new LinkLabel { Text = t, Bounds = new Rectangle(24, y, 684, 18) };
            l.LinkClicked += (s, e) => { try { Process.Start(url); } catch { } };
            Controls.Add(l); y += 20;
        }
        TextBox Box(ref int y, EventHandler browse)
        {
            var t = new TextBox { Bounds = new Rectangle(24, y, 580, 24) };
            var b = new Button { Text = T.S("Procurar...", "Browse..."), Bounds = new Rectangle(612, y - 1, 96, 26) };
            b.Click += browse; Controls.Add(t); Controls.Add(b); y += 32; return t;
        }
        CheckBox Check(string t, bool v, ref int y)
        {
            var c = new CheckBox { Text = t, Checked = v, Bounds = new Rectangle(12, y, 696, 22) }; Controls.Add(c); y += 24; return c;
        }

        void PickSource()
        {
            var r = MessageBox.Show(this, T.S("Sim = escolher um arquivo .ISO\nNão = escolher uma pasta ou unidade de CD", "Yes = pick an .ISO file\nNo = pick a folder or CD drive"), Text, MessageBoxButtons.YesNoCancel, MessageBoxIcon.Question);
            if (r == DialogResult.Yes)
            {
                using (var d = new OpenFileDialog { Filter = "ISO (*.iso)|*.iso|" + T.S("Todos", "All") + " (*.*)|*.*" })
                    if (d.ShowDialog(this) == DialogResult.OK) src.Text = d.FileName;
            }
            else if (r == DialogResult.No)
            {
                using (var d = new FolderBrowserDialog { Description = T.S("Pasta/unidade com NFS2SEA.EXE, FEDATA e GAMEDATA", "Folder/drive with NFS2SEA.EXE, FEDATA and GAMEDATA") })
                    if (d.ShowDialog(this) == DialogResult.OK) src.Text = d.SelectedPath;
            }
        }
        void PickZip(TextBox t, string name)
        {
            using (var d = new OpenFileDialog { Filter = name + "|" + name + "|zip (*.zip)|*.zip", FileName = name })
                if (d.ShowDialog(this) == DialogResult.OK) t.Text = d.FileName;
        }
        void PickDest()
        {
            using (var d = new FolderBrowserDialog { SelectedPath = dest.Text })
                if (d.ShowDialog(this) == DialogResult.OK) dest.Text = Path.Combine(d.SelectedPath, "Need for Speed II SE");
        }
        void DownloadZips()
        {
            string dir = Path.Combine(Path.GetTempPath(), "nfs2se-setup"); Directory.CreateDirectory(dir);
            go.Enabled = false;
            new Thread(() =>
            {
                try { string a = inst.Download("se", dir); Ui(() => zse.Text = a); string b = inst.Download("sen", dir); Ui(() => zsen.Text = b); inst.Log("OK"); }
                catch (Exception e) { inst.Log(T.S("Falha ao baixar: ", "Download failed: ") + e.Message + T.S(" — baixe pelos links acima.", " — download from the links above.")); }
                Ui(() => go.Enabled = true);
            }) { IsBackground = true }.Start();
        }

        void Start()
        {
            var o = new Options { Source = src.Text.Trim(), ZapsSe = zse.Text.Trim(), ZapsSen = zsen.Text.Trim(), Dest = dest.Text.Trim(), PtBr = pt.Checked, Shortcuts = links.Checked };
            if (o.Dest.Length == 0) return;
            if (Directory.Exists(o.Dest) && Directory.EnumerateFileSystemEntries(o.Dest).Any() &&
                MessageBox.Show(this, T.S("A pasta já tem arquivos; os do jogo serão sobrescritos. Continuar?", "The folder is not empty; game files will be overwritten. Continue?"), Text, MessageBoxButtons.YesNo, MessageBoxIcon.Warning) != DialogResult.Yes) return;
            go.Enabled = false; close.Enabled = false;
            new Thread(() =>
            {
                bool ok = inst.Run(o);
                Ui(() =>
                {
                    close.Enabled = true; go.Enabled = !ok;
                    if (ok && MessageBox.Show(this, T.S("Instalação concluída. Abrir o launcher agora?", "Installation complete. Open the launcher now?"), Text, MessageBoxButtons.YesNo) == DialogResult.Yes)
                        try { Process.Start(new ProcessStartInfo(Path.Combine(o.Dest, "NFS2SE Launcher.exe")) { WorkingDirectory = o.Dest }); } catch { }
                });
            }) { IsBackground = true }.Start();
        }
    }

    static partial class Program
    {
        [STAThread]
        static int Main(string[] a)
        {
            try { return Main2(a); }
            catch (Exception e)
            {
                // e.g. NFS2SE-data.dat missing: a window only when started by hand
                if (a.Length > 0 && (a[0] == "/prepare" || a[0] == "/silent")) Console.WriteLine(T.S("ERRO: ", "ERROR: ") + e.Message);
                else MessageBox.Show(e.Message, "NFS2SE", MessageBoxButtons.OK, MessageBoxIcon.Error);
                return 1;
            }
        }
        static int Main2(string[] a)
        {
#if UPDATE
            return UpdateMain(a); // "NFS2SE Update.exe" (Update.cs): updates an installed game, no CD or zaps zips
#endif
            if (a.Length >= 2 && a[0] == "--shot")
            {
                Application.EnableVisualStyles();
                var f = new SetupForm(new Installer());
                f.Show(); Application.DoEvents();
                using (var b = new Bitmap(f.Width, f.Height)) { f.DrawToBitmap(b, new Rectangle(0, 0, f.Width, f.Height)); b.Save(a[1]); }
                return 0;
            }
            if (a.Length > 0 && a[0] == "/prepare") return Prepare(a);
            if (a.Length > 0 && a[0] == "/silent")
            {
                var o = new Options(); string logFile = null;
                for (int i = 1; i < a.Length; i++)
                    switch (a[i].ToLowerInvariant())
                    {
                        case "/source": o.Source = a[++i]; break;
                        case "/zaps-se": o.ZapsSe = a[++i]; break;
                        case "/zaps-sen": o.ZapsSen = a[++i]; break;
                        case "/dest": o.Dest = a[++i]; break;
                        case "/ptbr": o.PtBr = true; break;
                        case "/noshortcuts": o.Shortcuts = false; break;
                        case "/noshims": o.Shims = false; break;
                        case "/log": logFile = a[++i]; break;
                    }
                if (logFile != null) { logFile = Path.GetFullPath(logFile); Directory.CreateDirectory(Path.GetDirectoryName(logFile)); }
                var inst = new Installer();
                var sb = new StringBuilder();
                inst.Log = s => { sb.AppendLine(s); if (logFile != null) File.WriteAllText(logFile, sb.ToString()); };
                bool ok = inst.Run(o);
                if (logFile != null) File.WriteAllText(logFile, sb.ToString());
                return ok ? 0 : 1;
            }
            Application.EnableVisualStyles();
            Application.Run(new SetupForm(new Installer()));
            return 0;
        }

        // RecompLauncher setup step, no window and no questions:
        //   "NFS2SE Setup.exe" /prepare /source <iso|cd folder> /dest <game folder> [/data <dir>] [/download-zaps] [/ptbr]
        //   [/zaps-se <zip>] [/zaps-sen <zip>]
        // /data defaults to RECOMPLAUNCHER_DATA, then <dest>\recompdata. Prints log lines and "progress 0.42 Text" on stdout.
        static int Prepare(string[] a)
        {
            var o = new Options { Prepare = true, Shortcuts = false, Shims = false };
            for (int i = 1; i < a.Length; i++)
                switch (a[i].ToLowerInvariant())
                {
                    case "/source": o.Source = a[++i]; break;
                    case "/dest": o.Dest = a[++i]; break;
                    case "/data": o.Data = a[++i]; break;
                    case "/zaps-se": o.ZapsSe = a[++i]; break;
                    case "/zaps-sen": o.ZapsSen = a[++i]; break;
                    case "/download-zaps": o.DownloadZaps = true; break;
                    case "/ptbr": o.PtBr = true; break;
                }
            var outw = Console.Out;
            if (o.Source == null || o.Dest == null) { outw.WriteLine("Usage: /prepare /source <iso|folder> /dest <folder>"); return 2; }
            o.Dest = Path.GetFullPath(o.Dest);
            if (string.IsNullOrEmpty(o.Data)) o.Data = Environment.GetEnvironmentVariable("RECOMPLAUNCHER_DATA");
            if (string.IsNullOrEmpty(o.Data)) o.Data = Path.Combine(o.Dest, "recompdata");
            Directory.CreateDirectory(o.Data);
            var inst = new Installer();
            string stage = "";
            int lastPct = -1;
            inst.Log = s => { outw.WriteLine(s); if (s.Length > 0 && s[0] != ' ') stage = s.TrimEnd('.'); };
            inst.Progress = (x, n) =>
            {
                int pct = n > 0 ? (int)(100L * x / n) : 0;
                if (pct == lastPct) return;
                lastPct = pct;
                outw.WriteLine("progress " + (pct / 100.0).ToString("0.00", System.Globalization.CultureInfo.InvariantCulture) + " " + stage);
            };
            bool ok = inst.Run(o);
            outw.Flush();
            return ok ? 0 : 1;
        }
    }
}
