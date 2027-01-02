#include "net.h"

#include <algorithm>
#include <cmath>
#include <ctime>

#include <rtc/rtc.hpp>

namespace drop {

constexpr uint8_t JSON_END = 0, DATA = 1, JSON_MORE = 2;
constexpr size_t LONG_PIECE = 65536 - 64, FULL = 8 << 20, LOW = 1 << 20;

static string text(const Json& j, const char* key) { return j.is_object() && j.contains(key) && j[key].is_string() ? j[key].get<string>() : string(); }
static bool flag(const Json& j, const char* key) { return j.is_object() && j.contains(key) && j[key] == true; }

string cleanName(const string& name) {
    string s;
    for (size_t i = 0; i < name.size(); i++) {
        uint8_t c = name[i];
        if (c < 32 || c == 127) continue;
        if (c == 0xe2 && i + 2 < name.size()) {
            uint8_t b = name[i + 1], a = name[i + 2];
            if ((b == 0x80 && (a == 0x8e || a == 0x8f || (a >= 0xaa && a <= 0xae))) || (b == 0x81 && a >= 0xa6 && a <= 0xa9)) { i += 2; continue; }
        }
        s += name[i];
    }
    s = trim(s);
    size_t at = 0, letters = 0;  // 32 characters, not 32 bytes
    while (at < s.size() && letters < 32) { at++; while (at < s.size() && (uint8_t(s[at]) & 0xc0) == 0x80) at++; letters++; }
    s = trim(s.substr(0, at));
    return s.empty() ? "?" : s;
}

Json toJson(const Profile& p) { return {{"name", p.name}, {"color", p.color}, {"kind", p.kind}, {"vaultOnly", p.vaultOnly}, {"key", p.key}}; }
Profile cleanProfile(const Json& j) {
    Profile p;
    p.name = cleanName(text(j, "name"));
    if (j.is_object() && j.contains("color") && j["color"].is_number_integer()) p.color = int(std::abs(j["color"].get<int64_t>() % 8));
    string kind = text(j, "kind"), key = text(j, "key");
    if (kind == "phone" || kind == "tablet") p.kind = kind;
    p.vaultOnly = flag(j, "vaultOnly");
    if (key.size() < 6000) p.key = key;
    return p;
}

bool nearby(const string& candidate) {
    auto a = split(candidate, ' ');
    if (a.size() < 8 || a[6] != "typ" || a[7] != "host") return false;
    string h = lower(a[4]);
    if (endsWith(h, ".local")) return h.size() == 42 && std::all_of(h.begin(), h.begin() + 36, [](char c) { return isxdigit(uint8_t(c)) || c == '-'; });
    if (h.find(':') != string::npos) return h.size() > 5 && h[4] == ':' && (startsWith(h, "fc") || startsWith(h, "fd") || (startsWith(h, "fe") && strchr("89ab", h[2])));
    auto n = split(h, '.');
    if (n.size() != 4) return false;
    int v[4];
    for (int i = 0; i < 4; i++) {
        if (n[i].empty() || n[i].size() > 3 || !std::all_of(n[i].begin(), n[i].end(), [](char c) { return c >= '0' && c <= '9'; })) return false;
        if ((v[i] = atoi(n[i].c_str())) > 255) return false;
    }
    return v[0] == 10 || (v[0] == 172 && v[1] >= 16 && v[1] < 32) || (v[0] == 192 && v[1] == 168) || (v[0] == 169 && v[1] == 254);
}
/** The description without the addresses written inside it: they arrive one by one, and are checked. */
static string withoutAddresses(const string& sdp) {
    string out;
    for (string line : split(sdp.substr(0, 20000), '\n')) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || startsWith(line, "a=candidate") || startsWith(line, "a=end-of-candidates") || startsWith(line, "a=remote-candidates")) continue;
        out += line + "\r\n";
    }
    return out;
}

/** A short proof that a secret is known, without showing it. */
static string proof(const Bytes& secret, const Bytes& transcript, const char* role) {
    Bytes data = bytesOf(string("vault-drop proof ") + role + "|");
    data.insert(data.end(), transcript.begin(), transcript.end());
    return hex(hmacSha256(secret, data)).substr(0, 32);
}

// ------------------------------------------------------------------------------ agreement on the keys

/** A message of 32 bytes closed for a key: a .vault of format 4 without a name. */
static Bytes closeBox(const Bytes& secret, const PublicKey& key);
static Bytes openBox(const Bytes& box, const KeyPair& pair);

Handshake::Handshake(const string& me, const string& peer, std::function<void(const Json&)> send) : send(std::move(send)) {
    keys.first = me < peer;
    names = keys.first ? me + "|" + peer : peer + "|" + me;
}

