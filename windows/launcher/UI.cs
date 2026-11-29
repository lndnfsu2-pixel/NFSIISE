// Launcher window, drawn in the style of the NFS II SE front end (orange striped panel, italic menu items).
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Text;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;
using System.Windows.Forms;

namespace NFS2Launcher
{
    static class Program
    {
        [DllImport("user32.dll")] static extern bool SetProcessDPIAware();

        [STAThread]
        static void Main()
        {
            try { SetProcessDPIAware(); } catch { }
            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            string[] a = Environment.GetCommandLineArgs();
            if (a.Length >= 3 && a[1] == "--shot")
            {
                // --shot out.png [section] [exe] [lang] [focusIndex]: renders the window off screen (used to check the layout)
                var f = new MainForm(a.Length > 3 ? a[3] : null, a.Length > 4 ? a[4] : null, a.Length > 5 ? a[5] : null);
                f.StartPosition = FormStartPosition.Manual;
                f.Location = new Point(-20000, -20000);
                f.ShowInTaskbar = false;
                f.Show();
                if (a.Length > 6) f.FocusRow(int.Parse(a[6]));
                Application.DoEvents();
                using (var bmp = new Bitmap(f.Width, f.Height))
                {
                    f.DrawToBitmap(bmp, new Rectangle(0, 0, f.Width, f.Height));
                    bmp.Save(a[2]);
                }
                f.Discard();
                return;
            }
            Application.Run(new MainForm(null, null, null));
        }
    }

    static class Th
    {
        public static float S = 1f;                 // DPI scale
        public static int P(float v) { return (int)Math.Round(v * S); }
        public static readonly Color Bg = Color.FromArgb(12, 10, 12);
        public static readonly Color Panel = Color.FromArgb(22, 19, 22);
        public static readonly Color Line = Color.FromArgb(70, 48, 20);
        public static readonly Color Orange = Color.FromArgb(247, 166, 35);
        public static readonly Color Deep = Color.FromArgb(214, 84, 26);
        public static readonly Color Red = Color.FromArgb(200, 20, 40);
        public static readonly Color Yellow = Color.FromArgb(255, 214, 72);
        public static readonly Color Cream = Color.FromArgb(255, 236, 196);
        public static readonly Color Gray = Color.FromArgb(170, 164, 160);
        public static readonly Color Warn = Color.FromArgb(255, 186, 40);
        static string display, body;

        static bool Has(string name)
        {
            using (var fc = new InstalledFontCollection())
                foreach (var f in fc.Families) if (string.Equals(f.Name, name, StringComparison.OrdinalIgnoreCase)) return true;
            return false;
        }
        // Condensed heavy italic like the game menu; body text plain.
        public static Font Display(float pt, bool italic = true)
        {
            if (display == null) display = Has("Agency FB") ? "Agency FB" : Has("Bahnschrift Condensed") ? "Bahnschrift Condensed" : "Arial Narrow";
            return new Font(display, pt, FontStyle.Bold | (italic ? FontStyle.Italic : 0));
        }
        public static Font Body(float pt, bool bold = false)
        {
            if (body == null) body = Has("Bahnschrift") ? "Bahnschrift" : "Segoe UI";
            return new Font(body, pt, bold ? FontStyle.Bold : FontStyle.Regular);
        }
        public static void Hq(Graphics g)
        {
            g.SmoothingMode = SmoothingMode.AntiAlias;
            g.TextRenderingHint = TextRenderingHint.AntiAlias;   // GridFit breaks Agency FB spacing ("softw are")
            g.InterpolationMode = InterpolationMode.HighQualityBicubic;
            g.PixelOffsetMode = PixelOffsetMode.HighQuality;
        }
        // Text with dark drop shadow, like the game's menu labels.
        public static void Shadow(Graphics g, string s, Font f, Color c, RectangleF r, StringFormat sf)
        {
            using (var sh = new SolidBrush(Color.FromArgb(170, 0, 0, 0)))
                g.DrawString(s, f, sh, new RectangleF(r.X + P(2), r.Y + P(2), r.Width, r.Height), sf);
            using (var b = new SolidBrush(c)) g.DrawString(s, f, b, r, sf);
        }
        public static GraphicsPath Slant(RectangleF r, float k)
        {
            var p = new GraphicsPath();
            p.AddPolygon(new[] { new PointF(r.Left + k, r.Top), new PointF(r.Right, r.Top), new PointF(r.Right - k, r.Bottom), new PointF(r.Left, r.Bottom) });
            return p;
        }
    }

    static class Shots
    {
        static readonly Dictionary<string, Image> cache = new Dictionary<string, Image>();
        public static string Dir;
        public static Image Find(string[] names)
        {
            if (names == null) return null;
            foreach (var n in names)
            {
                Image im;
                if (cache.TryGetValue(n, out im)) { if (im != null) return im; continue; }
                im = null;
                foreach (var ext in new[] { ".jpg", ".png" })
                {
                    string p = Path.Combine(Dir, n + ext);
                    if (File.Exists(p))
                    {
                        try { im = Image.FromStream(new MemoryStream(File.ReadAllBytes(p))); } catch { }
                        break;
                    }
                }
                cache[n] = im;
                if (im != null) return im;
            }
            return null;
        }
    }

    // ---------------------------------------------------------------- preview (screenshot + texts)
    class PreviewPanel : Control
    {
        public Image Shot;
        public string Title = "", Value = "", Desc = "";
        public List<string> Warnings = new List<string>(), Notes = new List<string>();
        public bool HasImages = true;

        public PreviewPanel() { DoubleBuffered = true; SetStyle(ControlStyles.ResizeRedraw, true); }

        protected override void OnPaint(PaintEventArgs e)
        {
            var g = e.Graphics; Th.Hq(g);
            g.Clear(Th.Panel);
            int pad = Th.P(14);
            float y = pad;
            float w = Width - 2 * pad;
            if (HasImages)
            {
                float ih = w * 9f / 16f;
                var ir = new RectangleF(pad, y, w, ih);
                using (var b = new SolidBrush(Color.Black)) g.FillRectangle(b, ir);
                if (Shot != null)
                {
                    float s = Math.Min(ir.Width / Shot.Width, ir.Height / Shot.Height);
                    float dw = Shot.Width * s, dh = Shot.Height * s;
                    g.DrawImage(Shot, ir.X + (ir.Width - dw) / 2, ir.Y + (ir.Height - dh) / 2, dw, dh);
                }
                else
                {
                    using (var f = Th.Display(14)) using (var sf = new StringFormat { Alignment = StringAlignment.Center, LineAlignment = StringAlignment.Center })
                        Th.Shadow(g, L.T("no_shot"), f, Color.FromArgb(90, 90, 90), ir, sf);
                }
                using (var pen = new Pen(Th.Line, Th.P(2))) g.DrawRectangle(pen, ir.X, ir.Y, ir.Width, ir.Height);
                // orange corner tag like the game's highlight bar
                using (var path = Th.Slant(new RectangleF(ir.X, ir.Bottom - Th.P(4), ir.Width * 0.4f, Th.P(4)), Th.P(4)))
                using (var b = new LinearGradientBrush(new RectangleF(ir.X, 0, ir.Width * 0.4f, 1), Th.Yellow, Th.Deep, 0f))
                    g.FillPath(b, path);
                y += ih + Th.P(12);
            }
            using (var f = Th.Display(20))
            {
                var sz = g.MeasureString(Title, f, (int)w);
                Th.Shadow(g, Title, f, Th.Cream, new RectangleF(pad, y, w, sz.Height), StringFormat.GenericDefault);
                y += sz.Height;
            }
            if (!string.IsNullOrEmpty(Value))
                using (var f = Th.Display(16))
                {
                    var sz = g.MeasureString(Value, f, (int)w);
                    Th.Shadow(g, Value, f, Th.Yellow, new RectangleF(pad, y, w, sz.Height), StringFormat.GenericDefault);
                    y += sz.Height + Th.P(4);
                }
            using (var f = Th.Body(9.5f))
            {
                if (!string.IsNullOrEmpty(Desc))
                {
                    var sz = g.MeasureString(Desc, f, (int)w);
                    using (var b = new SolidBrush(Color.FromArgb(220, 214, 206))) g.DrawString(Desc, f, b, new RectangleF(pad, y, w, sz.Height + 2));
                    y += sz.Height + Th.P(8);
                }
                foreach (var wk in Warnings) y = Box(g, f, "⚠  " + wk, pad, y, w, Th.Warn, Color.FromArgb(60, 40, 8)) + Th.P(6);
                foreach (var nk in Notes) y = Box(g, f, "ℹ  " + nk, pad, y, w, Color.FromArgb(150, 190, 230), Color.FromArgb(20, 30, 42)) + Th.P(6);
            }
        }

