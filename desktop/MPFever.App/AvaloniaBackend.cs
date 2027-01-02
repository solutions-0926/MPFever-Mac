using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Threading;
using System.Threading.Tasks;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Input.Platform;
using Avalonia.Layout;
using Avalonia.Media;
using Avalonia.Platform.Storage;
using Avalonia.Threading;
using SD = System.Drawing;
using WF = System.Windows.Forms;

namespace MPFever.App
{
    /// <summary>The launcher's windows in Avalonia.</summary>
    sealed class AvaloniaBackend : WF.FormsBackend
    {
        readonly Dictionary<WF.Form, Window> windows = new Dictionary<WF.Form, Window>();
        readonly object gate = new object();
        HashSet<WF.Control> dirty = new HashSet<WF.Control>();
        bool asked;

        public AvaloniaBackend()
        {
            // (an error in a handler: said in the log, the launcher and its session go on, as Windows Forms would)
            Dispatcher.UIThread.UnhandledException += (s, e) => { Log.Err(e.Exception.Message); Log.W(e.Exception.ToString()); e.Handled = true; };
        }

        public override bool OnUiThread => Dispatcher.UIThread.CheckAccess();
        public override void Post(Action a) => Dispatcher.UIThread.Post(a);

        // ---------------------------------------------------------------- windows

        Window Make(WF.Form f)
        {
            var w = new Window
            {
                Title = f.Text, Width = f.Width, Height = f.Height,
                Background = Fonts.Brush(f.BackColor.A > 0 ? f.BackColor : Theme.Bg),
                CanResize = f.FormBorderStyle == WF.FormBorderStyle.Sizable,
                ShowInTaskbar = f.ShowInTaskbar, Topmost = f.TopMost,
                WindowStartupLocation = f.StartPosition == WF.FormStartPosition.CenterParent ? WindowStartupLocation.CenterOwner : WindowStartupLocation.CenterScreen,
            };
            if (f.MinimumSize.Width > 0) { w.MinWidth = Math.Min(f.MinimumSize.Width, Screen.Width); w.MinHeight = Math.Min(f.MinimumSize.Height, Screen.Height); }
            try { using (var s = Assembly.GetExecutingAssembly().GetManifestResourceStream("app.ico")) if (s != null) w.Icon = new WindowIcon(s); } catch { }
            f.CreateHandles_();
            f.PerformLayout();
            var root = new HostView(f);
            w.Content = root;
            root.Sync(null);
            w.SizeChanged += (s, e) => { if (!fitting && w.IsVisible) { f.Size = new SD.Size((int)Math.Round(e.NewSize.Width), (int)Math.Round(e.NewSize.Height)); } };
            w.Activated += (s, e) => f.RaiseFocus(true);
            w.Deactivated += (s, e) => f.RaiseFocus(false);
            w.Closing += (s, e) => { if (!f.Closed_ && !f.TryClose()) e.Cancel = true; };
            w.Closed += (s, e) => { lock (gate) windows.Remove(f); };
            w.KeyDown += (s, e) => { if (e.Key == Avalonia.Input.Key.Escape && !e.Handled && f.CancelButton != null) f.CancelButton.PerformClick(); };
            lock (gate) windows[f] = w;
            return w;
        }
        bool fitting;

        Window WindowOf(WF.IWin32Window o)
        {
            var f = (o as WF.Control)?.FindForm();
            lock (gate)
                return f != null && windows.TryGetValue(f, out var w) && w.IsVisible ? w : windows.Values.LastOrDefault(x => x.IsActive) ?? windows.Values.LastOrDefault(x => x.IsVisible);
        }

        T OnUi<T>(Func<T> f) => OnUiThread ? f() : Dispatcher.UIThread.Invoke(f);

        static void Wait(Task t)
        {
            if (t.IsCompleted) return;
            var frame = new DispatcherFrame();
            t.ContinueWith(_ => Dispatcher.UIThread.Post(() => frame.Continue = false));
            Dispatcher.UIThread.PushFrame(frame);
        }

        public override void Run(WF.Form f)
        {
            var w = Make(f);
            using (var stop = new CancellationTokenSource())
            {
                w.Closed += (s, e) => stop.Cancel();
                w.Opened += (s, e) => { f.RaiseShown(); };
                w.Show();
                Dispatcher.UIThread.MainLoop(stop.Token);
            }
        }

        public override WF.DialogResult ShowDialog(WF.Form f, WF.IWin32Window owner) => OnUi(() =>
        {
            var own = WindowOf(owner);
            var w = Make(f);
            w.Opened += (s, e) => f.RaiseShown();
            if (own != null) Wait(w.ShowDialog(own));
            else { var done = new TaskCompletionSource(); w.Closed += (s, e) => done.TrySetResult(); w.Show(); Wait(done.Task); }
            return f.DialogResult == WF.DialogResult.None ? WF.DialogResult.Cancel : f.DialogResult;
        });

