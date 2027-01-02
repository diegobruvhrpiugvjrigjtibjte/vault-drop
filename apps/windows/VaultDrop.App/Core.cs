// The core (apps/core) seen from C#: commands go in, events come out on the thread of the window.
using System.IO;
using System.Runtime.InteropServices;
using System.Text.Json;
using System.Text.Json.Nodes;
using System.Windows;
using System.Windows.Threading;

namespace VaultDrop;

sealed unsafe class Core
{
    const string Dll = "VaultDropCore";
    [UnmanagedFunctionPointer(CallingConvention.Cdecl)] delegate void Event(byte* json, nint context);
    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl)] static extern nint vd_start([MarshalAs(UnmanagedType.LPUTF8Str)] string setup, Event e, nint context, nint normalize);
    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl)] static extern void vd_stop(nint d);
    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl)] static extern void vd_send(nint d, [MarshalAs(UnmanagedType.LPUTF8Str)] string command);
    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl)] static extern float* vd_frame(nint d, float w, float h, float bottom, int dark, int calm, out nuint count);
    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl)] static extern nint vd_frame_text(nint d, int index);
    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl)] static extern nint vd_at(nint d, float x, float y);
    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl)] static extern void vd_hover(nint d, [MarshalAs(UnmanagedType.LPUTF8Str)] string id);
    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl)] static extern nint vd_hold(nint d, int on, float x, float y, int files);
    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl)] static extern float* vd_icon([MarshalAs(UnmanagedType.LPUTF8Str)] string name, float size, float r, float g, float b, out nuint count);
    [DllImport(Dll, CallingConvention = CallingConvention.Cdecl)] static extern byte* vd_sound([MarshalAs(UnmanagedType.LPUTF8Str)] string kind, out nuint count);

    nint drop;
    readonly Event hear;  // kept here, so that it lives as long as the core

    Core(JsonObject setup, Action<string> heard)
    {
        var window = Dispatcher.CurrentDispatcher;
        hear = (text, _) => { var s = Marshal.PtrToStringUTF8((nint)text) ?? ""; window.BeginInvoke(DispatcherPriority.Input, () => { if (drop != 0) heard(s); }); };
        drop = vd_start(setup.ToJsonString(), hear, 0, 0);
    }
    public static Core? Start(JsonObject setup, Action<string> heard) { var c = new Core(setup, heard); return c.drop == 0 ? null : c; }
    public void Stop() { var d = drop; drop = 0; if (d != 0) vd_stop(d); }

    public void Send(string command) { if (drop != 0) vd_send(drop, command); }
    public void Send(JsonObject command) => Send(command.ToJsonString());

    static string Text(nint p) => Marshal.PtrToStringUTF8(p) ?? "";
    public string At(Point p) => drop == 0 ? "" : Text(vd_at(drop, (float)p.X, (float)p.Y));
    public void Hover(string id) { if (drop != 0) vd_hover(drop, id); }
    public string Hold(bool on, Point p, int files) => drop == 0 ? "" : Text(vd_hold(drop, on ? 1 : 0, (float)p.X, (float)p.Y, files));
    public ReadOnlySpan<float> Frame(Size s, double bottom, bool dark, bool calm)
    {
        if (drop == 0) return default;
        var v = vd_frame(drop, (float)s.Width, (float)s.Height, (float)bottom, dark ? 1 : 0, calm ? 1 : 0, out var n);
        return new ReadOnlySpan<float>(v, (int)n);
    }
    public string FrameText(int k) => drop == 0 ? "" : Text(vd_frame_text(drop, k));
    public static ReadOnlySpan<float> Icon(string name, double size) { var v = vd_icon(name, (float)size, 0, 0, 0, out var n); return new ReadOnlySpan<float>(v, (int)n); }
    public static byte[] Sound(string kind) { var v = vd_sound(kind, out var n); return new ReadOnlySpan<byte>(v, (int)n).ToArray(); }
}

/// <summary>Short ways of reading the state, where anything can be missing.</summary>
static class Read
{
    public static string Str(this JsonNode? j, string k) => j is JsonObject o && o[k] is JsonValue v && v.TryGetValue(out string? s) ? s : "";
    public static bool Yes(this JsonNode? j, string k) => j is JsonObject o && o[k] is JsonValue v && v.TryGetValue(out bool b) && b;
    public static double? Number(this JsonNode? j, string k) => j is JsonObject o && o[k] is JsonValue v && v.GetValueKind() == JsonValueKind.Number ? v.GetValue<double>() : null;
    public static int Num(this JsonNode? j, string k) => (int)(j.Number(k) ?? 0);
    public static IReadOnlyList<JsonNode> List(this JsonNode? j, string k) => j is JsonObject o && o[k] is JsonArray a ? [.. a.Where(x => x != null).Select(x => x!)] : [];
    public static JsonObject? Part(this JsonNode? j, string k) => j is JsonObject o ? o[k] as JsonObject : null;
    public static string At(this JsonNode j, int k) => j is JsonArray a && k < a.Count && a[k] is JsonValue v && v.TryGetValue(out string? s) ? s : "";
}