        static float Box(Graphics g, Font f, string text, float x, float y, float w, Color fg, Color bg)
        {
            int ip = Th.P(8);
            var sz = g.MeasureString(text, f, (int)(w - 2 * ip - Th.P(4)));
            var r = new RectangleF(x, y, w, sz.Height + 2 * ip);
            using (var b = new SolidBrush(bg)) g.FillRectangle(b, r);
            using (var b = new SolidBrush(fg)) g.FillRectangle(b, x, y, Th.P(4), r.Height);
            using (var b = new SolidBrush(fg)) g.DrawString(text, f, b, new RectangleF(x + ip + Th.P(4), y + ip, w - 2 * ip - Th.P(4), sz.Height + 2));
            return r.Bottom;
        }
    }

    // ---------------------------------------------------------------- one option: label  ◄ value ►
    class OptionRow : Control
    {
        public readonly Opt Opt;
        readonly MainForm form;
        readonly TextBox box;
        bool hover;
        string error;

        public OptionRow(MainForm form, Opt opt)
        {
            this.form = form; Opt = opt;
            DoubleBuffered = true;
            SetStyle(ControlStyles.Selectable | ControlStyles.ResizeRedraw, true);
            TabStop = true;
            Height = Th.P(46);
            if (opt.IsText)
            {
                box = new TextBox
                {
                    BorderStyle = BorderStyle.FixedSingle, BackColor = Color.FromArgb(8, 8, 10), ForeColor = Th.Yellow,
                    Font = Th.Body(10.5f), Text = opt.Get(form.Exe)
                };
                box.TextChanged += (s, e) =>
                {
                    error = opt.Validate != null ? opt.Validate(box.Text) : null;
                    box.ForeColor = error == null ? Th.Yellow : Color.OrangeRed;
                    if (error == null && box.Text.Trim() != (opt.Get(form.Exe) ?? "")) { opt.Set(form.Exe, box.Text); form.Changed(this); }
                    Invalidate();
                };
                box.Enter += (s, e) => { form.ShowOption(this); Invalidate(); };
                box.Leave += (s, e) => Invalidate();
                Controls.Add(box);
            }
        }

        public void Reload() { if (box != null) box.Text = Opt.Get(form.Exe); Invalidate(); }

        bool Active { get { return hover || Focused || (box != null && box.Focused); } }
        Rectangle ValueRect { get { int x = (int)(Width * 0.50f); return new Rectangle(x, Th.P(6), Width - x - Th.P(8), Height - Th.P(12)); } }

        protected override void OnLayout(LayoutEventArgs e)
        {
            base.OnLayout(e);
            if (box != null)
            {
                var r = ValueRect;
                box.SetBounds(r.X + Th.P(4), r.Y + (r.Height - box.Height) / 2, r.Width - Th.P(8), box.Height);
            }
        }
        protected override void OnMouseEnter(EventArgs e) { hover = true; form.ShowOption(this); Invalidate(); base.OnMouseEnter(e); }
        protected override void OnMouseLeave(EventArgs e) { hover = false; Invalidate(); base.OnMouseLeave(e); }
        protected override void OnGotFocus(EventArgs e) { form.ShowOption(this); Invalidate(); base.OnGotFocus(e); }
        protected override void OnLostFocus(EventArgs e) { Invalidate(); base.OnLostFocus(e); }

        protected override void OnMouseDown(MouseEventArgs e)
        {
            if (box != null) { box.Focus(); return; }
            Focus();
            var r = ValueRect;
            if (e.Button == MouseButtons.Right) Step(-1);
            else Step(e.X < r.X + r.Width / 3 && e.X >= r.X ? -1 : 1);
        }
        protected override void OnMouseWheel(MouseEventArgs e) { if (box == null && Focused) Step(e.Delta > 0 ? -1 : 1); }
        protected override bool IsInputKey(Keys k) { return k == Keys.Left || k == Keys.Right || k == Keys.Up || k == Keys.Down || base.IsInputKey(k); }
        protected override void OnKeyDown(KeyEventArgs e)
        {
            if (e.KeyCode == Keys.Left) Step(-1);
            else if (e.KeyCode == Keys.Right || e.KeyCode == Keys.Enter || e.KeyCode == Keys.Space) Step(1);
            else if (e.KeyCode == Keys.Down) Parent.SelectNextControl(this, true, true, true, true);
            else if (e.KeyCode == Keys.Up) Parent.SelectNextControl(this, false, true, true, true);
            base.OnKeyDown(e);
        }

        void Step(int d)
        {
            if (Opt.IsText) return;
            var l = Opt.ListFor(form.Exe);
            string cur = Opt.Get(form.Exe);
            int i = l.FindIndex(c => c.Value == cur);
            i = ((i < 0 ? 0 : i + d) % l.Count + l.Count) % l.Count;
            Opt.Set(form.Exe, l[i].Value);
            form.Changed(this);
            form.ShowOption(this);
            Invalidate();
        }

