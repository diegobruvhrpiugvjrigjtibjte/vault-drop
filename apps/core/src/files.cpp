#include "files.h"

#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <ctime>

namespace drop {

std::function<int(const string&)> openUri;

static void put16(Bytes& b, uint32_t v) { b.push_back(v); b.push_back(v >> 8); }
static void put32(Bytes& b, uint32_t v) { put16(b, v); put16(b, v >> 16); }

// -------------------------------------------------------------------------------- reading and writing

Reader::~Reader() { if (fd >= 0) ::close(fd); }

size_t Reader::read(uint64_t at, uint8_t* out, size_t n) {
    size_t got = 0;
    while (got < n) {
        ssize_t k = ::pread(fd, out + got, n - got, off_t(at + got));
        if (k < 0 && errno == EINTR) continue;
        if (k < 0) throw Error("read");
        if (k == 0) break;
        got += size_t(k);
    }
    return got;
}
uint64_t Reader::size() {
    struct stat s;
    if (fstat(fd, &s) != 0) throw Error("read");
    return uint64_t(s.st_size);
}

std::shared_ptr<Reader> Item::open() const {
    int fd = startsWith(from, "content://") ? (openUri ? openUri(from) : -1) : ::open(from.c_str(), O_RDONLY | O_CLOEXEC);
    if (fd < 0) throw Error("read");
    return std::make_shared<Reader>(fd);
}

static Error writeError() { return Error(errno == ENOSPC || errno == EDQUOT ? "space" : "write"); }

Writer::Writer(const string& path) : fd(::open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0644)) {
    if (fd < 0) throw writeError();
}
Writer::~Writer() { if (fd >= 0) ::close(fd); }
void Writer::write(const uint8_t* data, size_t n) {
    while (n) {
        ssize_t k = ::write(fd, data, n);
        if (k < 0 && errno == EINTR) continue;
        if (k <= 0) throw writeError();
        data += k;
        n -= size_t(k);
    }
}
void Writer::close() {
    int f = fd;
    fd = -1;
    if (f >= 0 && ::close(f) != 0) throw writeError();
}

bool exists(const string& path) { struct stat s; return lstat(path.c_str(), &s) == 0; }
bool isFolder(const string& path) { struct stat s; return stat(path.c_str(), &s) == 0 && S_ISDIR(s.st_mode); }

void makeFolder(const string& path) {
    for (size_t at = 1; at <= path.size(); at++)
        if (at == path.size() || path[at] == '/') {
            string part = path.substr(0, at);
            if (mkdir(part.c_str(), 0755) != 0 && errno != EEXIST && !isFolder(part)) throw writeError();
        }
    if (!isFolder(path)) throw Error("write");
}

/** Only used on folders made by this program. Links are removed, never followed. */
void removeAll(const string& path) {
    struct stat s;
    if (path.size() < 2 || lstat(path.c_str(), &s) != 0) return;
    if (S_ISDIR(s.st_mode)) {
        if (DIR* d = opendir(path.c_str())) {
            std::vector<string> names;
            while (dirent* e = readdir(d)) names.push_back(e->d_name);
            closedir(d);
            for (const string& n : names) if (n != "." && n != "..") removeAll(path + "/" + n);
        }
        rmdir(path.c_str());
    } else unlink(path.c_str());
}

static std::pair<string, string> stem(const string& name) {
    size_t dot = name.rfind('.');
    return dot == string::npos || dot == 0 ? std::make_pair(name, string()) : std::make_pair(name.substr(0, dot), name.substr(dot));
}

string freeName(const string& folder, const string& name) {
    string free = name;
    for (int k = 2; exists(folder + "/" + free); k++) free = stem(name).first + " (" + std::to_string(k) + ")" + stem(name).second;
    return free;
}

