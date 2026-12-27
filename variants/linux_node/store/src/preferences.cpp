// preferences.cpp: the saved settings of one node as text files in <node folder>/nvs/. See ../README.md.
#include <Preferences.h>
#include <nvs.h>
#include <port.h>

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cmath>
#include <limits>
#include <map>
#include <string>
#include <type_traits>
#include <vector>

typedef Preferences::Type Type;
static const char *const kTypeName[] = {"i8", "u8", "u16", "i32", "u32", "flt", "dbl", "str", "blob"};
static const int kTypes = sizeof kTypeName / sizeof kTypeName[0];
static const size_t kNameMax = 15;        // NVS: namespace and key names have 1 to 15 characters
static const size_t kNominalTotal = 65536; // storage figures are nominal, the disk is the real limit

struct Entry {
    Type type;
    std::string data;   // the value's bytes as the firmware gave them
};

struct PortNvsSpace {
    std::map<std::string, Entry> keys;   // sorted, so a file is the same in every run
    bool changed = false;                // differs from its file
    int writers = 0;                     // objects that have it open to write
};

typedef std::map<std::string, PortNvsSpace> Store;

// ---- one value as text ---------------------------------------------------------------------------

template <typename T> static T as(const std::string &data) {
    T v;
    memcpy(&v, data.data(), sizeof v);
    return v;
}

static const char kHex[] = "0123456789abcdef";

static std::string toText(const Entry &e) {
    char buf[40];
    std::string out;
    switch (e.type) {
    case Preferences::I8: return std::to_string(as<int8_t>(e.data));
    case Preferences::U8: return std::to_string(as<uint8_t>(e.data));
    case Preferences::U16: return std::to_string(as<uint16_t>(e.data));
    case Preferences::I32: return std::to_string(as<int32_t>(e.data));
    case Preferences::U32: return std::to_string(as<uint32_t>(e.data));
    case Preferences::FLT: snprintf(buf, sizeof buf, "%.9g", as<float>(e.data)); return buf;
    case Preferences::DBL: snprintf(buf, sizeof buf, "%.17g", as<double>(e.data)); return buf;
    case Preferences::STR:
        for (unsigned char c : e.data) {
            if (c == '\\') out += "\\\\";
            else if (c == '\n') out += "\\n";
            else if (c == '\r') out += "\\r";
            else if (c < 0x20 || c == 0x7f) { out += "\\x"; out += kHex[c >> 4]; out += kHex[c & 15]; }
            else out += (char)c;
        }
        return out;
    case Preferences::BLOB:
        for (unsigned char c : e.data) { out += kHex[c >> 4]; out += kHex[c & 15]; }
        return out;
    }
    return out;
}

static int hexValue(char c) {
    const char *p = c ? strchr(kHex, c) : nullptr;
    return p ? (int)(p - kHex) : -1;
}

template <typename T> static bool intFromText(const std::string &text, std::string &data) {
    if (text.empty() || !(isdigit((unsigned char)text[0]) || (text[0] == '-' && std::is_signed<T>::value))) return false;
    char *end;
    T v;
    if (std::is_signed<T>::value) {
        long long n = strtoll(text.c_str(), &end, 10);
        if (n < std::numeric_limits<T>::min() || n > std::numeric_limits<T>::max()) return false;
        v = (T)n;
    } else {
        unsigned long long n = strtoull(text.c_str(), &end, 10);
        if (n > std::numeric_limits<T>::max()) return false;
        v = (T)n;
    }
    if (*end) return false;
    data.assign((const char *)&v, sizeof v);
    return true;
}

// strtof() and strtod() give infinity or 0 for a number outside the type's range, and say so in errno.
template <typename T> static bool realFromText(const std::string &text, T (*parse)(const char *, char **), std::string &data) {
    char *end;
    errno = 0;
    T v = parse(text.c_str(), &end);
    data.assign((const char *)&v, sizeof v);
    return !text.empty() && !isspace((unsigned char)text[0]) && !*end && !(errno == ERANGE && (v == 0 || std::isinf(v)));
}

