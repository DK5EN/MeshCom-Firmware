// Preferences.h: the saved settings of a MeshCom node on Linux, with the interface of arduino-esp32's
// Preferences (NVS). One text file per namespace in <node folder>/nvs/. See ../README.md.
#pragma once
#include <Arduino.h>
#include <string.h>

struct PortNvsSpace;   // one namespace, shared by every Preferences object that opens it

class Preferences {
  public:
    Preferences() = default;
    Preferences(const Preferences &) = delete;   // a copy would close the namespace of the object it came from
    Preferences &operator=(const Preferences &) = delete;
    ~Preferences() { end(); }
    // readOnly on a namespace that does not exist yet fails, as on the board.
    bool begin(const char *name, bool readOnly = false, const char *partition_label = nullptr);
    // What was put since begin() reaches the disk here, all of it or none of it; while another object has
    // the namespace open to write, at the end() of the last of them.
    void end();

    bool clear();
    bool remove(const char *key);
    bool isKey(const char *key);
    size_t freeEntries();

    // Each put returns the number of bytes stored: 0 when it failed (read-only, key longer than 15), and 0
    // for an empty string or blob, which is stored.
    size_t putChar(const char *key, int8_t v) { return put(key, I8, &v, sizeof v); }
    size_t putUChar(const char *key, uint8_t v) { return put(key, U8, &v, sizeof v); }
    size_t putUShort(const char *key, uint16_t v) { return put(key, U16, &v, sizeof v); }
    size_t putInt(const char *key, int32_t v) { return put(key, I32, &v, sizeof v); }
    size_t putUInt(const char *key, uint32_t v) { return put(key, U32, &v, sizeof v); }
    size_t putULong(const char *key, uint32_t v) { return put(key, U32, &v, sizeof v); }
    size_t putFloat(const char *key, float v) { return put(key, FLT, &v, sizeof v); }
    size_t putDouble(const char *key, double v) { return put(key, DBL, &v, sizeof v); }
    size_t putBool(const char *key, bool v) { return putUChar(key, v ? 1 : 0); }
    size_t putString(const char *key, const char *v) { return put(key, STR, v, strlen(v)); }
    // A String is stored up to its first NUL, as on the board.
    size_t putString(const char *key, const String &v) { return putString(key, v.c_str()); }
    size_t putBytes(const char *key, const void *v, size_t len) { return put(key, BLOB, v, len); }

    // Each get returns the default when the key is missing or was stored as another type.
    int8_t getChar(const char *key, int8_t d = 0) { get(key, I8, &d, sizeof d); return d; }
    uint8_t getUChar(const char *key, uint8_t d = 0) { get(key, U8, &d, sizeof d); return d; }
    uint16_t getUShort(const char *key, uint16_t d = 0) { get(key, U16, &d, sizeof d); return d; }
    int32_t getInt(const char *key, int32_t d = 0) { get(key, I32, &d, sizeof d); return d; }
    uint32_t getUInt(const char *key, uint32_t d = 0) { get(key, U32, &d, sizeof d); return d; }
    uint32_t getULong(const char *key, uint32_t d = 0) { get(key, U32, &d, sizeof d); return d; }
    float getFloat(const char *key, float d = NAN) { get(key, FLT, &d, sizeof d); return d; }
    double getDouble(const char *key, double d = NAN) { get(key, DBL, &d, sizeof d); return d; }
    bool getBool(const char *key, bool d = false) { return getUChar(key, d ? 1 : 0) != 0; }
    String getString(const char *key, const String &d = String());
    size_t getBytesLength(const char *key);
    size_t getBytes(const char *key, void *buf, size_t maxLen);      // 0 when it does not fit

    enum Type : uint8_t { I8, U8, U16, I32, U32, FLT, DBL, STR, BLOB };

  private:
    size_t put(const char *key, Type type, const void *data, size_t len);
    bool get(const char *key, Type type, void *out, size_t len);
    PortNvsSpace *space_ = nullptr;
    const char *name_ = nullptr;   // the key of space_ in the store, valid while space_ is set
    bool readOnly_ = false;
};
