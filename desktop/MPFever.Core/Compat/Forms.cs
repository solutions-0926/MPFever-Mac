// The part of Windows Forms the launcher uses, for Linux and macOS: a tree of controls with their properties, events and layout,
// and no drawing of its own. The launcher's sources (launcher/*.cs) are compiled unchanged against it, so that hosting, joining,
// resynchronising, mods, updates and the dedicated server are the very code of the Windows launcher. What shows the tree is a
// backend (FormsBackend): Avalonia windows (desktop/MPFever.App), or none at all (HeadlessBackend: --server without a screen, tests).
using System;
using System.Collections;
using System.Collections.Generic;
using System.ComponentModel;
using System.Drawing;
using System.Linq;

namespace System.Windows.Forms
{
    public enum DockStyle { None, Top, Bottom, Left, Right, Fill }
    public enum FlowDirection { LeftToRight, TopDown, RightToLeft, BottomUp }
    public enum BorderStyle { None, FixedSingle, Fixed3D }
    public enum FlatStyle { Flat, Popup, Standard, System }
    public enum MouseButtons { None, Left, Right, Middle }
    public enum HorizontalAlignment { Left, Right, Center }
    public enum SizeType { AutoSize, Absolute, Percent }
    public enum ProgressBarStyle { Blocks, Continuous, Marquee }
    public enum RichTextBoxScrollBars { None, Vertical, Both }
    public enum FormBorderStyle { None, FixedDialog, Sizable, FixedSingle }
    public enum FormStartPosition { Manual, CenterScreen, CenterParent }
    public enum FormWindowState { Normal, Minimized, Maximized }
    public enum AutoSizeMode { GrowAndShrink, GrowOnly }
    public enum DialogResult { None, OK, Cancel, Abort, Retry, Ignore, Yes, No }
    public enum MessageBoxButtons { OK, OKCancel, AbortRetryIgnore, YesNoCancel, YesNo, RetryCancel }
    public enum MessageBoxIcon { None, Error, Question, Warning, Information }
    public enum MessageBoxDefaultButton { Button1, Button2, Button3 }
    public enum CloseReason { None, UserClosing, WindowsShutDown, ApplicationExitCall }
    public enum PictureBoxSizeMode { Normal, Zoom }
    public enum DrawMode { Normal, OwnerDrawFixed }
    [Flags] public enum DrawItemState { None = 0, Selected = 1 }
    public enum ToolStripDropDownDirection { Default, BelowLeft, BelowRight }
    public enum Keys { None = 0, Enter = 13, Escape = 27, Up = 38, Down = 40 }
    [Flags] public enum ControlStyles { UserPaint = 2, ResizeRedraw = 16, Selectable = 512, AllPaintingInWmPaint = 8192, OptimizedDoubleBuffer = 131072 }
    [Flags]
    public enum TextFormatFlags
    {
        Default = 0, Left = 0, HorizontalCenter = 1, Right = 2, VerticalCenter = 4, WordBreak = 16, SingleLine = 32,
        NoPrefix = 2048, EndEllipsis = 32768, NoPadding = 268435456
    }

    public struct Padding
    {
        public int Left, Top, Right, Bottom;
        public static readonly Padding Empty = new Padding(0);
        public Padding(int all) { Left = Top = Right = Bottom = all; }
        public Padding(int l, int t, int r, int b) { Left = l; Top = t; Right = r; Bottom = b; }
        public int Horizontal => Left + Right;
        public int Vertical => Top + Bottom;
    }

    public interface IWin32Window { IntPtr Handle { get; } }

    public sealed class Cursor { }
    public static class Cursors { public static readonly Cursor Default = new Cursor(), Hand = new Cursor(), IBeam = new Cursor(); }

    public class PaintEventArgs : EventArgs
    {
        public Graphics Graphics { get; }
        public PaintEventArgs(Graphics g) { Graphics = g; }
    }
    public class MouseEventArgs : EventArgs
    {
        public MouseButtons Button { get; }
        public MouseEventArgs(MouseButtons b) { Button = b; }
    }
    public class LayoutEventArgs : EventArgs { }
    public class KeyEventArgs : EventArgs
    {
        public Keys KeyCode { get; }
        public bool Handled { get; set; }
        public bool SuppressKeyPress { get; set; }
        public KeyEventArgs(Keys k) { KeyCode = k; }
    }
    public class DrawItemEventArgs : EventArgs
    {
        public Graphics Graphics { get; }
        public Rectangle Bounds { get; }
        public int Index { get; }
        public DrawItemState State { get; }
        public DrawItemEventArgs(Graphics g, Rectangle r, int i, DrawItemState s) { Graphics = g; Bounds = r; Index = i; State = s; }
    }
    public class FormClosingEventArgs : CancelEventArgs { public CloseReason CloseReason { get; set; } = CloseReason.UserClosing; }
    public class FormClosedEventArgs : EventArgs { public CloseReason CloseReason { get; set; } = CloseReason.UserClosing; }
    public delegate void PaintEventHandler(object sender, PaintEventArgs e);
    public delegate void MouseEventHandler(object sender, MouseEventArgs e);
    public delegate void KeyEventHandler(object sender, KeyEventArgs e);
    public delegate void DrawItemEventHandler(object sender, DrawItemEventArgs e);
    public delegate void LayoutEventHandler(object sender, LayoutEventArgs e);
    public delegate void FormClosingEventHandler(object sender, FormClosingEventArgs e);
    public delegate void FormClosedEventHandler(object sender, FormClosedEventArgs e);

