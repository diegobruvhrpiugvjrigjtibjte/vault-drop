// The pieces of the windows: texts, buttons, fields, with the colours of Vault Drop.
using System.Windows;
using System.Windows.Automation;
using System.Windows.Controls;
using System.Windows.Controls.Primitives;
using System.Windows.Input;
using System.Windows.Media;
using System.Windows.Media.Imaging;

namespace VaultDrop;

static class Kit
{
    public static readonly FontFamily Font = new("Segoe UI Variable Text, Segoe UI");
    static readonly string[] names = ["Bg", "Panel", "Soft", "Text", "Muted", "Accent", "AccentSoft", "Border", "Strong", "Ok", "Bad", "Warn"];
    static readonly string[] light = ["#ffffff", "#ffffff", "#f6f7f9", "#0b1220", "#566074", "#1f5eff", "#eaf0ff", "#e2e6ec", "#cfd5df", "#0f7b4f", "#c2352f", "#9a5b00"];
    static readonly string[] night = ["#0a0e16", "#101623", "#131a29", "#e9edf5", "#a3adbf", "#6d9aff", "#17233f", "#212b3e", "#33405a", "#45c48d", "#ff8a80", "#e8b45a"];
    public static bool Dark { get; private set; }

    public static Color Hex(string s) { try { return (Color)ColorConverter.ConvertFromString(s); } catch (FormatException) { return Colors.Gray; } }
    public static SolidColorBrush Brush(string s) => Paint.Solid(Hex(s));
    public static void Use(bool dark)
    {
        Dark = dark;
        for (int i = 0; i < names.Length; i++) Application.Current.Resources[names[i]] = Brush((dark ? night : light)[i]);
    }
    public static SolidColorBrush Get(string name) => (SolidColorBrush)Application.Current.Resources[name];
    static Style Style(string name) => (Style)Application.Current.FindResource(name);

    // ------------------------------------------------------------------------------------------ texts

    /// <summary>style: size (tiny 12, small 12.5, normal 14, name 16, title 19, code 25, big 26, digits 46), then strong, muted, good, bad.</summary>
    public static TextBlock Text(string s, string style, int lines = 0, bool center = false)
    {
        var t = new TextBlock { Text = s.Replace("Wi-Fi", "Wi\u2011Fi"), FontSize = 14, TextWrapping = lines == 1 ? TextWrapping.NoWrap : TextWrapping.Wrap };
        foreach (var w in style.Split(' '))
            switch (w)
            {
                case "tiny": t.FontSize = 12; break;
                case "small": t.FontSize = 12.5; break;
                case "name": t.FontSize = 16; t.FontWeight = FontWeights.SemiBold; break;
                case "title": t.FontSize = 19; t.FontWeight = FontWeights.Bold; break;
                case "code": t.FontSize = 25; t.FontWeight = FontWeights.Bold; break;
                case "big": t.FontSize = 26; t.FontWeight = FontWeights.Bold; break;
                case "digits": t.FontSize = 46; t.FontWeight = FontWeights.Bold; break;
                case "strong": t.FontWeight = FontWeights.SemiBold; break;
                case "muted": t.SetResourceReference(TextBlock.ForegroundProperty, "Muted"); break;
                case "good": t.SetResourceReference(TextBlock.ForegroundProperty, "Ok"); t.FontWeight = FontWeights.SemiBold; break;
                case "bad": t.SetResourceReference(TextBlock.ForegroundProperty, "Bad"); break;
            }
        if (lines > 0) { t.TextTrimming = TextTrimming.CharacterEllipsis; if (lines > 1) { t.LineHeight = Math.Ceiling(t.FontSize * 1.4); t.MaxHeight = t.LineHeight * lines; } else if (s.Length > 30) t.ToolTip = s; }
        if (center) { t.TextAlignment = TextAlignment.Center; t.HorizontalAlignment = HorizontalAlignment.Center; }
        return t;
    }

    // ------------------------------------------------------------------------------------ arrangements

