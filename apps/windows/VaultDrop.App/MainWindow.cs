// The window of Vault Drop for Windows. It shows the state written by the core and sends back what is pressed.
using System.Globalization;
using System.IO;
using System.Media;
using System.Net.NetworkInformation;
using System.Text.Json.Nodes;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Controls.Primitives;
using System.Windows.Input;
using System.Windows.Media;
using System.Windows.Media.Animation;
using System.Windows.Media.Effects;
using System.Windows.Media.Imaging;
using System.Windows.Threading;
using Microsoft.Win32;

namespace VaultDrop;

sealed class MainWindow : Window
{
    sealed class Card { public required Border Box; public string Old = ""; public Bar? Bar; public TextBlock? Info; public Entry? Password; public bool Open; }

    readonly Core core;
    readonly bool drive;
    readonly Grid outer = new() { MinWidth = 480 }, stage = new() { ClipToBounds = true };
    readonly Sea sea;
    readonly StackPanel toasts;
    readonly Dictionary<string, string> shapes = [];
    readonly Dictionary<int, Card> cards = [];
    readonly Dictionary<string, Func<string>> values = [];
    JsonObject state = [], words = [];
    string language = "en", sheetShape = "";
    bool good, awake, closing;
    System.Windows.Shapes.Ellipse? led;
    TextBlock? status, hint;
    FrameworkElement? head, right, room, dock, empty, tray, panel, shade;
    StackPanel? headColumn, cardColumn;
    Entry? trayPassword;
    DispatcherTimer? network;

    public MainWindow(JsonObject setup, bool drive)
    {
        this.drive = drive;
        core = Core.Start(setup, Hear) ?? throw new IOException();
        Title = "Vault Drop";
        var room = SystemParameters.WorkArea;  // small screens too
        Width = Math.Min(1076, room.Width - 16); Height = Math.Min(760, room.Height - 16); MinWidth = Math.Min(760, room.Width); MinHeight = Math.Min(560, room.Height);
        WindowStartupLocation = WindowStartupLocation.CenterScreen;
        FontFamily = Kit.Font; FontSize = 14; UseLayoutRounding = true;
        SetResourceReference(BackgroundProperty, "Bg");
        SetResourceReference(ForegroundProperty, "Text");
        Icon = BitmapFrame.Create(new Uri("pack://application:,,,/Assets/icon.ico"));

        outer.ColumnDefinitions.Add(new ColumnDefinition());
        outer.ColumnDefinitions.Add(new ColumnDefinition { Width = GridLength.Auto });
        outer.SetResourceReference(BackgroundProperty, "Bg");
        sea = new Sea(core) { Bottom = () => tray is { } t && stage.ActualWidth < 900 ? t.ActualHeight + 80 : 78, Dragging = on => { if (empty != null) empty.Opacity = on ? .25 : 1; } };
        sea.Take(stage);
        stage.SizeChanged += (_, _) => Fit();
        stage.Children.Add(sea);
        outer.Children.Add(stage);
        toasts = Kit.Column(8);
        toasts.HorizontalAlignment = HorizontalAlignment.Center;
        toasts.VerticalAlignment = VerticalAlignment.Bottom;
        toasts.Margin = new Thickness(20, 0, 20, 24);
        toasts.IsHitTestVisible = false;
        Grid.SetColumnSpan(toasts, 2);
        Panel.SetZIndex(toasts, 9);
        outer.Children.Add(toasts);
        Content = outer;

        SourceInitialized += (_, _) => { WinSystem.DarkTitle(this, Kit.Dark); WinSystem.Listen(this); };
        PreviewKeyDown += Keys;
        Activated += (_, _) => { WinSystem.Quiet(this); Send("visible", ("on", true)); sea.Slow = false; };
        Deactivated += (_, _) => { Send("visible", ("on", false)); sea.Slow = true; };
        StateChanged += (_, _) => sea.Run(WindowState != WindowState.Minimized);
        Loaded += (_, _) => sea.Run(true);
        // back from a sleep, or on another network
        SystemEvents.PowerModeChanged += Power;
        SystemEvents.UserPreferenceChanged += Preference;
        NetworkChange.NetworkAddressChanged += Network;
        Closing += (_, e) =>
        {
            if (drive || state.Num("busy") == 0) return;
            e.Cancel = MessageBox.Show(this, L("Files are still travelling. If you close Vault Drop now, the transfers stop.\n\nClose it?", "Ci sono file ancora in viaggio. Se chiudi Vault Drop adesso, i trasferimenti si interrompono.\n\nVuoi chiuderlo?"),
                "Vault Drop", MessageBoxButton.YesNo, MessageBoxImage.Question, MessageBoxResult.No) != MessageBoxResult.Yes;
        };
        Closed += (_, _) =>
        {
            closing = true;
            sea.Run(false);
            SystemEvents.PowerModeChanged -= Power;
            SystemEvents.UserPreferenceChanged -= Preference;
            NetworkChange.NetworkAddressChanged -= Network;
            WinSystem.Quiet(this);
            WinSystem.StayAwake(false);
            core.Stop();
        };
    }
    void Power(object _, PowerModeChangedEventArgs e) { if (e.Mode == PowerModes.Resume) Dispatcher.BeginInvoke(() => Send("wake")); }
    void Preference(object _, UserPreferenceChangedEventArgs e) { if (e.Category == UserPreferenceCategory.General) Dispatcher.BeginInvoke(() => { if (!closing && state.Str("theme") is not ("dark" or "light") && state.Count > 0 && Kit.Dark != WinSystem.WantsDark()) { shapes.Remove("look"); Show(state); } }); }
    void Network(object? _, EventArgs e) => Dispatcher.BeginInvoke(() =>
    {
        if (closing) return;
        network?.Stop();  // the addresses change several times in a row
        network = new DispatcherTimer(TimeSpan.FromMilliseconds(700), DispatcherPriority.Normal, (_, _) => { network?.Stop(); Send("wake"); }, Dispatcher);
    });