void writeFile(const string& path, const string& text) {
    string next = path + ".new";
    int fd = ::open(next.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW | O_CLOEXEC, 0600);
    if (fd < 0) throw writeError();
    bool ok = ::write(fd, text.data(), text.size()) == ssize_t(text.size());
    ok = ::close(fd) == 0 && ok;
    if (!ok || rename(next.c_str(), path.c_str()) != 0) throw Error("write");
}

string readFile(const string& path, size_t max) {
    Item it;
    it.from = path;
    auto r = it.open();
    string out(max + 1, '\0');
    out.resize(r->read(0, reinterpret_cast<uint8_t*>(&out[0]), out.size()));
    if (out.size() > max) throw Error("big");
    return out;
}

// ---------------------------------------------------------------------------------------------- paths

/** Characters that cannot be in a name, or that can make a name look like another one. Returns how many bytes to skip. */
static size_t unwanted(const string& s, size_t i) {
    uint8_t c = s[i];
    if (c < 32 || c == 127 || strchr("<>:\"|?*", c)) return 1;
    if (c == 0xe2 && i + 2 < s.size()) {
        uint8_t b = s[i + 1], a = s[i + 2];
        if (b == 0x80 && (a == 0x8e || a == 0x8f || (a >= 0xaa && a <= 0xae))) return 3;
        if (b == 0x81 && a >= 0xa6 && a <= 0xa9) return 3;
    }
    return 0;
}

static bool reserved(const string& name) {
    string n = lower(name.substr(0, name.find('.')));
    if (n == "con" || n == "prn" || n == "aux" || n == "nul") return true;
    return n.size() == 4 && (startsWith(n, "com") || startsWith(n, "lpt")) && isdigit(uint8_t(n[3]));
}

string cleanPath(const string& path) {
    std::vector<string> parts;
    for (const string& raw : split(replaceAll(path, "\\", "/"), '/')) {
        string p;
        for (size_t i = 0; i < raw.size();) {
            size_t skip = unwanted(raw, i);
            if (skip) { p += '_'; i += skip; } else p += raw[i++];
        }
        while (!p.empty() && (p.back() == '.' || p.back() == ' ')) p.pop_back();
        p = trim(p);
        if (p.empty() || p == "." || p == "..") continue;
        if (p.size() > 180) {
            size_t tail = p.size() - 60;
            while (tail < p.size() && (uint8_t(p[tail]) & 0xc0) == 0x80) tail++;
            p = cut(p, 120) + p.substr(tail);
        }
        if (reserved(p)) p = "_" + p;
        parts.push_back(p);
    }
    if (parts.size() > 24) parts.erase(parts.begin(), parts.end() - 24);
    string out;
    for (const string& p : parts) out += (out.empty() ? "" : "/") + p;
    return out.empty() ? "file" : out;
}

void uniquePaths(Items& items) {
    std::set<string> used;
    for (Item& x : items) {
        string clean = cleanPath(x.path), p = clean;
        size_t slash = clean.rfind('/');
        string dir = slash == string::npos ? "" : clean.substr(0, slash + 1), name = baseName(clean);
        for (int k = 2; used.count(lower(p)); k++) p = dir + stem(name).first + " (" + std::to_string(k) + ")" + stem(name).second;
        used.insert(lower(p));
        x.path = p;
    }
}

string baseName(const string& path) { size_t s = path.rfind('/'); return s == string::npos ? path : path.substr(s + 1); }
uint64_t total(const Items& items) { uint64_t n = 0; for (const Item& x : items) n += x.size; return n; }