    /// <summary>What shows the windows and runs the interface's thread.</summary>
    public abstract class FormsBackend
    {
        public static FormsBackend Current = new HeadlessBackend();
        public virtual bool HasWindows => true;
        public abstract void Run(Form main);
        public abstract DialogResult ShowDialog(Form f, IWin32Window owner);
        public abstract DialogResult Message(IWin32Window owner, string text, string caption, MessageBoxButtons buttons, MessageBoxIcon icon);
        public abstract string OpenFile(string title, string filter);
        public abstract void SetClipboard(string text);
        public abstract void ShowMenu(Control at, ContextMenuStrip menu);
        /// <summary>Runs an action on the interface's thread, later.</summary>
        public abstract void Post(Action a);
        public abstract bool OnUiThread { get; }
        public abstract IDisposable StartTimer(int ms, Action tick);
        public abstract void Changed(Control c);
        public abstract void Close(Form f);
        public abstract void Focus(Control c);
        public abstract void DrawTo(Form f, Bitmap b);
        public virtual void DoEvents() { }
        public virtual Rectangle Screen => new Rectangle(0, 0, 1280, 800);
        /// <summary>The size of a text (width 0: on one line). Without a window: an estimate, only used to place what nobody sees.</summary>
        public virtual Size Measure(string text, Font f, int wrapWidth)
        {
            float cw = f.Pixels * 0.55f; int lh = f.Height;
            int w = 0, lines = 0;
            foreach (var l in (text ?? "").Split('\n'))
            {
                int lw = (int)Math.Ceiling(l.Length * cw);
                if (wrapWidth > 0 && lw > wrapWidth) { lines += (lw + wrapWidth - 1) / wrapWidth; w = wrapWidth; }
                else { lines++; w = Math.Max(w, lw); }
            }
            return new Size(w, lines * lh);
        }
    }

    public class ControlCollection : IEnumerable
    {
        readonly Control owner;
        readonly List<Control> list = new List<Control>();
        internal ControlCollection(Control o) { owner = o; }
        public int Count => list.Count;
        public Control this[int i] => list[i];
        public virtual void Add(Control c)
        {
            if (c == null) return;
            c.Parent?.Controls.Remove(c);
            list.Add(c);
            c.SetParent(owner);
            owner.Relayout();
        }
        public void Add(Control c, int column, int row) { c.TableColumn = column; c.TableRow = row; Add(c); }
        public void AddRange(Control[] cs) { foreach (var c in cs) Add(c); }
        public void Remove(Control c) { if (list.Remove(c)) { c.SetParent(null); owner.Relayout(); } }
        public void Clear() { foreach (var c in list.ToArray()) { list.Remove(c); c.SetParent(null); } owner.Relayout(); }
        public bool Contains(Control c) => list.Contains(c);
        public int IndexOf(Control c) => list.IndexOf(c);
        public void SetChildIndex(Control c, int i) { if (list.Remove(c)) { list.Insert(Math.Max(0, Math.Min(i, list.Count)), c); owner.Relayout(); } }
        public IEnumerator GetEnumerator() => list.ToArray().GetEnumerator();
        internal List<Control> Raw => list;
    }

    public class Control : IWin32Window, IDisposable
    {
        static int handles;
        int x, y, w = 100, h = 23;
        string text = "";
        Font font;
        Color? fore, back;
        DockStyle dock;
        bool visible = true, enabled = true, autoSize;
        Padding padding, margin = new Padding(3);
        int suspended;
        IntPtr handle;
        internal int TableColumn, TableRow;
        /// <summary>What shows this control (the backend's own object).</summary>
        public object View;

        public ControlCollection Controls { get; }
        public Control Parent { get; private set; }
        public object Tag { get; set; }
        public string Name { get; set; } = "";
        public Cursor Cursor { get; set; } = Cursors.Default;
        public bool Focused { get; internal set; }
        public bool ShowFocusCues { get; set; } = true;
        public bool IsDisposed { get; private set; }
        public bool IsHandleCreated => handle != IntPtr.Zero;
        public IntPtr Handle { get { CreateHandle(); return handle; } }
        public Size MaximumSize { get; set; }
        public Size MinimumSize { get; set; }

        public event EventHandler Click, TextChanged, HandleCreated, GotFocus, LostFocus, MouseEnter, MouseLeave, VisibleChanged, EnabledChanged, SizeChanged, Resize;
        public event PaintEventHandler Paint;
        public event KeyEventHandler KeyDown;
        public event LayoutEventHandler Layout;

        public Control() { Controls = new ControlCollection(this); }

        internal void SetParent(Control p)
        {
            Parent = p;
            var f = FindForm();
            if (f != null && f.IsHandleCreated) CreateHandles();
            Touch();
        }

        public Form FindForm() { for (var c = this; c != null; c = c.Parent) if (c is Form f) return f; return null; }

        internal void CreateHandle()
        {
            if (handle != IntPtr.Zero || IsDisposed) return;
            handle = (IntPtr)System.Threading.Interlocked.Increment(ref handles);
            HandleCreated?.Invoke(this, EventArgs.Empty);
        }
        public void CreateHandles_() => CreateHandles();
        internal void CreateHandles()
        {
            CreateHandle();
            foreach (var c in Controls.Raw.ToArray()) c.CreateHandles();
        }