    // ------------------------------------------------------------------------------- to and from the core

    string L(string en, string it) => language == "it" ? it : en;
    void Send(string what, params (string, JsonNode?)[] more) { var m = new JsonObject { ["do"] = what }; foreach (var (k, v) in more) m[k] = v; core.Send(m); }
    public void Send(JsonObject m) => core.Send(m);
    public void AddFiles(IEnumerable<string> paths) { var all = paths.ToList(); if (all.Count > 0) sea.Add(all); }
    public Sea Water => sea;
    public Grid Whole => outer;
    bool Fresh(string key, JsonNode? v) { var s = v?.ToJsonString() ?? "null"; if (shapes.TryGetValue(key, out var old) && old == s) return false; shapes[key] = s; return true; }
    void Gone(ref FrameworkElement? w) { if (w != null) { ((Panel)w.Parent).Children.Remove(w); w = null; } }

    // Windows can deliver a message while the window is still being redrawn (a field that takes the keyboard is enough):
    // one picture at a time, in the order of the core.
    readonly Queue<string> heard = new();
    public bool Drawing { get; private set; }
    void Hear(string s)
    {
        heard.Enqueue(s);
        if (Drawing) return;
        Drawing = true;
        try { while (heard.TryDequeue(out var next)) One(next); } finally { Drawing = false; }
    }
    void One(string s)
    {
        if (drive) Program.Say(s);
        if (JsonNode.Parse(s) is not JsonObject e) return;
        switch (e.Str("ev"))
        {
            case "state": state = e; Show(e); break;
            case "toast": Toast(e.Str("text"), e.Yes("bad")); break;
            case "sound": if (!drive) try { var wav = Core.Sound(e.Str("kind")); if (wav.Length > 0) new SoundPlayer(new MemoryStream(wav)).Play(); } catch (Exception) { /* no loudspeakers */ } break;
            case "notify": WinSystem.Call(this); if (!drive) WinSystem.Notify(this, e.Str("title"), e.Str("body")); break;
            case "pick": Dispatcher.BeginInvoke(() => Pick(e.Str("what"), e.Str("to"), e.Str("mode"))); break;  // later: a dialog must not hold the next pictures
            case "open": if (!drive) WinSystem.Open(Native(e.Str("path"))); break;
            case "reveal": if (!drive) WinSystem.Reveal(Native(e.Str("path"))); break;
            case "url": if (!drive) WinSystem.Web(e.Str("url")); break;
            case "copy": if (!drive) WinSystem.Copy(e.Str("text")); break;
            case "trayEmpty": if (trayPassword != null) trayPassword.Value = ""; break;
            case "wave": Wave(); break;
        }
    }
    static string Native(string path) => path.Replace('/', '\\');