        public override void Close(WF.Form f) { Window w; lock (gate) if (!windows.TryGetValue(f, out w)) return; w.Close(); }
        public override void Focus(WF.Control c)
        {
            if (!OnUiThread) { Post(() => Focus(c)); return; }
            if (c is WF.Form f) { lock (gate) if (windows.TryGetValue(f, out var w)) w.Activate(); return; }
            (c.View as HostView)?.FocusInner();
        }

        // ---------------------------------------------------------------- what changed, once per turn of the interface

        public override void Changed(WF.Control c)
        {
            lock (gate)
            {
                dirty.Add(c);
                if (asked) return;
                asked = true;
            }
            Dispatcher.UIThread.Post(SyncAll, DispatcherPriority.Loaded);
        }

        void SyncAll()
        {
            HashSet<WF.Control> d; List<KeyValuePair<WF.Form, Window>> ws;
            lock (gate) { d = dirty; dirty = new HashSet<WF.Control>(); asked = false; ws = windows.ToList(); }
            // (colours and fonts come from the parents)
            foreach (var c in d.ToArray()) AddChildren(c, d);
            foreach (var kv in ws)
            {
                var f = kv.Key; var w = kv.Value;
                if (w.Title != f.Text) w.Title = f.Text;
                if (d.Contains(f))
                {
                    w.Topmost = f.TopMost;
                    if (w.IsVisible && (Math.Abs(w.ClientSize.Width - f.Width) > 1 || Math.Abs(w.ClientSize.Height - f.Height) > 1) && w.WindowState == WindowState.Normal)
                    {
                        fitting = true;
                        try { w.Width = f.Width; w.Height = f.Height; } finally { fitting = false; }
                    }
                    var st = f.WindowState == WF.FormWindowState.Minimized ? WindowState.Minimized : f.WindowState == WF.FormWindowState.Maximized ? WindowState.Maximized : WindowState.Normal;
                    if (shownState.TryGetValue(f, out var was) ? was != st : st != WindowState.Normal) { shownState[f] = st; w.WindowState = st; }
                }
                (w.Content as HostView)?.Sync(d);
            }
        }
        readonly Dictionary<WF.Form, WindowState> shownState = new Dictionary<WF.Form, WindowState>();
        static void AddChildren(WF.Control c, HashSet<WF.Control> d) { foreach (var x in c.Controls.Raw.ToArray()) if (d.Add(x)) AddChildren(x, d); }

        // ---------------------------------------------------------------- questions, files, menus

        public override WF.DialogResult Message(WF.IWin32Window owner, string text, string caption, WF.MessageBoxButtons buttons, WF.MessageBoxIcon icon) => OnUi(() =>
        {
            var set = buttons == WF.MessageBoxButtons.YesNo ? new[] { WF.DialogResult.Yes, WF.DialogResult.No }
                : buttons == WF.MessageBoxButtons.YesNoCancel ? new[] { WF.DialogResult.Yes, WF.DialogResult.No, WF.DialogResult.Cancel }
                : buttons == WF.MessageBoxButtons.OKCancel ? new[] { WF.DialogResult.OK, WF.DialogResult.Cancel }
                : buttons == WF.MessageBoxButtons.RetryCancel ? new[] { WF.DialogResult.Retry, WF.DialogResult.Cancel }
                : buttons == WF.MessageBoxButtons.AbortRetryIgnore ? new[] { WF.DialogResult.Abort, WF.DialogResult.Retry, WF.DialogResult.Ignore } : new[] { WF.DialogResult.OK };
            string Name(WF.DialogResult r)
            {
                switch (r)
                {
                    case WF.DialogResult.Yes: return L.T("Oui", "Yes");
                    case WF.DialogResult.No: return L.T("Non", "No");
                    case WF.DialogResult.Cancel: return L.T("Annuler", "Cancel");
                    case WF.DialogResult.Retry: return L.T("Réessayer", "Retry");
                    case WF.DialogResult.Abort: return "Abort";
                    case WF.DialogResult.Ignore: return "Ignore";
                }
                return "OK";
            }
            var f = new WF.Form { Text = caption, FormBorderStyle = WF.FormBorderStyle.FixedDialog, StartPosition = WF.FormStartPosition.CenterParent, BackColor = Theme.Bg, ForeColor = Theme.Text, Font = Theme.Ui(9.75f) };
            const int pad = 24, width = 520;
            var label = new WF.Label { Text = text, AutoSize = false, Font = Theme.Ui(9.75f), ForeColor = Theme.Text };
            var size = WF.TextRenderer.MeasureText(text, label.Font, new SD.Size(width - 2 * pad, 0));
            label.SetBounds(pad, pad, width - 2 * pad, size.Height + 4);
            f.Controls.Add(label);
            int x = width - pad, y = label.Bottom + 22;
            for (int i = set.Length - 1; i >= 0; i--)
            {
                var r = set[i];
                var b = new ModernButton(i == 0 ? ButtonKind.Primary : ButtonKind.Secondary) { Text = Name(r) };
                b.Fit(44); if (b.Width < 96) b.Width = 96;
                x -= b.Width; b.Location = new SD.Point(x, y); x -= 10;
                b.DialogResult = r;
                f.Controls.Add(b);
                if (i == 0) f.AcceptButton = b;
                if (i == set.Length - 1) f.CancelButton = b;
            }
            f.Size = new SD.Size(width, y + 38 + pad);
            var a = f.ShowDialog(owner);
            // (closed by its cross: the answer that changes nothing)
            return set.Contains(a) ? a : set[set.Length - 1];
        });

