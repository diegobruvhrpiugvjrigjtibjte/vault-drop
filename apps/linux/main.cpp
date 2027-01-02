// The window of Vault Drop for Linux (GTK 3). It shows the state written by the core and sends back what is pressed.
#include <gtk/gtk.h>

#include <cmath>
#include <cstring>
#include <functional>
#include <iostream>
#include <map>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "../core/third_party/json.hpp"
#include "api.h"

#undef G_CALLBACK  // with commas inside the functions
#define G_CALLBACK(...) (reinterpret_cast<GCallback>(__VA_ARGS__))

using std::string;
using Json = nlohmann::json;
static string str(const Json& j, const char* k) { auto i = j.find(k); return i != j.end() && i->is_string() ? i->get<string>() : ""; }
static bool yes(const Json& j, const char* k) { auto i = j.find(k); return i != j.end() && *i == true; }
static int num(const Json& j, const char* k) { auto i = j.find(k); return i != j.end() && i->is_number() ? i->get<int>() : 0; }
static const Json& list(const Json& j, const char* k) { static const Json none = Json::array(); auto i = j.find(k); return i != j.end() && i->is_array() ? *i : none; }
static const Json* part(const Json& j, const char* k) { auto i = j.find(k); return i != j.end() && i->is_object() ? &*i : nullptr; }

// ------------------------------------------------------------------------------------------ colours

struct Theme { bool dark; const char *bg, *panel, *soft, *text, *muted, *accent, *accentSoft, *border, *strong, *ok, *bad, *warn; };
static const Theme LIGHT = {false, "#ffffff", "#ffffff", "#f6f7f9", "#0b1220", "#566074", "#1f5eff", "#eaf0ff", "#e2e6ec", "#cfd5df", "#0f7b4f", "#c2352f", "#9a5b00"};
static const Theme NIGHT = {true, "#0a0e16", "#101623", "#131a29", "#e9edf5", "#a3adbf", "#6d9aff", "#17233f", "#212b3e", "#33405a", "#45c48d", "#ff8a80", "#e8b45a"};
static const Theme* theme = &LIGHT;
static GdkRGBA rgba(const string& hex, double a = 1) { GdkRGBA c; gdk_rgba_parse(&c, hex.c_str()); c.alpha = a; return c; }