string typeOf(const string& name) {
    static const std::map<string, string> types = {
        {"jpg", "image/jpeg"}, {"jpeg", "image/jpeg"}, {"png", "image/png"}, {"webp", "image/webp"}, {"gif", "image/gif"}, {"heic", "image/heic"}, {"avif", "image/avif"},
        {"svg", "image/svg+xml"}, {"mp4", "video/mp4"}, {"mov", "video/quicktime"}, {"mkv", "video/x-matroska"}, {"webm", "video/webm"}, {"mp3", "audio/mpeg"},
        {"m4a", "audio/mp4"}, {"wav", "audio/wav"}, {"flac", "audio/flac"}, {"ogg", "audio/ogg"}, {"pdf", "application/pdf"}, {"txt", "text/plain"}, {"md", "text/markdown"},
        {"csv", "text/csv"}, {"html", "text/html"}, {"json", "application/json"}, {"zip", "application/zip"}, {"7z", "application/x-7z-compressed"}, {"epub", "application/epub+zip"},
        {"doc", "application/msword"}, {"docx", "application/vnd.openxmlformats-officedocument.wordprocessingml.document"}, {"xls", "application/vnd.ms-excel"},
        {"xlsx", "application/vnd.openxmlformats-officedocument.spreadsheetml.sheet"}, {"ppt", "application/vnd.ms-powerpoint"},
        {"pptx", "application/vnd.openxmlformats-officedocument.presentationml.presentation"}, {"apk", "application/vnd.android.package-archive"}};
    auto t = types.find(lower(stem(baseName(name)).second).substr(std::min<size_t>(1, stem(baseName(name)).second.size())));
    return t == types.end() ? "" : t->second;
}
bool isPhoto(const Item& x) { return x.type == "image/jpeg" || x.type == "image/png" || x.type == "image/webp"; }

static void walkInto(const string& path, const string& as, Items& out, int deep) {
    struct stat s;
    if (out.size() > 20000 || deep > 40 || stat(path.c_str(), &s) != 0) return;
    struct stat l;
    if (deep > 0 && lstat(path.c_str(), &l) == 0 && S_ISLNK(l.st_mode)) return;  // a link could lead back here, or to a file nobody chose
    if (S_ISDIR(s.st_mode)) {
        DIR* d = opendir(path.c_str());
        if (!d) return;
        std::vector<string> names;
        while (dirent* e = readdir(d)) names.push_back(e->d_name);
        closedir(d);
        std::sort(names.begin(), names.end());
        for (const string& n : names) if (n != "." && n != ".." && n != ".DS_Store" && n != "Thumbs.db" && n != "desktop.ini") walkInto(path + "/" + n, as + "/" + n, out, deep + 1);
    } else if (S_ISREG(s.st_mode)) {
        Item it;
        it.path = as;
        it.from = path;
        it.type = typeOf(as);
        it.size = uint64_t(s.st_size);
        it.time = s.st_mtime;
        out.push_back(it);
    }
}
void walk(const string& path, Items& out) {
    string p = path;
    while (p.size() > 1 && p.back() == '/') p.pop_back();
    walkInto(p, baseName(p), out, 0);
}

// ------------------------------------------------------------------------------------------------ zip

static uint32_t crc32(const uint8_t* b, size_t n, uint32_t c) {
    static uint32_t table[256];
    static std::once_flag once;
    std::call_once(once, [] { for (uint32_t i = 0; i < 256; i++) { uint32_t v = i; for (int k = 0; k < 8; k++) v = v & 1 ? v >> 1 ^ 0xedb88320 : v >> 1; table[i] = v; } });
    c = ~c;
    for (size_t i = 0; i < n; i++) c = table[(c ^ b[i]) & 255] ^ c >> 8;
    return ~c;
}

uint64_t zipSize(const Items& items) {
    uint64_t n = 22;
    for (const Item& x : items) n += 30 + 46 + 2 * x.path.size() + x.size;
    return n;
}

/** Reads a file from the start to the end, and complains when it is no longer as long as it was. */
static void pour(const Item& x, const Sink& out) {
    auto r = x.open();
    Bytes buf(1 << 20);
    for (uint64_t at = 0; at < x.size;) {
        size_t n = r->read(at, buf.data(), size_t(std::min<uint64_t>(buf.size(), x.size - at)));
        if (!n) throw Error("read");
        out(buf.data(), n);
        at += n;
    }
}

