// MC5-FORMAT-01: the T-Deck shows the parts of a long text (src/long_text.h, JOIN RULE) as ONE bubble.
// Header-only, std only (no Arduino, no LVGL), host test: test/test_tdeck_msg_tabs.
//
// Same behaviour as the web GUI (mcLT in src/web_functions/web/mc.js):
//   - group key = conversation, sender and destination (ltjScope()), total, ltGroupKey(counter, part); 15 minutes from the
//     FIRST part (a later part of the same key starts a new text);
//   - pieces are concatenated with nothing in between, a missing run is the text "[part 2 missing]" / "[parts 2-3 missing]";
//   - a repeated part number is ignored; a late part fills its gap;
//   - delivery state of the text = weakest of its parts, rank heard < held < failed < ACK, any failed part = failed
//     (state numbers as own_msg_id[][4]: 0 pending, 1 heard, 2 ACK, 3 failed, 4 held);
//   - the EMCOM marker is stripped from every text (single or long) and reported as marker 1 / 2;
//   - a text whose bubble the user deleted is marked in its group: discarded() tells the caller to drop further parts.
// The model keeps its bubble per text; at most LTJ_MAX_GROUPS open texts are remembered (oldest forgotten first), so
// the RAM is bounded (16 pieces of <= 255 bytes each).
#pragma once

#include <stdint.h>
#include <stddef.h>
#include <string>
#include <vector>
#include "long_text.h"

#define LTJ_MAX_GROUPS 8
#define LTJ_WINDOW_MS  900000UL   // 15 minutes

// Weakest state of a long own text, see above. Rank by state: pending 0, heard 1, ACK 4, failed 3, held 2.
static inline int ltjRank(uint8_t st)
{
    static const uint8_t R[5] = {0, 1, 4, 3, 2};
    return st < 5 ? R[st] : 0;
}

struct LtjPart
{
    bool have = false;
    uint8_t st = 0;
    uint32_t id = 0;       // message id of the part (0 = unknown), for status changes
    std::string piece;
};

struct LtjGroup
{
    uint16_t gid = 0;
    std::string key;
    uint32_t ts0 = 0;
    uint8_t total = 0;
    uint8_t marker = 0;
    bool discarded = false;   // its bubble was deleted; goes with the group (window, eviction)
    LtjPart part[LT_MAX_PARTS + 1];   // 1-based
};

static inline uint8_t ltjGot(const LtjGroup &g)
{
    uint8_t n = 0;
    for(unsigned i = 1; i <= g.total; i++) n += g.part[i].have ? 1 : 0;
    return n;
}

static inline uint8_t ltjWeakest(const LtjGroup &g)
{
    int w = 0;
    bool first = true;
    for(unsigned i = 1; i <= g.total; i++)
    {
        if(!g.part[i].have) continue;
        const uint8_t s = g.part[i].st;
        if(s == 3) return 3;
        if(first || ltjRank(s) < ltjRank((uint8_t)w)) { w = s; first = false; }
    }
    return (uint8_t)w;
}

// The joined text, gaps included.
static inline std::string ltjText(const LtjGroup &g)
{
    std::string out;
    unsigned i = 1;
    while(i <= g.total)
    {
        if(g.part[i].have) { out += g.part[i].piece; i++; continue; }
        unsigned j = i;
        while(j + 1 <= g.total && !g.part[j + 1].have) j++;
        out += j > i ? "[parts " + std::to_string(i) + "-" + std::to_string(j) + " missing]"
                     : "[part " + std::to_string(i) + " missing]";
        i = j + 1;
    }
    return out;
}

// Footer detail: "3 parts" or "2 of 3 parts".
static inline std::string ltjDetail(const LtjGroup &g)
{
    const unsigned got = ltjGot(g);
    return got == g.total ? std::to_string(got) + " parts" : std::to_string(got) + " of " + std::to_string(g.total) + " parts";
}

enum LtjKind : uint8_t
{
    LTJ_PLAIN = 0,    // one ordinary text: text = body without marker, marker set
    LTJ_NEW = 1,      // first part of a long text: a new bubble with group gid
    LTJ_MERGED = 2,   // another part of an open text: the bubble of group gid changes, no new bubble
    LTJ_DUP = 3       // part number already there: nothing changes
};

struct LtjResult
{
    LtjKind kind = LTJ_PLAIN;
    uint16_t gid = 0;
    uint8_t marker = 0;
    uint8_t status = 0;     // weakest, group only
    uint8_t got = 0, total = 0;
    std::string text;       // text to show
};

