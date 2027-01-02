// The sea of bubbles: one for every device. It is worked out here and written as a list of drawing orders,
// so that Windows, macOS, Linux and Android show exactly the same picture. Each system only carries out the orders.
#pragma once
#include <array>
#include "base.h"

namespace drop {

extern const std::array<const char*, 8> COLORS;
struct Rgb { float r, g, b; };
Rgb rgbOf(const string& hex);

/** Drawing orders, as numbers. The same list is explained in apps/README.md. */
class Ink {
public:
    enum Order { Begin = 1, Move, Line, Quad, Cubic, Close, Fill, Stroke, Radial, Clip, Restore, Text };
    std::vector<float> out;
    std::vector<string> texts;

    void begin() { add({Begin}); }
    void move(float x, float y) { add({Move, x, y}); }
    void line(float x, float y) { add({Line, x, y}); }
    void quad(float a, float b, float x, float y) { add({Quad, a, b, x, y}); }
    void cubic(float a, float b, float c, float d, float x, float y) { add({Cubic, a, b, c, d, x, y}); }
    void close() { add({Close}); }
    void arc(float x, float y, float r, float from, float to);
    void circle(float x, float y, float r);
    void fill(Rgb c, float a) { add({Fill, c.r, c.g, c.b, a * alpha}); }
    void stroke(Rgb c, float a, float width) { add({Stroke, width, c.r, c.g, c.b, a * alpha}); }
    struct Stop { float at; Rgb c; float a; };
    void radial(float x0, float y0, float r0, float x1, float y1, float r1, std::initializer_list<Stop> stops);
    void clip() { add({Clip}); }
    void restore() { add({Restore}); }
    void text(const string& s, float x, float y, float size, bool bold, float width, Rgb c, float a);
    void icon(const string& name, float x, float y, float size, Rgb c, float a);
    float alpha = 1;

private:
    void add(std::initializer_list<float> v) { out.insert(out.end(), v); }
};

class Sea {
public:
    Sea();
    struct Label { string name, kind, note, noteIcon; bool good = false; };

    // from the core
    void add(const string& id, int color, const Label& label);
    void me(int color, const Label& label);
    void remove(const string& id);
    void fade(const string& id, bool off);
    void flow(const string& id, bool live, bool out, double speed, bool paused, double level);
    void poke(const string& id, double k = 1);
    void celebrate(const string& id);
    void toss(const string& id);

    // from the interface
    void hold(bool on, float x, float y, int files);
    string target();
    string at(float x, float y);
    void hover(const string& id);
    void frame(float w, float h, float bottom, bool dark, bool calm, Ink& ink);

private:
    struct Bubble {
        Rgb color{};
        Label label;
        float x = 0, y = 0, vx = 0, vy = 0, r = 0, vr = 0, size = 0, gx = 0, gy = 0;
        float phase = 0, shake = 0, pull = 0, angle = 0, level = 0, to = 0, near = 0;
        bool off = false, placed = false;
        float edge(float a, float t) const;
    };
    using BubblePtr = std::shared_ptr<Bubble>;
    struct Bit { float x, y, vx, vy, r, life; Rgb color; BubblePtr into; };
    struct Ring { BubblePtr b; float k; };
    struct Drop { float k, r, v, s; };
    struct Flow { bool out = true, paused = false; float speed = 0, due = 0; std::vector<Drop> drops; };
    struct Held { float x, y, tx, ty, r; int n; };
    struct Air { float x, y, r, v, p; };

    float random();
    void slots();
    void path(Ink& c, const Bubble& b, float t, float grow = 0);
    void ring(BubblePtr b, float wait = 0);
    void burst(float x, float y, float r, Rgb color, int n, float force);
    void springs(float dt, float t);
    void waves(Ink& c, float t);
    void streams(Ink& c, float dt);
    void bubble(Ink& c, const Bubble& b, float t, bool mine, bool target);
    void bridge(Ink& c, const Bubble& b);
    void held(Ink& c);
    void bits(Ink& c, float dt);
    string nearest();

    std::mutex mutex;
    BubblePtr mine;
    std::vector<std::pair<string, BubblePtr>> list;
    BubblePtr find(const string& id);
    std::map<string, Flow> flows;
    std::vector<Bit> drops;
    std::vector<Ring> rings;
    std::vector<Air> air;
    std::unique_ptr<Held> drag;
    string over;
    float w = 0, h = 0, bottom = 0, time = 0;
    double last = 0;
    bool dark = false, calm = false, small = false;
    uint32_t seed;
};

}  // namespace drop