    void Pick(string what, string to, string mode)
    {
        if (drive) return;
        string[] paths;
        if (what is "files" or "privateKey" or "publicKey")
        {
            var d = new OpenFileDialog { Multiselect = what == "files", Title = L("Choose", "Scegli"), DereferenceLinks = true };
            if (d.ShowDialog(this) != true) return;
            paths = d.FileNames;
        }
        else
        {
            var d = new OpenFolderDialog { Multiselect = what == "folder", Title = L("Choose", "Scegli") };
            if (d.ShowDialog(this) != true) return;
            paths = d.FolderNames;
        }
        if (paths.Length == 0) return;
        if (what is "files" or "folder") Send("add", ("paths", new JsonArray([.. paths.Select(x => (JsonNode)x)])), ("to", to), ("mode", mode));
        else if (what == "destination") Send("destination", ("to", to), ("path", paths[0]));
        else if (what == "home") Send("home", ("path", paths[0]));
        else Send("key", ("what", what), ("to", to), ("path", paths[0]));
    }

    void Toast(string s, bool bad)
    {
        var t = Kit.Text(s, "normal", 0, true);
        t.FontSize = 13; t.FontWeight = FontWeights.Medium; t.MaxWidth = 560;
        var b = Kit.Box(t, bad ? "Bad" : "Text", null, 10, new Thickness(16, 10, 16, 10));
        if (bad) b.Background = Kit.Brush("#c2352f");
        if (bad) t.Foreground = Brushes.White; else t.SetResourceReference(TextBlock.ForegroundProperty, "Bg");
        b.HorizontalAlignment = HorizontalAlignment.Center;
        System.Windows.Automation.AutomationProperties.SetLiveSetting(t, System.Windows.Automation.AutomationLiveSetting.Polite);
        toasts.Children.Add(b);
        var timer = new DispatcherTimer { Interval = TimeSpan.FromSeconds(Math.Min(8, 3 + s.Length / 30.0)) };
        timer.Tick += (_, _) => { timer.Stop(); toasts.Children.Remove(b); };
        timer.Start();
    }

    void Wave()
    {
        WinSystem.Call(this);
        if (!SystemParameters.ClientAreaAnimation) return;
        var move = new TranslateTransform();
        stage.RenderTransform = move;
        var k = new DoubleAnimationUsingKeyFrames();
        double[] places = [9, -9, 7, -7, 4, -4, 0];
        for (int i = 0; i < places.Length; i++) k.KeyFrames.Add(new LinearDoubleKeyFrame(places[i], KeyTime.FromTimeSpan(TimeSpan.FromMilliseconds(60 * (i + 1)))));
        k.Completed += (_, _) => stage.RenderTransform = null;
        move.BeginAnimation(TranslateTransform.XProperty, k);
    }

    // ---------------------------------------------------------------------------------------- keyboard

    void Keys(object _, KeyEventArgs e)
    {
        bool sheet = shade != null, ctrl = (Keyboard.Modifiers & ModifierKeys.Control) != 0, shift = (Keyboard.Modifiers & ModifierKeys.Shift) != 0, alt = (Keyboard.Modifiers & ModifierKeys.Alt) != 0;
        if (e.Key == Key.Escape) { if (Keyboard.FocusedElement is ComboBox { IsDropDownOpen: true } or ComboBoxItem) return; if (sheet) CloseSheet(); else if (tray != null) Send("emptyTray"); else return; e.Handled = true; return; }
        if (!ctrl || alt) return;
        if (e.Key == Key.W) { e.Handled = true; Close(); return; }
        if (sheet) return;
        bool writing = Keyboard.FocusedElement is TextBoxBase or PasswordBox;
        switch (e.Key)
        {
            case Key.O: Pick(shift ? "folder" : "files", "", ""); break;
            case Key.K: Send("connect"); break;
            case Key.T: Send("text", ("text", "")); break;
            case Key.OemComma: Send("settings"); break;
            case Key.V when !writing:
                try
                {
                    if (Clipboard.ContainsFileDropList()) AddFiles(Clipboard.GetFileDropList().Cast<string>());
                    else if (Clipboard.ContainsText() && Clipboard.GetText() is { Length: > 0 } t) Send("text", ("text", t));
                }
                catch (System.Runtime.InteropServices.ExternalException) { /* the clipboard is busy */ }
                break;
            default: return;
        }
        e.Handled = true;
    }

    // ------------------------------------------------------------------------------------------- picture

    FrameworkElement Over(FrameworkElement w, HorizontalAlignment x, VerticalAlignment y, double left, double top, double right, double bottom)
    {
        w.HorizontalAlignment = x; w.VerticalAlignment = y; w.Margin = new Thickness(left, top, right, bottom);
        stage.Children.Add(w);
        return w;
    }

