// MC5-APP-01: the incoming transfer. State table: format sheet "Transfer: states and timeouts", receiver. Pure state machine: no radio, no
// heap, no static RAM, no logging; all state is in Mc5XferRx. Every frame and every call of the app is untrusted.
#include <string.h>

#include "mc5_codec.h"
#include "mc5_xfer.h"

namespace
{
enum : uint8_t { PH_IDLE = 0, PH_HAVE, PH_RECV, PH_FINAL };   // HAVE: offered to the app, RX_HAVE not there yet

bool since(uint32_t now, uint32_t t, uint32_t ms) { return (int32_t)(now - t) >= (int32_t)ms; }   // wraps; ms below 2^31

bool sameStation(const Mc5Station &a, const Mc5Station &b)
{
    return a.ssid == b.ssid && strncmp(a.call, b.call, sizeof a.call) == 0;
}

bool open(const Mc5XferRx &r) { return r.phase == PH_HAVE || r.phase == PH_RECV; }

bool mapBit(const uint8_t *map, unsigned n) { return (map[n >> 3] >> (7 - (n & 7))) & 1; }

unsigned confirmed(const Mc5XferRx &r)
{
    unsigned c = 0;
    for (unsigned i = 0; i < r.total; i++)
        c += mapBit(r.map, i);
    return c;
}

void clampPath(Mc5Path &p)   // the decoder checks the count; this is the second line
{
    if (p.count > MC5_RELAYS_MAX)
        p.count = MC5_RELAYS_MAX;
}

bool slotsBusy(const Mc5XferRx &r)
{
    for (int i = 0; i < MC5_RX_SLOTS; i++)
        if (r.slot[i].len)
            return true;
    return false;
}

void clearSlots(Mc5XferRx &r) { memset(r.slot, 0, sizeof r.slot); }

// A newer report replaces one the app has not taken yet; the loop calls the step until it is empty, so this does not happen in practice.
void setReport(Mc5XferRx &r, uint8_t state, uint8_t reason)
{
    r.aux.repXid = r.offer.xid;
    r.aux.repState = state;
    r.aux.repReason = reason;
    r.aux.repDone = (uint8_t)confirmed(r);
    r.aux.repTotal = r.total;
    r.reportDue = true;
}

void endIdle(Mc5XferRx &r)
{
    r.phase = PH_IDLE;
    r.offerDue = r.answerDue = false;
    clearSlots(r);
}

// One answer at a time. A second request does not move the 3 s limit; flooded wins, so a lost accept stays findable.
void askAnswer(Mc5XferRx &r, uint32_t now, bool flood)
{
    if (!r.answerDue)
    {
        r.answerDue = true;
        r.answerFlood = flood;
        r.tAnswer = now;
    }
    else
        r.answerFlood = r.answerFlood || flood;
}

void expire(Mc5XferRx &r, uint32_t now)
{
    if (open(r) && since(now, r.tLast, MC5_KEEP_MS))
    {
        setReport(r, MC5_X_FAILED, MC5_R_TIMEOUT);
        endIdle(r);
    }
    else if (r.phase == PH_FINAL && since(now, r.tLast, MC5_KEEP_MS))
        endIdle(r);
}

uint32_t limitOf(uint8_t kind) { return kind == MC5_K_VOICE ? MC5_VOICE_MAX : MC5_IMAGE_MAX; }

// Length the block with this index must have (offered length, the last one the rest); 0 = index outside.
unsigned expectedLen(const Mc5XferRx &r, unsigned index)
{
    if (index >= r.total)
        return 0;
    if (index + 1 < r.total)
        return r.offer.blockLen;
    return r.offer.size - (uint32_t)(r.total - 1) * r.offer.blockLen;
}

bool fromSender(const Mc5XferRx &r, const Mc5Station &from, uint16_t xid) { return sameStation(r.from, from) && r.offer.xid == xid; }

// One refusal waits for the radio; another one that comes before it is gone is dropped, the sender asks again after its answer wait.
void refuse(Mc5XferRx &r, const Mc5Station &from, const Mc5Offer &o, const Mc5Path *travelled, uint8_t reason)
{
    Mc5RxAux &a = r.aux;
    if (a.refuseDue)
        return;
    memset(&a.refusePath, 0, sizeof a.refusePath);
    a.refuseDue = true;
    a.refuseReason = reason;
    a.refuseXid = o.xid;
    a.refuseTo = from;
    a.refuseFlood = travelled != nullptr || !o.hasBack;
    a.refuseHasPath = travelled != nullptr;
    if (travelled)
        a.refusePath = *travelled;
    else if (o.hasBack)
        a.refusePath = o.back;
    clampPath(a.refusePath);
}

void take(Mc5XferRx &r, const Mc5Station &from, const Mc5Offer &o, unsigned total, const Mc5Path *travelled, uint32_t now)
{
    clearSlots(r);
    memset(r.map, 0, sizeof r.map);
    r.from = from;
    r.offer = o;
    r.offer.name[MC5_NAME_MAX] = 0;
    clampPath(r.offer.back);
    r.total = (uint8_t)total;
    r.state = r.reason = 0;
    memset(&r.travelled, 0, sizeof r.travelled);
    r.haveSeen = travelled != nullptr;
    if (travelled)
    {
        r.travelled = *travelled;
        clampPath(r.travelled);
    }
    r.phase = PH_HAVE;
    r.offerDue = true;
    r.answerDue = false;
    r.answerFlood = travelled != nullptr;   // while HAVE: how the accept goes
    r.tLast = now;
}

void startFinal(Mc5XferRx &r, uint8_t state, uint8_t reason, uint32_t now)
{
    r.phase = PH_FINAL;
    r.state = state;
    r.reason = reason;
    r.offerDue = false;
    r.answerDue = false;
    clearSlots(r);
    r.tLast = now;
    askAnswer(r, now, false);
    setReport(r, state, reason);
}
} // namespace

