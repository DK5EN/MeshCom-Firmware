// MC5-FORMAT-01 wave 2: cut a long user text into numbered parts (long text, type 6 / MeshCom 4 twin "(i/n) ").
// Pure C++: no Arduino, no String, no heap, no truncation. Host test: test/test_long_text.
//
// Wire form: 2..16 ordinary messages with consecutive message counters. Part text = [marker] "(i/n) " piece.
// marker = "[EMCOM] " or "[EMCOM!] " if the user's text began with it; repeated on every part, never inside the piece.
//
// CUT RULE (sender):
//   1. Text (marker included) <= budget: ONE message, sent unchanged, no prefix (a typed "(2/3) hi" stays as typed).
//   2. Else a piece is cut AFTER the last space that fits (that space STAYS at the END of the piece). No such space
//      (or the space is the first byte of the piece): cut at the last UTF-8 character boundary that fits, never
//      inside a character.
//   3. The prefix length depends on the digits of i and n ("(9/10) " is one byte longer than "(9/9) "); every part
//      is planned with its own prefix, so the plan is right at 9/10 and 16/17.
//   4. A text that needs more than maxParts parts, or a budget leaving < 4 bytes for the piece: parts = 0, not sent.
//
// JOIN RULE (web GUI, display, any receiver): strip the optional marker and the prefix of each part, CONCATENATE the
// pieces in part order with NOTHING in between. Do not insert a space, do not trim. Spaces live inside the pieces, so
// a cut at a space and a forced cut inside a word need no marker and the result is byte-identical to the original.
// Consequence: a part may end with a space; no code may trim payload tail spaces (send path checked:
// sendMessage() decode loop, aprsFrameFits() charset filter, encodeAPRS()).
// Group key of a part: (counter - (part-1)) mod 1000, see ltGroupKey(). Key = sender, destination, total, that value.
//
// Stack: LongTextPlan = 36 bytes; ltBuildPart() keeps no buffer (the caller owns the output, max 255 + NUL); the
// planner uses a handful of ints. No recursion.
#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define LT_MAX_PARTS 16
#define LT_MIN_PIECE 4   // a UTF-8 character is up to 4 bytes: a smaller piece budget could not make progress

enum LongTextMarker : uint8_t { LT_MARK_NONE = 0, LT_MARK_EMCOM = 1, LT_MARK_EMCOM_URGENT = 2 };

struct LongTextPlan
{
    uint8_t parts;                   // 1 = fits (no prefix), 2..16
    uint8_t marker;                  // LongTextMarker, repeated on every part when parts > 1
    uint8_t skip;                    // bytes of the marker at the start of the user text (0, 8, 9)
    uint16_t end[LT_MAX_PARTS];      // end offset of piece i in the user text; piece i starts at end[i-1] (end[-1] = skip)
};

// Marker at the start of the text: "[EMCOM] " (8 bytes) or "[EMCOM!] " (9 bytes).
static inline uint8_t ltMarkerOf(const char *text, size_t len, uint8_t *skip)
{
    if(len >= 9 && memcmp(text, "[EMCOM!] ", 9) == 0) { *skip = 9; return LT_MARK_EMCOM_URGENT; }
    if(len >= 8 && memcmp(text, "[EMCOM] ", 8) == 0)  { *skip = 8; return LT_MARK_EMCOM; }
    *skip = 0;
    return LT_MARK_NONE;
}

static inline size_t ltDigits(unsigned v) { return v >= 10 ? 2 : 1; }

// Bytes in front of the piece of part i (1-based) of n.
static inline size_t ltPrefixLen(uint8_t marker, unsigned i, unsigned n)
{
    return (size_t)(marker == LT_MARK_EMCOM ? 8 : marker == LT_MARK_EMCOM_URGENT ? 9 : 0) + 4 + ltDigits(i) + ltDigits(n);
}

