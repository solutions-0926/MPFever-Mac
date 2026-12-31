using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using Avalonia;
using Avalonia.Automation;
using Avalonia.Automation.Peers;
using Avalonia.Automation.Provider;
using Avalonia.Collections;
using Avalonia.Controls;
using Avalonia.Controls.Documents;
using Avalonia.Controls.Primitives;
using Avalonia.Controls.Templates;
using Avalonia.Input;
using Avalonia.Interactivity;
using Avalonia.Layout;
using Avalonia.Media;
using Avalonia.Rendering;
using Avalonia.Styling;
using WF = System.Windows.Forms;

namespace MPFever.App
{
    /// <summary>One control of the launcher on the screen: it draws what the control paints of itself, holds an Avalonia control
    /// for what is typed or ticked, and places its children where the launcher's layout put them.</summary>
    sealed class HostView : Panel, ICustomHitTest
    {
        public readonly WF.Control Model;
        readonly Control inner;
        readonly HostPanel content;   // (a scrolling panel: its children are in there)
        bool syncing;

        public HostView(WF.Control m)
        {
            Model = m;
            m.View = this;
            ClipToBounds = true;
            Children.Add(painter = new Painter(m));
            inner = MakeInner();
            if (inner != null) Children.Add(inner);
            if (m is WF.Panel p && p.AutoScroll)
            {
                content = new HostPanel();
                Children.Add(new ScrollViewer { Content = content, HorizontalScrollBarVisibility = ScrollBarVisibility.Disabled });
            }
            if (m is WF.Button) { Focusable = true; }
            PointerEntered += (s, e) => m.RaiseMouse("enter");
            PointerExited += (s, e) => m.RaiseMouse("leave");
            GotFocus += (s, e) => { if (e.Source == this || inner != null) m.RaiseFocus(true); };
            LostFocus += (s, e) => m.RaiseFocus(false);
        }

        bool Clicks => inner == null || Model is WF.ListBox;
        public bool HitTest(Point p) => new Rect(Bounds.Size).Contains(p);

        // ---- input
        bool pressed;
        protected override void OnPointerPressed(PointerPressedEventArgs e)
        {
            base.OnPointerPressed(e);
            if (e.Handled || !Clicks || !Model.Enabled || !e.GetCurrentPoint(this).Properties.IsLeftButtonPressed) return;
            if (Focusable) Focus(NavigationMethod.Pointer);
            pressed = true; e.Handled = true;
            Model.RaiseMouse("down", WF.MouseButtons.Left);
        }
        protected override void OnPointerReleased(PointerReleasedEventArgs e)
        {
            base.OnPointerReleased(e);
            if (!pressed) return;
            pressed = false; e.Handled = true;
            Model.RaiseMouse("up", WF.MouseButtons.Left);
            if (HitTest(e.GetPosition(this))) Model.PerformClick();
        }
        protected override void OnKeyDown(KeyEventArgs e)
        {
            base.OnKeyDown(e);
            if (e.Handled || inner != null || !(Model is WF.Button) || (e.Key != Key.Enter && e.Key != Key.Space)) return;
            e.Handled = true;
            Model.PerformClick();
        }

        // ---- drawing and place
        /// <summary>Under the children: what the control draws of itself (a Panel of Avalonia draws only its background).</summary>
        sealed class Painter : Control
        {
            readonly WF.Control m;
            public Painter(WF.Control c) { m = c; IsHitTestVisible = false; }
            public override void Render(DrawingContext ctx) { if (Bounds.Width > 0 && Bounds.Height > 0) m.RaisePaint(new Canvas(ctx, Bounds.Size)); }
        }
        readonly Painter painter;

        protected override Size MeasureOverride(Size avail)
        {
            foreach (var c in Children) c.Measure(c is HostView h ? new Size(h.Model.Width, h.Model.Height) : new Size(Model.Width, Model.Height));
            return new Size(Model.Width, Model.Height);
        }
        protected override Size ArrangeOverride(Size final)
        {
            foreach (var c in Children) c.Arrange(c is HostView h ? HostPanel.Place(h.Model) : Inner(c, final));
            return final;
        }