    void Show(JsonObject s)
    {
        words = s.Part("words") ?? [];
        if (Fresh("look", s.Str("theme") + s.Str("lang")))
        {
            var look = shapes["look"];
            shapes.Clear();
            shapes["look"] = look;
            language = s.Str("lang");
            string theme = s.Str("theme");
            Kit.Use(theme == "dark" || (theme != "light" && WinSystem.WantsDark()));
            WinSystem.DarkTitle(this, Kit.Dark);
            foreach (var x in new[] { head, right, hint, dock, empty, tray, panel }) if (x != null) ((Panel)x.Parent).Children.Remove(x);
            head = right = dock = empty = tray = panel = room = null;
            trayPassword = null;
            cards.Clear();
            sheetShape = "";

            led = new System.Windows.Shapes.Ellipse { Width = 9, Height = 9, VerticalAlignment = VerticalAlignment.Center };
            status = Kit.Text("", "small muted strong", 1);
            headColumn = Kit.Column(4, Kit.Line(9, led, status));
            head = Over(headColumn, HorizontalAlignment.Left, VerticalAlignment.Top, 20, 20, 0, 0);
            right = Over(Kit.Line(8, Kit.Button("top.connect", words.Str("connect"), "qrcode", "primary", () => Send("connect")), Gear()), HorizontalAlignment.Right, VerticalAlignment.Top, 0, 12, 18, 0);
            hint = Kit.Text("", "small muted", 0, true);
            Over(hint, HorizontalAlignment.Center, VerticalAlignment.Top, 20, 66, 20, 0);
            dock = Over(Kit.Line(8, Kit.Button("dock.files", words.Str("files"), "file", "dock", () => Pick("files", "", "")), Kit.Button("dock.folder", words.Str("folder"), "folder-open", "dock", () => Pick("folder", "", "")),
                Kit.Button("dock.text", words.Str("text"), "message", "dock", () => Send("text", ("text", "")))), HorizontalAlignment.Left, VerticalAlignment.Bottom, 20, 0, 20, 18);
            good = false;
            led.SetResourceReference(System.Windows.Shapes.Shape.FillProperty, "Warn");
        }
        if (s.Part("status") is { } st)
        {
            bool now = st.Str("led") == "ok";
            if (now != good) { good = now; led!.SetResourceReference(System.Windows.Shapes.Shape.FillProperty, good ? "Ok" : "Warn"); }
            status!.Text = st.Str("text");
        }
        hint!.Text = s.Str("hint");
        if (Fresh("room", s.Str("room")))
        {
            Gone(ref room);
            if (s.Str("room").Length > 0) { room = Kit.Line(6, Kit.Text(words.Str("code"), "small muted", 1), Kit.Text(s.Str("room"), "small muted strong", 1), Kit.Button("room.leave", words.Str("leave"), "", "plain", () => Send("leave"))); foreach (FrameworkElement x in ((Panel)room).Children) x.VerticalAlignment = VerticalAlignment.Center; headColumn!.Children.Add(room); }
        }
        if (Fresh("empty", s["empty"]))
        {
            Gone(ref empty);
            if (s.Part("empty") is { } e)
            {
                var b = Kit.Button("empty.connect", words.Str("qr"), "qrcode", "", () => Send("connect"));
                b.HorizontalAlignment = HorizontalAlignment.Center;
                var c = Kit.Column(12, Kit.Text(e.Str("title"), "big", 0, true), Kit.Text(e.Str("text"), "normal muted", 0, true), b);
                if (e.Str("far").Length > 0) c.Children.Add(Kit.Box(Kit.Text(e.Str("far"), "small", 0, true), "AccentSoft", null, 10, new Thickness(16, 14, 16, 14)));
                c.Width = 430;
                empty = Over(c, HorizontalAlignment.Center, VerticalAlignment.Top, 20, 150, 20, 0);
            }
        }
        ShowTray();
        ShowCards();
        ShowSheet();
        if (s.Yes("awake") != awake) { awake = !awake; WinSystem.StayAwake(awake); }
    }
    Button Gear() { var b = Kit.Button("top.settings", "", "gear", "", () => Send("settings")); b.ToolTip = words.Str("settings"); System.Windows.Automation.AutomationProperties.SetName(b, words.Str("settings")); return b; }

    static DropShadowEffect Shadow() => new() { BlurRadius = 24, ShadowDepth = 6, Direction = 270, Opacity = .18, Color = Colors.Black };

