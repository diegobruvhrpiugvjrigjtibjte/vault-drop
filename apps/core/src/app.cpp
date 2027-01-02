#include "app.h"

#include <algorithm>
#include <cmath>

#include "../third_party/qrcodegen.hpp"

namespace drop {

static const char* ALPHABET = "23456789ABCDEFGHJKLMNPQRSTUVWXYZ";  // without 0, 1, I, O
static bool isCode(const string& s) { return s.size() == 6 && std::all_of(s.begin(), s.end(), [](char c) { return strchr(ALPHABET, c) != nullptr; }); }
static string spaced(const string& code) { return code.size() == 6 ? code.substr(0, 3) + " " + code.substr(3) : code; }
static string str(const Json& j, const char* key) { return j.is_object() && j.contains(key) && j[key].is_string() ? j[key].get<string>() : string(); }
static bool yes(const Json& j, const char* key) { return j.is_object() && j.contains(key) && j[key] == true; }
static uint64_t num(const Json& j, const char* key) { return j.is_object() && j.contains(key) && j[key].is_number_unsigned() ? j[key].get<uint64_t>() : 0; }
static bool isLink(const string& s) { return (startsWith(lower(s), "https://") || startsWith(lower(s), "http://")) && s.size() > 8 && s.find_first_of(" \n\r\t") == string::npos; }

static const char* NAMES_EN = "Lemon Comet Otter Maple Robin Saffron Harbour Pebble Juniper Falcon Cricket Coral Lantern Walnut Breeze Marble Heron Clover Ember Tundra Puffin Hazel Canyon Violet Badger Cedar Mango Willow Panda Nutmeg";
static const char* NAMES_IT = "Limone Cometa Lontra Acero Pettirosso Zafferano Porto Sassolino Ginepro Falco Grillo Corallo Lanterna Noce Brezza Marmo Airone Trifoglio Brace Tundra Pulcinella Nocciola Canyon Viola Tasso Cedro Mango Salice Panda Cannella";

// ---------------------------------------------------------------------------- pieces of a window

static Json words(const string& v, const char* tone = "", const char* icon = "") { return {{"k", "text"}, {"v", v}, {"tone", tone}, {"icon", icon}}; }
static Json button(const string& id, const string& label, const char* icon = "", const char* tone = "") { return {{"id", id}, {"label", label}, {"icon", icon}, {"tone", tone}}; }
/** A list of couples, in order (written as it is, the library would make an object of it). */
static Json pairs(std::initializer_list<std::pair<string, string>> all) { Json a = Json::array(); for (auto& x : all) a.push_back(Json::array({x.first, x.second})); return a; }
static Json row(std::initializer_list<Json> items) { return {{"k", "buttons"}, {"items", items}}; }
static Json toggle(const string& id, bool on, const char* icon, const string& label, const string& hint) { return {{"k", "toggle"}, {"id", id}, {"on", on}, {"icon", icon}, {"label", label}, {"hint", hint}}; }
static Json field(const string& id, const string& label, const string& value = "", const string& placeholder = "", int max = 200, bool area = false) {
    return {{"k", "field"}, {"id", id}, {"label", label}, {"v", value}, {"ph", placeholder}, {"max", max}, {"area", area}};
}

// --------------------------------------------------------------------------------- start and stop

App::App(const Setup& s, std::function<void(const string&)> event) : setup(s), event(std::move(event)) {
    makeFolder(setup.data);
    makeFolder(setup.cache);
    load();
    if (!pref("nameChosen", false) && str(prefs, "name").empty()) {
        Bytes r = randomBytes(2);
        auto list = split(it() ? NAMES_IT : NAMES_EN, ' ');
        prefs["name"] = list[r[0] % list.size()] + " " + std::to_string(10 + r[1] % 90);
        prefs["color"] = int(randomBytes(1)[0] % 8);
        save();
    }
    static const char roots[] = {
#include "roots.inc"
        , 0};
    string certificates = setup.data + "/roots.pem";
    writeFile(certificates, roots);

    loop.reset(new Loop);
    worker.reset(new Worker(*loop));
    loop->post([this, certificates] {
        net.reset(new Net(*loop, setup.server, setup.origin, certificates));
        net->profile = [this] { return me(); };
        net->trusted = [this] { return trusted; };
        transfers.reset(new Transfers(*net, *worker, setup.cache));
        transfers->changed = [this](TransferPtr t) { changed(t); };
        transfers->offered = [this](TransferPtr t) { offered(t); };
        net->on.change = [this](PeerPtr p) { show(p); };
        net->on.open = [this](PeerPtr p, bool same) {
            if (same) {
                bool live = std::any_of(transfers->list.begin(), transfers->list.end(), [&](const TransferPtr& t) { return t->peer == p->id && t->state == Transfer::Waiting; });
                transfers->back(p);
                if (live) toast(L(p->profile.name + " is back: the transfer goes on", p->profile.name + " è tornato: il trasferimento continua"));
            } else sound("in");
            if (!same && !later.empty() && sheets.empty()) { string text; text.swap(later); writeText(nullptr, text); }
            show(p);
        };
        net->on.lost = [this](PeerPtr p) { transfers->lost(p); };
        net->on.gone = [this](PeerPtr p) { gone(p); };
        net->on.message = [this](PeerPtr p, const Json& m) { message(p, m); };
        net->on.data = [this](PeerPtr p, uint32_t id, const uint8_t* b, size_t n) { transfers->data(p, id, b, n); };
        net->on.room = [this](PeerPtr p) { transfers->room(p); };
        net->on.status = [this] { changedSoon(); };
        showMe();
        net->near(pref("near", true));
        changedSoon();
    });
}

App::~App() {
    // the connections are closed on their own thread, then the threads stop
    std::mutex m;
    std::condition_variable done;
    bool closed = false;
    loop->post([&] {
        try {
            if (transfers) for (auto& t : transfers->list) if (!t->out && !t->ended() && !t->temp.empty()) removeAll(t->temp);
            net.reset();
        } catch (const std::exception&) { /* it is closing anyway */ }
        std::lock_guard<std::mutex> l(m);
        closed = true;
        done.notify_all();
    });
    { std::unique_lock<std::mutex> l(m); done.wait_for(l, std::chrono::seconds(3), [&] { return closed; }); }
    worker->stop();
    loop->stop();
}

// --------------------------------------------------------------------------------------- settings

template <class T> T App::pref(const char* key, T otherwise) const {
    try { return prefs.contains(key) ? prefs[key].get<T>() : otherwise; } catch (const std::exception&) { return otherwise; }
}
void App::setPref(const char* key, Json value) { prefs[key] = std::move(value); save(); }

void App::load() {
    try { prefs = Json::parse(readFile(setup.data + "/settings.json", 4000000)); } catch (const std::exception&) { prefs = Json::object(); }
    if (!prefs.is_object()) prefs = Json::object();
    language = str(prefs, "language");
    if (language != "it" && language != "en") language = "en";
    trustedInfo = prefs.value("trusted", Json::array());
    trusted.clear();
    Json good = Json::array();
    if (trustedInfo.is_array())
        for (const Json& x : trustedInfo) {
            try { Bytes k = unb64(str(x, "secret"), 64); if (k.size() == 32) { trusted.push_back(std::make_shared<Secret>(Secret{k, true})); good.push_back(x); } } catch (const Error&) { /* not readable */ }
        }
    trustedInfo = good;
}
void App::save() {
    prefs["trusted"] = trustedInfo;
    try { writeFile(setup.data + "/settings.json", dump(prefs)); } catch (const Error&) { /* the settings of this visit stay in memory */ }
}
Profile App::me() const {
    Profile p;
    p.name = cleanName(str(prefs, "name"));
    p.color = pref("color", 0) & 7;
    p.kind = setup.kind;
    p.vaultOnly = pref("vaultOnly", false);
    p.key = str(prefs, "key");
    return p;
}
string App::folder() const { string f = str(prefs, "folder"); return f.empty() || !setup.canChooseFolder ? setup.downloads : f; }

// ------------------------------------------------------------------------------------------ words

string App::count(size_t n, const char* en, const char* ens, const char* ita, const char* itas) const {
    return number(double(n), 0) + " " + (it() ? (n == 1 ? ita : itas) : (n == 1 ? en : ens));
}
string App::number(double n, int digits) const {
    char b[64];
    snprintf(b, sizeof b, "%.*f", digits, n);
    string s = b;
    if (s.find('.') != string::npos) { while (s.back() == '0') s.pop_back(); if (s.back() == '.') s.pop_back(); }
    size_t dot = s.find('.');
    string whole = s.substr(0, dot), rest = dot == string::npos ? "" : s.substr(dot + 1);
    for (int k = int(whole.size()) - 3; k > 0; k -= 3) whole.insert(size_t(k), it() ? "." : ",");
    return rest.empty() ? whole : whole + (it() ? "," : ".") + rest;
}
string App::size(uint64_t n) const {
    double v = double(n);
    if (n < 1000) return std::to_string(n) + " B";
    if (v < 1e6) return number(v / 1e3, v < 1e4 ? 1 : 0) + " KB";
    return v < 1e9 ? number(v / 1e6, 1) + " MB" : number(v / 1e9, 2) + " GB";
}
string App::duration(double seconds) const {
    long s = std::max(1l, std::lround(std::min(seconds, 1e7))), h = s / 3600, m = s / 60 % 60;
    if (h) return std::to_string(h) + " h " + std::to_string(m) + " min";
    if (m) return std::to_string(m) + " min" + (m < 10 && s % 60 ? " " + std::to_string(s % 60) + " s" : "");
    return std::to_string(s) + " s";
}
string App::whyText(const string& why) const {
    if (why == "big") return L("A .vault can hold up to 400 MB", "Un .vault può contenere fino a 400 MB");
    if (why == "read") return L("A file has been moved or changed", "Un file è stato spostato o modificato");
    if (why == "altered" || why == "auth") return L("The file arrived different: nothing was kept", "Il file è arrivato diverso: non è stato tenuto niente");
    if (why == "order") return L("The transfer broke off", "Il trasferimento si è interrotto");
    if (why == "space") return L("There is not enough space", "Non c’è abbastanza spazio");
    if (why == "write") return L("That folder cannot be written", "In quella cartella non si può scrivere");
    if (why == "gone") return L("The other device has gone", "L’altro dispositivo se n’è andato");
    if (why == "key") return L("The key of this visit is no longer here: have it sent again", "La chiave di questa visita non c’è più: fattelo rinviare");
    if (why == "zip") return L("Too many files for one container", "Troppi file per un solo contenitore");
    return L("It did not work", "Non ha funzionato");
}

// ----------------------------------------------------------------------------- towards the screen

void App::emit(Json e) { event(dump(e)); }
void App::toast(const string& text, bool bad) { emit({{"ev", "toast"}, {"text", text}, {"bad", bad}}); }
void App::sound(const char* kind) { if (pref("sound", true)) emit({{"ev", "sound"}, {"kind", kind}}); }
void App::away(const string& title, const string& body) { if (!visible && pref("bell", true)) emit({{"ev", "notify"}, {"title", title}, {"body", cut(body, 160)}}); }

/** The screen is written again at most twelve times a second. */
void App::changedSoon() {
    if (scheduled) return;
    scheduled = true;
    loop->later(std::max(0., 80 - (nowMs() - published)), [this] { scheduled = false; publish(); });
}
void App::publish() {
    published = nowMs();
    Json s = state();
    string now = dump(s);
    if (now == lastState) return;
    lastState = now;
    event(now);
}

Json App::state() {
    size_t n = opened().size(), shown = 0;
    bool far = false, trying = false;
    for (auto& e : net->peers) {
        if (e.second->known) { shown++; continue; }
        far = far || (e.second->state == Peer::Lost && std::any_of(e.second->doors.begin(), e.second->doors.end(), [](Door* d) { return !startsWith(d->where, "pair-"); }));
        trying = trying || e.second->state == Peer::Calling;
    }
    Json s = {{"ev", "state"}, {"lang", language}, {"theme", pref<string>("theme", "auto")}};
    s["status"] = !net->online() && !n ? Json{{"led", "wait"}, {"text", net->hidden() ? L("Hidden: connect with a code", "Nascosto: collegati con un codice") : L("Connecting…", "Mi collego…")}}
                                       : Json{{"led", "ok"}, {"text", n ? count(n, "device connected", "devices connected", "dispositivo collegato", "dispositivi collegati")
                                                                     : trying ? L("Device found, connecting…", "Trovato un dispositivo, mi collego…") : L("Looking for devices nearby", "Cerco dispositivi vicini")}};
    s["room"] = spaced(net->roomCode);
    bool phone = setup.kind != "laptop";
    s["hint"] = !n ? "" : !tray.empty() ? L("Tap the bubble of who should receive", "Tocca la bolla di chi deve ricevere")
                        : phone ? L("Tap a bubble to send something", "Tocca una bolla per inviare qualcosa") : L("Drag files onto a bubble, or click it", "Trascina i file su una bolla, o cliccala");
    if (n || shown) s["empty"] = nullptr;
    else s["empty"] = {{"title", L("Open Vault Drop on another device", "Apri Vault Drop su un altro dispositivo")},
                       {"text", L("The app, or drop.vaultsemplice.com in the browser, on the same Wi-Fi. Its bubble appears here by itself.", "L’app, oppure drop.vaultsemplice.com nel browser, sullo stesso Wi-Fi. La sua bolla appare qui da sola.")},
                       {"far", !far ? "" : L("There is a device, but the network does not let the two talk. Check that they are on the same Wi-Fi and not on the guest network, and turn off the VPN.",
                                             "C’è un dispositivo, ma la rete non lascia parlare i due. Controlla che siano sullo stesso Wi-Fi e non sulla rete ospiti, e spegni la VPN.")}};
    s["words"] = {{"files", L("Files", "File")}, {"folder", L("Folder", "Cartella")}, {"text", L("Text", "Testo")}, {"connect", L("Connect", "Collega")}, {"qr", L("Use a QR code", "Usa un codice QR")},
                  {"settings", L("Your name and settings", "Il tuo nome e le impostazioni")}, {"code", L("Code", "Codice")}, {"leave", L("Leave", "Esci")}, {"transfers", L("Transfers", "Trasferimenti")},
                  {"clear", L("Clear finished", "Togli i finiti")}, {"close", L("Close", "Chiudi")}, {"add", L("Add files", "Aggiungi file")}, {"empty", L("Empty", "Svuota")},
                  {"clean", L("Remove place and date from photos", "Togli luogo e data dalle foto")}, {"all", L("Send to everyone", "Invia a tutti")}, {"show", L("Show the password", "Mostra la password")},
                  {"password", L("Password, at least 10 characters", "Password, almeno 10 caratteri")}, {"back", L("Back", "Indietro")}};

    if (tray.empty()) s["tray"] = nullptr;
    else {
        uint64_t sum = total(tray);
        string mode = pref<string>("mode", "direct"), names;
        for (size_t k = 0; k < tray.size() && k < 3; k++) names += (k ? ", " : "") + baseName(tray[k].path);
        bool big = mode != "direct" && sum > MAX_VAULT;
        string why = big ? L("A .vault can hold up to 400 MB: choose the direct way for these files.", "Un .vault può contenere fino a 400 MB: per questi file scegli l’invio diretto.")
                   : mode == "password" ? L("The file is closed in a .vault before leaving, and stays closed on the other device until the password is typed. Tell the password by voice.",
                                            "Il file viene chiuso in un .vault prima di partire, e sull’altro dispositivo resta chiuso finché non si scrive la password. La password dilla a voce.")
                   : mode == "pq" ? L("Closed in a .vault for that device only, with ML-KEM-1024 and X25519. It opens by itself on arrival.", "Chiuso in un .vault solo per quel dispositivo, con ML-KEM-1024 e X25519. All’arrivo si apre da solo.")
                                  : L("Encrypted along the way. The files arrive ready to use.", "Cifrato durante il viaggio. I file arrivano pronti da usare.");
        s["tray"] = {{"title", tray.size() == 1 ? names : files(tray.size())}, {"sub", size(sum) + (tray.size() > 1 ? " · " + names + (tray.size() > 3 ? "…" : "") : "")}, {"mode", mode},
                     {"modes", pairs({{"direct", L("Direct", "Diretto")}, {"password", "Password"}, {"pq", "Post-quantum"}})}, {"why", why}, {"bad", big}, {"password", mode == "password"}, {"passwordBad", trayBad},
                     {"photos", std::any_of(tray.begin(), tray.end(), isPhoto)}, {"clean", pref("clean", false)}, {"all", n > 1}};
    }

    std::vector<std::pair<uint64_t, Json>> cards;
    size_t busy = 0;
    bool going = false;
    for (auto& t : transfers->list) { cards.emplace_back(t->number, card(t)); busy += t->live(); going = going || t->state == Transfer::Going; }
    for (auto& x : notes) cards.emplace_back(x.number, card(x));
    std::sort(cards.begin(), cards.end(), [](auto& a, auto& b) { return a.second["at"].template get<uint64_t>() > b.second["at"].template get<uint64_t>(); });
    s["cards"] = Json::array();
    for (auto& c : cards) s["cards"].push_back(c.second);
    s["busy"] = busy;
    s["awake"] = going;
    if (sheets.empty()) s["sheet"] = nullptr;
    else s["sheet"] = {{"id", sheets[0]->number}, {"name", sheets[0]->id}, {"version", sheets[0]->version}, {"title", sheets[0]->title}, {"parts", sheets[0]->parts}};
    return s;
}

string App::titleOf(const Transfer& t) const {
    if (t.out && !t.label.empty()) return t.label;
    const Items& x = t.out ? t.source : t.items;
    if (x.size() == 1) return baseName(x[0].path);
    string top = split(x[0].path, '/')[0];
    bool one = std::all_of(x.begin(), x.end(), [&](const Item& i) { return startsWith(i.path, top + "/"); });
    return one ? top : files(x.size());
}

Json App::card(const TransferPtr& p) {
    const Transfer& t = *p;
    bool done = t.state == Transfer::Done, in = !t.out, sealed = t.mode != "direct";
    bool closed = done && in && sealed && !t.opened && (t.mode == "password" || t.own);
    double part = t.state == Transfer::Preparing ? t.ready : t.total ? double(t.got) / double(t.total) : 1;
    Json c = {{"id", t.number}, {"at", t.number}, {"color", COLORS[size_t(t.who.color)]}, {"title", titleOf(t)}};
    c["sub"] = (t.out ? L("to ", "a ") : L("from ", "da ")) + t.who.name + (sealed ? " · .vault" : "");
    c["icon"] = done && !closed ? "check" : sealed && !t.opened ? "lock" : t.items.size() > 1 ? "folder-open" : "file";
    c["off"] = t.state == Transfer::Failed || t.state == Transfer::Refused || t.state == Transfer::Stopped;
    bool moving = t.live() || t.state == Transfer::Preparing || t.state == Transfer::Asking;
    c["bar"] = moving ? Json(part) : Json(nullptr);
    string percent = number(std::floor(part * 100), 0) + "%", gap = "   ", info;
    switch (t.state) {
        case Transfer::Preparing: info = sealed ? L("Encrypting…", "Cifro…") : L("Preparing…", "Preparo…"); break;
        case Transfer::Asking: info = L("Waiting for the answer", "Aspetto la risposta"); break;
        case Transfer::Offered: info = L("Waiting for you", "Aspetta te"); break;
        case Transfer::Going:
            info = percent + gap + size(t.got) + L(" of ", " di ") + size(t.total);
            if (t.speed > 0) info += gap + size(uint64_t(t.speed)) + "/s" + gap + duration(double(t.total - t.got) / t.speed) + L(" left", " rimasti");
            break;
        case Transfer::Paused: info = percent + gap + L("Paused", "In pausa"); break;
        case Transfer::Waiting: info = percent + gap + L("Line lost, it goes on by itself", "Linea caduta, riprende da solo"); break;
        case Transfer::Done: info = size(t.total) + gap + (t.out ? L("delivered", "consegnato") : L("saved in ", "salvato in ") + baseName(t.into)); break;
        case Transfer::Refused: info = L("Refused", "Rifiutato"); break;
        case Transfer::Stopped: info = L("Stopped", "Interrotto"); break;
        case Transfer::Failed: info = whyText(t.why); break;
    }
    c["info"] = info;
    c["bad"] = t.state == Transfer::Failed;
    Json small = Json::array(), acts = Json::array();
    if (t.state == Transfer::Going || t.state == Transfer::Paused) small.push_back({{"id", "hold"}, {"icon", t.hold ? "play" : "pause"}, {"label", t.hold ? L("Go on", "Continua") : L("Pause", "Pausa")}, {"off", t.held && !t.mine}});
    if (moving) small.push_back({{"id", "stop"}, {"icon", "xmark"}, {"label", L("Stop", "Interrompi")}});
    if (t.ended()) small.push_back({{"id", "clear"}, {"icon", "xmark"}, {"label", L("Remove from the list", "Togli dall’elenco")}});
    if (t.state == Transfer::Offered) acts.push_back(button("see", L("See", "Vedi"), "", "primary"));
    if (closed) {
        c["password"] = {{"ph", t.own ? L("Password of the key", "Password della chiave") : "Password"}, {"label", t.opening ? L("Opening…", "Apro…") : L("Open", "Apri")}, {"busy", t.opening},
                         {"why", t.badPassword ? L("It does not open: check the password.", "Non si apre: controlla la password.") : ""}};
        if (t.own) acts.push_back(button("key", t.keyText.empty() ? L("Private key", "Chiave privata") : L("Key loaded", "Chiave caricata"), "key"));
    }
    if (done && in) {
        if (t.saved.size() == 1 && !closed) acts.push_back(button("open", L("Open", "Apri"), "arrow-up-right-from-square", "primary"));
        acts.push_back(button("reveal", L("Show in the folder", "Mostra nella cartella"), "folder-open"));
        if (!t.sealed.empty()) acts.push_back(button("sealed", L("Keep the .vault too", "Tieni anche il .vault"), "lock"));
        if (t.items.size() == 1 && startsWith(t.items[0].type, "image/") && t.items[0].size < 40000000 && !closed) c["image"] = t.items[0].from;
    }
    if (t.out && (t.state == Transfer::Failed || t.state == Transfer::Refused || t.state == Transfer::Stopped) && t.mode != "password") acts.push_back(button("retry", L("Try again", "Riprova"), "rotate-right"));
    c["small"] = small;
    c["acts"] = acts;
    if (t.items.size() > 1) {
        Json list = Json::array();
        for (size_t k = 0; k < t.items.size() && k < 100; k++) list.push_back({t.items[k].path, size(t.items[k].size)});
        if (t.items.size() > 100) list.push_back({L("and ", "e altri ") + number(double(t.items.size() - 100), 0) + L(" more", ""), ""});
        c["names"] = list;
        c["namesTitle"] = L("See the files", "Vedi i file");
    }
    return c;
}

Json App::card(const Note& n) {
    bool link = isLink(trim(n.text));
    Json c = {{"id", n.number}, {"at", n.number}, {"color", COLORS[size_t(n.who.color)]}, {"title", link ? "Link" : L("Text", "Testo")}, {"sub", (n.out ? L("to ", "a ") : L("from ", "da ")) + n.who.name},
              {"icon", link ? "link" : "message"}, {"off", false}, {"bar", nullptr}, {"info", ""}, {"bad", false}, {"said", cut(n.text, 20000)}};
    c["small"] = {{{"id", "copy"}, {"icon", "copy"}, {"label", L("Copy", "Copia")}}, {{"id", "clear"}, {"icon", "xmark"}, {"label", L("Remove from the list", "Togli dall’elenco")}}};
    c["acts"] = link && !n.out ? Json::array({button("url", L("Open the link", "Apri il link"), "arrow-up-right-from-square")}) : Json::array();
    return c;
}

// ---------------------------------------------------------------------------------------- devices

PeerPtr App::peer(const string& id) const { auto p = net->peers.find(id); return p != net->peers.end() && p->second->open() ? p->second : nullptr; }
std::vector<PeerPtr> App::opened() const { std::vector<PeerPtr> v; if (net) for (auto& p : net->peers) if (p.second->open()) v.push_back(p.second); return v; }

void App::show(PeerPtr p) {
    if (p->known) {
        Sea::Label l{p->profile.name, p->profile.kind, "", "", false};
        if (!p->open()) l.note = L("reconnecting", "mi ricollego");
        else if (p->verified) { l.note = L("verified", "verificato"); l.noteIcon = "shield-halved"; l.good = true; }
        sea.add(p->id, p->profile.color, l);
        sea.fade(p->id, !p->open());
    }
    changedSoon();
}
void App::showMe() { Profile p = me(); sea.me(p.color, {p.name, p.kind, L("you", "tu"), "pen", false}); }

void App::gone(PeerPtr p) {
    transfers->lost(p);
    for (auto& t : transfers->list) {
        if (t->peer != p->id || t->ended()) continue;
        // it may come back: what was going on waits for a minute and a half
        loop->later(t->state == Transfer::Offered ? 0 : 90000, [this, t] { if (!t->ended() && !peer(t->peer) && (t->state == Transfer::Offered || t->state == Transfer::Waiting || t->state == Transfer::Asking)) transfers->end(t, Transfer::Failed, "gone"); });
    }
    dropSheets(p->id);
    sea.remove(p->id);
    changedSoon();
}

void App::message(PeerPtr p, const Json& m) {
    string t = str(m, "t"), name = p->profile.name;
    if (t == "text") {
        string text = str(m, "text");
        if (text.empty() || text.size() > 1000000) return;
        notes.push_back({transfers->next(), false, p->profile, text});
        if (notes.size() > 200) notes.erase(notes.begin());
        sea.poke(p->id);
        sea.poke("", .6);
        sound("in");
        away(name, text);
        changedSoon();
    } else if (t == "ask") { if (sheets.size() < 8) asked(p, m); }
    else if (t == "wave") {
        if (nowMs() - p->waved < 1500) return;
        p->waved = nowMs();
        sea.poke("", 1.4);
        sea.poke(p->id, 1.2);
        emit({{"ev", "wave"}});
        sound("ask");
        toast(L(name + " is pointing at this device", name + " sta indicando questo dispositivo"));
    } else if (t == "match") { if (!p->askedMatch && !net->trusts(p->keys.remember->key)) { p->askedMatch = true; verify(p); } }
    else transfers->message(p, m);
}

void App::trust(PeerPtr p) {
    SecretPtr s = p->keys.remember;
    if (!net->trusts(s->key)) {
        for (size_t k = trusted.size(); k-- > 0;) if (str(trustedInfo[k], "name") == p->profile.name) { trusted.erase(trusted.begin() + long(k)); trustedInfo.erase(k); }
        trusted.insert(trusted.begin(), std::make_shared<Secret>(Secret{s->key, true}));
        trustedInfo.insert(trustedInfo.begin(), Json{{"name", p->profile.name}, {"at", wallMs()}, {"secret", b64(s->key)}});
        while (trusted.size() > 30) { trusted.pop_back(); trustedInfo.erase(trustedInfo.size() - 1); }
        save();
        net->meetings();
    }
    p->verified = s->verified = true;
    show(p);
}

void App::newRoom() {
    string code;
    for (uint8_t b : randomBytes(6)) code += ALPHABET[b % 32];
    net->join(code, randomBytes(16));
}
string App::link() const { return setup.origin + "/app/?room=" + net->roomCode + "#k=" + url64(net->roomSecret->key); }

/** A link of Vault Drop (from the QR code), or only the six signs of the code. */
void App::openLink(const string& text) {
    string s = trim(text), code, key;
    size_t room = s.find("room=");
    if (room != string::npos) {
        code = upper(s.substr(room + 5, 6));
        size_t k = s.find("k=", s.find('#') == string::npos ? s.size() : s.find('#'));
        if (k != string::npos) key = s.substr(k + 2, 22);
    } else for (char c : upper(s)) if (isalnum(uint8_t(c))) code += c;
    Bytes secret;
    try { if (!key.empty()) secret = fromUrl64(key); } catch (const Error&) { secret.clear(); }
    if (!isCode(code) || (!key.empty() && secret.size() != 16)) { toast(L("This is not a code of Vault Drop", "Questo non è un codice di Vault Drop"), true); return; }
    if (code == net->roomCode && secret.empty()) return;
    net->join(code, secret);
    toast(L("Code " + spaced(code) + ": looking for the other device", "Codice " + spaced(code) + ": cerco l’altro dispositivo"));
}

// ------------------------------------------------------------------------------------------ files

/** Paths of this computer, or files of Android known by an address. */
void App::add(const Json& m) {
    auto items = std::make_shared<Items>();
    string to = str(m, "to"), mode = str(m, "mode");
    if (m.contains("items") && m["items"].is_array())
        for (const Json& x : m["items"]) {
            Item it;
            it.path = str(x, "path");
            it.from = str(x, "from");
            it.type = str(x, "type").empty() ? typeOf(it.path) : str(x, "type");
            it.size = num(x, "size");
            it.time = int64_t(num(x, "time"));
            if (!it.from.empty() && items->size() < 20000) items->push_back(it);
        }
    std::vector<string> paths;
    if (m.contains("paths") && m["paths"].is_array()) for (const Json& x : m["paths"]) if (x.is_string()) paths.push_back(slashes(x.get<string>()));
    worker->add([items, paths] { for (const string& p : paths) walk(p, *items); }, [this, items, to, mode](string) { addItems(*items, to, mode); });
}

void App::addItems(Items items, const string& to, const string& mode) {
    if (items.empty()) { toast(L("Nothing to read here", "Qui non c’è niente da leggere"), true); return; }
    PeerPtr p = to.empty() ? nullptr : peer(to);
    if (p && deliver({p}, items, false, mode)) return;
    tray.insert(tray.end(), items.begin(), items.end());
    changedSoon();
}

void App::clearTray() {
    tray.clear();
    std::fill(trayPassword.begin(), trayPassword.end(), '\0');
    trayPassword.clear();
    trayBad = false;
    emit({{"ev", "trayEmpty"}});
    changedSoon();
}

/** Sends what is in the tray, or the files just dropped on a bubble. */
bool App::deliver(std::vector<PeerPtr> to, Items items, bool fromTray, const string& force) {
    string base = force.empty() ? pref<string>("mode", "direct") : force;
    uint64_t sum = total(items);
    if (to.empty() || items.empty()) return false;
    if (base != "direct" && sum > MAX_VAULT) { toast(whyText("big"), true); return false; }
    if (base == "password" && letters(trayPassword) < MIN_PASSWORD) {
        if (!fromTray) return false;
        trayBad = true;
        toast(L("Write a password of at least 10 characters", "Scrivi una password di almeno 10 caratteri"), true);
        changedSoon();
        return false;
    }
    int sent = 0;
    for (auto& p : to) {
        string mode = base == "direct" && p->profile.vaultOnly ? "pq" : base;
        if (mode != "direct" && sum > MAX_VAULT) { toast(L(p->profile.name + " only accepts .vault files, up to 400 MB", p->profile.name + " accetta solo file .vault, fino a 400 MB"), true); continue; }
        transfers->send(p, items, mode, mode == "password" ? trayPassword : "", pref("clean", false) && std::any_of(items.begin(), items.end(), isPhoto), "");
        sea.toss(p->id);
        sent++;
    }
    if (sent) { sound("out"); if (fromTray) clearTray(); }
    return sent > 0;
}

void App::flow(const string& id) {
    uint64_t sum = 0, got = 0;
    double speed = 0;
    bool paused = true, out = true, live = false;
    for (auto& t : transfers->list) {
        if (t->peer != id || !t->live()) continue;
        if (!live) out = t->out;
        live = true;
        sum += t->total;
        got += t->got;
        speed += t->speed;
        paused = paused && t->state != Transfer::Going;
    }
    sea.flow(id, live, out, speed, paused, sum ? double(got) / double(sum) : 0);
}

void App::changed(TransferPtr t) {
    flow(t->peer);
    changedSoon();
    if (!t->ended() || !told.insert(t->number).second) return;
    auto o = offers.find(t->number);
    if (o != offers.end()) { if (auto s = o->second.lock()) close(s); offers.erase(t->number); }
    if (t->state == Transfer::Done) {
        sea.celebrate(t->out ? t->peer : "");
        if (!t->out) { sea.poke("", 1); emit({{"ev", "saved"}, {"paths", t->saved}}); }
        sound("done");
        away(t->out ? L("Delivered", "Consegnato") : L("Arrived", "Arrivato"), t->who.name + ": " + titleOf(*t));
    } else if (t->state == Transfer::Failed) sound("bad");
    else if (t->state == Transfer::Refused && t->out) toast(L(t->who.name + " refused", t->who.name + " ha rifiutato"), true);
}

void App::offered(TransferPtr t) {
    PeerPtr p = peer(t->peer);
    string name = t->who.name;
    if (pref("vaultOnly", false) && t->mode == "direct") {
        transfers->refuse(t);
        transfers->remove(t);
        toast(L(name + " tried to send files without a .vault: refused", name + " ha provato a inviare file senza .vault: rifiutati"));
        changedSoon();
        return;
    }
    sea.poke(t->peer);
    if (pref("auto", false) && p && p->verified) { transfers->accept(t, folder()); return; }
    size_t n = t->items.size();
    bool hidden = t->mode == "pq" && !t->own;
    string title = n == 1 ? L(name + " sends you a file", name + " ti invia un file") : L(name + " sends you files", name + " ti invia dei file");
    sound("ask");
    away(title, size(t->total));
    SheetPtr s = sheet("offer", title, t->peer);
    offers[t->number] = s;
    string what = hidden ? (t->inside == 1 ? L("A closed file", "Un file chiuso") : L(std::to_string(t->inside) + " files, closed", std::to_string(t->inside) + " file, chiusi")) : n == 1 ? t->items[0].path : files(n);
    s->parts.push_back({{"k", "file"}, {"icon", t->mode != "direct" ? "lock" : n == 1 ? "file" : "folder-open"}, {"color", COLORS[size_t(t->who.color)]}, {"title", what}, {"sub", size(t->total) + (t->mode == "direct" ? "" : " · .vault")}});
    if (n > 1) {
        Json list = Json::array();
        for (size_t k = 0; k < n && k < 6; k++) list.push_back({t->items[k].path, size(t->items[k].size)});
        if (n > 6) list.push_back({L("and " + std::to_string(n - 6) + " more", "e altri " + std::to_string(n - 6)), ""});
        s->parts.push_back({{"k", "names"}, {"items", list}});
    }
    if (!t->note.empty()) s->parts.push_back({{"k", "quote"}, {"v", t->note}});
    s->parts.push_back(words(t->mode == "password" ? L("To open it you need the password: ask the sender.", "Per aprirlo serve la password: chiedila a chi invia.")
                           : t->own ? L("Closed with your own key: it opens with your private key.", "Chiuso con la tua chiave: si apre con la tua chiave privata.")
                           : hidden ? L("Closed for this device only. It opens by itself when it arrives.", "Chiuso solo per questo dispositivo. Quando arriva si apre da solo.")
                           : p && p->verified ? L("The device is verified.", "Il dispositivo è verificato.") : L("Accept only if you were expecting it.", "Accetta solo se te lo aspettavi."), "hint"));
    s->parts.push_back(words(L("It will be in ", "Lo troverai in ") + baseName(folder()), "hint", "folder-open"));
    Json buttons = Json::array({button("no", L("Refuse", "Rifiuta"))});
    if (setup.canChooseFolder) buttons.push_back(button("other", L("Another folder", "Un’altra cartella"), "folder-open"));
    buttons.push_back(button("yes", L("Accept", "Accetta"), "", "primary"));
    s->parts.push_back({{"k", "buttons"}, {"items", buttons}});
    std::weak_ptr<Sheet> weak = s;
    s->on = [this, t, weak](const string& act, const Json& m) {
        if (act == "other") { emit({{"ev", "pick"}, {"what", "destination"}, {"to", std::to_string(t->number)}}); return; }
        if (act == "destination") transfers->accept(t, slashes(str(m, "path")));
        if (act == "no") transfers->refuse(t);
        if (act == "yes") transfers->accept(t, folder());
        if (auto s = weak.lock()) close(s);
    };
    changedSoon();
}

void App::cardAction(const string& act, uint64_t n, const Json& m) {
    for (size_t k = 0; k < notes.size(); k++) {
        if (notes[k].number != n) continue;
        if (act == "copy") { emit({{"ev", "copy"}, {"text", notes[k].text}}); toast(L("Copied", "Copiato")); }
        if (act == "url") emit({{"ev", "url"}, {"url", trim(notes[k].text)}});
        if (act == "clear") notes.erase(notes.begin() + long(k));
        changedSoon();
        return;
    }
    auto found = std::find_if(transfers->list.begin(), transfers->list.end(), [&](const TransferPtr& t) { return t->number == n; });
    if (found == transfers->list.end()) return;
    TransferPtr t = *found;
    if (act == "hold") transfers->hold(t, !t->mine);
    if (act == "stop") transfers->stop(t);
    if (act == "clear" && t->ended()) transfers->remove(t);
    if (act == "see") { auto o = offers.find(n); auto s = o == offers.end() ? nullptr : o->second.lock(); if (!s) offered(t); else { sheets.erase(std::remove(sheets.begin(), sheets.end(), s), sheets.end()); sheets.insert(sheets.begin(), s); } }
    if (act == "open" && !t->saved.empty()) emit({{"ev", "open"}, {"path", t->saved[0]}, {"type", t->items[0].type}});
    if (act == "reveal" && !t->saved.empty()) emit({{"ev", "reveal"}, {"path", t->saved[0]}});
    if (act == "key") emit({{"ev", "pick"}, {"what", "privateKey"}, {"to", std::to_string(n)}});
    if (act == "password") openVault(t, str(m, "value"));
    if (act == "retry") { if (PeerPtr p = peer(t->peer)) { Items items = t->source; transfers->send(p, items, t->mode, "", t->clean, t->note); sea.toss(p->id); transfers->remove(t); } else toast(L("The device is no longer connected", "Il dispositivo non è più collegato"), true); }
    if (act == "sealed" && !t->sealed.empty()) {
        string from = t->sealed, to = t->into + "/" + freeName(t->into, baseName(t->items[0].path) + ".vault");
        t->sealed.clear();
        auto saved = std::make_shared<string>(to);
        worker->add(
            [from, to] {
                Item x;
                x.from = from;
                auto r = x.open();
                Writer w(to);
                Bytes buf(1 << 20);
                for (uint64_t at = 0; size_t k = r->read(at, buf.data(), buf.size()); at += k) w.write(buf.data(), k);
                w.close();
                removeFile(from);
            },
            [this, saved](string error) { if (error.empty()) { emit({{"ev", "saved"}, {"paths", {*saved}}}); toast(L("Saved: ", "Salvato: ") + baseName(*saved)); } else toast(whyText(error), true); });
    }
    changedSoon();
}

/** The container stays where it is; what was inside is written beside it. */
void App::openVault(TransferPtr t, const string& password) {
    if (t->opening || t->saved.empty()) return;
    if (t->own && t->keyText.empty()) { emit({{"ev", "pick"}, {"what", "privateKey"}, {"to", std::to_string(t->number)}}); return; }
    t->opening = true;
    t->badPassword = false;
    string vault = t->saved[0], to = t->into + "/.vault-drop-" + hex(randomBytes(6)), key = t->keyText;
    bool own = t->own;
    auto o = std::make_shared<Opened>();
    worker->add([=] { *o = own ? openWithKey(vault, to, *KeyPair::unlock(key, password)) : openWithPassword(vault, to, password); },
        [this, t, o, to](string error) {
            t->opening = false;
            changedSoon();
            if (error == "badKey" || error == "oldKey") { t->keyText.clear(); toast(L("This is not the private key of this file", "Questa non è la chiave privata di questo file"), true); return; }
            if (!error.empty()) { t->badPassword = error == "unlock"; if (!t->badPassword) toast(error == "expired" ? L("This .vault has expired", "Questo .vault è scaduto") : whyText(error), true); sound("bad"); return; }
            string path = t->into + "/" + freeName(t->into, o->name);
            if (!moveTo(to, path)) { removeFile(to); toast(whyText("write"), true); return; }
            markReceived(path);
            Item x;
            x.path = baseName(path);
            x.from = path;
            x.type = o->type;
            x.size = o->size;
            t->items = {x};
            t->saved = {path};
            t->opened = true;
            sea.poke("", .8);
            sound("done");
            emit({{"ev", "saved"}, {"paths", t->saved}});
        });
    changedSoon();
}

void App::keyChosen(const Json& m) {
    string text = str(m, "text"), to = str(m, "to"), what = str(m, "what");
    if (text.empty()) try { text = readFile(slashes(str(m, "path")), 60000); } catch (const Error&) { toast(L("The file cannot be read", "Il file non si legge"), true); return; }
    if (what == "publicKey") {
        try { setPref("key", PublicKey::read(trim(text)).text()); toast(L("Key loaded", "Chiave caricata")); net->tell(); if (!sheets.empty() && sheets[0]->id == "settings") { close(sheets[0]); settings(); } }
        catch (const Error& e) {
            toast(e.code() == "oldKey" ? L("This key is of an older kind (ML-KEM-768): create a new one with Simple Vault", "Questa chiave è di un tipo vecchio (ML-KEM-768): creane una nuova con Vault Semplice")
                                       : L("This is not a Simple Vault public key", "Questa non è una chiave pubblica di Vault Semplice"), true);
        }
    } else
        for (auto& t : transfers->list) if (std::to_string(t->number) == to) { t->keyText = text; t->badPassword = false; }
    changedSoon();
}

// --------------------------------------------------------------------------- windows over the sea

App::SheetPtr App::sheet(const string& id, const string& title, const string& peer) {
    auto s = std::make_shared<Sheet>();
    s->id = id;
    s->title = title;
    s->peer = peer;
    s->number = ++numbers;
    sheets.push_back(s);
    changedSoon();
    return s;
}
void App::close(SheetPtr s) {
    auto at = std::find(sheets.begin(), sheets.end(), s);
    if (at == sheets.end()) return;
    sheets.erase(at);
    if (s->closed) s->closed();
    changedSoon();
}
void App::dropSheets(const string& peer) { auto all = sheets; for (auto& s : all) if (s->peer == peer) close(s); }

void App::person(PeerPtr p) {
    SheetPtr s = sheet("person", p->profile.name, p->id);
    s->parts.push_back(p->verified ? words(L("Verified: nobody is in the middle", "Verificato: nessuno è in mezzo"), "good", "shield-halved") : words(L("Connected directly, with encryption", "Collegato direttamente, con la cifratura"), "hint"));
    s->parts.push_back({{"k", "grid"}, {"items", {button("files", L("Send files", "Invia file"), "file"), button("folder", L("Send a folder", "Invia una cartella"), "folder-open"), button("text", L("Send text", "Invia un testo"), "message"),
                                                  button("ask", L("Ask for a file", "Chiedi un file"), "hand"), button("wave", L("Make it move", "Fallo muovere"), "bullhorn"),
                                                  button("verify", p->verified ? L("See the digits", "Vedi le cifre") : L("Verify", "Verifica"), "shield-halved")}}});
    s->parts.push_back(row({button("block", L("Block this device", "Blocca questo dispositivo"), "ban", "bad")}));
    std::weak_ptr<Sheet> weak = s;
    s->on = [this, p, weak](const string& act, const Json&) {
        if (auto s = weak.lock()) close(s);
        if (!p->open()) return;
        string name = p->profile.name;
        if (act == "files" || act == "folder") emit({{"ev", "pick"}, {"what", act}, {"to", p->id}, {"mode", ""}});
        if (act == "text") writeText(p);
        if (act == "ask") askFile(p);
        if (act == "wave") { p->say({{"t", "wave"}}); sea.poke(p->id); toast(L("The screen of " + name + " is moving now: check that it is the right one", "Lo schermo di " + name + " ora si muove: controlla che sia quello giusto")); }
        if (act == "verify") verify(p);
        if (act == "block") { net->block(p); toast(L(name + " is blocked until you close the app", name + " è bloccato finché non chiudi l’app")); }
    };
}

void App::sendText(const std::vector<PeerPtr>& to, const string& text) {
    for (auto& x : to) { x->say({{"t", "text"}, {"text", text}}); notes.push_back({transfers->next(), true, x->profile, text}); sea.toss(x->id); }
    sound("out");
    changedSoon();
}

void App::writeText(PeerPtr p, const string& text) {
    auto list = opened();
    if (!p && list.empty() && !trim(text).empty()) { later = text; toast(L("The text is ready: it opens when a device connects", "Il testo è pronto: si apre quando si collega un dispositivo")); return; }
    if (!p && list.empty()) { toast(L("No device connected yet", "Nessun dispositivo collegato per ora"), true); return; }
    SheetPtr s = sheet("text", p ? L("Text for ", "Testo per ") + p->profile.name : L("Send text", "Invia un testo"), p ? p->id : "");
    s->parts.push_back(field("text", L("Text, link or code", "Testo, link o codice"), text, "", 200000, true));
    if (!p) {
        Json options = Json::array();
        if (list.size() > 1) options.push_back({"", L("Everyone", "Tutti")});
        for (auto& x : list) options.push_back({x->id, x->profile.name});
        s->parts.push_back({{"k", "select"}, {"id", "who"}, {"label", L("To", "A")}, {"options", options}, {"v", options[0][0]}});
    }
    s->parts.push_back(row({button("go", L("Send", "Invia"), "paper-plane", "primary")}));
    std::weak_ptr<Sheet> weak = s;
    s->on = [this, p, weak](const string& act, const Json& m) {
        string v = str(m["values"], "text"), who = p ? p->id : str(m["values"], "who");
        if (act != "go" || trim(v).empty()) return;
        std::vector<PeerPtr> to;
        if (who.empty()) to = opened(); else if (PeerPtr x = peer(who)) to.push_back(x);
        if (to.empty()) { toast(L("The device is no longer connected", "Il dispositivo non è più collegato"), true); return; }
        sendText(to, v);
        if (auto s = weak.lock()) close(s);
    };
}

void App::askFile(PeerPtr p) {
    string name = p->profile.name;
    SheetPtr s = sheet("ask", L("Ask " + name + " for a file", "Chiedi un file a " + name), p->id);
    s->parts.push_back(field("note", L("What do you need?", "Che cosa ti serve?"), "", L("The signed contract", "Il contratto firmato")));
    s->parts.push_back(toggle("seal", true, "lock", L("Have it encrypted in a .vault", "Fattelo cifrare in un .vault"), L("Closed on their device for yours only, with ML-KEM-1024", "Chiuso sul suo dispositivo solo per il tuo, con ML-KEM-1024")));
    s->parts.push_back(row({button("go", L("Ask", "Chiedi"), "", "primary")}));
    std::weak_ptr<Sheet> weak = s;
    auto seal = std::make_shared<bool>(true);
    s->on = [this, p, weak, seal, name](const string& act, const Json& m) {
        if (act == "seal") *seal = yes(m, "on");
        if (act != "go") return;
        if (p->open()) { p->say({{"t", "ask"}, {"note", cut(trim(str(m["values"], "note")), 800)}, {"seal", *seal}}); toast(L("Asked. Now " + name + " chooses the file", "Richiesta inviata. Ora " + name + " sceglie il file")); }
        if (auto s = weak.lock()) close(s);
    };
}

void App::asked(PeerPtr p, const Json& m) {
    string text = cut(str(m, "note"), 800), title = L(p->profile.name + " asks you for a file", p->profile.name + " ti chiede un file");
    bool seal = yes(m, "seal");
    sound("ask");
    away(title, text);
    SheetPtr s = sheet("asked", title, p->id);
    if (!text.empty()) s->parts.push_back({{"k", "quote"}, {"v", text}});
    s->parts.push_back(words(seal ? L("It will be closed in a .vault before leaving: only that device can open it.", "Prima di partire verrà chiuso in un .vault: può aprirlo solo quel dispositivo.")
                                  : L("It travels encrypted, directly to that device.", "Viaggia cifrato, direttamente verso quel dispositivo."), "hint"));
    s->parts.push_back(row({button("close", L("Not now", "Non ora")), button("go", L("Choose the file", "Scegli il file"), "file", "primary")}));
    std::weak_ptr<Sheet> weak = s;
    s->on = [this, p, weak, seal](const string& act, const Json&) {
        if (auto s = weak.lock()) close(s);
        if (act == "go") emit({{"ev", "pick"}, {"what", "files"}, {"to", p->id}, {"mode", seal ? "pq" : "direct"}});
    };
}

void App::verify(PeerPtr p) {
    string name = p->profile.name;
    SheetPtr s = sheet("verify", L("Compare the digits", "Confronta le cifre"), p->id);
    s->parts.push_back(words(L("Look at the screen of " + name + ", or call and ask. If the six digits are the same, nobody is in the middle.", "Guarda lo schermo di " + name + ", oppure chiama e chiedi. Se le sei cifre sono uguali, nessuno è in mezzo.")));
    s->parts.push_back({{"k", "digits"}, {"v", spaced(p->code)}});
    s->parts.push_back(row({button("no", L("They are different", "Sono diverse")), button("yes", L("They are the same", "Sono uguali"), "", "primary")}));
    s->parts.push_back(words(L("If you both confirm, the two devices recognise each other next time as well.", "Se confermate tutti e due, i due dispositivi si riconoscono anche la prossima volta."), "hint"));
    std::weak_ptr<Sheet> weak = s;
    s->on = [this, p, weak, name](const string& act, const Json&) {
        if (auto s = weak.lock()) close(s);
        if (act == "yes" && p->open()) {
            trust(p);
            if (!p->askedMatch) p->say({{"t", "match"}});
            toast(L(name + " is verified", name + " è verificato"));
        }
        if (act == "no") {
            net->block(p);
            SheetPtr w = sheet("closed", L("Disconnected", "Collegamento chiuso"));
            w->parts.push_back(words(L("The digits must always be the same. If they are not, someone could be in the middle, or you compared two other devices. Nothing else will be sent to that device. Connect again with the QR code, which checks by itself.",
                                       "Le cifre devono essere sempre uguali. Se non lo sono, qualcuno potrebbe essere in mezzo, oppure hai confrontato altri due dispositivi. A quel dispositivo non verrà inviato altro. Ricollegati con il codice QR, che fa il controllo da solo.")));
        }
    };
}

void App::connect() {
    if (!net->roomSecret) newRoom();
    auto qr = qrcodegen::QrCode::encodeText(link().c_str(), qrcodegen::QrCode::Ecc::LOW);
    string cells;
    for (int y = 0; y < qr.getSize(); y++) for (int x = 0; x < qr.getSize(); x++) cells += qr.getModule(x, y) ? '1' : '0';
    SheetPtr s = sheet("connect", L("Connect a device", "Collega un dispositivo"));
    s->parts.push_back({{"k", "qr"}, {"size", qr.getSize()}, {"cells", cells}, {"label", L("QR code with the link", "Codice QR con il link")}});
    s->parts.push_back(words(L("1. Put both devices on the same Wi-Fi.\n2. Frame the code with the camera of the other device.\n3. The bubble appears here, already verified.",
                               "1. Metti i due dispositivi sullo stesso Wi-Fi.\n2. Inquadra il codice con la fotocamera dell’altro dispositivo.\n3. La bolla appare qui, già verificata.")));
    s->parts.push_back({{"k", "code"}, {"label", L("Or open drop.vaultsemplice.com and type", "Oppure apri drop.vaultsemplice.com e scrivi")}, {"v", spaced(net->roomCode)}});
    s->parts.push_back(row({button("copy", L("Copy the link", "Copia il link"), "copy"), button("new", L("New code", "Nuovo codice"), "rotate-right")}));
    s->parts.push_back(field("code", L("Do you have a code or a link from another device?", "Hai un codice o un link da un altro dispositivo?"), "", "ABC 234"));
    s->parts.push_back(row({button("go", L("Connect", "Collega"), "", "primary")}));
    std::weak_ptr<Sheet> weak = s;
    s->on = [this, weak](const string& act, const Json& m) {
        auto s = weak.lock();
        if (act == "copy") { emit({{"ev", "copy"}, {"text", link()}}); toast(L("Copied", "Copiato")); }
        if (act == "new") { net->leave(); newRoom(); if (s) close(s); connect(); }
        if (act == "go" && !trim(str(m["values"], "code")).empty()) { if (s) close(s); openLink(str(m["values"], "code")); }
    };
    // the window closes by itself when somebody arrives
    std::set<string> before;
    for (auto& p : opened()) before.insert(p->id);
    auto look = std::make_shared<std::function<void()>>();
    std::weak_ptr<std::function<void()>> again = look;
    *look = [this, weak, before, again] {
        auto s = weak.lock();
        if (!s) return;
        for (auto& p : opened()) if (!before.count(p->id)) { close(s); return; }
        if (auto f = again.lock()) { auto keep = f; loop->later(300, [keep] { (*keep)(); }); }
    };
    loop->later(300, [look] { (*look)(); });
}

void App::settings() {
    SheetPtr s = sheet("settings", L("You", "Tu"));
    auto& p = s->parts;
    p.push_back(field("name", L("Name that the others see", "Nome che vedono gli altri"), str(prefs, "name"), "", 32));
    p.push_back({{"k", "colors"}, {"id", "color"}, {"label", L("Colour of the bubble", "Colore della bolla")}, {"v", pref("color", 0)}, {"colors", COLORS}});
    p.push_back({{"k", "select"}, {"id", "language"}, {"label", L("Language", "Lingua")}, {"options", pairs({{"en", "English"}, {"it", "Italiano"}})}, {"v", language}, {"live", true}});
    p.push_back({{"k", "select"}, {"id", "theme"}, {"label", L("Appearance", "Aspetto")}, {"options", pairs({{"auto", L("As the system", "Come il sistema")}, {"light", L("Light", "Chiaro")}, {"dark", L("Dark", "Scuro")}})}, {"v", pref<string>("theme", "auto")}, {"live", true}});
    p.push_back(toggle("near", pref("near", true), "wifi", L("Visible to devices nearby", "Visibile ai dispositivi vicini"), L("If it is off, only who has your code finds you", "Se è spento, ti trova solo chi ha il tuo codice")));
    p.push_back(toggle("vaultOnly", pref("vaultOnly", false), "lock", L("Receive only .vault files", "Ricevi solo file .vault"), L("The others encrypt before sending, by themselves", "Gli altri cifrano prima di inviare, in automatico")));
    p.push_back(toggle("auto", pref("auto", false), "shield-halved", L("Accept from verified devices", "Accetta dai dispositivi verificati"), L("Without asking every time", "Senza chiedere ogni volta")));
    p.push_back(toggle("sound", pref("sound", true), "volume-high", L("Sounds", "Suoni"), L("Short, made by the app", "Brevi, creati dall’app")));
    p.push_back(toggle("bell", pref("bell", true), "bell", L("Notifications", "Notifiche"), L("When the window is not in front", "Quando la finestra non è in primo piano")));
    p.push_back({{"k", "title"}, {"v", L("Where the files go", "Dove vanno i file")}});
    p.push_back(words(shown(folder()), "hint", "folder-open"));
    if (setup.canChooseFolder) p.push_back(row({button("folder", L("Choose another folder", "Scegli un’altra cartella"), "folder-open")}));
    p.push_back({{"k", "title"}, {"v", L("Your Simple Vault public key", "La tua chiave pubblica di Vault Semplice")}});
    p.push_back(words(L("If you load it, the post-quantum .vault files sent to you are closed with your own key and open only with your private key, in all the Simple Vault apps.",
                        "Se la carichi, i .vault post-quantum inviati a te vengono chiusi con la tua chiave e si aprono solo con la tua chiave privata, in tutte le app di Vault Semplice."), "hint"));
    bool key = !str(prefs, "key").empty();
    p.push_back(key ? row({button("key", L("Key loaded: change it", "Chiave caricata: cambiala"), "key"), button("nokey", L("Remove", "Togli"), "", "bad")}) : row({button("key", L("Load the key", "Carica la chiave"), "key")}));
    p.push_back({{"k", "title"}, {"v", L("Devices that recognise you", "Dispositivi che ti riconoscono") + " (" + std::to_string(trusted.size()) + ")"}});
    if (trusted.empty()) p.push_back(words(L("None yet. Verify a device to add it.", "Ancora nessuno. Verifica un dispositivo per aggiungerlo."), "hint"));
    for (size_t k = 0; k < trusted.size(); k++) p.push_back({{"k", "line"}, {"v", str(trustedInfo[k], "name")}, {"id", "forget-" + std::to_string(k)}, {"label", L("Forget", "Dimentica")}});
    p.push_back(words("Vault Drop " VAULT_DROP_VERSION " · drop.vaultsemplice.com", "hint"));
    std::weak_ptr<Sheet> weak = s;
    s->on = [this, weak](const string& act, const Json& m) {
        auto s = weak.lock();
        auto again = [&] { if (s) close(s); settings(); };
        if (act == "name") { string v = cleanName(str(m, "value")); if (v != "?") { setPref("name", v); showMe(); } }
        else if (act == "color") { setPref("color", int(num(m, "value") & 7)); showMe(); sea.poke("", .7); }
        else if (act == "language") { language = str(m, "value") == "it" ? "it" : "en"; setPref("language", language); showMe(); for (auto& e : net->peers) show(e.second); again(); }
        else if (act == "theme") { setPref("theme", str(m, "value")); changedSoon(); }
        else if (act == "near") { setPref("near", yes(m, "on")); net->near(yes(m, "on")); changedSoon(); }
        else if (act == "vaultOnly" || act == "auto" || act == "sound" || act == "bell") { setPref(act.c_str(), yes(m, "on")); if (act == "sound") sound("in"); if (act == "bell" && yes(m, "on")) emit({{"ev", "allowNotify"}}); }
        else if (act == "folder") emit({{"ev", "pick"}, {"what", "home"}, {"to", ""}});
        else if (act == "key") emit({{"ev", "pick"}, {"what", "publicKey"}, {"to", ""}});
        else if (act == "nokey") { setPref("key", ""); again(); }
        else if (startsWith(act, "forget-")) {
            size_t k = size_t(atoi(act.c_str() + 7));
            if (k < trusted.size()) { trusted.erase(trusted.begin() + long(k)); trustedInfo.erase(k); save(); net->meetings(); }
            again();
        }
    };
    s->closed = [this] { net->tell(); };
}

// ------------------------------------------------------------------------------- from the screen

void App::command(const string& json) {
    loop->post([this, json] {
        Json m = Json::parse(json, nullptr, false);
        if (m.is_object() && net) run(m);
    });
}

void App::run(const Json& m) {
    string what = str(m, "do");
    if (what == "tap") {
        string id = str(m, "id");
        if (id == "me") { settings(); return; }
        PeerPtr p = peer(id);
        if (!p) return;
        if (tray.empty()) person(p); else deliver({p}, tray, true);
    } else if (what == "add") add(m);
    else if (what == "connect") connect();
    else if (what == "settings") settings();
    else if (what == "text") writeText(nullptr, str(m, "text"));
    else if (what == "link") openLink(str(m, "link"));
    else if (what == "leave") net->leave();
    else if (what == "everyone") deliver(opened(), tray, true);
    else if (what == "mode") { string v = str(m, "value"); if (v == "direct" || v == "password" || v == "pq") setPref("mode", v); trayBad = false; }
    else if (what == "trayPassword") { trayPassword = str(m, "value"); trayBad = false; }
    else if (what == "clean") setPref("clean", yes(m, "on"));
    else if (what == "emptyTray") clearTray();
    else if (what == "card") cardAction(str(m, "act"), num(m, "id"), m);
    else if (what == "clearFinished") { auto all = transfers->list; for (auto& t : all) if (t->ended()) transfers->remove(t); notes.clear(); }
    else if (what == "sheet") {
        if (sheets.empty() || sheets[0]->number != num(m, "id")) return;
        SheetPtr s = sheets[0];
        if (str(m, "act") == "close") { close(s); return; }
        auto on = s->on;  // the window may close while it works
        if (on) { Json x = m; if (!x.contains("values")) x["values"] = Json::object(); on(str(m, "act"), x); }
    } else if (what == "destination") {
        for (auto& t : transfers->list) if (std::to_string(t->number) == str(m, "to")) { auto o = offers.find(t->number); if (o != offers.end()) if (auto s = o->second.lock()) { auto on = s->on; on("destination", m); return; } }
    } else if (what == "home") { if (!str(m, "path").empty()) { setPref("folder", slashes(str(m, "path"))); if (!sheets.empty() && sheets[0]->id == "settings") { close(sheets[0]); settings(); } } }
    else if (what == "key") keyChosen(m);
    else if (what == "visible") { visible = yes(m, "on"); if (visible) net->wake(); }
    else if (what == "wake") net->wake();
    else if (what == "resend") lastState.clear();
    changedSoon();
}

// ----------------------------------------------------------------------------------------- sounds

Bytes soundWave(const string& kind) {
    static const std::map<string, std::vector<std::pair<double, double>>> tunes = {
        {"in", {{520, 0}, {780, .09}}}, {"out", {{420, 0}}}, {"done", {{660, 0}, {880, .08}, {1320, .16}}}, {"ask", {{587, 0}, {880, .12}, {587, .3}, {880, .42}}}, {"bad", {{240, 0}}}};
    auto t = tunes.find(kind);
    if (t == tunes.end()) return {};
    const int rate = 44100;
    std::vector<double> wave(size_t((t->second.back().second + .32) * rate));
    for (auto& n : t->second) {
        double phase = 0;
        for (int i = 0; i < int(.3 * rate); i++) {
            double s = double(i) / rate, f = s < .05 ? n.first * .7 * std::pow(1 / .7, s / .05) : n.first;
            double loud = s < .012 ? .09 * s / .012 : .09 * std::pow(.0001 / .09, std::min(1., (s - .012) / .268));
            phase += 2 * 3.14159265358979 * f / rate;
            size_t at = size_t(n.second * rate) + size_t(i);
            if (at < wave.size()) wave[at] += std::sin(phase) * loud;
        }
    }
    Bytes b;
    auto u32 = [&](uint32_t v) { for (int i = 0; i < 4; i++) b.push_back(uint8_t(v >> 8 * i)); };
    auto u16 = [&](uint32_t v) { b.push_back(uint8_t(v)); b.push_back(uint8_t(v >> 8)); };
    auto tag = [&](const char* s) { b.insert(b.end(), s, s + 4); };
    uint32_t bytes = uint32_t(wave.size() * 2);
    tag("RIFF"); u32(36 + bytes); tag("WAVE"); tag("fmt "); u32(16); u16(1); u16(1); u32(rate); u32(rate * 2); u16(2); u16(16); tag("data"); u32(bytes);
    for (double v : wave) u16(uint16_t(int16_t(std::max(-1., std::min(1., v * 2.2)) * 32767)));
    return b;
}

}  // namespace drop
