// emcom_rank.h -- EMCOM text frames leave a node before other traffic (campaign MC5-FORMAT-01, docs/campaign-mc5-format-20261218.md).
// Pure header (no Arduino, no globals); the ring (txring_functions.cpp) owns one table and one rank byte per slot.
//
// Two separate things, so the relays of one EMCOM group message do not all draw the short class 1 back-off:
//   - ORDER (who is sent / evicted first): emcomOrderKey(), smaller = earlier. ACK, EMCOM urgent, EMCOM, then everything else
//     as before (its priority class 1..6 in the old order).
//   - TIMING (back-off before sending): emcomTimingPrio(). An own EMCOM text keeps the class it has today (1 or 2); a relayed
//     one (class 3 today) is timed as class 2, not class 1. ringPriority[] keeps the old class, so counters, TTL and displays
//     per class are unchanged; only the back-off asks emcomTimingPrio().
//
// Only active when MC5_ENABLED is set (EMCOM_RANK_ENABLED): without it every function here returns the old behaviour and the
// ring does not even allocate the rank bytes.
//
// Misuse cap: a sender (source call, own node included) gets the rank for at most EMCOM_CAP_MSGS messages within
// EMCOM_CAP_WINDOW_MS. Parts "(i/n)" of one long text and repeats of one message id count as ONE message. Above the cap the
// frame is queued exactly as without this file (never dropped, text untouched).
#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "configuration_global.h"
#include "long_text.h"

#ifndef MC5_ENABLED
#define MC5_ENABLED 0
#endif
#define EMCOM_RANK_ENABLED MC5_ENABLED

#define EMCOM_CAP_MSGS       5          // messages per sender that get the rank within the window
#define EMCOM_CAP_WINDOW_MS  600000UL   // 10 minutes
#define EMCOM_SENDERS        8          // table size; the sender idle longest is replaced
#define EMCOM_TICK_SHIFT     10         // time stamps are millis() >> 10 (1.024 s) in 16 bit: 2^32 ms is a whole number of 2^16 ticks, so the wrap is seamless
#define EMCOM_WINDOW_TICKS   586        // ceil(EMCOM_CAP_WINDOW_MS / 1024)

// Rank of a queued frame (ringRank[]).
#define EMCOM_RANK_NONE    0
#define EMCOM_RANK_EMCOM   1
#define EMCOM_RANK_URGENT  2

// 16 bit hashes (FNV-1a folded). A collision merges two senders or two messages in the table: the effect is only that a
// frame is counted once instead of twice or shares a sender's budget, never a drop.
static inline uint16_t emcomHash16(const uint8_t *p, size_t n, uint16_t seed)
{
    uint32_t h = 2166136261u ^ seed;
    for(size_t i = 0; i < n; i++)
        h = (h ^ p[i]) * 16777619u;
    return (uint16_t)(h ^ (h >> 16));
}

struct EmcomSender
{
    uint16_t call;                 // hash of the call, 0 = slot free
    uint16_t lastTick;             // last use, to replace the sender idle longest
    uint8_t  n;                    // messages in key[]/tick[]
    uint8_t  logged;               // cap line already printed for this burst
    uint16_t key[EMCOM_CAP_MSGS];  // message hash
    uint16_t tick[EMCOM_CAP_MSGS]; // time stamp of the first sight
};

struct EmcomTable                  // 8 * 26 + 8 = 216 bytes
{
    EmcomSender s[EMCOM_SENDERS];
    uint32_t lastMs;               // time of the last call: after a pause of a whole window everything is stale
    uint8_t  used;                 // 0 until the first call
};

static inline void emcomTableInit(EmcomTable *t) { memset(t, 0, sizeof(*t)); }

// Admit one message of `call` (callLen bytes) with message hash `key` at now_ms.
// true: it gets the rank (new and below the cap, or a repeat of one already counted).
// false: over the cap, treat the frame as today. *capHit is set once per burst, when the sender is first refused.
static inline bool emcomCapAdmit(EmcomTable *t, const char *call, size_t callLen, uint16_t key, uint32_t now_ms, bool *capHit)
{
    *capHit = false;
    const uint16_t tick = (uint16_t)(now_ms >> EMCOM_TICK_SHIFT);
    if(!t->used || (uint32_t)(now_ms - t->lastMs) >= EMCOM_CAP_WINDOW_MS)
        memset(t, 0, sizeof(*t));
    t->used = 1;
    t->lastMs = now_ms;

    // forget expired messages of every sender (keeps the 16 bit time stamps from wrapping into "young")
    for(int i = 0; i < EMCOM_SENDERS; i++)
    {
        EmcomSender *s = &t->s[i];
        if(s->call == 0)
            continue;
        uint8_t k = 0;
        for(uint8_t j = 0; j < s->n; j++)
            if((uint16_t)(tick - s->tick[j]) < EMCOM_WINDOW_TICKS)
            {
                s->key[k] = s->key[j];
                s->tick[k] = s->tick[j];
                k++;
            }
        s->n = k;
        if(k < EMCOM_CAP_MSGS)
            s->logged = 0;
        if(k == 0 && (uint16_t)(tick - s->lastTick) >= EMCOM_WINDOW_TICKS)
            s->call = 0;
    }

    uint16_t h = emcomHash16((const uint8_t *)call, callLen, 0x4543);
    if(h == 0)
        h = 1;
    EmcomSender *s = NULL, *oldest = &t->s[0], *freeSlot = NULL;
    for(int i = 0; i < EMCOM_SENDERS; i++)
    {
        EmcomSender *c = &t->s[i];
        if(c->call == h) { s = c; break; }
        if(c->call == 0) { if(!freeSlot) freeSlot = c; }
        else if((uint16_t)(tick - c->lastTick) > (uint16_t)(tick - oldest->lastTick) || oldest->call == 0)
            oldest = c;
    }
    if(!s)
    {
        s = freeSlot ? freeSlot : oldest;
        memset(s, 0, sizeof(*s));
        s->call = h;
    }
    s->lastTick = tick;

    for(uint8_t j = 0; j < s->n; j++)
        if(s->key[j] == key)
            return true;                       // repeat or further part of a message already counted
    if(s->n < EMCOM_CAP_MSGS)
    {
        s->key[s->n] = key;
        s->tick[s->n] = tick;
        s->n++;
        return true;
    }
    if(!s->logged)
    {
        s->logged = 1;
        *capHit = true;
    }
    return false;
}

