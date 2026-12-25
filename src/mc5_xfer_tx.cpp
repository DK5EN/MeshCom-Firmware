// MC5-APP-01: outgoing transfer (Mc5XferTx). States and timeouts: docs/architecture/13-mc5-frame-format.md, "Transfer: states and
// timeouts". Pure state machine: no radio, no heap, no static RAM; time and airtime come from the caller.
#include <string.h>

#include "mc5_body.h"
#include "mc5_xfer.h"

namespace
{
enum Phase : uint8_t
{
    P_IDLE = 0,
    P_SEEK,       // flooded offers, waiting for accept
    P_GREET,      // targeted offers, waiting for accept
    P_SEND,       // blocks of the window
    P_POLL,       // poll block out, waiting for the status
    P_POLL_DUE,   // the poll block (the last one sent) must go out again
    P_VERIFY,     // all confirmed, waiting for "done"
    P_CANCEL_TX,  // a "cancelled" status for the receiver is due
    P_END         // only the final REPORT is due
};

const uint8_t kNone = 0xFF;                 // no block (indexes are 0..254)
const uint32_t kWatchdogMs = 600000u;       // send: nothing sent and nothing confirmed for so long ends the transfer
const uint32_t kCancelGiveUpMs = 60000u;    // the cancelled status is dropped if the radio never gets free
const uint32_t kSentWaitMs = 90000u;        // above the 60 s a frame may wait in the radio queue (mc5_app.cpp, kCancelQueueMs): a SEND that mc5TxSent() never reports is taken as sent
const uint8_t kHdrBase = 20;                // estimate of the frame header (own call, id, flags) for air(); plus 2 per relay hash

bool tLe(uint32_t now, uint32_t t) { return (int32_t)(now - t) >= 0; }   // now has reached t

bool sameStation(const Mc5Station &a, const Mc5Station &b)
{
    if (a.ssid != b.ssid)
        return false;
    for (size_t i = 0; i < sizeof a.call; i++)
    {
        if (a.call[i] != b.call[i])
            return false;
        if (a.call[i] == 0)
            return true;
    }
    return false;   // not terminated: never a valid station
}

bool has(const Mc5XferTx &t, unsigned i) { return (t.map[i >> 3] & (0x80u >> (i & 7))) != 0; }

unsigned confirmed(const Mc5XferTx &t)
{
    unsigned n = 0;
    for (unsigned i = 0; i < t.total; i++)
        n += has(t, i) ? 1u : 0u;
    return n;
}

int nextMissing(const Mc5XferTx &t, unsigned from)
{
    for (unsigned i = from; i < t.total; i++)
        if (!has(t, i))
            return (int)i;
    return -1;
}

uint32_t airOf(const Mc5XferTx &t, size_t bodyLen, unsigned relays)
{
    return t.air(bodyLen + kHdrBase + 2u * relays);
}

uint32_t shareMs(const Mc5XferTx &t, size_t bodyLen)
{
    return 2u * (t.path.count + 1u) * airOf(t, bodyLen, t.path.count);
}

// Offer there and answer back, 5 stations at most each way: airtime, and the hold that every station adds before it sends.
uint32_t waitFloodMs(const Mc5XferTx &t) { return MC5_APP_WAIT_MS + 2u * 5u * (t.air(150) + MC5_HOLD_F_MAX_MS) + MC5_MARGIN_MS; }
uint32_t waitTargetedMs(const Mc5XferTx &t)
{
    return MC5_APP_WAIT_MS + 2u * (t.path.count + 1u) * (t.air(242) + MC5_HOLD_T_MAX_MS) + MC5_MARGIN_MS;
}

unsigned blockLenOf(const Mc5XferTx &t, unsigned index)
{
    if (index + 1u < t.total)
        return t.offer.blockLen;
    return t.offer.size - (unsigned)(t.total - 1u) * t.offer.blockLen;
}

void clearCache(Mc5XferTx &t)
{
    for (int i = 0; i < 2; i++)
    {
        t.cacheIdx[i] = kNone;
        t.cacheLen[i] = 0;
    }
    t.needAsked = false;
}

int slotOf(const Mc5XferTx &t, unsigned index)
{
    for (int i = 0; i < 2; i++)
        if (t.cacheIdx[i] == index)
            return i;
    return -1;
}

void finish(Mc5XferTx &t, uint8_t state, uint8_t reason)
{
    t.state = state;
    t.reason = reason;
    t.reportDue = true;
    t.phase = P_END;
}

void reseek(Mc5XferTx &t, uint32_t now)
{
    t.floods++;
    t.havePath = false;
    t.path.count = 0;
    t.offer.hasBack = false;
    t.phase = P_SEEK;
    t.offers = 0;
    t.tries = 0;
    t.winLeft = 0;
    t.cursor = 0;
    t.pollIdx = kNone;
    t.tDeadline = now;
    clearCache(t);
}

void enterVerify(Mc5XferTx &t, uint32_t now)
{
    t.phase = P_VERIFY;
    t.tries = 0;
    t.tDeadline = now + MC5_VERIFY_MS;
}

// The sender's own failure or timeout after the receiver heard of the transfer: it is told, then the app.
void cancelOwn(Mc5XferTx &t, uint8_t reason, uint32_t now)
{
    t.state = MC5_X_CANCELLED;
    t.reason = reason;
    t.reportDue = true;
    t.phase = P_CANCEL_TX;
    t.tDeadline = now + kCancelGiveUpMs;
}

bool emitOffer(Mc5XferTx &t, bool targeted, Mc5XferOut &out)
{
    Mc5Offer o = t.offer;
    o.hasBack = targeted && t.offer.hasBack;
    int n = mc5T19Encode(o, out.body, sizeof out.body);
    if (n <= 0)
        return false;
    out.type = MC5_T_OFFER;
    out.targeted = targeted;
    out.path = Mc5Path();
    if (targeted)
        out.path = t.path;
    out.len = (uint8_t)n;
    return true;
}

bool emitBlock(Mc5XferTx &t, unsigned index, bool poll, Mc5XferOut &out)
{
    int s = slotOf(t, index);
    if (s < 0 || t.cacheLen[s] == 0)
        return false;
    Mc5Block b;
    memset(&b, 0, sizeof b);
    b.to = t.offer.to;
    b.xid = t.offer.xid;
    b.index = (uint8_t)index;
    b.poll = poll;
    b.data = t.cache[s];
    b.len = t.cacheLen[s];
    int n = mc5T20Encode(b, out.body, sizeof out.body);
    if (n <= 0)
        return false;
    out.type = MC5_T_BLOCK;
    out.targeted = true;
    out.path = t.path;
    out.len = (uint8_t)n;
    return true;
}

bool emitCancel(Mc5XferTx &t, Mc5XferOut &out)
{
    Mc5Status s;
    memset(&s, 0, sizeof s);
    s.to = t.offer.to;
    s.xid = t.offer.xid;
    s.state = MC5_X_CANCELLED;
    s.reason = t.reason;
    int n = mc5T21Encode(s, out.body, sizeof out.body);
    if (n <= 0)
        return false;
    out.type = MC5_T_STATUS;
    out.targeted = t.havePath;
    out.path = Mc5Path();
    if (t.havePath)
        out.path = t.path;
    out.len = (uint8_t)n;
    return true;
}

void fillNeed(Mc5XferOut &out, const Mc5XferTx &t, unsigned index, unsigned count)
{
    out.xid = t.offer.xid;
    out.index = (uint8_t)index;
    out.count = (uint8_t)count;
}

// SEND: ask the app for what is missing, or send the next block. Returns false when nothing can be done yet.
// The channel share is over, and the first relay has passed the last block on (or was not heard for too long).
bool mayBlock(const Mc5XferTx &t, uint32_t now) { return tLe(now, t.tNext) && (!t.waitEcho || tLe(now, t.tEchoEnd)); }

Mc5Do stepSend(Mc5XferTx &t, bool radioFree, Mc5XferOut &out, uint32_t now)
{
    if ((int32_t)(now - t.tDeadline) >= 0)   // last net: tDeadline is the watchdog in send; no block, no progress for 10 minutes
    {
        finish(t, MC5_X_FAILED, MC5_R_TIMEOUT);
        return MC5_DO_NOTHING;
    }
    if (t.winLeft == 0)   // a new window starts at the cursor, wrapping once
    {
        int w = nextMissing(t, t.cursor);
        if (w < 0 && t.cursor > 0)
        {
            t.cursor = 0;
            w = nextMissing(t, 0);
        }
        if (w < 0)
        {
            enterVerify(t, now);
            return MC5_DO_NOTHING;
        }
        t.winLeft = MC5_WINDOW;
        t.cursor = (uint8_t)w;
    }
    int w0 = nextMissing(t, t.cursor);
    if (w0 < 0)   // the map grew during the window
    {
        if (t.winLeft < MC5_WINDOW && t.pollIdx != kNone && slotOf(t, t.pollIdx) >= 0)
            t.phase = P_POLL_DUE;   // the block sent last carries the poll
        else
            t.winLeft = 0;
        return MC5_DO_NOTHING;
    }
    int w1 = (t.winLeft > 1 && w0 + 1 < t.total && !has(t, (unsigned)w0 + 1)) ? w0 + 1 : -1;   // contiguous only: one NEED covers both

    for (int i = 0; i < 2; i++)   // what is not wanted and is not the poll block goes
        if (t.cacheIdx[i] != kNone && t.cacheIdx[i] != t.pollIdx && t.cacheIdx[i] != w0 && t.cacheIdx[i] != w1)
        {
            t.cacheIdx[i] = kNone;
            t.cacheLen[i] = 0;
        }

    if (slotOf(t, (unsigned)w0) < 0 && t.cacheIdx[0] != kNone && t.cacheIdx[1] != kNone)   // both slots taken, none for the next block:
        for (int i = 0; i < 2; i++)                                                         // the poll block stays, the other goes
            if (t.cacheIdx[i] != t.pollIdx)
            {
                t.cacheIdx[i] = kNone;
                t.cacheLen[i] = 0;
                break;
            }

    // asked and not delivered: again after 3 s, MC5_XFER_TRIES asks in all
    int pend = -1;
    for (int i = 0; i < 2; i++)
        if (t.cacheIdx[i] != kNone && t.cacheLen[i] == 0 && (pend < 0 || t.cacheIdx[i] < t.cacheIdx[pend]))
            pend = i;
    if (pend >= 0 && (int32_t)(now - t.tAsked) >= (int32_t)MC5_APP_WAIT_MS)
    {
        if (t.offers >= MC5_XFER_TRIES)
        {
            cancelOwn(t, MC5_R_TIMEOUT, now);
            return MC5_DO_NOTHING;
        }
        unsigned first = t.cacheIdx[pend];
        unsigned cnt = 1;
        for (int i = 0; i < 2; i++)
            if (i != pend && t.cacheIdx[i] != kNone && t.cacheLen[i] == 0 && t.cacheIdx[i] == first + 1)
                cnt = 2;
        t.tAsked = now;
        t.offers++;
        fillNeed(out, t, first, cnt);
        return MC5_DO_NEED;
    }

    // new asks: w0 first, w1 with it when a slot is free
    int s0 = slotOf(t, (unsigned)w0);
    int free0 = -1, free1 = -1;
    for (int i = 0; i < 2; i++)
        if (t.cacheIdx[i] == kNone)
            (free0 < 0 ? free0 : free1) = i;
    if (s0 < 0 && free0 >= 0)
    {
        t.cacheIdx[free0] = (uint8_t)w0;
        t.cacheLen[free0] = 0;
        unsigned cnt = 1;
        if (w1 >= 0 && free1 >= 0 && slotOf(t, (unsigned)w1) < 0)
        {
            t.cacheIdx[free1] = (uint8_t)w1;
            t.cacheLen[free1] = 0;
            cnt = 2;
        }
        t.tAsked = now;
        t.offers = 1;
        t.needAsked = true;
        fillNeed(out, t, (unsigned)w0, cnt);
        return MC5_DO_NEED;
    }
    if (s0 >= 0 && w1 >= 0 && free0 >= 0 && slotOf(t, (unsigned)w1) < 0)
    {
        t.cacheIdx[free0] = (uint8_t)w1;
        t.cacheLen[free0] = 0;
        t.tAsked = now;
        t.offers = 1;
        fillNeed(out, t, (unsigned)w1, 1);
        return MC5_DO_NEED;
    }

    if (s0 < 0 || t.cacheLen[s0] == 0 || !radioFree || !mayBlock(t, now))
        return MC5_DO_NOTHING;

    bool poll = t.winLeft == 1 || nextMissing(t, (unsigned)w0 + 1) < 0;
    if (!emitBlock(t, (unsigned)w0, poll, out))
        return MC5_DO_NOTHING;
    t.pollIdx = (uint8_t)w0;
    t.cursor = (uint8_t)(w0 + 1);
    t.winLeft--;
    t.tNext = now + shareMs(t, out.len);
    t.tDeadline = now + kWatchdogMs;
    if (poll)
    {
        t.winLeft = 0;
        t.phase = P_POLL;
        t.tries++;
        t.tDeadline = now + waitTargetedMs(t);
    }
    return MC5_DO_SEND;
}
} // namespace

