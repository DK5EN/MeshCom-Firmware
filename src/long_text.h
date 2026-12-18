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
static inline bool ltMaySplit(const char *text, bool fromKissClient)
{
    if(fromKissClient || text == NULL || text[0] == 0 || text[0] == '{')
        return false;
    return strncmp(text, "RM1 ", 4) != 0;   // same test as dmTextIsRm1Frame() in dm_text_escape.h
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
