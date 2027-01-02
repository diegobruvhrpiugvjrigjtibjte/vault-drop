#include "crypto.h"

#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#include <openssl/core_names.h>
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/kdf.h>
#include <openssl/rand.h>

namespace drop {

#ifdef _WIN32
std::function<string(const string&)> normalize = [](const string& s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
    if (n <= 0) return s;
    std::wstring w(size_t(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), &w[0], n);
    int m = NormalizeString(NormalizationC, w.data(), n, nullptr, 0);
    if (m <= 0) return s;
    std::wstring c(size_t(m), L'\0');
    m = NormalizeString(NormalizationC, w.data(), n, &c[0], m);
    if (m <= 0) return s;
    int k = WideCharToMultiByte(CP_UTF8, 0, c.data(), m, nullptr, 0, nullptr, nullptr);
    string out(size_t(std::max(0, k)), '\0');
    WideCharToMultiByte(CP_UTF8, 0, c.data(), m, &out[0], k, nullptr, nullptr);
    return out.empty() ? s : out;
};
#else
std::function<string(const string&)> normalize = [](const string& s) { return s; };
#endif

std::vector<string> passwordForms(const string& password) {
    string a = normalize(password), b = normalize(trim(a));
    return a == b ? std::vector<string>{a} : std::vector<string>{a, b};
}

static void need(bool ok, const char* what = "crypto") { if (!ok) throw Error(what); }

Bytes randomBytes(size_t n) {
    Bytes b(n);
    need(n == 0 || RAND_bytes(b.data(), int(n)) == 1);
    return b;
}
void wipe(Bytes& b) { if (!b.empty()) OPENSSL_cleanse(b.data(), b.size()); }

static Bytes digest(const void* data, size_t n) {
    Bytes out(32);
    unsigned len = 32;
    need(EVP_Digest(data, n, out.data(), &len, EVP_sha256(), nullptr) == 1);
    return out;
}
Bytes sha256(const Bytes& b) { return digest(b.data(), b.size()); }
Bytes sha256(const string& s) { return digest(s.data(), s.size()); }

Bytes hmacSha256(const Bytes& key, const Bytes& data) {
    Bytes out(32);
    size_t len = 0;
    need(EVP_Q_mac(nullptr, "HMAC", nullptr, "SHA256", nullptr, key.data(), key.size(), data.data(), data.size(), out.data(), out.size(), &len) != nullptr);
    return out;
}

static Bytes derive(const char* name, OSSL_PARAM* params, size_t n) {
    EVP_KDF* kdf = EVP_KDF_fetch(nullptr, name, nullptr);
    need(kdf != nullptr);
    EVP_KDF_CTX* ctx = EVP_KDF_CTX_new(kdf);
    EVP_KDF_free(kdf);
    Bytes out(n);
    int ok = ctx ? EVP_KDF_derive(ctx, out.data(), n, params) : 0;
    EVP_KDF_CTX_free(ctx);
    need(ok == 1);
    return out;
}

Bytes hkdfSha512(const Bytes& ikm, const Bytes& salt, const string& info, size_t n) {
    char hash[] = "SHA512";
    OSSL_PARAM p[] = {
        OSSL_PARAM_construct_utf8_string(OSSL_KDF_PARAM_DIGEST, hash, 0),
        OSSL_PARAM_construct_octet_string(OSSL_KDF_PARAM_KEY, const_cast<uint8_t*>(ikm.data()), ikm.size()),
        OSSL_PARAM_construct_octet_string(OSSL_KDF_PARAM_SALT, const_cast<uint8_t*>(salt.data()), salt.size()),
        OSSL_PARAM_construct_octet_string(OSSL_KDF_PARAM_INFO, const_cast<char*>(info.data()), info.size()),
        OSSL_PARAM_construct_end()};
    return derive("HKDF", p, n);
}

Bytes argon2id(const string& password, const Bytes& salt, uint32_t memoryKiB, uint32_t iterations, uint32_t lanes, size_t n) {
    uint32_t threads = 1;
    OSSL_PARAM p[] = {
        OSSL_PARAM_construct_octet_string(OSSL_KDF_PARAM_PASSWORD, const_cast<char*>(password.data()), password.size()),
        OSSL_PARAM_construct_octet_string(OSSL_KDF_PARAM_SALT, const_cast<uint8_t*>(salt.data()), salt.size()),
        OSSL_PARAM_construct_uint32(OSSL_KDF_PARAM_ITER, &iterations),
        OSSL_PARAM_construct_uint32(OSSL_KDF_PARAM_THREADS, &threads),
        OSSL_PARAM_construct_uint32(OSSL_KDF_PARAM_ARGON2_LANES, &lanes),
        OSSL_PARAM_construct_uint32(OSSL_KDF_PARAM_ARGON2_MEMCOST, &memoryKiB),
        OSSL_PARAM_construct_end()};
    return derive("ARGON2ID", p, n);
}

bool same(const string& a, const string& b) { return a.size() == b.size() && CRYPTO_memcmp(a.data(), b.data(), a.size()) == 0; }

Sha256::Sha256() : ctx(EVP_MD_CTX_new()) { need(ctx && EVP_DigestInit_ex(ctx, EVP_sha256(), nullptr) == 1); }
Sha256::~Sha256() { EVP_MD_CTX_free(ctx); }
void Sha256::update(const uint8_t* data, size_t n) { need(EVP_DigestUpdate(ctx, data, n) == 1); }
string Sha256::hexDigest() {
    uint8_t out[32];
    unsigned len = 32;
    need(EVP_DigestFinal_ex(ctx, out, &len) == 1);
    return hex(out, 32);
}

// ------------------------------------------------------------------------------------------- AES-GCM

Gcm::Gcm(const Bytes& key, bool sealing) : ctx(EVP_CIPHER_CTX_new()), sealing(sealing) {
    need(ctx && key.size() == 32 && EVP_CipherInit_ex(ctx, EVP_aes_256_gcm(), nullptr, key.data(), nullptr, sealing) == 1);
}
Gcm::~Gcm() { EVP_CIPHER_CTX_free(ctx); }

void Gcm::begin(const uint8_t iv[12], const Bytes& aad) {
    need(EVP_CipherInit_ex(ctx, nullptr, nullptr, nullptr, iv, sealing) == 1);
    int len;
    if (!aad.empty()) need(EVP_CipherUpdate(ctx, nullptr, &len, aad.data(), int(aad.size())) == 1);
}
void Gcm::update(const uint8_t* in, size_t n, uint8_t* out) {
    for (size_t at = 0; at < n;) {
        int len, part = int(std::min<size_t>(n - at, 1 << 30));
        need(EVP_CipherUpdate(ctx, out + at, &len, in + at, part) == 1);
        at += part;
    }
}
void Gcm::finishSeal(uint8_t tag[16]) {
    int len;
    uint8_t rest[16];
    need(EVP_CipherFinal_ex(ctx, rest, &len) == 1 && EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_GET_TAG, 16, tag) == 1);
}
void Gcm::finishOpen(const uint8_t tag[16]) {
    int len;
    uint8_t rest[16];
    need(EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_TAG, 16, const_cast<uint8_t*>(tag)) == 1);
    need(EVP_CipherFinal_ex(ctx, rest, &len) == 1, "auth");
}