static string css() {
    string s = R"(
* { outline-color: $accent; }
window, .stage { background: $bg; color: $text; }
label { color: $text; }
.muted, .muted label { color: $muted; } .good { color: $ok; font-weight: 600; } .bad { color: $bad; }
.small { font-size: 12.5px; } .tiny { font-size: 12px; } .normal { font-size: 14px; } .strong { font-weight: 600; } .big { font-size: 26px; font-weight: 700; } .title { font-size: 19px; font-weight: 700; }
.name { font-size: 16px; font-weight: 600; } .digits { font-size: 46px; font-weight: 700; } .code { font-size: 25px; font-weight: 700; }
button { background: $panel; background-image: none; border: 1px solid $strong; border-radius: 9px; box-shadow: none; text-shadow: none; padding: 7px 14px; min-height: 20px; }
button label { font-weight: 600; font-size: 13.5px; } button:hover { border-color: $accent; } button:hover label { color: $accent; } button:disabled { opacity: .45; }
button:focus { outline: 2px solid $accent; outline-offset: 1px; }
button.primary { background: #1f5eff; border-color: #1f5eff; } button.primary label, button.primary:hover label { color: #ffffff; } button.primary:hover { background: #1747c9; }
button.danger label { color: $bad; } button.danger:hover { border-color: $bad; } button.danger:hover label { color: $bad; }
button.icon { border-color: transparent; background: transparent; padding: 7px 8px; min-width: 16px; } button.icon:hover { background: $soft; }
button.plain { border-color: transparent; background: transparent; padding: 2px 4px; min-height: 0; } button.plain label { color: $accent; font-size: 12.5px; }
button.dock { padding: 10px 15px; } button.cell { padding: 15px 14px; }
button.mode { border-color: transparent; background: transparent; padding: 5px 4px; border-radius: 6px; } button.mode label { color: $muted; font-size: 12.5px; }
button.mode.on { background: $panel; border-color: $strong; } button.mode.on label { color: $accent; }
.modes { background: $soft; border: 1px solid $border; border-radius: 9px; padding: 4px; }
entry, .area, .area textview, .area text { background: $panel; background-image: none; color: $text; caret-color: $text; } entry { border: 1px solid $strong; border-radius: 8px; box-shadow: none; padding: 6px 10px; min-height: 24px; font-size: 14px; }
.area { border: 1px solid $strong; border-radius: 8px; padding: 6px 8px; font-size: 14px; } entry:focus { border-color: $accent; box-shadow: inset 0 0 0 1px $accent; } entry.wrong { border-color: $bad; box-shadow: inset 0 0 0 1px $bad; }
entry image { color: $muted; }
.tray, .sheet { background: $panel; border: 1px solid $strong; box-shadow: 0 6px 24px rgba(0,0,0,.18); } .tray { border-radius: 14px; padding: 14px; } .sheet { border-radius: 16px; }
.shade { background: rgba(8,14,26,.45); }
.panel { background: $bg; border-left: 1px solid $border; } .card { border-bottom: 1px solid $border; padding: 14px 0; }
.said, .quote { background: $soft; border-radius: 10px; padding: 10px 12px; } .far { background: $accentSoft; border-radius: 10px; padding: 14px 16px; }
.toast { background: $text; border-radius: 10px; padding: 10px 16px; } .toast label { color: $bg; font-weight: 500; font-size: 13px; } .toast.wrong { background: #c2352f; } .toast.wrong label { color: #ffffff; }
progressbar trough { min-height: 7px; border: 0; border-radius: 4px; background: $border; } progressbar progress { min-height: 7px; border: 0; border-radius: 4px; background-image: none; }
switch { background: $strong; background-image: none; border: 0; border-radius: 13px; min-width: 44px; min-height: 26px; font-size: 1px; color: transparent; } switch:checked { background: #0f7b4f; }
switch slider { background: #ffffff; background-image: none; border: 0; border-radius: 10px; min-width: 20px; min-height: 20px; margin: 3px; box-shadow: none; } switch image { color: transparent; }
button.colour { border: 2px solid transparent; border-radius: 21px; padding: 4px; background: transparent; } button.colour.on { border-color: $text; }
scrolledwindow, viewport { background: transparent; border: 0; } scrollbar { background: transparent; border: 0; } scrollbar slider { background: $strong; }
combobox button { padding: 5px 12px; } combobox button label { font-weight: 500; } combobox, combobox cellview, combobox box, menu, menuitem { color: $text; } combobox arrow { color: $muted; } menuitem:hover { background: $accentSoft; } menu { background: $panel; border: 1px solid $strong; } menuitem label { color: $text; }
headerbar { background: $bg; background-image: none; border: 0; box-shadow: none; } headerbar .title { color: $text; font-size: 14px; font-weight: 600; } headerbar button { border-color: transparent; background: transparent; } headerbar button image { color: $muted; }
)";
    const std::pair<const char*, const char*> all[] = {{"$accentSoft", theme->accentSoft}, {"$accent", theme->accent}, {"$bg", theme->bg}, {"$panel", theme->panel}, {"$soft", theme->soft}, {"$text", theme->text}, {"$muted", theme->muted},
                                                       {"$border", theme->border}, {"$strong", theme->strong}, {"$ok", theme->ok}, {"$bad", theme->bad}};
    for (auto& a : all) for (size_t i; (i = s.find(a.first)) != string::npos;) s.replace(i, strlen(a.first), a.second);
    return s;
}

// ----------------------------------------------------------------------------------- drawing orders

using Write = std::function<void(int, double, double, double, bool, double, GdkRGBA)>;
/** Carries out the drawing orders of the core: the list is explained in apps/README.md. */
static void play(cairo_t* c, const float* v, size_t count, const Write& write = nullptr) {
    cairo_set_line_cap(c, CAIRO_LINE_CAP_ROUND);
    cairo_set_line_join(c, CAIRO_LINE_JOIN_ROUND);
    size_t i = 0;
    int clips = 0;
    while (i < count) {
        const float* a = v + i + 1;
        switch (int(v[i])) {
            case 1: cairo_new_path(c); i += 1; break;
            case 2: cairo_move_to(c, a[0], a[1]); i += 3; break;
            case 3: cairo_line_to(c, a[0], a[1]); i += 3; break;
            case 4: {
                double x, y;
                cairo_get_current_point(c, &x, &y);
                cairo_curve_to(c, x + (a[0] - x) * 2 / 3, y + (a[1] - y) * 2 / 3, a[2] + (a[0] - a[2]) * 2 / 3, a[3] + (a[1] - a[3]) * 2 / 3, a[2], a[3]);
                i += 5;
                break;
            }
            case 5: cairo_curve_to(c, a[0], a[1], a[2], a[3], a[4], a[5]); i += 7; break;
            case 6: cairo_close_path(c); i += 1; break;
            case 7: cairo_set_source_rgba(c, a[0], a[1], a[2], a[3]); cairo_fill_preserve(c); i += 5; break;
            case 8: cairo_set_line_width(c, a[0]); cairo_set_source_rgba(c, a[1], a[2], a[3], a[4]); cairo_stroke_preserve(c); i += 6; break;
            case 9: {
                int n = int(a[6]);
                cairo_pattern_t* p = cairo_pattern_create_radial(a[0], a[1], a[2], a[3], a[4], a[5]);
                for (int k = 0; k < n; k++) { const float* s = a + 7 + k * 5; cairo_pattern_add_color_stop_rgba(p, s[0], s[1], s[2], s[3], s[4]); }
                cairo_set_source(c, p);
                cairo_fill_preserve(c);
                cairo_pattern_destroy(p);
                i += size_t(8 + n * 5);
                break;
            }
            case 10: cairo_save(c); cairo_clip_preserve(c); clips++; i += 1; break;
            case 11: if (clips > 0) { cairo_restore(c); clips--; } i += 1; break;
            case 12: if (write) { GdkRGBA q{a[6], a[7], a[8], a[9]}; cairo_save(c); write(int(a[0]), a[1], a[2], a[3], a[4] > 0, a[5], q); cairo_restore(c); } i += 11; break;
            default: return;
        }
    }
    cairo_new_path(c);
}
static void drawIcon(cairo_t* c, const string& name, double x, double y, double size, GdkRGBA q) {
    size_t n = 0;
    const float* v = vd_icon(name.c_str(), float(size), float(q.red), float(q.green), float(q.blue), &n);
    cairo_save(c);
    cairo_translate(c, x, y);
    play(c, v, n);
    cairo_restore(c);
}

// --------------------------------------------------------------------------------------------- kit

using Act = std::function<void()>;
template <class F> static gulong on(gpointer w, const char* signal, F job) {
    auto* f = new std::function<void()>(job);
    return g_signal_connect_data(w, signal, G_CALLBACK(+[](gpointer d) { auto copy = *static_cast<std::function<void()>*>(d); copy(); }), f, +[](gpointer d, GClosure*) { delete static_cast<std::function<void()>*>(d); }, G_CONNECT_SWAPPED);
}
static GtkWidget* cls(GtkWidget* w, const char* names) { gchar** v = g_strsplit(names, " ", -1); for (gchar** p = v; *p; p++) if (**p) gtk_style_context_add_class(gtk_widget_get_style_context(w), *p); g_strfreev(v); return w; }
static void flag(GtkWidget* w, const char* name, bool on) { auto* c = gtk_widget_get_style_context(w); on ? gtk_style_context_add_class(c, name) : gtk_style_context_remove_class(c, name); }
static void spoken(GtkWidget* w, const string& s) { if (AtkObject* a = gtk_widget_get_accessible(w)) atk_object_set_name(a, s.c_str()); }
static GtkWidget* column(int gap) { return gtk_box_new(GTK_ORIENTATION_VERTICAL, gap); }
static GtkWidget* line(int gap) { return gtk_box_new(GTK_ORIENTATION_HORIZONTAL, gap); }
static void add(GtkWidget* box, GtkWidget* w, bool fill = false) { gtk_box_pack_start(GTK_BOX(box), w, fill, fill, 0); }

static GtkWidget* text(const string& s, const char* style, int lines = 0, bool center = false) {
    GtkWidget* l = cls(gtk_label_new(s.c_str()), style);
    gtk_label_set_xalign(GTK_LABEL(l), center ? 0.5f : 0);
    if (center) gtk_label_set_justify(GTK_LABEL(l), GTK_JUSTIFY_CENTER);
    if (lines == 1) gtk_label_set_ellipsize(GTK_LABEL(l), PANGO_ELLIPSIZE_END);
    else {
        gtk_label_set_line_wrap(GTK_LABEL(l), TRUE);
        gtk_label_set_line_wrap_mode(GTK_LABEL(l), PANGO_WRAP_WORD_CHAR);
        gtk_label_set_max_width_chars(GTK_LABEL(l), 1);  // the place decides the width, not the words
        gtk_widget_set_hexpand(l, TRUE);
        if (lines) { gtk_label_set_lines(GTK_LABEL(l), lines); gtk_label_set_ellipsize(GTK_LABEL(l), PANGO_ELLIPSIZE_END); }
    }
    return l;
}
static GtkWidget* canvas(int w, int h, std::function<void(cairo_t*, int, int)> draw) {
    GtkWidget* a = gtk_drawing_area_new();
    gtk_widget_set_size_request(a, w, h);
    gtk_widget_set_valign(a, GTK_ALIGN_CENTER);
    gtk_widget_set_halign(a, GTK_ALIGN_CENTER);
    auto* f = new std::function<void(cairo_t*, int, int)>(std::move(draw));
    g_signal_connect_data(a, "draw", G_CALLBACK(+[](GtkWidget* w, cairo_t* c, gpointer d) -> gboolean { (*static_cast<std::function<void(cairo_t*, int, int)>*>(d))(c, gtk_widget_get_allocated_width(w), gtk_widget_get_allocated_height(w)); return TRUE; }), f,
                          +[](gpointer d, GClosure*) { delete static_cast<std::function<void(cairo_t*, int, int)>*>(d); }, GConnectFlags(0));
    return a;
}
static GtkWidget* mark(const string& name, const string& colour, int size = 15) { return canvas(size, size, [=](cairo_t* c, int w, int h) { drawIcon(c, name, (w - size) / 2., (h - size) / 2., size, rgba(colour)); }); }
static GtkWidget* sign(const string& icon, const string& colour, int size, GdkPixbuf* picture = nullptr) {
    if (picture) g_object_ref(picture);
    std::shared_ptr<GdkPixbuf> p(picture, [](GdkPixbuf* x) { if (x) g_object_unref(x); });
    return canvas(size, size, [=](cairo_t* c, int, int) {
        GdkRGBA q = rgba(colour);
        cairo_arc(c, size / 2., size / 2., size / 2., 0, 2 * G_PI);
        cairo_set_source_rgba(c, q.red, q.green, q.blue, 1);
        cairo_fill_preserve(c);
        if (p) {
            double w = gdk_pixbuf_get_width(p.get()), h = gdk_pixbuf_get_height(p.get()), k = std::max(size / w, size / h);
            cairo_clip(c);
            cairo_scale(c, k, k);
            gdk_cairo_set_source_pixbuf(c, p.get(), (size / k - w) / 2, (size / k - h) / 2);
            cairo_paint(c);
        } else drawIcon(c, icon, size * .3, size * .3, size * .4, rgba("#ffffff"));
    });
}
static std::map<string, GtkWidget*> named;  // for the automatic tests
static void name(GtkWidget* w, const string& id) { named[id] = w; gtk_widget_set_name(w, id.c_str()); g_signal_connect_data(w, "destroy", G_CALLBACK(+[](GtkWidget* x, gpointer d) { auto* s = static_cast<string*>(d); auto i = named.find(*s); if (i != named.end() && i->second == x) named.erase(i); }), new string(id), +[](gpointer d, GClosure*) { delete static_cast<string*>(d); }, GConnectFlags(0)); }
static GtkWidget* button(const string& id, const string& label, const string& icon, const char* style, Act press) {
    GtkWidget* b = cls(gtk_button_new(), style);
    string look = style;
    bool only = look.find("icon") != string::npos || label.empty();
    string colour = look.find("primary") != string::npos ? "#ffffff" : look.find("danger") != string::npos ? theme->bad : only && look.find("icon") != string::npos ? theme->muted : theme->accent;
    GtkWidget* in = line(8);
    if (!icon.empty()) add(in, mark(icon, colour));
    if (!only) { GtkWidget* l = gtk_label_new(label.c_str()); if (look.find("cell") != string::npos) { gtk_label_set_line_wrap(GTK_LABEL(l), TRUE); gtk_label_set_xalign(GTK_LABEL(l), 0); } add(in, l); }
    gtk_widget_set_halign(in, look.find("cell") != string::npos ? GTK_ALIGN_START : GTK_ALIGN_CENTER);
    gtk_container_add(GTK_CONTAINER(b), in);
    if (only) gtk_widget_set_tooltip_text(b, label.c_str());
    spoken(b, label);
    name(b, id);
    on(b, "clicked", press);
    return b;
}
/** Buttons side by side, that go on a new line when they do not fit. */
static GtkWidget* wrap(GtkAlign at = GTK_ALIGN_START) {
    GtkWidget* f = gtk_flow_box_new();
    gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(f), GTK_SELECTION_NONE);
    gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(f), 8);
    gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(f), 8);
    gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(f), 4);
    gtk_widget_set_halign(f, at);
    return f;
}
static void put(GtkWidget* flow, GtkWidget* w) { GtkWidget* c = gtk_flow_box_child_new(); gtk_widget_set_can_focus(c, FALSE); gtk_widget_set_valign(c, GTK_ALIGN_START); gtk_widget_set_halign(w, GTK_ALIGN_START); gtk_container_add(GTK_CONTAINER(c), w); gtk_container_add(GTK_CONTAINER(flow), c); }
static string valueOf(GtkWidget* w) {
    if (GTK_IS_ENTRY(w)) return gtk_entry_get_text(GTK_ENTRY(w));
    if (GTK_IS_TEXT_VIEW(w)) { GtkTextBuffer* b = gtk_text_view_get_buffer(GTK_TEXT_VIEW(w)); GtkTextIter a, z; gtk_text_buffer_get_bounds(b, &a, &z); gchar* t = gtk_text_buffer_get_text(b, &a, &z, FALSE); string s = t; g_free(t); return s; }
    if (GTK_IS_COMBO_BOX(w)) { const gchar* i = gtk_combo_box_get_active_id(GTK_COMBO_BOX(w)); return i ? i : ""; }
    return "";
}
static GtkWidget* entry(const string& id, const string& value, const string& hint, const string& label, int max, bool secret, const string& show) {
    GtkWidget* e = gtk_entry_new();
    gtk_entry_set_text(GTK_ENTRY(e), value.c_str());
    gtk_entry_set_placeholder_text(GTK_ENTRY(e), hint.c_str());
    gtk_entry_set_max_length(GTK_ENTRY(e), max);
    gtk_entry_set_width_chars(GTK_ENTRY(e), 8);
    spoken(e, label);
    name(e, id);
    if (secret) {
        gtk_entry_set_visibility(GTK_ENTRY(e), FALSE);
        gtk_entry_set_input_purpose(GTK_ENTRY(e), GTK_INPUT_PURPOSE_PASSWORD);
        gtk_entry_set_icon_from_icon_name(GTK_ENTRY(e), GTK_ENTRY_ICON_SECONDARY, "view-reveal-symbolic");
        gtk_entry_set_icon_tooltip_text(GTK_ENTRY(e), GTK_ENTRY_ICON_SECONDARY, show.c_str());
        g_signal_connect(e, "icon-press", G_CALLBACK(+[](GtkEntry* x, GtkEntryIconPosition, GdkEvent*, gpointer) { gtk_entry_set_visibility(x, !gtk_entry_get_visibility(x)); }), nullptr);
    }
    return e;
}
static GtkWidget* beside(GtkWidget* left, GtkWidget* middle, GtkWidget* right, int gap = 12) {
    GtkWidget* l = line(gap);
    if (left) { gtk_widget_set_valign(left, GTK_ALIGN_CENTER); add(l, left); }
    gtk_widget_set_valign(middle, GTK_ALIGN_CENTER);
    add(l, middle, true);
    if (right) { gtk_widget_set_valign(right, GTK_ALIGN_CENTER); add(l, right); }
    return l;
}
static GtkWidget* names(const Json& all) { GtkWidget* c = column(7); for (auto& x : all) add(c, beside(nullptr, text(x[0], "small", 1), text(x[1], "tiny muted", 1))); return c; }