static bool fromText(Type type, const std::string &text, std::string &data) {
    switch (type) {
    case Preferences::I8: return intFromText<int8_t>(text, data);
    case Preferences::U8: return intFromText<uint8_t>(text, data);
    case Preferences::U16: return intFromText<uint16_t>(text, data);
    case Preferences::I32: return intFromText<int32_t>(text, data);
    case Preferences::U32: return intFromText<uint32_t>(text, data);
    case Preferences::FLT: return realFromText<float>(text, strtof, data);
    case Preferences::DBL: return realFromText<double>(text, strtod, data);
    case Preferences::STR:
        data.clear();
        for (size_t i = 0; i < text.size(); i++) {
            if (text[i] != '\\') { data += text[i]; continue; }
            char c = i + 1 < text.size() ? text[++i] : 0;
            if (c == '\\') data += '\\';
            else if (c == 'n') data += '\n';
            else if (c == 'r') data += '\r';
            else if (c == 'x' && i + 2 < text.size() && hexValue(text[i + 1]) >= 0 && hexValue(text[i + 2]) >= 0) {
                data += (char)(hexValue(text[i + 1]) * 16 + hexValue(text[i + 2]));
                i += 2;
            } else return false;
        }
        return data.find('\0') == std::string::npos;   // the firmware's strings end at a NUL: \x00 would cut the value
    case Preferences::BLOB:
        data.clear();
        if (text.size() % 2) return false;
        for (size_t i = 0; i < text.size(); i += 2) {
            if (hexValue(text[i]) < 0 || hexValue(text[i + 1]) < 0) return false;
            data += (char)(hexValue(text[i]) * 16 + hexValue(text[i + 1]));
        }
        return true;
    }
    return false;
}

// ---- names and files -----------------------------------------------------------------------------

// Namespace names become file names: letters, digits, '_' and '-' only.
static bool goodSpaceName(const std::string &name) {
    if (name.empty() || name.size() > kNameMax) return false;
    for (unsigned char c : name)
        if (!isalnum(c) && c != '_' && c != '-') return false;
    return true;
}

// A key sits between two spaces on its line: printable ASCII without the space.
static bool goodKey(const char *key) {
    size_t n = key ? strlen(key) : 0;
    if (n == 0 || n > kNameMax) return false;
    for (size_t i = 0; i < n; i++)
        if (key[i] <= 0x20 || key[i] >= 0x7f) return false;
    return true;
}

static std::string folder() { return std::string(port_dir()) + "/nvs"; }

// A file we cannot trust stops the node. Starting with factory settings instead would put a node with the
// wrong callsign on the air, and the next save would destroy what is left of the file.
static const char kNoAccess[] = "; check the permissions and the disk";
[[noreturn]] static void refuse(const std::string &path, size_t line, const char *why,
                                const char *cure = " and changed nothing; repair or remove that file") {
    fprintf(stderr, "saved settings: %s", path.c_str());
    if (line) fprintf(stderr, " line %zu", line);
    fprintf(stderr, ": %s. The node does not start%s.\n", why, cure);
    exit(78);
}

