package com.vaultsemplice.drop;

import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.media.MediaScannerConnection;
import android.net.ConnectivityManager;
import android.net.Network;
import android.net.NetworkCapabilities;
import android.net.NetworkRequest;
import android.net.Uri;
import android.os.Environment;
import android.os.Handler;
import android.os.Looper;
import android.os.ParcelFileDescriptor;

import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

import java.io.File;
import java.nio.charset.StandardCharsets;
import java.text.Normalizer;
import java.util.ArrayList;
import java.util.List;
import java.util.function.Consumer;

/** The core written in C++ (apps/core). There is one for the whole app: it goes on while the screen is rebuilt. */
final class Core {
    static { System.loadLibrary("drop"); }
    static native boolean start(byte[] setup);
    static native void say(byte[] message);
    static native float[] frame(float w, float h, float bottom, boolean dark, boolean still);
    static native byte[] frameText(int k);
    static native String at(float x, float y);
    static native void hover(String id);
    static native String hold(boolean on, float x, float y, int files);
    static native float[] icon(String name, float size, float r, float g, float b);
    static native byte[] sound(String kind);

    static final Handler main = new Handler(Looper.getMainLooper());
    static JSONObject state = new JSONObject();
    static Consumer<JSONObject> screen;                         // who shows the events, when there is somebody
    static Consumer<String> echo;                               // only for the automatic tests
    private static final List<JSONObject> late = new ArrayList<>();  // what nobody has seen yet
    private static Context app;
    private static boolean alive, awake;

    static boolean begin(Context c, String server, String origin) {
        if (alive) return true;
        app = c.getApplicationContext();
        JSONObject s = new JSONObject();
        put(s, "data", new File(app.getFilesDir(), "data").getPath());
        put(s, "cache", new File(app.getCacheDir(), "work").getPath());
        put(s, "downloads", new File(Environment.getExternalStoragePublicDirectory(Environment.DIRECTORY_DOWNLOADS), "Vault Drop").getPath());
        put(s, "kind", app.getResources().getConfiguration().smallestScreenWidthDp >= 600 ? "tablet" : "phone");
        put(s, "canChooseFolder", false);
        if (server != null) put(s, "server", server);
        if (origin != null) put(s, "origin", origin);
        alive = start(s.toString().getBytes(StandardCharsets.UTF_8));
        if (alive) watchNetwork();
        return alive;
    }
    /** Another Wi-Fi: everything is looked for again at once. */
    private static void watchNetwork() {
        ConnectivityManager m = app.getSystemService(ConnectivityManager.class);
        m.registerNetworkCallback(new NetworkRequest.Builder().addTransportType(NetworkCapabilities.TRANSPORT_WIFI).addTransportType(NetworkCapabilities.TRANSPORT_ETHERNET).build(), new ConnectivityManager.NetworkCallback() {
            @Override public void onAvailable(Network n) { main.post(() -> send("wake")); }
            @Override public void onLost(Network n) { main.post(() -> send("wake")); }
        });
    }

    static JSONObject put(JSONObject o, String k, Object v) { try { o.put(k, v); } catch (JSONException e) { throw new IllegalArgumentException(e); } return o; }
    /** A command: its name, then pairs of key and value. */
    static void send(String what, Object... more) { JSONObject m = put(new JSONObject(), "do", what); for (int i = 0; i < more.length; i += 2) put(m, (String) more[i], more[i + 1]); send(m); }
    static void send(JSONObject m) { if (alive) say(m.toString().getBytes(StandardCharsets.UTF_8)); }

    // ---- called by the core, on its own threads

    static void hear(byte[] json) {
        String s = new String(json, StandardCharsets.UTF_8);
        main.post(() -> {
            if (echo != null) echo.accept(s);
            JSONObject e;
            try { e = new JSONObject(s); } catch (JSONException x) { return; }
            String ev = e.optString("ev");
            if (ev.equals("state")) { state = e; keepAwake(e.optBoolean("awake")); if (screen != null) screen.accept(e); }
            else if (ev.equals("notify")) Keep.notice(app, e.optString("title"), e.optString("body"));
            else if (ev.equals("saved")) scan(e.optJSONArray("paths"));
            else if (screen != null) screen.accept(e);
            else if (!ev.equals("sound") && !ev.equals("wave")) late.add(e);
        });
    }
    static byte[] normal(byte[] t) { return Normalizer.normalize(new String(t, StandardCharsets.UTF_8), Normalizer.Form.NFC).getBytes(StandardCharsets.UTF_8); }
    static int open(byte[] uri) {
        try (ParcelFileDescriptor p = app.getContentResolver().openFileDescriptor(Uri.parse(new String(uri, StandardCharsets.UTF_8)), "r")) { return p == null ? -1 : p.detachFd(); }
        catch (Exception e) { return -1; }
    }

    static void show(Consumer<JSONObject> s) {
        screen = s;
        if (s == null) return;
        if (state.length() > 0) s.accept(state);
        List<JSONObject> all = new ArrayList<>(late);
        late.clear();
        for (JSONObject e : all) s.accept(e);
    }
    /** While files travel, the app stays awake with a notification that can be seen: Android would stop it. */
    private static void keepAwake(boolean on) {
        if (on == awake) { if (on) Keep.update(app); return; }
        Intent i = new Intent(app, Keep.class);
        try { if (on) app.startForegroundService(i); else app.stopService(i); awake = on; }
        catch (RuntimeException e) { awake = false; }  // not allowed from the background: it goes on as long as Android lets it
    }
    /** The photos in the gallery, the files in the file manager. */
    private static void scan(JSONArray paths) {
        if (paths == null || paths.length() == 0) return;
        String[] all = new String[paths.length()];
        for (int i = 0; i < all.length; i++) all[i] = paths.optString(i);
        MediaScannerConnection.scanFile(app, all, null, null);
    }
    static SharedPreferences memory() { return app.getSharedPreferences("app", Context.MODE_PRIVATE); }
}