        /// <summary>(Avalonia's check box is 32 high whatever its room: centred in a lower line, not cut)</summary>
        static Rect Inner(Control c, Size room) => c is ToggleButton && room.Height < 32 ? new Rect(0, (room.Height - 32) / 2, room.Width, 32) : new Rect(room);

        // ---- the launcher's controls as they are now
        public void Sync(HashSet<WF.Control> dirty)
        {
            IsVisible = Model.OwnVisible;
            var host = (Panel)content ?? this;
            var want = Model.Controls.Raw;
            var now = host.Children.OfType<HostView>().ToList();
            // (WinForms draws the first of the list on top, Avalonia the last)
            bool same = now.Count == want.Count;
            for (int i = 0; same && i < now.Count; i++) same = now[i].Model == want[want.Count - 1 - i];
            if (!same)
            {
                foreach (var v in now) if (!want.Contains(v.Model)) host.Children.Remove(v);
                var order = want.AsEnumerable().Reverse().Select(m => m.View as HostView ?? new HostView(m)).ToList();
                foreach (var v in order) if (v.Parent is Panel p && p != host) p.Children.Remove(v);
                foreach (var v in order) host.Children.Remove(v);
                foreach (var v in order) host.Children.Add(v);
            }
            if (dirty == null || dirty.Contains(Model)) { SyncInner(); painter.InvalidateVisual(); InvalidateMeasure(); InvalidateArrange(); content?.InvalidateMeasure(); }
            if (content != null) content.Wanted = Model is WF.FlowLayoutPanel f ? new Size(f.Content.Width, f.Content.Height) : Extent();
            Cursor = Model.Cursor == WF.Cursors.Hand ? hand : Model.Cursor == WF.Cursors.IBeam ? beam : null;
            var tip = WF.ToolTip.Of(Model);
            if (!string.IsNullOrEmpty(tip) && ToolTip.GetTip(this) as string != tip) ToolTip.SetTip(this, tip);
            if (Focusable) { IsEnabled = Model.Enabled; AutomationProperties.SetName(this, Model.Text); }
            foreach (var v in host.Children.OfType<HostView>().ToList()) v.Sync(dirty);
        }
        Size Extent() { int w = 0, h = 0; foreach (var c in Model.Controls.Raw) if (c.OwnVisible) { w = Math.Max(w, c.Right); h = Math.Max(h, c.Bottom); } return new Size(w, h); }
        static readonly Cursor hand = new Cursor(StandardCursorType.Hand), beam = new Cursor(StandardCursorType.Ibeam);

        // ---- the Avalonia control inside
        Control MakeInner()
        {
            switch (Model)
            {
                case WF.RichTextBox r: return new LogView(r);
                case WF.TextBox t:
                    {
                        var b = Bare();
                        b.TextChanged += (s, e) => { if (!syncing) t.Text = b.Text ?? ""; };
                        b.AddHandler(KeyDownEvent, (s, e) => Key_(b, t, e), RoutingStrategies.Tunnel);
                        return b;
                    }
                case WF.NumericUpDown n:
                    {
                        var b = Bare();
                        b.TextAlignment = n.TextAlign == WF.HorizontalAlignment.Center ? TextAlignment.Center : n.TextAlign == WF.HorizontalAlignment.Right ? TextAlignment.Right : TextAlignment.Left;
                        void Set(decimal v) { n.Value = Math.Max(n.Minimum, Math.Min(n.Maximum, v)); }
                        b.TextChanged += (s, e) => { if (!syncing && Number(b.Text, out var v) && v >= n.Minimum && v <= n.Maximum) n.Value = v; };
                        b.LostFocus += (s, e) => { if (Number(b.Text, out var v)) Set(v); SyncInner(); };
                        b.AddHandler(KeyDownEvent, (s, e) =>
                        {
                            if (e.Key == Key.Up || e.Key == Key.Down) { Set(n.Value + (e.Key == Key.Up ? n.Increment : -n.Increment)); numberTyped = false; SyncInner(); e.Handled = true; }
                            else Key_(b, n, e);
                        }, RoutingStrategies.Tunnel);
                        b.PointerWheelChanged += (s, e) => { if (b.IsFocused) { Set(n.Value + (e.Delta.Y > 0 ? n.Increment : -n.Increment)); numberTyped = false; SyncInner(); e.Handled = true; } };
                        b.TextInput += (s, e) => numberTyped = true;
                        return b;
                    }
                case WF.RadioButton r:
                    {
                        var b = new RadioButton { VerticalContentAlignment = VerticalAlignment.Center, GroupName = "g" + System.Runtime.CompilerServices.RuntimeHelpers.GetHashCode(r), Padding = new Thickness(8, 0, 0, 0), MinHeight = 32 };
                        b.Click += (s, e) => { r.PerformClick(); SyncInner(); };
                        return b;
                    }
                case WF.CheckBox c:
                    {
                        var b = new CheckBox { Padding = new Thickness(8, 0, 0, 0), MinHeight = 32, VerticalContentAlignment = VerticalAlignment.Center };
                        b.Click += (s, e) => { c.PerformClick(); SyncInner(); };
                        return b;
                    }
                case WF.ProgressBar _: return new ProgressBar { MinHeight = 0, MinWidth = 0, CornerRadius = new CornerRadius(2) };
                case WF.PictureBox _: return new Image { Stretch = Stretch.Uniform };
                case WF.ListBox l: return new ListView(l);
            }
            return null;
        }
        bool numberTyped;
        static bool Number(string s, out decimal v) => decimal.TryParse(s, System.Globalization.NumberStyles.Number, System.Globalization.CultureInfo.CurrentCulture, out v);

