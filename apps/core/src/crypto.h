// The cryptography, all done by OpenSSL 3.5: AES-256-GCM, SHA-256, HMAC, HKDF-SHA-512, Argon2id, X25519, ML-KEM-1024.
#pragma once
#include "base.h"

struct evp_cipher_ctx_st;
struct evp_md_ctx_st;
struct evp_pkey_st;

namespace drop {

Bytes randomBytes(size_t n);
void wipe(Bytes& b);
Bytes sha256(const Bytes& b);
Bytes sha256(const string& s);
Bytes hmacSha256(const Bytes& key, const Bytes& data);
Bytes hkdfSha512(const Bytes& ikm, const Bytes& salt, const string& info, size_t n);
Bytes argon2id(const string& password, const Bytes& salt, uint32_t memoryKiB, uint32_t iterations, uint32_t lanes, size_t n);
bool same(const string& a, const string& b);

class Sha256 {
public:
    Sha256();
    ~Sha256();
    void update(const uint8_t* data, size_t n);
    string hexDigest();

private:
    evp_md_ctx_st* ctx;
};

/** AES-256-GCM, in one go or a piece at a time. */
class Gcm {
public:
    Gcm(const Bytes& key, bool sealing);
    ~Gcm();
    Gcm(const Gcm&) = delete;
    void begin(const uint8_t iv[12], const Bytes& aad = {});
    void update(const uint8_t* in, size_t n, uint8_t* out);
    void finishSeal(uint8_t tag[16]);
    void finishOpen(const uint8_t tag[16]);  // throws "auth" when something is not as it was

    static Bytes seal(const Bytes& key, const Bytes& iv, const Bytes& plain, const Bytes& aad = {});
    static Bytes open(const Bytes& key, const Bytes& iv, const Bytes& sealed, const Bytes& aad = {});

private:
    evp_cipher_ctx_st* ctx;
    bool sealing;
};

constexpr size_t KEM_PUBLIC = 1568, KEM_SECRET = 3168, KEM_CAPSULE = 1568;

struct PublicKey {
    Bytes kem, x;    // ML-KEM-1024 and X25519
    string id;       // base64 of SHA-256(kem || x)
    string text() const;  // the .vspub file
    static PublicKey read(const string& text);
};

/** A pair of keys: both halves together, ML-KEM-1024 and X25519. */
class KeyPair {
public:
    static std::shared_ptr<KeyPair> make();
    static std::shared_ptr<KeyPair> fromSecrets(const Bytes& kemSecret, const Bytes& xSecret);
    /** A .vspriv file, version 3. Throws "unlock" when the password is not the right one, "badKey" when it is not a key. */
    static std::shared_ptr<KeyPair> unlock(const string& file, const string& password);
    ~KeyPair();
    PublicKey pub;
    Bytes decapsulate(const Bytes& capsule) const;
    Bytes agree(const Bytes& theirX) const;

private:
    KeyPair() = default;
    void fill();
    evp_pkey_st *kem = nullptr, *x = nullptr;
};

struct Capsule { Bytes secret, capsule; };
Capsule encapsulate(const Bytes& kemPublic);

/** Passwords are compared in the NFC form. The system that runs the app does the work. */
extern std::function<string(const string&)> normalize;
/** The password as it was typed, and without spaces around it. */
std::vector<string> passwordForms(const string& password);

}  // namespace drop