    void ShowTray()
    {
        var t = state.Part("tray");
        if (t == null) { Gone(ref tray); trayPassword = null; shapes.Remove("tray"); return; }
        if (!Fresh("tray", t)) return;
        string had = trayPassword?.Value ?? "", mode = t.Str("mode");
        bool writing = trayPassword?.Writing ?? false;
        Gone(ref tray);
        trayPassword = null;
        var c = Kit.Column(12, Kit.Beside(null, Kit.Column(2, Kit.Text(t.Str("title"), "normal strong", 1), Kit.Text(t.Str("sub"), "tiny muted", 1)),
            Kit.Line(2, Kit.Button("tray.add", words.Str("add"), "plus", "icon", () => Pick("files", "", "")), Kit.Button("tray.empty", words.Str("empty"), "xmark", "icon", () => Send("emptyTray")))));
        var modes = new UniformGrid { Rows = 1 };
        foreach (var m in t.List("modes")) { var id = m.At(0); modes.Children.Add(Kit.Button("tray.mode." + id, m.At(1), "", id == mode ? "mode on" : "mode", () => Send("mode", ("value", id)))); }
        c.Children.Add(Kit.Box(modes, "Soft", "Border", 9, new Thickness(4)));
        c.Children.Add(Kit.Text(t.Str("why"), t.Yes("bad") ? "tiny bad" : "tiny muted"));
        if (t.Yes("password"))
        {
            var e = trayPassword = Kit.Entry("tray.password", had, words.Str("password"), words.Str("password"), 200, true, words.Str("show"));
            e.Wrong = t.Yes("passwordBad");
            e.Changed += () => Send("trayPassword", ("value", e.Value));
            c.Children.Add(e);
            if (writing || t.Yes("passwordBad")) Dispatcher.BeginInvoke(DispatcherPriority.Loaded, e.Take);
        }
        if (t.Yes("photos")) c.Children.Add(Kit.Beside(null, Kit.Text(words.Str("clean"), "small"), Kit.Switch("tray.clean", t.Yes("clean"), words.Str("clean"), v => Send("clean", ("on", v)))));
        if (t.Yes("all")) c.Children.Add(Kit.Button("tray.all", words.Str("all"), "users", "", () => Send("everyone")));
        var box = Kit.Box(c, "Panel", "Strong", 14, new Thickness(14));
        box.Effect = Shadow();
        tray = Over(box, HorizontalAlignment.Left, VerticalAlignment.Bottom, 20, 0, 20, 72);
        Fit();
    }
    void Fit() { if (tray != null) tray.Width = Math.Clamp(stage.ActualWidth - 40, 280, 346); }

    // --------------------------------------------------------------------------------------- transfers

    static BitmapSource? Small(string path)
    {
        if (path.Length == 0) return null;
        try
        {
            int turn = 1;
            using var f = new FileStream(Native(path), FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete);
            try { if (BitmapDecoder.Create(f, BitmapCreateOptions.DelayCreation | BitmapCreateOptions.IgnoreColorProfile, BitmapCacheOption.None).Frames[0].Metadata is BitmapMetadata m && m.GetQuery("/app1/ifd/{ushort=274}") is ushort o) turn = o; } catch (Exception) { /* no orientation */ }
            f.Position = 0;
            var b = new BitmapImage();
            b.BeginInit();
            b.CacheOption = BitmapCacheOption.OnLoad;
            b.CreateOptions = BitmapCreateOptions.IgnoreColorProfile;
            b.DecodePixelWidth = 160;
            b.StreamSource = f;
            b.Rotation = turn switch { 3 or 4 => Rotation.Rotate180, 5 or 6 => Rotation.Rotate90, 7 or 8 => Rotation.Rotate270, _ => Rotation.Rotate0 };
            b.EndInit();
            b.Freeze();
            return b;
        }
        catch (Exception) { return null; }  // a kind of photo that this Windows does not know
    }

