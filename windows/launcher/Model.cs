// Config files and the option table of the launcher.
using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Text;

namespace NFS2Launcher
{
    // A "Key=value" text file (optionally with [sections] and "Key   = value" spacing, as dgVoodoo.conf).
    // Read/written as Latin-1 so the bytes of lines we do not touch (UTF-8 comments) stay exactly the same.
    class ConfFile
    {
        public readonly string Path;
        readonly bool sectioned;
        readonly string fallback;      // template copied when Path does not exist yet
        List<string> lines = new List<string>();
        string nl = "\r\n";
        bool endsWithNl = true;
        public bool Dirty;
        public bool Exists { get { return File.Exists(Path); } }
        static readonly Encoding Latin = Encoding.GetEncoding(28591);

        public ConfFile(string path, bool sectioned, string fallback)
        {
            Path = path; this.sectioned = sectioned; this.fallback = fallback;
            Load();
        }

        public void Load()
        {
            string src = File.Exists(Path) ? Path : (fallback != null && File.Exists(fallback) ? fallback : null);
            lines = new List<string>();
            Dirty = false;
            if (src == null) return;
            string t = Latin.GetString(File.ReadAllBytes(src));
            nl = t.Contains("\r\n") ? "\r\n" : "\n";
            endsWithNl = t.EndsWith("\n");
            lines.AddRange(t.Replace("\r\n", "\n").Split('\n'));
            if (endsWithNl && lines.Count > 0) lines.RemoveAt(lines.Count - 1);
        }

        public void Save()
        {
            if (!Dirty) return;
            string dir = System.IO.Path.GetDirectoryName(Path);
            if (!Directory.Exists(dir)) Directory.CreateDirectory(dir);
            string t = string.Join(nl, lines.ToArray()) + (endsWithNl ? nl : "");
            File.WriteAllBytes(Path, Latin.GetBytes(t));
            Dirty = false;
        }

        // Index of the active "key = value" line (inside [section] when given); commented=true looks for "# key=".
        int Find(string section, string key, bool commented)
        {
            bool inSection = section == null;
            for (int i = 0; i < lines.Count; i++)
            {
                string l = lines[i].TrimStart();
                if (sectioned && l.StartsWith("["))
                {
                    inSection = section != null && l.StartsWith("[" + section + "]", StringComparison.OrdinalIgnoreCase);
                    continue;
                }
                if (!inSection) continue;
                if (commented)
                {
                    if (!l.StartsWith("#")) continue;
                    l = l.TrimStart('#', ' ', '\t');
                }
                if (l.Length > key.Length && l.StartsWith(key, StringComparison.OrdinalIgnoreCase))
                {
                    string rest = l.Substring(key.Length).TrimStart(' ', '\t');
                    if (rest.StartsWith("=")) return i;
                }
            }
            return -1;
        }

        public bool HasKey(string section, string key) { return Find(section, key, false) >= 0; }

        public string Get(string section, string key)
        {
            int i = Find(section, key, false);
            if (i < 0) return null;
            string l = lines[i];
            string v = l.Substring(l.IndexOf('=') + 1).Trim();
            return v;
        }

        public void Set(string section, string key, string value, string comment)
        {
            if (value == null) value = "";
            int i = Find(section, key, false);
            if (i >= 0)
            {
                string l = lines[i];
                int eq = l.IndexOf('=');
                string prefix = l.Substring(0, eq + 1);
                // keep "Key   = value" spacing of dgVoodoo.conf
                string after = l.Substring(eq + 1);
                string pad = after.Length - after.TrimStart(' ', '\t').Length > 0 ? " " : "";
                string nv = prefix + pad + value;
                if (nv != l) { lines[i] = nv; Dirty = true; }
                return;
            }
            string line = sectioned ? key.PadRight(36) + "= " + value : key + "=" + value;
            int c = Find(section, key, true);
            if (c >= 0) { lines.Insert(c + 1, line); Dirty = true; return; }
            if (sectioned && section != null)
            {
                int start = -1, end = lines.Count;
                for (int k = 0; k < lines.Count; k++)
                {
                    string l = lines[k].TrimStart();
                    if (l.StartsWith("[" + section + "]", StringComparison.OrdinalIgnoreCase)) start = k;
                    else if (start >= 0 && l.StartsWith("[")) { end = k; break; }
                }
                if (start < 0) { lines.Add("[" + section + "]"); lines.Add(line); }
                else
                {
                    int at = end;
                    while (at - 1 > start && lines[at - 1].Trim().Length == 0) at--;
                    lines.Insert(at, line);
                }
                Dirty = true;
                return;
            }
            if (comment != null) lines.Add("# " + comment);
            lines.Add(line);
            Dirty = true;
        }

        // Template for a file that does not exist yet (not dirty: it is written on the first change).
        public void Seed(string[] template)
        {
            if (File.Exists(Path) || lines.Count > 0) return;
            lines.AddRange(template);
        }

        public string FirstLine { get { return lines.Count > 0 ? lines[0] : ""; } }
        public void SetFirstLine(string v)
        {
            if (lines.Count == 0) lines.Add(v);
            else if (lines[0] != v) lines[0] = v;
            else return;
            Dirty = true;
        }
    }

    class Game
    {
        public readonly string Dir;
        public ConfFile Ddnfs, Ddngl, Glidedash, Dgv, Conf, Wsock, Install, Cheats;
        public static readonly string[] Exes = { "sw", "swgl", "glide", "glidegl" };

        public Game(string dir)
        {
            Dir = dir;
            Ddnfs = new ConfFile(P("DDNFS.txt"), false, null);
            Ddngl = new ConfFile(P("DDNGL.txt"), false, null);
            Glidedash = new ConfFile(P("glidedash.txt"), false, null);
            Dgv = new ConfFile(P("dgVoodoo.conf"), true, null);
            string appdata = Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData);
            Conf = new ConfFile(System.IO.Path.Combine(appdata, ".nfs2se\\nfs2se.conf"), false, P("nfs2se.conf.template"));
            Wsock = new ConfFile(P("wsockipx.txt"), false, null);
            Install = new ConfFile(P("install.win"), false, null);
            Cheats = new ConfFile(P("cheats.txt"), false, null);
            Cheats.Seed(new[] {
                "; NFS II SE cheats (read by all four executables). 1 = on, 0 = off. Edited by NFS2SE Launcher.",
                "; Unlocks (HOLLYWOOD BOMBER FZR2000 TOMBSTONE) are saved in config.dat and stay unlocked.",
                "; Effects apply every time you return to the main menu. MAD, KCJONES: Glide exes only.",
                "; SPECIAL = none | madland | schoolzone | vip | rexhour | go18..go51",
                "; TRAFFIC = 0 game rules | 1 traffic in every mode (also full grid, tournament, knockout) | 2 never",
                "PIONEER=0", "SLIP=0", "MAD=0", "RAIN=0", "CHASE=0", "KCJONES=0", "ROADRAGE=0", "RUSHHOUR=0", "SLOT=0",
                "HOLLYWOOD=0", "BOMBER=0", "FZR2000=0", "TOMBSTONE=0", "SPECIAL=none", "TRAFFIC=0" });
        }