static string commitment(const string& key, const string& nonce) { return hex(sha256("vault-drop commit|" + key + "|" + nonce)); }

void Handshake::start() {
    keys.pair = KeyPair::make();
    mine = keys.pair->pub.text();
    nonce = b64(randomBytes(32));
    send({{"h", 1}, {"v", 1}, {"commit", commitment(mine, nonce)}});
}

bool Handshake::receive(const Json& m) {
    int step = m.is_object() && m.contains("h") && m["h"].is_number_integer() ? m["h"].get<int>() : 0;
    if (step == 1 && commit.empty()) {
        if (!m.contains("v") || m["v"] != 1 || !allHex(text(m, "commit"), 64)) throw Error("version");
        commit = text(m, "commit");
        send({{"h", 2}, {"key", mine}, {"nonce", nonce}});
        return false;
    }
    if (step == 2 && !commit.empty() && !heard2) {
        string key = text(m, "key"), theirNonce = text(m, "nonce");
        if (key.empty() || key.size() > 6000 || theirNonce.empty() || theirNonce.size() > 64) throw Error("format");
        if (!same(commitment(key, theirNonce), commit)) throw Error("commitment");
        keys.theirs = PublicKey::read(key);
        secret = randomBytes(32);
        string x = mine + "|" + nonce, y = key + "|" + theirNonce;
        keys.transcript = sha256("vault-drop 1|" + names + "|" + (keys.first ? x : y) + "|" + (keys.first ? y : x));
        heard2 = true;
        send({{"h", 3}, {"box", b64(closeBox(secret, keys.theirs))}});
        return heard3 && finish();
    }
    if (step == 3 && !heard3) {
        string b = text(m, "box");
        if (b.empty() || b.size() > 20000) throw Error("format");
        box = unb64(b, 16000);
        heard3 = true;
        return heard2 && finish();
    }
    throw Error("order");
}

bool Handshake::finish() {
    Bytes other = openBox(box, *keys.pair), ikm = keys.first ? secret : other;
    if (other.size() != 32) throw Error("format");
    const Bytes& second = keys.first ? other : secret;
    ikm.insert(ikm.end(), second.begin(), second.end());
    auto bits = [&](const char* info) { return hkdfSha512(ikm, keys.transcript, string("vault-drop ") + info, 32); };
    Bytes a = bits("first to second"), b = bits("second to first");
    keys.out = keys.first ? a : b;
    keys.in = keys.first ? b : a;
    keys.remember = std::make_shared<Secret>(Secret{bits("remember"), false});
    Bytes d = bytesOf("vault-drop digits");
    d.insert(d.end(), keys.transcript.begin(), keys.transcript.end());
    d = sha256(d);
    char code[8];
    snprintf(code, sizeof code, "%06u", (uint32_t(d[0]) << 24 | uint32_t(d[1]) << 16 | uint32_t(d[2]) << 8 | d[3]) % 1000000u);
    keys.code = code;
    wipe(ikm);
    wipe(other);
    wipe(secret);
    return true;
}

// ---------------------------------------------------------------------------------------------- door

static rtc::WebSocketConfiguration doorConfig(const Net& net) {
    rtc::WebSocketConfiguration c;
    if (!net.certificates.empty()) c.caCertificatePemFile = net.certificates;
    c.connectionTimeout = std::chrono::seconds(20);
    c.pingInterval = std::chrono::milliseconds(0);  // the server answers to a message of its own
    c.maxMessageSize = 64 * 1024;
    return c;
}

constexpr double SOON = 4500;  // within this time the server must answer, otherwise the line is taken as dead

Door::Door(Net& net, string where) : where(std::move(where)), net(net) { open(); }

Door::~Door() {
    turn++;
    for (uint64_t* t : {&timer, &beat, &late}) net.loop.cancel(*t);
    if (ws) { ws->resetCallbacks(); ws->close(); }
}