        // ---- appearance (a colour or a font not set is the parent's)
        public virtual string Text
        {
            get => text;
            set { value = value ?? ""; if (value == text) return; text = value; OnTextChanged(EventArgs.Empty); if (AutoSize) Parent?.Relayout(); Touch(); }
        }
        public Font Font { get => font ?? Parent?.Font ?? DefaultFont; set { font = value; if (AutoSize) Parent?.Relayout(); Touch(); } }
        static readonly Font DefaultFont = new Font("Segoe UI", 9f);
        public void ResetFont() { font = null; Touch(); }
        public Color ForeColor { get => fore ?? Parent?.ForeColor ?? Color.White; set { if (fore == value) return; fore = value; Touch(); } }
        public Color BackColor { get => back ?? Parent?.BackColor ?? Color.Transparent; set { if (back == value) return; back = value; Touch(); } }
        internal bool HasBack => back.HasValue && back.Value.A > 0;
        public virtual bool Enabled
        {
            get => enabled && (Parent == null || Parent.Enabled || Parent is Form);
            set { if (enabled == value) return; enabled = value; OnEnabledChanged(EventArgs.Empty); Touch(); }
        }
        /// <summary>As Windows Forms: false while a parent is hidden or the window is not shown (OwnVisible: what was asked).</summary>
        public bool Visible
        {
            get => visible && (Parent == null ? !(this is Form) || Shown_ : Parent.Visible);
            set { if (visible == value) return; visible = value; VisibleChanged?.Invoke(this, EventArgs.Empty); Parent?.Relayout(); Touch(); }
        }
        internal bool OwnVisible => visible;
        internal virtual bool Shown_ => false;

        // ---- place
        public DockStyle Dock { get => dock; set { if (dock == value) return; dock = value; Parent?.Relayout(); } }
        public Padding Padding { get => padding; set { padding = value; Relayout(); } }
        public Padding Margin { get => margin; set { margin = value; Parent?.Relayout(); } }
        public virtual bool AutoSize { get => autoSize; set { autoSize = value; Parent?.Relayout(); } }
        public Point Location { get => new Point(x, y); set => SetBounds(value.X, value.Y, w, h); }
        public Size Size { get => new Size(w, h); set => SetBounds(x, y, value.Width, value.Height); }
        public int Left { get => x; set => SetBounds(value, y, w, h); }
        public int Top { get => y; set => SetBounds(x, value, w, h); }
        public int Width { get => w; set => SetBounds(x, y, value, h); }
        public int Height { get => h; set => SetBounds(x, y, w, value); }
        public int Right => x + w;
        public int Bottom => y + h;
        public Rectangle Bounds => new Rectangle(x, y, w, h);
        public Rectangle ClientRectangle => new Rectangle(0, 0, w, h);
        public Size ClientSize { get => Size; set => Size = value; }
        public virtual Size PreferredSize => TextRenderer.MeasureText(Text == "" ? " " : Text, Font);

        public void SetBounds(int nx, int ny, int nw, int nh)
        {
            nw = Math.Max(0, nw); nh = Math.Max(0, nh);
            if (nx == x && ny == y && nw == w && nh == h) return;
            bool size = nw != w || nh != h;
            x = nx; y = ny; w = nw; h = nh;
            if (size) { SizeChanged?.Invoke(this, EventArgs.Empty); Resize?.Invoke(this, EventArgs.Empty); Relayout(); }
            if (Parent != null && !Parent.inLayout) Parent.Relayout();
            Touch();
        }

        public void SuspendLayout() { suspended++; }
        public void ResumeLayout() => ResumeLayout(true);
        public void ResumeLayout(bool perform) { if (suspended > 0) suspended--; if (perform) Relayout(); }
        public void PerformLayout() => Relayout();
        bool inLayout, again;
        internal void Relayout()
        {
            if (suspended > 0 || IsDisposed) return;
            if (inLayout) { again = true; return; }
            inLayout = true;
            try
            {
                // (a handler that changes a size asks for another pass; a few are enough, never a loop)
                for (int i = 0; i < 5; i++) { again = false; OnLayout(new LayoutEventArgs()); if (!again) break; }
            }
            finally { inLayout = false; }
            Touch();
        }

        protected virtual void OnLayout(LayoutEventArgs e)
        {
            Layout?.Invoke(this, e);
            LayoutChildren();
        }

        /// <summary>The preferred size of a child that sizes itself, its own size otherwise.</summary>
        internal static Size Want(Control c)
        {
            if (!c.AutoSize) return c.Size;
            var p = c.PreferredSize;
            if (c.MaximumSize.Width > 0 && p.Width > c.MaximumSize.Width) p = new Size(c.MaximumSize.Width, p.Height);
            return p;
        }

        internal virtual void LayoutChildren()
        {
            int l = padding.Left, t = padding.Top, r = w - padding.Right, b = h - padding.Bottom;
            // docked from the last added to the first, as Windows Forms; what is not docked keeps its place
            for (int i = Controls.Count - 1; i >= 0; i--)
            {
                var c = Controls[i];
                if (!c.visible) continue;
                var s = Want(c);
                switch (c.dock)
                {
                    case DockStyle.Top: c.SetBounds(l, t, Math.Max(0, r - l), s.Height); t += s.Height; break;
                    case DockStyle.Bottom: b -= s.Height; c.SetBounds(l, b, Math.Max(0, r - l), s.Height); break;
                    case DockStyle.Left: c.SetBounds(l, t, s.Width, Math.Max(0, b - t)); l += s.Width; break;
                    case DockStyle.Right: r -= s.Width; c.SetBounds(r, t, s.Width, Math.Max(0, b - t)); break;
                    case DockStyle.Fill: c.SetBounds(l, t, Math.Max(0, r - l), Math.Max(0, b - t)); break;
                    default: if (c.AutoSize) c.SetBounds(c.x, c.y, s.Width, s.Height); break;
                }
            }
        }

