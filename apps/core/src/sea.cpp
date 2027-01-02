#include <array>
#include "sea.h"

#include <algorithm>
#include <cmath>

namespace drop {

const std::array<const char*, 8> COLORS = {"#1f5eff", "#0a9c95", "#f0603f", "#e39a0b", "#2c9c4b", "#d9487f", "#5c6c8c", "#1496d4"};
constexpr float PI = 3.14159265f, TAU = PI * 2;
static const Rgb WHITE{1, 1, 1}, INK{8 / 255.f, 14 / 255.f, 26 / 255.f};

Rgb rgbOf(const string& h) { auto v = [&](size_t i) { return float(strtol(h.substr(i, 2).c_str(), nullptr, 16)) / 255.f; }; return {v(1), v(3), v(5)}; }
static size_t letterCount(const string& s) { return size_t(std::count_if(s.begin(), s.end(), [](char c) { return (uint8_t(c) & 0xc0) != 0x80; })); }
static Rgb mix(Rgb a, Rgb b, float k) { return {a.r + (b.r - a.r) * k, a.g + (b.g - a.g) * k, a.b + (b.b - a.b) * k}; }
static float ease(float a, float b, float k) { return a + (b - a) * k; }

// ----------------------------------------------------------------------------------- drawing orders

void Ink::arc(float x, float y, float r, float from, float to) {
    int n = std::max(1, int(std::ceil(std::fabs(to - from) / (PI / 2) - 1e-4f)));
    float step = (to - from) / float(n), k = 4.f / 3 * std::tan(step / 4);
    move(x + std::cos(from) * r, y + std::sin(from) * r);
    for (int i = 0; i < n; i++) {
        float a = from + step * float(i), b = a + step;
        cubic(x + (std::cos(a) - k * std::sin(a)) * r, y + (std::sin(a) + k * std::cos(a)) * r, x + (std::cos(b) + k * std::sin(b)) * r, y + (std::sin(b) - k * std::cos(b)) * r,
              x + std::cos(b) * r, y + std::sin(b) * r);
    }
}
void Ink::circle(float x, float y, float r) { begin(); arc(x, y, r, 0, TAU); close(); }

void Ink::radial(float x0, float y0, float r0, float x1, float y1, float r1, std::initializer_list<Stop> stops) {
    add({Radial, x0, y0, r0, x1, y1, r1, float(stops.size())});
    for (const Stop& s : stops) add({s.at, s.c.r, s.c.g, s.c.b, s.a * alpha});
}
void Ink::text(const string& s, float x, float y, float size, bool bold, float width, Rgb c, float a) {
    add({Text, float(texts.size()), x, y, size, bold ? 1.f : 0.f, width, c.r, c.g, c.b, a * alpha});
    texts.push_back(s);
}

struct Icon { float w, h; const char* d; };
static const std::map<string, Icon>& icons() {
    static const std::map<string, Icon> all = {
#include "icons.inc"
    };
    return all;
}

/** Reads the path of an icon (the letters M L H V C S Z, large and small) and writes it at its place. */
void Ink::icon(const string& name, float cx, float cy, float size, Rgb c, float a) {
    auto it = icons().find(name);
    if (it == icons().end()) return;
    const Icon& ic = it->second;
    float k = size / ic.h, ox = cx - ic.w * k / 2, oy = cy - size / 2;
    const char* p = ic.d;
    char op = 0;
    float x = 0, y = 0, sx = 0, sy = 0, px = 0, py = 0;
    bool smooth = false;
    auto number = [&] { while (*p == ' ' || *p == ',') p++; char* e; float v = strtof(p, &e); p = e; return v; };
    auto X = [&](float v) { return ox + v * k; };
    auto Y = [&](float v) { return oy + v * k; };
    begin();
    for (;;) {
        while (*p == ' ' || *p == ',') p++;
        if (!*p) break;
        if (isalpha(uint8_t(*p))) op = *p++;
        else if (op == 'M') op = 'L';
        else if (op == 'm') op = 'l';
        bool rel = op >= 'a';
        float bx = rel ? x : 0, by = rel ? y : 0;
        switch (op & ~32) {
            case 'M': x = bx + number(); y = by + number(); sx = x; sy = y; move(X(x), Y(y)); smooth = false; break;
            case 'L': x = bx + number(); y = by + number(); line(X(x), Y(y)); smooth = false; break;
            case 'H': x = bx + number(); line(X(x), Y(y)); smooth = false; break;
            case 'V': y = by + number(); line(X(x), Y(y)); smooth = false; break;
            case 'C': case 'S': {
                float ax, ay;
                if ((op & ~32) == 'C') { ax = bx + number(); ay = by + number(); } else { ax = smooth ? 2 * x - px : x; ay = smooth ? 2 * y - py : y; }
                px = bx + number(); py = by + number();
                x = bx + number(); y = by + number();
                cubic(X(ax), Y(ay), X(px), Y(py), X(x), Y(y));
                smooth = true;
                break;
            }
            case 'A': {  // only parts of circles: that is all there is in these icons
                float R = number();
                number(); number();
                auto flag = [&] { while (*p == ' ' || *p == ',') p++; return *p++ == '1'; };
                bool large = flag(), sweep = flag();
                float ex = bx + number(), ey = by + number(), dx = (ex - x) / 2, dy = (ey - y) / 2, half = std::hypot(dx, dy);
                if (half < 1e-4f) break;
                R = std::max(R, half);
                float away = std::sqrt(std::max(0.f, R * R - half * half)) / half * (large == sweep ? -1.f : 1.f);
                float mx = x + dx - dy * away, my = y + dy + dx * away, from = std::atan2(y - my, x - mx), to = std::atan2(ey - my, ex - mx);
                if (sweep && to < from) to += TAU;
                if (!sweep && to > from) to -= TAU;
                int n = std::max(1, int(std::ceil(std::fabs(to - from) / (PI / 2) - 1e-3f)));
                float step = (to - from) / float(n), q = 4.f / 3 * std::tan(step / 4);
                for (int i = 0; i < n; i++) {
                    float a = from + step * float(i), b = a + step;
                    cubic(X(mx + (std::cos(a) - q * std::sin(a)) * R), Y(my + (std::sin(a) + q * std::cos(a)) * R), X(mx + (std::cos(b) + q * std::sin(b)) * R),
                          Y(my + (std::sin(b) - q * std::cos(b)) * R), X(mx + std::cos(b) * R), Y(my + std::sin(b) * R));
                }
                x = ex;
                y = ey;
                smooth = false;
                break;
            }
            case 'Z': close(); x = sx; y = sy; smooth = false; break;
            default: return;
        }
    }
    fill(c, a);
}

// -------------------------------------------------------------------------------------- the bubbles

/** Outline at an angle: a circle with slow waves, more when something has touched it. */
float Sea::Bubble::edge(float a, float t) const {
    float d = std::cos(a - angle), up = std::max(0.f, d);
    return r * (1 + .012f * std::sin(2 * a + t * 1.1f + phase) + .009f * std::sin(3 * a - t * .8f + phase * 2) + shake * .075f * std::sin(2 * a + t * 13 + phase) +
                shake * .045f * std::sin(3 * a - t * 17) + pull * .2f * up * up * up - pull * .05f * (1 - std::fabs(d)));
}

Sea::Sea() : mine(std::make_shared<Bubble>()), seed(uint32_t(wallMs()) | 1) {
    mine->color = rgbOf(COLORS[0]);
    for (int i = 0; i < 26; i++) air.push_back({random(), random(), 1.5f + random() * 6, .02f + random() * .05f, random() * TAU});
}

float Sea::random() { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return float(seed % 100000) / 100000.f; }  // only for the picture

Sea::BubblePtr Sea::find(const string& id) {
    if (id.empty()) return mine;
    for (auto& e : list) if (e.first == id) return e.second;
    return nullptr;
}

/** Where each bubble would like to stay: on one or two arcs above ours. */
void Sea::slots() {
    if (w <= 0) return;
    small = w < 620;
    size_t n = list.size();
    mine->gx = w / 2;
    mine->gy = h - bottom - (small ? 92 : 118);
    mine->size = small ? 42 : 56;
    if (!mine->placed) { mine->x = mine->gx; mine->y = h; mine->placed = true; }
    float top = small ? 122 : 104, free = mine->gy - mine->size - top;
    if (free < 140 && w > (n ? 350 : 640)) {  // a low window, such as a phone held sideways: everybody on one line
        float high = h - bottom - top - 46, x0 = std::max(70.f, w * .15f), from = x0 + std::max(90.f, w * .16f), step = (w - 50 - from) / float(std::max<size_t>(n, 1));
        mine->gx = x0;
        mine->size = std::max(24.f, std::min(mine->size, high / 2));
        mine->gy = top + std::max(high / 2, mine->size);
        size_t i = 0;
        for (auto& e : list) {
            e.second->gx = from + step * (float(i++) + .5f);
            e.second->gy = mine->gy;
            e.second->size = std::max(20.f, std::min({54.f, high / 2, step / 2 - 8}));
        }
        return;
    }
    if (!n) return;
    size_t per = small ? 3 : size_t(std::max(4, std::min(7, int(w / 190)))), rows = (n + per - 1) / per, k = 0;
    float room = std::max(60.f, free);
    float R = std::max(30.f, std::min({small ? 56.f : 92.f, w / (float(std::min(n, per)) * 2.9f), room / (float(rows) * 2.5f)}));
    for (auto& e : list) {
        size_t row = k / per, inRow = std::min(per, n - row * per), i = k % per;
        float u = inRow == 1 ? 0 : float(i) / float(inRow - 1) * 2 - 1, spread = std::min(w / 2 - R - 18, R * 1.75f * float(inRow - 1));
        e.second->gx = w / 2 + u * spread;
        e.second->gy = top + R * .35f + float(row) * (room / float(rows)) + (rows == 1 ? room * .2f : 0) + u * u * room * (rows == 1 ? .3f : .12f);
        e.second->size = R;
        k++;
    }
}

void Sea::add(const string& id, int color, const Label& label) {
    std::lock_guard<std::mutex> l(mutex);
    BubblePtr b = find(id);
    if (!b) {
        b = std::make_shared<Bubble>();
        b->phase = random() * TAU;
        list.emplace_back(id, b);
        slots();
        b->x = mine->x + (random() - .5f) * 20;
        b->y = mine->y - mine->r * .6f;
        b->shake = 1.3f;
        mine->shake = .9f;
        ring(mine);
    }
    b->color = rgbOf(COLORS[size_t(color) % 8]);
    b->label = label;
}
void Sea::me(int color, const Label& label) { std::lock_guard<std::mutex> l(mutex); mine->color = rgbOf(COLORS[size_t(color) % 8]); mine->label = label; }

void Sea::remove(const string& id) {
    std::lock_guard<std::mutex> l(mutex);
    BubblePtr b = id.empty() ? nullptr : find(id);
    if (!b) return;
    list.erase(std::remove_if(list.begin(), list.end(), [&](auto& e) { return e.first == id; }), list.end());
    flows.erase(id);
    burst(b->x, b->y, b->r, b->color, 26, 1);
    slots();
}
void Sea::fade(const string& id, bool off) { std::lock_guard<std::mutex> l(mutex); if (auto b = find(id)) b->off = off; }
void Sea::flow(const string& id, bool live, bool out, double speed, bool paused, double level) {
    std::lock_guard<std::mutex> l(mutex);
    BubblePtr b = find(id);
    if (!b) return;
    b->to = float(level);
    if (!live) { flows.erase(id); return; }
    Flow& f = flows[id];
    f.out = out;
    f.speed = float(speed);
    f.paused = paused;
}
void Sea::poke(const string& id, double k) { std::lock_guard<std::mutex> l(mutex); if (auto b = find(id)) { b->shake = std::min(1.4f, b->shake + float(k)); ring(b); } }
void Sea::celebrate(const string& id) {
    std::lock_guard<std::mutex> l(mutex);
    BubblePtr b = find(id);
    if (!b) return;
    b->shake = 1.2f;
    burst(b->x, b->y, b->r, b->color, 34, 1.3f);
    ring(b);
    ring(b, 12);
}
/** Throws a drop from our bubble into another one. */
void Sea::toss(const string& id) {
    std::lock_guard<std::mutex> l(mutex);
    BubblePtr b = find(id);
    if (!b) return;
    if (calm) { ring(b); return; }
    drops.push_back({mine->x, mine->y, (b->x - mine->x) * .02f, -7, 17, 9, mine->color, b});
}
void Sea::ring(BubblePtr b, float wait) { rings.push_back({std::move(b), -wait / 60}); }
void Sea::burst(float x, float y, float r, Rgb color, int n, float force) {
    if (calm) return;
    for (int i = 0; i < n; i++) {
        float a = random() * TAU, v = (1.5f + random() * 5) * force;
        drops.push_back({x + std::cos(a) * r, y + std::sin(a) * r, std::cos(a) * v, std::sin(a) * v - 1, 1.5f + random() * 5, 1, color, nullptr});
    }
}

/** Files held over the sea: where the pointer is, and how many they are. */
void Sea::hold(bool on, float x, float y, int files) {
    std::lock_guard<std::mutex> l(mutex);
    if (!on) { drag.reset(); for (auto& e : list) e.second->near = 0; return; }
    if (!drag) drag.reset(new Held{x, y, x, y, 0, files});
    drag->tx = x;
    drag->ty = y;
    drag->n = files;
}
string Sea::nearest() {
    if (!drag) return "";
    string best;
    float far = 46;
    for (auto& e : list) {
        if (e.second->off) continue;
        float k = std::hypot(e.second->x - drag->tx, e.second->y - drag->ty) - e.second->size;
        if (k < far) { far = k; best = e.first; }
    }
    return best;
}
string Sea::target() { std::lock_guard<std::mutex> l(mutex); return nearest(); }

/** What is under the pointer: the number of a device, "me", or nothing. The name below counts too. */
string Sea::at(float x, float y) {
    std::lock_guard<std::mutex> l(mutex);
    auto inside = [&](const Bubble& b) { return std::hypot(b.x - x, b.y - y) < b.r + 6 || (std::fabs(b.x - x) < 70 && y > b.y + b.r && y < b.y + b.r + 44); };
    for (auto& e : list) if (inside(*e.second)) return e.first;
    return inside(*mine) ? "me" : "";
}
void Sea::hover(const string& id) { std::lock_guard<std::mutex> l(mutex); over = id; }

// --------------------------------------------------------------------------------------- one picture

void Sea::frame(float W, float H, float below, bool isDark, bool isCalm, Ink& c) {
    std::lock_guard<std::mutex> l(mutex);
    dark = isDark;
    calm = isCalm;
    if (W != w || H != h || below != bottom) { w = W; h = H; bottom = below; slots(); }
    double now = nowMs();
    float dt = last ? std::min(2.2f, float((now - last) / 16.67)) : 1;
    last = now;
    time += dt / 60;
    float t = calm ? 0 : time;
    springs(dt, t);
    waves(c, t);
    streams(c, dt);
    for (Ring& r : rings) {
        r.k += dt / 50;
        if (r.k <= 0 || r.k >= 1) continue;
        c.circle(r.b->x, r.b->y, r.b->r + 6 + r.k * 46);
        c.stroke(r.b->color, (1 - r.k) * .5f, 2.5f * (1 - r.k));
    }
    rings.erase(std::remove_if(rings.begin(), rings.end(), [](const Ring& r) { return r.k >= 1; }), rings.end());
    if (drag) {
        float k = calm ? 1 : std::min(1.f, .35f * dt);
        drag->x = ease(drag->x, drag->tx, k);
        drag->y = ease(drag->y, drag->ty, k);
        drag->r = ease(drag->r, 27, std::min(1.f, .18f * dt));
        for (auto& e : list) if (e.second->near > .12f) bridge(c, *e.second);
    }
    string chosen = nearest();
    for (auto& e : list) bubble(c, *e.second, t, false, e.first == chosen || e.first == over);
    bubble(c, *mine, t, true, over == "me");
    bits(c, dt);
    if (drag) held(c);
}

/** Springs: towards their place, away from each other, a little towards the file. */
void Sea::springs(float dt, float t) {
    std::vector<BubblePtr> all = {mine};
    for (auto& e : list) all.push_back(e.second);
    for (auto& p : all) {
        Bubble& b = *p;
        float sway = calm ? 0 : p == mine ? 2 : 7, ax = (b.gx + std::sin(t * .55f + b.phase) * sway - b.x) * .016f, ay = (b.gy + std::cos(t * .7f + b.phase * 1.7f) * sway - b.y) * .016f;
        for (auto& o : all) {
            if (o == p) continue;
            float dx = b.x - o->x, dy = b.y - o->y, d = std::max(1.f, std::hypot(dx, dy)), min = b.r + o->r + 14;
            if (d < min) { float f = (min - d) * .02f; ax += dx / d * f; ay += dy / d * f; }
        }
        float pull = 0;
        if (drag && p != mine && !b.off) {
            float dx = drag->x - b.x, dy = drag->y - b.y, d = std::max(1.f, std::hypot(dx, dy));
            b.angle = std::atan2(dy, dx);
            pull = std::max(0.f, 1 - std::max(0.f, d - b.r * .6f) / (b.size * 1.7f));
            ax += dx / d * pull * .5f;
            ay += dy / d * pull * .5f;
        }
        b.near = pull;
        b.pull = ease(b.pull, pull, std::min(1.f, .16f * dt));
        float drag_ = std::pow(.86f, dt), big = b.size * (1 + b.pull * .16f);
        b.vx = (b.vx + ax * dt) * drag_;
        b.vy = (b.vy + ay * dt) * drag_;
        b.x += b.vx * dt;
        b.y += b.vy * dt;
        b.vr = (b.vr + (big - b.r) * .05f * dt) * std::pow(.8f, dt);
        b.r = std::max(0.f, b.r + b.vr * dt);
        b.shake *= std::pow(.955f, dt);
        if (calm) { b.shake = 0; b.r = big; b.x = b.gx; b.y = b.gy; }
        b.level = ease(b.level, b.to, std::min(1.f, .08f * dt));
    }
}

/** Circles that spread from our bubble, and small bubbles rising. */
void Sea::waves(Ink& c, float t) {
    const Bubble& m = *mine;
    float far = std::hypot(w / 2, m.y) + 40;
    for (int i = 0; i < 6; i++) {
        float k = std::fmod(t * .045f + float(i) / 6, 1.f), r = m.r + k * (far - m.r);
        c.begin();
        for (int j = 0; j <= 72; j++) {
            float a = PI + float(j) / 72 * PI, q = r + std::sin(a * 9 + t * 1.3f + float(i) * 2) * 3 * k, x = m.x + std::cos(a) * q, y = m.y + std::sin(a) * q;
            j ? c.line(x, y) : c.move(x, y);
        }
        c.stroke(dark ? mix(m.color, WHITE, .35f) : m.color, std::sin(k * PI) * (dark ? .2f : .17f), 1.25f);
    }
    if (calm) return;
    for (const Air& a : air) {
        float y = 1 - std::fmod(a.y + t * a.v, 1.1f), x = a.x * w + std::sin(t * .8f + a.p) * 14;
        if (y < 0) continue;
        c.circle(x, y * h, a.r);
        c.stroke(dark ? mix(m.color, WHITE, .5f) : m.color, .2f * std::min(1.f, y * 3), 1);
    }
}

/** Drops that run along a curve while a file is travelling: more speed, more drops. */
void Sea::streams(Ink& c, float dt) {
    for (auto& e : flows) {
        BubblePtr b = find(e.first);
        if (!b) continue;
        Flow& f = e.second;
        Bubble &p = f.out ? *mine : *b, &q = f.out ? *b : *mine;
        float bend = (b->x - mine->x) * .25f;
        if (std::fabs(bend) < 1) bend = 26;
        float cx = (p.x + q.x) / 2 + (b->x < mine->x ? -std::fabs(bend) : std::fabs(bend)) * .5f, cy = (p.y + q.y) / 2;
        c.begin();
        c.move(p.x, p.y);
        c.quad(cx, cy, q.x, q.y);
        c.stroke(p.color, dark ? .28f : .2f, 10);
        if (calm) continue;
        f.due += dt * (f.paused ? 0 : .05f + std::min(.3f, std::log10(1 + f.speed / 3e5f) * .13f));
        while (f.due > 1) { f.due--; f.drops.push_back({0, 3 + random() * 6, .008f + random() * .005f, (random() - .5f) * 15}); }
        for (Drop& d : f.drops) {
            if (!f.paused) d.k += d.v * dt;
            float k = d.k, u = 1 - k, s = std::sin(k * PI) * d.s, x = u * u * p.x + 2 * u * k * cx + k * k * q.x + s, y = u * u * p.y + 2 * u * k * cy + k * k * q.y + s * .4f;
            c.circle(x, y, d.r);
            c.fill(mix(p.color, WHITE, dark ? .25f : .1f), .9f);
            c.circle(x - d.r * .3f, y - d.r * .35f, d.r * .3f);
            c.fill(WHITE, .75f);
            if (k >= 1) q.shake = std::min(.5f, q.shake + .1f);
        }
        f.drops.erase(std::remove_if(f.drops.begin(), f.drops.end(), [](const Drop& d) { return d.k >= 1; }), f.drops.end());
    }
}

void Sea::path(Ink& c, const Bubble& b, float t, float grow) {
    c.begin();
    for (int i = 0; i < 56; i++) {
        float a = float(i) / 56 * TAU, r = b.edge(a, t) + grow, x = b.x + std::cos(a) * r, y = b.y + std::sin(a) * r;
        i ? c.line(x, y) : c.move(x, y);
    }
    c.close();
}

void Sea::bubble(Ink& c, const Bubble& b, float t, bool me, bool target) {
    if (b.r < 1) return;
    Rgb k = b.color;
    float r = b.r;
    c.alpha = b.off ? .45f : 1;
    path(c, b, t);
    if (me) c.radial(b.x - r * .25f, b.y - r * .35f, r * .1f, b.x, b.y, r * 1.15f, {{0, mix(k, WHITE, .28f), 1}, {1, mix(k, INK, .12f), 1}});
    else if (dark) c.radial(b.x - r * .25f, b.y - r * .35f, r * .1f, b.x, b.y, r * 1.15f, {{0, mix(k, INK, .55f), .75f}, {.72f, mix(k, INK, .4f), .7f}, {1, mix(k, WHITE, .1f), .85f}});
    else c.radial(b.x - r * .25f, b.y - r * .35f, r * .1f, b.x, b.y, r * 1.15f, {{0, mix(k, WHITE, .93f), .92f}, {.72f, mix(k, WHITE, .82f), .86f}, {1, mix(k, WHITE, .3f), .85f}});
    path(c, b, t);
    c.clip();
    if (b.level > .004f) {  // the liquid rises with the transfer
        float y = b.y + r * 1.08f - b.level * r * 2.16f;
        for (int n = 0; n < 2; n++) {
            float speed = n ? -1.4f : 1, height = (n ? 3.5f : 4.5f) * (b.level > .985f ? .2f : 1);
            c.begin();
            c.move(b.x - r * 1.3f, b.y + r * 1.3f);
            for (int i = 0; i <= 24; i++) c.line(b.x - r * 1.3f + float(i) / 24 * r * 2.6f, y + std::sin(float(i) * .5f + t * 3.1f * speed + b.phase) * height);
            c.line(b.x + r * 1.3f, b.y + r * 1.3f);
            c.close();
            c.fill(mix(k, WHITE, me ? .5f : .12f), n ? .85f : .45f);
        }
    }
    // the film of soap: a soft light on the lower edge, and a thin band of a near colour that turns slowly
    path(c, b, t);
    c.radial(b.x - r * .18f, b.y - r * .22f, r * .72f, b.x - r * .05f, b.y - r * .05f, r * 1.08f, {{0, WHITE, 0}, {.75f, WHITE, me ? .1f : dark ? .05f : .3f}, {1, WHITE, me ? .32f : dark ? .16f : .75f}});
    float turn = t * .25f + b.phase;
    Rgb near{k.b, k.r, k.g};
    const float bands[3][3] = {{0, .09f, .3f}, {.35f, .05f, .22f}, {2.9f, .07f, .2f}};
    for (auto& s : bands) {
        c.begin();
        c.arc(b.x, b.y, r * .9f, turn + s[0], turn + s[0] + .8f);
        c.stroke(mix(near, WHITE, .35f), s[2] * (me ? .7f : 1), r * s[1]);
    }
    c.restore();
    if (!me) { path(c, b, t, -1); c.stroke(dark ? mix(k, WHITE, .3f) : k, .8f, target ? 3.5f : 2); }
    float shine = me ? .55f : dark ? .4f : .95f;
    c.begin(); c.arc(b.x, b.y, r * .8f, PI * 1.1f, PI * 1.42f); c.stroke(WHITE, shine, r * .075f);
    c.begin(); c.arc(b.x, b.y, r * .8f, PI * 1.5f, PI * 1.53f); c.stroke(WHITE, shine, r * .075f);

    string icon = b.label.kind == "phone" ? "mobile-screen" : b.label.kind == "tablet" ? "tablet-screen-button" : "laptop";
    c.icon(icon, b.x, b.y, r * .58f, me || dark ? WHITE : k, 1);
    c.alpha = b.off ? .6f : 1;
    Rgb words = dark ? rgbOf("#eef2fa") : rgbOf("#0b1220"), soft = dark ? rgbOf("#98a3b8") : rgbOf("#5a6478"), good = dark ? rgbOf("#5fd39a") : rgbOf("#0e7a4b"), accent = dark ? rgbOf("#6f98ff") : rgbOf("#1f5eff");
    float size = small ? 14 : 15, width = small ? 112 : 190, y = b.y + r + 20;
    c.text(b.label.name, b.x, y, size, true, width, target ? accent : words, 1);
    if (!b.label.note.empty()) {
        Rgb tone = b.label.good ? good : soft;
        float shift = b.label.noteIcon.empty() ? 0 : 8;
        c.text(b.label.note, b.x + (me ? -shift : shift), y + 19, 13, false, width, tone, 1);
        if (shift > 0) { float half = float(letterCount(b.label.note)) * 3.3f + 8; c.icon(b.label.noteIcon, me ? b.x + half - 2 : b.x - half + 2, y + 19, 11, tone, 1); }
    }
    c.alpha = 1;
}

/** The skin that joins the drop and the bubble when they are about to touch. */
void Sea::bridge(Ink& c, const Bubble& b) {
    const Held& d = *drag;
    float dx = b.x - d.x, dy = b.y - d.y, far = std::hypot(dx, dy);
    if (far < 2 || far > b.r + d.r + 62) return;
    float a = std::atan2(dy, dx), thin = std::max(.12f, 1 - std::max(0.f, far - b.r) / (d.r + 62)), wide = .25f + .35f * thin, n = d.r * .62f * thin;
    auto on = [&](float x, float y, float r, float o) { return std::make_pair(x + std::cos(a + o) * r, y + std::sin(a + o) * r); };
    auto p1 = on(d.x, d.y, d.r * .96f, 1.25f), p2 = on(d.x, d.y, d.r * .96f, -1.25f), p3 = on(b.x, b.y, b.r * .985f, PI - wide), p4 = on(b.x, b.y, b.r * .985f, PI + wide);
    float mx = (d.x + b.x - std::cos(a) * b.r) / 2, my = (d.y + b.y - std::sin(a) * b.r) / 2, nx = -std::sin(a) * n, ny = std::cos(a) * n;
    c.begin();
    c.move(p1.first, p1.second);
    c.quad(mx + nx, my + ny, p3.first, p3.second);
    c.line(p4.first, p4.second);
    c.quad(mx - nx, my - ny, p2.first, p2.second);
    c.close();
    c.fill(mix(mine->color, b.color, .4f), .8f);
}

void Sea::held(Ink& c) {
    const Held& d = *drag;
    Rgb k = mine->color;
    c.circle(d.x, d.y, d.r);
    c.radial(d.x - d.r * .3f, d.y - d.r * .4f, 2, d.x, d.y, std::max(3.f, d.r), {{0, mix(k, WHITE, .3f), 1}, {1, k, 1}});
    if (d.r < 14) return;
    c.icon("file", d.x, d.y, 22, WHITE, 1);
    if (d.n < 2) return;
    c.circle(d.x + d.r * .75f, d.y - d.r * .75f, 11);
    c.fill(WHITE, 1);
    c.stroke(k, 1, 2);
    c.text(d.n > 99 ? "99+" : std::to_string(d.n), d.x + d.r * .75f, d.y - d.r * .75f, 11, true, 30, k, 1);
}

void Sea::bits(Ink& c, float dt) {
    std::vector<Bit> now;
    now.swap(drops);  // a drop that lands makes new ones
    for (Bit& p : now) {
        if (p.into) {
            Bubble& b = *p.into;
            float dx = b.x - p.x, dy = b.y - p.y, d = std::hypot(dx, dy), keep = std::pow(.96f, dt);
            p.vx = (p.vx + dx * .006f * dt) * keep;
            p.vy = (p.vy + dy * .006f * dt) * keep;
            p.life -= .03f * dt;
            if (d < b.r * .8f || p.life < 6.5f) { p.life = 0; b.shake = 1.2f; b.vx += p.vx * .25f; b.vy += p.vy * .25f; burst(p.x, p.y, 6, p.color, 12, .7f); ring(p.into); }
        } else {
            p.vy += .09f * dt;
            p.vx *= std::pow(.985f, dt);
            p.life -= .022f * dt;
        }
        p.x += p.vx * dt;
        p.y += p.vy * dt;
        if (p.life <= 0) continue;
        // a drop that runs is longer: an ellipse turned the way it goes
        float s = std::min(.5f, std::hypot(p.vx, p.vy) * .03f), a = std::atan2(p.vy, p.vx), rx = p.r * (1 + s), ry = p.r * (1 - s * .6f), ca = std::cos(a), sa = std::sin(a), q = .5523f;
        auto P = [&](float x, float y) { return std::make_pair(p.x + x * rx * ca - y * ry * sa, p.y + x * rx * sa + y * ry * ca); };
        auto curve = [&](float x1, float y1, float x2, float y2, float x3, float y3) { auto u = P(x1, y1), v = P(x2, y2), z = P(x3, y3); c.cubic(u.first, u.second, v.first, v.second, z.first, z.second); };
        c.begin();
        auto o = P(1, 0);
        c.move(o.first, o.second);
        curve(1, q, q, 1, 0, 1);
        curve(-q, 1, -1, q, -1, 0);
        curve(-1, -q, -q, -1, 0, -1);
        curve(q, -1, 1, -q, 1, 0);
        c.close();
        c.fill(p.color, std::min(.85f, p.life));
        drops.push_back(p);
    }
}

}  // namespace drop