void Door::open() {
    net.loop.cancel(timer);
    uint64_t t = ++turn;
    std::weak_ptr<bool> still = net.alive;
    Net* owner = &net;
    Loop& loop = net.loop;
    // the answers arrive on other threads: they come back to the loop, and count only if this door is still there
    auto back = [this, t, still, owner, &loop](std::function<void()> job) {
        loop.post([this, t, still, owner, job] {
            if (!still.lock()) return;
            auto all = owner->lines();
            if (std::find(all.begin(), all.end(), this) != all.end() && turn == t) job();
        });
    };
    late = loop.later(SOON * 2, [this, t] { late = 0; closed(t); });
    try {
        ws = std::make_shared<rtc::WebSocket>(doorConfig(net));
        ws->onOpen([this, back, t] { back([this, t] { since = nowMs(); send({{"t", "join"}, {"key", net.key}}); beatSoon(t); }); });
        ws->onMessage([](rtc::binary) {}, [this, back](string data) {
            back([this, data] {
                net.loop.cancel(late);
                if (data == "pong") return;
                Json m = Json::parse(data, nullptr, false);
                if (!m.is_object()) return;
                if (text(m, "t") == "peers") { wait = 300; ready = true; }
                net.heard(m, this);
            });
        });
        ws->onClosed([this, back, t] { back([this, t] { closed(t); }); });
        ws->onError([this, back, t](string) { back([this, t] { closed(t); }); });
        ws->open(net.server + "/ws/" + where, {{"Origin", net.origin}, {"User-Agent", "VaultDrop"}});
    } catch (const std::exception&) { loop.post([back, this, t] { back([this, t] { closed(t); }); }); }
}

void Door::beatSoon(uint64_t t) { beat = net.loop.later(15000, [this, t] { beat = 0; if (t != turn) return; ask(SOON); if (t == turn) beatSoon(t); }); }

/** A device that has slept often finds its line dead without being told: the line has to answer, or another one is opened. */
void Door::ask(double ms) {
    if (!ws || !ws->isOpen() || late) return;
    uint64_t t = turn;
    try { ws->send(string("ping")); } catch (const std::exception&) { /* seen below */ }
    late = net.loop.later(ms, [this, t] { late = 0; closed(t); });
}

void Door::closed(uint64_t t) {
    if (t != turn) return;
    turn++;
    ready = false;
    for (uint64_t* x : {&timer, &beat, &late}) net.loop.cancel(*x);
    if (ws) { ws->resetCallbacks(); ws->close(); ws = nullptr; }
    timer = net.loop.later(wait * (.8 + .4 * randomBytes(1)[0] / 255.), [this] { timer = 0; open(); });
    wait = std::min(8000., wait * 2);
    net.on.status();
}

void Door::again() {
    if (ws && ws->isOpen()) ask(1500);
    else if (!ws) { wait = 300; open(); }
}

void Door::send(const Json& m) {
    try { if (ws && ws->isOpen()) ws->send(dump(m)); } catch (const std::exception&) { /* it is closing: onClosed arrives */ }
}

// ----------------------------------------------------------------------------------------------- net

Net::Net(Loop& loop, string server, string origin, string certificates)
    : loop(loop), server(std::move(server)), origin(std::move(origin)), certificates(std::move(certificates)) {
    key = hex(randomBytes(16));
    id = hex(sha256("vault-drop|" + key)).substr(0, 24);
}

Net::~Net() {
    *alive = false;
    alive.reset();
    for (auto& p : peers) p.second->close();
    peers.clear();
    nearDoor.reset();
    codeDoor.reset();
    pairDoors.clear();
}

std::vector<Door*> Net::lines() const {
    std::vector<Door*> v;
    if (nearDoor) v.push_back(nearDoor.get());
    if (codeDoor) v.push_back(codeDoor.get());
    for (auto& d : pairDoors) if (d.second) v.push_back(d.second.get());
    return v;
}

bool Net::online() const { auto all = lines(); return std::any_of(all.begin(), all.end(), [](Door* d) { return d->ready; }); }

void Net::near(bool on) {
    if (on == !!nearDoor) return;
    if (on) nearDoor.reset(new Door(*this, "near"));
    else forget(nearDoor);
    meetings();
}

/** Verified devices also meet in a place of their own, known only to them: so they find each other even when the public
 *  address is not the same (IPv4 and IPv6, a VPN). The place changes every day. */
void Net::meetings() {
    std::set<string> want;
    time_t now = time(nullptr);
    tm utc{};
    gmtime_r(&now, &utc);
    char day[16];
    strftime(day, sizeof day, "%Y-%m-%d", &utc);
    if (nearDoor) for (const SecretPtr& s : trusted()) if (want.size() < 6) want.insert("pair-" + hex(hmacSha256(s->key, bytesOf(string("vault-drop meeting ") + day))).substr(0, 32));
    for (auto d = pairDoors.begin(); d != pairDoors.end();) { if (want.count(d->first)) { ++d; continue; } forget(d->second); d = pairDoors.erase(d); }
    for (const string& w : want) if (!pairDoors.count(w)) pairDoors[w].reset(new Door(*this, w));
}

/** secret: it is only in the link and in the QR code, the server never sees it. */
void Net::join(const string& code, const Bytes& secret) {
    forget(codeDoor);
    roomCode = code;
    roomSecret = secret.empty() ? nullptr : std::make_shared<Secret>(Secret{secret, true});
    codeDoor.reset(new Door(*this, code));
    on.status();
}
void Net::leave() { roomCode.clear(); roomSecret = nullptr; forget(codeDoor); on.status(); }

