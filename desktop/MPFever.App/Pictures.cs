using System;
using SkiaSharp;

namespace MPFever.App
{
    /// <summary>The picture of a server's world, made without a window.</summary>
    static class Pictures
    {
        public static void Register() { WorldPictures.Shows = Shows; WorldPictures.Make = Make; }

        static bool Shows(byte[] jpg)
        {
            using (var b = SKBitmap.Decode(jpg))
            {
                if (b == null) return false;
                int bright = 0;
                for (int i = 1; i < 10; i++) for (int j = 1; j < 10; j++) { var c = b.GetPixel(b.Width * i / 10, b.Height * j / 10); if (c.Red + c.Green + c.Blue > 60) bright++; }
                return bright >= 8;
            }
        }

        static byte[] Make(string name, string world)
        {
            using (var s = SKSurface.Create(new SKImageInfo(1280, 720)))
            using (var paint = new SKPaint { IsAntialias = true })
            using (var big = new SKFont(SKTypeface.FromFamilyName(null, SKFontStyle.Bold), 72))
            using (var small = new SKFont(SKTypeface.FromFamilyName(null), 37))
            {
                using (var sh = SKShader.CreateLinearGradient(new SKPoint(0, 0), new SKPoint(0, 720), new[] { new SKColor(28, 38, 56), new SKColor(12, 16, 24) }, SKShaderTileMode.Clamp)) { paint.Shader = sh; s.Canvas.DrawRect(0, 0, 1280, 720, paint); }
                paint.Shader = null;
                paint.Color = new SKColor(240, 160, 48); s.Canvas.DrawText("MPFever", 80, 300, big, paint);
                paint.Color = new SKColor(230, 230, 230); s.Canvas.DrawText(name, 84, 375, small, paint); s.Canvas.DrawText(world, 84, 425, small, paint);
                using (var img = s.Snapshot()) using (var d = img.Encode(SKEncodedImageFormat.Jpeg, 90)) return d.ToArray();
            }
        }
    }
}