void mc5RxOffer(Mc5XferRx &r, const Mc5Station &from, const Mc5Offer &o, const Mc5Path *travelled, bool appReady, bool blocked, Mc5AirFn air, uint32_t now)
{
    expire(r, now);
    if (o.xid == 0 || o.kind < MC5_K_IMAGE || o.kind > MC5_K_FILE || o.size == 0 || o.blockLen == 0 || o.blockLen > MC5_BLOCK_MAX)
        return;   // not an offer at all: nobody to refuse
    unsigned total = o.size / o.blockLen + (o.size % o.blockLen != 0);
    // A repeat of the running or finished transfer is never refused for a missing app (it may be away for a minute): it is answered as it
    // stands and the app gets the offer when it sends QUERY. A block by the operator comes first in any case.
    const bool same = r.phase != PH_IDLE && fromSender(r, from, o.xid) && memcmp(r.offer.digest, o.digest, sizeof o.digest) == 0 &&
                      r.offer.size == o.size && r.offer.blockLen == o.blockLen && r.offer.kind == o.kind;
    uint8_t why = blocked ? MC5_R_BLOCKED : (!appReady && !same) ? MC5_R_NO_APP : (o.size > limitOf(o.kind) || total > MC5_BLOCKS_MAX) ? MC5_R_TOO_BIG : 0;
    if (why)
    {
        refuse(r, from, o, travelled, why);
        return;
    }

    if (same)
    {   // resume, question or lost answer
        if (r.phase != PH_FINAL)
            r.tLast = now;   // the final keeps its own 10 minutes
        if (o.hasBack)
        {
            r.offer.hasBack = true;
            r.offer.back = o.back;
            clampPath(r.offer.back);
        }
        if (travelled)
        {
            r.travelled = *travelled;
            clampPath(r.travelled);
            r.haveSeen = true;
        }
        if (r.phase == PH_HAVE)
            r.answerFlood = r.answerFlood || travelled != nullptr;
        else
            askAnswer(r, now, travelled != nullptr);
        return;
    }
    if (open(r))
    {
        if (!since(now, r.tLast, MC5_IDLE_MS))
        {
            refuse(r, from, o, travelled, MC5_R_BUSY);
            return;
        }
        setReport(r, MC5_X_FAILED, MC5_R_TIMEOUT);   // silent for 120 s: the new sender takes the place
    }
    r.air = air;
    take(r, from, o, total, travelled, now);
}

