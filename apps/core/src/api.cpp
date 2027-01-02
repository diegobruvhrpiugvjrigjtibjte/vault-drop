#include "api.h"

#include <csignal>
#include <cstdlib>

#include "app.h"

using namespace drop;

struct VaultDrop {
    std::unique_ptr<App> app;
    Ink ink;
    string at, hold;
};

extern "C" {

VaultDrop* vd_start(const char* setup, vd_event event, void* context, vd_normalize nfc) {
#ifndef _WIN32
    signal(SIGPIPE, SIG_IGN);  // writing on a line that has just dropped is an error to handle, not a reason to close the app
#endif
    try {
        Json j = Json::parse(setup);
        Setup s;
        s.data = slashes(j.at("data").get<string>());
        s.cache = slashes(j.at("cache").get<string>());
        s.downloads = slashes(j.at("downloads").get<string>());
        s.kind = j.value("kind", s.kind);
        s.server = j.value("server", s.server);
        s.origin = j.value("origin", s.origin);
        s.canChooseFolder = j.value("canChooseFolder", true);
        if (nfc) normalize = [nfc](const string& text) { char* n = nfc(text.c_str()); string out = n ? n : text; free(n); return out; };
        std::unique_ptr<VaultDrop> d(new VaultDrop);
        d->app.reset(new App(s, [event, context](const string& e) { event(e.c_str(), context); }));
        return d.release();
    } catch (const std::exception&) { return nullptr; }
}
void vd_stop(VaultDrop* d) { delete d; }
void vd_send(VaultDrop* d, const char* command) { if (d && command) d->app->command(command); }

const float* vd_frame(VaultDrop* d, float w, float h, float bottom, int dark, int calm, size_t* count) {
    d->ink.out.clear();
    d->ink.texts.clear();
    d->ink.alpha = 1;
    d->app->sea.frame(w, h, bottom, dark != 0, calm != 0, d->ink);
    *count = d->ink.out.size();
    return d->ink.out.data();
}
const char* vd_frame_text(VaultDrop* d, int i) { return i >= 0 && size_t(i) < d->ink.texts.size() ? d->ink.texts[size_t(i)].c_str() : ""; }
const char* vd_at(VaultDrop* d, float x, float y) { d->at = d->app->sea.at(x, y); return d->at.c_str(); }
void vd_hover(VaultDrop* d, const char* id) { d->app->sea.hover(id); }
const char* vd_hold(VaultDrop* d, int on, float x, float y, int files) { d->hold = on ? "" : d->app->sea.target(); d->app->sea.hold(on != 0, x, y, files); if (on) d->hold = d->app->sea.target(); return d->hold.c_str(); }

const float* vd_icon(const char* name, float size, float r, float g, float b, size_t* count) {
    static thread_local Ink ink;
    ink.out.clear();
    ink.icon(name, size / 2, size / 2, size, {r, g, b}, 1);
    *count = ink.out.size();
    return ink.out.data();
}
const uint8_t* vd_sound(const char* kind, size_t* count) {
    static thread_local Bytes wave;
    wave = soundWave(kind);
    *count = wave.size();
    return wave.data();
}
}