void Net::forget(std::unique_ptr<Door>& door) {
    if (!door) return;
    auto all = peers;
    for (auto& e : all) if (e.second->doors.erase(door.get()) && e.second->doors.empty() && !e.second->open()) drop(e.second);
    door.reset();
}

PeerPtr Net::meet(const string& who, Door* door) {
    if (who == id || !allHex(who, 24) || blocked.count(who) || (peers.size() > 40 && !peers.count(who))) return nullptr;
    PeerPtr& p = peers[who];
    if (!p) { p = std::make_shared<Peer>(*this, who); p->old = memory[who]; }
    PeerPtr peer = p;
    peer->doors.insert(door);
    if (!peer->open() && !peer->pc) { peer->tries = 0; loop.cancel(peer->retry); peer->call(); }
    on.change(peer);
    return peer;
}

void Net::heard(const Json& m, Door* door) {
    string t = text(m, "t");
    if (t == "peers") {
        std::vector<string> list;
        if (m.contains("list") && m["list"].is_array()) for (const Json& x : m["list"]) if (x.is_string()) list.push_back(x.get<string>());
        auto all = peers;
        for (auto& e : all)
            if (e.second->doors.count(door) && std::find(list.begin(), list.end(), e.first) == list.end()) {
                e.second->doors.erase(door);
                if (e.second->doors.empty() && !e.second->open()) drop(e.second);
            }
        for (const string& x : list) {
            auto p = peers.find(x);
            if (p != peers.end() && p->second->pc && !p->second->open() && p->second->began < door->since) p->second->shut();  // what was said on the dead line has been lost
            meet(x, door);
        }
        on.status();
    } else if (t == "join") {
        auto p = peers.find(text(m, "id"));
        if (p != peers.end()) p->second->tries = 0;
        meet(text(m, "id"), door);
    } else if (t == "leave") {
        auto it = peers.find(text(m, "id"));
        if (it == peers.end()) return;
        PeerPtr p = it->second;
        p->doors.erase(door);
        if (!p->doors.empty()) return;
        if (!p->open()) drop(p);
        else loop.later(4000, [this, p] { if (p->doors.empty() && !(p->dc && p->dc->isOpen())) drop(p); });
    } else if (t == "sig" && m.contains("data")) {
        string from = text(m, "from");
        auto it = peers.find(from);
        PeerPtr p = it != peers.end() ? it->second : meet(from, door);
        if (!p) return;
        p->doors.insert(door);
        p->heard(m["data"]);
    }
}

void Net::drop(PeerPtr p) {
    auto it = peers.find(p->id);
    if (it == peers.end() || it->second != p) return;
    peers.erase(it);
    memory[p->id] = p->old;
    p->close();
    on.gone(p);
}
void Net::block(PeerPtr p) { blocked.insert(p->id); drop(p); }
/** Back from a sleep or from another network: everything is checked at once, without waiting for the timers. */
void Net::wake() {
    meetings();
    for (Door* d : lines()) d->again();
    auto all = peers;
    for (auto& p : all) p.second->check();
}
void Net::tell() { for (auto& p : peers) if (p.second->open()) p.second->say({{"t", "profile"}, {"profile", toJson(profile())}}); }

std::vector<SecretPtr> Net::secrets(const Peer& p) const {
    std::vector<SecretPtr> all;
    if (roomSecret) all.push_back(roomSecret);
    all.insert(all.end(), p.old.begin(), p.old.end());
    auto t = trusted();
    all.insert(all.end(), t.begin(), t.end());
    return all;
}
bool Net::trusts(const Bytes& k) const {
    auto t = trusted();
    return std::any_of(t.begin(), t.end(), [&](const SecretPtr& s) { return s->key == k; });
}

// ---------------------------------------------------------------------------------------------- peer

void Peer::signal(const Json& data) {
    for (Door* d : doors) if (d->ready) { d->send({{"t", "sig"}, {"to", id}, {"data", data}}); return; }
}

/** The device with the smaller number calls, so that two calls never cross. */
void Peer::call() {
    if (net.id >= id) {
        signal({{"again", 1}});
        net.loop.cancel(slow);
        slow = net.loop.later(patience() + 1500, [this] { slow = 0; failed(); });
        return;
    }
    make(hex(randomBytes(6)));
    try { channel(pc->createDataChannel("drop")); } catch (const std::exception&) { failed(); }
}
/** On a local network the connection takes less than a second: better to start over soon than to wait. */
double Peer::patience() const { static const double ms[] = {5000, 6000, 8000, 12000}; return ms[std::min(3, tries)]; }

