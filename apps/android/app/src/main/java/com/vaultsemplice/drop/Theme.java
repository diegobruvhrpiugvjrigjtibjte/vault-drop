package com.vaultsemplice.drop;

import android.graphics.Color;

/** The same colours as the website. */
final class Theme {
    final boolean dark;
    final int bg, panel, soft, text, muted, accent, accentSoft, border, strong, ok, bad, warn;
    static final int BLUE = 0xff1f5eff;
    private Theme(boolean dark, String... q) { this.dark = dark; int[] c = new int[12]; for (int i = 0; i < 12; i++) c[i] = Color.parseColor(q[i]); bg = c[0]; panel = c[1]; soft = c[2]; text = c[3]; muted = c[4]; accent = c[5]; accentSoft = c[6]; border = c[7]; strong = c[8]; ok = c[9]; bad = c[10]; warn = c[11]; }
    static final Theme LIGHT = new Theme(false, "#ffffff", "#ffffff", "#f6f7f9", "#0b1220", "#566074", "#1f5eff", "#eaf0ff", "#e2e6ec", "#cfd5df", "#0f7b4f", "#c2352f", "#9a5b00");
    static final Theme NIGHT = new Theme(true, "#0a0e16", "#101623", "#131a29", "#e9edf5", "#a3adbf", "#6d9aff", "#17233f", "#212b3e", "#33405a", "#45c48d", "#ff8a80", "#e8b45a");
    static Theme now = LIGHT;
}
