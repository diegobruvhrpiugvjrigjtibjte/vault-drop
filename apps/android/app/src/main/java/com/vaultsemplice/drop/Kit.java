package com.vaultsemplice.drop;

import android.content.Context;
import android.content.res.ColorStateList;
import android.graphics.Bitmap;
import android.graphics.BitmapShader;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Matrix;
import android.graphics.Paint;
import android.graphics.Shader;
import android.graphics.Typeface;
import android.graphics.drawable.Drawable;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.RippleDrawable;
import android.text.Editable;
import android.text.InputFilter;
import android.text.InputType;
import android.text.TextUtils;
import android.text.TextWatcher;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.view.inputmethod.EditorInfo;
import android.widget.EditText;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.TextView;

import java.util.HashMap;
import java.util.Map;
import java.util.function.Consumer;

/** The pieces of the interface, with the look of the website. Sizes are in dp. */
final class Kit {
    static final int FILL = ViewGroup.LayoutParams.MATCH_PARENT, WRAP = ViewGroup.LayoutParams.WRAP_CONTENT;
    static final Typeface PLAIN = Typeface.create("sans-serif", Typeface.NORMAL), MEDIUM = Typeface.create("sans-serif-medium", Typeface.NORMAL), BOLD = Typeface.create("sans-serif", Typeface.BOLD);
    private static final Art art = new Art();
    private final Context c;
    final float d;
    final Map<String, View> named = new HashMap<>();  // for the automatic tests
    Kit(Context c) { this.c = c; d = c.getResources().getDisplayMetrics().density; }
    int dp(float n) { return Math.round(n * d); }

    static LinearLayout.LayoutParams at(int w, int h, float weight) { return new LinearLayout.LayoutParams(w, h, weight); }
    /** A column or a line: the gap goes between one piece and the next. */
    final class Box extends LinearLayout {
        private final int gap;
        Box(boolean vertical, int gap) { super(c); setOrientation(vertical ? VERTICAL : HORIZONTAL); this.gap = dp(gap); if (!vertical) setGravity(Gravity.CENTER_VERTICAL); setBaselineAligned(false); }
        Box add(View v) { return add(v, at(getOrientation() == VERTICAL ? FILL : WRAP, WRAP, 0)); }
        Box fill(View v) { return add(v, getOrientation() == VERTICAL ? at(FILL, 0, 1) : at(0, WRAP, 1)); }
        Box add(View v, LayoutParams p) { if (getChildCount() > 0) { if (getOrientation() == VERTICAL) p.topMargin = gap; else p.leftMargin = gap; } addView(v, p); return this; }
    }
    Box column(int gap) { return new Box(true, gap); }
    Box line(int gap) { return new Box(false, gap); }
    Box beside(View left, View middle, View right) { Box l = line(12); if (left != null) l.add(left); l.fill(middle); if (right != null) l.add(right); return l; }

    /** Buttons side by side, that go on a new line when they do not fit. */
    final class Flow extends ViewGroup {
        private final int gap = dp(8);
        Flow() { super(c); }
        private int walk(int width, boolean place) {
            int x = 0, y = 0, tall = 0;
            for (int i = 0; i < getChildCount(); i++) {
                View v = getChildAt(i);
                if (!place) v.measure(MeasureSpec.makeMeasureSpec(width, MeasureSpec.AT_MOST), MeasureSpec.UNSPECIFIED);
                int w = v.getMeasuredWidth(), h = v.getMeasuredHeight();
                if (x > 0 && x + w > width) { x = 0; y += tall + gap; tall = 0; }
                if (place) v.layout(x, y, x + w, y + h);
                x += w + gap;
                tall = Math.max(tall, h);
            }
            return y + tall;
        }
        @Override protected void onMeasure(int w, int h) { int width = MeasureSpec.getSize(w); setMeasuredDimension(width, walk(width, false)); }
        @Override protected void onLayout(boolean x, int l, int t, int r, int b) { walk(r - l, true); }
    }

    GradientDrawable shape(int fill, int edge, float round) { GradientDrawable g = new GradientDrawable(); g.setColor(fill); g.setCornerRadius(dp(round)); if (edge != 0) g.setStroke(Math.max(1, dp(1)), edge); return g; }
    private Drawable press(GradientDrawable g, int over, float round) { return new RippleDrawable(ColorStateList.valueOf(Color.argb(40, Color.red(over), Color.green(over), Color.blue(over))), g, shape(Color.WHITE, 0, round)); }