/** After a sleep: does the line still answer? */
void Peer::check() {
    if (!open()) {
        tries = 0;
        net.loop.cancel(retry);
        if (!pc || nowMs() - began > 1500) { shut(); call(); }
        return;
    }
    if (!answers || asking) return;
    seen = false;  // during a transfer the answer waits in the queue: anything that arrives is a good answer
    say({{"t", "ping"}});
    asking = net.loop.later(2500, [this] { asking = 0; if (open() && !seen) failed(); });
}

/** Many Wi-Fi networks lose some of the messages that look up the .local names: they are asked again. */
void Peer::lookAgain(const string& number, int times) {
    look = net.loop.later(900, [this, number, times] {
        look = 0;
        if (!pc || n != number || pc->state() == rtc::PeerConnection::State::Connected) return;
        if (told) { auto all = addresses; addresses.clear(); for (const Json& c : all) candidate(c); }
        if (times < 8) lookAgain(number, times + 1);
    });
}

void Peer::make(const string& number) {
    shut();
    began = nowMs();
    n = number;
    late.clear();
    addresses.clear();
    set(Calling);
    rtc::Configuration c;  // no outside server: only addresses of the local network, so the files cannot take another road
    c.maxMessageSize = 262144;
    pc = std::make_shared<rtc::PeerConnection>(c);
    std::weak_ptr<Peer> weak = shared_from_this();
    Loop& loop = net.loop;
    auto back = [weak, number, &loop](std::function<void(Peer&)> job) {
        loop.post([weak, number, job] { auto p = weak.lock(); if (p && !p->gone && p->pc && p->n == number) job(*p); });
    };
    pc->onLocalDescription([back, number](rtc::Description d) {
        Json m = {{"n", number}, {"d", {{"type", d.typeString()}, {"sdp", string(d)}}}};
        back([m](Peer& p) { p.signal(m); });
    });
    pc->onLocalCandidate([back, number](rtc::Candidate x) {
        if (!nearby(x.candidate())) return;
        Json m = {{"n", number}, {"c", {{"candidate", x.candidate()}, {"sdpMid", x.mid()}, {"sdpMLineIndex", 0}}}};
        back([m](Peer& p) { if (p.telling) p.signal(m); else p.mine.push_back(m); });
    });
    pc->onStateChange([back](rtc::PeerConnection::State s) {
        using S = rtc::PeerConnection::State;
        if (s == S::Failed || s == S::Closed) back([](Peer& p) { p.failed(); });
        if (s == S::Connected) back([](Peer& p) {  // now the keys: a slow phone may need time
            if (p.open()) return;
            p.net.loop.cancel(p.slow);
            p.slow = p.net.loop.later(15000, [&p] { p.slow = 0; p.failed(); });
        });
        if (s == S::Disconnected) back([](Peer& p) {
            p.net.loop.cancel(p.slow);
            p.slow = p.net.loop.later(p.doors.empty() ? 1500 : 3500, [&p] { p.slow = 0; if (p.pc && p.pc->state() != S::Connected) p.failed(); });
        });
    });
    pc->onDataChannel([back](std::shared_ptr<rtc::DataChannel> d) { back([d](Peer& p) { p.channel(d); }); });
    net.loop.cancel(slow);
    slow = net.loop.later(patience(), [this] { slow = 0; failed(); });
    lookAgain(number, 1);
    mine.clear();
    telling = false;
    tellAddresses(1200);
}

/** The firewall of macOS shuts the line of an app it does not know when a packet arrives before one has left. So this side
 *  waits a moment before telling its addresses: the first packet is its own. */
void Peer::tellAddresses(double ms) {
    net.loop.cancel(tell);
    tell = net.loop.later(ms, [this] {
        tell = 0;
        telling = true;
        for (const Json& m : mine) signal(m);
        mine.clear();
    });
}

void Peer::candidate(const Json& c) {
    string what = text(c, "candidate");
    if (!nearby(what) || addresses.size() >= 40) return;
    addresses.push_back(c);
    if (!telling && addresses.size() == 1) tellAddresses(350);  // time to look up the name and to send the first packet
    try { pc->addRemoteCandidate(rtc::Candidate(what, text(c, "sdpMid"))); } catch (const std::exception&) { /* of a kind that is not used here */ }
}