// %-escapes that sendMessage() decodes (loop_functions.cpp, "umwandeln %F0%9F%98%80%"): a leading "%C2" (2 bytes, 6
// characters), "%EF" / "%E2" (3 bytes, 9), "%F0" (4 bytes, 12), and "%0A" (a space, 3). Same test as there, on 3 bytes.
// Returns the length of the escape that starts at pos, 0 if none (clipped at len).
static inline size_t ltEscapeLen(const char *s, size_t len, size_t pos)
{
    if(pos + 3 > len || s[pos] != '%')
        return 0;
    size_t n = 0;
    if(memcmp(s + pos, "%0A", 3) == 0) n = 3;
    else if(memcmp(s + pos, "%C2", 3) == 0) n = 6;
    else if(memcmp(s + pos, "%EF", 3) == 0 || memcmp(s + pos, "%E2", 3) == 0) n = 9;
    else if(memcmp(s + pos, "%F0", 3) == 0) n = 12;
    return pos + n > len ? len - pos : n;
}

// Bytes sendMessage() makes of s[0..len) (what it checks against MSG_TEXT_TOTAL_MAX). No escape: len.
static inline size_t ltDecodedLen(const char *s, size_t len)
{
    size_t out = 0;
    for(size_t i = 0; i < len; out++)
    {
        const size_t n = ltEscapeLen(s, len, i);
        i += n ? n : 1;
        if(n > 3)
            out += n / 3 - 1;
    }
    return out;
}

// A cut at e must not fall inside an escape: pull it back to the escape's start. 0 if that leaves the piece empty.
static inline size_t ltEscapeFloor(const char *text, size_t start, size_t e, size_t len)
{
    for(size_t s = e; s-- > start && e - s < 12;)
        if(text[s] == '%' && s + ltEscapeLen(text, len, s) > e)
            return s > start ? s : 0;
    return e;
}

// End of the piece that starts at `start` with at most `room` bytes; 0 if no progress is possible.
static inline size_t ltCut(const char *text, size_t start, size_t len, size_t room)
{
    if(len - start <= room)
        return len;
    size_t limit = start + room;                       // text[limit] exists, the piece is text[start..end)
    for(size_t p = limit; p-- > start + 1;)            // last space with index > start whose end fits
        if(text[p] == ' ')
            return p + 1;
    size_t e = limit;
    while(e > start && ((unsigned char)text[e] & 0xC0) == 0x80)
        e--;                                           // never inside a character
    e = ltEscapeFloor(text, start, e, len);            // never inside a %-escape either
    return e > start ? e : 0;
}

// Plan the parts. budget = bytes the caller allows for one part's text. Returns the number of parts
// (1 = fits as is, 0 = cannot be sent) and fills `plan`.
static inline uint8_t ltPlan(const char *text, size_t len, size_t budget, uint8_t maxParts, LongTextPlan *plan)
{
    memset(plan, 0, sizeof(*plan));
    if(text == NULL || len == 0)
        return 0;
    if(len <= budget)
    {
        plan->parts = 1;
        plan->end[0] = (uint16_t)len;
        return 1;
    }
    if(len > 0xFFFF)
        return 0;
    if(maxParts > LT_MAX_PARTS)
        maxParts = LT_MAX_PARTS;
    uint8_t skip = 0;
    const uint8_t marker = ltMarkerOf(text, len, &skip);
    if(skip >= len)
        return 0;
    for(unsigned n = 2; n <= maxParts; n++)
    {
        size_t pos = skip;
        unsigned j = 0;
        uint16_t ends[LT_MAX_PARTS];
        bool ok = true;
        while(pos < len)
        {
            if(j >= n) { ok = false; break; }
            const size_t pre = ltPrefixLen(marker, j + 1, n);
            if(budget < pre + LT_MIN_PIECE) { ok = false; break; }
            const size_t e = ltCut(text, pos, len, budget - pre);
            if(e == 0) { ok = false; break; }
            ends[j++] = (uint16_t)e;
            pos = e;
        }
        if(ok && j == n)
        {
            plan->parts = (uint8_t)n;
            plan->marker = marker;
            plan->skip = skip;
            memcpy(plan->end, ends, n * sizeof(uint16_t));
            return plan->parts;
        }
    }
    return 0;
}