void zip(const Items& items, const Sink& out, const Tell& tell) {
    if (items.size() > 65000 || total(items) > 4000000000ull) throw Error("zip");
    Bytes index;
    uint64_t at = 0, done = 0, all = std::max<uint64_t>(1, total(items)) * 2;
    for (const Item& x : items) {
        uint32_t crc = 0;
        pour(x, [&](const uint8_t* b, size_t n) { crc = crc32(b, n, crc); done += n; if (tell) tell(double(done) / double(all)); });
        time_t when = x.time ? time_t(x.time) : time(nullptr);
        tm d{};
        localtime_r(&when, &d);
        uint32_t clock = uint32_t(d.tm_hour << 11 | d.tm_min << 5 | d.tm_sec >> 1), day = uint32_t((std::max(80, d.tm_year) - 80) << 9 | (d.tm_mon + 1) << 5 | d.tm_mday);
        auto head = [&](Bytes& b, bool central) {
            put32(b, central ? 0x02014b50 : 0x04034b50);
            if (central) put16(b, 20);
            put16(b, 20); put16(b, 0x800); put16(b, 0); put16(b, clock); put16(b, day);
            put32(b, crc); put32(b, uint32_t(x.size)); put32(b, uint32_t(x.size));
            put16(b, uint32_t(x.path.size())); put16(b, 0);
            if (central) { put16(b, 0); put16(b, 0); put16(b, 0); put32(b, 0); put32(b, uint32_t(at)); }
            b.insert(b.end(), x.path.begin(), x.path.end());
        };
        head(index, true);
        Bytes local;
        head(local, false);
        out(local.data(), local.size());
        uint32_t again = 0;
        pour(x, [&](const uint8_t* b, size_t n) { again = crc32(b, n, again); out(b, n); done += n; if (tell) tell(double(done) / double(all)); });
        if (again != crc) throw Error("read");
        at += local.size() + x.size;
    }
    Bytes end;
    put32(end, 0x06054b50); put16(end, 0); put16(end, 0); put16(end, uint32_t(items.size())); put16(end, uint32_t(items.size()));
    put32(end, uint32_t(index.size())); put32(end, uint32_t(at)); put16(end, 0);
    out(index.data(), index.size());
    out(end.data(), end.size());
}

// --------------------------------------------------------------------------------------------- photos

/** Which side is up: the only thing that is kept of the hidden data of a JPEG. */
static int orientation(const uint8_t* b, size_t n) {
    if (n < 14 || memcmp(b, "Exif", 4) != 0) return 0;
    const uint8_t* t = b + 6;
    size_t m = n - 6;
    bool le = t[0] == 'I';
    auto u16 = [&](size_t at) -> uint32_t { if (at + 2 > m) throw Error("format"); return le ? t[at] | t[at + 1] << 8 : t[at] << 8 | t[at + 1]; };
    auto u32 = [&](size_t at) -> uint32_t { return le ? u16(at) | u16(at + 2) << 16 : u16(at) << 16 | u16(at + 2); };
    size_t at = u32(4), count = u16(at);
    for (size_t i = 0; i < count; i++) if (u16(at + 2 + i * 12) == 0x112) return int(u16(at + 2 + i * 12 + 8));
    return 0;
}