        static TextBox Bare() => new TextBox
        {
            BorderThickness = default, Padding = new Thickness(0), MinHeight = 0, MinWidth = 0, Background = Brushes.Transparent, VerticalContentAlignment = VerticalAlignment.Center,
            Classes = { "bare" },
        };

        /// <summary>A key in a text box: the launcher's own handler, then Enter and Escape for the window's buttons.</summary>
        static void Key_(TextBox b, WF.Control t, KeyEventArgs e)
        {
            var k = e.Key == Key.Enter ? WF.Keys.Enter : e.Key == Key.Escape ? WF.Keys.Escape : e.Key == Key.Up ? WF.Keys.Up : e.Key == Key.Down ? WF.Keys.Down : WF.Keys.None;
            if (k == WF.Keys.None) return;
            if (t is WF.TextBox tb) { tb.SelectionStart = b.CaretIndex; }
            if (t.RaiseKey(k)) { e.Handled = true; if (t is WF.TextBox tb2) b.CaretIndex = Math.Min(tb2.SelectionStart, (b.Text ?? "").Length); return; }
            var f = t.FindForm();
            if (k == WF.Keys.Enter && f?.AcceptButton != null) { f.AcceptButton.PerformClick(); e.Handled = true; }
            else if (k == WF.Keys.Escape && f?.CancelButton != null) { f.CancelButton.PerformClick(); e.Handled = true; }
        }

        object shownImage;
        void SyncInner()
        {
            if (inner == null) return;
            syncing = true;
            try
            {
                if (inner is TemplatedControl tc)
                {
                    tc.FontFamily = Fonts.Family(Model.Font); tc.FontSize = Fonts.Px(Model.Font); tc.FontWeight = Fonts.Weight(Model.Font);
                    tc.Foreground = Fonts.Brush(Model.ForeColor);
                }
                inner.IsEnabled = Model.Enabled;
                switch (Model)
                {
                    case WF.RichTextBox _: ((LogView)inner).Sync(); break;
                    case WF.TextBox t:
                        {
                            var b = (TextBox)inner;
                            if ((b.Text ?? "") != t.Text) { b.Text = t.Text; b.CaretIndex = Math.Min(t.SelectionStart > 0 ? t.SelectionStart : t.TextLength, t.TextLength); }
                            b.PasswordChar = t.UseSystemPasswordChar ? '●' : '\0'; b.Watermark = t.Cue; b.IsReadOnly = t.ReadOnly;
                            break;
                        }
                    case WF.NumericUpDown n:
                        {
                            var b = (TextBox)inner;
                            if (numberTyped && b.IsFocused && Number(b.Text, out var typed) && typed == n.Value) break;   // (not rewritten under the player's fingers)
                            if (b.IsFocused && numberTyped && !(Number(b.Text, out var t2) && t2 == n.Value)) break;
                            numberTyped = false;
                            var s = n.Value.ToString(n.ThousandsSeparator ? "N0" : "0.##", System.Globalization.CultureInfo.CurrentCulture);
                            if (b.Text != s) b.Text = s;
                            break;
                        }
                    case WF.CheckBox c:
                        {
                            var b = (ToggleButton)inner;
                            b.IsChecked = c.Checked;
                            if (!(b.Content is TextBlock tb)) b.Content = tb = new TextBlock { TextWrapping = TextWrapping.Wrap };
                            tb.Text = c.Text;
                            AutomationProperties.SetName(b, c.Text);
                            break;
                        }
                    case WF.ProgressBar p: { var b = (ProgressBar)inner; b.IsIndeterminate = p.Style == WF.ProgressBarStyle.Marquee; b.Value = p.Value; b.Foreground = Fonts.Brush(MPFever.Theme.Accent); b.Background = Fonts.Brush(MPFever.Theme.Raised); break; }
                    case WF.PictureBox p:
                        if (shownImage != p.Image)
                        {
                            shownImage = p.Image;
                            try { ((Image)inner).Source = p.Image?.Encoded == null ? null : new Avalonia.Media.Imaging.Bitmap(new MemoryStream(p.Image.Encoded)); } catch { ((Image)inner).Source = null; }
                        }
                        break;
                    case WF.ListBox _: ((ListView)inner).Sync(); break;
                }
            }
            finally { syncing = false; }
        }