        public string ValueLabel()
        {
            if (Opt.IsText) return Opt.Get(form.Exe);
            string cur = Opt.Get(form.Exe);
            var c = Opt.ListFor(form.Exe).Find(x => x.Value == cur);
            return c != null ? c.Label : cur;
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            var g = e.Graphics; Th.Hq(g);
            g.Clear(Th.Panel);
            var all = new RectangleF(0, Th.P(3), Width - 1, Height - Th.P(6));
            if (Active)
            {
                using (var path = Th.Slant(all, Th.P(10)))
                using (var b = new LinearGradientBrush(all, Color.FromArgb(150, Th.Deep), Color.FromArgb(10, Th.Deep), 0f))
                    g.FillPath(b, path);
                using (var b = new SolidBrush(Th.Yellow)) g.FillRectangle(b, 0, all.Y, Th.P(4), all.Height);
            }
            else
                using (var pen = new Pen(Color.FromArgb(40, 255, 200, 120))) g.DrawLine(pen, Th.P(10), all.Bottom, Width - Th.P(10), all.Bottom);

            var sf = new StringFormat { LineAlignment = StringAlignment.Center, Trimming = StringTrimming.EllipsisCharacter, FormatFlags = StringFormatFlags.NoWrap };
            using (var f = Th.Display(14.5f))
                Th.Shadow(g, L.T(Opt.Label).ToLowerInvariant(), f, Active ? Color.White : Th.Cream, new RectangleF(Th.P(14), 0, Width * 0.50f - Th.P(16), Height), sf);
            if (box != null)
            {
                if (error != null)
                    using (var f = Th.Body(7.5f)) using (var b = new SolidBrush(Color.OrangeRed))
                        g.DrawString(error, f, b, ValueRect.Right - Th.P(60), ValueRect.Bottom - Th.P(4));
                return;
            }
            var r = ValueRect;
            float a = Th.P(7);
            using (var b = new SolidBrush(Active ? Th.Yellow : Th.Orange))
            {
                float cy = r.Y + r.Height / 2f;
                g.FillPolygon(b, new[] { new PointF(r.X + Th.P(4), cy), new PointF(r.X + Th.P(4) + a * 1.3f, cy - a), new PointF(r.X + Th.P(4) + a * 1.3f, cy + a) });
                g.FillPolygon(b, new[] { new PointF(r.Right - Th.P(4), cy), new PointF(r.Right - Th.P(4) - a * 1.3f, cy - a), new PointF(r.Right - Th.P(4) - a * 1.3f, cy + a) });
            }
            sf.Alignment = StringAlignment.Center;
            string vl = ValueLabel();
            float vw = r.Width - Th.P(36), vpt = 14.5f;
            Font vf = Th.Display(vpt);
            // long values (cheats: vehicle names) shrink to fit instead of being cut off
            while (vpt > 8.5f && g.MeasureString(vl, vf).Width * 1.04f > vw) { vf.Dispose(); vpt -= 0.5f; vf = Th.Display(vpt); }
            using (vf)
                Th.Shadow(g, vl, vf, Th.Yellow, new RectangleF(r.X + Th.P(18), 0, vw, Height), sf);
        }
    }

    // ---------------------------------------------------------------- sub-header between groups of options
    class HeaderRow : Control
    {
        readonly string text;
        public HeaderRow(string text, int width)
        {
            this.text = text; Width = width; Height = Th.P(34);
            DoubleBuffered = true; TabStop = false;
            SetStyle(ControlStyles.Selectable, false);
        }
        protected override void OnPaint(PaintEventArgs e)
        {
            var g = e.Graphics; Th.Hq(g);
            g.Clear(Th.Panel);
            var sf = new StringFormat { LineAlignment = StringAlignment.Far, Trimming = StringTrimming.EllipsisCharacter, FormatFlags = StringFormatFlags.NoWrap };
            using (var f = Th.Display(12f))
                Th.Shadow(g, text.ToLowerInvariant(), f, Th.Orange, new RectangleF(Th.P(14), 0, Width - Th.P(28), Height - Th.P(4)), sf);
            using (var pen = new Pen(Color.FromArgb(110, 255, 160, 60), Th.P(2)))
                g.DrawLine(pen, Th.P(10), Height - Th.P(2), Width - Th.P(10), Height - Th.P(2));
        }
    }

    // ---------------------------------------------------------------- note box inside the option list
    class NoteRow : Control
    {
        readonly string key;
        public NoteRow(string key, int width)
        {
            this.key = key; DoubleBuffered = true; Width = width;
            using (var g = CreateGraphics()) using (var f = Th.Body(9.5f))
                Height = (int)g.MeasureString(L.T(key), f, width - Th.P(34)).Height + Th.P(22);
        }
        protected override void OnPaint(PaintEventArgs e)
        {
            var g = e.Graphics; Th.Hq(g);
            g.Clear(Th.Panel);
            var r = new Rectangle(0, Th.P(4), Width - 1, Height - Th.P(8));
            using (var b = new SolidBrush(Color.FromArgb(20, 30, 42))) g.FillRectangle(b, r);
            using (var b = new SolidBrush(Color.FromArgb(150, 190, 230))) g.FillRectangle(b, 0, r.Y, Th.P(4), r.Height);
            using (var f = Th.Body(9.5f)) using (var b = new SolidBrush(Color.FromArgb(190, 215, 240)))
                g.DrawString(L.T(key), f, b, new RectangleF(Th.P(16), r.Y + Th.P(7), Width - Th.P(30), r.Height));
        }
    }

    // ---------------------------------------------------------------- executable card
    class ExeCard : Control
    {
        public readonly string Id;
        readonly MainForm form;
        bool hover;
        public ExeCard(MainForm form, string id)
        {
            this.form = form; Id = id;
            DoubleBuffered = true; Height = Th.P(104);
            SetStyle(ControlStyles.Selectable | ControlStyles.ResizeRedraw, true);
            TabStop = true;
            Cursor = Cursors.Hand;
        }
        protected override void OnMouseEnter(EventArgs e) { hover = true; form.ShowExe(Id); Invalidate(); }
        protected override void OnMouseLeave(EventArgs e) { hover = false; form.ShowExe(form.Exe); Invalidate(); }
        protected override void OnGotFocus(EventArgs e) { form.ShowExe(Id); Invalidate(); }
        protected override void OnLostFocus(EventArgs e) { Invalidate(); }
        protected override void OnMouseDown(MouseEventArgs e) { Focus(); form.SelectExe(Id); }
        protected override void OnDoubleClick(EventArgs e) { form.SelectExe(Id); form.Play(); }
        protected override bool IsInputKey(Keys k) { return k == Keys.Up || k == Keys.Down || base.IsInputKey(k); }
        protected override void OnKeyDown(KeyEventArgs e)
        {
            if (e.KeyCode == Keys.Enter || e.KeyCode == Keys.Space) form.SelectExe(Id);
            else if (e.KeyCode == Keys.Down) Parent.SelectNextControl(this, true, true, true, true);
            else if (e.KeyCode == Keys.Up) Parent.SelectNextControl(this, false, true, true, true);
        }
        protected override void OnPaint(PaintEventArgs e)
        {
            var g = e.Graphics; Th.Hq(g);
            g.Clear(Th.Panel);
            bool sel = form.Exe == Id, ok = form.Game.ExeExists(Id);
            var r = new RectangleF(Th.P(2), Th.P(4), Width - Th.P(5), Height - Th.P(9));
            using (var path = Th.Slant(r, Th.P(12)))
            {
                Color c1 = sel ? Color.FromArgb(170, Th.Deep) : hover || Focused ? Color.FromArgb(90, Th.Deep) : Color.FromArgb(34, 30, 34);
                using (var b = new LinearGradientBrush(r, c1, Color.FromArgb(28, 24, 28), 0f)) g.FillPath(b, path);
                using (var pen = new Pen(sel ? Th.Yellow : Th.Line, Th.P(sel ? 2 : 1))) g.DrawPath(pen, path);
            }
            float th = r.Height - Th.P(16), tw = th * 16f / 9f;
            var tr = new RectangleF(r.X + Th.P(18), r.Y + Th.P(8), tw, th);
            var img = Shots.Find(new[] { "exe_" + Id });
            using (var b = new SolidBrush(Color.Black)) g.FillRectangle(b, tr);
            if (img != null)
            {
                float s = Math.Min(tr.Width / img.Width, tr.Height / img.Height);
                g.DrawImage(img, tr.X + (tr.Width - img.Width * s) / 2, tr.Y + (tr.Height - img.Height * s) / 2, img.Width * s, img.Height * s);
            }
            if (!ok) using (var b = new SolidBrush(Color.FromArgb(170, 0, 0, 0))) g.FillRectangle(b, tr);
            float tx = tr.Right + Th.P(14);
            var sf = new StringFormat { Trimming = StringTrimming.EllipsisCharacter, FormatFlags = StringFormatFlags.NoWrap };
            using (var f = Th.Display(17))
                Th.Shadow(g, L.T("exe_" + Id).ToLowerInvariant(), f, ok ? (sel ? Color.White : Th.Cream) : Th.Gray, new RectangleF(tx, tr.Y - Th.P(2), r.Right - tx - Th.P(8), Th.P(30)), sf);
            using (var f = Th.Body(9.5f))
            {
                using (var b = new SolidBrush(ok ? Th.Yellow : Color.OrangeRed))
                    g.DrawString(Game.ExeFile(Id) + (ok ? "" : "  —  " + L.T("missing")), f, b, new RectangleF(tx, tr.Y + Th.P(30), r.Right - tx - Th.P(8), Th.P(20)), sf);
                if (sel)
                    using (var b = new SolidBrush(Th.Yellow)) using (var fb = Th.Display(12))
                        g.DrawString("✔ " + L.T("selected"), fb, b, tx, tr.Bottom - Th.P(22));
            }
        }
    }

