// Tests of the core without a network.  core-test <work folder> <samples folder> [files to seal for the website]
#ifndef _WIN32
#include <unistd.h>
#endif

#ifdef __APPLE__
#include <CoreFoundation/CoreFoundation.h>
#endif
#include <cmath>
#include <iostream>

#include "app.h"

using namespace drop;

static int good = 0, bad = 0;
static void is(bool ok, const string& what) { ok ? good++ : bad++; std::cout << (ok ? "  ok   " : "  NO   ") << what << std::endl; }
template <class F> static string why(F f) { try { f(); return ""; } catch (const std::exception& e) { return e.what(); } }
static Bytes fromHex(const string& s) { Bytes b; for (size_t i = 0; i < s.size(); i += 2) b.push_back(uint8_t(strtol(s.substr(i, 2).c_str(), nullptr, 16))); return b; }
static string hashOf(const string& path) { Sha256 h; Item i; i.from = path; auto r = i.open(); Bytes b(1 << 16); for (uint64_t at = 0; size_t n = r->read(at, b.data(), b.size()); at += n) h.update(b.data(), n); return h.hexDigest(); }

static int all(int argc, char** argv) {
    string dir = slashes(argv[1]), samples = slashes(argv[2]);
    removeAll(dir);
    makeFolder(dir);

    std::cout << "Cryptography\n";
    is(hex(sha256(string("abc"))) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", "SHA-256");
    is(hex(hmacSha256(bytesOf("key"), bytesOf("The quick brown fox jumps over the lazy dog"))) == "f7bc83f430538424b13298e6aa6fb143ef4d59a14946175997479dbc2d1a3cd8", "HMAC-SHA-256");
    is(hex(Gcm::seal(Bytes(32), Bytes(12), Bytes(16))) == "cea7403d4d606b6e074ec5d3baf39d18d0d1c8a799996bf0265b98b5d48ab919", "AES-256-GCM, sample 14 of NIST");
    auto a = KeyPair::make(), b = KeyPair::make();
    Capsule c = encapsulate(a->pub.kem);
    is(a->decapsulate(c.capsule) == c.secret && b->decapsulate(c.capsule) != c.secret, "ML-KEM-1024: only the right key finds the secret");
    is(a->agree(b->pub.x) == b->agree(a->pub.x), "X25519");
    is(!why([&] { a->agree(Bytes(32)); }).empty(), "X25519 refuses an empty key");
    is(PublicKey::read(a->pub.text()).id == a->pub.id, ".vspub written and read again");
    for (const char* junk : {"", "{", "{}", "[1]", "{\"kemPublicKey\":5}"}) is(!why([&] { PublicKey::read(junk); }).empty(), string("a key made of ") + (*junk ? junk : "nothing") + " is refused");

    std::cout << "Names and files\n";
    is(cleanPath("../../etc/passwd") == "etc/passwd" || cleanPath("../../etc/passwd").find("..") == string::npos, "a path cannot leave the folder: " + cleanPath("../../etc/passwd"));
    for (const char* p : {"/abs/file", "a\\..\\..\\b", "C:\\x\\y", "a/./b", "....//x", "\x01nul", "a//b", "", "con.txt", ".hidden"}) {
        string q = cleanPath(p);
        is(!q.empty() && q[0] != '/' && ("/" + q + "/").find("/../") == string::npos && q.find('\\') == string::npos, string("path: ") + p + " -> " + q);
    }
    Items twice(3);
    for (auto& i : twice) i.path = "a/b.txt";
    uniquePaths(twice);
    is(twice[0].path != twice[1].path && twice[1].path != twice[2].path, "equal names: " + twice[1].path + ", " + twice[2].path);
    makeFolder(dir + "/src/Folder è/sub");
    writeFile(dir + "/src/Folder è/one.txt", "one");
    writeFile(dir + "/src/Folder è/sub/two.txt", string(300000, 'x'));
#ifndef _WIN32
    symlink("/etc/hosts", (dir + "/src/Folder è/link").c_str());
#endif
    Items all;
    walk(dir + "/src/Folder è", all);
    string names;
    for (auto& i : all) names += i.path + " ";
    is(all.size() == 2 && names.find("Folder è/sub/two.txt") != string::npos, "a folder: " + names);
    uint64_t written = 0;
    { Writer w(dir + "/out.zip"); zip(all, [&](const uint8_t* d, size_t n) { w.write(d, n); written += n; }, [](double) {}); w.close(); }
    is(written == zipSize(all), "ZIP of the size announced");
#ifdef _WIN32
    is(system(("tar -xOf \"" + shown(dir + "/out.zip") + "\" > nul").c_str()) == 0, "ZIP opened by Windows");
    makeFolder(dir + "/links/real");
    writeFile(dir + "/links/real/one.txt", "one");
    system(("mklink /J \"" + shown(dir + "/links/back") + "\" \"" + shown(dir + "/links") + "\" > nul").c_str());
    Items once;
    walk(dir + "/links", once);
    is(exists(dir + "/links/back") && once.size() == 1, "a link to a folder is not followed");
    removeAll(dir + "/links/back");
    is(!exists(dir + "/links/back") && exists(dir + "/links/real/one.txt"), "a link is removed, and not what it leads to");
    string deep = dir;  // longer than the 260 characters of the old programs
    for (int i = 0; i < 12; i++) deep += "/a folder with a long name " + std::to_string(i);
    makeFolder(deep);
    writeFile(deep + "/file è.txt", "deep");
    Items far;
    walk(shown(dir) + "\\a folder with a long name 0", far);
    is(deep.size() > 300 && far.size() == 1 && readFile(far[0].from, 10) == "deep", "a path of " + std::to_string(deep.size()) + " characters");
    is(moveTo(deep + "/file è.txt", deep + "/other.txt") && exists(deep + "/other.txt") && !exists(deep + "/file è.txt"), "another name");
    markReceived(deep + "/other.txt");
    is(readFile(deep + "/other.txt:Zone.Identifier", 100).find("ZoneId=3") != string::npos && readFile(deep + "/other.txt", 10) == "deep", "a received file is marked");
    removeAll(dir + "/a folder with a long name 0");
    is(!exists(dir + "/a folder with a long name 0"), "a deep folder is removed");
#else
    is(system(("/usr/bin/unzip -tq '" + dir + "/out.zip' > /dev/null").c_str()) == 0, "ZIP opened by unzip");
#endif

    std::cout << "Containers\n";
    Bytes content = randomBytes(3000000);
    { Writer w(dir + "/plain.bin"); w.write(content.data(), content.size()); w.close(); }
    string plain = hashOf(dir + "/plain.bin");
    Content what{"plain.bin", "application/octet-stream", content.size(), [&](const Sink& s) { s(content.data(), 1000001); s(content.data() + 1000001, content.size() - 1000001); }};
    sealWithPassword(dir + "/pw.vault", what, "Parola-prova-1!");
    sealForKey(dir + "/key.vault", what, a->pub);
    is(vaultKind(dir + "/pw.vault") == "password" && vaultKind(dir + "/key.vault") != "password", "kinds: " + vaultKind(dir + "/pw.vault") + ", " + vaultKind(dir + "/key.vault"));
    is(openWithPassword(dir + "/pw.vault", dir + "/pw.out", "Parola-prova-1!").name == "plain.bin" && hashOf(dir + "/pw.out") == plain, "closed and opened with the password");
    is(openWithKey(dir + "/key.vault", dir + "/key.out", *a).size == content.size() && hashOf(dir + "/key.out") == plain, "closed and opened with the key");
    is(why([&] { openWithPassword(dir + "/pw.vault", dir + "/no", "Parola-prova-2!"); }) == "unlock" && !exists(dir + "/no"), "wrong password: refused, nothing left behind");
    is(!why([&] { openWithKey(dir + "/key.vault", dir + "/no", *b); }).empty() && !exists(dir + "/no"), "another key: refused");
    string body = readFile(dir + "/pw.vault", 9000000);
    int opened = 0;
    for (size_t at : {size_t(0), size_t(9), size_t(40), body.size() / 2, body.size() - 1}) {
        string x = body;
        x[at] = char(x[at] ^ 1);
        writeFile(dir + "/bad.vault", x);
        opened += why([&] { openWithPassword(dir + "/bad.vault", dir + "/no", "Parola-prova-1!"); }).empty();
    }
    writeFile(dir + "/bad.vault", body.substr(0, body.size() - 20));
    opened += why([&] { openWithPassword(dir + "/bad.vault", dir + "/no", "Parola-prova-1!"); }).empty();
    is(opened == 0 && !exists(dir + "/no"), "one bit changed or the end missing: never opened");

    std::cout << "Samples shared by all the Simple Vault apps\n";
    string word = "Vettore-Prova-2026!";
#ifdef __APPLE__
    normalize = [](const string& t) {
        CFStringRef c = CFStringCreateWithCString(nullptr, t.c_str(), kCFStringEncodingUTF8);
        CFMutableStringRef m = CFStringCreateMutableCopy(nullptr, 0, c);
        CFStringNormalize(m, kCFStringNormalizationFormC);
        char out[1024];
        CFStringGetCString(m, out, sizeof out, kCFStringEncodingUTF8);
        CFRelease(m); CFRelease(c);
        return string(out);
    };
#endif
    for (const char* n : {"pw-v4-standard", "pw-v4-massima", "pw-v4-nfd"}) {
        Opened o;
        Json all = Json::parse(readFile(samples + "/manifest.json", 1000000));
        string pass = word, plainHash = all["plaintextSha256"];
        for (const Json& x : all["entries"]) if (x["file"] == string(n) + ".vault") pass = x["password"];
        string e = why([&] { o = openWithPassword(samples + "/" + n + ".vault", dir + "/" + n, pass); if (hashOf(dir + "/" + n) != plainHash) throw Error("different content"); });
        is(e.empty() && o.size > 0, string(n) + ": " + (e.empty() ? o.name + ", " + std::to_string(o.size) + " bytes" : e));
    }
    Opened o;
    string e = why([&] { o = openWithKey(samples + "/pq4.vault", dir + "/pq4", *KeyPair::unlock(readFile(samples + "/hyb.vspriv", 100000), word)); });
    is(e.empty(), "pq4 with hyb.vspriv: " + (e.empty() ? o.name : e));
    is(why([&] { KeyPair::unlock(readFile(samples + "/hyb.vspriv", 100000), "sbagliata-1234"); }) == "unlock", "private key with a wrong password: refused");

    std::cout << "Handshake\n";
    for (int kind = 0; kind < 4; kind++) {
        // 0 normal, 1 a commitment that is not kept, 2 a changed capsule, 3 nonsense
        std::deque<Json> toA, toB;
        Handshake A("aaaa", "bbbb", [&](const Json& m) { toB.push_back(m); }), B("bbbb", "aaaa", [&](const Json& m) { toA.push_back(m); });
        bool ra = false, rb = false;
        string error = why([&] {
            A.start(); B.start();
            int step = 0;
            while (!toA.empty() || !toB.empty()) {
                if (!toB.empty()) {
                    Json m = toB.front(); toB.pop_front(); step++;
                    if (kind == 1 && step == 2) { Handshake other("aaaa", "bbbb", [&](const Json& x) { if (x != m) m = x; }); other.start(); }
                    if (kind == 2 && step == 3) for (auto& x : m.items()) if (x.value().is_string() && x.value().get<string>().size() > 500) { string s = x.value(); s[100] = s[100] == 'A' ? 'B' : 'A'; x.value() = s; }
                    if (kind == 3 && step == 2) m = {{"t", "h2"}, {"x", 5}};
                    rb = B.receive(m) || rb;
                }
                if (!toA.empty()) { Json m = toA.front(); toA.pop_front(); ra = A.receive(m) || ra; }
            }
        });
        bool agreed = ra && rb && A.keys.out == B.keys.in && A.keys.in == B.keys.out && A.keys.code == B.keys.code && A.keys.code.size() == 6;
        is(kind == 0 ? agreed && error.empty() : !agreed, kind == 0 ? "two devices, same keys and digits " + A.keys.code + error : "tampered (" + std::to_string(kind) + "): no common keys " + error);
    }

    std::cout << "Addresses\n";
    auto host = [](const string& h, const string& typ) { return "candidate:1 1 udp 2113937151 " + h + " 50000 typ " + typ + " generation 0"; };
    bool right = true;
    for (const char* h : {"192.168.1.7", "10.0.0.3", "172.20.10.2", "169.254.3.4", "fd12:3456::1", "fe80::1", "4fa1c1e5-0b0d-4c6e-9d5e-0a1b2c3d4e5f.local"}) right = right && nearby(host(h, "host")) && !nearby(host(h, "srflx"));
    for (const char* h : {"8.8.8.8", "172.32.0.1", "127.0.0.1", "999.168.1.1", "2001:db8::1", "::1", "printer.local", "example.com", "fe80", "10.0.0", ""}) right = right && !nearby(host(h, "host"));
    is(right && !nearby("") && !nearby("x y z"), "only those of the local network");

    std::cout << "Picture and sounds\n";
    Sea sea;
    sea.me(1, {"Me", "laptop", "you", "pen", false});
    for (int i = 0; i < 9; i++) sea.add("p" + std::to_string(i), i % 8, {"Device " + std::to_string(i), i % 2 ? "phone" : "tablet", "", "", false});
    sea.flow("p0", true, true, 5e6, false, .4);
    Ink ink;
    double t0 = nowMs();
    bool finite = true;
    for (int i = 0; i < 240; i++) {
        if (i == 60) sea.hold(true, 300, 200, 3);
        if (i == 120) { sea.hold(false, 0, 0, 0); sea.toss("p1"); sea.celebrate("p0"); sea.remove("p2"); }
        ink.out.clear(); ink.texts.clear();
        sea.frame(900, 640, 90, i % 2, false, ink);
        for (float v : ink.out) finite = finite && std::isfinite(v);
    }
    is(finite && ink.out.size() > 1000, "240 pictures with 9 devices, " + std::to_string(int((nowMs() - t0) / 240 * 1000)) + " microseconds each, " + std::to_string(ink.out.size()) + " numbers");
    for (const char* k : {"in", "out", "done", "ask", "bad"}) { Bytes w = soundWave(k); is(w.size() > 10000 && !memcmp(w.data(), "RIFF", 4), string("sound ") + k); }

    std::cout << good << " ok, " << bad << " wrong" << std::endl;
    return bad ? 1 : 0;
}

int main(int argc, char** argv) {
    try { return all(argc, argv); } catch (const std::exception& e) { std::cout << "stopped: " << e.what() << std::endl; return 1; }
}