void mc5RxBlock(Mc5XferRx &r, const Mc5Station &from, const Mc5Block &b, uint32_t now)
{
    expire(r, now);
    if (r.phase == PH_IDLE || !fromSender(r, from, b.xid))
        return;
    if (r.phase == PH_FINAL)
    {
        askAnswer(r, now, false);   // the same final status again
        return;
    }
    if (r.phase != PH_RECV || !b.data || b.len == 0 || b.len != expectedLen(r, b.index))
        return;
    r.tLast = now;
    if (b.poll)
        askAnswer(r, now, false);
    if (mapBit(r.map, b.index))
        return;
    for (int i = 0; i < MC5_RX_SLOTS; i++)
    {
        Mc5RxSlot &s = r.slot[i];
        if (s.len && s.index == b.index)
        {
            if (s.given && since(now, s.t, MC5_APP_WAIT_MS))
                s.given = false;   // the app has had its time and is silent: hand it over again
            return;
        }
    }
    for (int i = 0; i < MC5_RX_SLOTS; i++)
    {
        Mc5RxSlot &s = r.slot[i];
        if (!s.len)
        {
            s.len = b.len;
            s.index = b.index;
            s.given = false;
            s.t = now;
            memcpy(s.data, b.data, b.len);
            return;
        }
    }
    // no place: dropped, stays missing, comes again with the next window
}

bool mc5RxAck(Mc5XferRx &r, uint16_t xid, uint8_t index, uint32_t now)
{
    expire(r, now);
    if (r.phase == PH_IDLE || r.offer.xid != xid)
        return false;
    if (r.phase != PH_RECV || index >= r.total)
        return true;
    r.map[index >> 3] = (uint8_t)(r.map[index >> 3] | (0x80 >> (index & 7)));
    for (int i = 0; i < MC5_RX_SLOTS; i++)
        if (r.slot[i].len && r.slot[i].index == index)
            r.slot[i].len = 0;
    return true;
}

bool mc5RxHave(Mc5XferRx &r, uint16_t xid, const uint8_t map[32], uint32_t now)
{
    expire(r, now);
    if (r.phase == PH_IDLE || r.offer.xid != xid)
        return false;
    if (!open(r))
        return true;
    memcpy(r.map, map, sizeof r.map);
    for (unsigned n = r.total; n < 256; n++)   // only blocks of this object
        r.map[n >> 3] = (uint8_t)(r.map[n >> 3] & ~(0x80 >> (n & 7)));
    for (int i = 0; i < MC5_RX_SLOTS; i++)
        if (r.slot[i].len && mapBit(r.map, r.slot[i].index))
            r.slot[i].len = 0;
    bool flood = r.phase == PH_HAVE && r.answerFlood;
    r.phase = PH_RECV;
    askAnswer(r, now, flood);
    return true;
}

bool mc5RxDone(Mc5XferRx &r, uint16_t xid, bool digestRight, uint32_t now)
{
    expire(r, now);
    if (r.phase == PH_IDLE || r.offer.xid != xid)
        return false;
    if (r.phase == PH_FINAL)
        return true;   // the one final status is already on its way
    if (r.phase != PH_RECV || (digestRight && confirmed(r) != r.total))
        return false;
    if (digestRight)
        startFinal(r, MC5_X_DONE, MC5_R_NONE, now);
    else
        startFinal(r, MC5_X_FAILED, MC5_R_DIGEST, now);
    return true;
}

bool mc5RxCancel(Mc5XferRx &r, uint16_t xid, uint32_t now)
{
    expire(r, now);
    if (!open(r) || r.offer.xid != xid)
        return false;
    startFinal(r, MC5_X_CANCELLED, MC5_R_USER, now);
    return true;
}

void mc5RxStatus(Mc5XferRx &r, const Mc5Station &from, const Mc5Status &s, uint32_t now)
{
    expire(r, now);
    if (!open(r) || !fromSender(r, from, s.xid) || s.state != MC5_X_CANCELLED)
        return;
    setReport(r, MC5_X_CANCELLED, MC5_R_USER);
    endIdle(r);
}