    void BuildCard(Card k, int id, JsonNode c)
    {
        string typed = k.Password?.Value ?? "", key = $"card.{id}.";
        bool writing = k.Password?.Writing ?? false;
        k.Bar = null; k.Info = null; k.Password = null;
        void Act(string a, params (string, JsonNode?)[] more) => Send("card", [("id", id), ("act", a), .. more]);
        var small = Kit.Line(0);
        foreach (var b in c.List("small")) { var a = b.Str("id"); var w = Kit.Button(key + a, b.Str("label"), b.Str("icon"), "icon", () => Act(a)); w.IsEnabled = !b.Yes("off"); small.Children.Add(w); }
        Brush colour = Kit.Brush(c.Str("color"));
        var box = Kit.Column(10, Kit.Beside(new Sign(c.Str("icon"), c.Yes("off") ? Kit.Get("Muted") : colour, 40, Small(c.Str("image"))), Kit.Column(2, Kit.Text(c.Str("title"), "normal strong", 1), Kit.Text(c.Str("sub"), "small muted", 1)), small));
        if (c.Number("bar") is { } at) box.Children.Add(k.Bar = new Bar(colour) { Value = at });
        if (c.Str("said") is { Length: > 0 } said)
        {
            if (said.Length > 3000) said = said[..3000];
            var t = new TextBox { Text = said, IsReadOnly = true, IsTabStop = false, TextWrapping = TextWrapping.Wrap, MaxLines = 9, Style = (Style)FindResource("bare area"), VerticalScrollBarVisibility = ScrollBarVisibility.Auto };
            box.Children.Add(Kit.Box(t, "Soft", null, 10, new Thickness(12, 10, 6, 10)));
        }
        if (c.Str("info").Length > 0) box.Children.Add(k.Info = Kit.Text(c.Str("info"), c.Yes("bad") ? "small bad" : "small muted"));
        if (c.Part("password") is { } p)
        {
            var e = k.Password = Kit.Entry(key + "password", typed, p.Str("ph"), p.Str("ph"), 200, true);
            e.Wrong = p.Str("why").Length > 0;
            void Go() { if (e.Value.Length > 0) Act("password", ("value", e.Value)); }
            e.Enter += Go;
            var b = Kit.Button(key + "unlock", p.Str("label"), "", "primary", Go);
            b.IsEnabled = !p.Yes("busy");
            box.Children.Add(Kit.Beside(null, e, b, 8));
            if (p.Str("why").Length > 0) box.Children.Add(Kit.Text(p.Str("why"), "small bad"));
            if (writing) Dispatcher.BeginInvoke(DispatcherPriority.Loaded, e.Take);
        }
        if (c.List("acts") is { Count: > 0 } acts)
        {
            var w = new WrapPanel { Margin = new Thickness(0, 0, -8, -8) };
            foreach (var b in acts) { var a = b.Str("id"); w.Children.Add(new Border { Padding = new Thickness(0, 0, 8, 8), Child = Kit.Button(key + a, b.Str("label"), b.Str("icon"), b.Str("tone") == "primary" ? "primary" : "", () => Act(a)) }); }
            box.Children.Add(new Border { Child = w });
        }
        if (c.List("names") is { Count: > 0 } names)
        {
            var l = Kit.Names(names.Select(x => (x.At(0), x.At(1))));
            l.Visibility = k.Open ? Visibility.Visible : Visibility.Collapsed;
            var b = Kit.Button(key + "names", c.Str("namesTitle"), "", "plain", () => { k.Open = !k.Open; l.Visibility = k.Open ? Visibility.Visible : Visibility.Collapsed; });
            b.HorizontalAlignment = HorizontalAlignment.Left;
            box.Children.Add(b);
            box.Children.Add(l);
        }
        k.Box.Child = box;
    }

    void ShowCards()
    {
        var all = state.List("cards");
        if (all.Count == 0) { cards.Clear(); Gone(ref panel); return; }
        if (panel == null)
        {
            cards.Clear();
            var h = Kit.Beside(null, Kit.Text(words.Str("transfers"), "normal strong", 1), Kit.Button("cards.clear", words.Str("clear"), "", "plain", () => Send("clearFinished")));
            h.Margin = new Thickness(18, 14, 14, 4);
            cardColumn = new StackPanel { Margin = new Thickness(18, 0, 18, 18) };
            var d = new DockPanel();
            DockPanel.SetDock(h, Dock.Top);
            d.Children.Add(h);
            d.Children.Add(new ScrollViewer { Content = cardColumn, VerticalScrollBarVisibility = ScrollBarVisibility.Auto, Focusable = false });
            var b = Kit.Box(d, "Bg", "Border", 0, default);
            b.BorderThickness = new Thickness(1, 0, 0, 0);
            b.Width = 340;
            Grid.SetColumn(b, 1);
            outer.Children.Add(b);
            panel = b;
        }
        var now = new HashSet<int>();
        int place = 0;
        foreach (var c in all)
        {
            int id = c.Num("id");
            now.Add(id);
            if (!cards.TryGetValue(id, out var k))
            {
                k = cards[id] = new Card { Box = new Border { BorderThickness = new Thickness(0, 0, 0, 1), Padding = new Thickness(0, 14, 0, 14) } };
                k.Box.SetResourceReference(Border.BorderBrushProperty, "Border");
                cardColumn!.Children.Insert(Math.Min(place, cardColumn.Children.Count), k.Box);
            }
            var still = (JsonObject)c.DeepClone();
            still["bar"] = c.Number("bar") != null;
            still["info"] = c.Str("info").Length > 0;
            var s = still.ToJsonString();
            if (s != k.Old) { k.Old = s; BuildCard(k, id, c); }
            if (k.Bar != null) k.Bar.Value = c.Number("bar") ?? 0;
            if (k.Info != null) k.Info.Text = c.Str("info");
            if (cardColumn!.Children.IndexOf(k.Box) != place) { cardColumn.Children.Remove(k.Box); cardColumn.Children.Insert(place, k.Box); }
            place++;
        }
        foreach (var id in cards.Keys.Where(x => !now.Contains(x)).ToList()) { cardColumn!.Children.Remove(cards[id].Box); cards.Remove(id); }
    }

