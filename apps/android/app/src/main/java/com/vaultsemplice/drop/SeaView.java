package com.vaultsemplice.drop;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.LinearGradient;
import android.graphics.Paint;
import android.graphics.Shader;
import android.graphics.Typeface;
import android.os.Bundle;
import android.provider.Settings;
import android.text.TextPaint;
import android.text.TextUtils;
import android.view.DragEvent;
import android.view.MotionEvent;
import android.view.View;
import android.view.accessibility.AccessibilityNodeInfo;

import java.nio.charset.StandardCharsets;
import java.util.function.Consumer;

/** The sea with the bubbles. The core says what to draw, here it is drawn. */
final class SeaView extends View implements Art.Write {
    private final Art art = new Art();
    private final TextPaint pen = new TextPaint(Paint.ANTI_ALIAS_FLAG);
    private final Paint ground = new Paint();
    private final float d = getResources().getDisplayMetrics().density;
    private Canvas canvas;
    private String down = "";
    private boolean still;
    float top, bottom = 78;  // what is covered by the bars, in dp
    Consumer<String> tap;
    Consumer<DragEvent> dropped;
    private String bubble = "";

    SeaView(Context c) { super(c); setFocusable(true); setLayerType(LAYER_TYPE_HARDWARE, null); }
    @Override protected void onAttachedToWindow() { super.onAttachedToWindow(); still = Settings.Global.getFloat(getContext().getContentResolver(), Settings.Global.ANIMATOR_DURATION_SCALE, 1) == 0; }
    @Override protected void onSizeChanged(int w, int h, int a, int b) { look(); }
    void look() {
        int q = Theme.now.bg;
        ground.setShader(new LinearGradient(0, 0, 0, Math.max(1, getHeight()), q, Color.rgb((int) (Color.red(q) * .95 + 1.5), (int) (Color.green(q) * .95 + 4.7), (int) (Color.blue(q) * .95 + 12.75)), Shader.TileMode.CLAMP));
        invalidate();
    }
    @Override protected void onDraw(Canvas c) {
        c.drawPaint(ground);
        float w = getWidth() / d, h = getHeight() / d - top;
        if (w > 0 && h > 0) {
            canvas = c;
            c.save();
            c.scale(d, d);
            c.translate(0, top);
            art.play(c, Core.frame(w, h, bottom, Theme.now.dark, still), this);
            c.restore();
        }
        postInvalidateOnAnimation();
    }
    @Override public void text(int k, float x, float y, float size, boolean bold, float width, int colour) {
        pen.setTextSize(size);
        pen.setColor(colour);
        pen.setTypeface(Typeface.create("sans-serif-medium", bold ? Typeface.BOLD : Typeface.NORMAL));
        pen.setTextAlign(Paint.Align.CENTER);
        CharSequence s = new String(Core.frameText(k), StandardCharsets.UTF_8);
        if (width > 0) s = TextUtils.ellipsize(s, pen, width, TextUtils.TruncateAt.END);
        canvas.drawText(s, 0, s.length(), x, y - (pen.ascent() + pen.descent()) / 2, pen);
    }
    private String at(float x, float y) { return Core.at(x / d, y / d - top); }
    @Override public boolean onTouchEvent(MotionEvent e) {
        switch (e.getActionMasked()) {
            case MotionEvent.ACTION_DOWN: getRootView().clearFocus(); down = at(e.getX(), e.getY()); Core.hover(down); return true;
            case MotionEvent.ACTION_UP: { String id = at(e.getX(), e.getY()); Core.hover(""); if (!id.isEmpty() && id.equals(down)) { down = id; performClick(); } down = ""; return true; }
            case MotionEvent.ACTION_CANCEL: Core.hover(""); down = ""; return true;
            default: return true;
        }
    }
    @Override public boolean performClick() { super.performClick(); if (!down.isEmpty()) tap.accept(down); return true; }
    @Override public boolean onGenericMotionEvent(MotionEvent e) { if (e.getActionMasked() == MotionEvent.ACTION_HOVER_MOVE) Core.hover(at(e.getX(), e.getY())); return super.onGenericMotionEvent(e); }
    String firstBubble() { for (float y = 20; y < getHeight() / d; y += 12) for (float x = 10; x < getWidth() / d; x += 12) { String id = Core.at(x, y); if (!id.isEmpty() && !id.equals("me")) return id; } return ""; }

    /** Files dragged from another app, side by side. */
    @Override public boolean onDragEvent(DragEvent e) {
        switch (e.getAction()) {
            case DragEvent.ACTION_DRAG_STARTED: return true;
            case DragEvent.ACTION_DRAG_LOCATION: Core.hold(true, e.getX() / d, e.getY() / d - top, 1); return true;
            case DragEvent.ACTION_DRAG_EXITED: case DragEvent.ACTION_DRAG_ENDED: Core.hold(false, 0, 0, 0); return true;
            case DragEvent.ACTION_DROP: Core.hold(true, e.getX() / d, e.getY() / d - top, 1); dropped.accept(e); return true;
            default: return true;
        }
    }
    /** For who uses the phone without seeing it: the sea says who is there, and a double tap opens the first device. */
    void describe(String s) { if (!s.equals(bubble)) { bubble = s; setContentDescription(s); } }
    @Override public void onInitializeAccessibilityNodeInfo(AccessibilityNodeInfo n) { super.onInitializeAccessibilityNodeInfo(n); n.setClassName("android.widget.Button"); n.addAction(AccessibilityNodeInfo.AccessibilityAction.ACTION_CLICK); }
    @Override public boolean performAccessibilityAction(int a, Bundle b) { if (a == AccessibilityNodeInfo.ACTION_CLICK) { String id = firstBubble(); if (!id.isEmpty()) tap.accept(id); return true; } return super.performAccessibilityAction(a, b); }
}
