package com.vaultsemplice.drop;

import android.Manifest;
import android.app.Activity;
import android.content.ClipData;
import android.content.ClipDescription;
import android.content.ClipboardManager;
import android.content.Context;
import android.content.Intent;
import android.content.res.Configuration;
import android.graphics.Bitmap;
import android.graphics.Color;
import android.graphics.Insets;
import android.graphics.drawable.GradientDrawable;
import android.media.MediaPlayer;
import android.media.MediaScannerConnection;
import android.media.ThumbnailUtils;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.PersistableBundle;
import android.os.VibrationEffect;
import android.os.Vibrator;
import android.provider.DocumentsContract;
import android.util.Size;
import android.view.DragAndDropPermissions;
import android.view.DragEvent;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;
import android.view.inputmethod.InputMethodManager;
import android.webkit.MimeTypeMap;
import android.widget.EditText;
import android.widget.FrameLayout;
import android.widget.PopupMenu;
import android.widget.ScrollView;
import android.widget.TextView;

import org.json.JSONArray;
import org.json.JSONObject;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.ArrayList;
import java.util.Collections;
import java.util.HashMap;
import java.util.Iterator;
import java.util.List;
import java.util.Map;
import java.util.function.Supplier;

/** The screen of Vault Drop. It shows the state written by the core and sends back what is pressed. */
public final class MainActivity extends Activity {
    private static final int FILES = 1, FOLDER = 2, KEY = 3, NOTICES = 4;
    Kit k;
    private FrameLayout root, stage, toastPlace;
    private Kit.Box body, head, right, bottom, panel, cards, toasts;
    private SeaView sea;
    private View led, room, tray, empty, dock, shade, close;
    private TextView status, hint, panelTitle;
    private Kit.Mark fold;
    private ScrollView panelScroll, sheetScroll;
    private EditText trayPassword;
    private JSONObject state = new JSONObject(), words = new JSONObject();
    private final Map<String, String> shapes = new HashMap<>(), values = new HashMap<>();
    private final Map<Integer, Card> card = new HashMap<>();
    private final Map<String, Supplier<String>> written = new HashMap<>();
    private String sheetShape = "", pickTo = "", pickMode = "", pickWhat = "";
    private boolean folded, wide, good = true;
    private Insets bars = Insets.NONE;
    private int keyboard;

    private static final class Card { Kit.Box box; Kit.Bar bar; TextView info; EditText password; View names; String old = ""; boolean open; }

    private String L(String en, String it) { return state.optString("lang").equals("it") ? it : en; }
    private static List<JSONObject> list(JSONObject o, String key) { List<JSONObject> all = new ArrayList<>(); JSONArray a = o.optJSONArray(key); for (int i = 0; a != null && i < a.length(); i++) all.add(a.optJSONObject(i)); return all; }
    private static List<JSONArray> pairs(JSONObject o, String key) { List<JSONArray> all = new ArrayList<>(); JSONArray a = o.optJSONArray(key); for (int i = 0; a != null && i < a.length(); i++) all.add(a.optJSONArray(i)); return all; }
    private static int colour(String hex) { try { return Color.parseColor(hex); } catch (IllegalArgumentException e) { return Theme.BLUE; } }
    private boolean fresh(String key, Object now) { String s = String.valueOf(now); return !s.equals(shapes.put(key, s)); }
    private static FrameLayout.LayoutParams place(int w, int h, int gravity) { return new FrameLayout.LayoutParams(w, h, gravity); }
    private static void drop(View v) { if (v != null && v.getParent() != null) ((ViewGroup) v.getParent()).removeView(v); }

    // ------------------------------------------------------------------------------ start and end

    @Override protected void onCreate(Bundle saved) {
        super.onCreate(saved);
        k = new Kit(this);
        if (Build.VERSION.SDK_INT < 35) getWindow().setDecorFitsSystemWindows(false);
        getWindow().getAttributes().layoutInDisplayCutoutMode = WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_ALWAYS;
        root = new FrameLayout(this);
        root.setFocusableInTouchMode(true);
        setContentView(root);
        root.setOnApplyWindowInsetsListener((v, i) -> {
            bars = i.getInsets(WindowInsets.Type.systemBars() | WindowInsets.Type.displayCutout());
            keyboard = i.getInsets(WindowInsets.Type.ime()).bottom;
            arrange();
            return WindowInsets.CONSUMED;
        });
        if (!Core.begin(this, Test.server(this), Test.origin(this))) {
            TextView t = k.normal("Vault Drop cannot start: its folder cannot be written.\n\nVault Drop non parte: non può scrivere nella sua cartella.");
            t.setPadding(k.dp(24), k.dp(80), k.dp(24), 0);
            root.addView(t);
            return;
        }
        build();
        Core.show(this::hear);
        if (saved == null) take(getIntent());
        Test.drive(this);
    }
    @Override protected void onNewIntent(Intent i) { super.onNewIntent(i); setIntent(i); take(i); }
    @Override protected void onStart() { super.onStart(); Core.send("visible", "on", true); Core.send("wake"); getSystemService(android.app.NotificationManager.class).cancel(2); }
    @Override protected void onStop() { super.onStop(); Core.send("visible", "on", false); }
    @Override protected void onDestroy() { super.onDestroy(); if (!isChangingConfigurations()) Core.show(null); }
    @Override public void onConfigurationChanged(Configuration c) { super.onConfigurationChanged(c); if (sea == null) return; shapes.remove("look"); if (state.length() > 0) show(); arrange(); }
    @SuppressWarnings("deprecation") @Override public void onBackPressed() {
        if (state.optJSONObject("sheet") != null) closeSheet();
        else if (state.optJSONObject("tray") != null) Core.send("emptyTray");
        else if (state.optInt("busy") > 0) moveTaskToBack(true);
        else super.onBackPressed();
    }