        // ---- drawing and input, called by the backend
        protected void SetStyle(ControlStyles s, bool on) { if ((s & ControlStyles.UserPaint) != 0 && on) UserPaint = true; }
        public bool UserPaint { get; private set; }
        public void Invalidate() => Touch();
        public void Refresh() => Touch();
        internal void Touch() { if (!IsDisposed) FormsBackend.Current.Changed(this); }
        protected virtual void OnPaintBackground(PaintEventArgs e)
        {
            if (HasBack) using (var br = new SolidBrush(BackColor)) e.Graphics.FillRectangle(br, ClientRectangle);
        }
        protected virtual void OnPaint(PaintEventArgs e) => Paint?.Invoke(this, e);
        public void RaisePaint(Graphics g) { var a = new PaintEventArgs(g); OnPaintBackground(a); OnPaint(a); }

        protected virtual void OnClick(EventArgs e) => Click?.Invoke(this, e);
        protected virtual void OnTextChanged(EventArgs e) => TextChanged?.Invoke(this, e);
        protected virtual void OnEnabledChanged(EventArgs e) => EnabledChanged?.Invoke(this, e);
        protected virtual void OnMouseEnter(EventArgs e) => MouseEnter?.Invoke(this, e);
        protected virtual void OnMouseLeave(EventArgs e) => MouseLeave?.Invoke(this, e);
        protected virtual void OnMouseDown(MouseEventArgs e) { }
        protected virtual void OnMouseUp(MouseEventArgs e) { }
        public virtual void PerformClick() { if (Enabled) OnClick(EventArgs.Empty); }
        public void RaiseMouse(string what, MouseButtons b = MouseButtons.None)
        {
            switch (what)
            {
                case "enter": OnMouseEnter(EventArgs.Empty); break;
                case "leave": OnMouseLeave(EventArgs.Empty); break;
                case "down": OnMouseDown(new MouseEventArgs(b)); break;
                case "up": OnMouseUp(new MouseEventArgs(b)); break;
            }
        }
        /// <summary>True when the key was taken.</summary>
        public bool RaiseKey(Keys k) { var a = new KeyEventArgs(k); KeyDown?.Invoke(this, a); return a.Handled || a.SuppressKeyPress; }
        public void RaiseFocus(bool on)
        {
            if (Focused == on) return;
            Focused = on;
            (on ? GotFocus : LostFocus)?.Invoke(this, EventArgs.Empty);
            Touch();
        }
        public bool Focus() { FormsBackend.Current.Focus(this); return true; }

        // ---- the interface's thread
        public bool InvokeRequired => !FormsBackend.Current.OnUiThread;
        public IAsyncResult BeginInvoke(Delegate d, params object[] args)
        {
            if (!(FindForm()?.IsHandleCreated ?? IsHandleCreated)) throw new InvalidOperationException("no window handle yet");
            FormsBackend.Current.Post(() => { if (d is Action a) a(); else d.DynamicInvoke(args); });
            return null;
        }
        public IAsyncResult BeginInvoke(Action a) => BeginInvoke((Delegate)a);
        public object Invoke(Delegate d, params object[] args)
        {
            if (!InvokeRequired) return d.DynamicInvoke(args);
            object res = null; Exception err = null;
            using (var done = new System.Threading.ManualResetEventSlim())
            {
                FormsBackend.Current.Post(() => { try { res = d.DynamicInvoke(args); } catch (Exception e) { err = e; } finally { done.Set(); } });
                done.Wait();
            }
            if (err != null) throw err;
            return res;
        }

        protected virtual void Dispose(bool disposing) { }
        public void Dispose()
        {
            if (IsDisposed) return;
            foreach (var c in Controls.Raw.ToArray()) c.Dispose();
            Dispose(true);
            IsDisposed = true;
        }
    }

    // ---------------------------------------------------------------- the controls

    public class Panel : Control
    {
        public bool AutoScroll { get; set; }
        public Panel() { Size = new Size(200, 100); }
    }

    public class FlowLayoutPanel : Panel
    {
        FlowDirection dir;
        bool wrap = true;
        public FlowDirection FlowDirection { get => dir; set { dir = value; Relayout(); } }
        public bool WrapContents { get => wrap; set { wrap = value; Relayout(); } }
        /// <summary>The height (or width) its content takes: more than the panel's own, it scrolls.</summary>
        public Size Content { get; private set; }

        public override Size PreferredSize { get { Place(false); return Content; } }
        internal override void LayoutChildren() => Place(true);

        void Place(bool set)
        {
            bool down = dir == FlowDirection.TopDown || dir == FlowDirection.BottomUp, back = dir == FlowDirection.RightToLeft;
            int availW = Width - Padding.Horizontal;
            int pos = 0, line = 0, lineSize = 0, longest = 0;
            foreach (var c in Controls.Raw)
            {
                if (!c.OwnVisible) continue;
                var s = Want(c);
                int fw = s.Width + c.Margin.Horizontal, fh = s.Height + c.Margin.Vertical;
                if (!down && wrap && !AutoSize && pos > 0 && pos + fw > availW) { line += lineSize; lineSize = 0; pos = 0; }
                if (set)
                {
                    if (down) c.SetBounds(Padding.Left + c.Margin.Left, Padding.Top + pos + c.Margin.Top, s.Width, s.Height);
                    else if (back) c.SetBounds(Width - Padding.Right - pos - c.Margin.Right - s.Width, Padding.Top + line + c.Margin.Top, s.Width, s.Height);
                    else c.SetBounds(Padding.Left + pos + c.Margin.Left, Padding.Top + line + c.Margin.Top, s.Width, s.Height);
                }
                pos += down ? fh : fw;
                lineSize = Math.Max(lineSize, down ? fw : fh);
                longest = Math.Max(longest, pos);
            }
            Content = down ? new Size(lineSize + Padding.Horizontal, longest + Padding.Vertical) : new Size(longest + Padding.Horizontal, line + lineSize + Padding.Vertical);
        }
    }