// What a text frame says about itself, before the cap.
struct EmcomFrameInfo
{
    uint8_t  marker;       // LT_MARK_NONE / LT_MARK_EMCOM / LT_MARK_EMCOM_URGENT
    uint8_t  callLen;      // source call, up to 11
    char     call[12];
    uint16_t key;          // message hash (id core, or group key of a long text)
};

// frame as in the ring (ringBuffer[slot] + 2): [0]=0x3A, [1..4]=id little endian, [5]=flags, [6..]="SRC[,via]>DEST[,via]:" text NUL.
// true only for a text frame whose text starts with "[EMCOM] " or "[EMCOM!] " followed by at least one byte.
static inline bool emcomParseFrame(const uint8_t *frame, size_t len, EmcomFrameInfo *out)
{
    if(len < 8 || frame[0] != MSG_TYPE_TEXT)
        return false;
    size_t i = 6, srcEnd = 0, dstStart = 0, dstEnd = 0;
    for(; i < len; i++)
    {
        if(!srcEnd && (frame[i] == '>' || frame[i] == ','))
            srcEnd = i;
        if(!dstStart && frame[i] == '>')
            dstStart = i + 1;
        if(frame[i] == ':')
            break;
    }
    if(i >= len || !srcEnd || !dstStart)
        return false;
    dstEnd = i;
    size_t t = i + 1, e = t;
    while(e < len && frame[e] != 0x00)
        e++;
    const char *text = (const char *)frame + t;
    const size_t n = e - t;
    uint8_t skip = 0;
    const uint8_t marker = ltMarkerOf(text, n, &skip);
    if(marker == LT_MARK_NONE || n <= skip)
        return false;
    out->marker = marker;
    out->callLen = (uint8_t)((srcEnd - 6) > 11 ? 11 : (srcEnd - 6));
    memcpy(out->call, frame + 6, out->callLen);
    out->call[out->callLen] = 0;

    const uint32_t id = (uint32_t)frame[1] | ((uint32_t)frame[2] << 8) | ((uint32_t)frame[3] << 16) | ((uint32_t)frame[4] << 24);
    const uint16_t dh = emcomHash16(frame + dstStart, dstEnd - dstStart, 0);
    LongTextInfo lt;
    if(ltParsePrefix(text, n, &lt) && (id & 0x3FF) <= 999)
    {
        const unsigned g = ltGroupKey(id & 0x3FF, lt.part);
        const uint8_t k[4] = { lt.total, (uint8_t)g, (uint8_t)(g >> 8), (uint8_t)(0x80 | marker) };
        out->key = emcomHash16(k, sizeof(k), dh);
    }
    else
    {
        const uint8_t k[4] = { (uint8_t)id, (uint8_t)(id >> 8), (uint8_t)(id >> 16), (uint8_t)(id >> 24) };
        out->key = emcomHash16(k, sizeof(k), dh);
    }
    return true;
}

// Order key, smaller goes first (and is evicted last): 0 ACK, 1 EMCOM urgent, 2 EMCOM, 2 + priority class for the rest
// (a class 1 DM is 3, ..., KISS 8). Without the flag: the priority class itself, as before.
static inline uint8_t emcomOrderKey(bool enabled, uint8_t rank, uint8_t prio, bool isAck)
{
    if(!enabled)
        return prio;
    if(rank == EMCOM_RANK_URGENT) return 1;
    if(rank == EMCOM_RANK_EMCOM)  return 2;
    if(prio == MSG_PRIO_CRITICAL && isAck) return 0;
    return (uint8_t)(2 + prio);
}

// Class for the back-off: a relayed EMCOM text (class 3) is timed as class 2; everything else keeps its class.
static inline uint8_t emcomTimingPrio(bool enabled, uint8_t rank, uint8_t prio)
{
    return (enabled && rank != EMCOM_RANK_NONE && prio == MSG_PRIO_NORMAL) ? (uint8_t)MSG_PRIO_HIGH : prio;
}