static Bytes cleaned(const Bytes& u) {
    Bytes out;
    auto keep = [&](size_t from, size_t to) { if (to > u.size() || from > to) throw Error("format"); out.insert(out.end(), u.begin() + long(from), u.begin() + long(to)); };
    auto be32 = [&](size_t at) { if (at + 4 > u.size()) throw Error("format"); return uint32_t(u[at]) << 24 | u[at + 1] << 16 | u[at + 2] << 8 | u[at + 3]; };
    auto le32 = [&](size_t at) { if (at + 4 > u.size()) throw Error("format"); return uint32_t(u[at + 3]) << 24 | u[at + 2] << 16 | u[at + 1] << 8 | u[at]; };
    if (u.size() > 4 && u[0] == 0xff && u[1] == 0xd8) {
        size_t p = 2;
        int turn = 1;
        keep(0, 2);
        for (;;) {
            if (p + 4 > u.size() || u[p] != 0xff) throw Error("format");
            uint8_t m = u[p + 1];
            if (m == 0xff) { p++; continue; }
            size_t len = size_t(u[p + 2]) << 8 | u[p + 3], end = p + 2 + len;
            if (len < 2 || end > u.size()) throw Error("format");
            bool profile = m == 0xe2 && len > 13 && memcmp(&u[p + 4], "ICC_PROFILE", 11) == 0;
            if (m == 0xe1) { int o = orientation(&u[p + 4], len - 2); if (o) turn = o; }
            else if (!(m == 0xfe || m == 0xed || (m >= 0xe3 && m <= 0xef && m != 0xee) || (m == 0xe2 && !profile))) keep(p, end);
            p = end;
            if (m == 0xda) {  // the picture itself, up to its end mark: what some cameras add after is left out
                size_t stop = u.size();
                for (size_t i = p; i + 1 < u.size(); i++) if (u[i] == 0xff && u[i + 1] == 0xd9) { stop = i + 2; break; }
                keep(p, stop);
                break;
            }
        }
        if (turn > 1 && turn < 9) {
            const uint8_t exif[] = {0xff, 0xe1, 0, 34, 'E', 'x', 'i', 'f', 0, 0, 'M', 'M', 0, 42, 0, 0, 0, 8, 0, 1, 1, 18, 0, 3, 0, 0, 0, 1, 0, uint8_t(turn), 0, 0, 0, 0, 0, 0};
            out.insert(out.begin() + 2, exif, exif + sizeof exif);
        }
    } else if (u.size() > 8 && be32(0) == 0x89504e47) {
        keep(0, 8);
        for (size_t p = 8; p + 12 <= u.size();) {
            size_t end = p + 12 + size_t(be32(p));
            string name(u.begin() + long(p) + 4, u.begin() + long(p) + 8);
            if (end > u.size()) throw Error("format");
            if (name != "tEXt" && name != "zTXt" && name != "iTXt" && name != "eXIf" && name != "tIME") keep(p, end);
            p = end;
            if (name == "IEND") break;
        }
    } else if (u.size() > 12 && be32(0) == 0x52494646 && be32(8) == 0x57454250) {
        keep(0, 12);
        for (size_t p = 12; p + 8 <= u.size();) {
            size_t len = le32(p), end = std::min(u.size(), p + 8 + len + (len & 1));
            string name(u.begin() + long(p), u.begin() + long(p) + 4);
            if (p + 8 + len > u.size()) throw Error("format");
            if (name != "EXIF" && name != "XMP ") { size_t at = out.size(); keep(p, end); if (name == "VP8X") out[at + 8] &= uint8_t(~0x0c); }
            p = end;
        }
        uint32_t size = uint32_t(out.size() - 8);
        for (int i = 0; i < 4; i++) out[size_t(4 + i)] = uint8_t(size >> 8 * i);
    } else throw Error("format");
    return out;
}

bool cleanPhoto(const Item& item, const string& to, uint64_t& size) {
    if (!isPhoto(item) || item.size > 200000000 || item.size < 12) return false;
    Bytes u(item.size);
    if (item.open()->read(0, u.data(), u.size()) != u.size()) throw Error("read");
    Bytes out;
    try { out = cleaned(u); } catch (const Error&) { return false; }
    if (out.size() >= u.size()) return false;
    Writer w(to);
    w.write(out.data(), out.size());
    w.close();
    size = out.size();
    return true;
}

// ------------------------------------------------------------------------------------ .vault, format 4

static const char PW_MAGIC[] = "VSVLT4PW", PQ_MAGIC[] = "VSVLT4PQ";
static const string PQ_INFO = "Vault Semplice v4 ML-KEM-1024+X25519 wrapping key";
constexpr size_t PW_HEAD = 42, PQ_HEAD = 8 + KEM_CAPSULE + 32 + 32;