    // ---------------------------------------------------------------- flat game button
    class GameButton : Control
    {
        public bool Primary;
        bool hover, down;
        public GameButton(string text, bool primary)
        {
            Text = text; Primary = primary; DoubleBuffered = true; Cursor = Cursors.Hand;
            SetStyle(ControlStyles.Selectable | ControlStyles.SupportsTransparentBackColor, true);
            TabStop = true;
        }
        protected override void OnMouseEnter(EventArgs e) { hover = true; Invalidate(); }
        protected override void OnMouseLeave(EventArgs e) { hover = false; down = false; Invalidate(); }
        protected override void OnMouseDown(MouseEventArgs e) { down = true; Invalidate(); }
        protected override void OnMouseUp(MouseEventArgs e) { down = false; Invalidate(); }
        protected override void OnKeyDown(KeyEventArgs e) { if (e.KeyCode == Keys.Enter || e.KeyCode == Keys.Space) OnClick(EventArgs.Empty); }
        protected override void OnTextChanged(EventArgs e) { Invalidate(); base.OnTextChanged(e); }
        protected override void OnPaint(PaintEventArgs e)
        {
            var g = e.Graphics; Th.Hq(g);
            g.Clear(Parent != null ? Parent.BackColor : Th.Bg);
            var r = new RectangleF(1, 1, Width - 3, Height - 3);
            if (down) r.Offset(Th.P(1), Th.P(1));
            using (var path = Th.Slant(r, Height * 0.35f))
            {
                if (Primary)
                    using (var b = new LinearGradientBrush(r, hover ? Color.FromArgb(255, 230, 120) : Th.Yellow, hover ? Th.Orange : Th.Deep, 90f)) g.FillPath(b, path);
                else
                    using (var b = new SolidBrush(hover || Focused ? Color.FromArgb(70, 44, 18) : Color.FromArgb(34, 28, 30))) g.FillPath(b, path);
                using (var pen = new Pen(Primary ? Color.FromArgb(120, 40, 0) : (hover || Focused ? Th.Yellow : Th.Orange), Th.P(1.5f))) g.DrawPath(pen, path);
            }
            var sf = new StringFormat { Alignment = StringAlignment.Center, LineAlignment = StringAlignment.Center };
            using (var f = Th.Display(Primary ? 17 : 12.5f))
            {
                if (Primary)
                {
                    using (var b = new SolidBrush(Color.FromArgb(120, 255, 255, 255))) g.DrawString(Text, f, b, new RectangleF(r.X + 1, r.Y + 1, r.Width, r.Height), sf);
                    using (var b = new SolidBrush(Color.FromArgb(40, 10, 0))) g.DrawString(Text, f, b, r, sf);
                }
                else Th.Shadow(g, Text, f, hover ? Color.White : Th.Cream, r, sf);
            }
        }
    }

    // ---------------------------------------------------------------- main window
    class MainForm : Form
    {
        public readonly Game Game;
        public string Exe = "swgl";
        string section = "version";
        readonly List<Opt> opts;
        readonly string[] sections = { "version", "video", "cockpit", "details", "sound", "controls", "network", "advanced", "cheats" };
        readonly Dictionary<string, RectangleF> menuRects = new Dictionary<string, RectangleF>();
        RectangleF playRect, exitRect, closeRect, minRect;
        string menuHover;
        readonly Panel list;
        readonly PreviewPanel preview;
        readonly ComboBox langBox;
        readonly GameButton btnPlay, btnSave, btnRestore, btnEdit, btnFolder;
        string status = "";
        bool statusWarn;
        readonly string iniPath;
        bool loading;

        const int W = 1240, H = 790, LeftW = 262;

        public void FocusRow(int i)
        {
            int k = 0;
            foreach (Control c in list.Controls)
                if (c is OptionRow || c is ExeCard)
                {
                    if (k++ == i)
                    {
                        c.Focus();
                        if (c is OptionRow) ShowOption((OptionRow)c); else ShowExe(((ExeCard)c).Id);
                    }
                }
            Application.DoEvents();
        }
        bool discard;
        public void Discard() { discard = true; Close(); }

        public MainForm(string startSection, string startExe, string startLang) : this()
        {
            if (startExe != null) Exe = startExe;
            if (startLang != null) { int i = Array.IndexOf(L.Codes, startLang); if (i >= 0) { loading = true; langBox.SelectedIndex = i; L.Lang = i; loading = false; ApplyTexts(); } }
            if (startSection != null) section = startSection;
            BuildPage();
        }

        void ApplyTexts()
        {
            btnPlay.Text = L.T("play"); btnSave.Text = L.T("save"); btnRestore.Text = L.T("restore");
            btnEdit.Text = L.T("edit"); btnFolder.Text = L.T("folder");
        }