    /// <summary>One below the other.</summary>
    public static StackPanel Column(double gap, params UIElement[] all) { var p = new Spaced { Gap = gap }; foreach (var x in all) p.Children.Add(x); return p; }
    /// <summary>One next to the other.</summary>
    public static StackPanel Line(double gap, params UIElement[] all) { var p = new Spaced { Gap = gap, Orientation = Orientation.Horizontal }; foreach (var x in all) p.Children.Add(x); return p; }
    public static Grid Beside(FrameworkElement? left, FrameworkElement middle, FrameworkElement? right, double gap = 12)
    {
        var g = new Grid();
        g.ColumnDefinitions.Add(new ColumnDefinition { Width = GridLength.Auto });
        g.ColumnDefinitions.Add(new ColumnDefinition());
        g.ColumnDefinitions.Add(new ColumnDefinition { Width = GridLength.Auto });
        if (left != null) { left.Margin = new Thickness(0, 0, gap, 0); g.Children.Add(left); }
        Grid.SetColumn(middle, 1);
        g.Children.Add(middle);
        if (right != null) { right.Margin = new Thickness(gap, 0, 0, 0); Grid.SetColumn(right, 2); g.Children.Add(right); }
        foreach (FrameworkElement x in g.Children) x.VerticalAlignment = VerticalAlignment.Center;
        return g;
    }
    public static Border Box(UIElement child, string back, string? edge, double radius, Thickness padding, double thick = 1)
    {
        var b = new Border { Child = child, CornerRadius = new CornerRadius(radius), Padding = padding };
        b.SetResourceReference(Border.BackgroundProperty, back);
        if (edge != null) { b.SetResourceReference(Border.BorderBrushProperty, edge); b.BorderThickness = new Thickness(thick); }
        return b;
    }
    public static StackPanel Names(IEnumerable<(string, string)> all) { var c = Column(7); foreach (var (name, size) in all) c.Children.Add(Beside(null, Text(name, "small", 1), Text(size, "tiny muted", 1))); return c; }

    // ---------------------------------------------------------------------------------------- buttons

    public static Button Button(string id, string label, string icon, string style, Action press)
    {
        bool only = style == "icon" || label.Length == 0;
        string colour = style == "primary" ? "White" : style == "danger" ? "Bad" : style == "icon" ? "Muted" : "Accent";
        var inside = Line(8);
        if (icon.Length > 0) inside.Children.Add(new Mark(icon, colour));
        if (!only) inside.Children.Add(new TextBlock { Text = label, TextWrapping = style == "cell" ? TextWrapping.Wrap : TextWrapping.NoWrap, VerticalAlignment = VerticalAlignment.Center, MaxWidth = style == "cell" ? 150 : double.PositiveInfinity });
        var b = new Button { Style = Style(style.Length == 0 ? "button" : style), Content = inside };
        if (only) b.ToolTip = label;
        Name(b, id, label);
        b.Click += (_, _) => press();
        return b;
    }
    public static ToggleButton Switch(string id, bool on, string label, Action<bool> change)
    {
        var t = new ToggleButton { Style = Style("switch"), IsChecked = on };
        Name(t, id, label);
        t.Checked += (_, _) => change(true);
        t.Unchecked += (_, _) => change(false);
        return t;
    }
    public static Button Colour(string id, string colour, bool on, string label, Action press)
    {
        var b = new Button { Style = Style("colour"), Content = new System.Windows.Shapes.Ellipse { Width = 28, Height = 28, Fill = Brush(colour) } };
        if (on) b.SetResourceReference(Control.BorderBrushProperty, "Text");
        Name(b, id, label);
        b.Click += (_, _) => press();
        return b;
    }
    public static ComboBox Select(string id, IEnumerable<(string, string)> options, string now, string label, Action<string> change)
    {
        var c = new ComboBox { Style = Style("select") };
        foreach (var (v, text) in options) { var i = new ComboBoxItem { Content = text, Tag = v, Style = Style("choice") }; c.Items.Add(i); if (v == now) c.SelectedItem = i; }
        Name(c, id, label);
        c.SelectionChanged += (_, _) => change((string)((ComboBoxItem)c.SelectedItem).Tag);
        return c;
    }

    /// <summary>The automatic tests and the programs that read the screen find each piece by its name.</summary>
    public static readonly Dictionary<string, WeakReference<FrameworkElement>> Named = [];
    public static void Name(FrameworkElement w, string id, string spoken) { Named[id] = new(w); AutomationProperties.SetAutomationId(w, id); AutomationProperties.SetName(w, spoken); }

    public static Entry Entry(string id, string value, string hint, string label, int max, bool secret = false, string? show = null, bool area = false) => new(id, value, hint, label, max, secret, show, area, Style(area ? "bare area" : "bare"));
}