void Peer::heard(const Json& data) {
    if (!data.is_object()) return;
    if (data.contains("again")) {  // the other device has no line with this one, whatever it looks like from here
        double now = nowMs();
        if (net.id >= id || now - asked < 1500) return;
        asked = now;
        if (pc && now - began < 2500) return;
        if (open()) failed(); else shut();
        if (gone) return;
        tries = 0;
        net.loop.cancel(retry);
        call();
        return;
    }
    string number = cut(text(data, "n"), 24);
    Json d = data.value("d", Json()), c = data.value("c", Json());
    string type = text(d, "type"), sdp = text(d, "sdp");
    try {
        if (type == "offer") {
            if (net.id < id) return;
            while (!calls.empty() && nowMs() - calls.front() > 10000) calls.pop_front();
            if (calls.size() >= 12) return;  // nobody can keep this device busy by calling without end
            calls.push_back(nowMs());
            net.loop.cancel(retry);
            make(number);
            std::vector<Json> first;
            if (earlyN == number) first.swap(early);
            early.clear();
            earlyN.clear();
            pc->setRemoteDescription(rtc::Description(withoutAddresses(sdp), "offer"));  // the answer leaves by itself
            told = true;
            for (const Json& x : first) candidate(x);
        } else if (type == "answer") {
            if (!pc || number != n || told) return;
            pc->setRemoteDescription(rtc::Description(withoutAddresses(sdp), "answer"));
            told = true;
            for (const Json& x : late) candidate(x);
            late.clear();
        } else if (c.is_object()) {
            if (number != n || !pc) {
                if (earlyN != number) { earlyN = number; early.clear(); }
                if (early.size() < 40) early.push_back(c);
            } else if (told) candidate(c);
            else if (late.size() < 40) late.push_back(c);
        }
    } catch (const std::exception&) { failed(); }
}

void Peer::channel(std::shared_ptr<rtc::DataChannel> channel) {
    dc = std::move(channel);
    line++;
    sealer.reset();
    opener.reset();
    parts.clear();
    pending.clear();
    shake.reset();
    std::weak_ptr<Peer> weak = shared_from_this();
    uint64_t mine = line;
    Loop& loop = net.loop;
    auto back = [weak, mine, &loop](std::function<void(Peer&)> job) {
        loop.post([weak, mine, job] { auto p = weak.lock(); if (p && !p->gone && p->dc && p->line == mine) job(*p); });
    };
    dc->setBufferedAmountLowThreshold(LOW);
    dc->onBufferedAmountLow([back] { back([](Peer& p) { if (p.open()) p.net.on.room(p.shared_from_this()); }); });
    dc->onClosed([back] { back([](Peer& p) { p.failed(); }); });
    dc->onMessage(
        [back](rtc::binary b) {
            auto bytes = std::make_shared<Bytes>(reinterpret_cast<const uint8_t*>(b.data()), reinterpret_cast<const uint8_t*>(b.data()) + b.size());
            back([bytes](Peer& p) { if (p.opener) p.take(*bytes); else if (p.pending.size() < 64) p.pending.push_back(*bytes); });
        },
        [back](string s) { back([s](Peer& p) { p.textIn(s); }); });
    dc->onOpen([back] { back([](Peer& p) { p.begin(); }); });
    if (dc->isOpen()) begin();
}

void Peer::begin() {
    if (shake || opener) return;
    shake.reset(new Handshake(net.id, id, [this](const Json& m) { if (dc && dc->isOpen()) dc->send(dump(m)); }));
    try { shake->start(); } catch (const std::exception&) { failed("keys"); }
}

void Peer::textIn(const string& s) {
    if (opener) return;
    begin();
    if (!shake) return;
    try {
        if (s.size() > 30000 || !shake->receive(Json::parse(s))) return;
        keys = std::move(shake->keys);
        shake.reset();
        net.pairs[keys.pair->pub.id] = keys.pair;
        sealer.reset(new Gcm(keys.out, true));
        opener.reset(new Gcm(keys.in, false));
        wipe(keys.out);
        wipe(keys.in);
        sent = got = 0;
        code = keys.code;
        verified = false;
        Json proofs = Json::array();
        for (const SecretPtr& x : net.secrets(*this)) if (proofs.size() < 64) proofs.push_back(proof(x->key, keys.transcript, keys.first ? "a" : "b"));
        say({{"t", "hello"}, {"ping", 1}, {"profile", toJson(net.profile())}, {"proofs", proofs}});
        auto waiting = std::move(pending);
        pending.clear();
        for (const Bytes& b : waiting) if (opener) take(b);
    } catch (const std::exception&) { failed("keys"); }
}

static void lineIv(uint64_t count, uint8_t iv[12]) {
    for (int i = 0; i < 12; i++) iv[i] = i < 4 ? 0 : uint8_t(count >> 8 * (11 - i));
}

