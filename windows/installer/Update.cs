// "NFS2SE Update.exe": same payload as the setup, but only updates a game folder that is already installed.
// No CD and no zaps166 zips: the patched files are rebuilt from the originals already in the game folder
// (the copies kept as *.original by the language pack, or the files themselves), checked by MD5.
// The player's settings files and saves are kept; Brazilian Portuguese is applied again when it was active.
//   GUI:    "NFS2SE Update.exe"
//   silent: "NFS2SE Update.exe" /silent /dest <game folder> [/log <file>]
//   shot:   "NFS2SE Update.exe" --shot <out.png>
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Text;
using System.Threading;
using System.Windows.Forms;
using Microsoft.Win32;

namespace NFS2Installer
{
    partial class Installer
    {
        static readonly string[] GameExes = { "nfs2se", "NFS2SEN", "NFS2SEN-GL", "NFS2SEA", "NFS2SE Launcher" };

        public static bool LooksLikeGame(string dir)
        {
            return Directory.Exists(dir) && File.Exists(Path.Combine(dir, "install.win")) &&
                   Directory.Exists(Path.Combine(dir, "FEDATA")) && Directory.Exists(Path.Combine(dir, "GAMEDATA"));
        }

        // installed folder: the registry entry the setup writes, else the folder this program is in
        public static string FindInstalled()
        {
            try
            {
                using (var k = Registry.CurrentUser.OpenSubKey(@"Software\Microsoft\Windows\CurrentVersion\Uninstall\NFS2SE"))
                {
                    var p = k == null ? null : k.GetValue("InstallLocation") as string;
                    if (p != null && LooksLikeGame(p)) return p;
                }
            }
            catch { }
            string here = Path.GetDirectoryName(Application.ExecutablePath);
            if (LooksLikeGame(here)) return here;
            if (LooksLikeGame(Path.GetDirectoryName(here))) return Path.GetDirectoryName(here);
            return "";
        }

        // Portuguese is on when the Swedish slot holds the pack (originals kept as *.original) and the game is Swedish
        static bool PtActive(string dest)
        {
            try
            {
                string first = File.ReadLines(Path.Combine(dest, "install.win")).FirstOrDefault() ?? "";
                return first.ToLowerInvariant().Contains("swedish") && File.Exists(Path.Combine(dest, "text.swe.original"));
            }
            catch { return false; }
        }

        // a file of the installed game with the expected content: the *.original copy first, then the file itself
        static string FindBase(string dest, string rel, string md5)
        {
            foreach (var f in new[] { Path.Combine(dest, rel + ".original"), Path.Combine(dest, rel) })
                if (File.Exists(f) && FileMd5(f) == md5) return f;
            return null;
        }

        // a patch that overwrites its own base (NFS2SEA.EXE) keeps the original as <name>.original for the next update
        static void KeepOriginal(string dest, string rel, string baseFile)
        {
            string t = Path.Combine(dest, rel), o = t + ".original";
            if (string.Equals(Path.GetFullPath(baseFile), Path.GetFullPath(t), StringComparison.OrdinalIgnoreCase) && !File.Exists(o))
                File.Copy(t, o);
        }

