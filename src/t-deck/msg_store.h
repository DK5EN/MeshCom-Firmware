// T-Deck chat messages on the SD card (F17): line format, line splitting, write buffer, flush and rotation rules, and
// the choice of what comes back after a boot. Pure (std + ArduinoJson), host test: test/test_tdeck_msg_persist.
// SD access is in msg_store_sd.cpp.
//
// One JSON object per line:
//   {"i":7,"g":"9999","o":0,"t":"01.01.27 12:00","h":"A -> 9999","b":"text"}   a bubble; "m" EMCOM marker, "p"/"n" parts
//   {"i":7,"d":1}                                                             that bubble was deleted
// A later line with the same "i" replaces the bubble (a further part of a long text), so writing a line twice is harmless.
#pragma once

#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <strings.h>
#include <ArduinoJson.h>

#define MSG_STORE_FILE     "/messages.jsonl"
#define MSG_STORE_OLD_FILE "/messages.old.jsonl"

// then MSG_STORE_FILE becomes MSG_STORE_OLD_FILE. Both files are parsed twice at boot, which bounds the size.
constexpr size_t   MSG_STORE_FILE_MAX    = 512UL * 1024UL;
constexpr size_t   MSG_STORE_LINE_MAX    = 8192;
constexpr size_t   MSG_STORE_BUF_SIZE    = 24UL * 1024UL;
constexpr unsigned MSG_STORE_FLUSH_COUNT = 10;
constexpr uint32_t MSG_STORE_FLUSH_MS    = 300000UL;
constexpr uint32_t MSG_STORE_RETRY_MS    = 60000UL;    // after a failed write: do not hold up the loop at every message
constexpr size_t   MSG_STORE_GROUP_MAX   = 24;

struct MsgRecord
{
    uint32_t id = 0;        // 0 = not stored
    bool del = false;
    bool outgoing = false;
    const char *group = "";
    const char *time = "";
    const char *header = "";
    const char *body = "";
    uint8_t marker = 0, got = 0, total = 0;
};

// Writes the line including '\n'. A body that does not fit is cut at a UTF-8 boundary. 0: nothing fits.
inline size_t msgStoreEncode(JsonDocument &doc, const MsgRecord &r, char *out, size_t cap)
{
    size_t body = strlen(r.body);
    for(;;)
    {
        doc.clear();
        doc["i"] = r.id;
        if(r.del)
            doc["d"] = 1;
        else
        {
            doc["g"] = r.group;
            doc["o"] = r.outgoing ? 1 : 0;
            doc["t"] = r.time;
            doc["h"] = r.header;
            doc["b"] = JsonString(r.body, body);
            if(r.marker != 0)
                doc["m"] = r.marker;
            if(r.total != 0)
            {
                doc["p"] = r.got;
                doc["n"] = r.total;
            }
        }
        if(doc.overflowed())
            return 0;
        const size_t need = measureJson(doc);
        if(need + 2 <= cap)
        {
            size_t n = serializeJson(doc, out, cap - 1);
            out[n++] = '\n';
            return n;
        }
        const size_t over = need + 2 - cap;
        if(r.del || body == 0)
            return 0;
        // escaped characters make `over` larger than the input bytes to remove: halve then
        body = body > over ? body - over : body / 2;
        while(body > 0 && ((unsigned char)r.body[body] & 0xC0) == 0x80)
            body--;
    }
}

// The strings of `r` point into `doc`. false: truncated line or garbage. `filter`: keep only what it names.
inline bool msgStoreDecode(JsonDocument &doc, const char *line, size_t len, MsgRecord &r, const JsonDocument *filter = nullptr)
{
    r = MsgRecord();
    if(filter != nullptr ? deserializeJson(doc, line, len, DeserializationOption::Filter(*filter))
                         : deserializeJson(doc, line, len))
        return false;
    JsonObjectConst o = doc.as<JsonObjectConst>();
    if(o.isNull())
        return false;
    r.id = o["i"] | 0u;
    if(r.id == 0)
        return false;
    if((o["d"] | 0) == 1)
    {
        r.del = true;
        return true;
    }
    r.group = o["g"] | "";
    r.time = o["t"] | "";
    r.header = o["h"] | "";
    r.body = o["b"] | "";
    r.outgoing = (o["o"] | 0) == 1;
    r.marker = o["m"] | 0;
    r.got = o["p"] | 0;
    r.total = o["n"] | 0;
    return r.group[0] != '\0';
}