/** Messages are opened in the order of arrival. One lost, repeated or changed closes the line. */
void Peer::take(const Bytes& sealed) {
    seen = true;
    Bytes b;
    try {
        if (sealed.size() < 17) throw Error("altered");
        uint8_t iv[12];
        lineIv(got++, iv);
        b.resize(sealed.size() - 16);
        opener->begin(iv);
        opener->update(sealed.data(), b.size(), b.data());
        opener->finishOpen(sealed.data() + b.size());
    } catch (const Error&) { failed("altered"); return; }
    if (b[0] == DATA) {
        if (open() && b.size() >= 5) net.on.data(shared_from_this(), uint32_t(b[1]) << 24 | uint32_t(b[2]) << 16 | uint32_t(b[3]) << 8 | b[4], b.data() + 5, b.size() - 5);
        return;
    }
    parts.insert(parts.end(), b.begin() + 1, b.end());
    if (parts.size() > 24000000) { failed("altered"); return; }
    if (b[0] == JSON_MORE) return;
    Json m = Json::parse(parts.begin(), parts.end(), nullptr, false);
    parts.clear();
    if (!m.is_object()) { failed("altered"); return; }
    try { message(m); } catch (const std::exception&) { /* a message that makes no sense is left out */ }
}

void Peer::message(const Json& m) {
    string t = text(m, "t");
    if (t == "hello") {
        std::set<string> theirs;
        if (m.contains("proofs") && m["proofs"].is_array()) for (const Json& x : m["proofs"]) if (x.is_string()) theirs.insert(x.get<string>());
        bool again = false, wasVerified = false;
        for (const SecretPtr& s : net.secrets(*this)) {
            if (!theirs.count(proof(s->key, keys.transcript, keys.first ? "b" : "a"))) continue;
            if (net.trusts(s->key) || s == net.roomSecret) verified = true;
            if (std::find(old.begin(), old.end(), s) != old.end()) { again = true; if (s->verified) wasVerified = true; }
        }
        if (wasVerified) verified = true;
        profile = cleanProfile(m.value("profile", Json()));
        known = true;
        answers = m.contains("ping") && m["ping"] == 1;
        tries = 0;
        net.loop.cancel(slow);
        keys.remember->verified = verified;
        old.insert(old.begin(), keys.remember);
        if (old.size() > 3) old.resize(3);
        set(Open);
        net.on.open(shared_from_this(), again);
        return;
    }
    if (!open()) return;
    if (t == "ping") { say({{"t", "pong"}}); return; }
    if (t == "pong") { net.loop.cancel(asking); return; }
    if (t == "profile") { profile = cleanProfile(m.value("profile", Json())); net.on.change(shared_from_this()); return; }
    net.on.message(shared_from_this(), m);
}

size_t Peer::piece() const {
    size_t max = dc ? dc->maxMessageSize() : 65536;
    return std::max<size_t>(8192, std::min<size_t>(262144, max) - 16 - 5 - 64);
}
bool Peer::full() const { return !dc || dc->bufferedAmount() > FULL; }

void Peer::put(uint8_t kind, const uint8_t* head, size_t headSize, const uint8_t* bytes, size_t size) {
    if (!sealer || !dc || !dc->isOpen()) throw Error("offline");
    Bytes plain;
    plain.reserve(1 + headSize + size);
    plain.push_back(kind);
    plain.insert(plain.end(), head, head + headSize);
    plain.insert(plain.end(), bytes, bytes + size);
    rtc::binary out(plain.size() + 16);
    auto* o = reinterpret_cast<uint8_t*>(out.data());
    uint8_t iv[12];
    lineIv(sent++, iv);
    sealer->begin(iv);
    sealer->update(plain.data(), plain.size(), o);
    sealer->finishSeal(o + plain.size());
    try { dc->send(std::move(out)); } catch (const std::exception&) { throw Error("offline"); }
}

void Peer::say(const Json& m) {
    string s = dump(m);
    const auto* b = reinterpret_cast<const uint8_t*>(s.data());
    try {
        for (size_t at = 0; at < s.size(); at += LONG_PIECE) { size_t k = std::min(LONG_PIECE, s.size() - at); put(at + k < s.size() ? JSON_MORE : JSON_END, nullptr, 0, b + at, k); }
    } catch (const Error&) { /* the line has dropped: failed() is on its way */ }
}

bool Peer::data(uint32_t transfer, const uint8_t* bytes, size_t size) {
    const uint8_t head[4] = {uint8_t(transfer >> 24), uint8_t(transfer >> 16), uint8_t(transfer >> 8), uint8_t(transfer)};
    put(DATA, head, 4, bytes, size);
    return !full();
}

void Peer::set(State s) { if (state == s) return; state = s; net.on.change(shared_from_this()); }

