// Start and end of the app. Only one is open at a time: the others give it their files and close.
using System.IO;
using System.IO.Pipes;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Text;
using System.Text.Json.Nodes;
using System.Windows;
using System.Windows.Controls.Primitives;
using System.Windows.Media;
using System.Windows.Media.Imaging;

namespace VaultDrop;

static class Program
{
    const string Single = "VaultDrop-76c1f0d2";
    static StreamWriter? say;
    public static void Say(string line) => say?.WriteLine(line);
    [DllImport("user32.dll")] static extern bool AllowSetForegroundWindow(int process);

    [STAThread]
    public static int Main(string[] args)
    {
        bool drive = args.Contains("--drive");
        if (drive || args.Contains("--version")) say = new StreamWriter(Console.OpenStandardOutput(), new UTF8Encoding(false)) { AutoFlush = true, NewLine = "\n" };
        if (args.Contains("--version")) { Say("Vault Drop " + (Assembly.GetExecutingAssembly().GetName().Version?.ToString(3) ?? "")); return 0; }
        var files = args.Where(a => !a.StartsWith("--")).Select(Path.GetFullPath).ToArray();

        using var only = new Mutex(true, @"Local\" + Single, out bool mine);
        if (!mine && !drive) return Hand(files) ? 0 : 1;

        string home = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "Vault Drop"), down = Path.Combine(WinSystem.Downloads(), "Vault Drop");
        var setup = new JsonObject { ["kind"] = "laptop" };
        if (drive)
        {
            if (Environment.GetEnvironmentVariable("VAULT_DROP_DIR") is { Length: > 0 } d) { home = d; down = Path.Combine(d, "downloads"); }
            if (Environment.GetEnvironmentVariable("VAULT_DROP_SERVER") is { Length: > 0 } s) setup["server"] = s;
            if (Environment.GetEnvironmentVariable("VAULT_DROP_ORIGIN") is { Length: > 0 } o) setup["origin"] = o;
        }
        setup["data"] = Path.Combine(home, "data");
        setup["cache"] = Path.Combine(home, "cache");
        setup["downloads"] = down;

        var app = new Application { ShutdownMode = ShutdownMode.OnMainWindowClose };
        app.Resources = (ResourceDictionary)Application.LoadComponent(new Uri("/VaultDrop;component/Styles.xaml", UriKind.Relative));
        Kit.Use(WinSystem.WantsDark());
        MainWindow window;
        try { Directory.CreateDirectory(Path.Combine(home, "data")); Directory.CreateDirectory(Path.Combine(home, "cache")); window = new MainWindow(setup, drive); }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException or DllNotFoundException)
        {
            if (drive) { Console.Error.WriteLine(e); return 1; }
            MessageBox.Show("Vault Drop cannot start: its folder cannot be written, or the antivirus has stopped one of its files.\n\nVault Drop non parte: non può scrivere nella sua cartella, oppure l’antivirus ha fermato un suo file.\n\n" + home + "\n" + e.Message, "Vault Drop", MessageBoxButton.OK, MessageBoxImage.Error);
            return 1;
        }
        app.MainWindow = window;
        window.Show();
        window.AddFiles(files);
        if (drive) { app.DispatcherUnhandledException += (_, e) => Console.Error.WriteLine(e.Exception); window.Send(new JsonObject { ["do"] = "resend" }); new Thread(() => Driven(window)) { IsBackground = true }.Start(); }
        else new Thread(() => Receive(window)) { IsBackground = true }.Start();
        return app.Run();
    }

    // ------------------------------------------------------------------------------- one app at a time

    static bool Hand(string[] files)
    {
        try
        {
            using var p = new NamedPipeClientStream(".", Single, PipeDirection.Out, PipeOptions.CurrentUserOnly);
            p.Connect(20000);  // the first one can still be starting
            AllowSetForegroundWindow(-1);
            p.Write(Encoding.UTF8.GetBytes(string.Join('\n', files)));
            return true;
        }
        catch (Exception) { return false; }
    }
    static void Receive(MainWindow window)
    {
        while (true)
            try
            {
                using var p = new NamedPipeServerStream(Single, PipeDirection.In, NamedPipeServerStream.MaxAllowedServerInstances, PipeTransmissionMode.Byte, PipeOptions.CurrentUserOnly);
                p.WaitForConnection();
                using var r = new StreamReader(p, Encoding.UTF8);
                var files = r.ReadToEnd().Split('\n', StringSplitOptions.RemoveEmptyEntries);
                window.Dispatcher.BeginInvoke(() => { WinSystem.Front(window); window.AddFiles(files); });
            }
            catch (IOException) { Thread.Sleep(200); }
    }

    // ------------------------------------------------------------------------- for the automatic tests

    /// <summary>With --drive the app reads commands from the standard input, one JSON per line, and prints every event:
    /// press a button, write in a field, take a picture of its own window. Nothing else can use it.</summary>
    static void Driven(MainWindow window)
    {
        using var r = new StreamReader(Console.OpenStandardInput(), new UTF8Encoding(false));
        while (r.ReadLine() is { } line) window.Dispatcher.BeginInvoke(() => One(window, line));
        window.Dispatcher.BeginInvoke(window.Close);
    }
    static T? Find<T>(MainWindow window, string id) where T : class => Kit.Named.TryGetValue(id, out var w) && w.TryGetTarget(out var e) && PresentationSource.FromVisual(e) != null ? e as T : null;
    static void One(MainWindow window, string line)
    {
        if (window.Drawing) { Say("{\"ev\":\"inside\"}"); window.Dispatcher.BeginInvoke(System.Windows.Threading.DispatcherPriority.Background, () => One(window, line)); return; }
        if (JsonNode.Parse(line) is not JsonObject m) return;
        var all = window.Whole;
        if (m.ContainsKey("press"))
        {
            var b = Find<ButtonBase>(window, m.Str("press"));
            if (b is ToggleButton t) t.IsChecked = t.IsChecked != true; else if (b is { IsEnabled: true }) b.RaiseEvent(new RoutedEventArgs(ButtonBase.ClickEvent));
            Say(new JsonObject { ["ev"] = "pressed", ["id"] = m.Str("press"), ["ok"] = b is { IsEnabled: true }, ["why"] = b != null ? "off" : !Kit.Named.TryGetValue(m.Str("press"), out var w) ? "never made" : w.TryGetTarget(out _) ? "not in the window" : "gone" }.ToJsonString());
        }
        else if (m.ContainsKey("write"))
        {
            var e = Find<Entry>(window, m.Str("write"));
            if (e != null) { e.Take(); e.Value = m.Str("value"); }
            Say(new JsonObject { ["ev"] = "written", ["id"] = m.Str("write"), ["ok"] = e != null }.ToJsonString());
        }
        else if (m.ContainsKey("tap"))
        {
            var id = window.Water.First();
            if (id.Length > 0) window.Send(new JsonObject { ["do"] = "tap", ["id"] = id });
            Say(new JsonObject { ["ev"] = "tapped", ["ok"] = id.Length > 0 }.ToJsonString());
        }
        else if (m.ContainsKey("shot"))
        {
            all.UpdateLayout();
            var b = new RenderTargetBitmap((int)all.ActualWidth, (int)all.ActualHeight, 96, 96, PixelFormats.Pbgra32);
            b.Render(all);
            var png = new PngBitmapEncoder();
            png.Frames.Add(BitmapFrame.Create(b));
            using (var f = File.Create(m.Str("shot"))) png.Save(f);
            Say(new JsonObject { ["ev"] = "shot", ["path"] = m.Str("shot") }.ToJsonString());
        }
        else if (m["size"] is JsonArray z)
        {
            window.MinWidth = window.MinHeight = 0;
            window.Width = z[0]!.GetValue<double>() + window.ActualWidth - all.ActualWidth;
            window.Height = z[1]!.GetValue<double>() + window.ActualHeight - all.ActualHeight;
            Say("{\"ev\":\"sized\"}");
        }
        else window.Send(m);
    }
}