bool mc5TxStart(Mc5XferTx &t, const Mc5Offer &o, Mc5AirFn air, uint32_t now)
{
    if (t.phase != P_IDLE || t.reportDue || !air)
        return false;
    if (t.sentPending && (uint32_t)(now - t.tQueued) < kSentWaitMs)   // a frame of the old transfer is still in the radio queue: its
        return false;                                                // mc5TxSent() must not land on the new transfer
    Mc5Offer c = o;
    c.hasBack = false;
    uint8_t tmp[MC5_TEXT_MAX];
    if (mc5T19Encode(c, tmp, sizeof tmp) <= 0)   // the codec holds every limit of the offer
        return false;
    memset(&t, 0, sizeof t);
    t.offer = c;
    t.total = (uint8_t)((c.size + c.blockLen - 1u) / c.blockLen);
    t.floods = 1;
    t.phase = P_SEEK;
    t.pollIdx = kNone;
    t.tDeadline = now;
    t.tNext = now;
    t.air = air;
    clearCache(t);
    return true;
}

bool mc5TxData(Mc5XferTx &t, uint16_t xid, uint8_t index, const uint8_t *data, size_t len)
{
    if (t.phase != P_SEND || xid != t.offer.xid || !data || index >= t.total)
        return false;
    int s = slotOf(t, index);
    if (s < 0 || t.cacheLen[s] != 0 || len != blockLenOf(t, index))
        return false;
    memcpy(t.cache[s], data, len);
    t.cacheLen[s] = (uint8_t)len;
    t.offers = 0;   // the app answers: the ask counter starts again
    return true;
}