// Scope of a bubble: conversation, sender, destination. The header is "path -> destination"; only the first call of the
// path (the sender) counts: the parts of one text can come over different relays or from a store node (LT-STORE-01).
static inline std::string ltjScope(const char *conversation, const char *header)
{
    const std::string h(header);
    const size_t arrow = h.find(" -> ");
    const size_t comma = h.find(',');
    std::string s = std::string(conversation) + "\n";
    if(arrow == std::string::npos || comma == std::string::npos || comma > arrow)
        return s + h;
    return s + h.substr(0, comma) + h.substr(arrow);
}

class LtJoin
{
public:
    // counter < 0: unknown (loaded from file), the text is never grouped. ts: monotonic milliseconds (wraps ok).
    LtjResult add(const std::string &scope, int counter, uint32_t ts, const char *body, size_t len, uint8_t status, uint32_t id)
    {
        LtjResult r;
        LongTextInfo info;
        if(counter < 0 || !ltParsePrefix(body, len, &info))
        {
            uint8_t skip = 0;
            r.marker = ltMarkerOf(body, len, &skip);
            if(skip >= len) { skip = 0; r.marker = 0; }   // a bare marker stays text
            r.text.assign(body + skip, len - skip);
            return r;
        }
        const std::string key = keyOf(scope, counter, info);
        const int open = openIndex(key, ts);
        LtjGroup *g = open < 0 ? nullptr : &groups_[open];
        r.kind = LTJ_MERGED;
        if(g == nullptr)
        {
            if(groups_.size() >= LTJ_MAX_GROUPS) groups_.erase(groups_.begin());
            groups_.emplace_back();
            g = &groups_.back();
            g->gid = next_gid_++;
            if(next_gid_ == 0) next_gid_ = 1;
            g->key = key;
            g->ts0 = ts;
            g->total = info.total;
            r.kind = LTJ_NEW;
        }
        if(g->part[info.part].have)
            r.kind = LTJ_DUP;
        else
        {
            LtjPart &p = g->part[info.part];
            p.have = true;
            p.st = status;
            p.id = id;
            p.piece.assign(body + info.prefix_len, len - info.prefix_len);
        }
        if(info.marker > g->marker) g->marker = info.marker;
        fill(*g, r);
        return r;
    }

    // The bubble of this text was deleted. 0 (not a long text) matches no group.
    void discard(uint16_t gid)
    {
        for(LtjGroup &g : groups_)
            if(g.gid == gid) g.discarded = true;
    }

    // true: a part of a deleted text. Ask before add(), and before anything is made for it.
    bool discarded(const std::string &scope, int counter, uint32_t ts, const char *body, size_t len) const
    {
        LongTextInfo info;
        if(counter < 0 || !ltParsePrefix(body, len, &info)) return false;
        const int i = openIndex(keyOf(scope, counter, info), ts);
        return i >= 0 && groups_[i].discarded;
    }

    // Delivery state of a part changed: the group it belongs to (0 if none), result filled.
    uint16_t setStatus(uint32_t id, uint8_t status, LtjResult *r)
    {
        if(id == 0) return 0;
        for(LtjGroup &g : groups_)
            for(unsigned i = 1; i <= g.total; i++)
                if(g.part[i].have && g.part[i].id == id)
                {
                    g.part[i].st = status;
                    fill(g, *r);
                    return g.gid;
                }
        return 0;
    }

    const LtjGroup *find(uint16_t gid) const
    {
        for(const LtjGroup &g : groups_)
            if(g.gid == gid) return &g;
        return nullptr;
    }

private:
    static std::string keyOf(const std::string &scope, int counter, const LongTextInfo &info)
    {
        return scope + "\n" + std::to_string(info.total) + "\n" + std::to_string(ltGroupKey((unsigned)counter, info.part));
    }

    // The group that takes parts of `key` at time ts, -1 if none. Only the newest text of a key can take parts.
    int openIndex(const std::string &key, uint32_t ts) const
    {
        for(size_t i = groups_.size(); i-- > 0;)
            if(groups_[i].key == key)
            {
                const int32_t d = (int32_t)(ts - groups_[i].ts0);
                return (d < 0 ? -(int64_t)d : (int64_t)d) <= (int64_t)LTJ_WINDOW_MS ? (int)i : -1;
            }
        return -1;
    }

    static void fill(const LtjGroup &g, LtjResult &r)
    {
        r.gid = g.gid;
        r.marker = g.marker;
        r.total = g.total;
        r.got = ltjGot(g);
        r.status = ltjWeakest(g);
        r.text = ltjText(g);
    }

    std::vector<LtjGroup> groups_;
    uint16_t next_gid_ = 1;
};