        MainForm()
        {
            using (var g = CreateGraphics()) Th.S = g.DpiX / 96f;
            string dir = AppDomain.CurrentDomain.BaseDirectory;
            // allow running from the source/build folder too
            if (!File.Exists(Path.Combine(dir, "install.win")) && File.Exists(@"B:\DEV\NFSIISE 1.4.0\install.win")) dir = @"B:\DEV\NFSIISE 1.4.0";
            Game = new Game(dir);
            Shots.Dir = Path.Combine(dir, "launcher", "shots");
            iniPath = Path.Combine(dir, "launcher", "launcher.ini");
            opts = Options.Build(Game);

            Text = "Need for Speed II SE — Launcher";
            FormBorderStyle = FormBorderStyle.None;
            StartPosition = FormStartPosition.CenterScreen;
            ClientSize = new Size(Th.P(W), Th.P(H));
            BackColor = Th.Bg;
            DoubleBuffered = true;
            KeyPreview = true;
            try { Icon = Icon.ExtractAssociatedIcon(Application.ExecutablePath); } catch { }

            LoadIni();

            int x0 = Th.P(LeftW + 26), top = Th.P(132), bottom = Th.P(H - 78);
            int listW = Th.P(500);
            list = new Panel { Location = new Point(x0, top), Size = new Size(listW, bottom - top), BackColor = Th.Panel, AutoScroll = true };
            Controls.Add(list);
            preview = new PreviewPanel { Location = new Point(x0 + listW + Th.P(18), top), Size = new Size(ClientSize.Width - x0 - listW - Th.P(18) - Th.P(22), bottom - top) };
            Controls.Add(preview);

            langBox = new ComboBox
            {
                DropDownStyle = ComboBoxStyle.DropDownList, DrawMode = DrawMode.OwnerDrawFixed, FlatStyle = FlatStyle.Flat,
                BackColor = Color.FromArgb(30, 24, 26), ForeColor = Th.Yellow, Font = Th.Body(10f), ItemHeight = Th.P(24),
                Width = Th.P(200)
            };
            foreach (var n in L.Names) langBox.Items.Add(n);
            langBox.DrawItem += (s, e) =>
            {
                if (e.Index < 0) return;
                bool sel = (e.State & DrawItemState.Selected) != 0;
                using (var b = new SolidBrush(sel ? Th.Deep : Color.FromArgb(30, 24, 26))) e.Graphics.FillRectangle(b, e.Bounds);
                using (var b = new SolidBrush(sel ? Color.White : Th.Yellow))
                    e.Graphics.DrawString(L.Names[e.Index], langBox.Font, b, e.Bounds.X + Th.P(6), e.Bounds.Y + Th.P(3));
            };
            langBox.Location = new Point(ClientSize.Width - langBox.Width - Th.P(96), Th.P(20));
            langBox.SelectedIndex = L.Lang;
            langBox.SelectedIndexChanged += (s, e) => { if (!loading) SetLanguage(langBox.SelectedIndex); };
            langBox.DropDown += (s, e) => ShowLanguage();
            langBox.MouseEnter += (s, e) => ShowLanguage();
            Controls.Add(langBox);

            int by = Th.P(H - 62), bh = Th.P(44);
            btnPlay = new GameButton(L.T("play"), true) { Size = new Size(Th.P(190), bh) };
            btnPlay.Location = new Point(ClientSize.Width - btnPlay.Width - Th.P(22), by);
            btnPlay.Click += (s, e) => Play();
            btnSave = new GameButton(L.T("save"), false) { Size = new Size(Th.P(140), bh) };
            btnSave.Location = new Point(btnPlay.Left - btnSave.Width - Th.P(10), by);
            btnSave.Click += (s, e) => Save();
            btnRestore = new GameButton(L.T("restore"), false) { Size = new Size(Th.P(150), bh) };
            btnRestore.Location = new Point(btnSave.Left - btnRestore.Width - Th.P(10), by);
            btnRestore.Click += (s, e) => RestoreDefaults();
            btnEdit = new GameButton(L.T("edit"), false) { Size = new Size(Th.P(150), bh) };
            btnEdit.Location = new Point(btnRestore.Left - btnEdit.Width - Th.P(10), by);
            btnEdit.Click += (s, e) => EditFiles();
            btnFolder = new GameButton(L.T("folder"), false) { Size = new Size(Th.P(110), bh) };
            btnFolder.Location = new Point(btnEdit.Left - btnFolder.Width - Th.P(10), by);
            btnFolder.Click += (s, e) => { try { Process.Start("explorer.exe", "\"" + Game.Dir + "\""); } catch { } };
            Controls.AddRange(new Control[] { btnPlay, btnSave, btnRestore, btnEdit, btnFolder });
        }

        // ------------------------------------------------ settings of the launcher itself
        void LoadIni()
        {
            loading = true;
            string ui = null, exe = null;
            try
            {
                if (File.Exists(iniPath))
                    foreach (var line in File.ReadAllLines(iniPath))
                    {
                        if (line.StartsWith("UiLang=")) ui = line.Substring(7).Trim();
                        if (line.StartsWith("Exe=")) exe = line.Substring(4).Trim();
                    }
            }
            catch { }
            if (exe != null && Array.IndexOf(Game.Exes, exe) >= 0) Exe = exe;
            else if (!Game.ExeExists(Exe)) foreach (var e in Game.Exes) if (Game.ExeExists(e)) { Exe = e; break; }
            // UI language follows the game language (install.win). Portuguese = Swedish slot holding the pt-br add-on,
            // or (without the add-on) the game in English with the launcher in Portuguese.
            string gl = Game.GameLanguage;
            int idx;
            if (gl == "swedish") idx = Game.Pack.Active ? 0 : 6;
            else if (gl == "english")
                idx = ui == "en" ? 1 : (!Game.Pack.Available && (ui == "pt" || System.Globalization.CultureInfo.CurrentUICulture.TwoLetterISOLanguageName == "pt")) ? 0 : 1;
            else { idx = Array.IndexOf(L.GameLang, gl); if (idx < 0) idx = 1; }
            L.Lang = idx;
            loading = false;
        }
        void SaveIni()
        {
            try
            {
                Directory.CreateDirectory(Path.GetDirectoryName(iniPath));
                File.WriteAllText(iniPath, "Exe=" + Exe + "\r\nUiLang=" + L.Codes[L.Lang] + "\r\n");
            }
            catch { }
        }

        // ------------------------------------------------ pages
        void BuildPage()
        {
            list.SuspendLayout();
            foreach (Control c in list.Controls) c.Dispose();
            list.Controls.Clear();
            int y = Th.P(6), w = list.ClientSize.Width - SystemInformation.VerticalScrollBarWidth - Th.P(4);
            Control first = null;
            preview.HasImages = true;
            if (section == "version")
            {
                foreach (var id in Game.Exes)
                {
                    var c = new ExeCard(this, id) { Location = new Point(0, y), Width = w };
                    list.Controls.Add(c); y += c.Height + Th.P(2);
                    if (id == Exe) first = c;
                }
                var n = new NoteRow("ver_hint", w) { Location = new Point(0, y + Th.P(6)) };
                list.Controls.Add(n);
                ShowExe(Exe);
            }
            else
            {
                int na = 0;
                string lastGroup = null;
                foreach (var o in opts)
                {
                    if (o.Section != section) continue;
                    if (!o.Applies(Exe)) { na++; continue; }
                    if (!o.Visible(Exe)) continue;   // hidden by another option's value (not counted as n/a)
                    if (o.Group != null && o.Group != lastGroup)
                    {
                        lastGroup = o.Group;
                        var hr = new HeaderRow(L.T(o.Group), w) { Location = new Point(0, y) };
                        list.Controls.Add(hr); y += hr.Height;
                    }
                    var r = new OptionRow(this, o) { Location = new Point(0, y), Width = w };
                    list.Controls.Add(r); y += r.Height;
                    if (first == null) first = r;
                }
                var notes = Options.SectionNotes(section, Exe);
                if (first == null) notes.Insert(0, "na_all");
                y += Th.P(10);
                foreach (var k in notes)
                {
                    var nr = new NoteRow(k, w) { Location = new Point(0, y) };
                    list.Controls.Add(nr); y += nr.Height + Th.P(4);
                }
                if (na > 0 && first != null)
                {
                    var nr = new FormattedNote(L.F("na_some", na), w) { Location = new Point(0, y) };
                    list.Controls.Add(nr);
                }
                if (first is OptionRow) ShowOption((OptionRow)first);
                else ShowSectionInfo(notes);
            }
            list.ResumeLayout();
            if (first != null) first.Focus();
            Invalidate();
        }