static void loadFile(const std::string &path, PortNvsSpace &space) {
    FILE *f = fopen(path.c_str(), "rb");
    if (!f) refuse(path, 0, strerror(errno), kNoAccess);
    std::string text;
    char buf[4096];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) text.append(buf, n);
    bool readError = ferror(f);
    fclose(f);
    if (readError) refuse(path, 0, "cannot be read", kNoAccess);

    bool ended = false;
    size_t line = 0;
    for (size_t at = 0; at < text.size(); line++) {
        size_t eol = text.find('\n', at);
        if (eol == std::string::npos) refuse(path, line + 1, "the file is cut off inside a line");
        std::string row = text.substr(at, eol - at);
        at = eol + 1;
        if (ended) refuse(path, line + 1, "text after the end line");
        if (row.find('\0') != std::string::npos) refuse(path, line + 1, "a NUL byte in the line");
        size_t sp1 = row.find(' ');
        std::string word = row.substr(0, sp1);
        std::string rest = sp1 == std::string::npos ? "" : row.substr(sp1 + 1);
        if (word == "end") {
            if (rest != std::to_string(space.keys.size())) refuse(path, line + 1, "the end line does not match the number of keys");
            ended = true;
            continue;
        }
        int type = 0;
        while (type < kTypes && word != kTypeName[type]) type++;
        if (type == kTypes) refuse(path, line + 1, "unknown type");
        size_t sp2 = rest.find(' ');
        std::string key = rest.substr(0, sp2);
        Entry e;
        e.type = (Type)type;
        if (!goodKey(key.c_str())) refuse(path, line + 1, "not a key name (1 to 15 characters, no space)");
        if (space.keys.count(key)) refuse(path, line + 1, "the key is there twice");
        if (!fromText(e.type, sp2 == std::string::npos ? "" : rest.substr(sp2 + 1), e.data))
            refuse(path, line + 1, "the value does not fit the type");
        space.keys[key] = e;
    }
    if (!ended) refuse(path, 0, "the end line is missing (the file is cut off)");
}