// ------------------------------------------------------------------------------------------ window

static VaultDrop* core;
static GtkApplication* app;
static bool drive;
static string cacheDir;
static void send(const Json& m) { if (core) vd_send(core, m.dump(-1, ' ', false, Json::error_handler_t::replace).c_str()); }

struct Card {
    GtkWidget *box, *bar = nullptr, *info = nullptr, *password = nullptr, *list = nullptr;
    string old;
    bool open = false;
};
static struct {
    GtkWidget *window = nullptr, *outer, *stage, *sea, *led = nullptr, *status = nullptr, *head = nullptr, *right = nullptr, *room = nullptr, *hint = nullptr, *dock = nullptr, *empty = nullptr, *tray = nullptr, *trayPassword = nullptr;
    GtkWidget *panel = nullptr, *cards = nullptr, *shade = nullptr, *toasts;
    GtkCssProvider* style;
    Json state = Json::object();
    std::map<string, string> shapes;
    std::map<int, Card> card;
    std::map<string, GtkWidget*> values;
    string sheetShape, language, down;
    bool good = false, held = false, asking = false;
    int files = 1;
    guint awake = 0;
    std::vector<std::vector<string>> waiting;
} ui;
static string L(const char* en, const char* it) { return ui.language == "it" ? it : en; }
static bool fresh(const string& key, const Json& v) { string s = v.dump(); auto& old = ui.shapes[key]; if (old == s && !old.empty()) return false; old = s; return true; }
static void gone(GtkWidget*& w) { if (w) { gtk_widget_destroy(w); w = nullptr; } }

static void pick(const string& what, const string& to, const string& mode) {
    if (drive) return;
    bool many = what == "files", key = what == "privateKey" || what == "publicKey", folder = !many && !key;
    GtkFileChooserNative* d = gtk_file_chooser_native_new(L("Choose", "Scegli").c_str(), GTK_WINDOW(ui.window), folder ? GTK_FILE_CHOOSER_ACTION_SELECT_FOLDER : GTK_FILE_CHOOSER_ACTION_OPEN, L("Choose", "Scegli").c_str(), L("Cancel", "Annulla").c_str());
    gtk_file_chooser_set_select_multiple(GTK_FILE_CHOOSER(d), many || what == "folder");
    if (gtk_native_dialog_run(GTK_NATIVE_DIALOG(d)) == GTK_RESPONSE_ACCEPT) {
        Json paths = Json::array();
        GSList* all = gtk_file_chooser_get_filenames(GTK_FILE_CHOOSER(d));
        for (GSList* x = all; x; x = x->next) { paths.push_back(string(static_cast<char*>(x->data))); g_free(x->data); }
        g_slist_free(all);
        if (!paths.empty()) {
            if (many || what == "folder") send({{"do", "add"}, {"paths", paths}, {"to", to}, {"mode", mode}});
            else if (what == "destination") send({{"do", "destination"}, {"to", to}, {"path", paths[0]}});
            else if (what == "home") send({{"do", "home"}, {"path", paths[0]}});
            else send({{"do", "key"}, {"what", what}, {"to", to}, {"path", paths[0]}});
        }
    }
    g_object_unref(d);
}

static void toast(const string& s, bool bad) {
    GtkWidget* b = cls(column(0), bad ? "toast wrong" : "toast");
    gtk_widget_set_halign(b, GTK_ALIGN_CENTER);
    GtkWidget* l = gtk_label_new(s.c_str());
    gtk_label_set_line_wrap(GTK_LABEL(l), TRUE);
    gtk_label_set_max_width_chars(GTK_LABEL(l), 70);
    gtk_container_add(GTK_CONTAINER(b), l);
    add(ui.toasts, b);
    gtk_widget_show_all(ui.toasts);
    g_timeout_add_full(G_PRIORITY_DEFAULT, guint(std::min(8., 3 + double(s.size()) / 30) * 1000), +[](gpointer w) -> gboolean { gtk_widget_destroy(GTK_WIDGET(w)); return G_SOURCE_REMOVE; }, g_object_ref(b), g_object_unref);
}

static void pickTheme() {
    string t = str(ui.state, "theme");
    bool dark = t == "dark";
    if (t != "dark" && t != "light") {
        gchar* n = nullptr;
        g_object_get(gtk_settings_get_default(), "gtk-theme-name", &n, nullptr);
        string s = n ? n : "";
        g_free(n);
        for (char& c : s) c = char(tolower(c));
        dark = s.find("dark") != string::npos;
        if (GSettingsSchema* schema = g_settings_schema_source_lookup(g_settings_schema_source_get_default(), "org.gnome.desktop.interface", TRUE)) {
            if (g_settings_schema_has_key(schema, "color-scheme")) { GSettings* g = g_settings_new("org.gnome.desktop.interface"); gchar* v = g_settings_get_string(g, "color-scheme"); if (!strcmp(v, "prefer-dark")) dark = true; g_free(v); g_object_unref(g); }
            g_settings_schema_unref(schema);
        }
    }
    theme = dark ? &NIGHT : &LIGHT;
    string s = css();
    GError* e = nullptr;
    gtk_css_provider_load_from_data(ui.style, s.c_str(), -1, &e);
    if (e) { std::cerr << "css: " << e->message << std::endl; g_error_free(e); }
}

static GtkWidget* over(GtkWidget* w, GtkAlign x, GtkAlign y, int left, int top, int right, int bottom) {
    gtk_widget_set_halign(w, x);
    gtk_widget_set_valign(w, y);
    gtk_widget_set_margin_start(w, left);
    gtk_widget_set_margin_top(w, top);
    gtk_widget_set_margin_end(w, right);
    gtk_widget_set_margin_bottom(w, bottom);
    gtk_overlay_add_overlay(GTK_OVERLAY(ui.stage), w);
    gtk_widget_show_all(w);
    return w;
}

static void showTray(const Json& words) {
    const Json* t = part(ui.state, "tray");
    if (!t) { gone(ui.tray); ui.trayPassword = nullptr; ui.shapes.erase("tray"); return; }
    if (!fresh("tray", *t)) return;
    string had = ui.trayPassword ? valueOf(ui.trayPassword) : "", mode = str(*t, "mode");
    bool writing = ui.trayPassword && gtk_widget_has_focus(ui.trayPassword);
    gone(ui.tray);
    ui.trayPassword = nullptr;
    GtkWidget* c = cls(column(12), "tray");
    gtk_widget_set_size_request(c, 346, -1);
    GtkWidget *two = column(2), *small = line(2);
    add(two, text(str(*t, "title"), "normal strong", 1));
    add(two, text(str(*t, "sub"), "tiny muted", 1));
    add(small, button("tray.add", str(words, "add"), "plus", "icon", [] { pick("files", "", ""); }));
    add(small, button("tray.empty", str(words, "empty"), "xmark", "icon", [] { send({{"do", "emptyTray"}}); }));
    add(c, beside(nullptr, two, small));
    GtkWidget* modes = cls(line(4), "modes");
    gtk_box_set_homogeneous(GTK_BOX(modes), TRUE);
    for (auto& m : list(*t, "modes")) {
        string id = m[0];
        GtkWidget* b = button("tray.mode." + id, m[1], "", id == mode ? "mode on" : "mode", [id] { send({{"do", "mode"}, {"value", id}}); });
        add(modes, b, true);
    }
    add(c, modes);
    add(c, text(str(*t, "why"), yes(*t, "bad") ? "tiny bad" : "tiny muted"));
    if (yes(*t, "password")) {
        GtkWidget* e = entry("tray.password", had, str(words, "password"), str(words, "password"), 200, true, str(words, "show"));
        ui.trayPassword = e;
        flag(e, "wrong", yes(*t, "passwordBad"));
        on(e, "changed", [e] { flag(e, "wrong", false); send({{"do", "trayPassword"}, {"value", valueOf(e)}}); });
        add(c, e);
        if (writing || yes(*t, "passwordBad")) g_idle_add(+[](gpointer) -> gboolean { if (ui.trayPassword) gtk_entry_grab_focus_without_selecting(GTK_ENTRY(ui.trayPassword)); return G_SOURCE_REMOVE; }, nullptr);
    }
    auto toggle = [&](const string& id, bool now, const string& label, std::function<void(bool)> change) {
        GtkWidget* s = gtk_switch_new();
        gtk_switch_set_active(GTK_SWITCH(s), now);
        spoken(s, label);
        name(s, id);
        on(s, "notify::active", [s, change] { change(gtk_switch_get_active(GTK_SWITCH(s))); });
        return s;
    };
    if (yes(*t, "photos")) add(c, beside(nullptr, text(str(words, "clean"), "small"), toggle("tray.clean", yes(*t, "clean"), str(words, "clean"), [](bool v) { send({{"do", "clean"}, {"on", v}}); })));
    if (yes(*t, "all")) add(c, button("tray.all", str(words, "all"), "users", "", [] { send({{"do", "everyone"}}); }));
    ui.tray = over(c, GTK_ALIGN_START, GTK_ALIGN_END, 20, 0, 20, 72);
}