    // -------------------------------------------------------------------------------- the open window

    void CloseSheet() { if (state.Part("sheet") is { } s) Send("sheet", ("id", s.Num("id")), ("act", "close")); }

    void ShowSheet()
    {
        var s = state.Part("sheet");
        if (s == null) { if (shade != null) { Gone(ref shade); sheetShape = ""; values.Clear(); } return; }
        int id = s.Num("id");
        string called = s.Str("name"), now = $"{id}/{s.Num("version")}/{(called == "settings" ? "" : s["parts"]?.ToJsonString())}";
        if (now == sheetShape) return;
        sheetShape = now;
        Gone(ref shade);
        values.Clear();
        bool live = called == "settings", wide = called == "connect";
        void Act(string a, params (string, JsonNode?)[] more) { var v = new JsonObject(); foreach (var x in values) v[x.Key] = x.Value(); Send("sheet", [("id", id), ("act", a), ("values", v), .. more]); }
        Button Make(JsonNode b, string look) { string a = b.Str("id"), tone = b.Str("tone"); return Kit.Button("sheet." + a, b.Str("label"), b.Str("icon"), tone == "primary" ? "primary" : tone == "bad" ? "danger" : look, () => Act(a)); }
        var parts = s.List("parts");
        string submit = parts.LastOrDefault(p => p.Str("k") == "buttons")?.List("items").LastOrDefault(b => b.Str("tone") == "primary")?.Str("id") ?? "";
        StackPanel body = Kit.Column(16);
        StackPanel? beside = null;
        Entry? first = null;
        int beforeCode = 0;
        foreach (var p in parts)
        {
            string pid = p.Str("id"), label = p.Str("label"), v = p.Str("v");
            FrameworkElement? w = null;
            switch (p.Str("k"))
            {
                case "text":
                    string tone = p.Str("tone");
                    w = Kit.Text(v, tone == "hint" ? "small muted" : tone == "good" ? "normal good" : tone == "bad" ? "normal bad" : "normal");
                    if (p.Str("icon").Length > 0) w = Kit.Beside(new Mark(p.Str("icon"), tone == "good" ? "Ok" : "Muted"), w, null, 9);
                    break;
                case "title": w = Kit.Text(v, "normal strong"); break;
                case "quote": w = Kit.Box(Kit.Text(v, "normal"), "Soft", null, 10, new Thickness(12, 10, 12, 10)); break;
                case "digits": w = Kit.Text(v, "digits", 0, true); break;
                case "code": w = Kit.Column(4, Kit.Text(label, "small muted"), Kit.Text(v, "code", 1)); break;
                case "qr":
                    var q = new Code(p.Num("size"), p.Str("cells"));
                    System.Windows.Automation.AutomationProperties.SetName(q, label);
                    beside = Kit.Column(12);
                    body.Children.Add(Kit.Beside(q, beside, null, 24));
                    continue;
                case "file": w = Kit.Beside(new Sign(p.Str("icon"), Kit.Brush(p.Str("color")), 58), Kit.Column(3, Kit.Text(p.Str("title"), "name", 3), Kit.Text(p.Str("sub"), "small muted")), null, 16); break;
                case "names": w = Kit.Names(p.List("items").Select(x => (x.At(0), x.At(1)))); break;
                case "buttons":
                    var items = p.List("items");
                    var row = new WrapPanel { Margin = new Thickness(-5, -5, -5, -5), HorizontalAlignment = !live && items.Any(b => b.Str("tone").Length > 0) ? HorizontalAlignment.Right : HorizontalAlignment.Left };
                    foreach (var b in items) row.Children.Add(new Border { Padding = new Thickness(5), Child = Make(b, "") });
                    w = new Border { Child = row };
                    break;
                case "grid":
                    var two = new UniformGrid { Columns = 2, Margin = new Thickness(-4) };
                    foreach (var b in p.List("items")) { var x = Make(b, "cell"); x.VerticalAlignment = VerticalAlignment.Stretch; two.Children.Add(new Border { Padding = new Thickness(4), Child = x }); }
                    w = new Border { Child = two };
                    break;
                case "field":
                    bool area = p.Yes("area");
                    var f = Kit.Entry("sheet." + pid, v, p.Str("ph"), label, area ? 0 : Math.Max(1, p.Num("max")), false, null, area);
                    if (live) f.Changed += () => Act(pid, ("value", f.Value));
                    if (!area) f.Enter += () => { if (submit.Length > 0) Act(submit); };
                    values[pid] = () => f.Value;
                    first ??= f;
                    w = Kit.Column(7, Kit.Text(label, "small strong"), f);
                    break;
                case "select":
                    string chosen = v;
                    bool alive = p.Yes("live");
                    values[pid] = () => chosen;
                    var c = Kit.Select("sheet." + pid, p.List("options").Select(x => (x.At(0), x.At(1))), v, label, x => { chosen = x; if (alive) Act(pid, ("value", x)); });
                    c.MinWidth = 170;
                    w = Kit.Beside(null, Kit.Text(label, "small strong"), c);
                    break;
                case "toggle": w = Kit.Beside(new Mark(p.Str("icon"), "Muted", 16), Kit.Column(1, Kit.Text(label, "normal"), Kit.Text(p.Str("hint"), "tiny muted")), Kit.Switch("sheet." + pid, p.Yes("on"), label, on => Act(pid, ("on", on)))); break;
                case "colors":
                    var line = Kit.Line(8);
                    int n = 0;
                    foreach (var x in (p as JsonObject)?["colors"] as JsonArray ?? [])
                    {
                        int mine = n++;
                        line.Children.Add(Kit.Colour($"sheet.color.{mine}", x!.GetValue<string>(), mine == p.Num("v"), $"{label} {mine + 1}", () =>
                        {
                            for (int i = 0; i < line.Children.Count; i++) { var o = (Control)line.Children[i]; if (i == mine) o.SetResourceReference(BorderBrushProperty, "Text"); else o.BorderBrush = Brushes.Transparent; }
                            Act(pid, ("value", mine));
                        }));
                    }
                    w = Kit.Column(7, Kit.Text(label, "small strong"), line);
                    break;
                case "line": w = Kit.Beside(null, Kit.Text(v, "normal", 1), Kit.Button("sheet." + pid, label, "", "plain", () => Act(pid))); break;
            }
            if (w == null) continue;
            if (beside != null && beforeCode < 3) { beside.Children.Add(w); beforeCode++; } else body.Children.Add(w);
        }
        body.Margin = new Thickness(22, 14, 22, 22);
        var close = Kit.Button("sheet.close", words.Str("close"), "xmark", "icon", CloseSheet);
        var h = Kit.Beside(null, Kit.Text(s.Str("title"), "title", 2), close);
        h.Margin = new Thickness(22, 16, 16, 0);
        var all = new DockPanel();
        DockPanel.SetDock(h, Dock.Top);
        all.Children.Add(h);
        all.Children.Add(new ScrollViewer { Content = body, VerticalScrollBarVisibility = ScrollBarVisibility.Auto, Focusable = false });
        var sheet = Kit.Box(all, "Panel", "Strong", 16, default);
        sheet.Width = wide ? 620 : 470;
        sheet.HorizontalAlignment = HorizontalAlignment.Center;
        sheet.VerticalAlignment = VerticalAlignment.Center;
        sheet.Margin = new Thickness(0, 24, 0, 24);
        sheet.Effect = Shadow();
        sheet.MouseLeftButtonDown += (_, e) => e.Handled = true;  // what is pressed inside does not close it
        var back = new Grid { Background = Paint.Solid(Color.FromArgb(115, 8, 14, 26)) };
        back.Children.Add(sheet);
        back.MouseLeftButtonDown += (_, _) => CloseSheet();
        KeyboardNavigation.SetTabNavigation(back, KeyboardNavigationMode.Cycle);
        KeyboardNavigation.SetControlTabNavigation(back, KeyboardNavigationMode.Cycle);
        Grid.SetColumnSpan(back, 2);
        Panel.SetZIndex(back, 5);
        outer.Children.Add(back);
        shade = back;
        Dispatcher.BeginInvoke(DispatcherPriority.Loaded, () => { if (shade != back) return; if (first != null && !live) first.Take(); else close.Focus(); });
    }
}