void mc5RxQuery(Mc5XferRx &r)
{
    if (!open(r))
        return;
    r.offerDue = true;
    for (int i = 0; i < MC5_RX_SLOTS; i++)
        r.slot[i].given = false;   // the new app has none of them
}

Mc5Do mc5RxStep(Mc5XferRx &r, bool radioFree, Mc5XferOut &out, uint32_t now)
{
    expire(r, now);
    memset(&out, 0, sizeof out);
    if (r.reportDue)
    {
        r.reportDue = false;
        out.xid = r.aux.repXid;
        out.state = r.aux.repState;
        out.reason = r.aux.repReason;
        out.done = r.aux.repDone;
        out.total = r.aux.repTotal;
        return MC5_DO_REPORT;
    }
    if (r.offerDue)
    {
        r.offerDue = false;
        if (open(r))
        {
            if (r.phase == PH_HAVE)
                r.tAnswer = now;   // its 3 s for RX_HAVE start here
            out.xid = r.offer.xid;
            return MC5_DO_OFFER;
        }
    }
    if (r.phase == PH_HAVE && since(now, r.tAnswer, MC5_APP_WAIT_MS))
    {   // no RX_HAVE: accept with an empty map
        r.phase = PH_RECV;
        bool flood = r.answerFlood;
        r.answerDue = false;
        askAnswer(r, now, flood);
    }
    if (r.phase == PH_RECV)
        for (int i = 0; i < MC5_RX_SLOTS; i++)
        {
            Mc5RxSlot &s = r.slot[i];
            if (s.len && !s.given)
            {
                s.given = true;
                s.t = now;
                memcpy(out.body, s.data, s.len);
                out.len = s.len;
                out.xid = r.offer.xid;
                out.index = s.index;
                return MC5_DO_DATA;
            }
        }
    if (!radioFree)
        return MC5_DO_NOTHING;

    Mc5Status st;
    memset(&st, 0, sizeof st);
    Mc5RxAux &a = r.aux;
    if (a.refuseDue)
    {
        a.refuseDue = false;
        st.to = a.refuseTo;
        st.xid = a.refuseXid;
        st.state = MC5_X_REFUSED;
        st.reason = a.refuseReason;
        st.hasPath = a.refuseFlood && a.refuseHasPath;
        if (st.hasPath)
            st.path = a.refusePath;
        out.targeted = !a.refuseFlood;
        if (out.targeted)
            out.path = a.refusePath;
    }
    else if (r.answerDue && (r.phase == PH_FINAL || !slotsBusy(r) || since(now, r.tAnswer, MC5_APP_WAIT_MS)) && (r.phase == PH_RECV || r.phase == PH_FINAL))
    {
        r.answerDue = false;
        bool flood = r.answerFlood || !r.offer.hasBack;
        st.to = r.from;
        st.xid = r.offer.xid;
        if (r.phase == PH_FINAL)
        {
            st.state = r.state;
            st.reason = r.reason;
        }
        else
            st.state = confirmed(r) ? MC5_X_PROGRESS : MC5_X_ACCEPT;
        if (st.state == MC5_X_ACCEPT || st.state == MC5_X_PROGRESS || st.state == MC5_X_DONE)
        {
            unsigned n = (r.total + 7u) / 8u;
            while (n && r.map[n - 1] == 0)
                n--;
            st.mapLen = (uint8_t)n;
            memcpy(st.map, r.map, n);
        }
        st.hasPath = flood && r.haveSeen;
        if (st.hasPath)
            st.path = r.travelled;
        out.targeted = !flood;
        if (out.targeted)
            out.path = r.offer.back;
    }
    else
        return MC5_DO_NOTHING;

    int n = mc5T21Encode(st, out.body, sizeof out.body);
    if (n <= 0)
    {   // cannot happen with checked input; the answer is dropped so the loop cannot spin on it
        memset(&out, 0, sizeof out);
        return MC5_DO_NOTHING;
    }
    out.type = MC5_T_STATUS;
    out.len = (uint8_t)n;
    out.xid = st.xid;
    return MC5_DO_SEND;
}