void Peer::shut() {
    for (uint64_t* t : {&slow, &asking, &look, &tell}) net.loop.cancel(*t);
    line++;
    told = false;
    sealer.reset();
    opener.reset();
    shake.reset();
    if (dc) { dc->resetCallbacks(); dc->close(); dc = nullptr; }
    if (pc) { pc->resetCallbacks(); pc->close(); pc = nullptr; }
}

void Peer::failed(const string& reason) {
    auto self = shared_from_this();
    bool was = open();
    shut();
    why = reason;
    if (gone) return;
    if (was) net.on.lost(self);
    if (doors.empty()) { net.drop(self); return; }
    set(tries > 2 ? Lost : Calling);
    tries++;
    net.loop.cancel(retry);
    // it never gives up while the other device is there, only it asks less often
    retry = net.loop.later(tries < 4 ? 250. : std::min(20000., 1000 * std::pow(1.6, tries - 3)), [this] { retry = 0; if (!gone && !pc) call(); });
}

void Peer::close() { gone = true; net.loop.cancel(retry); shut(); }

// -------------------------------------------------------- the small .vault with the secret, in memory

static const string BOX_INFO = "Vault Semplice v4 ML-KEM-1024+X25519 wrapping key";

static Bytes joined(std::initializer_list<const Bytes*> parts) {
    Bytes out;
    for (const Bytes* p : parts) out.insert(out.end(), p->begin(), p->end());
    return out;
}

static Bytes closeBox(const Bytes& secret, const PublicKey& key) {
    Capsule k = encapsulate(key.kem);
    auto mine = KeyPair::make();
    Bytes dh = mine->agree(key.x), salt = randomBytes(32), wrapIv = randomBytes(12), iv = randomBytes(12), fileKey = randomBytes(32), magic = bytesOf("VSVLT4PQ");
    Bytes head = joined({&magic, &k.capsule, &mine->pub.x, &salt}), ikm = joined({&k.secret, &dh, &mine->pub.x, &key.x, &k.capsule});
    Bytes wrap = hkdfSha512(ikm, salt, BOX_INFO, 32), wrapped = Gcm::seal(wrap, wrapIv, fileKey, head);
    string meta = "{\"fileName\":\"file\",\"mimeType\":\"application/octet-stream\",\"size\":32}";
    // the length is rounded with Padme, as in every .vault
    while (true) { size_t n = 4 + meta.size() + 32; if (n % 8 == 0) break; meta.insert(meta.size() - 1, " "); }
    Bytes plain = {0, 0, uint8_t(meta.size() >> 8), uint8_t(meta.size())};
    plain.insert(plain.end(), meta.begin(), meta.end());
    plain.insert(plain.end(), secret.begin(), secret.end());
    Bytes sealed = Gcm::seal(fileKey, iv, plain, head);
    for (Bytes* b : {&dh, &ikm, &wrap, &fileKey, &plain, &k.secret}) wipe(*b);
    return joined({&head, &wrapIv, &wrapped, &iv, &sealed});
}

static Bytes openBox(const Bytes& box, const KeyPair& pair) {
    constexpr size_t HEAD = 8 + KEM_CAPSULE + 64, START = HEAD + 12 + 48 + 12;
    if (box.size() < START + 16 + 38 || string(box.begin(), box.begin() + 8) != "VSVLT4PQ") throw Error("format");
    auto part = [&](size_t from, size_t size) { return Bytes(box.begin() + long(from), box.begin() + long(from + size)); };
    Bytes capsule = part(8, KEM_CAPSULE), x = part(8 + KEM_CAPSULE, 32), salt = part(8 + KEM_CAPSULE + 32, 32), head = part(0, HEAD);
    Bytes kem = pair.decapsulate(capsule), dh = pair.agree(x), ikm = joined({&kem, &dh, &x, &pair.pub.x, &capsule});
    Bytes wrap = hkdfSha512(ikm, salt, BOX_INFO, 32), fileKey = Gcm::open(wrap, part(HEAD, 12), part(HEAD + 12, 48), head);
    Bytes plain = Gcm::open(fileKey, part(HEAD + 60, 12), part(START, box.size() - START), head);
    size_t meta = size_t(plain[0]) << 24 | size_t(plain[1]) << 16 | size_t(plain[2]) << 8 | plain[3];
    if (meta > 16384 || 4 + meta + 32 > plain.size()) throw Error("format");
    Json j = Json::parse(plain.begin() + 4, plain.begin() + 4 + long(meta), nullptr, false);
    if (!j.is_object() || !j.contains("size") || j["size"] != 32) throw Error("format");
    Bytes secret(plain.begin() + 4 + long(meta), plain.begin() + 4 + long(meta) + 32);
    for (Bytes* b : {&kem, &dh, &ikm, &wrap, &fileKey, &plain}) wipe(*b);
    return secret;
}

}  // namespace drop
