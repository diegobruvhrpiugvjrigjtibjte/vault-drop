package com.vaultsemplice.drop;

import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.RadialGradient;
import android.graphics.Shader;

/** Carries out the drawing orders of the core: the list is explained in apps/README.md. */
final class Art {
    interface Write { void text(int k, float x, float y, float size, boolean bold, float width, int colour); }
    private final Path path = new Path();
    private final Paint fill = new Paint(Paint.ANTI_ALIAS_FLAG), line = new Paint(Paint.ANTI_ALIAS_FLAG);

    Art() { line.setStyle(Paint.Style.STROKE); line.setStrokeCap(Paint.Cap.ROUND); line.setStrokeJoin(Paint.Join.ROUND); }
    private static int colour(float[] v, int i) { return Color.argb(v[i + 3], v[i], v[i + 1], v[i + 2]); }

    void play(Canvas c, float[] v, Write write) {
        int i = 0, clips = 0;
        while (i < v.length) {
            switch ((int) v[i]) {
                case 1: path.rewind(); i += 1; break;
                case 2: path.moveTo(v[i + 1], v[i + 2]); i += 3; break;
                case 3: path.lineTo(v[i + 1], v[i + 2]); i += 3; break;
                case 4: path.quadTo(v[i + 1], v[i + 2], v[i + 3], v[i + 4]); i += 5; break;
                case 5: path.cubicTo(v[i + 1], v[i + 2], v[i + 3], v[i + 4], v[i + 5], v[i + 6]); i += 7; break;
                case 6: path.close(); i += 1; break;
                case 7: fill.setShader(null); fill.setColor(colour(v, i + 1)); c.drawPath(path, fill); i += 5; break;
                case 8: line.setStrokeWidth(v[i + 1]); line.setColor(colour(v, i + 2)); c.drawPath(path, line); i += 6; break;
                case 9: {
                    int n = (int) v[i + 7];
                    int[] q = new int[n];
                    float[] at = new float[n];
                    for (int k = 0; k < n; k++) { at[k] = v[i + 8 + k * 5]; q[k] = colour(v, i + 9 + k * 5); }
                    fill.setColor(Color.BLACK);
                    fill.setShader(shade(v[i + 1], v[i + 2], v[i + 3], v[i + 4], v[i + 5], v[i + 6], q, at));
                    c.drawPath(path, fill);
                    i += 8 + n * 5;
                    break;
                }
                case 10: c.save(); c.clipPath(path); clips++; i += 1; break;
                case 11: if (clips > 0) { c.restore(); clips--; } i += 1; break;
                case 12: if (write != null) write.text((int) v[i + 1], v[i + 2], v[i + 3], v[i + 4], v[i + 5] > 0, v[i + 6], colour(v, i + 7)); i += 11; break;
                default: return;
            }
        }
        path.rewind();
    }
    /** A gradient between two circles exists since Android 12; before, the one around the outer circle is close enough. */
    private static Shader shade(float x0, float y0, float r0, float x1, float y1, float r1, int[] q, float[] at) {
        r1 = Math.max(r1, 0.01f);
        if (android.os.Build.VERSION.SDK_INT >= 31) return new RadialGradient(x0, y0, Math.max(0, r0), x1, y1, r1, toLong(q), at, Shader.TileMode.CLAMP);
        float[] moved = new float[at.length];
        for (int k = 0; k < at.length; k++) moved[k] = (r0 + at[k] * (r1 - r0)) / r1;
        return new RadialGradient(x1, y1, r1, q, moved, Shader.TileMode.CLAMP);
    }
    private static long[] toLong(int[] q) { long[] a = new long[q.length]; for (int i = 0; i < q.length; i++) a[i] = Color.pack(q[i]); return a; }

    void icon(Canvas c, String name, float x, float y, float size, int colour) {
        c.save();
        c.translate(x, y);
        play(c, Core.icon(name, size, Color.red(colour) / 255f, Color.green(colour) / 255f, Color.blue(colour) / 255f), null);
        c.restore();
    }
}