        LangPack pack;
        public LangPack Pack { get { return pack ?? (pack = new LangPack(Dir)); } }

        public string P(string name) { return System.IO.Path.Combine(Dir, name); }
        public IEnumerable<ConfFile> All() { return new[] { Ddnfs, Ddngl, Glidedash, Dgv, Conf, Wsock, Install, Cheats }; }
        public bool AnyDirty() { foreach (var f in All()) if (f.Dirty) return true; return false; }
        public void SaveAll() { foreach (var f in All()) f.Save(); }
        public void ReloadAll() { foreach (var f in All()) f.Load(); }

        public static string ExeFile(string id)
        {
            switch (id)
            {
                case "sw": return "NFS2SEN.EXE";
                case "swgl": return "NFS2SEN-GL.EXE";
                case "glide": return "NFS2SEA.EXE";
                default: return "nfs2se.exe";
            }
        }
        public bool ExeExists(string id)
        {
            if (!File.Exists(P(ExeFile(id)))) return false;
            if (id == "glide" && !File.Exists(P("Glide2x.dll"))) return false;
            if (id == "swgl" && !File.Exists(P("DDNGL.dll"))) return false;
            return true;
        }
        public ConfFile Dd(string exe) { return exe == "sw" ? Ddnfs : exe == "swgl" ? Ddngl : null; }
        public List<string> FilesOf(string exe)
        {
            var l = new List<string>();
            if (exe == "sw") l.Add(Ddnfs.Path);
            if (exe == "swgl") l.Add(Ddngl.Path);
            if (exe == "glide") { l.Add(Glidedash.Path); l.Add(Dgv.Path); }
            l.Add(Conf.Path);
            if (exe != "glidegl") l.Add(Wsock.Path);
            l.Add(Install.Path);
            l.Add(Cheats.Path);
            return l;
        }