        void ShowSectionInfo(List<string> notes)
        {
            var img = Shots.Find(new[] { "section_" + section + "_" + Exe, "section_" + section });
            preview.HasImages = img != null;
            preview.Shot = img;
            preview.Title = L.T("sec_" + section);
            preview.Value = L.T("exe_" + Exe) + " (" + Game.ExeFile(Exe) + ")";
            preview.Desc = "";
            preview.Warnings.Clear(); preview.Notes.Clear();
            preview.Invalidate();
        }

        public void ShowOption(OptionRow row)
        {
            var o = row.Opt;
            string v = o.Get(Exe);
            var imgs = o.Images != null ? o.Images(Exe, v) : null;
            preview.HasImages = imgs != null && imgs.Length > 0;
            preview.Shot = preview.HasImages ? Shots.Find(imgs) : null;
            preview.Title = L.T(o.Label);
            preview.Value = row.ValueLabel();
            preview.Desc = L.T(o.Desc);
            preview.Warnings.Clear(); preview.Notes.Clear();
            if (o.Warnings != null) foreach (var k in o.Warnings(Exe, v)) preview.Warnings.Add(L.T(k));
            if (o.Notes != null) foreach (var k in o.Notes(Exe, v)) preview.Notes.Add(L.T(k));
            preview.Invalidate();
        }

        public void ShowExe(string id)
        {
            if (section != "version") return;
            preview.HasImages = true;
            preview.Shot = Shots.Find(new[] { "exe_" + id + "_big", "exe_" + id });
            preview.Title = L.T("exe_" + id);
            preview.Value = Game.ExeFile(id);
            preview.Desc = L.T("exe_" + id + "_d");
            preview.Warnings.Clear(); preview.Notes.Clear();
            if (!Game.ExeExists(id)) preview.Warnings.Add(Game.ExeFile(id) + ": " + L.T("missing"));
            var files = new List<string>();
            foreach (var f in Game.FilesOf(id)) files.Add(Path.GetFileName(f));
            preview.Notes.Add(L.F("files", string.Join(", ", files.ToArray())));
            preview.Invalidate();
        }

        void ShowLanguage()
        {
            int i = langBox.SelectedIndex < 0 ? L.Lang : langBox.SelectedIndex;
            preview.HasImages = true;
            preview.Shot = Shots.Find(i == 0 && Game.Pack.Available ? new[] { "lang_ptbr", "lang_english" } : new[] { "lang_" + L.GameLang[i] });
            preview.Title = L.T("o_lang");
            preview.Value = L.Names[i];
            preview.Desc = L.T("d_lang");
            preview.Warnings.Clear(); preview.Notes.Clear();
            if (i == 0) preview.Notes.Add(L.T(Game.Pack.Available ? "n_lang_ptbr" : "n_lang_pt"));
            if (i == 6 && Game.Pack.Available) preview.Notes.Add(L.T("n_lang_sv_pack"));
            preview.Invalidate();
        }

        public void SelectExe(string id)
        {
            Exe = id;
            foreach (Control c in list.Controls) c.Invalidate();
            ShowExe(id);
            Invalidate();
        }

        public void Changed(Control source)
        {
            status = L.T("st_unsaved"); statusWarn = true;
            var row = source as OptionRow;
            if (row != null && row.Opt.Relayout)
            {
                // e.g. display mode: window size / full screen resolution rows appear or disappear
                var opt = row.Opt;
                BeginInvoke((Action)(() =>
                {
                    BuildPage();
                    foreach (Control c in list.Controls)
                    {
                        var r = c as OptionRow;
                        if (r != null && r.Opt == opt) { r.Focus(); ShowOption(r); break; }
                    }
                }));
                return;
            }
            // values shown by other rows may depend on this one (e.g. aspect vs. window size)
            foreach (Control c in list.Controls) if (c != source) c.Invalidate();
            Invalidate(new Rectangle(Th.P(LeftW), Th.P(H - 80), Th.P(W - LeftW), Th.P(80)));
        }

        int packChange; // 0 none, 1 apply the pt-br add-on on save, 2 restore the original Swedish files

        void SetLanguage(int i)
        {
            L.Lang = i;
            Game.GameLanguage = (i == 0 && Game.Pack.Available) ? "swedish" : L.GameLang[i];
            packChange = (i == 0 && Game.Pack.Available) ? 1 : (i == 6 ? 2 : 0);
            status = L.T("st_unsaved"); statusWarn = true;
            ApplyTexts();
            BuildPage();
            ShowLanguage();
            Invalidate(true);
        }

        void RestoreDefaults()
        {
            foreach (var o in opts)
                if (o.Applies(Exe)) { string d = o.Default(Exe); if (d != null) o.Set(Exe, d); }
            BuildPage();   // defaults may show/hide rows (display mode)
            status = L.T("st_defaults"); statusWarn = true;
            Invalidate();
        }

        bool Save()
        {
            try
            {
                // pt-br add-on: put the Portuguese files in the Swedish slot, or the original Swedish back
                if (packChange == 1) Game.Pack.Apply();
                else if (packChange == 2) Game.Pack.Restore();
                packChange = 0;
                Game.SaveAll();
                SaveIni();
                status = L.T("st_saved"); statusWarn = false;
                Invalidate();
                return true;
            }
            catch (Exception ex)
            {
                status = L.F("st_error", ex.Message); statusWarn = true;
                Invalidate();
                return false;
            }
        }

        void EditFiles()
        {
            if (Game.AnyDirty()) Save();
            foreach (var f in Game.FilesOf(Exe))
                if (File.Exists(f)) try { Process.Start("notepad.exe", "\"" + f + "\""); } catch { }
        }

        public void Play()
        {
            if (!Game.ExeExists(Exe)) { status = L.F("st_error", Game.ExeFile(Exe) + " — " + L.T("missing")); statusWarn = true; Invalidate(); return; }
            if (!Save()) return;
            string exe = Game.ExeFile(Exe);
            try
            {
                var psi = new ProcessStartInfo(Game.P(exe)) { WorkingDirectory = Game.Dir, UseShellExecute = false };
                if (Exe == "glidegl")
                    Process.Start(psi);
                else
                {
                    // the original executables are unstable on several cores: they must run on the first one from the
                    // start. A new process inherits the affinity of its parent, so the launcher pins itself for the
                    // moment of the start (same effect as "start /affinity 1", without a hidden cmd.exe).
                    var self = Process.GetCurrentProcess();
                    IntPtr old = self.ProcessorAffinity;
                    self.ProcessorAffinity = (IntPtr)1;
                    try { Process.Start(psi); }
                    finally { self.ProcessorAffinity = old; }
                }
                status = L.F("st_launch", exe); statusWarn = false;
                Invalidate(); Update();
                var t = new Timer { Interval = 1200 };
                t.Tick += (s, e) => { t.Stop(); Close(); };
                t.Start();
            }
            catch (Exception ex) { status = L.F("st_error", ex.Message); statusWarn = true; Invalidate(); }
        }