void mc5TxStatus(Mc5XferTx &t, const Mc5Station &from, const Mc5Status &s, uint32_t now)
{
    if (t.phase == P_IDLE || t.phase >= P_CANCEL_TX || s.xid != t.offer.xid || !sameStation(from, t.offer.to))
        return;
    if (s.state < MC5_X_ACCEPT || s.state > MC5_X_FAILED || s.mapLen > (unsigned)((t.total + 7u) / 8u) || s.mapLen > sizeof s.map)
        return;
    if (s.hasPath && s.path.count > MC5_RELAYS_MAX)
        return;
    for (unsigned i = t.total; i < (unsigned)s.mapLen * 8u; i++)   // a bit for a block that does not exist: not our receiver
        if (s.map[i >> 3] & (0x80u >> (i & 7)))
            return;
    t.waitEcho = false;   // an answer of the receiver: the last block has passed the relay

    if (s.state >= MC5_X_DONE)
    {
        if (s.state == MC5_X_DONE)
            for (unsigned i = 0; i < t.total; i++)
                t.map[i >> 3] |= (uint8_t)(0x80u >> (i & 7));
        else
            for (unsigned i = 0; i < s.mapLen; i++)
                t.map[i] |= s.map[i];
        finish(t, s.state, s.state == MC5_X_DONE ? (uint8_t)MC5_R_NONE : s.reason);
        return;
    }
    if (t.phase == P_SEEK && !s.hasPath)   // the way is the point of the seek
        return;

    // An answer to an offer (seek, greet, verify) replaces the map: another app may have taken over with less. In send and poll an
    // older status can still be under way, so it is only added to.
    const bool replace = t.phase == P_SEEK || t.phase == P_GREET || t.phase == P_VERIFY;
    unsigned before = confirmed(t);
    bool shrunk = false;
    if (replace)
    {
        uint8_t nm[sizeof t.map];
        memset(nm, 0, sizeof nm);
        memcpy(nm, s.map, s.mapLen);
        for (unsigned i = 0; i < sizeof nm; i++)
            if (t.map[i] & ~nm[i])
                shrunk = true;
        memcpy(t.map, nm, sizeof nm);
    }
    else
        for (unsigned i = 0; i < s.mapLen; i++)
            t.map[i] |= s.map[i];
    bool grown = !shrunk && confirmed(t) > before;   // a smaller map is never progress
    if (shrunk && ++t.shrinks > 3)   // a receiver must not keep us sending forever
    {
        finish(t, MC5_X_FAILED, MC5_R_TIMEOUT);
        return;
    }
    if (grown)
    {
        t.tries = 0;
        t.floods = 1;   // blocks got through: a later loss of the way is a new one
        if (t.phase == P_SEND)
            t.tDeadline = now + kWatchdogMs;
    }

    if (t.phase == P_SEEK)
    {
        t.path = s.path;
        t.havePath = true;
        t.phase = P_GREET;
        t.offers = 0;
        t.tDeadline = now;
        t.state = MC5_X_ACCEPT;
        t.reportDue = true;
        return;
    }
    if (t.phase == P_GREET)
    {
        t.phase = P_SEND;
        t.tDeadline = now + kWatchdogMs;
        t.offers = 0;
        t.tries = 0;
        t.winLeft = 0;
        t.cursor = 0;
        t.tNext = now;
        t.state = grown ? MC5_X_PROGRESS : MC5_X_ACCEPT;
        t.reportDue = true;
        return;
    }
    if (grown || shrunk)
    {
        t.state = MC5_X_PROGRESS;
        t.reportDue = true;
    }
    if (nextMissing(t, 0) < 0)
    {
        if (t.phase == P_SEND || t.phase == P_POLL || t.phase == P_POLL_DUE)
            enterVerify(t, now);
        return;
    }
    if ((t.phase == P_POLL || t.phase == P_POLL_DUE) && t.tries >= MC5_XFER_TRIES)   // answered, but 5 polls without progress
    {
        if (t.floods < 2)
            reseek(t, now);
        else
            finish(t, MC5_X_FAILED, MC5_R_TIMEOUT);
        return;
    }
    if (t.phase == P_POLL || t.phase == P_POLL_DUE || t.phase == P_VERIFY)
    {
        if (t.phase == P_VERIFY)
        {
            t.tries = 0;
            t.cursor = 0;   // blocks anywhere may be missing
        }
        t.phase = P_SEND;
        t.tDeadline = now + kWatchdogMs;
        t.winLeft = 0;
        t.offers = 0;
    }
}