// Write the text of part `idx` (0-based) to out. parts == 1: the text unchanged. Returns the length (without NUL),
// 0 if idx is out of range or cap is too small (out[0] = 0 then). Never truncates.
static inline size_t ltBuildPart(const char *text, size_t len, const LongTextPlan *plan, unsigned idx, char *out, size_t cap)
{
    if(cap > 0)
        out[0] = 0;
    if(plan->parts == 0 || idx >= plan->parts)
        return 0;
    size_t a, b, n = 0;
    if(plan->parts == 1)
    {
        a = 0;
        b = len;
    }
    else
    {
        a = idx == 0 ? plan->skip : plan->end[idx - 1];
        b = plan->end[idx];
        const size_t pre = ltPrefixLen(plan->marker, idx + 1, plan->parts);
        if(pre + (b - a) + 1 > cap)
            return 0;
        const char *m = plan->marker == LT_MARK_EMCOM_URGENT ? "[EMCOM!] " : plan->marker == LT_MARK_EMCOM ? "[EMCOM] " : "";
        n = strlen(m);
        memcpy(out, m, n);
        const unsigned i = idx + 1, t = plan->parts;
        out[n++] = '(';
        if(i >= 10) out[n++] = (char)('0' + i / 10);
        out[n++] = (char)('0' + i % 10);
        out[n++] = '/';
        if(t >= 10) out[n++] = (char)('0' + t / 10);
        out[n++] = (char)('0' + t % 10);
        out[n++] = ')';
        out[n++] = ' ';
    }
    if(n + (b - a) + 1 > cap)
        return 0;
    memcpy(out + n, text + a, b - a);
    n += b - a;
    out[n] = 0;
    return n;
}

// The text part (after the {DEST} part, after the %-decode) may be split. Never: texts starting with '{' ({ping},
// {CET}, {MCP}, {SET}), RM1 frames and replies (dmTextIsRm1Frame(): exact leading "RM1 "), a KISS client's message.
// N form: text need not be NUL-terminated.
static inline bool ltMaySplitN(const char *text, size_t len, bool fromKissClient)
{
    if(fromKissClient || text == NULL || len == 0 || text[0] == '{')
        return false;
    return !(len >= 4 && memcmp(text, "RM1 ", 4) == 0);   // same test as dmTextIsRm1Frame() in dm_text_escape.h
}

static inline bool ltMaySplit(const char *text, bool fromKissClient)
{
    return ltMaySplitN(text, text ? strlen(text) : 0, fromKissClient);
}

// Receiver side.
struct LongTextInfo
{
    uint8_t marker;       // LongTextMarker in front of the prefix
    uint8_t part;         // 1..total
    uint8_t total;        // 2..16
    uint8_t prefix_len;   // bytes before the piece (marker + "(i/n) ")
};

static inline bool ltReadNum(const char *s, size_t len, size_t *pos, unsigned *v)
{
    size_t p = *pos;
    if(p >= len || s[p] < '1' || s[p] > '9')    // no leading zero, no sign, not empty
        return false;
    unsigned x = (unsigned)(s[p++] - '0');
    if(p < len && s[p] >= '0' && s[p] <= '9')
        x = x * 10 + (unsigned)(s[p++] - '0');
    if(p < len && s[p] >= '0' && s[p] <= '9')   // three digits
        return false;
    *v = x;
    *pos = p;
    return true;
}