    public class ColumnStyle { public SizeType SizeType; public float Width; public ColumnStyle(SizeType t, float w) { SizeType = t; Width = w; } }

    /// <summary>One row of columns (all the launcher uses).</summary>
    public class TableLayoutPanel : Panel
    {
        public int ColumnCount { get; set; }
        public int RowCount { get; set; }
        public List<ColumnStyle> ColumnStyles { get; } = new List<ColumnStyle>();
        internal override void LayoutChildren()
        {
            int avail = Width - Padding.Horizontal;
            float fixedW = ColumnStyles.Where(c => c.SizeType == SizeType.Absolute).Sum(c => c.Width), pct = ColumnStyles.Where(c => c.SizeType == SizeType.Percent).Sum(c => c.Width);
            var left = new int[ColumnStyles.Count + 1];
            float at = Padding.Left;
            for (int i = 0; i < ColumnStyles.Count; i++)
            {
                left[i] = (int)Math.Round(at);
                at += ColumnStyles[i].SizeType == SizeType.Absolute ? ColumnStyles[i].Width : pct > 0 ? Math.Max(0, avail - fixedW) * ColumnStyles[i].Width / pct : 0;
            }
            left[ColumnStyles.Count] = (int)Math.Round(at);
            foreach (var c in Controls.Raw)
                if (c.TableColumn < ColumnStyles.Count)
                    c.SetBounds(left[c.TableColumn] + c.Margin.Left, Padding.Top + c.Margin.Top, left[c.TableColumn + 1] - left[c.TableColumn] - c.Margin.Horizontal, Height - Padding.Vertical - c.Margin.Vertical);
        }
    }

    public class Label : Control
    {
        public ContentAlignment TextAlign { get; set; } = ContentAlignment.TopLeft;
        public bool AutoEllipsis { get; set; }
        public override Size PreferredSize
        {
            get
            {
                var s = TextRenderer.MeasureText(Text, Font, new Size(Math.Max(0, MaximumSize.Width - Padding.Horizontal), 0), TextFormatFlags.WordBreak);
                return new Size(s.Width + Padding.Horizontal, s.Height + Padding.Vertical);
            }
        }
        protected override void OnPaint(PaintEventArgs e)
        {
            var a = TextAlign;
            var f = TextFormatFlags.NoPadding;
            if ((a & (ContentAlignment.TopCenter | ContentAlignment.MiddleCenter | ContentAlignment.BottomCenter)) != 0) f |= TextFormatFlags.HorizontalCenter;
            if ((a & (ContentAlignment.TopRight | ContentAlignment.MiddleRight | ContentAlignment.BottomRight)) != 0) f |= TextFormatFlags.Right;
            if ((a & (ContentAlignment.MiddleLeft | ContentAlignment.MiddleCenter | ContentAlignment.MiddleRight)) != 0) f |= TextFormatFlags.VerticalCenter;
            f |= AutoEllipsis ? TextFormatFlags.SingleLine | TextFormatFlags.EndEllipsis : TextFormatFlags.WordBreak;
            var r = new Rectangle(Padding.Left, Padding.Top, Math.Max(0, Width - Padding.Horizontal), Math.Max(0, Height - Padding.Vertical));
            if ((a & (ContentAlignment.BottomLeft | ContentAlignment.BottomCenter | ContentAlignment.BottomRight)) != 0)
            {
                int th = TextRenderer.MeasureText(Text, Font, new Size(r.Width, 0), TextFormatFlags.WordBreak).Height;
                if (th < r.Height) r = new Rectangle(r.X, r.Bottom - th, r.Width, th);
            }
            e.Graphics.DrawText(Text, Font, r, ForeColor, f);
            base.OnPaint(e);
        }
    }

    public class FlatButtonAppearance { public int BorderSize { get; set; } }

    public class Button : Control
    {
        public FlatStyle FlatStyle { get; set; }
        public FlatButtonAppearance FlatAppearance { get; } = new FlatButtonAppearance();
        public bool UseVisualStyleBackColor { get; set; }
        public DialogResult DialogResult { get; set; }
        public override Size PreferredSize { get { var s = base.PreferredSize; return new Size(s.Width + 28, s.Height + 14); } }
        protected override void OnClick(EventArgs e)
        {
            base.OnClick(e);
            if (DialogResult != DialogResult.None && FindForm() is Form f) f.DialogResult = DialogResult;
        }
    }

    public class CheckBox : Control
    {
        bool on;
        public event EventHandler CheckedChanged;
        public bool Checked { get => on; set { if (on == value) return; on = value; OnChecked(); CheckedChanged?.Invoke(this, EventArgs.Empty); Touch(); } }
        internal virtual void OnChecked() { }
        public override Size PreferredSize { get { var s = base.PreferredSize; return new Size(s.Width + 32, s.Height + 6); } }
        protected override void OnClick(EventArgs e) { Checked = !Checked; base.OnClick(e); }
    }