        public void FocusInner() { if (inner != null) inner.Focus(); else if (Focusable) Focus(); }

        // ---- screen readers: a drawn button is a button
        protected override AutomationPeer OnCreateAutomationPeer() => Model is WF.Button ? new ButtonPeer(this) : base.OnCreateAutomationPeer();
        sealed class ButtonPeer : ControlAutomationPeer, IInvokeProvider
        {
            public ButtonPeer(HostView v) : base(v) { }
            protected override AutomationControlType GetAutomationControlTypeCore() => AutomationControlType.Button;
            protected override string GetClassNameCore() => "Button";
            public void Invoke() => ((HostView)Owner).Model.PerformClick();
        }
    }

    /// <summary>The inside of a scrolling panel.</summary>
    sealed class HostPanel : Panel
    {
        Size wanted;
        public Size Wanted { get => wanted; set { if (wanted == value) return; wanted = value; InvalidateMeasure(); } }
        public static Rect Place(WF.Control m) => new Rect(m.Left, m.Top, m.Width, m.Height);
        protected override Size MeasureOverride(Size a) { foreach (var c in Children) c.Measure(Size.Infinity); return new Size(0, wanted.Height); }
        protected override Size ArrangeOverride(Size f) { foreach (var c in Children) if (c is HostView h) c.Arrange(Place(h.Model)); return f; }
    }

    /// <summary>The log: coloured lines, only those on the screen are laid out; it follows the end unless the player scrolled up.</summary>
    sealed class LogView : ListBox
    {
        sealed class Line { public WF.RichTextBox.Run[] Runs; }
        readonly WF.RichTextBox model;
        readonly AvaloniaList<Line> lines = new AvaloniaList<Line>();
        int dropped;
        protected override Type StyleKeyOverride => typeof(ListBox);
        public LogView(WF.RichTextBox m)
        {
            model = m;
            Background = Brushes.Transparent; BorderThickness = default; Padding = default;
            SelectionMode = SelectionMode.Multiple;
            ItemsSource = lines;
            Styles.Add(new Style(x => x.OfType<ListBoxItem>()) { Setters = { new Setter(PaddingProperty, new Thickness(0, 1)), new Setter(MinHeightProperty, 0.0) } });
            ItemTemplate = new FuncDataTemplate<Line>((l, _) =>
            {
                var t = new TextBlock { TextWrapping = TextWrapping.Wrap };
                if (l != null) foreach (var r in l.Runs) t.Inlines.Add(new Run(r.Text) { Foreground = Fonts.Brush(r.Color) });
                return t;
            });
            KeyDown += async (s, e) =>
            {
                if (e.Key != Key.C || (e.KeyModifiers & (KeyModifiers.Control | KeyModifiers.Meta)) == 0) return;
                var text = string.Join("\n", lines.Where(l => SelectedItems.Contains(l)).Select(l => string.Concat(l.Runs.Select(r => r.Text))));
                if (text != "" && TopLevel.GetTopLevel(this)?.Clipboard is { } cb) await cb.SetTextAsync(text);
            };
        }
        public void Sync()
        {
            var sv = Scroll as ScrollViewer;
            bool end = sv == null || sv.Offset.Y >= sv.Extent.Height - sv.Viewport.Height - 4;
            int gone = Math.Min(model.Dropped - dropped, lines.Count);
            dropped = model.Dropped;
            if (gone > 0) lines.RemoveRange(0, gone);
            int n = model.LineCount;
            // (the last line may have grown, and ends empty: not shown)
            var last = n > 0 && model.LineAt(n - 1).Length == 0 ? n - 1 : n;
            if (lines.Count > 0 && lines.Count <= last)
            {
                var r = model.LineAt(lines.Count - 1);
                if (r.Length != lines[lines.Count - 1].Runs.Length) lines[lines.Count - 1] = new Line { Runs = r };
            }
            if (last > lines.Count) lines.AddRange(Enumerable.Range(lines.Count, last - lines.Count).Select(i => new Line { Runs = model.LineAt(i) }).ToList());
            if (end && lines.Count > 0) Avalonia.Threading.Dispatcher.UIThread.Post(() => { if (lines.Count > 0) ScrollIntoView(lines.Count - 1); }, Avalonia.Threading.DispatcherPriority.Background);
        }
    }