// Strict: [marker] "(" part "/" total ") " piece; decimal without leading zeros, total 2..16, part 1..total, one space,
// at least one byte of piece. Anything else is an ordinary text (false).
static inline bool ltParsePrefix(const char *text, size_t len, LongTextInfo *info)
{
    uint8_t skip = 0;
    const uint8_t marker = ltMarkerOf(text, len, &skip);
    size_t p = skip;
    unsigned part = 0, total = 0;
    if(p >= len || text[p] != '(')
        return false;
    p++;
    if(!ltReadNum(text, len, &p, &part) || p >= len || text[p] != '/')
        return false;
    p++;
    if(!ltReadNum(text, len, &p, &total) || p + 2 > len || text[p] != ')' || text[p + 1] != ' ')
        return false;
    p += 2;
    if(p >= len || total < 2 || total > LT_MAX_PARTS || part < 1 || part > total)
        return false;
    info->marker = marker;
    info->part = (uint8_t)part;
    info->total = (uint8_t)total;
    info->prefix_len = (uint8_t)p;
    return true;
}

// Counter (0..999) of part 1 from the counter of part `part` (1-based).
static inline unsigned ltGroupKey(unsigned counter, unsigned part)
{
    return (counter % 1000 + 1000 - ((part - 1) % 1000)) % 1000;
}

// ---------------------------------------------------------------------------------------------------------------
// Send side (src/long_text_send.cpp calls this with the real sendMessage()). Pure: the host test uses a fake.
//
// Each part goes through the unchanged sendMessage() as ":" [":"] {DEST} part-text, so ids, DM ACK and repeats,
// statistics, upload and echo work per part as for any message. What can make sendMessage() refuse a part is its
// 160 byte limit (the {DEST} counts) and aprsFrameFits(): 6 + source + 1 + path + 1 + payload + reserve <= frame
// limit, reserve = hops * MC_HOP_PATH_RESERVE (+4 for a DM's "{NNN"), path = [via ","] dest. ltPartBudget() is that
// sum solved for the payload, so a part within it is never refused for its length.
#define LT_SEND_PARTS 5    // at most this many parts per long text (ring slots, air time)
#define LT_WIRE_MAX   160  // whole string incl. {DEST}; sendMessage() itself takes MSG_TEXT_TOTAL_MAX
#define LT_RAW_MAX    199  // sendMessage(): bytes it reads before the %-decode (msg_text_check)

struct LtBudgetIn
{
    uint8_t srcLen;        // strlen(node_call)
    uint8_t viaLen;        // strlen(node_via) if the path carries it, else 0 (adds "," too)
    uint8_t destLen;       // name inside {...}, 0 without {DEST} (the path then holds "*")
    bool tag;              // a {DEST} is in front
    bool dm;               // destination is a station, not a group: "{NNN" follows
    uint8_t hops;          // max_hop_text & 0x0F
    uint8_t hopReserve;    // MC_HOP_PATH_RESERVE
    uint16_t frameLimit;   // UDP_TX_BUF_SIZE - 10
};

// Bytes of payload one part may have (prefix included). 0 if nothing fits.
static inline size_t ltPartBudget(const LtBudgetIn *b)
{
    const size_t dest = b->tag ? (b->destLen ? b->destLen : 1) : 1;   // "{}" falls back to "*"-like short path
    const size_t path = dest + (b->viaLen ? (size_t)b->viaLen + 1 : 0);
    const size_t fixed = 6 + (size_t)b->srcLen + 1 + path + 1 + (size_t)b->hops * b->hopReserve + (b->dm ? 4 : 0);
    const size_t frame = b->frameLimit > fixed ? b->frameLimit - fixed : 0;
    const size_t tagLen = b->tag ? (size_t)b->destLen + 2 : 0;
    const size_t wire = LT_WIRE_MAX > tagLen ? LT_WIRE_MAX - tagLen : 0;
    return frame < wire ? frame : wire;
}

struct LtSendEnv
{
    LtBudgetIn base;       // destLen, tag and dm are filled per text
    uint8_t maxParts;      // LT_SEND_PARTS
    int  (*send)(void *ctx, char *msg, int len, unsigned int *id);                       // sendMessage(), 0 = OK
    int  (*room)(void *ctx, unsigned parts, const char *dst, const char *text);          // 0 = go on, else refusal
    bool (*isDm)(void *ctx, const char *dst);                                            // station, not a group
    void *ctx;
};