static void buildCard(Card& k, int id, const Json& c) {
    string typed = k.password ? valueOf(k.password) : "", key = "card." + std::to_string(id) + ".";
    bool writing = k.password && gtk_widget_has_focus(k.password);
    GList* all = gtk_container_get_children(GTK_CONTAINER(k.box));
    for (GList* x = all; x; x = x->next) gtk_widget_destroy(GTK_WIDGET(x->data));
    g_list_free(all);
    k.bar = k.info = k.password = k.list = nullptr;
    auto act = [id](const string& a, Json more = Json::object()) { Json m = {{"do", "card"}, {"id", id}, {"act", a}}; m.update(more); send(m); };
    GtkWidget *two = column(2), *small = line(0);
    add(two, text(str(c, "title"), "normal strong", 1));
    add(two, text(str(c, "sub"), "small muted", 1));
    for (auto& b : list(c, "small")) { string a = str(b, "id"); GtkWidget* w = button(key + a, str(b, "label"), str(b, "icon"), "icon", [act, a] { act(a); }); gtk_widget_set_sensitive(w, !yes(b, "off")); add(small, w); }
    GdkPixbuf* picture = str(c, "image").empty() ? nullptr : gdk_pixbuf_new_from_file_at_size(str(c, "image").c_str(), 160, 160, nullptr);
    if (picture) { GdkPixbuf* turned = gdk_pixbuf_apply_embedded_orientation(picture); g_object_unref(picture); picture = turned; }
    add(k.box, beside(sign(str(c, "icon"), yes(c, "off") ? theme->muted : str(c, "color"), 40, picture), two, small));
    if (picture) g_object_unref(picture);
    if (c.contains("bar") && c["bar"].is_number()) {
        k.bar = gtk_progress_bar_new();
        GtkCssProvider* p = gtk_css_provider_new();
        gtk_css_provider_load_from_data(p, ("progressbar progress { background-color: " + str(c, "color") + "; }").c_str(), -1, nullptr);
        gtk_style_context_add_provider(gtk_widget_get_style_context(k.bar), GTK_STYLE_PROVIDER(p), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION + 1);
        // the colour belongs to the inner part, that has a context of its own: it is set for the whole window, by name
        string n = "bar-" + std::to_string(id);
        gtk_widget_set_name(k.bar, n.c_str());
        gtk_css_provider_load_from_data(p, ("#" + n + " progress { background-color: " + str(c, "color") + "; }").c_str(), -1, nullptr);
        gtk_style_context_add_provider_for_screen(gtk_widget_get_screen(ui.window), GTK_STYLE_PROVIDER(p), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION + 1);
        g_signal_connect_data(k.bar, "destroy", G_CALLBACK(+[](GtkWidget*, gpointer d) { gtk_style_context_remove_provider_for_screen(gdk_screen_get_default(), GTK_STYLE_PROVIDER(d)); }), p, +[](gpointer d, GClosure*) { g_object_unref(d); }, GConnectFlags(0));
        add(k.box, k.bar);
    }
    if (!str(c, "said").empty()) { string s = str(c, "said"); if (g_utf8_strlen(s.c_str(), -1) > 3000) s = s.substr(0, size_t(g_utf8_offset_to_pointer(s.c_str(), 3000) - s.c_str())); GtkWidget* l = text(s, "said", 9); gtk_label_set_selectable(GTK_LABEL(l), TRUE); gtk_widget_set_can_focus(l, FALSE); add(k.box, l); }
    k.info = text(str(c, "info"), yes(c, "bad") ? "small bad" : "small muted");
    if (!str(c, "info").empty()) add(k.box, k.info); else { gtk_widget_destroy(g_object_ref_sink(k.info)); k.info = nullptr; }
    if (const Json* p = part(c, "password")) {
        GtkWidget* e = entry(key + "password", typed, str(*p, "ph"), str(*p, "ph"), 200, true, "");
        k.password = e;
        flag(e, "wrong", !str(*p, "why").empty());
        auto go = [act, e] { string v = valueOf(e); if (!v.empty()) act("password", {{"value", v}}); };
        on(e, "activate", go);
        GtkWidget* b = button(key + "unlock", str(*p, "label"), "", "primary", go);
        gtk_widget_set_sensitive(b, !yes(*p, "busy"));
        add(k.box, beside(nullptr, e, b, 8));
        if (!str(*p, "why").empty()) add(k.box, text(str(*p, "why"), "small bad"));
        if (writing) gtk_entry_grab_focus_without_selecting(GTK_ENTRY(e));
    }
    if (!list(c, "acts").empty()) {
        GtkWidget* f = wrap();
        for (auto& b : list(c, "acts")) { string a = str(b, "id"); put(f, button(key + a, str(b, "label"), str(b, "icon"), str(b, "tone") == "primary" ? "primary" : "", [act, a] { act(a); })); }
        add(k.box, f);
    }
    if (c.contains("names")) {
        GtkWidget* l = names(c["names"]);
        k.list = l;
        GtkWidget* b = button(key + "names", str(c, "namesTitle"), "", "plain", [id] { Card& x = ui.card[id]; x.open = !x.open; gtk_widget_set_visible(x.list, x.open); });
        gtk_widget_set_halign(b, GTK_ALIGN_START);
        add(k.box, b);
        add(k.box, l);
        gtk_widget_show_all(l);
        gtk_widget_set_no_show_all(l, TRUE);
        gtk_widget_set_visible(l, k.open);
    }
    gtk_widget_show_all(k.box);
}

static void showCards(const Json& words) {
    const Json& all = list(ui.state, "cards");
    if (all.empty()) { ui.card.clear(); gone(ui.panel); return; }
    if (!ui.panel) {
        ui.card.clear();
        ui.panel = cls(column(0), "panel");
        gtk_widget_set_size_request(ui.panel, 340, -1);
        gtk_widget_set_hexpand(ui.panel, FALSE);  // the words inside ask for room: the panel keeps its width
        GtkWidget* h = beside(nullptr, text(str(words, "transfers"), "normal strong", 1), button("cards.clear", str(words, "clear"), "", "plain", [] { send({{"do", "clearFinished"}}); }));
        gtk_widget_set_margin_start(h, 18); gtk_widget_set_margin_end(h, 14); gtk_widget_set_margin_top(h, 14);
        add(ui.panel, h);
        GtkWidget* s = gtk_scrolled_window_new(nullptr, nullptr);
        gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(s), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
        ui.cards = column(0);
        gtk_widget_set_margin_start(ui.cards, 18); gtk_widget_set_margin_end(ui.cards, 18); gtk_widget_set_margin_bottom(ui.cards, 18);
        gtk_container_add(GTK_CONTAINER(s), ui.cards);
        add(ui.panel, s, true);
        gtk_box_pack_end(GTK_BOX(gtk_widget_get_parent(ui.stage)), ui.panel, FALSE, FALSE, 0);
        gtk_widget_show_all(ui.panel);
    }
    std::map<int, bool> now;
    int place = 0;
    for (auto& c : all) {
        int id = num(c, "id");
        now[id] = true;
        Card& k = ui.card[id];
        if (k.old.empty()) { k.box = cls(column(10), "card"); add(ui.cards, k.box); }
        Json still = c;
        still["bar"] = c.contains("bar") && c["bar"].is_number();
        still.erase("info");
        string s = still.dump();
        if (s != k.old) { k.old = s; buildCard(k, id, c); }
        if (k.bar) gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(k.bar), std::min(1., std::max(0., c["bar"].get<double>())));
        if (k.info && str(c, "info") != gtk_label_get_text(GTK_LABEL(k.info))) gtk_label_set_text(GTK_LABEL(k.info), str(c, "info").c_str());
        gtk_box_reorder_child(GTK_BOX(ui.cards), k.box, place++);
    }
    for (auto i = ui.card.begin(); i != ui.card.end();) if (!now.count(i->first)) { gtk_widget_destroy(i->second.box); i = ui.card.erase(i); } else ++i;
}

static void closeSheet() { if (const Json* s = part(ui.state, "sheet")) send({{"do", "sheet"}, {"id", num(*s, "id")}, {"act", "close"}}); }

