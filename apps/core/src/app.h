// The application: what the person does, what the screen has to show. The three interfaces (macOS, Linux, Android)
// only draw the state written here and send back what is pressed. See apps/README.md.
#pragma once
#include "sea.h"
#include "transfer.h"

namespace drop {

struct Setup {
    string data;       // settings
    string cache;      // work in progress, emptied at every start
    string downloads;  // where what arrives is kept
    string kind = "laptop";
    string language;   // of the system; English when it is neither English nor Italian
    string server = "wss://drop.vaultsemplice.com", origin = "https://drop.vaultsemplice.com";
    bool canChooseFolder = true;
};

class App {
public:
    App(const Setup& setup, std::function<void(const string&)> event);
    ~App();
    void command(const string& json);  // from any thread
    Sea sea;

private:
    struct Sheet {
        string id, title, peer;
        Json parts = Json::array();
        std::map<string, string> values;
        std::function<void(const string& act, const Json& m)> on;
        std::function<void()> closed;
        uint64_t number = 0;
        int version = 0;
    };
    using SheetPtr = std::shared_ptr<Sheet>;
    struct Note { uint64_t number; bool out; Profile who; string text; };

    // words
    bool it() const { return language == "it"; }
    string L(const string& en, const string& ita) const { return it() ? ita : en; }
    string count(size_t n, const char* en, const char* ens, const char* ita, const char* itas) const;
    string files(size_t n) const { return count(n, "file", "files", "file", "file"); }
    string size(uint64_t n) const;
    string number(double n, int digits) const;
    string duration(double seconds) const;
    string whyText(const string& why) const;
    string titleOf(const Transfer& t) const;

    // settings
    void load();
    void save();
    Profile me() const;
    template <class T> T pref(const char* key, T otherwise) const;
    void setPref(const char* key, Json value);

    // what happens
    void run(const Json& m);
    void emit(Json event);
    void toast(const string& text, bool bad = false);
    void sound(const char* kind);
    void away(const string& title, const string& body);
    void changedSoon();
    void publish();
    Json state();
    Json card(const TransferPtr& t);
    Json card(const Note& n);

    // devices
    std::vector<PeerPtr> opened() const;
    PeerPtr peer(const string& id) const;
    void show(PeerPtr p);
    void showMe();
    void gone(PeerPtr p);
    void message(PeerPtr p, const Json& m);
    void trust(PeerPtr p);
    void newRoom();
    string link() const;
    void openLink(const string& link);

    // files
    void add(const Json& m);
    void addItems(Items items, const string& to, const string& mode);
    bool deliver(std::vector<PeerPtr> to, Items items, bool tray, const string& force = "");
    void clearTray();
    void offered(TransferPtr t);
    void changed(TransferPtr t);
    void flow(const string& peer);
    void cardAction(const string& act, uint64_t number, const Json& m);
    void openVault(TransferPtr t, const string& password);
    void keyChosen(const Json& m);
    string folder() const;

    // windows over the sea
    SheetPtr sheet(const string& id, const string& title, const string& peer = "");
    void close(SheetPtr s);
    void dropSheets(const string& peer);
    void refresh(SheetPtr s) { s->version++; changedSoon(); }
    void person(PeerPtr p);
    void writeText(PeerPtr p, const string& text = "");
    string later;  // a text shared by another app before a device was there
    void askFile(PeerPtr p);
    void asked(PeerPtr p, const Json& m);
    void verify(PeerPtr p);
    void connect();
    void settings();
    void sendText(const std::vector<PeerPtr>& to, const string& text);

    Setup setup;
    std::function<void(const string&)> event;
    string language = "en";
    Json prefs = Json::object();
    std::vector<SecretPtr> trusted;
    Json trustedInfo = Json::array();
    Items tray;
    string trayPassword;
    bool trayBad = false;
    std::vector<Note> notes;
    std::vector<SheetPtr> sheets;  // the first one is on the screen, the others wait
    std::map<uint64_t, std::weak_ptr<Sheet>> offers;
    std::set<uint64_t> told;
    uint64_t numbers = 1000000;
    bool scheduled = false, visible = true;
    double published = 0;
    string lastState;

    std::unique_ptr<Loop> loop;
    std::unique_ptr<Worker> worker;
    std::unique_ptr<Net> net;
    std::unique_ptr<Transfers> transfers;
};

/** A short sound made on the spot: a WAV file, 16 bit, one channel. */
Bytes soundWave(const string& kind);

}  // namespace drop