        public bool Update(string dest)
        {
            int warnings = 0, updated = 0, same = 0;
            try
            {
                dest = Path.GetFullPath(dest);
                if (!LooksLikeGame(dest))
                    throw new Exception(T.S("Esta pasta não tem o jogo instalado (faltam install.win, FEDATA ou GAMEDATA): ", "This folder does not hold the installed game (missing install.win, FEDATA or GAMEDATA): ") + dest);
                foreach (var n in GameExes)
                    foreach (var p in Process.GetProcessesByName(n))
                    {
                        string f = null; try { f = p.MainModule.FileName; } catch { }
                        if (f == null || f.StartsWith(dest, StringComparison.OrdinalIgnoreCase))
                            throw new Exception(T.S("Feche o jogo e o launcher antes de atualizar (", "Close the game and the launcher before updating (") + n + ").");
                    }
                bool pt = PtActive(dest);
                Log(T.S("Pasta do jogo: ", "Game folder: ") + dest + (pt ? T.S("  (português ativo)", "  (Portuguese on)") : ""));

                var files = manifest.Where(m => m[0] == "file").ToList();
                var patches = manifest.Where(m => m[0] == "patch" || m[0] == "qpatch").ToList();
                int total = files.Count + patches.Count, done = 0;

                // 1) our files (settings the player may have changed stay)
                Log(T.S("Atualizando os arquivos do projeto e o launcher...", "Updating the project files and the launcher..."));
                foreach (var m in files)
                {
                    string f = Path.Combine(dest, m[2]);
                    Progress(++done, total);
                    if (File.Exists(f) && FileMd5(f) == m[1]) { same++; continue; }
                    if (KeepSettings.Contains(m[2], StringComparer.OrdinalIgnoreCase) && File.Exists(f)) { same++; continue; }
                    Write(dest, m[2], Payload(@"files\" + m[2]));
                    Log("  " + m[2]); updated++;
                }

                // 2) patched files, rebuilt from the originals in the game folder
                Log(T.S("Atualizando os arquivos corrigidos (a partir dos originais da pasta do jogo)...", "Updating the patched files (from the originals in the game folder)..."));
                foreach (var m in patches)
                {
                    Progress(++done, total);
                    string target = Path.Combine(dest, m[4]);
                    if (File.Exists(target) && FileMd5(target) == m[1]) { same++; continue; }
                    // where the base lives in the installed game, and its expected MD5
                    // (cdbase = a CD file the patch replaces in place, e.g. NFS2SEA.EXE: its original is NFS2SEA.EXE.original,
                    // or the file itself in a folder put together by hand from the CD, zaps166's zips and the ready files)
                    string[] src = m[2] == "cd" ? manifest.FirstOrDefault(c => (c[0] == "cd" || c[0] == "cdbase") && string.Equals(c[2], m[3], StringComparison.OrdinalIgnoreCase))
                                                : manifest.FirstOrDefault(z => z[0] == "zaps" && z[2] == m[2] && string.Equals(z[3], m[3], StringComparison.OrdinalIgnoreCase));
                    string baseFile = null;
                    if (src != null) baseFile = FindBase(dest, src[0] == "cdbase" ? src[2] : m[2] == "cd" ? src[3] : src[4], src[1]);
                    if (baseFile == null)
                    {
                        Log(T.S("  AVISO: sem o original de ", "  WARNING: no original of ") + m[3] + T.S(" na pasta do jogo; ", " in the game folder; ") + m[4] +
                            T.S(" não foi atualizado (use o instalador completo com o CD).", " was not updated (use the full setup with the CD)."));
                        warnings++; continue;
                    }
                    byte[] b = File.ReadAllBytes(baseFile), delta = Payload(@"patches\" + m[5]), r;
                    r = m[0] == "qpatch" ? Qfs.Pack(Delta.Apply(Qfs.Unpack(b), delta)) : Delta.Apply(b, delta);
                    if (Hex(r) != m[1]) throw new Exception("MD5: " + m[4]);
                    KeepOriginal(dest, m[4], baseFile);
                    Write(dest, m[4], r); Log("  " + m[4]); updated++;
                }

                // 3) language pack: put the new Portuguese files in the Swedish slot again
                if (pt) { Log(T.S("Aplicando de novo o português do Brasil...", "Applying Brazilian Portuguese again...")); LangPack.Apply(dest); }

                Log(T.S("Atualizados: ", "Updated: ") + updated + T.S(", já em dia: ", ", already current: ") + same + (warnings > 0 ? T.S(", avisos: ", ", warnings: ") + warnings : "") + ".");
                Log(T.S("Pronto! Saves e configurações foram mantidos.", "Done! Saves and settings were kept."));
                Log(T.S("Opcional, só para os exes originais NFS2SEN/NFS2SEA: correções do Windows em tools\\shims-sdb (veja o LEIA-ME.txt).",
                        "Optional, only for the original NFS2SEN/NFS2SEA exes: Windows fixes in tools\\shims-sdb (see LEIA-ME.txt)."));
                Progress(1, 1);
                return true;
            }
            catch (Exception e) { Log(T.S("ERRO: ", "ERROR: ") + e.Message); return false; }
        }
    }

    class UpdateForm : Form
    {
        readonly Installer inst;
        TextBox dest, log;
        Button go, close;
        ProgressBar bar;

        public UpdateForm(Installer i)
        {
            inst = i;
            Text = T.S("Atualização - Need for Speed II SE (NFSIISE)", "Update - Need for Speed II SE (NFSIISE)");
            ClientSize = new Size(640, 520); FormBorderStyle = FormBorderStyle.FixedDialog; MaximizeBox = false;
            StartPosition = FormStartPosition.CenterScreen; Font = new Font("Segoe UI", 9f);
            try { Icon = Icon.ExtractAssociatedIcon(Application.ExecutablePath); } catch { }
            int y = 12;
            var logo = SetupForm.LoadLogo();
            if (logo != null)
            {
                Controls.Add(new PictureBox { Image = logo, SizeMode = PictureBoxSizeMode.Zoom, Bounds = new Rectangle(12, y, 616, 100), BackColor = Color.Black });
                y += 108;
            }
            var l1 = new Label
            {
                Text = T.S("Atualiza um jogo já instalado (pelo NFS2SE Setup, ou à mão com os zips do zaps166 e os arquivos prontos). Não precisa do CD; saves e configurações ficam como estão.",
                           "Updates a game already installed (with NFS2SE Setup, or by hand from zaps166's zips and the ready files). No CD needed; saves and settings stay as they are."),
                Bounds = new Rectangle(12, y, 616, 36), Font = new Font(Font, FontStyle.Bold)
            };
            Controls.Add(l1); y += 42;
            Controls.Add(new Label { Text = T.S("Pasta do jogo instalado:", "Installed game folder:"), Bounds = new Rectangle(12, y, 616, 18) }); y += 20;
            dest = new TextBox { Bounds = new Rectangle(12, y, 508, 24), Text = Installer.FindInstalled() };
            var b = new Button { Text = T.S("Procurar...", "Browse..."), Bounds = new Rectangle(528, y - 1, 100, 26) };
            b.Click += (s, e) => { using (var d = new FolderBrowserDialog { SelectedPath = dest.Text }) if (d.ShowDialog(this) == DialogResult.OK) dest.Text = d.SelectedPath; };
            Controls.Add(dest); Controls.Add(b); y += 34;
            bar = new ProgressBar { Bounds = new Rectangle(12, y, 616, 16) }; Controls.Add(bar); y += 24;
            log = new TextBox { Multiline = true, ReadOnly = true, ScrollBars = ScrollBars.Vertical, Bounds = new Rectangle(12, y, 616, ClientSize.Height - y - 48), BackColor = SystemColors.Window };
            Controls.Add(log);
            go = new Button { Text = T.S("Atualizar", "Update"), Bounds = new Rectangle(ClientSize.Width - 212, ClientSize.Height - 38, 96, 28) };
            close = new Button { Text = T.S("Fechar", "Close"), Bounds = new Rectangle(ClientSize.Width - 108, ClientSize.Height - 38, 96, 28) };
            go.Click += (s, e) => Start(); close.Click += (s, e) => Close();
            Controls.Add(go); Controls.Add(close); AcceptButton = go;
            inst.Log = s => Ui(() => log.AppendText(s + "\r\n"));
            inst.Progress = (a, n) => Ui(() => { bar.Maximum = Math.Max(n, 1); bar.Value = Math.Min(a, bar.Maximum); });
        }

        void Ui(Action a) { if (InvokeRequired) BeginInvoke(a); else a(); }

        void Start()
        {
            string d = dest.Text.Trim();
            if (d.Length == 0) return;
            go.Enabled = false; close.Enabled = false;
            new Thread(() =>
            {
                bool ok = inst.Update(d);
                Ui(() => { close.Enabled = true; go.Enabled = !ok; });
            }) { IsBackground = true }.Start();
        }
    }

    static partial class Program
    {
        static int UpdateMain(string[] a)
        {
            if (a.Length >= 2 && a[0] == "--shot")
            {
                Application.EnableVisualStyles();
                var f = new UpdateForm(new Installer());
                f.Show(); Application.DoEvents();
                using (var b = new Bitmap(f.Width, f.Height)) { f.DrawToBitmap(b, new Rectangle(0, 0, f.Width, f.Height)); b.Save(a[1]); }
                return 0;
            }
            if (a.Length > 0 && a[0] == "/silent")
            {
                string d = null, logFile = null;
                for (int i = 1; i < a.Length; i++)
                    switch (a[i].ToLowerInvariant()) { case "/dest": d = a[++i]; break; case "/log": logFile = a[++i]; break; }
                if (d == null) d = Installer.FindInstalled();
                var inst = new Installer(); var sb = new StringBuilder();
                inst.Log = s => sb.AppendLine(s);
                bool ok = inst.Update(d);
                if (logFile != null) File.WriteAllText(Path.GetFullPath(logFile), sb.ToString(), Encoding.UTF8);
                else Console.Write(sb.ToString());
                return ok ? 0 : 1;
            }
            Application.EnableVisualStyles();
            Application.Run(new UpdateForm(new Installer()));
            return 0;
        }
    }
}
