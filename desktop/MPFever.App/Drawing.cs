using System;
using System.Collections.Concurrent;
using System.Globalization;
using Avalonia;
using Avalonia.Media;
using SD = System.Drawing;
using WF = System.Windows.Forms;

namespace MPFever.App
{
    /// <summary>The launcher's fonts and texts with Avalonia's: the interface in Inter (shipped, the same everywhere), what it
    /// lacks (Japanese, Korean, Chinese, symbols) in this system's fonts, the log in this system's fixed-width font.</summary>
    static class Fonts
    {
        static readonly FontFamily ui = new FontFamily("fonts:Inter#Inter, $Default"), mono = new FontFamily("Cascadia Mono, DejaVu Sans Mono, Menlo, Liberation Mono, Noto Sans Mono, monospace");
        static readonly ConcurrentDictionary<(string, SD.FontStyle), Typeface> cache = new ConcurrentDictionary<(string, SD.FontStyle), Typeface>();

        /// <summary>Inter is some 7 % wider than Segoe UI, for which the launcher's buttons and columns are measured.</summary>
        public static double Px(SD.Font f) => f.Pixels * (Family(f) == ui ? 0.94 : 1);
        public static FontFamily Family(SD.Font f) => f.Name.Contains("Mono") || f.Name == "Consolas" ? mono : ui;
        public static FontWeight Weight(SD.Font f) => f.Bold ? FontWeight.Bold : f.Name.Contains("Semibold") ? FontWeight.SemiBold : FontWeight.Normal;
        public static Typeface Face(SD.Font f) => cache.GetOrAdd((f.Name, f.Style), _ => new Typeface(Family(f), f.Italic ? FontStyle.Italic : FontStyle.Normal, Weight(f)));

        public static FormattedText Text(string s, SD.Font f, IBrush b, double width, bool single, bool ellipsis)
        {
            var t = new FormattedText((s ?? "").Replace("&&", "&"), CultureInfo.CurrentUICulture, FlowDirection.LeftToRight, Face(f), Px(f), b);
            if (width > 0) t.MaxTextWidth = width;
            if (single) t.MaxLineCount = 1;
            t.Trimming = ellipsis ? TextTrimming.CharacterEllipsis : TextTrimming.None;
            if (f.Underline) t.SetTextDecorations(TextDecorations.Underline);
            return t;
        }
        public static Color Of(SD.Color c) => Color.FromArgb(c.A, c.R, c.G, c.B);
        public static IBrush Brush(SD.Color c) => new Avalonia.Media.Immutable.ImmutableSolidColorBrush(Of(c));
    }

    /// <summary>Draws what a control of the launcher draws of itself.</summary>
    sealed class Canvas : SD.Graphics
    {
        readonly DrawingContext ctx;
        readonly Size size;
        public Canvas(DrawingContext c, Size s) { ctx = c; size = s; }

        static IBrush B(SD.Brush b)
        {
            if (b is SD.SolidBrush s) return Fonts.Brush(s.Color);
            if (b is SD.Drawing2D.LinearGradientBrush g)
                return new LinearGradientBrush
                {
                    StartPoint = new RelativePoint(0, 0, RelativeUnit.Relative), EndPoint = new RelativePoint(1, 1, RelativeUnit.Relative),
                    GradientStops = { new GradientStop(Fonts.Of(g.From), 0), new GradientStop(Fonts.Of(g.To), 1) },
                };
            return Brushes.Transparent;
        }
        static Pen P(SD.Pen p) => new Pen(Fonts.Brush(p.Color), p.Width, lineCap: PenLineCap.Round);
        static Rect R(SD.RectangleF r) => new Rect(r.X, r.Y, r.Width, r.Height);

        // (the parent's colour behind rounded corners: what is under this control is drawn already)
        public override void Clear(SD.Color c) { if (c.A > 0) ctx.FillRectangle(Fonts.Brush(c), new Rect(size)); }
        public override void FillPath(SD.Brush b, SD.Drawing2D.GraphicsPath p) => ctx.DrawRectangle(B(b), null, R(p.Bounds), p.Radius, p.Radius);
        public override void DrawPath(SD.Pen pen, SD.Drawing2D.GraphicsPath p) => ctx.DrawRectangle(null, P(pen), R(p.Bounds), p.Radius, p.Radius);
        public override void FillEllipse(SD.Brush b, float x, float y, float w, float h) => ctx.DrawEllipse(B(b), null, new Rect(x, y, w, h));
        public override void DrawEllipse(SD.Pen pen, float x, float y, float w, float h) => ctx.DrawEllipse(null, P(pen), new Rect(x, y, w, h));
        public override void DrawLine(SD.Pen pen, float x1, float y1, float x2, float y2) => ctx.DrawLine(P(pen), new Point(x1, y1), new Point(x2, y2));
        public override void FillRectangle(SD.Brush b, float x, float y, float w, float h) => ctx.FillRectangle(B(b), new Rect(x, y, w, h));
        public override void DrawText(string text, SD.Font f, SD.Rectangle r, SD.Color c, WF.TextFormatFlags flags)
        {
            if (string.IsNullOrEmpty(text) || r.Width <= 0) return;
            bool single = (flags & WF.TextFormatFlags.SingleLine) != 0;
            var t = Fonts.Text(text, f, Fonts.Brush(c), r.Width, single, (flags & WF.TextFormatFlags.EndEllipsis) != 0);
            double w = Math.Min(t.WidthIncludingTrailingWhitespace, r.Width), x = r.X, y = r.Y;
            if ((flags & WF.TextFormatFlags.HorizontalCenter) != 0) { t.TextAlignment = TextAlignment.Center; }
            else if ((flags & WF.TextFormatFlags.Right) != 0) { t.TextAlignment = TextAlignment.Right; }
            if ((flags & WF.TextFormatFlags.VerticalCenter) != 0) y += (r.Height - t.Height) / 2;
            ctx.DrawText(t, new Point(x, y));
        }
    }
}