static uint64_t padme(uint64_t n) {
    if (n < 2) return n;
    int e = 63 - __builtin_clzll(n), s = 32 - __builtin_clz(unsigned(e)), last = e - s;
    return last <= 0 ? n : ((n + (1ull << last) - 1) >> last) << last;
}

static string nowText() {
    time_t t = time(nullptr);
    tm d{};
    gmtime_r(&t, &d);
    char out[40];
    strftime(out, sizeof out, "%Y-%m-%dT%H:%M:%S.000Z", &d);
    return out;
}

size_t letters(const string& s) {
    size_t n = 0;
    for (uint8_t c : s) n += (c & 0xc0) != 0x80 ? (c >= 0xf0 ? 2 : 1) : 0;
    return n;
}

static string uuid() {
    Bytes r = randomBytes(16);
    r[6] = (r[6] & 15) | 64;
    r[8] = (r[8] & 63) | 128;
    string h = hex(r);
    return h.substr(0, 8) + "-" + h.substr(8, 4) + "-" + h.substr(12, 4) + "-" + h.substr(16, 4) + "-" + h.substr(20);
}

/** Length of the description, description, file, zeros up to a rounded length: everything encrypted while it goes by. */
static void sealPayload(Writer& w, Gcm& g, const Json& meta, const Content& c) {
    string m = dump(meta);
    uint64_t size = 0, want = padme(4 + m.size() + c.size);
    Bytes buf;
    auto out = [&](const uint8_t* b, size_t n) {
        buf.resize(n);
        g.update(b, n, buf.data());
        w.write(buf.data(), n);
    };
    uint8_t len[4] = {uint8_t(m.size() >> 24), uint8_t(m.size() >> 16), uint8_t(m.size() >> 8), uint8_t(m.size())};
    out(len, 4);
    out(reinterpret_cast<const uint8_t*>(m.data()), m.size());
    c.produce([&](const uint8_t* b, size_t n) { size += n; if (size > c.size) throw Error("read"); out(b, n); });
    if (size != c.size) throw Error("read");
    Bytes zeros(1 << 16);
    for (uint64_t left = want - 4 - m.size() - c.size; left;) { size_t n = size_t(std::min<uint64_t>(left, zeros.size())); out(zeros.data(), n); left -= n; }
    uint8_t tag[16];
    g.finishSeal(tag);
    w.write(tag, 16);
}

/** When something goes wrong nothing stays on the disk. */
template <class F> static void writing(const string& to, F job) {
    try { Writer w(to); job(w); w.close(); } catch (...) { unlink(to.c_str()); throw; }
}

void sealWithPassword(const string& to, const Content& c, const string& password) {
    string pw = normalize(password);
    if (letters(pw) < MIN_PASSWORD) throw Error("password");
    Bytes salt = randomBytes(16), iv = randomBytes(12), head(PW_MAGIC, PW_MAGIC + 8);
    const uint8_t cost[6] = {0, 1, 0, 0, 3, 1};  // 65536 KiB, 3 passes, 1 lane: the standard level
    head.insert(head.end(), cost, cost + 6);
    head.insert(head.end(), salt.begin(), salt.end());
    head.insert(head.end(), iv.begin(), iv.end());
    Bytes key = argon2id(pw, salt, 65536, 3, 1, 32);
    Gcm g(key, true);
    wipe(key);
    g.begin(iv.data(), head);
    Json meta = {{"fileName", c.name}, {"mimeType", c.type.empty() ? "application/octet-stream" : c.type}, {"size", c.size}, {"createdAt", nowText()},
                 {"expiresAt", nullptr}, {"maxOpens", 0}, {"ownerUid", nullptr}, {"id", uuid()}, {"securityLevel", "standard"}};
    writing(to, [&](Writer& w) { w.write(head.data(), head.size()); sealPayload(w, g, meta, c); });
}

