#include "transfer.h"

#include <unistd.h>

#include <algorithm>

namespace drop {

constexpr uint64_t WINDOW = 48000000;  // how much can be on its way without an answer

static string text(const Json& j, const char* key) { return j.contains(key) && j[key].is_string() ? j[key].get<string>() : string(); }
static bool flag(const Json& j, const char* key) { return j.contains(key) && j[key] == true; }
/** A whole number, not negative; otherwise the message is refused. */
static uint64_t number(const Json& j, const char* key) {
    if (!j.contains(key) || !j[key].is_number_unsigned() || j[key].get<uint64_t>() > (1ull << 53)) throw Error("format");
    return j[key].get<uint64_t>();
}

Transfers::Transfers(Net& net, Worker& worker, string cache) : net(net), worker(worker), cache(std::move(cache)) {
    removeAll(this->cache + "/work");  // what a closed app may have left there
    makeFolder(this->cache + "/work");
}

string Transfers::scratch() { return cache + "/work/" + hex(randomBytes(8)); }

TransferPtr Transfers::find(const string& peer, uint32_t id, bool out) {
    for (auto& t : list) if (t->id == id && t->out == out && t->peer == peer) return t;
    return nullptr;
}
PeerPtr Transfers::peerOf(const TransferPtr& t) {
    auto p = net.peers.find(t->peer);
    return p != net.peers.end() && p->second->open() ? p->second : nullptr;
}
TransferPtr Transfers::make(PeerPtr peer, bool out) {
    auto t = std::make_shared<Transfer>();
    t->out = out;
    t->peer = peer->id;
    t->who = peer->profile;
    t->number = ++numbers;
    list.insert(list.begin(), t);
    return t;
}

void Transfers::set(TransferPtr t, Transfer::State s) {
    if (t->ended()) return;
    t->state = s;
    changed(t);
}

void Transfers::end(TransferPtr t, Transfer::State state, const string& why) {
    if (t->ended()) return;
    t->turn++;
    t->running = false;
    t->speed = 0;
    t->why = why;
    t->reader = nullptr;
    t->hash = nullptr;
    t->writer = nullptr;
    if (!t->temp.empty()) { removeAll(t->temp); t->temp.clear(); }
    t->state = state;
    changed(t);
}

/** Takes a transfer out of the list. The files that have arrived stay where they are. */
void Transfers::remove(TransferPtr t) {
    if (!t->sealed.empty()) unlink(t->sealed.c_str());
    list.erase(std::remove(list.begin(), list.end(), t), list.end());
}

void Transfers::measure(TransferPtr t) {
    double now = nowMs();
    t->log.emplace_back(now, t->got);
    while (t->log.size() > 2 && now - t->log[0].first > 3000) t->log.erase(t->log.begin());
    if (now - t->log[0].first > 400) t->speed = double(t->got - t->log[0].second) / (now - t->log[0].first) * 1000;
    changed(t);
}

// ------------------------------------------------------------------------------------------- sending

TransferPtr Transfers::send(PeerPtr peer, Items items, const string& mode, const string& password, bool clean, const string& note) {
    uniquePaths(items);
    TransferPtr t = make(peer, true);
    Bytes r = randomBytes(4);
    t->id = uint32_t(r[0]) << 24 | uint32_t(r[1]) << 16 | uint32_t(r[2]) << 8 | r[3];
    t->items = t->source = items;
    t->mode = mode;
    t->password = password;
    t->clean = clean;
    t->note = cut(note, 500);
    t->total = drop::total(items);
    t->inside = int(items.size());
    changed(t);

    // photos are cleaned and the .vault is made away from the loop, in a folder of their own
    string folder = scratch(), one = baseName(items[0].path), top = split(items[0].path, '/')[0];
    bool many = items.size() > 1 || items[0].path.find('/') != string::npos;
    if (many) one = (std::all_of(items.begin(), items.end(), [&](const Item& x) { return startsWith(x.path, top + "/"); }) ? top : string("Vault Drop")) + ".zip";
    t->label = many ? "" : one;
    PublicKey key;
    if (mode == "pq") {
        try { if (!peer->profile.key.empty()) { key = PublicKey::read(peer->profile.key); t->own = true; } } catch (const Error&) { /* an old key: the one of this visit is used */ }
        if (!t->own) { key = peer->keys.theirs; t->keyId = key.id; }
    }
    if (mode == "direct" && !clean) { set(t, Transfer::Asking); offer(peer, t); return t; }
    t->temp = folder;
    auto ready = std::make_shared<Items>(items);
    Loop& loop = net.loop;
    bool own = t->own;
    worker.add(
        [this, ready, folder, clean, mode, password, key, one, many, own, t, &loop] {
            makeFolder(folder);
            Items& list = *ready;
            if (clean)
                for (size_t k = 0; k < list.size(); k++) {
                    string to = folder + "/photo-" + std::to_string(k);
                    if (cleanPhoto(list[k], to, list[k].size)) { list[k].from = to; list[k].time = 0; }
                }
            if (mode == "direct") return;
            if (drop::total(list) > MAX_VAULT) throw Error("big");
            auto last = std::make_shared<double>(0);
            auto tell = [this, t, last, &loop](double k) {
                if (k - *last < .02) return;
                *last = k;
                loop.post([this, t, k] { if (!t->ended()) { t->ready = k; changed(t); } });
            };
            Content c;
            c.name = one;
            c.type = many ? "application/zip" : list[0].type;
            c.size = many ? zipSize(list) : list[0].size;
            c.produce = [&](const Sink& out) {
                if (many) { zip(list, out, tell); return; }
                auto r = list[0].open();
                Bytes buf(1 << 20);
                for (uint64_t at = 0; at < c.size;) {
                    size_t n = r->read(at, buf.data(), buf.size());
                    if (!n) throw Error("read");
                    out(buf.data(), n);
                    at += n;
                    tell(double(at) / double(c.size));
                }
            };
            Item v;
            v.from = folder + "/sealed.vault";
            if (mode == "password") sealWithPassword(v.from, c, password);
            else sealForKey(v.from, c, key);
            v.path = (mode == "password" || own ? one : string("vault-drop")) + ".vault";  // the real name is inside
            v.size = v.open()->size();
            list = {v};
        },
        [this, ready, t](string error) {
            t->password.clear();
            if (t->ended()) return;
            if (!error.empty()) { end(t, Transfer::Failed, error); return; }
            t->items = *ready;
            t->total = drop::total(t->items);
            set(t, Transfer::Asking);
            if (auto p = peerOf(t)) offer(p, t);
        });
    return t;
}

void Transfers::offer(PeerPtr peer, TransferPtr t) {
    Json items = Json::array();
    for (const Item& x : t->items) items.push_back({x.path, x.size, x.type});
    peer->say({{"t", "offer"}, {"id", t->id}, {"mode", t->mode}, {"own", t->own}, {"keyId", t->keyId}, {"inside", t->mode == "direct" ? 0 : t->inside},
               {"note", t->note}, {"total", t->total}, {"items", items}});
}

/** From file i, at a certain point: the beginning, or where the other device had arrived. */
void Transfers::run(PeerPtr peer, TransferPtr t, size_t i, uint64_t at, uint64_t sum) {
    if (i > t->items.size() || (i < t->items.size() && at > t->items[i].size) || (i == t->items.size() && at)) { broke(peer, t, "order"); return; }
    uint64_t turn = ++t->turn;
    t->i = i;
    t->at = at;
    t->got = t->acked = t->sent = sum;
    t->log.clear();
    t->headed = false;
    t->reader = nullptr;
    t->hash = nullptr;
    set(t, t->hold ? Transfer::Paused : Transfer::Going);
    if (!at) { t->running = true; pump(t); return; }
    // the part already there has to be read again, for the final check
    auto hash = std::make_shared<Sha256>();
    Item item = t->items[i];
    worker.add(
        [hash, item, at] {
            auto r = item.open();
            Bytes buf(1 << 20);
            for (uint64_t p = 0; p < at;) {
                size_t n = r->read(p, buf.data(), size_t(std::min<uint64_t>(buf.size(), at - p)));
                if (!n) throw Error("read");
                hash->update(buf.data(), n);
                p += n;
            }
        },
        [this, t, turn, hash](string error) {
            if (t->turn != turn || t->ended()) return;
            if (!error.empty()) { if (auto p = peerOf(t)) broke(p, t, error); return; }
            t->hash = hash;
            t->running = true;
            pump(t);
        });
}

void Transfers::pumpSoon(TransferPtr t) {
    if (t->pumping) return;
    t->pumping = true;
    net.loop.post([this, t] { t->pumping = false; pump(t); });
}

/** Sends as much as there is room for, a little at a time, so that everything else goes on as well. */
void Transfers::pump(TransferPtr t) {
    PeerPtr peer = peerOf(t);
    if (!t->running || t->ended() || !peer) return;
    try {
        Bytes buf(peer->piece());
        for (int k = 0; k < 24; k++) {
            if (t->hold || t->sent - t->acked > WINDOW || peer->full()) return;  // got, room or hold start it again
            if (t->i == t->items.size()) { peer->say({{"t", "fin"}, {"id", t->id}}); t->running = false; return; }
            const Item& item = t->items[t->i];
            if (!t->headed) {
                t->reader = item.open();
                if (!t->hash) t->hash = std::make_shared<Sha256>();
                peer->say({{"t", "file"}, {"id", t->id}, {"i", t->i}, {"at", t->at}});
                t->headed = true;
            }
            if (t->at < item.size) {
                size_t n = t->reader->read(t->at, buf.data(), size_t(std::min<uint64_t>(buf.size(), item.size - t->at)));
                if (!n) throw Error("read");
                t->hash->update(buf.data(), n);
                peer->data(t->id, buf.data(), n);
                t->at += n;
                t->sent += n;
            }
            if (t->at == item.size) {
                peer->say({{"t", "end"}, {"id", t->id}, {"i", t->i}, {"sha", t->hash->hexDigest()}});
                t->hash = nullptr;
                t->reader = nullptr;
                t->headed = false;
                t->i++;
                t->at = 0;
            }
        }
        pumpSoon(t);
    } catch (const Error& e) {
        if (e.code() == "offline") return;  // the line has dropped: lost() arrives by itself
        broke(peer, t, e.code());
    }
}

void Transfers::broke(PeerPtr peer, TransferPtr t, const string& why) {
    peer->say({{"t", "stop"}, {"id", t->id}, {"owner", t->out}, {"why", why}});
    end(t, Transfer::Failed, why);
}

void Transfers::room(PeerPtr peer) { for (auto& t : list) if (t->out && t->running && t->peer == peer->id) pumpSoon(t); }

// ----------------------------------------------------------------------------------------- receiving

void Transfers::offerArrived(PeerPtr peer, const Json& m) {
    uint64_t id = number(m, "id");
    if (id > 0xffffffffu) return;
    if (auto known = find(peer->id, uint32_t(id), false)) { if (known->live()) again(peer, known); return; }
    if (!m.contains("items") || !m["items"].is_array() || m["items"].empty() || m["items"].size() > 20000) return;
    if (std::count_if(list.begin(), list.end(), [&](const TransferPtr& t) { return t->state == Transfer::Offered && t->peer == peer->id; }) > 20) return;
    Items items;
    for (const Json& x : m["items"]) {
        if (!x.is_array() || x.size() < 2 || !x[0].is_string() || !x[1].is_number_unsigned() || x[1].get<uint64_t>() > (1ull << 53)) throw Error("format");
        Item it;
        it.path = x[0].get<string>();
        it.size = x[1].get<uint64_t>();
        if (x.size() > 2 && x[2].is_string()) it.type = cut(x[2].get<string>(), 120);
        items.push_back(it);
    }
    uniquePaths(items);
    uint64_t sum = 0;
    for (const Item& x : items) { sum += x.size; if (sum > (1ull << 53)) throw Error("format"); }
    TransferPtr t = make(peer, false);
    t->id = uint32_t(id);
    string mode = text(m, "mode");
    if (mode == "password" || mode == "pq") t->mode = mode;
    if (t->mode != "direct" && items.size() != 1) items.resize(1);
    t->own = flag(m, "own");
    t->keyId = cut(text(m, "keyId"), 100);
    t->inside = m.contains("inside") && m["inside"].is_number_unsigned() ? int(std::min<uint64_t>(m["inside"].get<uint64_t>(), 65000)) : 0;
    t->note = cut(text(m, "note"), 2000);
    t->items = std::move(items);
    t->total = drop::total(t->items);
    t->verified = peer->verified;
    t->state = Transfer::Offered;
    offered(t);
}

void Transfers::accept(TransferPtr t, const string& into) {
    PeerPtr peer = peerOf(t);
    if (t->state != Transfer::Offered || !peer) return;
    t->into = into;
    try {
        makeFolder(into);
        // the files are written beside their final place, and moved there only when everything has arrived whole
        t->temp = into + "/.vault-drop-" + hex(randomBytes(6));
        makeFolder(t->temp);
    } catch (const Error& e) { broke(peer, t, e.code()); return; }
    set(t, Transfer::Going);
    peer->say({{"t", "yes"}, {"id", t->id}, {"i", 0}, {"at", 0}, {"sum", 0}});
}

void Transfers::refuse(TransferPtr t) {
    if (auto p = peerOf(t)) p->say({{"t", "no"}, {"id", t->id}});
    end(t, Transfer::Refused);
}

/** After the line has come back: I have this much, go on from here. */
void Transfers::again(PeerPtr peer, TransferPtr t) {
    set(t, t->hold ? Transfer::Paused : Transfer::Going);
    t->log.clear();
    peer->say({{"t", "yes"}, {"id", t->id}, {"i", t->i}, {"at", t->at}, {"sum", t->got}});
}

void Transfers::data(PeerPtr peer, uint32_t id, const uint8_t* bytes, size_t n) {
    TransferPtr t = find(peer->id, id, false);
    if (!t || !t->writer || t->ended()) return;
    try {
        if (t->at + n > t->items[t->i].size) throw Error("altered");
        t->hash->update(bytes, n);
        t->writer->write(bytes, n);
        t->at += n;
        t->got += n;
        double now = nowMs();
        if (now - t->said > 200 || t->got == t->total) {
            t->said = now;
            peer->say({{"t", "got"}, {"id", id}, {"n", t->got}});
            measure(t);
        }
    } catch (const Error& e) { broke(peer, t, e.code()); }
}

void Transfers::message(PeerPtr peer, const Json& m) {
    string kind = text(m, "t");
    if (kind == "offer") { offerArrived(peer, m); return; }
    uint32_t id = uint32_t(number(m, "id"));
    if (kind == "yes" || kind == "no" || kind == "got" || kind == "all") {
        TransferPtr t = find(peer->id, id, true);
        if (!t || t->ended()) return;
        if (kind == "no") end(t, Transfer::Refused);
        else if (kind == "all") { if (t->got != t->total && t->sent != t->total) return; t->got = t->total; end(t, Transfer::Done); }
        else if (kind == "got") {
            uint64_t n = number(m, "n");
            if (n < t->got || n > t->total) return;
            t->got = t->acked = n;
            measure(t);
            if (t->running) pumpSoon(t);
        } else if (t->state != Transfer::Preparing) {
            uint64_t i = number(m, "i"), at = number(m, "at"), sum = number(m, "sum");
            if (sum <= t->total) run(peer, t, size_t(i), at, sum);
        }
        return;
    }
    if (kind == "file" || kind == "end" || kind == "fin") {
        TransferPtr t = find(peer->id, id, false);
        if (t && kind == "fin" && (t->state == Transfer::Done || t->finishing)) { peer->say({{"t", "all"}, {"id", id}}); return; }
        if (!t || t->temp.empty() || t->ended()) return;
        try {
            if (kind == "fin") { if (t->i != t->items.size()) throw Error("order"); finish(peer, t); return; }
            if (number(m, "i") != t->i || t->i >= t->items.size()) throw Error("order");
            const Item& item = t->items[t->i];
            if (kind == "file") {
                if (number(m, "at") != t->at) throw Error("order");
                if (t->writer) return;  // going on after the line has come back
                string path = t->temp + "/" + item.path;
                makeFolder(path.substr(0, path.rfind('/')));
                t->writer = std::make_shared<Writer>(path);
                t->hash = std::make_shared<Sha256>();
            } else {
                if (!t->writer || t->at != item.size || !same(t->hash->hexDigest(), text(m, "sha"))) throw Error("altered");
                t->writer->close();
                t->writer = nullptr;
                t->hash = nullptr;
                t->i++;
                t->at = 0;
            }
        } catch (const Error& e) { broke(peer, t, e.code()); }
        return;
    }
    if (kind == "stop") {
        TransferPtr t = find(peer->id, id, !flag(m, "owner"));
        if (!t || t->ended()) return;
        t->byOther = true;
        string why = cut(text(m, "why"), 20);
        end(t, why.empty() ? Transfer::Stopped : Transfer::Failed, why);
    }
    if (kind == "hold") {
        TransferPtr t = find(peer->id, id, !flag(m, "owner"));
        if (t && !t->ended()) { t->held = flag(m, "on"); pause(t); }
        // it ended while the line was down, and the other device does not know yet
        else if (t && t->state == Transfer::Done && flag(m, "owner")) peer->say({{"t", "all"}, {"id", id}});
        else peer->say({{"t", "stop"}, {"id", id}, {"owner", !flag(m, "owner")}});
    }
}

void Transfers::finish(PeerPtr peer, TransferPtr t) {
    peer->say({{"t", "all"}, {"id", t->id}});
    t->got = t->total;
    t->finishing = true;
    if (t->mode != "pq" || t->own) { store(t); return; }
    // closed with the key of this visit: it opens by itself
    auto key = net.pairs.find(t->keyId);
    if (key == net.pairs.end()) { end(t, Transfer::Failed, "key"); return; }
    auto pair = key->second;
    auto o = std::make_shared<Opened>();
    string vault = t->temp + "/" + t->items[0].path, plain = scratch(), keep = scratch();
    worker.add([=] { *o = openWithKey(vault, t->temp + "/.open", *pair); if (rename(vault.c_str(), keep.c_str()) != 0) unlink(vault.c_str()); },
        [this, t, o, keep](string error) {
            if (t->ended()) { unlink(keep.c_str()); return; }
            if (!error.empty()) { end(t, Transfer::Failed, error == "space" ? error : "altered"); return; }
            rename((t->temp + "/.open").c_str(), (t->temp + "/" + o->name).c_str());
            Item x;
            x.path = o->name;
            x.type = o->type;
            x.size = o->size;
            t->items = {x};
            if (exists(keep)) t->sealed = keep;
            t->opened = true;
            store(t);
        });
}

/** Everything is whole: the files take their place, next to what is already there. */
void Transfers::store(TransferPtr t) {
    std::map<string, string> names;
    for (const Item& x : t->items) {
        string top = split(x.path, '/')[0];
        if (names.count(top)) continue;
        string name = freeName(t->into, top), to = t->into + "/" + name;
        if (rename((t->temp + "/" + top).c_str(), to.c_str()) != 0) { end(t, Transfer::Failed, "write"); return; }
        names[top] = name;
        t->saved.push_back(to);
    }
    for (Item& x : t->items) {
        string top = split(x.path, '/')[0];
        x.from = t->into + "/" + names[top] + x.path.substr(top.size());
    }
    end(t, Transfer::Done);
}

// ------------------------------------------------------------------------------- pausing and resuming

void Transfers::hold(TransferPtr t, bool on) {
    t->mine = on;
    if (auto p = peerOf(t)) p->say({{"t", "hold"}, {"id", t->id}, {"owner", t->out}, {"on", on}});
    pause(t);
}
void Transfers::pause(TransferPtr t) {
    t->hold = t->mine || t->held;
    t->log.clear();
    t->speed = 0;
    if (t->state == Transfer::Going || t->state == Transfer::Paused) set(t, t->hold ? Transfer::Paused : Transfer::Going);
    if (!t->hold && t->running) pumpSoon(t);
}
void Transfers::stop(TransferPtr t) {
    if (t->ended()) return;
    if (auto p = peerOf(t)) p->say({{"t", "stop"}, {"id", t->id}, {"owner", t->out}});
    end(t, Transfer::Stopped);
}

void Transfers::lost(PeerPtr peer) {
    for (auto& t : list)
        if (t->peer == peer->id && (t->state == Transfer::Going || t->state == Transfer::Paused)) { t->turn++; t->running = false; set(t, Transfer::Waiting); }
}
void Transfers::back(PeerPtr peer) {
    for (size_t k = list.size(); k-- > 0;) {
        TransferPtr t = list[k];
        if (t->peer != peer->id) continue;
        t->who = peer->profile;
        // a pause pressed while the line was dropping may be lost: it is said again
        if (t->state == Transfer::Waiting) peer->say({{"t", "hold"}, {"id", t->id}, {"owner", t->out}, {"on", t->mine}});
        if (!t->out && t->state == Transfer::Waiting) again(peer, t);
        else if (t->out && t->state == Transfer::Asking) offer(peer, t);
    }
}

}  // namespace drop
