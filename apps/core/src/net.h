// Finding the other devices and keeping a direct, encrypted connection with each of them. See PROTOCOL.md.
#pragma once
#include "crypto.h"

namespace rtc {
class WebSocket;
class PeerConnection;
class DataChannel;
}  // namespace rtc

namespace drop {

struct Secret { Bytes key; bool verified = false; };
using SecretPtr = std::shared_ptr<Secret>;

struct Profile { string name = "?"; int color = 0; string kind = "laptop"; bool vaultOnly = false; string key; };
Json toJson(const Profile& p);
Profile cleanProfile(const Json& j);
string cleanName(const string& name);
/** Addresses that can be on the same Wi-Fi: the others are not used, neither those of this device nor those of the other. */
bool nearby(const string& candidate);

struct Keys {
    Bytes out, in, transcript;
    SecretPtr remember;
    string code;  // the six digits
    std::shared_ptr<KeyPair> pair;
    PublicKey theirs;
    bool first = false;
};

/** The agreement on the keys: commitment, keys, two secrets. Any surprise throws. */
class Handshake {
public:
    Handshake(const string& me, const string& peer, std::function<void(const Json&)> send);
    void start();
    /** True when the keys are ready. */
    bool receive(const Json& m);
    Keys keys;

private:
    bool finish();
    std::function<void(const Json&)> send;
    string names, mine, nonce, commit;
    Bytes secret, box;
    bool heard2 = false, heard3 = false;
};

class Net;
class Door;

struct Peer : std::enable_shared_from_this<Peer> {
    enum State { Calling, Open, Lost };
    Peer(Net& net, string id) : net(net), id(std::move(id)) {}

    Net& net;
    const string id;
    State state = Calling;
    bool known = false;      // its profile has arrived at least once
    Profile profile;
    bool verified = false, askedMatch = false;
    double waved = -5000;
    string code;
    Keys keys;
    std::set<Door*> doors;
    std::vector<SecretPtr> old;
    int tries = 0;
    string why;

    bool open() const { return state == Open; }
    void say(const Json& m);
    /** Sends a piece of a file. False when the line is full: wait for `room`. */
    bool data(uint32_t transfer, const uint8_t* bytes, size_t n);
    bool full() const;
    size_t piece() const;

    void call();
    void check();
    void heard(const Json& data);
    void failed(const string& why = "");
    void close();
    uint64_t line = 0;       // changes at every new connection

private:
    friend class Net;
    void make(const string& n);
    void channel(std::shared_ptr<rtc::DataChannel> dc);
    void begin();
    void take(const Bytes& sealed);
    void textIn(const string& text);
    void message(const Json& m);
    void put(uint8_t kind, const uint8_t* head, size_t headSize, const uint8_t* bytes, size_t n);
    void shut();
    void set(State s);
    void signal(const Json& data);
    void candidate(const Json& c);
    void tellAddresses(double ms);
    void lookAgain(const string& n, int times);
    double patience() const;

    std::shared_ptr<rtc::PeerConnection> pc;
    std::shared_ptr<rtc::DataChannel> dc;
    std::unique_ptr<Handshake> shake;
    std::unique_ptr<Gcm> sealer, opener;
    uint64_t sent = 0, got = 0;
    string n;                       // number of this call
    bool told = false;              // the other description has arrived
    std::vector<Json> late, early;
    string earlyN;
    std::vector<Bytes> pending;     // encrypted messages that arrive while the keys are still being finished
    Bytes parts;
    uint64_t slow = 0, retry = 0, asking = 0, look = 0, tell = 0;
    std::vector<Json> mine;         // my addresses not told yet
    bool telling = false;
    std::vector<Json> addresses;    // those of the other device, to look them up again
    std::deque<double> calls;
    double began = 0, asked = -5000;
    bool answers = false, seen = false;
    bool gone = false;
};
using PeerPtr = std::shared_ptr<Peer>;

/** A line to the meeting point. It comes back by itself when the network drops. */
class Door {
public:
    Door(Net& net, string where);
    ~Door();
    void send(const Json& m);
    void again();
    bool ready = false;
    double since = 0;        // when this line was opened
    const string where;

private:
    void open();
    void closed(uint64_t turn);
    void ask(double ms);
    void beatSoon(uint64_t turn);
    Net& net;
    std::shared_ptr<rtc::WebSocket> ws;
    uint64_t turn = 0, timer = 0, beat = 0, late = 0;
    double wait = 300;
};

class Net {
public:
    struct Events {
        std::function<void(PeerPtr)> change, lost, gone;
        std::function<void(PeerPtr, bool same)> open;
        std::function<void(PeerPtr, const Json&)> message;
        std::function<void(PeerPtr, uint32_t, const uint8_t*, size_t)> data;
        std::function<void(PeerPtr)> room;
        std::function<void()> status;
    };
    Net(Loop& loop, string server, string origin, string certificates);
    ~Net();

    void near(bool on);
    void join(const string& code, const Bytes& secret);
    void leave();
    void tell();
    void block(PeerPtr p);
    void wake();
    void meetings();
    bool online() const;
    bool hidden() const { return lines().empty(); }  // no line to the server is wanted: only a code can connect
    bool trusts(const Bytes& key) const;

    Loop& loop;
    const string server, origin, certificates;
    Events on;
    std::function<Profile()> profile;
    std::function<std::vector<SecretPtr>()> trusted;
    string id, key;
    std::map<string, PeerPtr> peers;
    std::map<string, std::shared_ptr<KeyPair>> pairs;  // the keys of this visit, to open what was closed with them
    string roomCode;
    SecretPtr roomSecret;

private:
    friend class Door;
    friend struct Peer;
    void heard(const Json& m, Door* door);
    PeerPtr meet(const string& id, Door* door);
    void drop(PeerPtr p);
    void forget(std::unique_ptr<Door>& door);
    std::vector<SecretPtr> secrets(const Peer& p) const;
    std::vector<Door*> lines() const;
    std::unique_ptr<Door> nearDoor, codeDoor;
    std::map<string, std::unique_ptr<Door>> pairDoors;  // where verified devices meet
    std::map<string, std::vector<SecretPtr>> memory;
    std::set<string> blocked;
    std::shared_ptr<bool> alive = std::make_shared<bool>(true);
};

}  // namespace drop
