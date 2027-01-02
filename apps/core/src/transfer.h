// What travels between two devices: offers, files in order, checks, pauses, and going on after the line has dropped.
#pragma once
#include "files.h"
#include "net.h"

namespace drop {

constexpr uint64_t MAX_VAULT = 400000000;  // the website makes and opens the containers in memory

struct Transfer {
    enum State { Preparing, Asking, Offered, Going, Paused, Waiting, Done, Refused, Stopped, Failed };
    uint32_t id = 0;
    uint64_t number = 0;     // for the interface
    bool out = false;
    string peer, mode = "direct", keyId, note, why;
    Profile who;
    Items items;
    State state = Preparing;
    uint64_t total = 0, got = 0, acked = 0, sent = 0;
    int inside = 0;
    bool own = false, hold = false, mine = false, held = false, byOther = false, verified = false;
    double ready = 0, speed = 0;
    std::vector<std::pair<double, uint64_t>> log;

    // sending
    Items source;            // what was chosen, to try again
    string password, label;
    bool clean = false;
    size_t i = 0;
    uint64_t at = 0;
    uint64_t turn = 0;       // changes every time the sending starts or stops
    bool finishing = false, running = false, pumping = false, headed = false;
    std::shared_ptr<Reader> reader;
    std::shared_ptr<Sha256> hash;

    // receiving
    string temp, into;       // working folder, and the folder where the files end up
    std::shared_ptr<Writer> writer;
    std::vector<string> saved;
    string sealed;           // the container that opened by itself
    bool opened = false, opening = false, badPassword = false;
    string keyText;
    double said = 0;

    bool ended() const { return state >= Done; }
    bool live() const { return state == Going || state == Paused || state == Waiting; }
};
using TransferPtr = std::shared_ptr<Transfer>;

class Transfers {
public:
    Transfers(Net& net, Worker& worker, string cache);

    std::function<void(TransferPtr)> changed, offered;
    std::vector<TransferPtr> list;
    uint64_t next() { return ++numbers; }  // one count for everything in the list, so that it stays in order

    TransferPtr send(PeerPtr peer, Items items, const string& mode, const string& password, bool clean, const string& note);
    void accept(TransferPtr t, const string& into);
    void refuse(TransferPtr t);
    void hold(TransferPtr t, bool on);
    void stop(TransferPtr t);
    void end(TransferPtr t, Transfer::State state, const string& why = "");
    void remove(TransferPtr t);

    void data(PeerPtr peer, uint32_t id, const uint8_t* bytes, size_t n);
    void message(PeerPtr peer, const Json& m);
    void room(PeerPtr peer);
    void lost(PeerPtr peer);
    void back(PeerPtr peer);

private:
    TransferPtr find(const string& peer, uint32_t id, bool out);
    TransferPtr make(PeerPtr peer, bool out);
    PeerPtr peerOf(const TransferPtr& t);
    void set(TransferPtr t, Transfer::State s);
    void offer(PeerPtr peer, TransferPtr t);
    void offerArrived(PeerPtr peer, const Json& m);
    void run(PeerPtr peer, TransferPtr t, size_t i, uint64_t at, uint64_t sum);
    void pump(TransferPtr t);
    void pumpSoon(TransferPtr t);
    void again(PeerPtr peer, TransferPtr t);
    void pause(TransferPtr t);
    void measure(TransferPtr t);
    void broke(PeerPtr peer, TransferPtr t, const string& why);
    void finish(PeerPtr peer, TransferPtr t);
    void store(TransferPtr t);
    string scratch();
    Net& net;
    Worker& worker;
    string cache;
    uint64_t numbers = 0;
};

}  // namespace drop