// A new or renamed entry of a folder is on the disk once the folder is synced.
static bool syncFolder(const std::string &path) {
    int fd = open(path.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    bool ok = fd >= 0 && fsync(fd) == 0;
    if (fd >= 0) close(fd);
    return ok;
}

// Every namespace of the node, read and checked once, at the first use.
static Store &store() {
    static Store all;
    static bool loaded = false;
    if (loaded) return all;
    loaded = true;
    std::string dir = folder();
    // Synced at every start: one that ended here may have left the folder's name only in memory.
    if ((mkdir(dir.c_str(), 0700) != 0 && errno != EEXIST) || !syncFolder(port_dir()))
        refuse(dir, 0, strerror(errno), kNoAccess);
    DIR *d = opendir(dir.c_str());
    if (!d) refuse(dir, 0, strerror(errno), kNoAccess);
    std::vector<std::string> cut;   // <namespace>.txt.tmp: saves that a power cut interrupted
    for (;;) {
        errno = 0;   // readdir() answers NULL after the last entry and at an error; errno tells them apart
        struct dirent *ent = readdir(d);
        if (!ent) break;
        std::string file = ent->d_name;
        size_t dot = file.rfind('.');
        std::string ext = dot == std::string::npos ? "" : file.substr(dot);
        if (ext == ".tmp" && dot >= 4 && !file.compare(dot - 4, 4, ".txt") && goodSpaceName(file.substr(0, dot - 4)))
            cut.push_back(dir + "/" + file);
        if (ext != ".txt") continue;
        std::string name = file.substr(0, dot);
        if (!goodSpaceName(name)) refuse(dir + "/" + file, 0, "the file name is not a namespace name");
        loadFile(dir + "/" + file, all[name]);
    }
    if (errno) refuse(dir, 0, strerror(errno), kNoAccess);   // a folder read in part is no empty folder
    closedir(d);
    for (const std::string &file : cut) unlink(file.c_str());   // only here: a refused start changes nothing
    return all;
}

static bool writeAll(int fd, const std::string &text) {
    for (size_t done = 0; done < text.size();) {
        ssize_t n = write(fd, text.data() + done, text.size() - done);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return false;
        done += (size_t)n;
    }
    return true;
}

// The whole namespace goes to a new file that then takes the old one's place: after a power cut the
// folder holds the old file or the new one, complete.
static void save(const std::string &name, PortNvsSpace &space) {
    std::string text;
    for (const auto &kv : space.keys)
        text += std::string(kTypeName[kv.second.type]) + " " + kv.first + " " + toText(kv.second) + "\n";
    text += "end " + std::to_string(space.keys.size()) + "\n";

    std::string dir = folder(), path = dir + "/" + name + ".txt", tmp = path + ".tmp";
    int fd = open(tmp.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
    bool ok = fd >= 0 && writeAll(fd, text) && fsync(fd) == 0;
    if (fd >= 0 && close(fd) != 0) ok = false;
    ok = ok && rename(tmp.c_str(), path.c_str()) == 0 && syncFolder(dir);
    if (ok) {
        space.changed = false;
    } else {
        fprintf(stderr, "saved settings: cannot write %s: %s. The values stay in memory; the next save tries again.\n",
                path.c_str(), strerror(errno));
        unlink(tmp.c_str());
    }
}

static size_t usedEntries() {
    size_t used = 0;
    for (const auto &kv : store()) used += 1 + kv.second.keys.size();
    return used;
}

// ---- the interface -------------------------------------------------------------------------------

bool Preferences::begin(const char *name, bool readOnly, const char *) {
    if (space_ || !name || !goodSpaceName(name)) return false;
    Store &all = store();
    auto it = all.find(name);
    if (it == all.end()) {
        if (readOnly) return false;
        it = all.emplace(name, PortNvsSpace()).first;
        it->second.changed = true;   // a new namespace exists from here on, also when it stays empty
    }
    space_ = &it->second;
    name_ = it->first.c_str();
    readOnly_ = readOnly;
    if (!readOnly) space_->writers++;
    return true;
}

void Preferences::end() {
    if (space_ && !readOnly_) space_->writers--;
    // While an object has the namespace open to write, its puts may be half done: no other object's end() saves them.
    if (space_ && !space_->writers && space_->changed) save(name_, *space_);
    space_ = nullptr;
}

bool Preferences::clear() {
    if (!space_ || readOnly_) return false;
    if (!space_->keys.empty()) space_->changed = true;
    space_->keys.clear();
    return true;
}

bool Preferences::remove(const char *key) {
    if (!space_ || readOnly_ || !key || !space_->keys.erase(key)) return false;
    space_->changed = true;
    return true;
}

bool Preferences::isKey(const char *key) { return space_ && key && space_->keys.count(key); }

size_t Preferences::freeEntries() {
    size_t used = usedEntries();
    return space_ && used < kNominalTotal ? kNominalTotal - used : 0;
}

size_t Preferences::put(const char *key, Type type, const void *data, size_t len) {
    if (!space_ || readOnly_ || !goodKey(key) || !data) return 0;
    Entry e{type, std::string((const char *)data, len)};
    auto it = space_->keys.find(key);
    if (it == space_->keys.end() || it->second.type != type || it->second.data != e.data) {
        space_->keys[key] = e;
        space_->changed = true;
    }
    return len;
}

// The entry of that key and type, or nullptr.
static const Entry *find(PortNvsSpace *space, const char *key, Type type) {
    if (!space || !key) return nullptr;
    auto it = space->keys.find(key);
    return it != space->keys.end() && it->second.type == type ? &it->second : nullptr;
}

bool Preferences::get(const char *key, Type type, void *out, size_t len) {
    const Entry *e = find(space_, key, type);
    if (!e || e->data.size() != len) return false;
    memcpy(out, e->data.data(), len);
    return true;
}

String Preferences::getString(const char *key, const String &dflt) {
    const Entry *e = find(space_, key, STR);
    return e ? String(e->data.c_str()) : dflt;
}

size_t Preferences::getBytesLength(const char *key) {
    const Entry *e = find(space_, key, BLOB);
    return e ? e->data.size() : 0;
}

size_t Preferences::getBytes(const char *key, void *buf, size_t maxLen) {
    const Entry *e = find(space_, key, BLOB);
    if (!e || !buf || e->data.size() > maxLen) return 0;
    memcpy(buf, e->data.data(), e->data.size());
    return e->data.size();
}

esp_err_t nvs_get_stats(const char *, nvs_stats_t *stats) {
    if (!stats) return ESP_FAIL;
    size_t used = usedEntries();
    stats->used_entries = used;
    stats->total_entries = kNominalTotal;
    stats->free_entries = stats->available_entries = used < kNominalTotal ? kNominalTotal - used : 0;
    stats->namespace_count = store().size();
    return ESP_OK;
}