void mc5TxBackPath(Mc5XferTx &t, const Mc5Path &back)
{
    if ((t.phase != P_SEEK && t.phase != P_GREET) || back.count > MC5_RELAYS_MAX)
        return;
    t.offer.back = back;
    t.offer.hasBack = true;
}

bool mc5TxCancel(Mc5XferTx &t, uint16_t xid, uint32_t now)
{
    if (t.phase == P_IDLE || t.phase >= P_CANCEL_TX || xid != t.offer.xid)
        return false;
    if (t.phase == P_SEEK && t.offers == 0 && t.floods == 1)   // nothing has gone out: nobody to tell
        finish(t, MC5_X_CANCELLED, MC5_R_USER);
    else
        cancelOwn(t, MC5_R_USER, now);
    return true;
}

namespace
{
Mc5Do stepIn(Mc5XferTx &t, bool radioFree, Mc5XferOut &out, uint32_t now)
{
    if (t.reportDue)
    {
        out.xid = t.offer.xid;
        out.state = t.state;
        out.reason = t.reason;
        out.done = (uint8_t)confirmed(t);
        out.total = t.total;
        t.reportDue = false;
        if (t.phase == P_END)
            t.phase = P_IDLE;
        return MC5_DO_REPORT;
    }
    switch (t.phase)
    {
    case P_SEEK:
    case P_GREET:
    {
        bool seek = t.phase == P_SEEK;
        if (t.offers > 0 && !tLe(now, t.tDeadline))
            return MC5_DO_NOTHING;
        if (t.offers >= MC5_OFFER_TRIES)
        {
            if (seek)
                finish(t, MC5_X_FAILED, MC5_R_NO_PATH);
            else if (t.floods < 2)
                reseek(t, now);
            else
                finish(t, MC5_X_FAILED, MC5_R_TIMEOUT);
            return stepIn(t, radioFree, out, now);
        }
        if (!radioFree || !emitOffer(t, !seek, out))
            return MC5_DO_NOTHING;
        t.offers++;
        t.tDeadline = now + (seek ? waitFloodMs(t) : waitTargetedMs(t));
        return MC5_DO_SEND;
    }
    case P_SEND:
    {
        Mc5Do d = stepSend(t, radioFree, out, now);
        if (d == MC5_DO_NOTHING && (t.phase != P_SEND || t.winLeft == 0))   // the phase or the window changed: look again
            return stepIn(t, radioFree, out, now);
        return d;
    }
    case P_POLL:
        if (!tLe(now, t.tDeadline))
            return MC5_DO_NOTHING;
        if (t.tries >= MC5_XFER_TRIES)
        {
            if (t.floods < 2)
                reseek(t, now);
            else
                finish(t, MC5_X_FAILED, MC5_R_TIMEOUT);
        }
        else
            t.phase = P_POLL_DUE;
        return stepIn(t, radioFree, out, now);
    case P_POLL_DUE:
        if ((int32_t)(now - t.tDeadline) >= (int32_t)kWatchdogMs)   // the radio never got free for the poll
        {
            finish(t, MC5_X_FAILED, MC5_R_TIMEOUT);
            return stepIn(t, radioFree, out, now);
        }
        if (!radioFree || !mayBlock(t, now))
            return MC5_DO_NOTHING;
        if (!emitBlock(t, t.pollIdx, true, out))
        {
            t.phase = P_SEND;
            t.tDeadline = now + kWatchdogMs;
            t.winLeft = 0;
            return MC5_DO_NOTHING;
        }
        t.tries++;
        t.tNext = now + shareMs(t, out.len);
        t.phase = P_POLL;
        t.tDeadline = now + waitTargetedMs(t);
        return MC5_DO_SEND;
    case P_VERIFY:
        if (!tLe(now, t.tDeadline))
            return MC5_DO_NOTHING;
        if (t.tries >= MC5_XFER_TRIES)
        {
            finish(t, MC5_X_FAILED, MC5_R_TIMEOUT);
            return stepIn(t, radioFree, out, now);
        }
        if (!radioFree || !emitOffer(t, true, out))
            return MC5_DO_NOTHING;
        t.tries++;
        t.tDeadline = now + waitTargetedMs(t);
        return MC5_DO_SEND;
    case P_CANCEL_TX:
        if ((int32_t)(now - t.tDeadline) > 0)
        {
            t.phase = P_IDLE;   // the radio never got free: give up quietly, the app was told
            return MC5_DO_NOTHING;
        }
        if (!radioFree || !emitCancel(t, out))
            return MC5_DO_NOTHING;
        t.phase = P_IDLE;
        return MC5_DO_SEND;
    default:
        return MC5_DO_NOTHING;
    }
}
} // namespace

