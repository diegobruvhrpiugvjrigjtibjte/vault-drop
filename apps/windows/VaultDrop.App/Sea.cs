// The sea of bubbles: shows the picture made by the core and takes the files dropped on it.
using System.Text.Json.Nodes;
using System.Windows;
using System.Windows.Input;
using System.Windows.Media;

namespace VaultDrop;

sealed class Sea : FrameworkElement
{
    readonly Core core;
    string down = "";
    bool held, running;
    int files = 1;
    TimeSpan last;
    public Func<double> Bottom = () => 78;
    public Action<bool>? Dragging;
    public bool Slow;

    public Sea(Core core)
    {
        this.core = core;
        AllowDrop = true;
        ClipToBounds = true;
        MouseMove += (_, e) => { var id = core.At(e.GetPosition(this)); core.Hover(id); Cursor = id.Length > 0 ? Cursors.Hand : Cursors.Arrow; };
        MouseLeave += (_, _) => core.Hover("");
        MouseLeftButtonDown += (_, e) => { Keyboard.ClearFocus(); down = core.At(e.GetPosition(this)); };
        MouseLeftButtonUp += (_, e) => { var id = core.At(e.GetPosition(this)); if (id.Length > 0 && id == down) core.Send(new JsonObject { ["do"] = "tap", ["id"] = id }); down = ""; };
    }

    /// <summary>It moves only while somebody can see it, and not more than about 60 times a second; half of them behind another window or without a graphics card.</summary>
    public void Run(bool on)
    {
        if (on == running) return;
        running = on;
        if (on) CompositionTarget.Rendering += Tick; else CompositionTarget.Rendering -= Tick;
    }
    void Tick(object? _, EventArgs e)
    {
        var now = ((RenderingEventArgs)e).RenderingTime;
        if ((now - last).TotalMilliseconds < (!held && (Slow || RenderCapability.Tier >> 16 == 0) ? 30 : 14)) return;
        last = now;
        InvalidateVisual();
    }

    protected override void OnRender(DrawingContext c)
    {
        Color bg = Kit.Get("Bg").Color;
        byte Mix(byte a, double b) => (byte)(a * .95 + 255 * b * .05);
        c.DrawRectangle(new LinearGradientBrush(bg, Color.FromRgb(Mix(bg.R, .12), Mix(bg.G, .37), Mix(bg.B, 1)), 90), null, new Rect(RenderSize));
        double dpi = VisualTreeHelper.GetDpi(this).PixelsPerDip;
        Paint.Play(c, core.Frame(RenderSize, Bottom(), Kit.Dark, !SystemParameters.ClientAreaAnimation), (k, at, size, bold, width, colour) => Paint.Word(c, core.FrameText(k), at, size, bold, width, colour, dpi));
        if (held) c.DrawRectangle(null, new Pen(Kit.Get("Accent"), 3), new Rect(1.5, 1.5, Math.Max(0, ActualWidth - 3), Math.Max(0, ActualHeight - 3)));
    }

    // ------------------------------------------------------------------------- files held over the sea

    public void Take(UIElement stage)
    {
        stage.AllowDrop = true;
        stage.DragEnter += (_, e) => { files = (Paths(e.Data)?.Length).GetValueOrDefault(1); Over(e); };
        stage.DragOver += (_, e) => Over(e);
        stage.DragLeave += (_, e) => { var p = e.GetPosition(this); if (p.X <= 0 || p.Y <= 0 || p.X >= ActualWidth || p.Y >= ActualHeight) Let(); };
        stage.Drop += (_, e) =>
        {
            e.Handled = true;
            var p = e.GetPosition(this);
            core.Hold(true, p, files);
            var to = core.Hold(false, p, files);
            Let();
            if (Paths(e.Data) is { } all) Add(all, to);
        };
    }
    static string[]? Paths(IDataObject d) => d.GetDataPresent(DataFormats.FileDrop) ? d.GetData(DataFormats.FileDrop) as string[] : null;
    void Over(DragEventArgs e)
    {
        e.Handled = true;
        bool ok = e.Data.GetDataPresent(DataFormats.FileDrop);
        e.Effects = ok ? DragDropEffects.Copy : DragDropEffects.None;
        if (!ok) return;
        if (!held) { held = true; Dragging?.Invoke(true); }
        core.Hold(true, e.GetPosition(this), files);
    }
    void Let() { if (held) { held = false; Dragging?.Invoke(false); } core.Hold(false, default, 0); }
    public void Add(IEnumerable<string> paths, string to = "") => core.Send(new JsonObject { ["do"] = "add", ["paths"] = new JsonArray([.. paths.Select(x => (JsonNode)x)]), ["to"] = to });

    /// <summary>The first device found looking point by point, as a finger would: for the automatic tests.</summary>
    public string First()
    {
        for (double y = 20; y < ActualHeight; y += 12)
            for (double x = 10; x < ActualWidth; x += 12) { var id = core.At(new Point(x, y)); if (id.Length > 0 && id != "me") return id; }
        return "";
    }
}