        protected override void OnFormClosing(FormClosingEventArgs e)
        {
            if (discard) { base.OnFormClosing(e); return; }
            if (Game.AnyDirty())
            {
                var r = MessageBox.Show(this, L.T("ask_save"), Text, MessageBoxButtons.YesNoCancel, MessageBoxIcon.Question);
                if (r == DialogResult.Cancel) { e.Cancel = true; return; }
                if (r == DialogResult.Yes) Save();
            }
            SaveIni();
            base.OnFormClosing(e);
        }

        // ------------------------------------------------ painting: frame, left menu (game style)
        protected override void OnPaint(PaintEventArgs e)
        {
            var g = e.Graphics; Th.Hq(g);
            int cw = ClientSize.Width, ch = ClientSize.Height, lw = Th.P(LeftW);

            // background: dark with a red glow (the game's globe screen)
            using (var path = new GraphicsPath())
            {
                path.AddEllipse(cw * 0.35f, -ch * 0.4f, cw * 0.9f, ch * 1.3f);
                using (var b = new PathGradientBrush(path) { CenterColor = Color.FromArgb(60, 120, 10, 16), SurroundColors = new[] { Color.FromArgb(0, 0, 0, 0) } })
                    g.FillPath(b, path);
            }

            // left panel: orange gradient with the diagonal stripes at the right edge
            var lp = new RectangleF(0, 0, lw, ch);
            using (var b = new LinearGradientBrush(lp, Color.FromArgb(255, 205, 80), Color.FromArgb(178, 62, 12), 90f))
            {
                var blend = new ColorBlend { Positions = new[] { 0f, 0.45f, 1f }, Colors = new[] { Color.FromArgb(255, 214, 96), Color.FromArgb(240, 140, 30), Color.FromArgb(150, 46, 10) } };
                b.InterpolationColors = blend;
                g.FillRectangle(b, lp);
            }
            using (var pen = new Pen(Color.FromArgb(28, 120, 40, 0), Th.P(1)))
                for (int y = 0; y < ch; y += Th.P(3)) g.DrawLine(pen, 0, y, lw - Th.P(30), y);
            float sw = Th.P(30);
            var stripe = new RectangleF(lw - sw, 0, sw, ch);
            using (var b = new SolidBrush(Color.FromArgb(25, 12, 6))) g.FillRectangle(b, stripe);
            g.SetClip(stripe);
            using (var b = new SolidBrush(Th.Yellow))
                for (float y = -sw; y < ch + sw; y += Th.P(22))
                    g.FillPolygon(b, new[] { new PointF(stripe.X, y), new PointF(stripe.Right, y - sw * 0.9f), new PointF(stripe.Right, y - sw * 0.9f + Th.P(9)), new PointF(stripe.X, y + Th.P(9)) });
            g.ResetClip();
            using (var pen = new Pen(Color.FromArgb(25, 12, 6), Th.P(3))) g.DrawLine(pen, lw - sw, 0, lw - sw, ch);

            DrawLogo(g, lw - sw);
            DrawMenu(g, lw - sw);

            // header on the right: section title and current version
            int x0 = Th.P(LeftW + 26);
            using (var f = Th.Display(34))
                Th.Shadow(g, L.T("sec_" + section).ToLowerInvariant(), f, Color.White, new RectangleF(x0, Th.P(18), Th.P(600), Th.P(60)), StringFormat.GenericDefault);
            using (var b = new LinearGradientBrush(new RectangleF(x0, 0, Th.P(420), 1), Th.Yellow, Color.FromArgb(0, Th.Deep), 0f))
            using (var path = Th.Slant(new RectangleF(x0, Th.P(80), Th.P(420), Th.P(5)), Th.P(5)))
                g.FillPath(b, path);
            using (var f = Th.Body(10.5f)) using (var b = new SolidBrush(Th.Cream))
                g.DrawString(L.F("configuring", L.T("exe_" + Exe) + "  ·  " + Game.ExeFile(Exe)), f, b, x0, Th.P(94));

            // language label + window buttons
            using (var f = Th.Display(12)) using (var sf = new StringFormat { Alignment = StringAlignment.Far, LineAlignment = StringAlignment.Center })
                Th.Shadow(g, L.T("language").ToLowerInvariant(), f, Th.Cream, new RectangleF(langBox.Left - Th.P(170), langBox.Top, Th.P(160), langBox.Height), sf);
            minRect = new RectangleF(cw - Th.P(84), Th.P(14), Th.P(34), Th.P(30));
            closeRect = new RectangleF(cw - Th.P(46), Th.P(14), Th.P(34), Th.P(30));
            using (var pen = new Pen(Th.Cream, Th.P(2)))
            {
                g.DrawLine(pen, minRect.X + Th.P(10), minRect.Bottom - Th.P(10), minRect.Right - Th.P(10), minRect.Bottom - Th.P(10));
                g.DrawLine(pen, closeRect.X + Th.P(10), closeRect.Y + Th.P(8), closeRect.Right - Th.P(10), closeRect.Bottom - Th.P(8));
                g.DrawLine(pen, closeRect.Right - Th.P(10), closeRect.Y + Th.P(8), closeRect.X + Th.P(10), closeRect.Bottom - Th.P(8));
            }

            // status line
            if (!string.IsNullOrEmpty(status))
                using (var f = Th.Body(9.5f)) using (var b = new SolidBrush(statusWarn ? Th.Warn : Color.FromArgb(140, 220, 120)))
                    g.DrawString(status, f, b, new RectangleF(x0, Th.P(H - 26), cw - x0 - Th.P(20), Th.P(22)));
        }

        Image logo; bool logoTried;
        void DrawLogo(Graphics g, float w)
        {
            // official logo (made by logo.ps1 from a file the user supplies), else a text logo
            if (logo == null && !logoTried)
            {
                logoTried = true;
                try { string p = Path.Combine(Game.Dir, "launcher", "logo.png"); if (File.Exists(p)) using (var im = Image.FromFile(p)) logo = new Bitmap(im); } catch { }
            }
            if (logo != null)
            {
                float lw = w - Th.P(28), lh = lw * logo.Height / logo.Width;
                var r = new RectangleF(Th.P(14), Th.P(22), lw, lh);
                var old = g.InterpolationMode; g.InterpolationMode = InterpolationMode.HighQualityBicubic;
                using (var ia = new System.Drawing.Imaging.ImageAttributes())
                {
                    // soft drop shadow so the silver reads on the orange panel
                    var cm = new System.Drawing.Imaging.ColorMatrix { Matrix00 = 0, Matrix11 = 0, Matrix22 = 0, Matrix33 = 0.45f };
                    ia.SetColorMatrix(cm);
                    var sr = new RectangleF(r.X + Th.P(3), r.Y + Th.P(3), r.Width, r.Height);
                    g.DrawImage(logo, Rectangle.Round(sr), 0, 0, logo.Width, logo.Height, GraphicsUnit.Pixel, ia);
                }
                g.DrawImage(logo, r);
                g.InterpolationMode = old;
                using (var f = Th.Display(14))
                    using (var lb = new SolidBrush(Color.FromArgb(70, 20, 0))) g.DrawString(L.T("launcher").ToLowerInvariant(), f, lb, new RectangleF(r.X + Th.P(4), r.Bottom + Th.P(6), w, Th.P(26)));
                return;
            }
            // "NEED FOR SPEED" over a big "II SE", italic and outlined like the box art lettering
            float x = Th.P(18), y = Th.P(18);
            using (var f = Th.Display(23))
                Outline(g, "NEED FOR SPEED", f, x, y, Color.White, Color.FromArgb(30, 10, 0), Th.P(4));
            using (var f = Th.Display(50))
                Outline(g, "II SE", f, x + Th.P(36), y + Th.P(22), Th.Yellow, Th.Red, Th.P(5));
            using (var f = Th.Display(14))
                using (var lb = new SolidBrush(Color.FromArgb(70, 20, 0))) g.DrawString(L.T("launcher").ToLowerInvariant(), f, lb, new RectangleF(x + Th.P(4), y + Th.P(96), w, Th.P(26)));
        }