Bytes Gcm::seal(const Bytes& key, const Bytes& iv, const Bytes& plain, const Bytes& aad) {
    Gcm g(key, true);
    g.begin(iv.data(), aad);
    Bytes out(plain.size() + 16);
    g.update(plain.data(), plain.size(), out.data());
    g.finishSeal(out.data() + plain.size());
    return out;
}
Bytes Gcm::open(const Bytes& key, const Bytes& iv, const Bytes& sealed, const Bytes& aad) {
    need(sealed.size() >= 16 && iv.size() == 12, "auth");
    Gcm g(key, false);
    g.begin(iv.data(), aad);
    Bytes out(sealed.size() - 16);
    g.update(sealed.data(), out.size(), out.data());
    g.finishOpen(sealed.data() + out.size());
    return out;
}

// ---------------------------------------------------------------------------------------------- keys

static Bytes rawPublic(EVP_PKEY* k) {
    size_t n = 0;
    need(EVP_PKEY_get_raw_public_key(k, nullptr, &n) == 1);
    Bytes b(n);
    need(EVP_PKEY_get_raw_public_key(k, b.data(), &n) == 1);
    return b;
}
static string keyId(const Bytes& kem, const Bytes& x) {
    Bytes both = kem;
    both.insert(both.end(), x.begin(), x.end());
    return b64(sha256(both));
}