/// <summary>A panel that leaves the same distance between its pieces, not before the first one.</summary>
sealed class Spaced : StackPanel
{
    public double Gap;
    protected override Size MeasureOverride(Size room)
    {
        bool first = true;
        foreach (UIElement x in Children)
        {
            if (x is not FrameworkElement e || e.Visibility == Visibility.Collapsed) continue;
            var m = e.Margin;
            e.Margin = Orientation == Orientation.Vertical ? new Thickness(m.Left, first ? 0 : Gap, m.Right, m.Bottom) : new Thickness(first ? 0 : Gap, m.Top, m.Right, m.Bottom);
            first = false;
        }
        return base.MeasureOverride(room);
    }
}

/// <summary>An icon of the core.</summary>
sealed class Mark : FrameworkElement
{
    readonly string icon, colour;
    public Mark(string icon, string colour, double size = 15) { this.icon = icon; this.colour = colour; Width = Height = size; IsHitTestVisible = false; VerticalAlignment = VerticalAlignment.Center; }
    protected override void OnRender(DrawingContext c) => Paint.Icon(c, icon, 0, 0, Width, colour == "White" ? Brushes.White : Kit.Get(colour));
}

/// <summary>A coloured circle with an icon, or with the small picture of a photo.</summary>
sealed class Sign : FrameworkElement
{
    readonly string icon; readonly Brush colour; readonly BitmapSource? picture;
    public Sign(string icon, Brush colour, double size, BitmapSource? picture = null) { this.icon = icon; this.colour = colour; this.picture = picture; Width = Height = size; }
    protected override void OnRender(DrawingContext c)
    {
        double s = Width;
        Brush fill = picture == null ? colour : new ImageBrush(picture) { Stretch = Stretch.UniformToFill };
        c.DrawEllipse(fill, null, new Point(s / 2, s / 2), s / 2, s / 2);
        if (picture == null) Paint.Icon(c, icon, s * .3, s * .3, s * .4, Brushes.White);
    }
}

sealed class Bar : FrameworkElement
{
    readonly Brush colour; double value;
    public Bar(Brush colour) { this.colour = colour; Height = 7; }
    public double Value { get => value; set { if (this.value == value) return; this.value = value; InvalidateVisual(); } }
    protected override void OnRender(DrawingContext c)
    {
        c.DrawRoundedRectangle(Kit.Get("Border"), null, new Rect(0, 0, ActualWidth, 7), 3.5, 3.5);
        double w = ActualWidth * Math.Clamp(value, 0, 1);
        if (w > 0) c.DrawRoundedRectangle(colour, null, new Rect(0, 0, Math.Max(7, w), 7), 3.5, 3.5);
    }
}

sealed class Code : FrameworkElement
{
    readonly int n; readonly string cells;
    public Code(int n, string cells) { this.n = n; this.cells = cells; Width = Height = 224; SnapsToDevicePixels = true; RenderOptions.SetEdgeMode(this, EdgeMode.Aliased); }
    protected override void OnRender(DrawingContext c)
    {
        c.DrawRectangle(Brushes.White, null, new Rect(0, 0, Width, Height));
        if (n < 1 || cells.Length < n * n) return;
        double z = Math.Floor((Width - 20) / n), o = Math.Floor((Width - z * n) / 2);
        var ink = Kit.Brush("#0b1220");
        for (int y = 0; y < n; y++)
            for (int x = 0; x < n; x++)
            {
                int from = x;
                while (x < n && cells[y * n + x] == '1') x++;
                if (x > from) c.DrawRectangle(ink, null, new Rect(o + from * z, o + y * z, (x - from) * z, z));
            }
    }
}

/// <summary>A field: one line, a password that can be shown, or a large text.</summary>
sealed class Entry : Border
{
    readonly TextBox text = new();
    readonly PasswordBox? hidden;
    readonly TextBlock hint;
    bool wrong, quiet;
    public event Action? Changed, Enter;

