// Small shared pieces: bytes, text in two languages, the loop on which everything runs.
#pragma once
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <ctime>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "../third_party/json.hpp"

namespace drop {

using Bytes = std::vector<uint8_t>;
using Json = nlohmann::json;
using std::string;

/** An error with a short code: the interface turns the code into a sentence. */
struct Error : std::runtime_error {
    explicit Error(const string& code) : std::runtime_error(code) {}
    string code() const { return what(); }
};

inline Bytes bytesOf(const string& s) { return Bytes(s.begin(), s.end()); }
inline string textOf(const Bytes& b) { return string(b.begin(), b.end()); }

string hex(const uint8_t* data, size_t n);
inline string hex(const Bytes& b) { return hex(b.data(), b.size()); }
string b64(const uint8_t* data, size_t n);
inline string b64(const Bytes& b) { return b64(b.data(), b.size()); }
Bytes unb64(const string& text, size_t max);
string url64(const Bytes& b);
Bytes fromUrl64(string text);

string lower(string s);
string upper(string s);
string trim(const string& s);
bool startsWith(const string& s, const string& with);
bool endsWith(const string& s, const string& with);
string replaceAll(string s, const string& what, const string& with);
std::vector<string> split(const string& s, char by);
bool allHex(const string& s, size_t length);
/** Cuts a UTF-8 text without breaking a character. */
string cut(const string& s, size_t max);
/** Text that can travel as JSON: bytes that are not UTF-8 are replaced. */
string dump(const Json& j);

double nowMs();      // does not go back: for speeds and waits
int64_t wallMs();    // the time of the clock
tm utcNow();

/** One thread on which the whole core runs, in order. */
class Loop {
public:
    using Job = std::function<void()>;
    Loop();
    ~Loop();
    void post(Job job);
    uint64_t later(double ms, Job job);
    void cancel(uint64_t& id);
    void stop();
    bool here() const { return std::this_thread::get_id() == thread.get_id(); }

private:
    struct Timer { double at; uint64_t id; Job job; };
    void run();
    std::mutex mutex;
    std::condition_variable wake;
    std::deque<Job> jobs;
    std::vector<Timer> timers;
    uint64_t next = 1;
    bool closing = false;
    std::thread thread;
};

/** Long jobs (keys from passwords, .vault files, photos) away from the loop. The answer comes back on the loop. */
class Worker {
public:
    explicit Worker(Loop& loop) : loop(loop), thread([this] { run(); }) {}
    ~Worker();
    void stop();
    /** job runs away from the loop; then done(error code, or an empty text) runs on the loop. */
    void add(std::function<void()> job, std::function<void(string)> done);

private:
    void run();
    Loop& loop;
    std::mutex mutex;
    std::condition_variable wake;
    std::deque<std::pair<std::function<void()>, std::function<void(string)>>> jobs;
    bool closing = false;
    std::thread thread;
};

}  // namespace drop
