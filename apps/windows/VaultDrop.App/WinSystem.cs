// What is asked of Windows: folders, notices, sleep, the dark title bar.
using System.Diagnostics;
using System.IO;
using System.Runtime.InteropServices;
using System.Windows;
using System.Windows.Interop;
using Microsoft.Win32;

namespace VaultDrop;

static class WinSystem
{
    [DllImport("shell32.dll", CharSet = CharSet.Unicode)] static extern int SHGetKnownFolderPath(in Guid id, uint flags, nint token, out nint path);
    /// <summary>The Downloads folder, also when it has been moved to another disk.</summary>
    public static string Downloads()
    {
        try { if (SHGetKnownFolderPath(new Guid("374DE290-123F-4565-9164-39C4925E467B"), 0, 0, out var p) == 0) { var s = Marshal.PtrToStringUni(p); Marshal.FreeCoTaskMem(p); if (!string.IsNullOrEmpty(s)) return s; } } catch (Exception) { /* the usual place */ }
        return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), "Downloads");
    }

    public static bool WantsDark() => Registry.GetValue(@"HKEY_CURRENT_USER\Software\Microsoft\Windows\CurrentVersion\Themes\Personalize", "AppsUseLightTheme", 1) is 0;
    [DllImport("dwmapi.dll")] static extern int DwmSetWindowAttribute(nint w, int what, in int value, int size);
    public static void DarkTitle(Window w, bool dark) { var h = new WindowInteropHelper(w).Handle; if (h != 0) _ = DwmSetWindowAttribute(h, 20, dark ? 1 : 0, 4); }

    [DllImport("kernel32.dll")] static extern uint SetThreadExecutionState(uint flags);
    /// <summary>The computer does not fall asleep while files are travelling. The screen can still turn off.</summary>
    public static void StayAwake(bool on) => SetThreadExecutionState(0x80000000 | (on ? 1u : 0));

    // ---------------------------------------------------------------------------- files and addresses

    public static void Open(string path) { try { Process.Start(new ProcessStartInfo(path) { UseShellExecute = true }); } catch (Exception) { Reveal(path); } }
    public static void Web(string url) { if (Uri.TryCreate(url, UriKind.Absolute, out var u) && (u.Scheme == "https" || u.Scheme == "http")) try { Process.Start(new ProcessStartInfo(u.AbsoluteUri) { UseShellExecute = true }); } catch (Exception) { /* no browser */ } }

    [DllImport("shell32.dll", CharSet = CharSet.Unicode)] static extern nint ILCreateFromPathW(string path);
    [DllImport("shell32.dll")] static extern void ILFree(nint list);
    [DllImport("shell32.dll")] static extern int SHOpenFolderAndSelectItems(nint folder, uint count, nint items, uint flags);
    /// <summary>The folder opens with the file already chosen.</summary>
    public static void Reveal(string path)
    {
        var p = ILCreateFromPathW(path);
        if (p == 0) return;
        try { _ = SHOpenFolderAndSelectItems(p, 0, 0, 0); } finally { ILFree(p); }
    }

    // ---------------------------------------------------------------------------------------- notices

    [StructLayout(LayoutKind.Sequential)] struct Flash { public int size; public nint window; public uint flags, count, timeout; }
    [DllImport("user32.dll")] static extern bool FlashWindowEx(in Flash f);
    /// <summary>The button on the taskbar lights up until the window is opened.</summary>
    public static void Call(Window w) { var h = new WindowInteropHelper(w).Handle; FlashWindowEx(new Flash { size = Marshal.SizeOf<Flash>(), window = h, flags = 3 | 12, count = 3 }); }

    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
    struct NotifyData
    {
        public int size; public nint window; public uint id, flags, message; public nint icon;
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 128)] public string tip;
        public uint state, mask;
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 256)] public string info;
        public uint version;
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 64)] public string title;
        public uint infoFlags; public Guid guid; public nint balloon;
    }
    [DllImport("shell32.dll", CharSet = CharSet.Unicode)] static extern bool Shell_NotifyIconW(uint what, ref NotifyData d);
    [DllImport("shell32.dll", CharSet = CharSet.Unicode)] static extern uint ExtractIconExW(string file, int index, out nint large, out nint small, uint n);
    const int Said = 0x8000 + 77;
    static nint icon;
    static bool there;

    static NotifyData Data(Window w) => new() { size = Marshal.SizeOf<NotifyData>(), window = new WindowInteropHelper(w).Handle, id = 1, tip = "Vault Drop", info = "", title = "" };
    public static void Notify(Window w, string title, string body)
    {
        if (icon == 0) { ExtractIconExW(Environment.ProcessPath ?? "", 0, out icon, out var small, 1); if (small != 0) icon = small; }
        var d = Data(w);
        d.flags = 1 | 2 | 4 | 16;
        d.message = Said;
        d.icon = icon;
        d.title = title.Length > 60 ? title[..60] : title;
        d.info = body.Length > 250 ? body[..250] : body.Length == 0 ? " " : body;
        d.infoFlags = 16;  // the app makes its own sounds
        Shell_NotifyIconW(there ? 1u : 0, ref d);
        there = true;
    }
    public static void Quiet(Window w) { if (!there) return; there = false; var d = Data(w); Shell_NotifyIconW(2, ref d); }
    public static void Listen(Window w) => HwndSource.FromHwnd(new WindowInteropHelper(w).Handle)?.AddHook((nint h, int m, nint a, nint b, ref bool done) =>
    {
        if (m == Said && ((int)b == 0x405 || (int)b == 0x202)) { done = true; Front(w); }  // the notice, or its icon, has been pressed
        return 0;
    });
    public static void Front(Window w) { if (w.WindowState == WindowState.Minimized) w.WindowState = WindowState.Normal; w.Show(); w.Activate(); }

    /// <summary>Another program can be holding the clipboard for a moment.</summary>
    public static void Copy(string s) { for (int k = 0; k < 8; k++) try { Clipboard.SetDataObject(s, true); return; } catch (ExternalException) { Thread.Sleep(40); } }
}
