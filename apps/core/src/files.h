// What is sent and what arrives: paths, folders, ZIP, hidden data of photos, .vault containers of format 4.
#pragma once
#include "crypto.h"

namespace drop {

#ifdef _WIN32
using File = void*;
#else
using File = int;
#endif

/** A file open for reading. */
class Reader {
public:
    explicit Reader(File file) : file(file) {}
    ~Reader();
    Reader(const Reader&) = delete;
    size_t read(uint64_t at, uint8_t* out, size_t n);
    uint64_t size();

private:
    File file;
};

/** Files known to Android by an address and not by a path: the app opens them. */
extern std::function<int(const string& uri)> openUri;

struct Item {
    string path;              // the name on the other device, with its folders
    string from;              // where it is here: a path, or a content:// address
    string type;
    uint64_t size = 0;
    int64_t time = 0;         // last change, in seconds
    std::shared_ptr<Reader> open() const;
};
using Items = std::vector<Item>;

string cleanPath(const string& path);
void uniquePaths(Items& items);
string baseName(const string& path);
string typeOf(const string& name);
bool isPhoto(const Item& item);
uint64_t total(const Items& items);
/** One file, or everything inside a folder. */
void walk(const string& path, Items& out);

void makeFolder(const string& path);
void removeAll(const string& path);
bool exists(const string& path);
bool isFolder(const string& path);
/** Gives a file or a folder another name, in place of the file that has it. */
bool moveTo(const string& from, const string& to);
void removeFile(const string& path);
/** Windows only: written next to a file that came from another device, as browsers do. */
void markReceived(const string& path);
/** Inside the core the parts of a path are divided by "/" on every system: these two change it on the way in and on the way out. */
string slashes(const string& path);
string shown(const string& path);
/** "name (2).ext" when the name is taken. */
string freeName(const string& folder, const string& name);
void writeFile(const string& path, const string& text);
string readFile(const string& path, size_t max);

/** A file being written. Errors of space are told as "space". */
class Writer {
public:
    explicit Writer(const string& path);
    ~Writer();
    void write(const uint8_t* data, size_t n);
    void close();

private:
    File file;
};

using Sink = std::function<void(const uint8_t*, size_t)>;
using Tell = std::function<void(double)>;
/** A ZIP without compression, the same the website makes. */
uint64_t zipSize(const Items& items);
void zip(const Items& items, const Sink& out, const Tell& tell);

/** A copy of the photo without place, date, camera and comments. Returns false when there is nothing to take away. */
bool cleanPhoto(const Item& item, const string& to, uint64_t& size);

// ------------------------------------------------------------------------------------ .vault, format 4

constexpr size_t MIN_PASSWORD = 10;
/** Length of a text counted as the website does (UTF-16). */
size_t letters(const string& s);

struct Content {
    string name, type;
    uint64_t size;
    std::function<void(const Sink&)> produce;
};
void sealWithPassword(const string& to, const Content& content, const string& password);
void sealForKey(const string& to, const Content& content, const PublicKey& key);

struct Opened { string name, type; uint64_t size = 0; };
/** Opens a .vault into a new file. Throws "unlock" for a wrong password or key, "auth" for a container that was changed. */
Opened openWithPassword(const string& vault, const string& to, const string& password);
Opened openWithKey(const string& vault, const string& to, const KeyPair& pair);
string vaultKind(const string& vault);

}  // namespace drop
