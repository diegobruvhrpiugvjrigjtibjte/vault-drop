#include "base.h"

#include <algorithm>
#include <cctype>

namespace drop {

string hex(const uint8_t* data, size_t n) {
    static const char* digits = "0123456789abcdef";
    string out(n * 2, '0');
    for (size_t i = 0; i < n; i++) {
        out[i * 2] = digits[data[i] >> 4];
        out[i * 2 + 1] = digits[data[i] & 15];
    }
    return out;
}

static const char* B64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

string b64(const uint8_t* data, size_t n) {
    string out;
    out.reserve((n + 2) / 3 * 4);
    for (size_t i = 0; i < n; i += 3) {
        uint32_t v = data[i] << 16 | (i + 1 < n ? data[i + 1] << 8 : 0) | (i + 2 < n ? data[i + 2] : 0);
        out += B64[v >> 18];
        out += B64[v >> 12 & 63];
        out += i + 1 < n ? B64[v >> 6 & 63] : '=';
        out += i + 2 < n ? B64[v & 63] : '=';
    }
    return out;
}

/** Only the standard form is accepted, without spaces and with its final signs. */
Bytes unb64(const string& text, size_t max) {
    if (text.size() % 4 || text.size() / 4 * 3 > max + 2) throw Error("format");
    Bytes out;
    out.reserve(text.size() / 4 * 3);
    auto value = [](char c) -> int {
        if (c >= 'A' && c <= 'Z') return c - 'A';
        if (c >= 'a' && c <= 'z') return c - 'a' + 26;
        if (c >= '0' && c <= '9') return c - '0' + 52;
        return c == '+' ? 62 : c == '/' ? 63 : -1;
    };
    for (size_t i = 0; i < text.size(); i += 4) {
        bool last = i + 4 == text.size();
        int pad = last && text[i + 3] == '=' ? (text[i + 2] == '=' ? 2 : 1) : 0;
        int a = value(text[i]), b = value(text[i + 1]), c = pad > 1 ? 0 : value(text[i + 2]), d = pad ? 0 : value(text[i + 3]);
        if (a < 0 || b < 0 || c < 0 || d < 0) throw Error("format");
        if ((pad == 2 && (b & 15)) || (pad == 1 && (c & 3))) throw Error("format");
        uint32_t v = a << 18 | b << 12 | c << 6 | d;
        out.push_back(v >> 16);
        if (pad < 2) out.push_back(v >> 8);
        if (pad < 1) out.push_back(v);
    }
    if (out.size() > max) throw Error("format");
    return out;
}

string url64(const Bytes& b) {
    string s = b64(b);
    std::replace(s.begin(), s.end(), '+', '-');
    std::replace(s.begin(), s.end(), '/', '_');
    while (!s.empty() && s.back() == '=') s.pop_back();
    return s;
}

Bytes fromUrl64(string s) {
    std::replace(s.begin(), s.end(), '-', '+');
    std::replace(s.begin(), s.end(), '_', '/');
    while (s.size() % 4) s += '=';
    return unb64(s, 64);
}

string lower(string s) { for (char& c : s) if (c >= 'A' && c <= 'Z') c += 32; return s; }
string upper(string s) { for (char& c : s) if (c >= 'a' && c <= 'z') c -= 32; return s; }

string trim(const string& s) {
    size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == string::npos ? "" : s.substr(a, b - a + 1);
}

bool startsWith(const string& s, const string& with) { return s.compare(0, with.size(), with) == 0; }
bool endsWith(const string& s, const string& with) { return s.size() >= with.size() && s.compare(s.size() - with.size(), with.size(), with) == 0; }

string replaceAll(string s, const string& what, const string& with) {
    for (size_t at = 0; (at = s.find(what, at)) != string::npos; at += with.size()) s.replace(at, what.size(), with);
    return s;
}

std::vector<string> split(const string& s, char by) {
    std::vector<string> out;
    size_t from = 0;
    for (size_t at; (at = s.find(by, from)) != string::npos; from = at + 1) out.push_back(s.substr(from, at - from));
    out.push_back(s.substr(from));
    return out;
}

bool allHex(const string& s, size_t length) {
    return s.size() == length && std::all_of(s.begin(), s.end(), [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); });
}

