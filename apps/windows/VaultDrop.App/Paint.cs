// Carries out the drawing orders of the core: the list is explained in apps/README.md.
using System.Globalization;
using System.Windows;
using System.Windows.Media;

namespace VaultDrop;

static class Paint
{
    public delegate void Write(int text, Point at, double size, bool bold, double width, Color colour);

    static byte Byte(float v) => (byte)Math.Clamp(v * 255 + .5f, 0, 255);
    public static Color Rgba(float r, float g, float b, float a) => Color.FromArgb(Byte(a), Byte(r), Byte(g), Byte(b));
    public static SolidColorBrush Solid(Color c) { var b = new SolidColorBrush(c); b.Freeze(); return b; }

    /// <summary>How many numbers each order takes, itself included.</summary>
    static int Length(ReadOnlySpan<float> v, int i) => (int)v[i] switch { 1 or 6 or 10 or 11 => 1, 2 or 3 => 3, 4 or 7 => 5, 5 => 7, 8 => 6, 9 => 8 + (int)v[i + 7] * 5, 12 => 11, _ => throw new InvalidOperationException("order") };

    /// <summary>The path written between two places of the list. WPF wants to know at the start of a figure if it will be closed.</summary>
    static Geometry Path(ReadOnlySpan<float> v, int from, int to)
    {
        var g = new StreamGeometry { FillRule = FillRule.Nonzero };
        using (var c = g.Open())
        {
            Point start = default;
            bool open = false;
            for (int i = from; i < to; i += Length(v, i))
            {
                int k = (int)v[i];
                if (k == 6) { open = false; continue; }
                if (k is < 2 or > 5) continue;
                if (k == 2 || !open)
                {
                    bool closed = false;
                    for (int n = k == 2 ? i + 3 : i; n < to && v[n] != 2; n += Length(v, n)) if (v[n] == 6) { closed = true; break; }
                    if (k == 2) start = new Point(v[i + 1], v[i + 2]);
                    c.BeginFigure(start, true, closed);
                    open = true;
                    if (k == 2) continue;
                }
                if (k == 3) c.LineTo(new Point(v[i + 1], v[i + 2]), true, true);
                else if (k == 4) c.QuadraticBezierTo(new Point(v[i + 1], v[i + 2]), new Point(v[i + 3], v[i + 4]), true, true);
                else c.BezierTo(new Point(v[i + 1], v[i + 2]), new Point(v[i + 3], v[i + 4]), new Point(v[i + 5], v[i + 6]), true, true);
            }
        }
        g.Freeze();
        return g;
    }

    /// <summary>A gradient between two circles. WPF has one circle and a point inside it: the first circle becomes the part of the stops before it.</summary>
    static Brush? Radial(ReadOnlySpan<float> a)
    {
        double x0 = a[0], y0 = a[1], r0 = Math.Max(0, a[2]), x1 = a[3], y1 = a[4], r1 = a[5];
        if (r1 <= 0) return null;
        double dx = x0 - x1, dy = y0 - y1, far = Math.Sqrt(dx * dx + dy * dy);
        if (far > r1 * .98) { dx *= r1 * .98 / far; dy *= r1 * .98 / far; }
        var b = new RadialGradientBrush { MappingMode = BrushMappingMode.Absolute, Center = new Point(x1, y1), GradientOrigin = new Point(x1 + dx, y1 + dy), RadiusX = r1, RadiusY = r1 };
        for (int k = 0; k < (int)a[6]; k++) { var s = a.Slice(7 + k * 5, 5); b.GradientStops.Add(new GradientStop(Rgba(s[1], s[2], s[3], s[4]), (r0 + s[0] * (r1 - r0)) / r1)); }
        b.Freeze();
        return b;
    }

    public static void Play(DrawingContext c, ReadOnlySpan<float> v, Write? write = null, Brush? only = null)
    {
        int from = 0, clips = 0;
        Geometry? path = null;
        for (int i = 0; i < v.Length; i += Length(v, i))
        {
            var a = v[(i + 1)..];
            int k = (int)v[i];
            if (k == 1) { from = i + 1; path = null; }
            else if (k is >= 2 and <= 6) path = null;
            else if (k == 7) c.DrawGeometry(only ?? Solid(Rgba(a[0], a[1], a[2], a[3])), null, path ??= Path(v, from, i));
            else if (k == 8)
            {
                var p = new Pen(only ?? Solid(Rgba(a[1], a[2], a[3], a[4])), a[0]) { StartLineCap = PenLineCap.Round, EndLineCap = PenLineCap.Round, LineJoin = PenLineJoin.Round };
                p.Freeze();
                c.DrawGeometry(null, p, path ??= Path(v, from, i));
            }
            else if (k == 9) { if (Radial(a) is { } b) c.DrawGeometry(b, null, path ??= Path(v, from, i)); }
            else if (k == 10) { c.PushClip(path ??= Path(v, from, i)); clips++; }
            else if (k == 11) { if (clips > 0) { c.Pop(); clips--; } }
            else if (k == 12) write?.Invoke((int)a[0], new Point(a[1], a[2]), a[3], a[4] > 0, a[5], Rgba(a[6], a[7], a[8], a[9]));
        }
        while (clips-- > 0) c.Pop();
    }

    /// <summary>An icon, in the colour that is asked for at the moment of drawing.</summary>
    public static void Icon(DrawingContext c, string name, double x, double y, double size, Brush colour)
    {
        c.PushTransform(new TranslateTransform(x, y));
        Play(c, Core.Icon(name, size), null, colour);
        c.Pop();
    }

    static readonly Typeface medium = new(Kit.Font, FontStyles.Normal, FontWeights.Medium, FontStretches.Normal), bolder = new(Kit.Font, FontStyles.Normal, FontWeights.SemiBold, FontStretches.Normal);
    static readonly Dictionary<(string, double, bool, double, Color, double), FormattedText> words = [];
    public static void Word(DrawingContext c, string s, Point at, double size, bool bold, double width, Color colour, double dpi)
    {
        var key = (s, size, bold, width, colour, dpi);
        if (!words.TryGetValue(key, out var t))
        {
            if (words.Count > 300) words.Clear();
            t = new FormattedText(s, CultureInfo.CurrentUICulture, FlowDirection.LeftToRight, bold ? bolder : medium, size, Solid(colour), dpi) { MaxLineCount = 1, Trimming = TextTrimming.CharacterEllipsis };
            if (width > 0 && t.WidthIncludingTrailingWhitespace > width) t.MaxTextWidth = width;
            words[key] = t;
        }
        c.DrawText(t, new Point(at.X - t.Width / 2, at.Y - t.Height / 2));
    }
}