        public override string OpenFile(string title, string filter) => OnUi(() =>
        {
            var w = WindowOf(null);
            if (w == null) return null;
            var p = (filter ?? "").Split('|');
            var types = new List<FilePickerFileType>();
            for (int i = 0; i + 1 < p.Length; i += 2) types.Add(new FilePickerFileType(p[i]) { Patterns = p[i + 1].Split(';') });
            types.Add(FilePickerFileTypes.All);
            var t = w.StorageProvider.OpenFilePickerAsync(new FilePickerOpenOptions { Title = title, FileTypeFilter = types });
            Wait(t);
            return t.IsCompletedSuccessfully ? t.Result.FirstOrDefault()?.TryGetLocalPath() : null;
        });

        public override void SetClipboard(string text) => OnUi(() => { var c = WindowOf(null)?.Clipboard; if (c != null) Wait(c.SetTextAsync(text)); return 0; });

        public override void ShowMenu(WF.Control at, WF.ContextMenuStrip menu)
        {
            if (!(at.View is HostView v)) { menu.RaiseClosed(); return; }
            var m = new ContextMenu { Placement = PlacementMode.Bottom, Background = Fonts.Brush(Theme.Raised), BorderBrush = Fonts.Brush(Theme.Border) };
            foreach (var i in menu.Items)
            {
                if (i is WF.ToolStripSeparator) { m.Items.Add(new Separator()); continue; }
                var it = new MenuItem { Header = new TextBlock { Text = i.Text }, IsEnabled = i.Enabled, FontFamily = Fonts.Family(Theme.Ui(9f)) };
                if (i is WF.ToolStripMenuItem t && t.Checked) it.Icon = new TextBlock { Text = "✓", Foreground = Fonts.Brush(Theme.Accent) };
                it.Click += (s, e) => i.PerformClick();
                m.Items.Add(it);
            }
            m.Closed += (s, e) => menu.RaiseClosed();
            m.Open(v);
        }

        public override IDisposable StartTimer(int ms, Action tick)
        {
            var t = new DispatcherTimer { Interval = TimeSpan.FromMilliseconds(ms) };
            t.Tick += (s, e) => tick();
            t.Start();
            return new Stopper(t);
        }
        sealed class Stopper : IDisposable { readonly DispatcherTimer t; public Stopper(DispatcherTimer x) { t = x; } public void Dispose() => t.Stop(); }

        public override void DoEvents() { if (OnUiThread) Dispatcher.UIThread.RunJobs(); }

        SD.Rectangle? screen;
        public override SD.Rectangle Screen
        {
            get
            {
                if (screen.HasValue) return screen.Value;
                try
                {
                    var s = new Window().Screens.Primary;
                    if (s != null) screen = new SD.Rectangle(0, 0, (int)(s.WorkingArea.Width / s.Scaling), (int)(s.WorkingArea.Height / s.Scaling));
                }
                catch { }
                return screen ?? (screen = base.Screen).Value;
            }
        }

        public override SD.Size Measure(string text, SD.Font f, int wrapWidth)
        {
            var t = Fonts.Text(text, f, null, wrapWidth, false, false);
            return new SD.Size((int)Math.Ceiling(t.WidthIncludingTrailingWhitespace) + 2, (int)Math.Ceiling(t.Height));
        }

        /// <summary>A picture of the window (--shots).</summary>
        public override void DrawTo(WF.Form f, SD.Bitmap b) => OnUi(() =>
        {
            Window w; lock (gate) if (!windows.TryGetValue(f, out w)) return 0;
            SyncAll();
            w.UpdateLayout();
            using (var r = new Avalonia.Media.Imaging.RenderTargetBitmap(new PixelSize(Math.Max(1, f.Width * 2), Math.Max(1, f.Height * 2)), new Vector(192, 192)))
            {
                r.Render((Visual)w.Content);
                using (var ms = new MemoryStream()) { r.Save(ms); b.SetPng(ms.ToArray()); }
            }
            return 0;
        });
    }
}