    public class RadioButton : CheckBox
    {
        internal override void OnChecked()
        {
            if (Checked && Parent != null) foreach (var c in Parent.Controls.Raw) if (c is RadioButton r && r != this) r.Checked = false;
        }
        protected override void OnClick(EventArgs e) { Checked = true; }
    }

    public abstract class TextBoxBase : Control
    {
        public BorderStyle BorderStyle { get; set; }
        public bool ReadOnly { get; set; }
        public int TextLength => Text.Length;
        public int SelectionStart { get; set; }
        public int SelectionLength { get; set; }
        public virtual void Clear() => Text = "";
    }

    public class TextBox : TextBoxBase
    {
        bool secret;
        string cue = "";
        public bool UseSystemPasswordChar { get => secret; set { secret = value; Touch(); } }
        /// <summary>The grey hint of an empty box (Windows: EM_SETCUEBANNER).</summary>
        public string Cue { get => cue; set { cue = value ?? ""; Touch(); } }
        public override Size PreferredSize => new Size(100, Font.Height + 6);
    }

    public class NumericUpDown : Control
    {
        decimal v, min, max = 100;
        public event EventHandler ValueChanged;
        public BorderStyle BorderStyle { get; set; }
        public HorizontalAlignment TextAlign { get; set; }
        public bool ThousandsSeparator { get; set; }
        public decimal Increment { get; set; } = 1;
        public decimal Minimum { get => min; set { min = value; if (max < min) max = min; if (v < min) Value = min; } }
        public decimal Maximum { get => max; set { max = value; if (min > max) min = max; if (v > max) Value = max; } }
        public decimal Value
        {
            get => v;
            set
            {
                if (value < min || value > max) throw new ArgumentOutOfRangeException(nameof(value));
                if (v == value) return;
                v = value; ValueChanged?.Invoke(this, EventArgs.Empty); Touch();
            }
        }
        public override Size PreferredSize => new Size(100, Font.Height + 6);
    }

    public class ProgressBar : Control
    {
        ProgressBarStyle style; int val;
        public ProgressBarStyle Style { get => style; set { style = value; Touch(); } }
        public int MarqueeAnimationSpeed { get; set; }
        public int Value { get => val; set { if (val == value) return; val = value; Touch(); } }
    }

    public class PictureBox : Control
    {
        Image image;
        public Image Image { get => image; set { image = value; Touch(); } }
        public PictureBoxSizeMode SizeMode { get; set; }
        public BorderStyle BorderStyle { get; set; }
    }

    public class ListBox : Control
    {
        int selected = -1, updating;
        public sealed class ItemList
        {
            readonly ListBox box; readonly List<object> items = new List<object>();
            internal ItemList(ListBox b) { box = b; }
            public int Count => items.Count;
            public object this[int i] => items[i];
            public int Add(object o) { items.Add(o); box.Touch(); return items.Count - 1; }
            public void Clear() { items.Clear(); box.selected = -1; box.Touch(); }
        }
        public ItemList Items { get; }
        public DrawMode DrawMode { get; set; }
        public int ItemHeight { get; set; } = 20;
        public BorderStyle BorderStyle { get; set; }
        public bool IntegralHeight { get; set; }
        public event DrawItemEventHandler DrawItem;
        public event EventHandler SelectedIndexChanged;
        public ListBox() { Items = new ItemList(this); }
        public int SelectedIndex
        {
            get => selected;
            set { if (value == selected) return; if (value < -1 || value >= Items.Count) throw new ArgumentOutOfRangeException(nameof(value)); selected = value; SelectedIndexChanged?.Invoke(this, EventArgs.Empty); Touch(); }
        }
        public object SelectedItem => selected >= 0 && selected < Items.Count ? Items[selected] : null;
        public void BeginUpdate() { updating++; }
        public void EndUpdate() { if (updating > 0) updating--; Touch(); }
        public void RaiseDrawItem(Graphics g, Rectangle r, int i) => DrawItem?.Invoke(this, new DrawItemEventArgs(g, r, i, i == selected ? DrawItemState.Selected : DrawItemState.None));
    }

    /// <summary>The launcher's log: lines of coloured text. Only what AppendLog uses.</summary>
    public class RichTextBox : TextBoxBase
    {
        public struct Run { public string Text; public Color Color; }
        readonly List<List<Run>> lines = new List<List<Run>> { new List<Run>() };
        readonly object gate = new object();
        int removeLines;
        public RichTextBoxScrollBars ScrollBars { get; set; }
        public bool DetectUrls { get; set; }
        public bool HideSelection { get; set; }
        public bool WordWrap { get; set; } = true;
        public Color SelectionColor { get; set; } = Color.White;
        /// <summary>Counts the lines taken from the top since the start (the view drops the same ones).</summary>
        public int Dropped { get; private set; }
        public int LineCount { get { lock (gate) return lines.Count; } }
        public Run[] LineAt(int i) { lock (gate) return i < lines.Count ? lines[i].ToArray() : new Run[0]; }
        public void AppendText(string t)
        {
            lock (gate)
            {
                var parts = (t ?? "").Split('\n');
                for (int i = 0; i < parts.Length; i++)
                {
                    if (i > 0) lines.Add(new List<Run>());
                    if (parts[i].Length > 0) lines[lines.Count - 1].Add(new Run { Text = parts[i], Color = SelectionColor });
                }
            }
            Touch();
        }
        public override string Text
        {
            get { lock (gate) return string.Join("\n", lines.Select(l => string.Concat(l.Select(r => r.Text)))); }
            set { Clear(); if (!string.IsNullOrEmpty(value)) AppendText(value); }
        }
        public new int TextLength { get { lock (gate) return lines.Sum(l => l.Sum(r => r.Text.Length)) + lines.Count - 1; } }
        public override void Clear() { lock (gate) { Dropped += lines.Count; lines.Clear(); lines.Add(new List<Run>()); } Touch(); }
        // (the launcher drops its oldest lines with these three: selects them, then replaces the selection by nothing)
        public int GetFirstCharIndexFromLine(int line) { removeLines = line; return line; }
        public void Select(int start, int length) { }
        public string SelectedText
        {
            get => "";
            set { if (value != "") return; lock (gate) { int n = Math.Min(removeLines, lines.Count - 1); lines.RemoveRange(0, n); Dropped += n; removeLines = 0; } Touch(); }
        }
        /// <summary>The log is a tree of its own: a new card keeps its colours, nothing to put back.</summary>
        public string Rtf { get => ""; set { } }
    }