string PublicKey::text() const {
    // the order of the fields is the one of the Simple Vault files: the text is part of the agreement on the keys
    return "{\"format\":\"vault-semplice-public-key\",\"version\":2,\"algorithm\":\"ML-KEM-1024+X25519\",\"keyId\":\"" + id +
           "\",\"publicKey\":\"" + b64(kem) + "\",\"x25519PublicKey\":\"" + b64(x) + "\"}";
}

PublicKey PublicKey::read(const string& text) {
    Json j = text.size() > 20000 ? Json() : Json::parse(text, nullptr, false);
    auto str = [&](const char* k) { return j.contains(k) && j[k].is_string() ? j[k].get<string>() : string(); };
    if (!j.is_object() || str("format") != "vault-semplice-public-key") throw Error("badKey");
    if (str("algorithm") == "ML-KEM-768") throw Error("oldKey");
    if (!j.contains("version") || j["version"] != 2 || str("algorithm") != "ML-KEM-1024+X25519") throw Error("badKey");
    PublicKey k;
    try { k.kem = unb64(str("publicKey"), 4096); k.x = unb64(str("x25519PublicKey"), 64); } catch (const Error&) { throw Error("badKey"); }
    if (k.kem.size() != KEM_PUBLIC || k.x.size() != 32) throw Error("badKey");
    k.id = keyId(k.kem, k.x);
    if (k.id != str("keyId")) throw Error("badKey");
    return k;
}

void KeyPair::fill() {
    need(kem && x);
    pub.kem = rawPublic(kem);
    pub.x = rawPublic(x);
    need(pub.kem.size() == KEM_PUBLIC && pub.x.size() == 32);
    pub.id = keyId(pub.kem, pub.x);
}

std::shared_ptr<KeyPair> KeyPair::make() {
    std::shared_ptr<KeyPair> p(new KeyPair);
    p->kem = EVP_PKEY_Q_keygen(nullptr, nullptr, "ML-KEM-1024");
    p->x = EVP_PKEY_Q_keygen(nullptr, nullptr, "X25519");
    p->fill();
    return p;
}

std::shared_ptr<KeyPair> KeyPair::fromSecrets(const Bytes& kemSecret, const Bytes& xSecret) {
    std::shared_ptr<KeyPair> p(new KeyPair);
    p->kem = EVP_PKEY_new_raw_private_key_ex(nullptr, "ML-KEM-1024", nullptr, kemSecret.data(), kemSecret.size());
    p->x = EVP_PKEY_new_raw_private_key_ex(nullptr, "X25519", nullptr, xSecret.data(), xSecret.size());
    p->fill();
    return p;
}

KeyPair::~KeyPair() { EVP_PKEY_free(kem); EVP_PKEY_free(x); }