static Bytes wrappingKey(const Bytes& kem, const Bytes& dh, const Bytes& ephemeral, const Bytes& recipientX, const Bytes& capsule, const Bytes& salt) {
    Bytes ikm;
    for (const Bytes* p : {&kem, &dh, &ephemeral, &recipientX, &capsule}) ikm.insert(ikm.end(), p->begin(), p->end());
    Bytes key = hkdfSha512(ikm, salt, PQ_INFO, 32);
    wipe(ikm);
    return key;
}

/** The part before the encrypted content, and the key of the content. */
static Bytes sealHead(const PublicKey& to, Bytes& fileKey, Bytes& iv, Bytes& aad) {
    Capsule k = encapsulate(to.kem);
    auto mine = KeyPair::make();
    Bytes dh = mine->agree(to.x), salt = randomBytes(32), wrapIv = randomBytes(12);
    fileKey = randomBytes(32);
    iv = randomBytes(12);
    Bytes head(PQ_MAGIC, PQ_MAGIC + 8);
    for (const Bytes* p : {&k.capsule, &mine->pub.x, &salt}) head.insert(head.end(), p->begin(), p->end());
    aad = head;
    Bytes wrap = wrappingKey(k.secret, dh, mine->pub.x, to.x, k.capsule, salt), wrapped = Gcm::seal(wrap, wrapIv, fileKey, aad);
    wipe(wrap);
    wipe(dh);
    wipe(k.secret);
    for (const Bytes* p : {&wrapIv, &wrapped, &iv}) head.insert(head.end(), p->begin(), p->end());
    return head;
}

void sealForKey(const string& to, const Content& c, const PublicKey& key) {
    Bytes fileKey, iv, aad, head = sealHead(key, fileKey, iv, aad);
    Gcm g(fileKey, true);
    wipe(fileKey);
    g.begin(iv.data(), aad);
    Json meta = {{"fileName", c.name}, {"mimeType", c.type.empty() ? "application/octet-stream" : c.type}, {"size", c.size}, {"createdAt", nowText()}};
    writing(to, [&](Writer& w) { w.write(head.data(), head.size()); sealPayload(w, g, meta, c); });
}

/** The same work in the other direction. The file is kept only if the seal at the end is whole. */
static Opened openPayload(Reader& r, uint64_t at, uint64_t end, Gcm& g, const string& to) {
    if (end < at + 16 + 6) throw Error("auth");
    uint64_t length = end - 16 - at, seen = 0, fileEnd = 0;
    Opened o;
    Bytes first, in(1 << 20), plain(1 << 20);
    size_t metaLength = 0;
    bool ready = false, clean = true;
    Json meta;
    writing(to, [&](Writer& w) {
        auto body = [&](const uint8_t* b, size_t n, uint64_t from) {
            for (size_t i = 0; i < n;) {
                if (from + i < fileEnd) { size_t k = size_t(std::min<uint64_t>(n - i, fileEnd - from - i)); w.write(b + i, k); i += k; }
                else { if (b[i]) clean = false; i++; }
            }
        };
        while (seen < length) {
            size_t n = r.read(at + seen, in.data(), size_t(std::min<uint64_t>(in.size(), length - seen)));
            if (!n) throw Error("auth");
            g.update(in.data(), n, plain.data());
            if (ready) body(plain.data(), n, seen);
            else {
                first.insert(first.end(), plain.begin(), plain.begin() + long(n));
                if (first.size() >= 4) metaLength = size_t(first[0]) << 24 | size_t(first[1]) << 16 | size_t(first[2]) << 8 | first[3];
                if (first.size() >= 4 && (metaLength < 2 || metaLength > 16384)) throw Error("auth");
                if (first.size() >= 4 + metaLength && first.size() >= 4) {
                    meta = Json::parse(first.begin() + 4, first.begin() + 4 + long(metaLength), nullptr, false);
                    if (!meta.is_object() || !meta.contains("size") || !meta["size"].is_number_unsigned()) throw Error("auth");
                    o.size = meta["size"].get<uint64_t>();
                    if (o.size > length || (fileEnd = 4 + metaLength + o.size) > length || padme(fileEnd) != length) throw Error("auth");
                    ready = true;
                    body(first.data() + 4 + metaLength, first.size() - 4 - metaLength, 4 + metaLength);
                }
            }
            seen += n;
        }
        uint8_t tag[16];
        if (!ready || r.read(end - 16, tag, 16) != 16) throw Error("auth");
        g.finishOpen(tag);
        if (!clean) throw Error("auth");
        auto str = [&](const char* k) { return meta.contains(k) && meta[k].is_string() ? meta[k].get<string>() : string(); };
        o.name = cleanPath(baseName(replaceAll(str("fileName"), "\\", "/")));
        o.type = str("mimeType").substr(0, 120);
        string until = str("expiresAt");
        if (!until.empty() && until < nowText()) throw Error("expired");
    });
    return o;
}