    public class ToolTip : IDisposable
    {
        static readonly System.Runtime.CompilerServices.ConditionalWeakTable<Control, string> tips = new System.Runtime.CompilerServices.ConditionalWeakTable<Control, string>();
        public void SetToolTip(Control c, string text) { tips.AddOrUpdate(c, text ?? ""); c.Touch(); }
        public static string Of(Control c) => tips.TryGetValue(c, out var t) ? t : null;
        public void Dispose() { }
    }

    // ---------------------------------------------------------------- menus

    public class ToolStripItem
    {
        public string Text { get; set; } = "";
        public bool Enabled { get; set; } = true;
        public Color ForeColor { get; set; }
        public event EventHandler Click;
        public void PerformClick() => Click?.Invoke(this, EventArgs.Empty);
    }
    public class ToolStripSeparator : ToolStripItem { }
    public class ToolStripMenuItem : ToolStripItem
    {
        public bool Checked { get; set; }
        public ToolStripMenuItem(string text) { Text = text; }
    }
    public class ProfessionalColorTable
    {
        public virtual Color ToolStripDropDownBackground => Color.Black;
        public virtual Color MenuBorder => Color.Black;
        public virtual Color MenuItemBorder => Color.Black;
        public virtual Color MenuItemSelected => Color.Black;
        public virtual Color MenuItemSelectedGradientBegin => Color.Black;
        public virtual Color MenuItemSelectedGradientEnd => Color.Black;
        public virtual Color ImageMarginGradientBegin => Color.Black;
        public virtual Color ImageMarginGradientMiddle => Color.Black;
        public virtual Color ImageMarginGradientEnd => Color.Black;
        public virtual Color CheckBackground => Color.Black;
        public virtual Color CheckSelectedBackground => Color.Black;
        public virtual Color CheckPressedBackground => Color.Black;
        public virtual Color SeparatorDark => Color.Black;
        public virtual Color SeparatorLight => Color.Black;
    }
    public class ToolStripRenderEventArgs : EventArgs { public Graphics Graphics; public Rectangle AffectedBounds; }
    public class ToolStripItemTextRenderEventArgs : EventArgs { public Graphics Graphics; public Color TextColor; public ToolStripItem Item; }
    public class ToolStripItemImageRenderEventArgs : EventArgs { public Graphics Graphics; public Rectangle ImageRectangle; public ToolStripItem Item; }
    public class ToolStripProfessionalRenderer
    {
        public ToolStripProfessionalRenderer(ProfessionalColorTable t) { }
        public bool RoundedEdges { get; set; }
        protected virtual void OnRenderToolStripBackground(ToolStripRenderEventArgs e) { }
        protected virtual void OnRenderImageMargin(ToolStripRenderEventArgs e) { }
        protected virtual void OnRenderItemText(ToolStripItemTextRenderEventArgs e) { }
        protected virtual void OnRenderItemCheck(ToolStripItemImageRenderEventArgs e) { }
    }
    public class ContextMenuStrip : Control
    {
        public List<ToolStripItem> Items { get; } = new List<ToolStripItem>();
        public ToolStripProfessionalRenderer Renderer { get; set; }
        public bool ShowImageMargin { get; set; }
        public bool ShowCheckMargin { get; set; }
        public event EventHandler Closed;
        public void Show(Control at, Point p) => FormsBackend.Current.ShowMenu(at, this);
        public void Show(Control at, Point p, ToolStripDropDownDirection d) => FormsBackend.Current.ShowMenu(at, this);
        public void RaiseClosed() => Closed?.Invoke(this, EventArgs.Empty);
    }

    // ---------------------------------------------------------------- windows

    public class Form : Control
    {
        DialogResult result;
        bool closed;
        FormWindowState state;
        public FormBorderStyle FormBorderStyle { get; set; } = FormBorderStyle.Sizable;
        public bool MaximizeBox { get; set; } = true;
        public bool MinimizeBox { get; set; } = true;
        public bool ShowInTaskbar { get; set; } = true;
        public bool TopMost { get; set; }
        public FormStartPosition StartPosition { get; set; }
        public AutoSizeMode AutoSizeMode { get; set; }
        public Icon Icon { get; set; }
        public Control AcceptButton { get; set; }
        public Control CancelButton { get; set; }
        public FormWindowState WindowState { get => state; set { state = value; Touch(); } }
        internal bool Modal;
        internal override bool Shown_ => IsHandleCreated && !closed;
        public bool Closed_ => closed;
        public event EventHandler Shown;
        public event FormClosingEventHandler FormClosing;
        public event FormClosedEventHandler FormClosed;
        public Form() { Size = new Size(300, 300); Margin = Padding.Empty; }