Mc5Do mc5TxStep(Mc5XferTx &t, bool radioFree, Mc5XferOut &out, uint32_t now)
{
    if (t.sentPending && !t.reportDue)
    {
        if ((uint32_t)(now - t.tQueued) < kSentWaitMs)
            return MC5_DO_NOTHING;
        t.sentPending = false;
    }
    const bool repoll = t.phase == P_POLL || t.phase == P_POLL_DUE;   // the poll block again is no new block for the breather
    const Mc5Do d = stepIn(t, radioFree, out, now);
    if (d == MC5_DO_SEND)
    {
        t.sentPending = true;
        t.tQueued = now;
        t.sentIsBlock = out.type == MC5_T_BLOCK;
        t.lastBlock = t.sentIsBlock && !repoll;
        t.lastAir = airOf(t, out.len, out.targeted ? t.path.count : 0u);
    }
    return d;
}

void mc5TxEcho(Mc5XferTx &t, uint32_t now)
{
    if (!t.waitEcho)
        return;
    t.waitEcho = false;
    // one relay: its send is over, the channel is free. More: the second one (hidden from here) sends now, the first must hear us after it.
    const uint32_t next = t.path.count > 1 ? now + t.lastAir + MC5_HOLD_T_MAX_MS : now;
    if ((int32_t)(next - t.tNext) > 0)
        t.tNext = next;
}

void mc5TxSent(Mc5XferTx &t, bool sent, uint32_t now)
{
    if (!t.sentPending)
        return;
    t.sentPending = false;
    if (!sent)
        return;
    uint32_t d = now - t.tQueued;   // time the frame spent in the queue and on the air
    if ((int32_t)d < 0)
        d = 0;
    if (d > kSentWaitMs)
        d = kSentWaitMs;
    t.tNext += d - t.lastAir;   // start to start (modular: d may be below the airtime)
    t.tDeadline += d;
    t.waitEcho = t.sentIsBlock && t.path.count > 0;
    t.tEchoEnd = t.tNext + MC5_ECHO_EXTRA_MS;   // before the breather below: that one is long enough by itself
    if (!t.lastBlock)
        return;
    if (!t.breathSet)
    {
        t.breathSet = true;
        t.tBreath = now;
    }
    else if ((uint32_t)(now - t.tBreath) >= MC5_BREATH_EVERY_MS)
    {
        const uint32_t want = now + MC5_BREATH_MS;
        t.tBreath = want;
        if ((int32_t)(want - t.tNext) > 0)
            t.tNext = want;
    }
}