// Cuts a byte stream into lines in a fixed buffer. A line longer than the buffer is dropped as a whole.
class MsgLineSplitter
{
public:
    MsgLineSplitter(char *buf, size_t cap) : buf_(buf), cap_(cap) {}

    // the stream starts inside a line: drop everything up to the next '\n'
    void skipPartial() { skip_ = true; }

    template <class F> void feed(const char *data, size_t n, F &&line)
    {
        for(size_t i = 0; i < n; ++i)
        {
            if(data[i] == '\n')
                finish(line);
            else if(!skip_)
            {
                if(len_ < cap_)
                    buf_[len_++] = data[i];
                else
                {
                    skip_ = true;
                    len_ = 0;
                }
            }
        }
    }

    // end of a line or of the stream
    template <class F> void finish(F &&line)
    {
        if(!skip_ && len_ > 0)
            line((const char *)buf_, len_);
        len_ = 0;
        skip_ = false;
    }

private:
    char *buf_;
    size_t cap_;
    size_t len_ = 0;
    bool skip_ = false;
};

// Which records are shown after a boot: a replay of the live model on ids only (newest PER_CHAT bubbles of the CHATS
// most recently active chats, deletes applied). Plain data, all zero is the empty state.
template <size_t CHATS, size_t PER_CHAT> struct MsgSelect
{
    struct Chat
    {
        char name[MSG_STORE_GROUP_MAX];
        uint32_t stamp;
        uint16_t n;
        uint32_t id[PER_CHAT];   // oldest first
    };
    Chat chat[CHATS];
    uint16_t used;
    uint32_t clock;

    int find(const char *group) const
    {
        for(unsigned i = 0; i < used; ++i)
            if(strncasecmp(chat[i].name, group, MSG_STORE_GROUP_MAX - 1) == 0)
                return (int)i;
        return -1;
    }

    static int pos(const Chat &c, uint32_t id)
    {
        for(unsigned i = 0; i < c.n; ++i)
            if(c.id[i] == id)
                return (int)i;
        return -1;
    }

    void add(const MsgRecord &r)
    {
        if(r.del)
        {
            for(unsigned i = 0; i < used; ++i)
            {
                Chat &c = chat[i];
                const int p = pos(c, r.id);
                if(p < 0)
                    continue;
                memmove(&c.id[p], &c.id[p + 1], (c.n - p - 1) * sizeof(c.id[0]));
                if(--c.n == 0)   // an emptied chat gives its tab back, as live
                    chat[i] = chat[--used];
                return;
            }
            return;
        }
        int k = find(r.group);
        if(k < 0)
        {
            if(used < CHATS)
                k = used++;
            else
            {
                k = 0;
                for(unsigned i = 1; i < CHATS; ++i)
                    if(chat[i].stamp < chat[k].stamp)
                        k = (int)i;
            }
            memset(&chat[k], 0, sizeof(chat[k]));
            strncpy(chat[k].name, r.group, MSG_STORE_GROUP_MAX - 1);
        }
        Chat &c = chat[k];
        c.stamp = ++clock;
        if(pos(c, r.id) >= 0)
            return;   // update of a known bubble: its place stays
        if(c.n == PER_CHAT)
        {
            memmove(&c.id[0], &c.id[1], (PER_CHAT - 1) * sizeof(c.id[0]));
            c.n--;
        }
        c.id[c.n++] = r.id;
    }

    bool has(const MsgRecord &r) const
    {
        const int k = find(r.group);
        return k >= 0 && pos(chat[k], r.id) >= 0;
    }
};

// Lines not yet on the card, in one fixed buffer, at most MSG_STORE_FLUSH_COUNT of them.
class MsgWriteBuf
{
public:
    void attach(char *mem, size_t cap)
    {
        mem_ = mem;
        cap_ = cap;
        clear();
    }