        /// <summary>A dialog's answer; set while it is shown, it closes it (as Windows Forms).</summary>
        public DialogResult DialogResult { get => result; set { result = value; if (Modal && value != DialogResult.None && !closed) Close(); } }
        public DialogResult ShowDialog() => ShowDialog(null);
        public DialogResult ShowDialog(IWin32Window owner)
        {
            Modal = true; closed = false; result = DialogResult.None;
            if (AutoSize && Controls.Count > 0) { Relayout(); var p = Want(Controls[0]); Size = new Size(p.Width + Padding.Horizontal, p.Height + Padding.Vertical); }
            var r = FormsBackend.Current.ShowDialog(this, owner);
            Modal = false;
            return result != DialogResult.None ? result : r;
        }
        public void Activate() => FormsBackend.Current.Focus(this);
        public void Show() => FormsBackend.Current.Run(this);

        /// <summary>The backend shows the window: handles, then Shown.</summary>
        public void RaiseShown() { CreateHandles(); Relayout(); Shown?.Invoke(this, EventArgs.Empty); }
        protected virtual void OnFormClosing(FormClosingEventArgs e) => FormClosing?.Invoke(this, e);
        protected virtual void OnFormClosed(FormClosedEventArgs e) => FormClosed?.Invoke(this, e);
        bool closing;
        /// <summary>Asks the window to close; false when a handler refused.</summary>
        public bool TryClose(CloseReason why = CloseReason.UserClosing)
        {
            if (closed) return true;
            if (closing) return false;
            closing = true;
            try
            {
                var a = new FormClosingEventArgs { CloseReason = why };
                OnFormClosing(a);
                if (a.Cancel) return false;
                closed = true;
                OnFormClosed(new FormClosedEventArgs { CloseReason = why });
                return true;
            }
            finally { closing = false; }
        }
        public void Close()
        {
            if (InvokeRequired) { FormsBackend.Current.Post(Close); return; }
            if (TryClose()) FormsBackend.Current.Close(this);
        }
        public void DrawToBitmap(Bitmap b, Rectangle r) => FormsBackend.Current.DrawTo(this, b);
    }

    public class OpenFileDialog : IDisposable
    {
        public string Title { get; set; } = "";
        public string Filter { get; set; } = "";
        public bool CheckFileExists { get; set; }
        public string FileName { get; set; } = "";
        public DialogResult ShowDialog(IWin32Window owner = null)
        {
            var f = FormsBackend.Current.OpenFile(Title, Filter);
            if (string.IsNullOrEmpty(f)) return DialogResult.Cancel;
            FileName = f;
            return DialogResult.OK;
        }
        public void Dispose() { }
    }

    public static class MessageBox
    {
        public static DialogResult Show(string text, string caption = "", MessageBoxButtons b = MessageBoxButtons.OK, MessageBoxIcon i = MessageBoxIcon.None) => Show(null, text, caption, b, i);
        public static DialogResult Show(IWin32Window owner, string text, string caption = "", MessageBoxButtons b = MessageBoxButtons.OK, MessageBoxIcon i = MessageBoxIcon.None, MessageBoxDefaultButton d = MessageBoxDefaultButton.Button1)
            => FormsBackend.Current.Message(owner, text, caption, b, i);
    }

    public static class Clipboard { public static void SetText(string t) => FormsBackend.Current.SetClipboard(t); }

    public sealed class Screen
    {
        public Rectangle WorkingArea { get; private set; }
        public static Screen PrimaryScreen => new Screen { WorkingArea = FormsBackend.Current.Screen };
    }

    public static class Application
    {
        public static string ExecutablePath => Environment.ProcessPath ?? "";
        public static void EnableVisualStyles() { }
        public static void SetCompatibleTextRenderingDefault(bool v) { }
        public static void DoEvents() => FormsBackend.Current.DoEvents();
        public static void Run(Form f) => FormsBackend.Current.Run(f);
    }

    public sealed class Timer : IDisposable
    {
        IDisposable run;
        public int Interval { get; set; } = 100;
        public event EventHandler Tick;
        public bool Enabled { get => run != null; set { if (value) Start(); else Stop(); } }
        public void Start() { if (run == null) run = FormsBackend.Current.StartTimer(Interval, () => { if (run != null) Tick?.Invoke(this, EventArgs.Empty); }); }
        public void Stop() { run?.Dispose(); run = null; }
        public void Dispose() => Stop();
    }

    public static class TextRenderer
    {
        public static Size MeasureText(string text, Font f) => FormsBackend.Current.Measure(text, f, 0);
        public static Size MeasureText(string text, Font f, Size proposed) => MeasureText(text, f, proposed, TextFormatFlags.WordBreak);
        public static Size MeasureText(string text, Font f, Size proposed, TextFormatFlags flags)
            => FormsBackend.Current.Measure(text, f, (flags & TextFormatFlags.WordBreak) != 0 && proposed.Width > 0 && proposed.Width < 100000 ? proposed.Width : 0);
        public static void DrawText(Graphics g, string text, Font f, Rectangle r, Color c, TextFormatFlags flags = TextFormatFlags.Default) => g.DrawText(text, f, r, c, flags);
        public static void DrawText(Graphics g, string text, Font f, Point p, Color c, TextFormatFlags flags = TextFormatFlags.Default) => g.DrawText(text, f, new Rectangle(p.X, p.Y, 4000, f.Height + 8), c, flags);
    }
}