    /** What another app gives: files, a text, or the link of a QR code. */
    private void take(Intent i) {
        String a = i == null || (i.getFlags() & Intent.FLAG_ACTIVITY_LAUNCHED_FROM_HISTORY) != 0 ? null : i.getAction();
        if (a == null) return;
        if (a.equals(Intent.ACTION_VIEW) && i.getData() != null) { Core.send("link", "link", i.getDataString()); return; }
        List<Uri> all = new ArrayList<>();
        if (a.equals(Intent.ACTION_SEND)) { Uri u = i.getParcelableExtra(Intent.EXTRA_STREAM); if (u != null) all.add(u); }
        else if (a.equals(Intent.ACTION_SEND_MULTIPLE)) { List<Uri> l = i.getParcelableArrayListExtra(Intent.EXTRA_STREAM); if (l != null) all.addAll(l); }
        else return;
        CharSequence t = i.getCharSequenceExtra(Intent.EXTRA_TEXT);
        if (!all.isEmpty()) bring(all, null, "", "");
        else if (t != null && t.length() > 0) Core.send("text", "text", t.toString());
    }
    private void bring(List<Uri> files, Uri folder, String to, String mode) {
        new Thread(() -> {
            JSONArray items = folder != null ? Found.folder(this, folder) : Found.files(this, files);
            if (items.length() == 0) { Core.main.post(() -> toast(L("The file cannot be read", "Il file non si legge"), true)); return; }
            Core.main.post(() -> Core.send("add", "items", items, "to", to, "mode", mode));
        }, "files").start();
    }

    // ----------------------------------------------------------------------------- the fixed parts

    private void build() {
        stage = new FrameLayout(this);
        sea = new SeaView(this);
        sea.tap = id -> Core.send("tap", "id", id);
        sea.dropped = this::dropped;
        stage.addView(sea, place(Kit.FILL, Kit.FILL, 0));
        body = k.column(0);
        body.addView(stage, Kit.at(Kit.FILL, 0, 1));
        root.addView(body, place(Kit.FILL, Kit.FILL, 0));
        toasts = k.column(8);
        toastPlace = new FrameLayout(this);
        toastPlace.addView(toasts, place(Kit.FILL, Kit.WRAP, Gravity.BOTTOM));
        root.addView(toastPlace, place(Kit.FILL, Kit.FILL, 0));
    }
    /** Gives every piece its place: bars of the phone, keyboard, one column or two. */
    private int emptyTop() { return getResources().getConfiguration().screenHeightDp < 520 ? room == null ? 76 : 92 : 150; }
    private void arrange() {
        if (sea == null || head == null) return;
        int w = root.getWidth(), low = Math.max(bars.bottom, keyboard);
        boolean two = w >= k.dp(760);
        if (two != wide) { wide = two; shapes.remove("cards"); if (panel != null) { drop(panel); panel = null; cards = null; card.clear(); showCards(); } }
        body.setOrientation(two ? Kit.Box.HORIZONTAL : Kit.Box.VERTICAL);
        stage.setLayoutParams(two ? Kit.at(0, Kit.FILL, 1) : Kit.at(Kit.FILL, 0, 1));
        body.setPadding(0, 0, 0, keyboard > 0 && shade == null ? keyboard : 0);
        boolean below = panel != null && !two;
        int side = k.dp(14), foot = (below ? 0 : keyboard > 0 ? 0 : bars.bottom) + k.dp(14);
        FrameLayout.LayoutParams p = (FrameLayout.LayoutParams) head.getLayoutParams();
        p.setMargins(bars.left + k.dp(18), bars.top + k.dp(14), 0, 0);
        p = (FrameLayout.LayoutParams) right.getLayoutParams();
        p.setMargins(0, bars.top + k.dp(10), (two && panel != null ? 0 : bars.right) + side, 0);
        p = (FrameLayout.LayoutParams) hint.getLayoutParams();
        p.setMargins(k.dp(20), bars.top + k.dp(room == null ? 62 : 84), k.dp(20), 0);
        if (empty != null) ((FrameLayout.LayoutParams) empty.getLayoutParams()).topMargin = k.dp(emptyTop());
        p = (FrameLayout.LayoutParams) bottom.getLayoutParams();
        p.setMargins(bars.left + side, 0, side, foot);
        p.width = w - (two && panel != null ? k.dp(350) : 0) > k.dp(520) ? k.dp(380) : Kit.FILL;
        if (panel != null) {
            panel.setLayoutParams(two ? Kit.at(k.dp(350) + bars.right, Kit.FILL, 0) : Kit.at(Kit.FILL, Kit.WRAP, 0));
            panel.setPadding(k.dp(18), two ? bars.top + k.dp(8) : k.dp(2), k.dp(14) + (two ? bars.right : 0), two ? 0 : folded ? bars.bottom : 0);
            cards.setPadding(0, 0, k.dp(4), (keyboard > 0 ? 0 : bars.bottom) + k.dp(12));
            boolean hide = !two && folded;
            panelScroll.setVisibility(hide ? View.GONE : View.VISIBLE);
            fold.setVisibility(two ? View.GONE : View.VISIBLE);
            fold.setRotation(hide ? 180 : 0);
        }
        toasts.setPadding(k.dp(16), 0, k.dp(16), low + k.dp(20));
        if (shade != null) shade.setPadding(bars.left + k.dp(12), bars.top + k.dp(12), bars.right + k.dp(12), low + k.dp(12));
        stage.requestLayout();
        sea.top = bars.top / k.d;
        bottom.post(() -> { float h = sea.getHeight() / k.d; sea.bottom = Math.min(h * .5f, (bottom.getHeight() + foot) / k.d + 8); });
    }