struct LtSendOut
{
    unsigned int first;    // message id of the first part (of the one message if not split)
    uint8_t parts;         // parts planned (1 = sent as one message)
    uint8_t sent;          // parts that went out
};

#define LT_ERR_INTERNAL (-3)   // = BP_SEND_INVALID

// Send `text` (the form sendMessage() takes) as one message or as numbered parts. Returns sendMessage()'s result.
// buf/cap: the caller's one part buffer, at least 3 + LT_WIRE_MAX + 1 bytes. Everything that is not a plain text
// longer than one message (commands, {..} texts, RM1, a text that fits, one that 5 parts cannot carry) is ONE call
// with the caller's bytes, so every behaviour and error message of today stays.
static inline int ltSendText(const char *text, size_t len, const LtSendEnv *env, char *buf, size_t cap, LtSendOut *out)
{
    memset(out, 0, sizeof(*out));
    out->parts = 1;
#define LT_SINGLE() do { const int rc_ = env->send(env->ctx, (char *)text, (int)len, &out->first); out->sent = rc_ == 0; return rc_; } while(0)
    if(text == NULL || len == 0 || text[0] == '-')
        LT_SINGLE();
    size_t lead = 0;                                   // ':' or "::" as sendMessage() reads it
    if(text[0] == ':')
        lead = (len > 1 && text[1] == ':') ? 2 : 1;
    size_t clen = 0;                                   // sendMessage() takes len bytes from text + lead
    while(clen < len && text[lead + clen])
        clen++;
    const char *body = text + lead;
    size_t tagLen = 0;
    char dst[12] = {0};
    LtBudgetIn b = env->base;
    b.tag = false;
    b.dm = false;
    b.destLen = 0;
    if(clen > 0 && body[0] == '{')
    {
        size_t i = 1;
        while(i < clen && i < 11 && body[i] != '}')
            i++;
        if(i >= clen || i >= 11 || body[i] != '}' || memchr(body, '%', i) != NULL)
            LT_SINGLE();                               // no {DEST}: a '{' text, never split
        tagLen = i + 1;
        memcpy(dst, body + 1, i - 1);
        b.tag = true;
        b.destLen = (uint8_t)(i - 1);
        b.dm = env->isDm(env->ctx, dst);
    }
    const char *tp = body + tagLen;
    const size_t tlen = clen - tagLen;
    if(!ltMaySplitN(tp, tlen, false))
        LT_SINGLE();
    const size_t budget = ltPartBudget(&b);
    // clen: an escaped text can fit decoded and still be longer than what sendMessage() reads; it would cut it silently
    if((ltDecodedLen(tp, tlen) <= budget && clen <= LT_RAW_MAX) || lead + tagLen + budget + 1 > cap)
        LT_SINGLE();                                   // fits (or cannot be planned): sendMessage() decides
    LongTextPlan plan;
    const uint8_t n = ltPlan(tp, tlen, budget, env->maxParts, &plan);
    if(n < 2)
        LT_SINGLE();                                   // 5 parts cannot carry it: sendMessage() refuses with its notice
    out->parts = n;
    int rc = env->room(env->ctx, n, dst, tp);
    if(rc != 0)
        return rc;
    memcpy(buf, text, lead + tagLen);                  // ":" "{DEST}" exactly as the caller wrote them
    for(unsigned i = 0; i < n; i++)
    {
        const size_t m = ltBuildPart(tp, tlen, &plan, i, buf + lead + tagLen, cap - lead - tagLen);
        if(m == 0)
            return LT_ERR_INTERNAL;
        rc = env->send(env->ctx, buf, (int)(lead + tagLen + m), i == 0 ? &out->first : NULL);
        if(rc != 0)
            return rc;
        out->sent++;
    }
    return 0;
#undef LT_SINGLE
}