string vaultKind(const string& vault) {
    Item it;
    it.from = vault;
    uint8_t magic[8];
    if (it.open()->read(0, magic, 8) != 8) return "";
    return memcmp(magic, PW_MAGIC, 8) == 0 ? "password" : memcmp(magic, PQ_MAGIC, 8) == 0 ? "pq" : "";
}

Opened openWithPassword(const string& vault, const string& to, const string& password) {
    Item it;
    it.from = vault;
    auto r = it.open();
    uint64_t size = r->size();
    Bytes head(PW_HEAD);
    if (r->read(0, head.data(), head.size()) != PW_HEAD || memcmp(head.data(), PW_MAGIC, 8) != 0) throw Error("format");
    uint32_t memory = uint32_t(head[8]) << 24 | uint32_t(head[9]) << 16 | uint32_t(head[10]) << 8 | head[11], iterations = head[12], lanes = head[13];
    if (memory < 8192 || memory > 262144 || iterations < 1 || iterations > 10 || lanes < 1 || lanes > 4) throw Error("format");
    Bytes salt(head.begin() + 14, head.begin() + 30);
    for (const string& form : passwordForms(password)) {
        Bytes key = argon2id(form, salt, memory, iterations, lanes, 32);
        Gcm g(key, false);
        wipe(key);
        g.begin(head.data() + 30, head);
        try { return openPayload(*r, PW_HEAD, size, g, to); } catch (const Error& e) { if (e.code() != "auth") throw; }
    }
    throw Error("unlock");
}

Opened openWithKey(const string& vault, const string& to, const KeyPair& pair) {
    Item it;
    it.from = vault;
    auto r = it.open();
    uint64_t size = r->size();
    Bytes head(PQ_HEAD + 12 + 48 + 12);
    if (r->read(0, head.data(), head.size()) != head.size() || memcmp(head.data(), PQ_MAGIC, 8) != 0) throw Error("format");
    auto part = [&](size_t from, size_t n) { return Bytes(head.begin() + long(from), head.begin() + long(from + n)); };
    Bytes capsule = part(8, KEM_CAPSULE), theirs = part(8 + KEM_CAPSULE, 32), salt = part(8 + KEM_CAPSULE + 32, 32), aad = part(0, PQ_HEAD);
    Bytes kem = pair.decapsulate(capsule), dh = pair.agree(theirs), wrap = wrappingKey(kem, dh, theirs, pair.pub.x, capsule, salt), fileKey;
    wipe(kem);
    wipe(dh);
    try { fileKey = Gcm::open(wrap, part(PQ_HEAD, 12), part(PQ_HEAD + 12, 48), aad); } catch (const Error&) { wipe(wrap); throw Error("unlock"); }
    wipe(wrap);
    Gcm g(fileKey, false);
    wipe(fileKey);
    g.begin(head.data() + PQ_HEAD + 60, aad);
    return openPayload(*r, head.size(), size, g, to);
}

}  // namespace drop