string cut(const string& s, size_t max) {
    if (s.size() <= max) return s;
    while (max > 0 && (uint8_t(s[max]) & 0xc0) == 0x80) max--;
    return s.substr(0, max);
}

string dump(const Json& j) { return j.dump(-1, ' ', false, Json::error_handler_t::replace); }

double nowMs() {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
int64_t wallMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
}

tm utcNow() {
    time_t now = time(nullptr);
    tm d{};
#ifdef _WIN32
    gmtime_s(&d, &now);
#else
    gmtime_r(&now, &d);
#endif
    return d;
}

// ---------------------------------------------------------------------------------------------- loop

Loop::Loop() : thread([this] { run(); }) {}
Loop::~Loop() { stop(); }

void Loop::stop() {
    { std::lock_guard<std::mutex> l(mutex); closing = true; }
    wake.notify_all();
    if (thread.joinable() && !here()) thread.join();
}

void Loop::post(Job job) {
    { std::lock_guard<std::mutex> l(mutex); if (closing) return; jobs.push_back(std::move(job)); }
    wake.notify_one();
}

uint64_t Loop::later(double ms, Job job) {
    std::lock_guard<std::mutex> l(mutex);
    uint64_t id = next++;
    timers.push_back({nowMs() + ms, id, std::move(job)});
    wake.notify_one();
    return id;
}

void Loop::cancel(uint64_t& id) {
    std::lock_guard<std::mutex> l(mutex);
    if (id) timers.erase(std::remove_if(timers.begin(), timers.end(), [&](const Timer& t) { return t.id == id; }), timers.end());
    id = 0;
}

void Loop::run() {
    for (;;) {
        Job job;
        {
            std::unique_lock<std::mutex> l(mutex);
            for (;;) {
                if (closing) return;
                double now = nowMs();
                auto due = std::min_element(timers.begin(), timers.end(), [](const Timer& a, const Timer& b) { return a.at < b.at; });
                if (due != timers.end() && due->at <= now) { job = std::move(due->job); timers.erase(due); break; }
                if (!jobs.empty()) { job = std::move(jobs.front()); jobs.pop_front(); break; }
                if (due != timers.end()) wake.wait_for(l, std::chrono::duration<double, std::milli>(due->at - now + .5));
                else wake.wait(l);
            }
        }
        try { job(); } catch (const std::exception&) { /* a job tells its own errors; the loop goes on */ }
    }
}

// -------------------------------------------------------------------------------------------- worker

Worker::~Worker() { stop(); }

void Worker::stop() {
    { std::lock_guard<std::mutex> l(mutex); closing = true; }
    wake.notify_all();
    if (thread.joinable()) thread.join();
}

void Worker::add(std::function<void()> job, std::function<void(string)> done) {
    { std::lock_guard<std::mutex> l(mutex); if (closing) return; jobs.emplace_back(std::move(job), std::move(done)); }
    wake.notify_one();
}

void Worker::run() {
    for (;;) {
        std::pair<std::function<void()>, std::function<void(string)>> next;
        {
            std::unique_lock<std::mutex> l(mutex);
            wake.wait(l, [this] { return closing || !jobs.empty(); });
            if (closing) return;
            next = std::move(jobs.front());
            jobs.pop_front();
        }
        string error;
        try { next.first(); } catch (const Error& e) { error = e.code(); } catch (const std::exception&) { error = "failed"; }
        next.first = nullptr;
        auto done = std::make_shared<std::function<void(string)>>(std::move(next.second));
        loop.post([done, error] { (*done)(error); });
    }
}

}  // namespace drop