        public string GameLanguage
        {
            get
            {
                string l = Install.FirstLine;
                return l.Length > 3 ? l.Substring(3).Trim().ToLowerInvariant() : "english";
            }
            set
            {
                string l = Install.FirstLine;
                string prefix = l.Length >= 3 ? l.Substring(0, 3) : "4nn";
                Install.SetFirstLine(prefix + value);
            }
        }
    }

    // Brazilian Portuguese add-on (lang\pt-br): the game only knows six languages, so the Portuguese files
    // take the Swedish slot (.SWE). The original Swedish files are kept as *.original and put back by Restore().
    // Same logic as tools\pt-br\instalar-pt-br.bat / desinstalar-pt-br.bat (pack data in lang\pt-br).
    class LangPack
    {
        public readonly string Dir, PackDir;
        // pack file -> slot in the game folder -> fallback in the game folder when the pack has no such file
        static readonly string[,] Files = {
            { "TEXT-TCP.POR", "text.swe", null },
            { "TEXT.POR", @"FEDATA\PC\TEXT\TEXT.SWE", null },
            { "TEXTSIM.POR", @"GAMEDATA\DASHHUD\PC\TEXTSIM.SWE", null },
            // pause menu (images): English ones until the pack has Portuguese images
            { "PAUSEPT.QFS", @"GAMEDATA\PAUSE\PAUSESW.QFS", @"GAMEDATA\PAUSE\PAUSEEN.QFS" },
            { "PAUS3PT.QFS", @"GAMEDATA\PAUSE\PAUS3SW.QFS", @"GAMEDATA\PAUSE\PAUS3EN.QFS" },
            // post-race screen titles (images)
            { "WPOSTPT.QFS", @"FEDATA\PC\ART\WPOST.QFS", null },
            // logo screen: copyright line of the Swedish slot = the English one
            { "TITLEPT.QFS", @"FEDATA\PC\ART\TITLE.QFS", null },
            // race HUD banners of the Swedish slot: "wrong way" banner in Portuguese
            { "HUDPT.FSH", @"GAMEDATA\DASHHUD\PC\HUD05.FSH", null },
            // 3D exes: pause menu and HUD "wrong way" pages of the Swedish slot (shared file, only page 5 changes)
            { "FXTEXTPT.FSH", @"GAMEDATA\RENDER\PC\FXTEXT.FSH", null },
            // track screens: "track records" / "personal stats" titles and country names (Swedish images only)
            { "TRK-LASTREC.QFS", @"FEDATA\PC\ART\TRACK\LASTREC.QFS", null },
            { "TRK-MEDREC.QFS", @"FEDATA\PC\ART\TRACK\MEDREC.QFS", null },
            { "TRK-MONOREC.QFS", @"FEDATA\PC\ART\TRACK\MONOREC.QFS", null },
            { "TRK-MYSTREC.QFS", @"FEDATA\PC\ART\TRACK\MYSTREC.QFS", null },
            { "TRK-NORTREC.QFS", @"FEDATA\PC\ART\TRACK\NORTREC.QFS", null },
            { "TRK-OVALREC.QFS", @"FEDATA\PC\ART\TRACK\OVALREC.QFS", null },
            { "TRK-OZREC.QFS", @"FEDATA\PC\ART\TRACK\OZREC.QFS", null },
            { "TRK-PACREC.QFS", @"FEDATA\PC\ART\TRACK\PACREC.QFS", null },
            { "TRK-MEDINFO.QFS", @"FEDATA\PC\ART\TRACK\MEDINFO.QFS", null },
            { "TRK-MONOINFO.QFS", @"FEDATA\PC\ART\TRACK\MONOINFO.QFS", null },
            { "TRK-NORTINFO.QFS", @"FEDATA\PC\ART\TRACK\NORTINFO.QFS", null },
            { "TRK-OVALINFO.QFS", @"FEDATA\PC\ART\TRACK\OVALINFO.QFS", null },
        };

        string Src(int i)
        {
            string s = Path.Combine(PackDir, Files[i, 0]);
            return File.Exists(s) || Files[i, 2] == null ? s : Path.Combine(Dir, Files[i, 2]);
        }
        const string VoiceSrc = @"FEDATA\PC\AUDIO\ENGLISH\ENGLISH.VIV", VoiceDst = @"FEDATA\PC\AUDIO\SWEDISH\SWEDISH.VIV";
        const string VoiceMark = "voz-copiada.txt";

        public LangPack(string dir) { Dir = dir; PackDir = Path.Combine(dir, @"lang\pt-br"); }

        public bool Available
        {
            get { for (int i = 0; i < Files.GetLength(0); i++) if (!File.Exists(Src(i))) return false; return true; }
        }

        static bool Same(string a, string b)
        {
            if (!File.Exists(a) || !File.Exists(b)) return false;
            if (new FileInfo(a).Length != new FileInfo(b).Length) return false;
            var x = File.ReadAllBytes(a); var y = File.ReadAllBytes(b);
            for (int i = 0; i < x.Length; i++) if (x[i] != y[i]) return false;
            return true;
        }

        // true when the Swedish slot currently holds the Portuguese files
        public bool Active
        {
            get
            {
                if (!Available) return false;
                for (int i = 0; i < Files.GetLength(0); i++)
                    if (!Same(Src(i), Path.Combine(Dir, Files[i, 1]))) return false;
                return true;
            }
        }

        public void Apply()
        {
            for (int i = 0; i < Files.GetLength(0); i++)
            {
                string src = Src(i), dst = Path.Combine(Dir, Files[i, 1]);
                if (Same(src, dst)) continue;
                if (File.Exists(dst) && !File.Exists(dst + ".original")) File.Copy(dst, dst + ".original");
                Directory.CreateDirectory(Path.GetDirectoryName(dst));
                File.Copy(src, dst, true);
            }
            // the Swedish voice files are not installed: use the English narration
            string vs = Path.Combine(Dir, VoiceSrc), vd = Path.Combine(Dir, VoiceDst);
            if (!File.Exists(vd) && File.Exists(vs))
            {
                Directory.CreateDirectory(Path.GetDirectoryName(vd));
                File.Copy(vs, vd);
                File.WriteAllText(Path.Combine(PackDir, VoiceMark), VoiceDst + "\r\n");
            }
        }

        public void Restore()
        {
            for (int i = 0; i < Files.GetLength(0); i++)
            {
                string dst = Path.Combine(Dir, Files[i, 1]);
                if (File.Exists(dst + ".original")) { File.Copy(dst + ".original", dst, true); File.Delete(dst + ".original"); }
            }
            string mark = Path.Combine(PackDir, VoiceMark), vd = Path.Combine(Dir, VoiceDst);
            if (File.Exists(mark)) { if (File.Exists(vd)) File.Delete(vd); File.Delete(mark); }
        }
    }

    class Choice
    {
        public string Value, Key, Literal;
        public Choice(string value, string key, string literal) { Value = value; Key = key; Literal = literal; }
        public string Label { get { return Literal ?? L.T(Key); } }
    }

    class Opt
    {
        public string Id, Section, Label, Desc;
        public string Group;                                    // sub-header key shown above the first row of a group
        public bool IsText;
        public List<Choice> Choices = new List<Choice>();
        public Func<string, bool> Applies = e => true;
        public Func<string, bool> Visible = e => true;          // hidden by another option (e.g. window size in full screen)
        public bool Relayout;                                   // changing it shows/hides other rows
        public Func<string, string> Get;
        public Action<string, string> Set;
        public Func<string, string> Default = e => null;
        public Func<string, List<Choice>> ChoicesFor;           // optional per-exe list
        public Func<string, string, List<string>> Warnings;     // exe, value -> string keys
        public Func<string, string, List<string>> Notes;        // exe, value -> string keys
        public Func<string, string, string[]> Images;           // exe, value -> image name candidates
        public Func<string, string> Validate;                   // text options: null = ok

        public List<Choice> ListFor(string exe)
        {
            var l = ChoicesFor != null ? ChoicesFor(exe) : new List<Choice>(Choices);
            string cur = Get(exe);
            if (cur != null && !l.Exists(c => c.Value == cur)) l.Add(new Choice(cur, null, cur));
            return l;
        }
    }

    static class Options
    {
        static Game g;
        static string On(bool b) { return b ? "1" : "0"; }
        static List<string> Ls(params string[] s) { return new List<string>(s); }
        static Choice C(string v, string key) { return new Choice(v, key, null); }
        static Choice CL(string v, string literal) { return new Choice(v, null, literal); }

        static readonly string[,] Ratios = { { "169", "16:9", "1.7778" }, { "1610", "16:10", "1.6" }, { "219", "21:9", "2.3333" } };

        // "16:9", "1.78", "", "4:3" -> canonical id ("43", "169", ...).
        public static string CanonAspect(string v)
        {
            if (string.IsNullOrEmpty(v)) return "43";
            double r;
            int colon = v.IndexOf(':');
            try
            {
                if (colon > 0)
                    r = double.Parse(v.Substring(0, colon), CultureInfo.InvariantCulture) / double.Parse(v.Substring(colon + 1), CultureInfo.InvariantCulture);
                else
                    r = double.Parse(v, CultureInfo.InvariantCulture);
            }
            catch { return "43"; }
            if (Math.Abs(r - 4.0 / 3) < 0.03) return "43";
            string best = "169"; double d = 99;
            for (int i = 0; i < Ratios.GetLength(0); i++)
            {
                double x = double.Parse(Ratios[i, 2], CultureInfo.InvariantCulture);
                if (Math.Abs(x - r) < d) { d = Math.Abs(x - r); best = Ratios[i, 0]; }
            }
            return best;
        }
        static string RatioText(string id)
        {
            for (int i = 0; i < Ratios.GetLength(0); i++) if (Ratios[i, 0] == id) return Ratios[i, 1];
            return "4:3";
        }

        static bool Sw(string e) { return e == "sw" || e == "swgl"; }
        static bool Gl(string e) { return e == "glide" || e == "glidegl"; }

        // the picture value closest to v (pictures exist only for some values)
        static string Nearest(string v, int def, int[] have)
        {
            int n; if (!int.TryParse((v ?? "").Trim(), out n)) n = def;
            int best = have[0];
            foreach (int h in have) if (Math.Abs(h - n) < Math.Abs(best - n)) best = h;
            return best.ToString();
        }

        // FullScreenSize picture: native (empty or >= 2560 wide), 1920x1080 (1400..2559) or 640x480 (smaller)
        static string FsShot(string v)
        {
            int w; string s = (v ?? "").Trim(); int x = s.IndexOf('x');
            if (x <= 0 || !int.TryParse(s.Substring(0, x), out w)) return "native";
            return w >= 2560 ? "native" : w >= 1400 ? "1920x1080" : "640x480";
        }

        static string Bool01(string v, string def) { if (v == null) return def; return v.Trim() == "0" ? "0" : "1"; }
        static string BoolTF(string v, string def) { if (v == null) return def; return v.Trim().ToLowerInvariant() == "false" ? "0" : "1"; }
        static string TF(string v) { return v == "1" ? "true" : "false"; }

        public static List<Opt> Build(Game game)
        {
            g = game;
            var list = new List<Opt>();
            string[] noImg = new string[0];

            // ---------------- video ----------------
            var aspect = new Opt { Id = "aspect", Section = "video", Label = "o_aspect", Desc = "d_aspect" };
            aspect.Choices.AddRange(new[] { C("43", "v_43"), C("43s", "v_43s"), C("169", "v_169"), C("1610", "v_1610"), C("219", "v_219") });
            aspect.Get = e =>
            {
                string ar, keepOrScale;
                if (Sw(e)) { ar = g.Dd(e).Get(null, "AspectRatio"); keepOrScale = g.Dd(e).Get(null, "KeepAspectRatio"); }
                else if (e == "glidegl") { ar = g.Conf.Get(null, "AspectRatio"); keepOrScale = g.Conf.Get(null, "KeepAspectRatio"); }
                else
                {
                    ar = g.Glidedash.Get(null, "AspectRatio");
                    string sm = g.Dgv.Get("General", "ScalingMode") ?? "";
                    keepOrScale = sm.ToLowerInvariant() == "stretched" ? "0" : "1";
                }
                string c = CanonAspect(ar);
                if (c == "43" && keepOrScale != null && keepOrScale.Trim() == "0") return "43s";
                return c;
            };
            aspect.Set = (e, v) =>
            {
                string ar = v == "43" || v == "43s" ? "4:3" : RatioText(v);
                string keep = v == "43s" ? "0" : "1";
                if (Sw(e))
                {
                    g.Dd(e).Set(null, "AspectRatio", ar, "AspectRatio: 16:9, 16:10, 21:9... (4:3 = original)");
                    g.Dd(e).Set(null, "KeepAspectRatio", keep, "KeepAspectRatio (so com 4:3): 1 = barras pretas, 0 = esticada");
                }
                else if (e == "glidegl")
                {
                    g.Conf.Set(null, "AspectRatio", ar, null);
                    g.Conf.Set(null, "KeepAspectRatio", keep, null);
                }
                else
                {
                    g.Glidedash.Set(null, "AspectRatio", ar, "AspectRatio: 16:9, 16:10, 21:9... (4:3 = original)");
                    if (v == "43") { g.Dgv.Set("General", "ScalingMode", "stretched_4_3", null); g.Dgv.Set("Glide", "Resolution", "max", null); }
                    else if (v == "43s") { g.Dgv.Set("General", "ScalingMode", "stretched", null); g.Dgv.Set("Glide", "Resolution", "max", null); }
                    else g.Dgv.Set("General", "ScalingMode", "stretched_ar", null);   // glidedash sets Resolution at start
                }
            };
            aspect.Default = e => "43";
            aspect.Warnings = (e, v) =>
            {
                var w = new List<string>();
                if (v == "43s") w.Add("w_stretched43");
                if (v != "43" && v != "43s")
                {
                    if (Sw(e)) w.Add("w_sides");
                    w.Add("w_stretch2d");
                }
                return w;
            };
            aspect.Images = (e, v) =>
            {
                if (Sw(e) && v != "43" && v != "43s")
                    return new[] { "aspect_" + v + "_" + e, "aspect_" + v + "_sw", "aspect_" + v, "aspect_169_" + e, "aspect_169" };
                return new[] { "aspect_" + v + "_" + e, "aspect_" + v, v == "1610" ? "aspect_169" : "aspect_43" };
            };
            list.Add(aspect);

            var display = new Opt { Id = "display", Section = "video", Label = "o_display", Desc = "d_display", Relayout = true };
            display.Choices.AddRange(new[] { C("full", "v_full"), C("window", "v_window") });
            display.Get = e =>
            {
                if (Sw(e)) return g.Dd(e).Get(null, "Windowed") == "1" ? "window" : "full";
                if (e == "glide") return BoolTF(g.Dgv.Get("General", "FullScreenMode"), "1") == "1" ? "full" : "window";
                return Bool01(g.Conf.Get(null, "StartInFullScreen"), "1") == "1" ? "full" : "window";
            };
            display.Set = (e, v) =>
            {
                if (Sw(e)) g.Dd(e).Set(null, "Windowed", v == "window" ? "1" : "0", "Windowed: 0 = tela cheia (padrao); 1 = janela com borda");
                else if (e == "glide") g.Dgv.Set("General", "FullScreenMode", v == "full" ? "true" : "false", null);
                else g.Conf.Set(null, "StartInFullScreen", v == "full" ? "1" : "0", null);
            };
            display.Default = e => "full";
            display.Notes = (e, v) => e == "glidegl" ? Ls("n_altenter") : Ls();
            // glidedash sets dgVoodoo's Resolution to the desktop size for widescreen: the window becomes monitor-sized
            display.Warnings = (e, v) => e == "glide" && v == "window" && CanonAspect(g.Glidedash.Get(null, "AspectRatio")) != "43" ? Ls("w_glide_window") : Ls();
            display.Images = (e, v) => new[] { "display_" + v + "_" + e, "display_" + v + (Sw(e) ? "_sw" : ""), "display_" + v };
            list.Add(display);

            var winsize = new Opt { Id = "winsize", Section = "video", Label = "o_winsize", Desc = "d_winsize" };
            // grouped by aspect ratio; the label shows it (the window never grows past the monitor work area)
            string[][] sizes = {
                new[] { "960x720", "4:3" }, new[] { "1280x960", "4:3" }, new[] { "1600x1200", "4:3" }, new[] { "1920x1440", "4:3" }, new[] { "2880x2160", "4:3" },
                new[] { "1280x720", "16:9" }, new[] { "1600x900", "16:9" }, new[] { "1920x1080", "16:9" }, new[] { "2560x1440", "16:9" }, new[] { "3840x2160", "16:9 4K" },
                new[] { "1280x800", "16:10" }, new[] { "1440x900", "16:10" }, new[] { "1680x1050", "16:10" }, new[] { "1920x1200", "16:10" }, new[] { "2560x1600", "16:10" },
                new[] { "2560x1080", "21:9" }, new[] { "3440x1440", "21:9" }, new[] { "3840x1600", "21:9" }, new[] { "5120x2160", "21:9 5K" } };
            winsize.Applies = e => Sw(e) || e == "glidegl";
            winsize.Visible = e => display.Get(e) == "window";
            winsize.ChoicesFor = e =>
            {
                var l = new List<Choice>();
                if (Sw(e)) l.Add(C("", "v_auto"));
                else l.Add(CL("640x480", L.F("v_default", "640x480")));
                foreach (var s in sizes) l.Add(CL(s[0], s[0] + " (" + s[1] + ")"));
                return l;
            };
            winsize.Get = e => Sw(e) ? (g.Dd(e).Get(null, "WindowSize") ?? "") : (g.Conf.Get(null, "WindowSize") ?? "640x480");
            winsize.Set = (e, v) =>
            {
                if (Sw(e)) g.Dd(e).Set(null, "WindowSize", v, "WindowSize: tamanho da janela (ex.: 1280x960); vazio = automatico");
                else { g.Conf.Set(null, "WindowSize", v, null); g.Conf.Set(null, "FixedRenderingSize", "0", null); }
            };
            winsize.Default = e => Sw(e) ? "" : "640x480";
            winsize.Images = (e, v) => new[] { "display_window_" + e, "display_window" + (Sw(e) ? "_sw" : ""), "display_window" };
            list.Add(winsize);

            // FullScreenSize=WxH: in full screen the game is drawn at this size (fitted to the aspect) and scaled to the
            // monitor; empty = monitor resolution. DDNGL.txt (FBO + blit), glidedash.txt (dgVoodoo Resolution), nfs2se.conf
            // (framebuffer). Not for the pure software exe (always 640x480).
            var fssize = new Opt { Id = "fssize", Section = "video", Label = "o_fssize", Desc = "d_fssize" };
            fssize.Applies = e => e == "swgl" || Gl(e);
            fssize.Visible = e => display.Get(e) == "full";
            fssize.ChoicesFor = e =>
            {
                var l = new List<Choice> { C("", "v_native") };
                foreach (var s in new[] { "640x480", "800x600", "1024x768" }) l.Add(CL(s, s + " (4:3)"));
                foreach (var s in sizes) l.Add(CL(s[0], s[0] + " (" + s[1] + ")"));
                return l;
            };
            Func<string, ConfFile> fsIni = e => e == "swgl" ? g.Dd(e) : e == "glide" ? g.Glidedash : g.Conf;
            fssize.Get = e =>
            {
                string v = (fsIni(e).Get(null, "FullScreenSize") ?? "").Trim();
                return v == "0" ? "" : v;
            };
            fssize.Set = (e, v) =>
            {
                fsIni(e).Set(null, "FullScreenSize", v, e == "glidegl" ? null
                    : "FullScreenSize: em tela cheia o jogo e desenhado neste tamanho (ex.: 1920x1080) e ampliado/reduzido para o monitor; vazio = resolucao do monitor");
                if (e == "glidegl") g.Conf.Set(null, "FixedRenderingSize", "0", null);   // the old fixed size would win
            };
            fssize.Default = e => "";
            fssize.Images = (e, v) => new[] { "fssize_" + FsShot(v) + "_" + e };
            list.Add(fssize);

            var vsync = new Opt { Id = "vsync", Section = "video", Label = "o_vsync", Desc = "d_vsync" };
            vsync.Choices.AddRange(new[] { C("1", "v_on"), C("0", "v_off") });
            vsync.Applies = Gl;
            vsync.Get = e => e == "glide" ? BoolTF(g.Dgv.Get("Glide", "ForceVerticalSync"), "1") : (g.Conf.Get(null, "VSync") == "0" ? "0" : "1");
            vsync.Set = (e, v) => { if (e == "glide") g.Dgv.Set("Glide", "ForceVerticalSync", TF(v), null); else g.Conf.Set(null, "VSync", v, null); };
            vsync.Default = e => "1";
            vsync.Images = (e, v) => noImg;
            list.Add(vsync);

            var filter = new Opt { Id = "filter", Section = "video", Label = "o_filter", Desc = "d_filter" };
            // glide: dgVoodoo only has point / bilinear for Glide. glidegl: LinearTextureFiltering + Anisotropy
            // (0 = no mipmaps, 1 = trilinear, 2..16 = anisotropic). swgl: TextureFilter (0, 1, 2..16 distance filter).
            filter.ChoicesFor = e =>
            {
                var l = new List<Choice> { C("0", "v_nearest"), C("1", "v_linear") };
                if (e == "glidegl") l.Add(C("tri", "v_trilinear"));
                if (e == "glidegl" || e == "swgl") foreach (var n in new[] { "2", "4", "8", "16" }) l.Add(CL("af" + n, L.F("v_af", n + "x")));
                return l;
            };
            filter.Applies = e => Gl(e) || e == "swgl";
            filter.Get = e =>
            {
                if (e == "glide") return (g.Dgv.Get("Glide", "TMUFiltering") ?? "").ToLowerInvariant() == "pointsampled" ? "0" : "1";
                if (e == "swgl")
                {
                    string t = (g.Dd(e).Get(null, "TextureFilter") ?? "").Trim();
                    return t == "0" || t == "1" ? t : t == "2" || t == "8" || t == "16" ? "af" + t : "af4";   // missing = the former default (4)
                }
                if (Bool01(g.Conf.Get(null, "LinearTextureFiltering"), "1") == "0") return "0";
                string a = (g.Conf.Get(null, "Anisotropy") ?? "0").Trim();
                return a == "1" ? "tri" : a == "2" || a == "4" || a == "8" || a == "16" ? "af" + a : "1";
            };
            filter.Set = (e, v) =>
            {
                if (e == "glide") g.Dgv.Set("Glide", "TMUFiltering", v == "0" ? "pointsampled" : "appdriven", null);
                else if (e == "swgl")
                    g.Dd(e).Set(null, "TextureFilter", v.StartsWith("af") ? v.Substring(2) : v,
                        "TextureFilter: 0 = pixelado, 1 = bilinear, 2/4/8/16 = filtro de distancia anisotropico (4 = padrao antigo)");
                else
                {
                    g.Conf.Set(null, "LinearTextureFiltering", v == "0" ? "0" : "1", null);
                    g.Conf.Set(null, "Anisotropy", v == "tri" ? "1" : v.StartsWith("af") ? v.Substring(2) : "0", null);
                }
            };
            filter.Default = e => e == "glide" ? "1" : "af16";
            filter.Notes = (e, v) => e == "glide" ? Ls("n_filter_glide") : Ls();
            filter.Images = (e, v) => new[] { "filter_" + v + "_" + e, "filter_" + v };
            list.Add(filter);

            // TextureUpscale=1|2|4 (nfs2se.conf): xBR when the textures are loaded (Glide2x/Xbr.c)
            var texscale = new Opt { Id = "texscale", Section = "video", Label = "o_texscale", Desc = "d_texscale" };
            texscale.Choices.AddRange(new[] { C("1", "v_off"), CL("2", "xBR 2x"), CL("4", "xBR 4x") });
            texscale.Applies = e => e == "glidegl";
            texscale.Get = e => { string v = (g.Conf.Get(null, "TextureUpscale") ?? "1").Trim(); return v == "2" || v == "4" ? v : "1"; };
            texscale.Set = (e, v) => g.Conf.Set(null, "TextureUpscale", v, null);
            texscale.Default = e => "1";
            texscale.Images = (e, v) => new[] { "texscale_" + v + "_" + e };
            list.Add(texscale);

            // Sharpen=0..100: CAS (AMD FidelityFX Contrast Adaptive Sharpening) on the final picture
            var sharpen = new Opt { Id = "sharpen", Section = "video", Label = "o_sharpen", Desc = "d_sharpen" };
            sharpen.Choices.AddRange(new[] { C("0", "v_off"), CL("25", "25%"), CL("50", "50%"), CL("75", "75%"), CL("100", "100%") });
            sharpen.Applies = e => e == "glidegl" || e == "swgl";
            sharpen.Get = e =>
            {
                string v = ((e == "swgl" ? g.Dd(e).Get(null, "Sharpen") : g.Conf.Get(null, "Sharpen")) ?? "0").Trim();
                return v == "" ? "0" : v;
            };
            sharpen.Set = (e, v) =>
            {
                if (e == "swgl") g.Dd(e).Set(null, "Sharpen", v, "Sharpen: 0 = desligado; 1..100 = nitidez CAS (AMD FidelityFX) na imagem final");
                else g.Conf.Set(null, "Sharpen", v, null);
            };
            sharpen.Default = e => "0";
            sharpen.Images = (e, v) => new[] { "sharpen_" + Nearest(v, 0, new[] { 0, 25, 50, 75, 100 }) + "_" + e };
            list.Add(sharpen);

            var aa = new Opt { Id = "aa", Section = "video", Label = "o_aa", Desc = "d_aa" };
            aa.Choices.AddRange(new[] { C("off", "v_off"), CL("2x", "2x"), CL("4x", "4x"), CL("8x", "8x"), CL("16x", "16x") });
            aa.Applies = e => e == "glide";
            aa.Get = e => { string v = (g.Dgv.Get("Glide", "Antialiasing") ?? "off").ToLowerInvariant(); return v == "appdriven" ? "off" : v; };
            aa.Set = (e, v) => g.Dgv.Set("Glide", "Antialiasing", v, null);
            aa.Default = e => "4x";
            aa.Images = (e, v) => new[] { "aa_" + v + "_" + e };
            list.Add(aa);

            // BrakeGlow=0/1/2 in nfs2se.conf (Glide OpenGL only): lit brake light glow
            var brake = new Opt { Id = "brakeglow", Section = "video", Label = "o_brakeglow", Desc = "d_brakeglow" };
            brake.Choices.AddRange(new[] { C("2", "v_bg2"), C("1", "v_bg1"), C("0", "v_off") });
            brake.Applies = e => e == "glidegl";
            brake.Get = e => { string v = (g.Conf.Get(null, "BrakeGlow") ?? "2").Trim(); return v == "0" || v == "1" ? v : "2"; };
            brake.Set = (e, v) => g.Conf.Set(null, "BrakeGlow", v, null);
            brake.Default = e => "2";
            brake.Images = (e, v) => new[] { "brakeglow_" + v + "_" + e };
            list.Add(brake);

            // ---------------- cockpit ----------------
            var cockpit = new Opt { Id = "cockpit", Section = "cockpit", Label = "o_cockpit", Desc = "d_cockpit" };
            cockpit.Choices.AddRange(new[] { C("1", "v_on"), C("0", "v_off") });
            cockpit.Applies = Gl;
            cockpit.Get = e => Bool01(e == "glide" ? g.Glidedash.Get(null, "Cockpit") : g.Conf.Get(null, "Cockpit"), "1");
            cockpit.Set = (e, v) => { if (e == "glide") g.Glidedash.Set(null, "Cockpit", v, null); else g.Conf.Set(null, "Cockpit", v, null); };
            cockpit.Default = e => "1";
            cockpit.Images = (e, v) => new[] { "cockpit_" + v + "_" + e, "cockpit_" + v };
            list.Add(cockpit);

            var horizon = new Opt { Id = "horizon", Section = "cockpit", Label = "o_horizon", Desc = "d_horizon" };
            horizon.Applies = Gl;
            horizon.ChoicesFor = e =>
            {
                var l = new List<Choice>();
                foreach (var s in new[] { "0", "30", "50", "60", "76", "90", "110" })
                    l.Add(CL(s, s == "76" ? L.F("v_default", "76") : s));
                return l;
            };
            horizon.Get = e => (e == "glide" ? g.Glidedash.Get(null, "HorizonShift") : g.Conf.Get(null, "CockpitHorizonShift")) ?? "76";
            horizon.Set = (e, v) => { if (e == "glide") g.Glidedash.Set(null, "HorizonShift", v, null); else g.Conf.Set(null, "CockpitHorizonShift", v, null); };
            horizon.Default = e => "76";
            horizon.Images = (e, v) => new[] { "horizon_" + v + "_" + e, "horizon_" + v, "cockpit_1_" + e, "cockpit_1" };
            list.Add(horizon);

            // ---------------- details ----------------
            var hd = new Opt { Id = "highdetail", Section = "details", Label = "o_highdetail", Desc = "d_highdetail" };
            hd.Choices.AddRange(new[] { C("3", "v_lod3"), C("2", "v_lod2"), C("1", "v_lod1"), C("0", "v_lod0") });
            // DetailLevel=0..3 in DDNFS.txt / DDNGL.txt / glidedash.txt / nfs2se.conf (same table in all four);
            // the older HighDetail=0|1 means 1|3
            Func<string, ConfFile> lodFile = e => e == "sw" ? g.Ddnfs : e == "swgl" ? g.Ddngl : e == "glidegl" ? g.Conf : g.Glidedash;
            hd.Get = e =>
            {
                var f = lodFile(e);
                string v = f.Get(null, "DetailLevel");
                if (v != null && v.Trim().Length == 1 && "0123".IndexOf(v.Trim()[0]) >= 0) return v.Trim();
                string old = f.Get(null, "HighDetail");
                return old != null && old.Trim() == "0" ? "1" : "3";
            };
            hd.Set = (e, v) => lodFile(e).Set(null, "DetailLevel", v, "DetailLevel: 0 baixo, 1 medio (original), 2 alto, 3 maximo");
            hd.Default = e => "3";
            hd.Notes = (e, v) => Ls("n_ingame");
            hd.Images = (e, v) => new[] { "detail_" + v + "_" + e, "detail_" + v, v == "2" ? "detail_3" : "detail_1" };
            list.Add(hd);

            // CarDetailDistance=metres in DDNFS.txt / DDNGL.txt (detail.c): the detailed car model apart from the
            // track distance. Far, the software renderer flickers on the detailed model's overlay layers.
            var cardist = new Opt { Id = "cardist", Section = "details", Label = "o_cardist", Desc = "d_cardist" };
            cardist.ChoicesFor = e =>
            {
                var l = new List<Choice> { C("", "v_cardist_level") };
                foreach (var m in new[] { "15", "25", "40", "60", "80", "100", "120", "150", "175", "200" }) l.Add(CL(m, m + " m"));
                return l;
            };
            cardist.Applies = e => Sw(e);
            cardist.Get = e => { string v = (lodFile(e).Get(null, "CarDetailDistance") ?? "").Trim(); return v == "0" ? "" : v; };
            cardist.Set = (e, v) => lodFile(e).Set(null, "CarDetailDistance", v,
                "CarDetailDistance: metros do carro detalhado (vazio = pelo DetailLevel); longe o modelo detalhado pisca no software");
            cardist.Default = e => "25";
            // no value = by DetailLevel (10 / 25 / 60 / 200 m); pictures exist for 15, 25, 60 and 200 m
            cardist.Images = (e, v) =>
            {
                string m = v;
                if (string.IsNullOrEmpty(m)) { string lv = hd.Get(e); m = lv == "0" ? "15" : lv == "1" ? "25" : lv == "2" ? "60" : "200"; }
                return new[] { "cardist_" + Nearest(m, 25, new[] { 15, 25, 60, 200 }) + "_" + e };
            };
            list.Add(cardist);

            // ---------------- sound ----------------
            var snd = new Opt { Id = "sndinterp", Section = "sound", Label = "o_sndinterp", Desc = "d_sndinterp" };
            snd.Choices.AddRange(new[] { C("0", "v_off"), C("1", "v_on") });
            snd.Applies = e => e == "glidegl";
            snd.Get = e => Bool01(g.Conf.Get(null, "LinearSoundInterpolation"), "0");
            snd.Set = (e, v) => g.Conf.Set(null, "LinearSoundInterpolation", v, null);
            snd.Default = e => "0";
            snd.Images = (e, v) => noImg;
            list.Add(snd);

            // ---------------- controls (nfs2se.exe) ----------------
            Func<string, string, string, Opt> confBool = (id, key, def) =>
            {
                var o = new Opt { Id = id, Section = "controls", Label = "o_" + id, Desc = "d_" + id };
                o.Choices.AddRange(new[] { C("0", "v_off"), C("1", "v_on") });
                o.Applies = e => e == "glidegl";
                o.Get = e => Bool01(g.Conf.Get(null, key), def);
                o.Set = (e, v) => g.Conf.Set(null, key, v, null);
                o.Default = e => def;
                o.Images = (e, v) => noImg;
                return o;
            };
            list.Add(confBool("deadzone", "JoystickApplyDeadzone", "0"));
            list.Add(confBool("noaxes", "JoystickDisableAxesInMenu", "0"));
            Func<string, string, Opt> joyBtn = (id, key) =>
            {
                var o = new Opt { Id = id, Section = "controls", Label = "o_" + id, Desc = "d_joybtn" };
                o.Applies = e => e == "glidegl";
                o.ChoicesFor = e =>
                {
                    var l = new List<Choice> { C("-1", "v_none") };
                    for (int i = 0; i < 16; i++) l.Add(CL(i.ToString(), L.F("v_button", (char)('A' + i), i)));
                    return l;
                };
                o.Get = e => g.Conf.Get(null, key) ?? "-1";
                o.Set = (e, v) => g.Conf.Set(null, key, v, null);
                o.Default = e => "-1";
                o.Images = (e, v) => noImg;
                return o;
            };
            list.Add(joyBtn("esc0", "Joystick0EscButton"));
            list.Add(joyBtn("reset0", "Joystick0ResetButton"));
            list.Add(joyBtn("esc1", "Joystick1EscButton"));
            list.Add(joyBtn("reset1", "Joystick1ResetButton"));
            Func<string, string, string, string, Opt> confText = (id, key, desc, def) =>
            {
                var o = new Opt { Id = id, Section = "controls", Label = "o_" + id, Desc = desc, IsText = true };
                o.Applies = e => e == "glidegl";
                o.Get = e => g.Conf.Get(null, key) ?? def;
                o.Set = (e, v) => g.Conf.Set(null, key, v.Trim(), null);
                o.Default = e => def;
                o.Images = (e, v) => noImg;
                return o;
            };
            list.Add(confText("axes0", "Joystick0Axes2", "d_axes", "0,1,2,3,4,5:0,0,0,0,0,0"));
            list.Add(confText("axes1", "Joystick1Axes2", "d_axes", "0,1,2,3,4,5:0,0,0,0,0,0"));
            list.Add(confText("dpad0", "Joystick0DPadButtons", "d_dpad", "-1,-1,-1,-1"));
            list.Add(confText("dpad1", "Joystick1DPadButtons", "d_dpad", "-1,-1,-1,-1"));

            // ---------------- network ----------------
            // nfs2se.conf holds the ports for every version (wsockipx reads them unless wsockipx.txt overrides).
            Func<string, string, string, Opt> net = (id, key, def) =>
            {
                var o = new Opt { Id = id, Section = "network", Label = "o_" + id, Desc = "d_net", IsText = true };
                o.Get = e => (e != "glidegl" && g.Wsock.HasKey(null, key) ? g.Wsock.Get(null, key) : g.Conf.Get(null, key)) ?? def;
                o.Set = (e, v) =>
                {
                    v = v.Trim();
                    g.Conf.Set(null, key, v, null);
                    if (g.Wsock.HasKey(null, key)) g.Wsock.Set(null, key, v, null);
                };
                o.Default = e => def;
                o.Validate = v =>
                {
                    v = v.Trim();
                    if (key == "Bcast")
                    {
                        System.Net.IPAddress a;
                        return System.Net.IPAddress.TryParse(v, out a) && v.Split('.').Length == 4 ? null : "x.x.x.x";
                    }
                    int p;
                    return int.TryParse(v, out p) && p > 0 && p < 65536 ? null : "1-65535";
                };
                o.Images = (e, v) => noImg;
                return o;
            };
            list.Add(net("port1", "Port1", "1030"));
            list.Add(net("port2", "Port2", "1029"));
            list.Add(net("bcast", "Bcast", "255.255.255.255"));

            var ipx = new Opt { Id = "ipx", Section = "network", Label = "o_ipx", Desc = "d_ipx" };
            ipx.Choices.AddRange(new[] { C("1", "v_on"), C("0", "v_off") });
            ipx.Applies = e => e != "glidegl";
            ipx.Get = e => Bool01(g.Wsock.Get(null, "Enable"), "1");
            ipx.Set = (e, v) => g.Wsock.Set(null, "Enable", v, null);
            ipx.Default = e => "1";
            ipx.Images = (e, v) => noImg;
            list.Add(ipx);

            var guid = new Opt { Id = "guid", Section = "network", Label = "o_guid", Desc = "d_guid" };
            guid.Choices.AddRange(new[] { C("1", "v_on"), C("0", "v_off") });
            guid.Applies = e => e == "glide";
            guid.Get = e => Bool01(g.Wsock.Get(null, "TranslateGuid"), "1");
            guid.Set = (e, v) => g.Wsock.Set(null, "TranslateGuid", v, null);
            guid.Default = e => "1";
            guid.Images = (e, v) => noImg;
            list.Add(guid);

            // ---------------- advanced ----------------
            var onecpu = confBool("onecpu", "UseOnlyOneCPU", "0");
            onecpu.Section = "advanced";
            list.Add(onecpu);

            // glidedash.txt HangWatchdog=<s>: NFS2SEA hung on a black screen in full screen (2026-11-22); the proxy closes
            // the game after that many seconds without a frame (game in front) and logs where it hung. 0 = off.
            var hangwd = new Opt { Id = "hangwd", Section = "advanced", Label = "o_hangwd", Desc = "d_hangwd" };
            hangwd.Applies = e => e == "glide";
            hangwd.ChoicesFor = e =>
            {
                var l = new List<Choice> { C("0", "v_off") };
                foreach (var s in new[] { "10", "20", "30", "60" })
                    l.Add(CL(s, s == "20" ? L.F("v_default", L.F("v_seconds", s)) : L.F("v_seconds", s)));
                return l;
            };
            hangwd.Get = e => (g.Glidedash.Get(null, "HangWatchdog") ?? "20").Trim();
            hangwd.Set = (e, v) => g.Glidedash.Set(null, "HangWatchdog", v, null);
            hangwd.Default = e => "20";
            hangwd.Images = (e, v) => noImg;
            list.Add(hangwd);

            // ---------------- cheats (cheats.txt, read by the game DLLs of all four exes) ----------------
            Func<string, string, string, string, Func<string, bool>, Opt> cheat = (id, key, group, note, applies) =>
            {
                var o = new Opt { Id = "ch_" + id, Section = "cheats", Group = group, Label = "o_ch_" + id, Desc = "d_ch_" + id };
                o.Choices.AddRange(new[] { C("0", "v_off"), C("1", "v_on") });
                o.Applies = applies;
                o.Get = e => { string v = (g.Cheats.Get(null, key) ?? "0").Trim(); return v == "" || v == "0" ? "0" : "1"; };
                o.Set = (e, v) => g.Cheats.Set(null, key, v, null);
                o.Default = e => "0";
                o.Notes = (e, v) => Ls(note);
                o.Images = (e, v) => noImg;
                return o;
            };
            Func<string, bool> any = e => true;
            list.Add(cheat("hollywood", "HOLLYWOOD", "g_unlocks", "n_ch_unlock", any));
            list.Add(cheat("bomber", "BOMBER", "g_unlocks", "n_ch_unlock", any));
            list.Add(cheat("fzr2000", "FZR2000", "g_unlocks", "n_ch_unlock", any));
            list.Add(cheat("tombstone", "TOMBSTONE", "g_unlocks", "n_ch_unlock", any));
            list.Add(cheat("pioneer", "PIONEER", "g_effects", "n_ch_effect", any));
            list.Add(cheat("slip", "SLIP", "g_effects", "n_ch_effect", any));
            list.Add(cheat("roadrage", "ROADRAGE", "g_effects", "n_ch_effect", any));
            list.Add(cheat("chase", "CHASE", "g_effects", "n_ch_effect", any));
            list.Add(cheat("slot", "SLOT", "g_effects", "n_ch_effect", any));
            list.Add(cheat("rushhour", "RUSHHOUR", "g_effects", "n_ch_effect", any));
            list.Add(cheat("rain", "RAIN", "g_effects", "n_ch_effect", any));       // software: game flag; Glide: weather table
            list.Add(cheat("mad", "MAD", "g_effects", "n_ch_effect", Gl));          // Glide exes only
            list.Add(cheat("kcjones", "KCJONES", "g_effects", "n_ch_effect", Gl));

            // TRAFFIC: cheats.c patches the race builder (0 game rules, 1 every mode incl. full grid/tournament/knockout, 2 never)
            var traffic = new Opt { Id = "traffic", Section = "cheats", Group = "g_traffic", Label = "o_traffic", Desc = "d_traffic" };
            traffic.Choices.AddRange(new[] { C("0", "v_tr_game"), C("1", "v_tr_all"), C("2", "v_tr_never") });
            traffic.Get = e => { string v = (g.Cheats.Get(null, "TRAFFIC") ?? "0").Trim(); return v == "1" || v == "2" ? v : "0"; };
            traffic.Set = (e, v) => g.Cheats.Set(null, "TRAFFIC", v, null);
            traffic.Default = e => "0";
            traffic.Notes = (e, v) => Ls("n_traffic");
            traffic.Images = (e, v) => noImg;
            list.Add(traffic);

            // SPECIAL: the game has a single car override, so one choice. go22/24/25/29/30/32 are the school bus in the game: omitted.
            var special = new Opt { Id = "ch_special", Section = "cheats", Group = "g_special", Label = "o_ch_special", Desc = "d_ch_special" };
            special.Choices.Add(C("none", "v_none"));
            foreach (var t in new[] { "madland", "schoolzone", "vip", "rexhour" }) special.Choices.Add(C(t, "v_ch_" + t));
            string[] vehicles = {
                "18|School Bus", "19|Jeep Comanche", "20|School Bus", "21|Kenworth T-600 semi truck", "23|Audi 100 quattro",
                "26|Mercedes-Benz SL 500", "27|Volkswagen 1600 Fastback", "28|Mazda Miata", "31|Mercedes-Benz Unimog \"Army\"",
                "33|Mercedes-Benz Unimog \"Snow\"", "34|Tram", "35|Lincoln Town Car limousine", "36|Mazda Miata (2)",
                "37|School Bus", "38|School Bus", "39|School Bus", "40|Crate", "41|Cart", "42|Outhouse", "43|T-Rex",
                "44|Wagon", "45|Souvenir stand 1", "46|Souvenir stand 2", "47|Souvenir stand 3", "48|Log", "49|Box", "50|Beer", "51|Ruin" };
            foreach (var v in vehicles)
            {
                string[] p = v.Split('|');
                special.Choices.Add(CL("go" + p[0], p[1] + " (go" + p[0] + ")"));
            }
            special.Get = e =>
            {
                string v = (g.Cheats.Get(null, "SPECIAL") ?? "none").Trim().ToLowerInvariant();
                return v == "" || v == "0" ? "none" : v;
            };
            special.Set = (e, v) => g.Cheats.Set(null, "SPECIAL", v, null);
            special.Default = e => "none";
            special.Notes = (e, v) => Ls("n_ch_effect");
            special.Images = (e, v) => noImg;
            list.Add(special);

            return list;
        }

        // Notes shown on a section page for versions where its options do not apply.
        public static List<string> SectionNotes(string section, string exe)
        {
            var l = new List<string>();
            if (section == "cockpit" && Sw(exe)) l.Add("n_cockpit_sw");
            if (section == "details") l.Add("n_ingame");
            if (section == "sound" && exe != "glidegl") l.Add("n_sound_other");
            if (section == "controls" && exe != "glidegl") l.Add("n_controls_other");
            if (section == "advanced" && exe != "glidegl" && exe != "glide") l.Add("n_adv_other");
            if (section == "cheats") l.Add("n_cheats_file");
            return l;
        }
    }
}