        static void Outline(Graphics g, string s, Font f, float x, float y, Color fill, Color edge, float width)
        {
            using (var path = new GraphicsPath())
            {
                path.AddString(s, f.FontFamily, (int)f.Style, g.DpiY * f.SizeInPoints / 72f, new PointF(x, y), StringFormat.GenericDefault);
                using (var sh = new Pen(Color.FromArgb(120, 0, 0, 0), width + Th.P(3)) { LineJoin = LineJoin.Round })
                {
                    var m = new Matrix(); m.Translate(Th.P(3), Th.P(3));
                    using (var p2 = (GraphicsPath)path.Clone()) { p2.Transform(m); g.DrawPath(sh, p2); }
                }
                using (var pen = new Pen(edge, width) { LineJoin = LineJoin.Round }) g.DrawPath(pen, path);
                using (var b = new LinearGradientBrush(path.GetBounds(), Color.White, fill, 90f)) g.FillPath(b, path);
            }
        }

        void DrawMenu(Graphics g, float w)
        {
            menuRects.Clear();
            float y = Th.P(168), x = Th.P(30);
            var sf = new StringFormat { LineAlignment = StringAlignment.Center };
            foreach (var s in sections)
            {
                bool sel = s == section, hov = s == menuHover;
                float hgt = Th.P(sel ? 46 : 38);
                var r = new RectangleF(x - Th.P(14), y, w - x + Th.P(6), hgt);
                menuRects[s] = r;
                if (sel)
                    using (var path = Th.Slant(new RectangleF(r.X, r.Y + Th.P(4), r.Width, r.Height - Th.P(8)), Th.P(10)))
                    using (var b = new SolidBrush(Color.FromArgb(110, 60, 10, 0))) g.FillPath(b, path);
                using (var f = Th.Display(sel ? 25 : 18.5f))
                    Th.Shadow(g, L.T("sec_" + s).ToLowerInvariant(), f, sel ? Color.White : hov ? Color.FromArgb(255, 255, 230) : Th.Cream,
                              new RectangleF(x + (hov && !sel ? Th.P(4) : 0), r.Y, r.Width, r.Height), sf);
                if (sel)
                    using (var b = new SolidBrush(Th.Yellow))
                    {
                        float cy = r.Y + r.Height / 2;
                        g.FillPolygon(b, new[] { new PointF(Th.P(6), cy - Th.P(8)), new PointF(Th.P(18), cy), new PointF(Th.P(6), cy + Th.P(8)) });
                    }
                y += hgt;
            }
            // big "RACE" like the game's main menu, then "exit"
            y = ClientSize.Height - Th.P(150);
            playRect = new RectangleF(x - Th.P(14), y, w - x, Th.P(70));
            using (var f = Th.Display(menuHover == "play" ? 46 : 42))
                Outline(g, L.T("play"), f, x, y + Th.P(4), menuHover == "play" ? Color.White : Th.Yellow, Color.FromArgb(90, 20, 0), Th.P(4));
            exitRect = new RectangleF(x - Th.P(14), y + Th.P(76), w - x, Th.P(36));
            using (var f = Th.Display(18))
                Th.Shadow(g, L.T("exit").ToLowerInvariant(), f, menuHover == "exit" ? Color.White : Th.Cream, exitRect, sf);
        }

        // ------------------------------------------------ mouse on the painted parts
        [DllImport("user32.dll")] static extern bool ReleaseCapture();
        [DllImport("user32.dll")] static extern IntPtr SendMessage(IntPtr h, int msg, IntPtr w, IntPtr l);

        string HitMenu(Point p)
        {
            foreach (var kv in menuRects) if (kv.Value.Contains(p)) return kv.Key;
            if (playRect.Contains(p)) return "play";
            if (exitRect.Contains(p)) return "exit";
            return null;
        }
        protected override void OnMouseMove(MouseEventArgs e)
        {
            string h = HitMenu(e.Location);
            Cursor = h != null || closeRect.Contains(e.Location) || minRect.Contains(e.Location) ? Cursors.Hand : Cursors.Default;
            if (h != menuHover) { menuHover = h; Invalidate(new Rectangle(0, 0, Th.P(LeftW), ClientSize.Height)); }
            base.OnMouseMove(e);
        }
        protected override void OnMouseLeave(EventArgs e) { if (menuHover != null) { menuHover = null; Invalidate(); } base.OnMouseLeave(e); }
        protected override void OnMouseDown(MouseEventArgs e)
        {
            if (e.Button != MouseButtons.Left) return;
            if (closeRect.Contains(e.Location)) { Close(); return; }
            if (minRect.Contains(e.Location)) { WindowState = FormWindowState.Minimized; return; }
            string h = HitMenu(e.Location);
            if (h == "play") { Play(); return; }
            if (h == "exit") { Close(); return; }
            if (h != null) { if (h != section) { section = h; BuildPage(); } return; }
            ReleaseCapture();
            SendMessage(Handle, 0xA1, (IntPtr)2, IntPtr.Zero);   // drag the borderless window
        }
        protected override void OnKeyDown(KeyEventArgs e)
        {
            if (e.KeyCode == Keys.Escape) { Close(); return; }
            if (e.KeyCode == Keys.PageDown || e.KeyCode == Keys.PageUp)
            {
                int i = Array.IndexOf(sections, section) + (e.KeyCode == Keys.PageDown ? 1 : -1);
                if (i >= 0 && i < sections.Length) { section = sections[i]; BuildPage(); }
                e.Handled = true;
            }
            if (e.Control && e.KeyCode == Keys.S) { Save(); e.Handled = true; }
            if (e.KeyCode == Keys.F5) { Play(); e.Handled = true; }
            base.OnKeyDown(e);
        }
    }

    class FormattedNote : Control
    {
        readonly string text;
        public FormattedNote(string text, int width)
        {
            this.text = text; DoubleBuffered = true; Width = width;
            using (var g = CreateGraphics()) using (var f = Th.Body(9f))
                Height = (int)g.MeasureString(text, f, width - Th.P(30)).Height + Th.P(12);
        }
        protected override void OnPaint(PaintEventArgs e)
        {
            var g = e.Graphics; Th.Hq(g);
            g.Clear(Th.Panel);
            using (var f = Th.Body(9f)) using (var b = new SolidBrush(Th.Gray))
                g.DrawString(text, f, b, new RectangleF(Th.P(16), Th.P(4), Width - Th.P(30), Height));
        }
    }
}