    private void hear(JSONObject e) {
        switch (e.optString("ev")) {
            case "state": state = e; show(); break;
            case "toast": toast(e.optString("text"), e.optBoolean("bad")); break;
            case "sound": sound(e.optString("kind")); break;
            case "pick": pick(e.optString("what"), e.optString("to"), e.optString("mode")); break;
            case "open": open(e.optString("path")); break;
            case "reveal": reveal(e.optString("path")); break;
            case "url": { Uri u = Uri.parse(e.optString("url")); if ("https".equalsIgnoreCase(u.getScheme()) || "http".equalsIgnoreCase(u.getScheme())) go(new Intent(Intent.ACTION_VIEW, u).addCategory(Intent.CATEGORY_BROWSABLE)); break; }
            case "copy": getSystemService(ClipboardManager.class).setPrimaryClip(clip(e.optString("text"))); break;
            case "trayEmpty": if (trayPassword != null) trayPassword.setText(""); break;
            case "allowNotify": if (Build.VERSION.SDK_INT >= 33 && checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS) != android.content.pm.PackageManager.PERMISSION_GRANTED) requestPermissions(new String[]{Manifest.permission.POST_NOTIFICATIONS}, NOTICES); break;
            case "wave": getSystemService(Vibrator.class).vibrate(VibrationEffect.createWaveform(new long[]{0, 70, 90, 70}, -1)); stage.animate().translationX(k.dp(9)).setDuration(60).withEndAction(() -> stage.animate().translationX(-k.dp(7)).setDuration(90).withEndAction(() -> stage.animate().translationX(0).setDuration(70))); break;
            default: break;
        }
    }
    /** The link of a meeting opens the way to this phone: Android does not show it in the small picture of the clipboard. */
    private static ClipData clip(String s) {
        ClipData d = ClipData.newPlainText("Vault Drop", s);
        PersistableBundle b = new PersistableBundle();
        b.putBoolean(Build.VERSION.SDK_INT >= 33 ? ClipDescription.EXTRA_IS_SENSITIVE : "android.content.extra.IS_SENSITIVE", s.contains("#k="));
        d.getDescription().setExtras(b);
        return d;
    }

    private void show() {
        words = state.optJSONObject("words") == null ? new JSONObject() : state.optJSONObject("words");
        boolean night = (getResources().getConfiguration().uiMode & Configuration.UI_MODE_NIGHT_MASK) == Configuration.UI_MODE_NIGHT_YES;
        String t = state.optString("theme");
        boolean dark = t.equals("dark") || !t.equals("light") && night;
        if (fresh("look", dark + state.optString("lang"))) { shapes.keySet().retainAll(Collections.singleton("look")); Theme.now = dark ? Theme.NIGHT : Theme.LIGHT; frame(); }
        JSONObject st = state.optJSONObject("status");
        if (st != null) { boolean g = st.optString("led").equals("ok"); if (fresh("led", g)) led.setBackground(dot(g ? Theme.now.ok : Theme.now.warn)); if (fresh("status", st.optString("text"))) status.setText(st.optString("text")); }
        if (fresh("hint", state.optString("hint"))) hint.setText(state.optString("hint"));
        if (fresh("room", state.optString("room"))) {
            drop(room);
            room = null;
            if (!state.optString("room").isEmpty()) { Kit.Box l = k.line(6); l.add(k.small(words.optString("code"))); l.add(k.text(state.optString("room"), 13.5f, Theme.now.muted, Kit.BOLD)); l.add(k.button("room.leave", words.optString("leave"), "", "plain", () -> Core.send("leave"))); head.add(l); room = l; }
        }
        if (fresh("empty", state.opt("empty"))) {
            drop(empty);
            JSONObject e = state.optJSONObject("empty");
            if (e != null) {
                Kit.Box c = k.column(12);
                c.add(Kit.middle(k.text(e.optString("title"), 25, Theme.now.text, Kit.BOLD)));
                c.add(Kit.middle(k.text(e.optString("text"), 15.5f, Theme.now.muted, Kit.PLAIN)));
                c.add(k.button("empty.connect", words.optString("qr"), "qrcode", "", () -> Core.send("connect")), Kit.at(Kit.WRAP, Kit.WRAP, 0));
                ((Kit.Box.LayoutParams) c.getChildAt(2).getLayoutParams()).gravity = Gravity.CENTER_HORIZONTAL;
                if (!e.optString("far").isEmpty()) { TextView f = k.text(e.optString("far"), 13.5f, Theme.now.text, Kit.PLAIN); f.setBackground(k.shape(Theme.now.accentSoft, 0, 10)); f.setPadding(k.dp(14), k.dp(12), k.dp(14), k.dp(12)); c.add(f); }
                FrameLayout.LayoutParams p = place(Math.min(k.dp(430), getResources().getDisplayMetrics().widthPixels - k.dp(48)), Kit.WRAP, Gravity.CENTER_HORIZONTAL | Gravity.TOP);
                p.topMargin = k.dp(emptyTop());
                stage.addView(c, p);
                empty = c;
            } else empty = null;
        }
        StringBuilder who = new StringBuilder(st == null ? "" : st.optString("text"));
        if (!state.optString("hint").isEmpty()) who.append(". ").append(state.optString("hint"));
        sea.describe(who.toString());
        showTray();
        showCards();
        showSheet();
        arrange();
    }
    private GradientDrawable dot(int q) { GradientDrawable g = new GradientDrawable(); g.setShape(GradientDrawable.OVAL); g.setColor(q); return g; }

    /** The pieces that change only with the colours or the language. */
    private void frame() {
        for (View v : new View[]{head, right, hint, bottom, empty, panel, shade}) drop(v);
        k.named.clear();
        card.clear();
        room = tray = empty = shade = null;
        panel = cards = null;
        trayPassword = null;
        sheetShape = "";
        root.setBackgroundColor(Theme.now.bg);
        WindowInsetsController w = getWindow().getInsetsController();
        int light = WindowInsetsController.APPEARANCE_LIGHT_STATUS_BARS | WindowInsetsController.APPEARANCE_LIGHT_NAVIGATION_BARS;
        if (w != null) w.setSystemBarsAppearance(Theme.now.dark ? 0 : light, light);
        sea.look();
        head = k.column(0);
        Kit.Box l = k.line(9);
        led = new View(this);
        l.add(led, Kit.at(k.dp(9), k.dp(9), 0));
        status = k.text("", 13.5f, Theme.now.muted, Kit.MEDIUM);
        l.add(status);
        l.setMinimumHeight(k.dp(36));
        head.add(l);
        stage.addView(head, place(Kit.WRAP, Kit.WRAP, Gravity.TOP | Gravity.START));
        right = k.line(8);
        right.add(k.button("top.connect", words.optString("connect"), "qrcode", "primary", () -> Core.send("connect")));
        View gear = k.button("top.settings", "", "gear", "", () -> Core.send("settings"));
        gear.setContentDescription(words.optString("settings"));
        right.add(gear);
        stage.addView(right, place(Kit.WRAP, Kit.WRAP, Gravity.TOP | Gravity.END));
        hint = Kit.middle(k.small(""));
        stage.addView(hint, place(Kit.FILL, Kit.WRAP, Gravity.TOP));
        Kit.Box d = k.line(8);
        d.fill(k.button("dock.files", words.optString("files"), "file", "", () -> pick("files", "", "")));
        d.fill(k.button("dock.folder", words.optString("folder"), "folder-open", "", () -> pick("folder", "", "")));
        d.fill(k.button("dock.text", words.optString("text"), "message", "", () -> Core.send("text", "text", "")));
        dock = d;
        bottom = k.column(10);
        bottom.add(d);
        stage.addView(bottom, place(Kit.FILL, Kit.WRAP, Gravity.BOTTOM));
        bottom.addOnLayoutChangeListener((v, a, b, c, e, f, g, h, i) -> { if (e - b != i - g) arrange(); });
    }

    // ---------------------------------------------------------------- what is ready to go, and the cards

    private void showTray() {
        JSONObject t = state.optJSONObject("tray");
        if (!fresh("tray", t)) return;
        boolean had = tray != null, writing = trayPassword != null && trayPassword.hasFocus();
        String typed = trayPassword == null ? "" : trayPassword.getText().toString(), mode = t == null ? "" : t.optString("mode");
        if (t == null) { drop(tray); tray = null; trayPassword = null; if (writing) hideKeyboard(); return; }
        if (!had) folded = true;
        // the same field stays in place while the words around it change: the keyboard must not close
        if (had && writing && trayPassword != null && t.optBoolean("password") && mode.equals(values.get("trayMode"))) { k.edge(trayPassword, t.optBoolean("passwordBad")); TextView why = (TextView) tray.getTag(); why.setText(t.optString("why")); why.setTextColor(t.optBoolean("bad") ? Theme.now.bad : Theme.now.muted); return; }
        values.put("trayMode", mode);
        drop(tray);
        trayPassword = null;
        Kit.Box c = k.column(11), two = k.column(1), small = k.line(0), modes = k.line(4);
        c.setBackground(k.shape(Theme.now.panel, Theme.now.strong, 14));
        c.setElevation(k.dp(4));
        c.setPadding(k.dp(14), k.dp(10), k.dp(14), k.dp(14));
        c.setClickable(true);
        two.add(Kit.one(k.strong(t.optString("title")))).add(Kit.one(k.small(t.optString("sub"))));
        small.add(k.button("tray.add", words.optString("add"), "plus", "icon", () -> pick("files", "", ""))).add(k.button("tray.empty", words.optString("empty"), "xmark", "icon", () -> Core.send("emptyTray")));
        c.add(k.beside(null, two, small));
        modes.setBackground(k.shape(Theme.now.soft, Theme.now.border, 10));
        modes.setPadding(k.dp(4), k.dp(4), k.dp(4), k.dp(4));
        for (JSONArray m : pairs(t, "modes")) {
            String id = m.optString(0);
            TextView b = Kit.middle(k.text(m.optString(1), 13.5f, id.equals(mode) ? Theme.now.accent : Theme.now.muted, Kit.MEDIUM));
            b.setGravity(Gravity.CENTER);
            b.setMinHeight(k.dp(38));
            if (id.equals(mode)) b.setBackground(k.shape(Theme.now.panel, Theme.now.strong, 7));
            b.setSelected(id.equals(mode));
            b.setOnClickListener(v -> Core.send("mode", "value", id));
            k.named.put("tray.mode." + id, b);
            modes.fill(b);
        }
        c.add(modes);
        TextView why = k.text(t.optString("why"), 13, t.optBoolean("bad") ? Theme.now.bad : Theme.now.muted, Kit.PLAIN);
        c.add(why);
        c.setTag(why);
        if (t.optBoolean("password")) {
            trayPassword = k.field("tray.password", typed, words.optString("password"), words.optString("password"), 200, true, false, v -> { k.edge(trayPassword, false); Core.send("trayPassword", "value", v); }, this::hideKeyboard);
            k.edge(trayPassword, t.optBoolean("passwordBad"));
            c.add(k.withEye(trayPassword, "tray.eye", words.optString("show")));
            if (writing) trayPassword.requestFocus();
        }
        if (t.optBoolean("photos")) c.add(k.beside(null, k.small(words.optString("clean")), k.toggle("tray.clean", t.optBoolean("clean"), words.optString("clean"), on -> Core.send("clean", "on", on))));
        if (t.optBoolean("all")) c.add(k.button("tray.all", words.optString("all"), "users", "", () -> Core.send("everyone")));
        bottom.addView(c, 0, Kit.at(Kit.FILL, Kit.WRAP, 0));
        ((Kit.Box.LayoutParams) dock.getLayoutParams()).topMargin = k.dp(10);
        tray = c;
    }

    private void showCards() {
        List<JSONObject> all = list(state, "cards");
        if (all.isEmpty()) { card.clear(); drop(panel); panel = cards = null; folded = false; return; }
        if (panel == null) {
            panel = k.column(0);
            panel.setBackgroundColor(Theme.now.bg);
            panelTitle = Kit.one(k.strong(words.optString("transfers")));
            fold = k.new Mark("chevron-down", Theme.now.muted, 15);
            View clear = k.button("cards.clear", words.optString("clear"), "", "plain", () -> Core.send("clearFinished"));
            Kit.Box h = k.beside(null, panelTitle, clear).add(fold);
            h.setMinimumHeight(k.dp(48));
            h.setOnClickListener(v -> { if (!wide) { folded = !folded; arrange(); } });
            View edge = new View(this);
            edge.setBackgroundColor(Theme.now.border);
            if (!wide) { Kit.Box.LayoutParams p = Kit.at(Kit.FILL, Math.max(1, k.dp(1)), 0); p.setMargins(-k.dp(18), -k.dp(2), -k.dp(14), 0); panel.addView(edge, p); }
            panel.add(h);
            panelScroll = new ScrollView(this) {
                // on a phone the cards take at most a third of the screen
                @Override protected void onMeasure(int w, int h) { super.onMeasure(w, wide ? h : MeasureSpec.makeMeasureSpec(Math.max(k.dp(110), root.getHeight() * 3 / 10), MeasureSpec.AT_MOST)); }
            };
            cards = k.column(0);
            panelScroll.addView(cards);
            panel.add(panelScroll, wide ? Kit.at(Kit.FILL, 0, 1) : Kit.at(Kit.FILL, Kit.WRAP, 0));
            body.addView(panel);
        }
        Map<Integer, Boolean> now = new HashMap<>();
        int place = 0, before = card.size();
        for (JSONObject c : all) {
            int id = c.optInt("id");
            now.put(id, true);
            Card x = card.get(id);
            if (x == null) { x = new Card(); x.box = k.column(10); x.box.setPadding(0, k.dp(12), 0, k.dp(14)); card.put(id, x); if (before > 0 || state.optJSONObject("tray") == null) folded = false; panelScroll.scrollTo(0, 0); }
            String still = still(c);
            if (!still.equals(x.old)) { x.old = still; build(x, id, c); }
            if (x.bar != null) x.bar.value(c.optDouble("bar"));
            if (x.info != null && !x.info.getText().toString().equals(c.optString("info"))) x.info.setText(c.optString("info"));
            if (cards.indexOfChild(x.box) != place) { drop(x.box); cards.addView(x.box, place, Kit.at(Kit.FILL, Kit.WRAP, 0)); }
            place++;
        }
        for (Iterator<Map.Entry<Integer, Card>> i = card.entrySet().iterator(); i.hasNext();) { Map.Entry<Integer, Card> e = i.next(); if (!now.containsKey(e.getKey())) { drop(e.getValue().box); i.remove(); } }
        panelTitle.setText(words.optString("transfers") + (all.size() > 1 ? "  " + all.size() : ""));
    }
    /** What a card looks like, without what moves: only the bar and its words change many times a second. */
    private static String still(JSONObject c) {
        StringBuilder s = new StringBuilder();
        for (Iterator<String> i = c.keys(); i.hasNext();) { String n = i.next(); if (n.equals("info")) s.append(c.optString(n).isEmpty()); else if (n.equals("bar")) s.append(c.isNull(n)); else s.append(n).append(c.opt(n)); }
        return s.toString();
    }
    private void act(int id, String a, Object... more) { JSONObject m = new JSONObject(); Core.put(m, "do", "card"); Core.put(m, "id", id); Core.put(m, "act", a); for (int i = 0; i < more.length; i += 2) Core.put(m, (String) more[i], more[i + 1]); Core.send(m); }

    private void build(Card x, int id, JSONObject c) {
        String typed = x.password == null ? "" : x.password.getText().toString(), key = "card." + id + ".";
        boolean writing = x.password != null && x.password.hasFocus();
        x.box.removeAllViews();
        x.bar = null; x.info = null; x.password = null; x.names = null;
        Kit.Box two = k.column(1), small = k.line(0);
        two.add(Kit.one(k.strong(c.optString("title")))).add(Kit.one(k.small(c.optString("sub"))));
        for (JSONObject b : list(c, "small")) { String a = b.optString("id"); View v = k.button(key + a, b.optString("label"), b.optString("icon"), "icon", () -> act(id, a)); Kit.enable(v, !b.optBoolean("off")); small.add(v); }
        Kit.Sign sign = k.new Sign(c.optString("icon"), c.optBoolean("off") ? Theme.now.muted : colour(c.optString("color")), 42);
        if (!c.optString("image").isEmpty()) picture(c.optString("image"), sign);
        x.box.add(k.beside(sign, two, small));
        if (c.has("bar") && !c.isNull("bar")) { x.bar = k.new Bar(colour(c.optString("color"))); x.box.add(x.bar); }
        if (!c.optString("said").isEmpty()) {
            String s = c.optString("said");
            TextView t = k.normal(s.length() > 3000 ? s.substring(0, 3000) + "…" : s);
            t.setMaxLines(9);
            t.setEllipsize(android.text.TextUtils.TruncateAt.END);
            t.setBackground(k.shape(Theme.now.soft, 0, 10));
            t.setPadding(k.dp(12), k.dp(10), k.dp(12), k.dp(10));
            t.setTextIsSelectable(true);
            x.box.add(t);
        }
        if (!c.optString("info").isEmpty()) { x.info = k.text(c.optString("info"), 13.5f, c.optBoolean("bad") ? Theme.now.bad : Theme.now.muted, Kit.PLAIN); x.box.add(x.info); }
        JSONObject p = c.optJSONObject("password");
        if (p != null) {
            Runnable go = () -> { String v = x.password.getText().toString(); if (!v.isEmpty()) { hideKeyboard(); act(id, "password", "value", v); } };
            x.password = k.field(key + "password", typed, p.optString("ph"), p.optString("ph"), 200, true, false, v -> k.edge(x.password, false), go);
            k.edge(x.password, !p.optString("why").isEmpty());
            View b = k.button(key + "unlock", p.optString("label"), "", "primary", go);
            Kit.enable(b, !p.optBoolean("busy"));
            x.box.add(k.beside(null, k.withEye(x.password, key + "eye", words.optString("show")), b));
            if (!p.optString("why").isEmpty()) x.box.add(k.text(p.optString("why"), 13.5f, Theme.now.bad, Kit.PLAIN));
            if (writing) x.password.requestFocus();
        }
        if (!list(c, "acts").isEmpty()) { Kit.Flow f = k.new Flow(); for (JSONObject b : list(c, "acts")) { String a = b.optString("id"); f.addView(k.button(key + a, b.optString("label"), b.optString("icon"), b.optString("tone").equals("primary") ? "primary" : "", () -> act(id, a))); } x.box.add(f); }
        if (c.has("names")) {
            x.names = names(c);
            x.names.setVisibility(x.open ? View.VISIBLE : View.GONE);
            x.box.add(k.button(key + "names", c.optString("namesTitle"), "", "plain", () -> { x.open = !x.open; x.names.setVisibility(x.open ? View.VISIBLE : View.GONE); }), Kit.at(Kit.WRAP, Kit.WRAP, 0));
            x.box.add(x.names);
        }
        View edge = new View(this);
        edge.setBackgroundColor(Theme.now.border);
        Kit.Box.LayoutParams l = Kit.at(Kit.FILL, Math.max(1, k.dp(1)), 0);
        l.bottomMargin = -k.dp(14);
        l.topMargin = k.dp(3);
        x.box.add(edge, l);
    }
    private View names(JSONObject c) { Kit.Box l = k.column(7); for (JSONArray n : pairs(c, c.has("names") ? "names" : "items")) l.add(k.beside(null, Kit.one(k.text(n.optString(0), 13.5f, Theme.now.text, Kit.PLAIN)), k.small(n.optString(1)))); return l; }
    private void picture(String path, Kit.Sign sign) {
        new Thread(() -> { try { Bitmap b = ThumbnailUtils.createImageThumbnail(new File(path), new Size(k.dp(84), k.dp(84)), null); Core.main.post(() -> sign.picture(b)); } catch (IOException | RuntimeException e) { /* the icon stays */ } }, "picture").start();
    }

    // ---------------------------------------------------------------------------------- the windows

    private void closeSheet() { JSONObject s = state.optJSONObject("sheet"); if (s != null) { hideKeyboard(); Core.send("sheet", "id", s.optInt("id"), "act", "close"); } }
    private void sheetAct(int id, String a, Object... more) {
        JSONObject m = new JSONObject(), v = new JSONObject();
        for (Map.Entry<String, Supplier<String>> e : written.entrySet()) Core.put(v, e.getKey(), e.getValue().get());
        Core.put(m, "do", "sheet"); Core.put(m, "id", id); Core.put(m, "act", a); Core.put(m, "values", v);
        for (int i = 0; i < more.length; i += 2) Core.put(m, (String) more[i], more[i + 1]);
        Core.send(m);
    }
    private View sheetButton(int id, JSONObject b) { String a = b.optString("id"), tone = b.optString("tone"); return k.button("sheet." + a, b.optString("label"), b.optString("icon"), tone.equals("primary") ? "primary" : tone.equals("bad") ? "danger" : "", () -> { hideKeyboard(); sheetAct(id, a); }); }

    private void showSheet() {
        JSONObject s = state.optJSONObject("sheet");
        if (s == null) { if (shade != null) { drop(shade); shade = null; sheetShape = ""; written.clear(); hideKeyboard(); } return; }
        int id = s.optInt("id");
        boolean live = s.optString("name").equals("settings");
        String now = id + "/" + s.optInt("version") + "/" + (live ? "" : s.opt("parts"));
        if (now.equals(sheetShape)) return;
        int keep = sheetShape.startsWith(id + "/") && sheetScroll != null ? sheetScroll.getScrollY() : 0;
        sheetShape = now;
        drop(shade);
        written.clear();
        String submit = "";
        for (JSONObject p : list(s, "parts")) if (p.optString("k").equals("buttons")) { submit = ""; for (JSONObject b : list(p, "items")) if (b.optString("tone").equals("primary")) submit = b.optString("id"); }
        String enter = submit;
        Kit.Box in = k.column(15);
        EditText first = null;
        Theme t = Theme.now;
        for (JSONObject p : list(s, "parts")) {
            String pid = p.optString("id"), label = p.optString("label");
            switch (p.optString("k")) {
                case "text": {
                    String tone = p.optString("tone");
                    TextView w = k.text(p.optString("v"), tone.equals("hint") ? 13.5f : 15, tone.equals("hint") ? t.muted : tone.equals("good") ? t.ok : tone.equals("bad") ? t.bad : t.text, tone.equals("good") ? Kit.MEDIUM : Kit.PLAIN);
                    in.add(p.optString("icon").isEmpty() ? w : k.beside(k.new Mark(p.optString("icon"), tone.equals("good") ? t.ok : t.muted, 16), w, null));
                    break;
                }
                case "title": in.add(k.strong(p.optString("v"))); break;
                case "quote": { TextView w = k.normal(p.optString("v")); w.setBackground(k.shape(t.soft, 0, 10)); w.setPadding(k.dp(12), k.dp(10), k.dp(12), k.dp(10)); in.add(w); break; }
                case "digits": in.add(Kit.middle(k.text(p.optString("v"), 42, t.text, Kit.BOLD))); break;
                case "code": in.add(k.column(2).add(Kit.middle(k.small(label))).add(Kit.middle(k.text(p.optString("v"), 25, t.text, Kit.BOLD)))); break;
                case "qr": { View q = k.new Qr(p.optInt("size"), p.optString("cells")); q.setContentDescription(label); Kit.Box.LayoutParams l = Kit.at(Kit.WRAP, Kit.WRAP, 0); l.gravity = Gravity.CENTER_HORIZONTAL; in.add(q, l); break; }
                case "file": in.add(k.beside(k.new Sign(p.optString("icon"), colour(p.optString("color")), 56), k.column(3).add(k.text(p.optString("title"), 16.5f, t.text, Kit.MEDIUM)).add(k.small(p.optString("sub"))), null)); break;
                case "names": in.add(names(p)); break;
                case "buttons": { Kit.Box c = k.column(8); List<JSONObject> all = list(p, "items"); all.sort((a, b) -> (b.optString("tone").equals("primary") ? 1 : 0) - (a.optString("tone").equals("primary") ? 1 : 0)); for (JSONObject b : all) c.add(sheetButton(id, b)); in.add(c); break; }
                case "grid": {
                    Kit.Box c = k.column(8), l = null;
                    List<JSONObject> all = list(p, "items");
                    for (int i = 0; i < all.size(); i++) { if (i % 2 == 0) { l = k.line(8); l.setGravity(Gravity.FILL_VERTICAL); c.add(l); } View b = sheetButton(id, all.get(i)); b.setMinimumHeight(k.dp(54)); l.add(b, Kit.at(0, Kit.FILL, 1)); }
                    if (all.size() % 2 == 1) l.fill(new View(this));
                    in.add(c);
                    break;
                }
                case "field": {
                    boolean area = p.optBoolean("area");
                    EditText f = k.field("sheet." + pid, p.optString("v"), p.optString("ph"), label, Math.max(0, p.optInt("max")), false, area, live ? v -> sheetAct(id, pid, "value", v) : null, () -> { hideKeyboard(); if (!enter.isEmpty()) sheetAct(id, enter); });
                    f.setContentDescription(label);
                    written.put(pid, () -> f.getText().toString());
                    in.add(k.column(7).add(k.text(label, 13.5f, t.text, Kit.MEDIUM)).add(f));
                    if (first == null) first = f;
                    break;
                }
                case "select": {
                    List<JSONArray> all = pairs(p, "options");
                    String[] v = {p.optString("v")};
                    String shown = "";
                    for (JSONArray o : all) if (o.optString(0).equals(v[0])) shown = o.optString(1);
                    View[] b = new View[1];
                    b[0] = k.button("sheet." + pid, shown, "chevron-down", "", () -> {
                        PopupMenu m = new PopupMenu(this, b[0], Gravity.END);
                        for (int i = 0; i < all.size(); i++) m.getMenu().add(0, i, i, all.get(i).optString(1));
                        m.setOnMenuItemClickListener(x -> { v[0] = all.get(x.getItemId()).optString(0); ((TextView) ((ViewGroup) b[0]).getChildAt(0)).setText(x.getTitle()); if (p.optBoolean("live")) sheetAct(id, pid, "value", v[0]); return true; });
                        m.show();
                    });
                    b[0].setContentDescription(label + ": " + shown);
                    written.put(pid, () -> v[0]);
                    in.add(k.beside(null, k.text(label, 14, t.text, Kit.MEDIUM), b[0]));
                    break;
                }
                case "toggle": in.add(k.beside(k.new Mark(p.optString("icon"), t.muted, 17), k.column(1).add(k.normal(label)).add(k.small(p.optString("hint"))), k.toggle("sheet." + pid, p.optBoolean("on"), label, on -> sheetAct(id, pid, "on", on)))); break;
                case "colors": {
                    Kit.Flow l = k.new Flow();
                    JSONArray all = p.optJSONArray("colors");
                    for (int i = 0; all != null && i < all.length(); i++) {
                        int n = i;
                        FrameLayout f = new FrameLayout(this);
                        View v = new View(this);
                        v.setBackground(dot(colour(all.optString(i))));
                        FrameLayout.LayoutParams q = place(k.dp(30), k.dp(30), Gravity.CENTER);
                        q.setMargins(k.dp(6), k.dp(6), k.dp(6), k.dp(6));
                        f.addView(v, q);
                        if (i == p.optInt("v")) { GradientDrawable g = dot(Color.TRANSPARENT); g.setStroke(k.dp(2), t.text); f.setBackground(g); }
                        f.setContentDescription(label + " " + (i + 1));
                        f.setOnClickListener(x -> { for (int j = 0; j < l.getChildCount(); j++) l.getChildAt(j).setBackground(null); GradientDrawable g = dot(Color.TRANSPARENT); g.setStroke(k.dp(2), t.text); f.setBackground(g); sheetAct(id, pid, "value", n); });
                        k.named.put("sheet.color." + i, f);
                        l.addView(f);
                    }
                    in.add(k.column(7).add(k.text(label, 13.5f, t.text, Kit.MEDIUM)).add(l));
                    break;
                }
                case "line": in.add(k.beside(null, Kit.one(k.normal(p.optString("v"))), k.button("sheet." + pid, label, "", "plain", () -> sheetAct(id, pid)))); break;
                default: break;
            }
        }
        Kit.Box sheet = k.column(0);
        sheet.setBackground(k.shape(t.panel, t.strong, 18));
        sheet.setElevation(k.dp(8));
        sheet.setClickable(true);
        close = k.button("sheet.close", words.optString("close"), "xmark", "icon", this::closeSheet);
        TextView title = k.text(s.optString("title"), 19, t.text, Kit.BOLD);
        if (Build.VERSION.SDK_INT >= 28) title.setAccessibilityHeading(true);
        Kit.Box h = k.beside(null, title, close);
        h.setPadding(k.dp(20), k.dp(12), k.dp(10), k.dp(4));
        sheet.add(h);
        sheetScroll = new ScrollView(this);
        in.setPadding(k.dp(20), k.dp(8), k.dp(20), k.dp(20));
        sheetScroll.addView(in);
        sheet.add(sheetScroll);
        FrameLayout f = new FrameLayout(this);
        f.setBackgroundColor(0x73080e1a);
        f.setOnClickListener(v -> closeSheet());
        int w = getResources().getDisplayMetrics().widthPixels;
        boolean phone = w < k.dp(560);
        f.addView(sheet, place(phone ? Kit.FILL : k.dp(470), Kit.WRAP, phone ? Gravity.BOTTOM : Gravity.CENTER));
        root.addView(f, root.indexOfChild(toastPlace), place(Kit.FILL, Kit.FILL, 0));
        shade = f;
        if (Build.VERSION.SDK_INT >= 28) f.setAccessibilityPaneTitle(s.optString("title"));
        if (keep > 0) { int y = keep; sheetScroll.post(() -> sheetScroll.scrollTo(0, y)); }
        if (first != null && !live && !s.optString("name").equals("connect")) { EditText e = first; e.requestFocus(); e.post(() -> getSystemService(InputMethodManager.class).showSoftInput(e, 0)); }
    }
    private void hideKeyboard() { root.requestFocus(); getSystemService(InputMethodManager.class).hideSoftInputFromWindow(root.getWindowToken(), 0); }

    private void toast(String s, boolean bad) {
        TextView t = k.text(s, 14, bad ? Color.WHITE : Theme.now.bg, Kit.MEDIUM);
        t.setBackground(k.shape(bad ? 0xffc2352f : Theme.now.text, 0, 11));
        t.setPadding(k.dp(16), k.dp(11), k.dp(16), k.dp(11));
        t.setMaxWidth(k.dp(480));
        t.setAccessibilityLiveRegion(View.ACCESSIBILITY_LIVE_REGION_POLITE);
        Kit.Box.LayoutParams p = Kit.at(Kit.WRAP, Kit.WRAP, 0);
        p.gravity = Gravity.CENTER_HORIZONTAL;
        toasts.add(t, p);
        Core.main.postDelayed(() -> drop(t), (long) (Math.min(8, 3 + s.length() / 30.0) * 1000));
    }
    private void sound(String kind) {
        try {
            File f = new File(getCacheDir(), "sound-" + kind + ".wav");
            if (!f.exists()) { byte[] b = Core.sound(kind); if (b.length == 0) return; Files.write(f.toPath(), b); }
            MediaPlayer m = new MediaPlayer();
            m.setAudioAttributes(new android.media.AudioAttributes.Builder().setUsage(android.media.AudioAttributes.USAGE_NOTIFICATION_EVENT).build());
            m.setDataSource(f.getPath());
            m.setOnCompletionListener(MediaPlayer::release);
            m.prepare();
            m.start();
        } catch (IOException | RuntimeException e) { /* no sound */ }
    }

    // ------------------------------------------------------------------------- files of the phone

    private void go(Intent i) { try { startActivity(i); } catch (RuntimeException e) { toast(L("No app on this phone opens it", "Nessuna app di questo telefono lo apre"), true); } }
    private void pick(String what, String to, String mode) {
        pickWhat = what; pickTo = to; pickMode = mode;
        boolean folder = what.equals("folder");
        Intent i = new Intent(folder ? Intent.ACTION_OPEN_DOCUMENT_TREE : Intent.ACTION_OPEN_DOCUMENT);
        if (!folder) i.addCategory(Intent.CATEGORY_OPENABLE).setType("*/*").putExtra(Intent.EXTRA_ALLOW_MULTIPLE, what.equals("files"));
        try { startActivityForResult(i, folder ? FOLDER : what.equals("files") ? FILES : KEY); } catch (RuntimeException e) { toast(L("This phone has no file picker", "Questo telefono non ha un selettore di file"), true); }
    }
    @Override protected void onActivityResult(int request, int result, Intent i) {
        super.onActivityResult(request, result, i);
        if (result != RESULT_OK || i == null) return;
        if (request == KEY && i.getData() != null) {
            String text = Found.text(this, i.getData());
            if (text == null) toast(L("The file cannot be read", "Il file non si legge"), true); else Core.send("key", "what", pickWhat, "to", pickTo, "text", text);
        } else if (request == FOLDER && i.getData() != null) bring(null, i.getData(), pickTo, pickMode);
        else if (request == FILES) { List<Uri> all = uris(i.getClipData()); if (all.isEmpty() && i.getData() != null) all.add(i.getData()); bring(all, null, pickTo, pickMode); }
    }
    private static List<Uri> uris(ClipData c) { List<Uri> all = new ArrayList<>(); for (int n = 0; c != null && n < c.getItemCount(); n++) if (c.getItemAt(n).getUri() != null) all.add(c.getItemAt(n).getUri()); return all; }
    private void dropped(DragEvent e) {
        List<Uri> all = uris(e.getClipData());
        String to = Core.hold(false, e.getX() / k.d, e.getY() / k.d - sea.top, 0);
        if (all.isEmpty()) return;
        DragAndDropPermissions p = requestDragAndDropPermissions(e);  // kept until the screen closes: the files are read later
        if (p != null) bring(all, null, to, "");
    }
    private void open(String path) {
        int dot = path.lastIndexOf('.');
        String known = MimeTypeMap.getSingleton().getMimeTypeFromExtension(dot < 0 ? "" : path.substring(dot + 1).toLowerCase(java.util.Locale.ROOT)), type = known == null ? "application/octet-stream" : known;
        MediaScannerConnection.scanFile(this, new String[]{path}, null, (p, uri) -> Core.main.post(() -> { if (uri == null) reveal(path); else go(new Intent(Intent.ACTION_VIEW).setDataAndType(uri, type).addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION)); }));
    }
    private void reveal(String path) {
        Uri u = DocumentsContract.buildDocumentUri("com.android.externalstorage.documents", "primary:Download/Vault Drop");
        try { startActivity(new Intent(Intent.ACTION_VIEW).setDataAndType(u, DocumentsContract.Document.MIME_TYPE_DIR).addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION)); }
        catch (RuntimeException e) { go(new Intent(android.app.DownloadManager.ACTION_VIEW_DOWNLOADS)); }
    }
    SeaView sea() { return sea; }
}
