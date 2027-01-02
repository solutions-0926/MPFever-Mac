// The few System.Drawing types the launcher's window uses, for the cross-platform launcher (Linux, macOS): plain data and an
// abstract drawing surface. System.Drawing.Common only works on Windows since .NET 7; colours, points and rectangles come from
// the runtime (System.Drawing.Primitives). The Avalonia program (desktop/MPFever.App) implements Graphics; without a window
// (the dedicated server, the tests) nothing is ever drawn.
using System;
using System.Collections.Generic;
using System.IO;
using System.Windows.Forms;

namespace System.Drawing
{
    [Flags] public enum FontStyle { Regular = 0, Bold = 1, Italic = 2, Underline = 4, Strikeout = 8 }

    [Flags]
    public enum ContentAlignment
    {
        TopLeft = 1, TopCenter = 2, TopRight = 4, MiddleLeft = 16, MiddleCenter = 32, MiddleRight = 64,
        BottomLeft = 256, BottomCenter = 512, BottomRight = 1024
    }

    public sealed class FontFamily
    {
        public string Name { get; }
        public FontFamily(string name) { Name = name; }
        public static readonly FontFamily GenericSansSerif = new FontFamily("sans-serif");
    }

    /// <summary>A font by name and size in points. The names are the Windows launcher's: the window maps them to a font of this system.</summary>
    public sealed class Font : IDisposable
    {
        public string Name { get; }
        public float Size { get; }
        public FontStyle Style { get; }
        public bool Bold => (Style & FontStyle.Bold) != 0;
        public bool Underline => (Style & FontStyle.Underline) != 0;
        public bool Italic => (Style & FontStyle.Italic) != 0;
        /// <summary>The size in pixels at 96 dpi (the window scales by itself on a dense screen).</summary>
        public float Pixels => Size * 96f / 72f;
        public int Height => (int)Math.Ceiling(Pixels * 1.33f);
        public Font(string name, float size, FontStyle style = FontStyle.Regular) { Name = name; Size = size; Style = style; }
        public Font(FontFamily family, float size, FontStyle style = FontStyle.Regular) : this(family.Name, size, style) { }
        public void Dispose() { }
    }

    public abstract class Brush : IDisposable { public void Dispose() { } }

    public sealed class SolidBrush : Brush
    {
        public Color Color { get; }
        public SolidBrush(Color c) { Color = c; }
    }

    public sealed class Pen : IDisposable
    {
        public Color Color { get; }
        public float Width { get; }
        public Pen(Color c, float width = 1f) { Color = c; Width = width; }
        public void Dispose() { }
    }

    public class Image : IDisposable
    {
        /// <summary>The picture's file as read (JPEG, PNG): decoded by the window.</summary>
        public byte[] Encoded { get; protected set; }
        public static Image FromStream(Stream s)
        {
            using (var ms = new MemoryStream()) { s.CopyTo(ms); return new Image { Encoded = ms.ToArray() }; }
        }
        public void Dispose() { }
    }

    public sealed class Bitmap : Image
    {
        public int Width { get; }
        public int Height { get; }
        public Bitmap(int w, int h) { Width = w; Height = h; }
        public Bitmap(Image src) { Encoded = src.Encoded; }
        /// <summary>Set by the window when it draws itself into this bitmap (DrawToBitmap): a PNG.</summary>
        internal void SetPng(byte[] png) { Encoded = png; }
        public void Save(string path, Imaging.ImageFormat format)
        {
            if (Encoded == null) throw new InvalidOperationException("nothing was drawn: no window");
            File.WriteAllBytes(path, Encoded);
        }
    }

    public sealed class Icon
    {
        public int Width => 0;
        public static Icon ExtractAssociatedIcon(string path) => null;
    }

    /// <summary>What a control draws on.</summary>
    public abstract class Graphics : IDisposable
    {
        public float DpiX => 96f;
        public Drawing2D.SmoothingMode SmoothingMode { get; set; }
        public static Graphics FromHwnd(IntPtr h) => new NoGraphics();
        public abstract void Clear(Color c);
        public abstract void FillPath(Brush b, Drawing2D.GraphicsPath p);
        public abstract void DrawPath(Pen pen, Drawing2D.GraphicsPath p);
        public abstract void FillEllipse(Brush b, float x, float y, float w, float h);
        public abstract void DrawEllipse(Pen pen, float x, float y, float w, float h);
        public abstract void DrawLine(Pen pen, float x1, float y1, float x2, float y2);
        public abstract void FillRectangle(Brush b, float x, float y, float w, float h);
        public abstract void DrawText(string text, Font f, Rectangle r, Color c, TextFormatFlags flags);
        public void FillRectangle(Brush b, Rectangle r) => FillRectangle(b, r.X, r.Y, r.Width, r.Height);
        public void FillEllipse(Brush b, Rectangle r) => FillEllipse(b, r.X, r.Y, r.Width, r.Height);
        public void DrawLines(Pen pen, PointF[] pts) { for (int i = 1; i < pts.Length; i++) DrawLine(pen, pts[i - 1].X, pts[i - 1].Y, pts[i].X, pts[i].Y); }
        public void Dispose() { }

        sealed class NoGraphics : Graphics
        {
            public override void Clear(Color c) { }
            public override void FillPath(Brush b, Drawing2D.GraphicsPath p) { }
            public override void DrawPath(Pen pen, Drawing2D.GraphicsPath p) { }
            public override void FillEllipse(Brush b, float x, float y, float w, float h) { }
            public override void DrawEllipse(Pen pen, float x, float y, float w, float h) { }
            public override void DrawLine(Pen pen, float x1, float y1, float x2, float y2) { }
            public override void FillRectangle(Brush b, float x, float y, float w, float h) { }
            public override void DrawText(string text, Font f, Rectangle r, Color c, TextFormatFlags flags) { }
        }
    }
}

namespace System.Drawing.Imaging
{
    public sealed class ImageFormat { public static readonly ImageFormat Png = new ImageFormat(); }
}

namespace System.Drawing.Drawing2D
{
    public enum SmoothingMode { Default, AntiAlias }

    public sealed class LinearGradientBrush : Brush
    {
        public RectangleF Rect { get; }
        public Color From { get; }
        public Color To { get; }
        public LinearGradientBrush(Rectangle r, Color from, Color to, float angle) { Rect = r; From = from; To = to; }
    }

    /// <summary>The launcher only makes rounded rectangles (Theme.Round): four arcs, or one rectangle. The path keeps the
    /// rectangle around its figures and the corners' radius.</summary>
    public sealed class GraphicsPath : IDisposable
    {
        public RectangleF Bounds { get; private set; } = RectangleF.Empty;
        public float Radius { get; private set; }
        void Add(RectangleF r) => Bounds = Bounds.IsEmpty ? r : RectangleF.Union(Bounds, r);
        public void AddRectangle(RectangleF r) => Add(r);
        public void AddArc(float x, float y, float w, float h, float start, float sweep) { Add(new RectangleF(x, y, w, h)); Radius = w / 2; }
        public void CloseFigure() { }
        public void Dispose() { }
    }
}