    // A newer line of a buffered bubble takes its place; a delete drops the buffered bubble. When full, the oldest
    // bubble line is given up (a delete line only if there is nothing else).
    bool push(uint32_t id, bool del, const char *line, size_t len, uint32_t now)
    {
        if(mem_ == nullptr || len == 0 || len > cap_ || len > 0xFFFF)
            return false;
        unsigned at = n_;
        for(unsigned i = 0; i < n_; ++i)
            if(e_[i].id == id && !e_[i].del)
            {
                remove(i);
                if(!del)
                    at = i;
                else
                    at = n_;
                break;
            }
        while(n_ >= MSG_STORE_FLUSH_COUNT || used_ + len > cap_)
        {
            unsigned victim = 0;
            while(victim + 1 < n_ && e_[victim].del)
                victim++;
            if(e_[victim].del)
                victim = 0;
            remove(victim);
            if(at > victim)
                at--;
            dropped_++;
        }
        if(at > n_)
            at = n_;
        if(n_ == 0)
            since_ = now;
        const size_t off = offset(at);
        memmove(mem_ + off + len, mem_ + off, used_ - off);
        memcpy(mem_ + off, line, len);
        memmove(&e_[at + 1], &e_[at], (n_ - at) * sizeof(e_[0]));
        e_[at].id = id;
        e_[at].len = (uint16_t)len;
        e_[at].del = del;
        used_ += len;
        n_++;
        return true;
    }

    const char *data() const { return mem_; }
    size_t size() const { return used_; }
    unsigned count() const { return n_; }
    uint32_t age(uint32_t now) const { return n_ ? now - since_ : 0; }
    bool hasDelete() const
    {
        for(unsigned i = 0; i < n_; ++i)
            if(e_[i].del)
                return true;
        return false;
    }
    unsigned dropped() const { return dropped_; }
    void clear()
    {
        n_ = 0;
        used_ = 0;
        dropped_ = 0;
    }

private:
    struct Entry
    {
        uint32_t id;
        uint16_t len;
        bool del;
    };

    size_t offset(unsigned k) const
    {
        size_t o = 0;
        for(unsigned i = 0; i < k; ++i)
            o += e_[i].len;
        return o;
    }

    void remove(unsigned k)
    {
        const size_t off = offset(k), len = e_[k].len;
        memmove(mem_ + off, mem_ + off + len, used_ - off - len);
        memmove(&e_[k], &e_[k + 1], (n_ - k - 1) * sizeof(e_[0]));
        used_ -= len;
        n_--;
    }

    char *mem_ = nullptr;
    size_t cap_ = 0;
    size_t used_ = 0;
    unsigned n_ = 0;
    unsigned dropped_ = 0;
    uint32_t since_ = 0;
    Entry e_[MSG_STORE_FLUSH_COUNT] = {};
};

// `urgent`: "immediate" is on, or a delete is waiting. `failed`/`since_fail`: state of the last write.
inline bool msgStoreFlushDue(unsigned count, uint32_t age, bool urgent, bool failed, uint32_t since_fail)
{
    if(count == 0 || (failed && since_fail < MSG_STORE_RETRY_MS))
        return false;
    return urgent || count >= MSG_STORE_FLUSH_COUNT || age >= MSG_STORE_FLUSH_MS;
}

inline bool msgStoreRotateDue(size_t file_size, size_t add)
{
    return file_size > 0 && file_size + add > MSG_STORE_FILE_MAX;
}

// Makes room for `add` bytes: the full file becomes the old file, `size` 0. false: the file is at its limit and cannot be
// moved away, nothing may be appended.
template <class Fs> bool msgStoreRotate(Fs &fs, size_t &size, size_t add)
{
    if(!msgStoreRotateDue(size, add))
        return true;
    if(fs.exists(MSG_STORE_OLD_FILE) && !fs.remove(MSG_STORE_OLD_FILE))
        return false;
    if(!fs.rename(MSG_STORE_FILE, MSG_STORE_OLD_FILE))
        return false;
    size = 0;
    return true;
}

// A file larger than the limit (copied there by hand) is read from its end only.
inline size_t msgStoreLoadStart(size_t file_size)
{
    return file_size > MSG_STORE_FILE_MAX ? file_size - MSG_STORE_FILE_MAX : 0;
}