std::shared_ptr<KeyPair> KeyPair::unlock(const string& file, const string& password) {
    size_t a = file.find('{'), b = file.rfind('}');
    Json j = a == string::npos || b == string::npos || b < a || file.size() > 60000 ? Json() : Json::parse(file.substr(a, b - a + 1), nullptr, false);
    auto str = [&](const char* k) { return j.contains(k) && j[k].is_string() ? j[k].get<string>() : string(); };
    if (!j.is_object() || str("format") != "vault-semplice-private-key") throw Error("badKey");
    if (str("algorithm") == "ML-KEM-768") throw Error("oldKey");
    if (!j.contains("version") || j["version"] != 3 || str("protection") != "Argon2id+AES-256-GCM" || str("algorithm") != "ML-KEM-1024+X25519" || !j.contains("argon2")) throw Error("badKey");
    const Json& p = j["argon2"];
    uint32_t memory = p.value("memorySize", 0u), iterations = p.value("iterations", 0u), lanes = p.value("parallelism", 0u);
    if (memory < 8192 || memory > 262144 || iterations < 1 || iterations > 10 || lanes < 1 || lanes > 4) throw Error("badKey");
    Bytes salt, nonce, sealed;
    try { salt = unb64(str("salt"), 64); nonce = unb64(str("nonce"), 16); sealed = unb64(str("encryptedPrivateKey"), 8192); } catch (const Error&) { throw Error("badKey"); }
    string id = str("keyId");
    Bytes aad = bytesOf("vault-semplice-private-key|3|ML-KEM-1024+X25519|" + id);
    Bytes secret;
    for (const string& form : passwordForms(password)) {
        Bytes key = argon2id(form, salt, memory, iterations, lanes, 32);
        try { secret = Gcm::open(key, nonce, sealed, aad); } catch (const Error&) { /* the next form */ }
        wipe(key);
        if (!secret.empty()) break;
    }
    if (secret.empty()) throw Error("unlock");
    if (secret.size() != KEM_SECRET + 32) throw Error("badKey");
    Bytes kem(secret.begin(), secret.begin() + KEM_SECRET), x(secret.begin() + KEM_SECRET, secret.end());
    wipe(secret);
    auto pair = fromSecrets(kem, x);
    wipe(kem);
    wipe(x);
    if (pair->pub.id != id) throw Error("badKey");
    return pair;
}

Bytes KeyPair::decapsulate(const Bytes& capsule) const {
    EVP_PKEY_CTX* ctx = EVP_PKEY_CTX_new(kem, nullptr);
    Bytes out(32);
    size_t n = out.size();
    bool ok = ctx && EVP_PKEY_decapsulate_init(ctx, nullptr) == 1 && EVP_PKEY_decapsulate(ctx, out.data(), &n, capsule.data(), capsule.size()) == 1 && n == 32;
    EVP_PKEY_CTX_free(ctx);
    need(ok, "auth");
    return out;
}

Bytes KeyPair::agree(const Bytes& theirX) const {
    EVP_PKEY* peer = EVP_PKEY_new_raw_public_key_ex(nullptr, "X25519", nullptr, theirX.data(), theirX.size());
    EVP_PKEY_CTX* ctx = EVP_PKEY_CTX_new(x, nullptr);
    Bytes out(32);
    size_t n = out.size();
    bool ok = peer && ctx && EVP_PKEY_derive_init(ctx) == 1 && EVP_PKEY_derive_set_peer(ctx, peer) == 1 && EVP_PKEY_derive(ctx, out.data(), &n) == 1 && n == 32;
    EVP_PKEY_CTX_free(ctx);
    EVP_PKEY_free(peer);
    need(ok, "auth");
    uint8_t any = 0;
    for (uint8_t b : out) any |= b;
    need(any != 0, "auth");
    return out;
}

Capsule encapsulate(const Bytes& kemPublic) {
    EVP_PKEY* k = EVP_PKEY_new_raw_public_key_ex(nullptr, "ML-KEM-1024", nullptr, kemPublic.data(), kemPublic.size());
    EVP_PKEY_CTX* ctx = k ? EVP_PKEY_CTX_new(k, nullptr) : nullptr;
    Capsule c;
    c.capsule.resize(KEM_CAPSULE);
    c.secret.resize(32);
    size_t cn = c.capsule.size(), sn = c.secret.size();
    bool ok = ctx && EVP_PKEY_encapsulate_init(ctx, nullptr) == 1 && EVP_PKEY_encapsulate(ctx, c.capsule.data(), &cn, c.secret.data(), &sn) == 1 && cn == KEM_CAPSULE && sn == 32;
    EVP_PKEY_CTX_free(ctx);
    EVP_PKEY_free(k);
    need(ok, "badKey");
    return c;
}

}  // namespace drop