    public Entry(string id, string value, string hintText, string label, int max, bool secret, string? show, bool area, Style bare)
    {
        CornerRadius = new CornerRadius(8);
        BorderThickness = new Thickness(1);
        Padding = new Thickness(area ? 8 : 10, area ? 6 : 0, area ? 4 : 6, area ? 6 : 0);
        MinHeight = 38;
        Cursor = Cursors.IBeam;
        SetResourceReference(BackgroundProperty, "Panel");
        hint = new TextBlock { Text = hintText, FontSize = 14, IsHitTestVisible = false, VerticalAlignment = area ? VerticalAlignment.Top : VerticalAlignment.Center, TextTrimming = TextTrimming.CharacterEllipsis, Margin = new Thickness(2, 0, 0, 0) };
        hint.SetResourceReference(TextBlock.ForegroundProperty, "Muted");
        text.Style = bare;
        text.MaxLength = max;
        text.SetResourceReference(TextBoxBase.CaretBrushProperty, "Text");
        text.VerticalAlignment = area ? VerticalAlignment.Stretch : VerticalAlignment.Center;
        if (area) { text.AcceptsReturn = true; text.TextWrapping = TextWrapping.Wrap; text.VerticalScrollBarVisibility = ScrollBarVisibility.Auto; Height = 150; }
        text.Text = value;
        var g = new Grid();
        g.ColumnDefinitions.Add(new ColumnDefinition());
        g.ColumnDefinitions.Add(new ColumnDefinition { Width = GridLength.Auto });
        g.Children.Add(hint);
        g.Children.Add(text);
        if (secret)
        {
            hidden = new PasswordBox { Style = bare, MaxLength = max, Password = value, VerticalAlignment = VerticalAlignment.Center };
            hidden.SetResourceReference(PasswordBox.CaretBrushProperty, "Text");
            AutomationProperties.SetName(hidden, label);
            text.Visibility = Visibility.Collapsed;
            hidden.PasswordChanged += (_, _) => { if (!quiet) { quiet = true; text.Text = hidden.Password; quiet = false; Said(); } };
            g.Children.Add(hidden);
            if (!string.IsNullOrEmpty(show))
            {
                var eye = Kit.Button(id + ".show", show, "eye", "icon", () => { bool open = text.Visibility == Visibility.Visible; text.Visibility = open ? Visibility.Collapsed : Visibility.Visible; hidden.Visibility = open ? Visibility.Visible : Visibility.Collapsed; Take(); });
                eye.Cursor = Cursors.Hand;
                Grid.SetColumn(eye, 1);
                g.Children.Add(eye);
            }
        }
        Child = g;
        text.TextChanged += (_, _) => { if (quiet) return; if (hidden != null) { quiet = true; hidden.Password = text.Text; quiet = false; } Said(); };
        text.IsKeyboardFocusWithinChanged += (_, _) => Look();
        if (hidden != null) hidden.IsKeyboardFocusWithinChanged += (_, _) => Look();
        PreviewKeyDown += (_, e) => { if (e.Key == Key.Enter && !area && Enter != null && e.OriginalSource is not System.Windows.Controls.Button) { e.Handled = true; Enter(); } };
        MouseLeftButtonDown += (_, _) => Take();
        Kit.Name(this, id, label);
        AutomationProperties.SetName(text, label);
        Look();
        hint.Visibility = value.Length == 0 ? Visibility.Visible : Visibility.Hidden;
    }
    void Said() { hint.Visibility = Value.Length == 0 ? Visibility.Visible : Visibility.Hidden; Wrong = false; Changed?.Invoke(); }
    void Look()
    {
        bool on = Writing;
        SetResourceReference(BorderBrushProperty, wrong ? "Bad" : on ? "Accent" : "Strong");
    }
    public string Value { get => hidden != null && hidden.Visibility == Visibility.Visible ? hidden.Password : text.Text; set { if (hidden != null) hidden.Password = value; else text.Text = value; } }
    public bool Wrong { get => wrong; set { wrong = value; Look(); } }
    public bool Writing => text.IsKeyboardFocusWithin || hidden is { IsKeyboardFocusWithin: true };
    public void Take()
    {
        if (hidden is { Visibility: Visibility.Visible }) {
            hidden.Focus();  // at the end of what is written: WPF has no public way for this field
            try { typeof(PasswordBox).GetMethod("Select", System.Reflection.BindingFlags.Instance | System.Reflection.BindingFlags.NonPublic)?.Invoke(hidden, [hidden.Password.Length, 0]); } catch (Exception) { /* at the beginning */ }
        }
        else { text.Focus(); text.CaretIndex = text.Text.Length; }
    }
}