static void showSheet(const Json& words) {
    const Json* s = part(ui.state, "sheet");
    if (!s) { if (ui.shade) { gone(ui.shade); ui.sheetShape.clear(); ui.values.clear(); } return; }
    int id = num(*s, "id");
    string called = str(*s, "name"), now = std::to_string(id) + "/" + std::to_string(num(*s, "version")) + "/" + (called == "settings" ? "" : (*s)["parts"].dump());
    if (now == ui.sheetShape) return;
    ui.sheetShape = now;
    gone(ui.shade);
    ui.values.clear();
    bool live = called == "settings";
    auto act = [id](const string& a, Json more = Json::object()) {
        Json v = Json::object();
        for (auto& x : ui.values) v[x.first] = valueOf(x.second);
        Json m = {{"do", "sheet"}, {"id", id}, {"act", a}, {"values", v}};
        m.update(more);
        send(m);
    };
    string submit;
    for (auto& p : list(*s, "parts")) if (str(p, "k") == "buttons") { submit.clear(); for (auto& b : list(p, "items")) if (str(b, "tone") == "primary") submit = str(b, "id"); }
    GtkWidget *body = column(16), *left = nullptr, *qr = nullptr, *first = nullptr;
    int beforeCode = 0;
    auto make = [&](const Json& b, const char* look) { string a = str(b, "id"), tone = str(b, "tone"); return button("sheet." + a, str(b, "label"), str(b, "icon"), tone == "primary" ? "primary" : tone == "bad" ? "danger" : look, [act, a] { act(a); }); };
    for (auto& p : list(*s, "parts")) {
        string k = str(p, "k"), pid = str(p, "id"), label = str(p, "label");
        GtkWidget* w = nullptr;
        if (k == "text") {
            string tone = str(p, "tone");
            w = text(str(p, "v"), tone == "hint" ? "small muted" : tone == "good" ? "normal good" : tone == "bad" ? "normal bad" : "normal");
            if (!str(p, "icon").empty()) w = beside(mark(str(p, "icon"), tone == "good" ? theme->ok : theme->muted), w, nullptr, 9);
        } else if (k == "title") w = text(str(p, "v"), "normal strong");
        else if (k == "quote") w = text(str(p, "v"), "normal quote");
        else if (k == "digits") w = text(str(p, "v"), "digits", 0, true);
        else if (k == "code") { w = column(4); add(w, text(label, "small muted")); add(w, text(str(p, "v"), "code", 1)); }
        else if (k == "qr") {
            int n = num(p, "size");
            string cells = str(p, "cells");
            qr = canvas(224, 224, [n, cells](cairo_t* c, int w, int) {
                cairo_set_source_rgb(c, 1, 1, 1);
                cairo_rectangle(c, 0, 0, w, w);
                cairo_fill(c);
                int z = (w - 20) / n, o = (w - z * n) / 2;
                cairo_set_antialias(c, CAIRO_ANTIALIAS_NONE);
                cairo_set_source_rgb(c, .043, .07, .125);
                for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) if (cells[size_t(y * n + x)] == '1') cairo_rectangle(c, o + x * z, o + y * z, z, z);
                cairo_fill(c);
            });
            spoken(qr, label);
            left = column(12);
            gtk_widget_set_valign(left, GTK_ALIGN_CENTER);
            GtkWidget* l = line(24);
            add(l, qr);
            add(l, left, true);
            add(body, l);
            continue;
        } else if (k == "file") { GtkWidget* two = column(3); add(two, text(str(p, "title"), "name", 3)); add(two, text(str(p, "sub"), "small muted")); w = beside(sign(str(p, "icon"), str(p, "color"), 58), two, nullptr, 16); }
        else if (k == "names") w = names(list(p, "items"));
        else if (k == "buttons") {
            bool primary = false;
            for (auto& b : list(p, "items")) primary = primary || !str(b, "tone").empty();
            w = line(10);
            gtk_widget_set_halign(w, !live && primary ? GTK_ALIGN_END : GTK_ALIGN_START);
            for (auto& b : list(p, "items")) add(w, make(b, ""));
        } else if (k == "grid") {
            w = gtk_grid_new();
            gtk_grid_set_column_homogeneous(GTK_GRID(w), TRUE);
            gtk_grid_set_column_spacing(GTK_GRID(w), 8);
            gtk_grid_set_row_spacing(GTK_GRID(w), 8);
            int n = 0;
            for (auto& b : list(p, "items")) { GtkWidget* x = make(b, "cell"); gtk_widget_set_hexpand(x, TRUE); gtk_grid_attach(GTK_GRID(w), x, n % 2, n / 2, 1, 1); n++; }
        } else if (k == "field") {
            GtkWidget* f;
            w = column(7);
            add(w, text(label, "small strong"));
            if (yes(p, "area")) {
                f = gtk_text_view_new();
                gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(f), GTK_WRAP_WORD_CHAR);
                gtk_text_buffer_set_text(gtk_text_view_get_buffer(GTK_TEXT_VIEW(f)), str(p, "v").c_str(), -1);
                gtk_text_view_set_accepts_tab(GTK_TEXT_VIEW(f), FALSE);
                spoken(f, label);
                name(f, "sheet." + pid);
                GtkWidget* sw = cls(gtk_scrolled_window_new(nullptr, nullptr), "area");
                gtk_widget_set_size_request(sw, -1, 150);
                gtk_container_add(GTK_CONTAINER(sw), f);
                add(w, sw);
            } else {
                f = entry("sheet." + pid, str(p, "v"), str(p, "ph"), label, std::max(1, num(p, "max")), false, "");
                if (live) on(f, "changed", [act, pid, f] { act(pid, {{"value", valueOf(f)}}); });
                on(f, "activate", [act, submit] { if (!submit.empty()) act(submit); });
                add(w, f);
            }
            ui.values[pid] = f;
            if (!first) first = f;
        } else if (k == "select") {
            GtkWidget* c = gtk_combo_box_text_new();
            for (auto& o : list(p, "options")) gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(c), o[0].get<string>().c_str(), o[1].get<string>().c_str());
            gtk_combo_box_set_active_id(GTK_COMBO_BOX(c), str(p, "v").c_str());
            spoken(c, label);
            name(c, "sheet." + pid);
            if (yes(p, "live")) on(c, "changed", [act, pid, c] { act(pid, {{"value", valueOf(c)}}); });
            ui.values[pid] = c;
            w = beside(nullptr, text(label, "small strong"), c);
        } else if (k == "toggle") {
            GtkWidget *two = column(1), *sw = gtk_switch_new();
            add(two, text(label, "normal"));
            add(two, text(str(p, "hint"), "tiny muted"));
            gtk_switch_set_active(GTK_SWITCH(sw), yes(p, "on"));
            spoken(sw, label);
            name(sw, "sheet." + pid);
            on(sw, "notify::active", [act, pid, sw] { act(pid, {{"on", bool(gtk_switch_get_active(GTK_SWITCH(sw)))}}); });
            w = beside(mark(str(p, "icon"), theme->muted, 16), two, sw);
        } else if (k == "colors") {
            w = column(7);
            add(w, text(label, "small strong"));
            GtkWidget* l = line(8);
            int n = 0;
            for (auto& c : list(p, "colors")) {
                string q = c;
                GtkWidget* b = cls(gtk_button_new(), n == num(p, "v") ? "colour on" : "colour");
                gtk_container_add(GTK_CONTAINER(b), canvas(28, 28, [q](cairo_t* cr, int a, int) { GdkRGBA x = rgba(q); cairo_arc(cr, a / 2., a / 2., a / 2., 0, 2 * G_PI); cairo_set_source_rgba(cr, x.red, x.green, x.blue, 1); cairo_fill(cr); }));
                spoken(b, label + " " + std::to_string(n + 1));
                name(b, "sheet.color." + std::to_string(n));
                on(b, "clicked", [act, pid, n, l, b] {
                    GList* all = gtk_container_get_children(GTK_CONTAINER(l));
                    for (GList* x = all; x; x = x->next) flag(GTK_WIDGET(x->data), "on", x->data == b);
                    g_list_free(all);
                    act(pid, {{"value", n}});
                });
                add(l, b);
                n++;
            }
            add(w, l);
        } else if (k == "line") w = beside(nullptr, text(str(p, "v"), "normal", 1), button("sheet." + pid, label, "", "plain", [act, pid] { act(pid); }));
        if (!w) continue;
        if (left && beforeCode < 3) { add(left, w); beforeCode++; } else add(body, w);
    }
    GtkWidget* sheet = cls(column(0), "sheet");
    gtk_widget_set_size_request(sheet, called == "connect" ? 620 : 470, -1);
    gtk_widget_set_halign(sheet, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(sheet, GTK_ALIGN_CENTER);
    GtkWidget* x = button("sheet.close", str(words, "close"), "xmark", "icon", closeSheet);
    GtkWidget* h = beside(nullptr, text(str(*s, "title"), "title", 2), x);
    gtk_widget_set_margin_start(h, 22); gtk_widget_set_margin_end(h, 16); gtk_widget_set_margin_top(h, 16);
    add(sheet, h);
    GtkWidget* sw = gtk_scrolled_window_new(nullptr, nullptr);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_widget_set_margin_start(body, 22); gtk_widget_set_margin_end(body, 22); gtk_widget_set_margin_top(body, 14); gtk_widget_set_margin_bottom(body, 22);
    gtk_container_add(GTK_CONTAINER(sw), body);
    add(sheet, sw);
    GtkWidget* eat = gtk_event_box_new();  // what is pressed inside does not close it
    gtk_widget_set_halign(eat, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(eat, GTK_ALIGN_CENTER);
    gtk_container_add(GTK_CONTAINER(eat), sheet);
    g_signal_connect(eat, "button-press-event", G_CALLBACK(+[](GtkWidget*, GdkEvent*, gpointer) -> gboolean { return TRUE; }), nullptr);
    ui.shade = cls(gtk_event_box_new(), "shade");
    gtk_container_add(GTK_CONTAINER(ui.shade), eat);
    g_signal_connect(ui.shade, "button-press-event", G_CALLBACK(+[](GtkWidget*, GdkEvent*, gpointer) -> gboolean { closeSheet(); return TRUE; }), nullptr);
    gtk_overlay_add_overlay(GTK_OVERLAY(ui.outer), ui.shade);
    gtk_overlay_reorder_overlay(GTK_OVERLAY(ui.outer), ui.shade, 0);
    gtk_widget_show_all(ui.shade);
    // as tall as its content, and no taller than the window: GTK alone would measure the words in a narrow column
    int least, tall, room = std::max(260, gtk_widget_get_allocated_height(ui.outer) - 110);
    gtk_widget_get_preferred_height_for_width(body, called == "connect" ? 618 : 468, &least, &tall);
    gtk_scrolled_window_set_min_content_height(GTK_SCROLLED_WINDOW(sw), std::min(tall, room));
    if (first && !live) gtk_widget_grab_focus(first); else gtk_widget_grab_focus(x);
}

static void show() {
    const Json none = Json::object(), &words = part(ui.state, "words") ? ui.state["words"] : none;
    if (fresh("look", {str(ui.state, "theme"), str(ui.state, "lang")})) {
        string keep = ui.shapes["look"];
        ui.shapes.clear();
        ui.shapes["look"] = keep;
        ui.language = str(ui.state, "lang");
        pickTheme();
        for (GtkWidget** w : {&ui.head, &ui.right, &ui.hint, &ui.dock, &ui.empty, &ui.tray, &ui.panel}) gone(*w);
        ui.trayPassword = ui.room = nullptr;
        ui.card.clear();
        ui.sheetShape.clear();
        ui.head = column(4);
        ui.led = canvas(9, 9, [](cairo_t* c, int, int) { GdkRGBA q = rgba(ui.good ? theme->ok : theme->warn); cairo_arc(c, 4.5, 4.5, 4.5, 0, 2 * G_PI); cairo_set_source_rgba(c, q.red, q.green, q.blue, 1); cairo_fill(c); });
        ui.status = gtk_label_new("");
        cls(ui.status, "small muted strong");
        GtkWidget* l = line(9);
        add(l, ui.led);
        add(l, ui.status);
        add(ui.head, l);
        over(ui.head, GTK_ALIGN_START, GTK_ALIGN_START, 20, 20, 0, 0);
        ui.right = line(8);
        add(ui.right, button("top.connect", str(words, "connect"), "qrcode", "primary", [] { send({{"do", "connect"}}); }));
        GtkWidget* gear = button("top.settings", "", "gear", "", [] { send({{"do", "settings"}}); });
        gtk_widget_set_tooltip_text(gear, str(words, "settings").c_str());
        spoken(gear, str(words, "settings"));
        add(ui.right, gear);
        over(ui.right, GTK_ALIGN_END, GTK_ALIGN_START, 0, 12, 18, 0);
        ui.hint = cls(gtk_label_new(""), "small muted");
        over(ui.hint, GTK_ALIGN_CENTER, GTK_ALIGN_START, 20, 66, 20, 0);
        ui.dock = line(8);
        add(ui.dock, button("dock.files", str(words, "files"), "file", "dock", [] { pick("files", "", ""); }));
        add(ui.dock, button("dock.folder", str(words, "folder"), "folder-open", "dock", [] { pick("folder", "", ""); }));
        add(ui.dock, button("dock.text", str(words, "text"), "message", "dock", [] { send({{"do", "text"}, {"text", ""}}); }));
        over(ui.dock, GTK_ALIGN_START, GTK_ALIGN_END, 20, 0, 20, 18);
    }
    if (const Json* st = part(ui.state, "status")) {
        bool good = str(*st, "led") == "ok";
        if (good != ui.good) { ui.good = good; gtk_widget_queue_draw(ui.led); }
        if (str(*st, "text") != gtk_label_get_text(GTK_LABEL(ui.status))) gtk_label_set_text(GTK_LABEL(ui.status), str(*st, "text").c_str());
    }
    if (str(ui.state, "hint") != gtk_label_get_text(GTK_LABEL(ui.hint))) gtk_label_set_text(GTK_LABEL(ui.hint), str(ui.state, "hint").c_str());
    if (fresh("room", str(ui.state, "room"))) {
        gone(ui.room);
        if (!str(ui.state, "room").empty()) {
            ui.room = line(6);
            add(ui.room, cls(gtk_label_new(str(words, "code").c_str()), "small muted"));
            add(ui.room, cls(gtk_label_new(str(ui.state, "room").c_str()), "small muted strong"));
            add(ui.room, button("room.leave", str(words, "leave"), "", "plain", [] { send({{"do", "leave"}}); }));
            add(ui.head, ui.room);
            gtk_widget_show_all(ui.room);
        }
    }
    if (fresh("empty", ui.state.value("empty", Json()))) {
        gone(ui.empty);
        if (const Json* e = part(ui.state, "empty")) {
            GtkWidget* c = column(12);
            gtk_widget_set_size_request(c, 430, -1);
            add(c, text(str(*e, "title"), "big", 0, true));
            add(c, text(str(*e, "text"), "normal muted", 0, true));
            GtkWidget* b = button("empty.connect", str(words, "qr"), "qrcode", "", [] { send({{"do", "connect"}}); });
            gtk_widget_set_halign(b, GTK_ALIGN_CENTER);
            add(c, b);
            if (!str(*e, "far").empty()) add(c, text(str(*e, "far"), "small far", 0, true));
            ui.empty = over(c, GTK_ALIGN_CENTER, GTK_ALIGN_START, 20, 150, 20, 0);
        }
    }
    showTray(words);
    showCards(words);
    showSheet(words);
    if (yes(ui.state, "awake") != (ui.awake != 0)) {
        if (ui.awake) { gtk_application_uninhibit(app, ui.awake); ui.awake = 0; }
        else ui.awake = gtk_application_inhibit(app, GTK_WINDOW(ui.window), GTK_APPLICATION_INHIBIT_SUSPEND, "Files are travelling");
    }
}

static void playSound(const string& kind) {
    if (drive) return;
    string f = cacheDir + "/sound-" + kind + ".wav";
    if (!g_file_test(f.c_str(), G_FILE_TEST_EXISTS)) { size_t n = 0; const uint8_t* b = vd_sound(kind.c_str(), &n); if (!n || !g_file_set_contents(f.c_str(), reinterpret_cast<const gchar*>(b), gssize(n), nullptr)) return; }
    for (const char* p : {"pw-play", "paplay", "aplay"}) {
        gchar* there = g_find_program_in_path(p);
        if (!there) continue;
        gchar* args[] = {there, const_cast<gchar*>(f.c_str()), nullptr};
        g_spawn_async(nullptr, args, nullptr, GSpawnFlags(G_SPAWN_STDOUT_TO_DEV_NULL | G_SPAWN_STDERR_TO_DEV_NULL), nullptr, nullptr, nullptr, nullptr);
        g_free(there);
        return;
    }
}
static void openUri(const string& uri) { if (!drive) gtk_show_uri_on_window(GTK_WINDOW(ui.window), uri.c_str(), GDK_CURRENT_TIME, nullptr); }
static string uriOf(const string& path) { gchar* u = g_filename_to_uri(path.c_str(), nullptr, nullptr); string s = u ? u : ""; g_free(u); return s; }
/** The file manager opens with the file already chosen; the older ones only open the folder. */
static void reveal(const string& path) {
    if (drive) return;
    GDBusConnection* bus = g_bus_get_sync(G_BUS_TYPE_SESSION, nullptr, nullptr);
    if (bus) {
        string u = uriOf(path);
        const gchar* all[] = {u.c_str(), nullptr};
        GVariant* r = g_dbus_connection_call_sync(bus, "org.freedesktop.FileManager1", "/org/freedesktop/FileManager1", "org.freedesktop.FileManager1", "ShowItems", g_variant_new("(^ass)", all, ""), nullptr, G_DBUS_CALL_FLAGS_NONE, 2000, nullptr, nullptr);
        g_object_unref(bus);
        if (r) { g_variant_unref(r); return; }
    }
    openUri(uriOf(path.substr(0, path.rfind('/'))));
}

static void hear(const string& s) {
    if (drive) std::cout << s << std::endl;
    Json e = Json::parse(s, nullptr, false);
    if (!e.is_object()) return;
    string ev = str(e, "ev");
    if (ev == "state") { ui.state = std::move(e); show(); }
    else if (ev == "toast") toast(str(e, "text"), yes(e, "bad"));
    else if (ev == "sound") playSound(str(e, "kind"));
    else if (ev == "notify") {
        GNotification* n = g_notification_new(str(e, "title").c_str());
        g_notification_set_body(n, str(e, "body").c_str());
        g_application_send_notification(G_APPLICATION(app), nullptr, n);
        g_object_unref(n);
        gtk_window_set_urgency_hint(GTK_WINDOW(ui.window), TRUE);
    } else if (ev == "pick") pick(str(e, "what"), str(e, "to"), str(e, "mode"));
    else if (ev == "open") openUri(uriOf(str(e, "path")));
    else if (ev == "reveal") reveal(str(e, "path"));
    else if (ev == "url") { string u = str(e, "url"), l = u.substr(0, 8); for (char& c : l) c = char(tolower(c)); if (!l.rfind("https://", 0) || !l.rfind("http://", 0)) openUri(u); }
    else if (ev == "copy") gtk_clipboard_set_text(gtk_clipboard_get(GDK_SELECTION_CLIPBOARD), str(e, "text").c_str(), -1);
    else if (ev == "trayEmpty") { if (ui.trayPassword) gtk_entry_set_text(GTK_ENTRY(ui.trayPassword), ""); }
    else if (ev == "wave") {
        gtk_window_set_urgency_hint(GTK_WINDOW(ui.window), TRUE);
        g_timeout_add(50, +[](gpointer) -> gboolean {
            static const int moves[] = {9, 0, 16, 0, 10, 0, 4, 0};
            static size_t k = 0;
            gtk_widget_set_margin_start(ui.stage, moves[k++]);
            if (k < 8) return G_SOURCE_CONTINUE;
            k = 0;
            return G_SOURCE_REMOVE;
        }, nullptr);
    }
}

// --------------------------------------------------------------------------------------------- sea

static gboolean drawSea(GtkWidget* w, cairo_t* c, gpointer) {
    int W = gtk_widget_get_allocated_width(w), H = gtk_widget_get_allocated_height(w);
    GdkRGBA a = rgba(theme->bg);
    cairo_pattern_t* g = cairo_pattern_create_linear(0, 0, 0, H);
    cairo_pattern_add_color_stop_rgb(g, 0, a.red, a.green, a.blue);
    cairo_pattern_add_color_stop_rgb(g, 1, a.red * .95 + .05 * .12, a.green * .95 + .05 * .37, a.blue * .95 + .05);
    cairo_set_source(c, g);
    cairo_paint(c);
    cairo_pattern_destroy(g);
    gboolean moving = TRUE;
    g_object_get(gtk_settings_get_default(), "gtk-enable-animations", &moving, nullptr);
    size_t n = 0;
    const float* v = vd_frame(core, float(W), float(H), ui.tray && W < 900 ? float(gtk_widget_get_allocated_height(ui.tray)) + 80 : 78, theme->dark, !moving, &n);
    play(c, v, n, [c, w](int k, double x, double y, double size, bool bold, double width, GdkRGBA q) {
        PangoLayout* l = gtk_widget_create_pango_layout(w, vd_frame_text(core, k));
        PangoFontDescription* f = pango_font_description_copy(pango_context_get_font_description(gtk_widget_get_pango_context(w)));
        pango_font_description_set_absolute_size(f, size * PANGO_SCALE);
        pango_font_description_set_weight(f, bold ? PANGO_WEIGHT_SEMIBOLD : PANGO_WEIGHT_MEDIUM);
        pango_layout_set_font_description(l, f);
        pango_font_description_free(f);
        int tw, th;
        pango_layout_get_pixel_size(l, &tw, &th);
        if (width > 0 && tw > width) { pango_layout_set_width(l, int(width * PANGO_SCALE)); pango_layout_set_ellipsize(l, PANGO_ELLIPSIZE_END); pango_layout_get_pixel_size(l, &tw, &th); tw = int(width); }
        cairo_move_to(c, x - tw / 2., y - th / 2.);
        cairo_set_source_rgba(c, q.red, q.green, q.blue, q.alpha);
        pango_cairo_show_layout(c, l);
        g_object_unref(l);
    });
    if (ui.held) { GdkRGBA q = rgba(theme->accent); cairo_rectangle(c, 1.5, 1.5, W - 3, H - 3); cairo_set_line_width(c, 3); cairo_set_source_rgba(c, q.red, q.green, q.blue, 1); cairo_stroke(c); }
    return TRUE;
}
static void hold(bool on, double x, double y) { if (ui.held != on && ui.empty) gtk_widget_set_opacity(ui.empty, on ? .25 : 1); ui.held = on; vd_hold(core, on, float(x), float(y), ui.files); }
static string firstBubble() {
    int W = gtk_widget_get_allocated_width(ui.sea), H = gtk_widget_get_allocated_height(ui.sea);
    for (int y = 20; y < H; y += 12) for (int x = 10; x < W; x += 12) { string id = vd_at(core, float(x), float(y)); if (!id.empty() && id != "me") return id; }
    return "";
}
static void addUris(gchar** uris, const string& to) {
    Json paths = Json::array();
    for (gchar** u = uris; u && *u; u++) { gchar* f = g_filename_from_uri(*u, nullptr, nullptr); if (f) paths.push_back(string(f)); g_free(f); }
    send({{"do", "add"}, {"paths", paths}, {"to", to}});
}
static GtkWidget* makeSea() {
    GtkWidget* s = gtk_drawing_area_new();
    gtk_widget_set_hexpand(s, TRUE);
    gtk_widget_set_vexpand(s, TRUE);
    gtk_widget_add_events(s, GDK_BUTTON_PRESS_MASK | GDK_BUTTON_RELEASE_MASK | GDK_POINTER_MOTION_MASK | GDK_LEAVE_NOTIFY_MASK);
    g_signal_connect(s, "draw", G_CALLBACK(drawSea), nullptr);
    gtk_widget_add_tick_callback(s, +[](GtkWidget* w, GdkFrameClock*, gpointer) -> gboolean { gtk_widget_queue_draw(w); return G_SOURCE_CONTINUE; }, nullptr, nullptr);
    g_signal_connect(s, "button-press-event", G_CALLBACK(+[](GtkWidget*, GdkEventButton* e, gpointer) -> gboolean { gtk_window_set_focus(GTK_WINDOW(ui.window), nullptr); ui.down = e->button == 1 ? vd_at(core, float(e->x), float(e->y)) : ""; return TRUE; }), nullptr);
    g_signal_connect(s, "button-release-event", G_CALLBACK(+[](GtkWidget*, GdkEventButton* e, gpointer) -> gboolean { string id = vd_at(core, float(e->x), float(e->y)); if (!id.empty() && id == ui.down) send({{"do", "tap"}, {"id", id}}); ui.down.clear(); return TRUE; }), nullptr);
    g_signal_connect(s, "motion-notify-event", G_CALLBACK(+[](GtkWidget* w, GdkEventMotion* e, gpointer) -> gboolean {
        static bool hand = false;
        string id = vd_at(core, float(e->x), float(e->y));
        vd_hover(core, id.c_str());
        if (hand != !id.empty()) { hand = !id.empty(); GdkCursor* c = hand ? gdk_cursor_new_from_name(gtk_widget_get_display(w), "pointer") : nullptr; gdk_window_set_cursor(gtk_widget_get_window(w), c); if (c) g_object_unref(c); }
        return FALSE;
    }), nullptr);
    g_signal_connect(s, "leave-notify-event", G_CALLBACK(+[](GtkWidget*, GdkEvent*, gpointer) -> gboolean { vd_hover(core, ""); return FALSE; }), nullptr);
    GtkTargetEntry uri{const_cast<gchar*>("text/uri-list"), 0, 0};
    gtk_drag_dest_set(s, GtkDestDefaults(0), &uri, 1, GDK_ACTION_COPY);
    g_signal_connect(s, "drag-motion", G_CALLBACK(+[](GtkWidget* w, GdkDragContext* d, gint x, gint y, guint t, gpointer) -> gboolean {
        GdkAtom a = gtk_drag_dest_find_target(w, d, nullptr);
        if (a == GDK_NONE) { gdk_drag_status(d, GdkDragAction(0), t); return FALSE; }
        if (!ui.held) { ui.files = 1; ui.asking = true; gtk_drag_get_data(w, d, a, t); }  // how many they are
        hold(true, x, y);
        gdk_drag_status(d, GDK_ACTION_COPY, t);
        return TRUE;
    }), nullptr);
    g_signal_connect(s, "drag-leave", G_CALLBACK(+[](GtkWidget*, GdkDragContext*, guint, gpointer) { g_idle_add(+[](gpointer) -> gboolean { if (ui.held) hold(false, 0, 0); return G_SOURCE_REMOVE; }, nullptr); }), nullptr);
    g_signal_connect(s, "drag-drop", G_CALLBACK(+[](GtkWidget* w, GdkDragContext* d, gint, gint, guint t, gpointer) -> gboolean { ui.asking = false; GdkAtom a = gtk_drag_dest_find_target(w, d, nullptr); if (a == GDK_NONE) return FALSE; gtk_drag_get_data(w, d, a, t); return TRUE; }), nullptr);
    g_signal_connect(s, "drag-data-received", G_CALLBACK(+[](GtkWidget*, GdkDragContext* d, gint x, gint y, GtkSelectionData* data, guint, guint t, gpointer) {
        gchar** uris = gtk_selection_data_get_uris(data);
        if (ui.asking) { ui.asking = false; ui.files = uris ? std::max(1, int(g_strv_length(uris))) : 1; }
        else { vd_hold(core, 1, float(x), float(y), ui.files); string to = vd_hold(core, 0, float(x), float(y), 0); hold(false, 0, 0); if (uris) addUris(uris, to); gtk_drag_finish(d, uris != nullptr, FALSE, t); }
        g_strfreev(uris);
    }), nullptr);
    return s;
}

// ------------------------------------------------------------------------- for the automatic tests

/** With --drive the app reads commands from the standard input, one JSON per line, and prints every event:
 *  press a button, write in a field, take a picture of its own window. Nothing else can use it. */
static void driven(const string& l) {
    Json m = Json::parse(l, nullptr, false);
    if (!m.is_object()) return;
    auto said = [](const Json& j) { std::cout << j.dump() << std::endl; };
    if (m.contains("press")) {
        auto i = named.find(str(m, "press"));
        bool ok = i != named.end();
        if (ok) { GtkWidget* w = i->second; if (GTK_IS_SWITCH(w)) gtk_switch_set_active(GTK_SWITCH(w), !gtk_switch_get_active(GTK_SWITCH(w))); else gtk_button_clicked(GTK_BUTTON(w)); }
        said({{"ev", "pressed"}, {"id", m["press"]}, {"ok", ok}});
    } else if (m.contains("write")) {
        auto i = named.find(str(m, "write"));
        bool ok = i != named.end();
        if (ok) { gtk_widget_grab_focus(i->second); if (GTK_IS_TEXT_VIEW(i->second)) gtk_text_buffer_set_text(gtk_text_view_get_buffer(GTK_TEXT_VIEW(i->second)), str(m, "value").c_str(), -1); else gtk_entry_set_text(GTK_ENTRY(i->second), str(m, "value").c_str()); }
        said({{"ev", "written"}, {"id", m["write"]}, {"ok", ok}});
    } else if (m.contains("tap")) { string id = firstBubble(); if (!id.empty()) send({{"do", "tap"}, {"id", id}}); said({{"ev", "tapped"}, {"ok", !id.empty()}}); }
    else if (m.contains("shot")) {
        int W = gtk_widget_get_allocated_width(ui.outer), H = gtk_widget_get_allocated_height(ui.outer);
        cairo_surface_t* s = cairo_image_surface_create(CAIRO_FORMAT_RGB24, W, H);
        cairo_t* c = cairo_create(s);
        gtk_widget_draw(ui.outer, c);
        cairo_surface_write_to_png(s, str(m, "shot").c_str());
        cairo_destroy(c);
        cairo_surface_destroy(s);
        said({{"ev", "shot"}, {"path", m["shot"]}});
    } else if (m.contains("size")) { gtk_window_resize(GTK_WINDOW(ui.window), m["size"][0], m["size"][1]); said({{"ev", "sized"}}); }
    else send(m);
}

static void later(const string& s, void (*job)(const string&)) {
    struct Job { string s; void (*job)(const string&); };
    g_idle_add(+[](gpointer d) -> gboolean { auto* j = static_cast<Job*>(d); j->job(j->s); delete j; return G_SOURCE_REMOVE; }, new Job{s, job});
}

// ------------------------------------------------------------------------------------- start and end

static void addFiles(const std::vector<string>& f) { send({{"do", "add"}, {"paths", f}}); }
static void message(GtkWindow* over, const char* words) { GtkWidget* d = gtk_message_dialog_new(over, GTK_DIALOG_MODAL, GTK_MESSAGE_ERROR, GTK_BUTTONS_CLOSE, "%s", words); gtk_dialog_run(GTK_DIALOG(d)); gtk_widget_destroy(d); }

static void activate(GtkApplication*, gpointer) {
    if (ui.window) { gtk_window_present(GTK_WINDOW(ui.window)); return; }
    string data = string(g_get_user_data_dir()) + "/vault-drop", down;
    cacheDir = string(g_get_user_cache_dir()) + "/vault-drop";
    const gchar* d = g_get_user_special_dir(G_USER_DIRECTORY_DOWNLOAD);
    down = (d && strcmp(d, g_get_home_dir()) ? string(d) : string(g_get_home_dir()) + "/Downloads") + "/Vault Drop";
    Json setup = {{"kind", "laptop"}};
    if (drive) {
        if (const char* x = getenv("VAULT_DROP_DIR")) { data = string(x) + "/data"; cacheDir = string(x) + "/cache"; down = string(x) + "/downloads"; }
        if (const char* x = getenv("VAULT_DROP_SERVER")) setup["server"] = x;
        if (const char* x = getenv("VAULT_DROP_ORIGIN")) setup["origin"] = x;
    }
    g_mkdir_with_parents(cacheDir.c_str(), 0700);
    setup["data"] = data;
    setup["cache"] = cacheDir + "/work";
    setup["downloads"] = down;
    core = vd_start(setup.dump().c_str(), [](const char* e, void*) { later(e, hear); }, nullptr, [](const char* t) -> char* { gchar* n = g_utf8_normalize(t, -1, G_NORMALIZE_NFC); char* out = strdup(n ? n : t); g_free(n); return out; });
    if (!core) { message(nullptr, "Vault Drop cannot start: its folder cannot be written.\nVault Drop non parte: non può scrivere nella sua cartella."); g_application_quit(G_APPLICATION(app)); return; }

    ui.style = gtk_css_provider_new();
    gtk_style_context_add_provider_for_screen(gdk_screen_get_default(), GTK_STYLE_PROVIDER(ui.style), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    pickTheme();
    ui.window = gtk_application_window_new(app);
    gtk_window_set_title(GTK_WINDOW(ui.window), "Vault Drop");
    gtk_window_set_icon_name(GTK_WINDOW(ui.window), "com.vaultsemplice.drop");
    gtk_window_set_default_size(GTK_WINDOW(ui.window), 1060, 720);
    ui.outer = gtk_overlay_new();
    gtk_widget_set_size_request(ui.outer, 760, 600);
    GtkWidget* both = line(0);
    ui.stage = gtk_overlay_new();
    ui.sea = makeSea();
    gtk_container_add(GTK_CONTAINER(ui.stage), ui.sea);
    gtk_box_pack_start(GTK_BOX(both), ui.stage, TRUE, TRUE, 0);
    gtk_container_add(GTK_CONTAINER(ui.outer), both);
    ui.toasts = column(8);
    gtk_widget_set_halign(ui.toasts, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(ui.toasts, GTK_ALIGN_END);
    gtk_widget_set_margin_bottom(ui.toasts, 24);
    gtk_overlay_add_overlay(GTK_OVERLAY(ui.outer), ui.toasts);
    gtk_overlay_set_overlay_pass_through(GTK_OVERLAY(ui.outer), ui.toasts, TRUE);
    gtk_container_add(GTK_CONTAINER(ui.window), ui.outer);

    g_signal_connect(ui.window, "key-press-event", G_CALLBACK(+[](GtkWidget*, GdkEventKey* e, gpointer) -> gboolean {
        bool ctrl = e->state & GDK_CONTROL_MASK, sheet = ui.shade != nullptr;
        guint k = gdk_keyval_to_lower(e->keyval);
        GtkWidget* f = gtk_window_get_focus(GTK_WINDOW(ui.window));
        if (k == GDK_KEY_Escape) { if (sheet) closeSheet(); else if (ui.tray) send({{"do", "emptyTray"}}); else return FALSE; return TRUE; }
        if (!ctrl) return FALSE;
        if (k == GDK_KEY_q || k == GDK_KEY_w) { gtk_window_close(GTK_WINDOW(ui.window)); return TRUE; }
        if (sheet) return FALSE;
        if (k == GDK_KEY_o) { pick(e->state & GDK_SHIFT_MASK ? "folder" : "files", "", ""); return TRUE; }
        if (k == GDK_KEY_k) { send({{"do", "connect"}}); return TRUE; }
        if (k == GDK_KEY_t) { send({{"do", "text"}, {"text", ""}}); return TRUE; }
        if (k == GDK_KEY_comma) { send({{"do", "settings"}}); return TRUE; }
        if (k == GDK_KEY_v && !GTK_IS_EDITABLE(f) && !GTK_IS_TEXT_VIEW(f)) {
            GtkClipboard* c = gtk_clipboard_get(GDK_SELECTION_CLIPBOARD);
            if (gchar** u = gtk_clipboard_wait_for_uris(c)) { addUris(u, ""); g_strfreev(u); }
            else if (gchar* t = gtk_clipboard_wait_for_text(c)) { if (*t) send({{"do", "text"}, {"text", t}}); g_free(t); }
            return TRUE;
        }
        return FALSE;
    }), nullptr);
    g_signal_connect(ui.window, "delete-event", G_CALLBACK(+[](GtkWidget*, GdkEvent*, gpointer) -> gboolean {
        if (!num(ui.state, "busy") || drive) return FALSE;
        GtkWidget* d = gtk_message_dialog_new(GTK_WINDOW(ui.window), GTK_DIALOG_MODAL, GTK_MESSAGE_QUESTION, GTK_BUTTONS_NONE, "%s", L("Files are still travelling", "Ci sono file ancora in viaggio").c_str());
        gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(d), "%s", L("If you close Vault Drop now, the transfers stop.", "Se chiudi Vault Drop adesso, i trasferimenti si interrompono.").c_str());
        gtk_dialog_add_button(GTK_DIALOG(d), L("Close", "Chiudi").c_str(), GTK_RESPONSE_YES);
        gtk_dialog_add_button(GTK_DIALOG(d), L("Keep it open", "Lascia aperto").c_str(), GTK_RESPONSE_NO);
        gtk_dialog_set_default_response(GTK_DIALOG(d), GTK_RESPONSE_NO);
        int r = gtk_dialog_run(GTK_DIALOG(d));
        gtk_widget_destroy(d);
        return r != GTK_RESPONSE_YES;
    }), nullptr);
    on(ui.window, "notify::is-active", [] { bool a = gtk_window_is_active(GTK_WINDOW(ui.window)); if (a) gtk_window_set_urgency_hint(GTK_WINDOW(ui.window), FALSE); send({{"do", "visible"}, {"on", a}}); });
    on(gtk_settings_get_default(), "notify::gtk-theme-name", [] { ui.shapes.erase("look"); if (!ui.state.empty()) show(); });
    // back from a sleep, or on another network
    g_signal_connect(g_network_monitor_get_default(), "network-changed", G_CALLBACK(+[](GNetworkMonitor*, gboolean, gpointer) { send({{"do", "wake"}}); }), nullptr);
    if (GDBusConnection* bus = g_bus_get_sync(G_BUS_TYPE_SYSTEM, nullptr, nullptr))
        g_dbus_connection_signal_subscribe(bus, "org.freedesktop.login1", "org.freedesktop.login1.Manager", "PrepareForSleep", "/org/freedesktop/login1", nullptr, G_DBUS_SIGNAL_FLAGS_NONE,
            +[](GDBusConnection*, const gchar*, const gchar*, const gchar*, const gchar*, GVariant* v, gpointer) { gboolean going = FALSE; g_variant_get(v, "(b)", &going); if (!going) send({{"do", "wake"}}); }, nullptr, nullptr);
    gtk_widget_show_all(ui.window);
    for (auto& f : ui.waiting) addFiles(f);
    ui.waiting.clear();
    if (drive) {
        send({{"do", "resend"}});
        std::thread([] { string l; while (std::getline(std::cin, l)) later(l, driven); later("", +[](const string&) { g_application_quit(G_APPLICATION(app)); }); }).detach();
    }
}

int main(int argc, char** argv) {
    std::vector<char*> args;
    for (int i = 0; i < argc; i++) {
        if (!strcmp(argv[i], "--drive")) drive = true;
        else if (!strcmp(argv[i], "--version")) { std::cout << "Vault Drop " VERSION_NAME << std::endl; return 0; }
        else args.push_back(argv[i]);
    }
    g_set_application_name("Vault Drop");
    app = gtk_application_new("com.vaultsemplice.drop", GApplicationFlags(G_APPLICATION_HANDLES_OPEN | (drive ? G_APPLICATION_NON_UNIQUE : 0)));
    g_signal_connect(app, "activate", G_CALLBACK(activate), nullptr);
    g_signal_connect(app, "open", G_CALLBACK(+[](GtkApplication* a, GFile** f, gint n, const gchar*, gpointer) {
        std::vector<string> all;
        for (int i = 0; i < n; i++) { gchar* p = g_file_get_path(f[i]); if (p) all.push_back(p); g_free(p); }
        if (!core) ui.waiting.push_back(all);
        activate(a, nullptr);
        if (ui.waiting.empty() && core && !all.empty() && ui.window) { static bool first = true; if (!first) addFiles(all); first = false; }
    }), nullptr);
    int r = g_application_run(G_APPLICATION(app), int(args.size()), args.data());
    if (core) { VaultDrop* c = core; core = nullptr; vd_stop(c); }
    return r;
}
