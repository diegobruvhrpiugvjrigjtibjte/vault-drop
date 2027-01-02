package com.vaultsemplice.drop;

import android.net.LocalServerSocket;
import android.net.LocalSocket;
import android.view.View;
import android.widget.EditText;
import android.widget.Switch;

import org.json.JSONObject;

import java.io.BufferedReader;
import java.io.IOException;
import java.io.InputStreamReader;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;

/** Only in the test package: a program on the computer presses the buttons and reads every event (apps/tests/android.mjs). */
final class Test {
    private static OutputStream out;
    private static MainActivity now;
    static String server(MainActivity a) { return a.getIntent().getStringExtra("server"); }
    static String origin(MainActivity a) { return a.getIntent().getStringExtra("origin"); }
    private static synchronized void print(String s) { if (out != null) try { out.write((s + "\n").getBytes(StandardCharsets.UTF_8)); out.flush(); } catch (IOException e) { out = null; } }
    private static void said(String ev, String id, boolean ok) { JSONObject o = new JSONObject(); Core.put(o, "ev", ev); Core.put(o, "id", id); Core.put(o, "ok", ok); print(o.toString()); }

    static void drive(MainActivity a) {
        boolean first = now == null;
        now = a;
        if (!first) return;
        java.util.concurrent.ExecutorService line = java.util.concurrent.Executors.newSingleThreadExecutor();
        Core.echo = s -> line.execute(() -> print(s));
        new Thread(() -> {
            try (LocalServerSocket s = new LocalServerSocket("vault-drop-test")) {
                while (true) {
                    LocalSocket c = s.accept();
                    synchronized (Test.class) { out = c.getOutputStream(); }
                    Core.main.post(() -> Core.send("resend"));
                    BufferedReader r = new BufferedReader(new InputStreamReader(c.getInputStream(), StandardCharsets.UTF_8));
                    for (String l; (l = r.readLine()) != null;) { String m = l; Core.main.post(() -> run(m)); }
                }
            } catch (IOException e) { /* the end */ }
        }, "test").start();
    }
    private static void run(String l) {
        JSONObject m;
        try { m = new JSONObject(l); } catch (org.json.JSONException e) { return; }
        if (m.has("press")) {
            View v = now.k.named.get(m.optString("press"));
            boolean ok = v != null && v.isAttachedToWindow();
            if (ok) { if (v instanceof Switch) ((Switch) v).toggle(); else v.performClick(); }
            said("pressed", m.optString("press"), ok);
        } else if (m.has("write")) {
            View v = now.k.named.get(m.optString("write"));
            boolean ok = v instanceof EditText && v.isAttachedToWindow();
            if (ok) { v.requestFocus(); ((EditText) v).setText(m.optString("value")); ((EditText) v).setSelection(((EditText) v).length()); }
            said("written", m.optString("write"), ok);
        } else if (m.has("tap")) { String id = now.sea().firstBubble(); if (!id.isEmpty()) Core.send("tap", "id", id); said("tapped", id, !id.isEmpty()); }
        else Core.send(m);
    }
}