    TextView text(String s, float size, int colour, Typeface face) {
        TextView t = new TextView(c);
        t.setText(s);
        t.setTextSize(size);
        t.setTextColor(colour);
        t.setTypeface(face);
        t.setLineSpacing(0, 1.12f);
        return t;
    }
    TextView normal(String s) { return text(s, 15, Theme.now.text, PLAIN); }
    TextView strong(String s) { return text(s, 15, Theme.now.text, MEDIUM); }
    TextView small(String s) { return text(s, 13.5f, Theme.now.muted, PLAIN); }
    static TextView one(TextView t) { t.setSingleLine(true); t.setEllipsize(TextUtils.TruncateAt.END); return t; }
    static TextView middle(TextView t) { t.setGravity(Gravity.CENTER_HORIZONTAL); return t; }

    /** An icon drawn by the core. */
    final class Mark extends View {
        private String name;
        private final int colour, size;
        Mark(String name, int colour, float size) { super(c); this.name = name; this.colour = colour; this.size = dp(size); setImportantForAccessibility(IMPORTANT_FOR_ACCESSIBILITY_NO); }
        void name(String n) { name = n; invalidate(); }
        @Override protected void onMeasure(int w, int h) { setMeasuredDimension(size, size); }
        @Override protected void onDraw(Canvas k) {
            if (!name.equals("chevron-down")) { art.icon(k, name, 0, 0, size, colour); return; }
            Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
            p.setColor(colour); p.setStrokeWidth(size * .13f); p.setStrokeCap(Paint.Cap.ROUND);
            k.drawLine(size * .2f, size * .36f, size * .5f, size * .66f, p); k.drawLine(size * .5f, size * .66f, size * .8f, size * .36f, p);
        }
    }
    /** The round coloured sign, with an icon or with a small picture of the photo. */
    final class Sign extends View {
        private final String icon;
        private final int size;
        private final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
        private boolean picture;
        Sign(String icon, int colour, float size) { super(c); this.icon = icon; this.size = dp(size); p.setColor(colour); setImportantForAccessibility(IMPORTANT_FOR_ACCESSIBILITY_NO); }
        void picture(Bitmap b) {
            BitmapShader s = new BitmapShader(b, Shader.TileMode.CLAMP, Shader.TileMode.CLAMP);
            float k = Math.max(size / (float) b.getWidth(), size / (float) b.getHeight());
            Matrix m = new Matrix();
            m.setScale(k, k);
            m.postTranslate((size - b.getWidth() * k) / 2, (size - b.getHeight() * k) / 2);
            s.setLocalMatrix(m);
            p.setShader(s);
            picture = true;
            invalidate();
        }
        @Override protected void onMeasure(int w, int h) { setMeasuredDimension(size, size); }
        @Override protected void onDraw(Canvas k) { k.drawCircle(size / 2f, size / 2f, size / 2f, p); if (!picture) art.icon(k, icon, size * .3f, size * .3f, size * .4f, Color.WHITE); }
    }
    final class Bar extends View {
        private final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final int colour;
        private double value;
        Bar(int colour) { super(c); this.colour = colour; }
        void value(double v) { value = Math.max(0, Math.min(1, v)); setContentDescription(Math.round(value * 100) + "%"); invalidate(); }
        @Override protected void onMeasure(int w, int h) { setMeasuredDimension(MeasureSpec.getSize(w), dp(7)); }
        @Override protected void onDraw(Canvas k) { float r = getHeight() / 2f; p.setColor(Theme.now.border); k.drawRoundRect(0, 0, getWidth(), getHeight(), r, r, p); p.setColor(colour); if (value > 0) k.drawRoundRect(0, 0, (float) Math.max(getHeight(), getWidth() * value), getHeight(), r, r, p); }
    }
    final class Qr extends View {
        private final int n;
        private final String cells;
        Qr(int n, String cells) { super(c); this.n = n; this.cells = cells; }
        @Override protected void onMeasure(int w, int h) { int s = Math.min(dp(250), MeasureSpec.getSize(w)); setMeasuredDimension(s, s); }
        @Override protected void onDraw(Canvas k) {
            Paint p = new Paint();
            p.setColor(Color.WHITE);
            k.drawRect(0, 0, getWidth(), getHeight(), p);
            p.setColor(0xff0b1220);
            int z = (getWidth() - dp(20)) / n, o = (getWidth() - z * n) / 2;
            for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) if (cells.charAt(y * n + x) == '1') k.drawRect(o + x * z, o + y * z, o + x * z + z, o + y * z + z, p);
        }
    }

    /** tone: primary, danger, icon (only the drawing), plain (only the words), or nothing. */
    View button(String id, String label, String icon, String tone, Runnable act) {
        Theme t = Theme.now;
        boolean only = tone.equals("icon") || label.isEmpty(), plain = tone.equals("plain"), primary = tone.equals("primary"), danger = tone.equals("danger"), bare = tone.equals("icon") || plain;
        int ink = primary ? Color.WHITE : danger ? t.bad : plain ? t.accent : t.text;
        Box b = line(8);
        b.setGravity(Gravity.CENTER);
        boolean after = icon.equals("chevron-down");
        if (!icon.isEmpty() && !after) b.add(new Mark(icon, primary ? Color.WHITE : danger ? t.bad : tone.equals("icon") ? t.muted : t.accent, 17), at(WRAP, WRAP, 0));
        if (!only) { TextView w = text(label, plain ? 13.5f : 14.5f, ink, MEDIUM); w.setGravity(Gravity.CENTER_VERTICAL); b.add(w, at(WRAP, WRAP, 0)); }
        if (after) b.add(new Mark(icon, t.muted, 13), at(WRAP, WRAP, 0));
        b.setBackground(press(shape(bare ? Color.TRANSPARENT : primary ? Theme.BLUE : t.panel, bare || primary ? 0 : t.strong, 10), primary ? Color.WHITE : t.accent, 10));
        b.setMinimumHeight(dp(plain ? 36 : 44));
        b.setMinimumWidth(dp(tone.equals("icon") ? 40 : plain ? 0 : 46));
        b.setPadding(dp(bare ? 6 : 14), dp(plain ? 4 : 8), dp(bare ? 6 : 14), dp(plain ? 4 : 8));
        b.setContentDescription(label);
        b.setFocusable(true);
        b.setOnClickListener(x -> act.run());
        b.setAccessibilityDelegate(new View.AccessibilityDelegate() { @Override public void onInitializeAccessibilityNodeInfo(View v, android.view.accessibility.AccessibilityNodeInfo n) { super.onInitializeAccessibilityNodeInfo(v, n); n.setClassName("android.widget.Button"); } });
        named.put(id, b);
        return b;
    }
    static void enable(View v, boolean on) { v.setEnabled(on); v.setAlpha(on ? 1 : .45f); }

    EditText field(String id, String value, String hint, String label, int max, boolean secret, boolean area, Consumer<String> change, Runnable enter) {
        Theme t = Theme.now;
        EditText e = new EditText(c);
        e.setTextSize(16);
        e.setTextColor(t.text);
        e.setHintTextColor(t.muted);
        e.setHint(hint);
        if (hint.isEmpty()) e.setContentDescription(label);
        e.setBackground(shape(t.panel, t.strong, 9));
        e.setPadding(dp(12), dp(10), dp(12), dp(10));
        e.setMinimumHeight(dp(46));
        if (max > 0) e.setFilters(new InputFilter[]{new InputFilter.LengthFilter(max)});
        if (secret) { e.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_PASSWORD); e.setImportantForAutofill(View.IMPORTANT_FOR_AUTOFILL_NO); }
        else if (area) { e.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_MULTI_LINE | InputType.TYPE_TEXT_FLAG_CAP_SENTENCES); e.setMinLines(5); e.setMaxLines(9); e.setGravity(Gravity.TOP); e.setVerticalScrollBarEnabled(true); }
        else e.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS);
        e.setTypeface(PLAIN);
        e.setText(value);
        e.setSelection(e.length());
        if (!area) { e.setImeOptions(EditorInfo.IME_ACTION_DONE | EditorInfo.IME_FLAG_NO_EXTRACT_UI | (secret ? EditorInfo.IME_FLAG_NO_PERSONALIZED_LEARNING : 0)); e.setOnEditorActionListener((v, a, k) -> { if (k != null && k.getAction() != android.view.KeyEvent.ACTION_DOWN) return true; if (enter == null) return false; enter.run(); return true; }); }
        e.setOnFocusChangeListener((v, on) -> edge(e, false));
        e.addTextChangedListener(new TextWatcher() {
            @Override public void beforeTextChanged(CharSequence s, int a, int b, int n) { }
            @Override public void onTextChanged(CharSequence s, int a, int b, int n) { }
            @Override public void afterTextChanged(Editable s) { if (change != null) change.accept(s.toString()); }
        });
        named.put(id, e);
        return e;
    }
    void edge(EditText e, boolean wrong) { GradientDrawable g = shape(Theme.now.panel, Theme.now.strong, 9); if (wrong || e.hasFocus()) g.setStroke(dp(2), wrong ? Theme.now.bad : Theme.now.accent); e.setBackground(g); }
    /** A password, with the eye that shows it. */
    View withEye(EditText e, String id, String show) {
        FrameLayout f = new FrameLayout(c);
        e.setPadding(dp(12), dp(10), dp(48), dp(10));
        f.addView(e, new FrameLayout.LayoutParams(FILL, WRAP));
        View eye = button(id, show, "eye", "icon", () -> {
            boolean hidden = (e.getInputType() & InputType.TYPE_TEXT_VARIATION_VISIBLE_PASSWORD) != InputType.TYPE_TEXT_VARIATION_VISIBLE_PASSWORD;
            int at = e.getSelectionStart();
            e.setInputType(InputType.TYPE_CLASS_TEXT | (hidden ? InputType.TYPE_TEXT_VARIATION_VISIBLE_PASSWORD : InputType.TYPE_TEXT_VARIATION_PASSWORD));
            e.setTypeface(PLAIN);
            e.setSelection(Math.max(0, at));
        });
        f.addView(eye, new FrameLayout.LayoutParams(dp(44), FILL, Gravity.END | Gravity.CENTER_VERTICAL));
        return f;
    }
    /** The switch of the website: a pill with a white circle. */
    final class Toggle extends View implements android.widget.Checkable {
        private final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Consumer<Boolean> change;
        private boolean on;
        private float at;
        Toggle(boolean on, String label, Consumer<Boolean> change) {
            super(c);
            this.on = on;
            this.change = change;
            at = on ? 1 : 0;
            setContentDescription(label);
            setFocusable(true);
            setOnClickListener(v -> toggle());
            setForeground(new RippleDrawable(ColorStateList.valueOf(0x281f5eff), null, shape(Color.WHITE, 0, 22)));
        }
        @Override public void setChecked(boolean now) { if (now == on) return; on = now; android.animation.ValueAnimator a = android.animation.ValueAnimator.ofFloat(at, on ? 1 : 0).setDuration(140); a.addUpdateListener(x -> { at = (float) x.getAnimatedValue(); invalidate(); }); a.start(); change.accept(on); }
        @Override public boolean isChecked() { return on; }
        @Override public void toggle() { setChecked(!on); }
        @Override protected void onMeasure(int w, int h) { setMeasuredDimension(dp(48), dp(44)); }
        @Override protected void onDraw(Canvas k) {
            float w = dp(46), h = dp(26), x = (getWidth() - w) / 2, y = (getHeight() - h) / 2, r = h / 2;
            p.setColor(on ? 0xff0f7b4f : Theme.now.strong);
            k.drawRoundRect(x, y, x + w, y + h, r, r, p);
            p.setColor(Color.WHITE);
            k.drawCircle(x + r + (w - h) * at, y + r, r - dp(3), p);
        }
        @Override public void onInitializeAccessibilityNodeInfo(android.view.accessibility.AccessibilityNodeInfo n) { super.onInitializeAccessibilityNodeInfo(n); n.setClassName("android.widget.Switch"); n.setCheckable(true); n.setChecked(on); }
    }
    Toggle toggle(String id, boolean on, String label, Consumer<Boolean> change) { Toggle t = new Toggle(on, label, change); named.put(id, t); return t; }
}