    /// <summary>A list whose rows the launcher draws (the savegames).</summary>
    sealed class ListView : ScrollViewer
    {
        readonly WF.ListBox model;
        readonly Rows rows;
        protected override Type StyleKeyOverride => typeof(ScrollViewer);
        public ListView(WF.ListBox m)
        {
            model = m; rows = new Rows(m);
            Content = rows;
            HorizontalScrollBarVisibility = ScrollBarVisibility.Disabled;
        }
        public void Sync() { rows.InvalidateMeasure(); rows.InvalidateVisual(); }

        sealed class Rows : Control, ICustomHitTest
        {
            readonly WF.ListBox m;
            public Rows(WF.ListBox l) { m = l; Focusable = true; }
            public bool HitTest(Point p) => new Rect(Bounds.Size).Contains(p);
            protected override Size MeasureOverride(Size a) => new Size(0, m.Items.Count * m.ItemHeight);
            public override void Render(DrawingContext ctx)
            {
                var view = this.FindParent<ScrollViewer>();
                int first = view == null ? 0 : (int)(view.Offset.Y / m.ItemHeight), n = view == null ? m.Items.Count : (int)(view.Viewport.Height / m.ItemHeight) + 2;
                var g = new Canvas(ctx, Bounds.Size);
                for (int i = Math.Max(0, first - n); i < Math.Min(m.Items.Count, first + 2 * n); i++)
                {
                    var r = new System.Drawing.Rectangle(0, i * m.ItemHeight, (int)Bounds.Width, m.ItemHeight);
                    using (ctx.PushClip(new Rect(r.X, r.Y, r.Width, r.Height))) m.RaiseDrawItem(g, r, i);
                }
            }
            protected override void OnPointerPressed(PointerPressedEventArgs e)
            {
                base.OnPointerPressed(e);
                Focus();
                int i = (int)(e.GetPosition(this).Y / m.ItemHeight);
                if (i >= 0 && i < m.Items.Count) { m.SelectedIndex = i; InvalidateVisual(); }
                e.Handled = true;
            }
            protected override void OnKeyDown(KeyEventArgs e)
            {
                base.OnKeyDown(e);
                int i = m.SelectedIndex + (e.Key == Key.Down ? 1 : e.Key == Key.Up ? -1 : 0);
                if (i == m.SelectedIndex || i < 0 || i >= m.Items.Count) return;
                m.SelectedIndex = i; e.Handled = true;
                InvalidateVisual();
                this.BringIntoView(new Rect(0, i * m.ItemHeight, 1, m.ItemHeight));
            }
        }
    }

    static class Tree
    {
        public static T FindParent<T>(this StyledElement c) where T : class { for (var p = c.Parent; p != null; p = p.Parent) if (p is T t) return t; return null; }
    }
}
