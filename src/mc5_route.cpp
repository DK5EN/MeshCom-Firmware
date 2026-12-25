// MC5-ROUTE-01: personal messages over a learned path. Interface and rules: src/mc5_route.h, docs/campaign-mc5-routing-20261218.md.
// Pure C++11, no Arduino, no heap, no static RAM. Every frame is radio data: every index is checked.
//
// Clock: the 32 bit millis(). age() is right up to 2^32 - SKEW_MS (49.7 days), and sweep() runs at the start of every call that handles a frame:
// a path (48 h), a pause (60 min), a wait (10 min), a carry entry (3 min) and a peer (7 days) is gone by then, so nothing old is ever compared.
// What remains: when no handled frame comes for 49.7 days, an old entry is taken for a young one (the clock wrapped once).
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "mc5_route.h"
#include "pn_retry.h"

namespace
{
enum : uint8_t { F_USED = 1, F_TO = 2, F_FROM = 4, F_PAUSE = 8, F_BACK = 16, F_LAST = 32, F_TGT = 64 };   // F_TGT: `from` came targeted
const uint8_t MAXP = 7;                           // a flooded frame has at most 7 relays: a longer path is not learned
const uint32_t PEER_LIFE_MS = 7u * 24u * 3600000u;   // a peer silent for this long is forgotten
const uint32_t SKEW_MS = 10000u;                  // two tasks read the clock before they take the lock: a time this far ahead is "now"

// What a handled frame says about its destination, ACK and text: of the header (types 0, 4) or of the body (16, 17).
struct Info
{
    Mc5Station to;
    Mc5Path path;   // body path of types 16 and 17, else empty
    uint16_t ack;
    bool rej, ackReq;
    uint8_t textKind, textLen;
    const uint8_t *text;
};

uint32_t age(uint32_t now, uint32_t t)   // wraps; a time slightly ahead of `now` counts as now
{
    const uint32_t d = now - t;
    return d > 0u - SKEW_MS ? 0 : d;
}

bool is(const char *call, uint8_t ssid, const Mc5Station &s) { return ssid == s.ssid && strncmp(call, s.call, sizeof s.call) == 0; }

void station(Mc5Station &st, const char *call, uint8_t ssid)
{
    memset(&st, 0, sizeof st);
    memcpy(st.call, call, sizeof st.call - 1);
    st.ssid = ssid;
}

uint16_t hashOf(const Mc5Station &s)
{
    char base[sizeof s.call];
    memcpy(base, s.call, sizeof base);
    base[sizeof base - 1] = 0;
    return mc5CallHash(base, s.ssid, 0);
}

bool parse(const Mc5Frame &f, Info &i)
{
    memset(&i, 0, sizeof i);
    if (f.type == MC5_T_PATH_ACK || f.type == MC5_T_TEXT_PATH)
    {
        if (f.type == MC5_T_PATH_ACK)
        {
            Mc5PathAck v;
            if (mc5T16Decode(f.text, f.textLen, v))
                return false;
            i.to = v.to, i.path = v.path, i.ack = v.ackNo, i.rej = v.rej;
        }
        else
        {
            Mc5TextPath v;
            if (mc5T17Decode(f.text, f.textLen, v))
                return false;
            i.to = v.to, i.path = v.back, i.ackReq = v.ackRequest, i.textKind = v.textKind, i.text = v.text, i.textLen = v.textLen;
        }
        return true;
    }
    if (f.destKind != MC5_TO_CALL)
        return false;
    station(i.to, f.destName, f.destSsid);
    i.ack = f.ackNo, i.rej = f.rej, i.ackReq = f.ackRequest, i.textKind = f.textKind, i.text = f.text, i.textLen = f.textLen;
    return true;
}

Mc5Path pathOf(const Mc5Frame &f)   // the relay list as sent
{
    Mc5Path p;
    memset(&p, 0, sizeof p);
    p.count = f.relayCount;
    memcpy(p.hash, f.relay, sizeof p.hash);
    return p;
}

bool has(const Mc5Path &p, uint16_t h)
{
    for (uint8_t k = 0; k < p.count && k < MC5_RELAYS_MAX; k++)
        if (p.hash[k] == h)
            return true;
    return false;
}

bool samePath(const Mc5Path &a, const Mc5Path &b) { return a.count == b.count && !memcmp(a.hash, b.hash, 2u * a.count); }

// A path that may be learned: short, without this node, without a hash twice (a loop, or two relays with one hash).
bool plausible(const Mc5Path &p, uint16_t me)
{
    if (p.count > MAXP || has(p, me))
        return false;
    for (uint8_t a = 0; a + 1 < p.count; a++)
        for (uint8_t b = (uint8_t)(a + 1); b < p.count; b++)
            if (p.hash[a] == p.hash[b])
                return false;
    return true;
}

// Body of type 16 or 17 for the frame (a type 4 or 0 copy) with `path`; the length, or 0 when it does not fit.
int body(uint8_t type, const Info &i, const Mc5Path &path, uint8_t *out)
{
    int n;
    if (type == MC5_T_PATH_ACK)
    {
        Mc5PathAck v = {i.to, i.rej, i.ack, path};
        n = mc5T16Encode(v, out, MC5_TEXT_MAX);
    }
    else
    {
        Mc5TextPath v = {i.to, i.ackReq, i.textKind, path, i.text, i.textLen};
        n = mc5T17Encode(v, out, MC5_TEXT_MAX);
    }
    return n > 0 ? n : 0;
}

void setBody(Mc5Frame &f, uint8_t type, uint8_t *out, int n)
{
    f.type = type, f.text = out, f.textLen = (uint8_t)n;
}

// The frame travels over `p`: relay list, hop and flag as the targeted form wants them.
void setPath(Mc5Frame &f, const Mc5Path &p, uint8_t hop, bool targeted)
{
    f.relayCount = p.count;
    memcpy(f.relay, p.hash, sizeof f.relay);
    f.hop = hop, f.targeted = targeted;
}

// A free slot of a table of carry entries or waits, else the oldest one.
template <typename T> T &slotFor(T *tab, uint8_t n, uint32_t now)
{
    T *o = tab;
    for (uint8_t k = 0; k < n; k++)
    {
        if (!tab[k].used)
            return tab[k];
        if (age(now, tab[k].ms) > age(now, o->ms))
            o = &tab[k];
    }
    return *o;
}

// ---- peers ----------------------------------------------------------------------------------------------------------

Mc5RoutePeer *peerFind(Mc5RouteState &s, const Mc5Station &st)
{
    for (uint8_t k = 0; k < MC5_ROUTE_PEERS; k++)
        if ((s.peer[k].flags & F_USED) && is(st.call, st.ssid, s.peer[k].peer))
            return &s.peer[k];
    return nullptr;
}

Mc5RoutePeer &peerNew(Mc5RouteState &s, const Mc5Station &st, uint32_t now)   // a free entry, else the longest unused
{
    Mc5RoutePeer *q = &s.peer[0];
    for (uint8_t k = 0; k < MC5_ROUTE_PEERS; k++)
    {
        if (!(s.peer[k].flags & F_USED))
        {
            q = &s.peer[k];
            break;
        }
        if (age(now, s.peer[k].usedMs) > age(now, q->usedMs))
            q = &s.peer[k];
    }
    memset(q, 0, sizeof *q);
    q->peer = st, q->flags = F_USED, q->fromNo = MC5_ROUTE_NO_ACK;
    return *q;
}

// A path to use: known and not paused. Expired paths and pauses are gone (sweep).
bool usable(const Mc5RoutePeer &q) { return (q.flags & (F_TO | F_PAUSE)) == F_TO; }

// Everything that ran out of time goes, so that no age compared below is older than a few days.
void sweep(Mc5RouteState &s, uint32_t now)
{
    for (Mc5RoutePeer &q : s.peer)
    {
        if (!(q.flags & F_USED))
            continue;
        if (age(now, q.usedMs) >= PEER_LIFE_MS)
            q.flags = 0;   // free
        if ((q.flags & F_PAUSE) && age(now, q.pauseMs) >= MC5_ROUTE_PAUSE_MS)
            q.flags &= ~F_PAUSE, q.fails = 0;
        if ((q.flags & F_TO) && age(now, q.toMs) >= MC5_ROUTE_LIFE_MS)
            q.flags &= ~(F_TO | F_PAUSE), q.fails = 0;
    }
    for (Mc5RouteCarry &c : s.carry)
        c.used = c.used && age(now, c.ms) < MC5_ROUTE_CARRY_MS;
    for (Mc5RouteWait &w : s.wait)
        w.used = w.used && age(now, w.ms) < MC5_ROUTE_WAIT_MS;
}

void learnTo(Mc5RouteState &s, Mc5RoutePeer &q, const Mc5Path &p, uint16_t me, uint32_t now)
{
    if (!plausible(p, me))
        return;
    const bool same = samePath(q.to, p);   // compared with the stored one whatever the flags say: the same path keeps failures and pause
    if (!same)
        q.to = p, q.fails = 0, q.flags &= ~F_PAUSE;
    if (!same || !(q.flags & F_TO))
        s.st.learned++;
    q.flags |= F_TO, q.toMs = now;
}

// The way `f` came, for the ACK of message `no` (an ACK number, or a marker): the relays it has passed, all of a flooded one, count - hop of a
// targeted one.
void learnFrom(Mc5RoutePeer &q, const Mc5Frame &f, uint16_t no, uint16_t me)
{
    Mc5Path p = pathOf(f);
    if (f.targeted)
        p.count = (uint8_t)(f.relayCount - f.hop);
    if (!plausible(p, me))
        return;
    q.from = p, q.fromNo = no;
    q.flags = (uint8_t)((q.flags | F_FROM) & ~F_TGT);
    if (f.targeted)
        q.flags |= F_TGT;
}

void failed(Mc5RouteState &s, Mc5RoutePeer &q, uint32_t now)
{
    s.st.failed++;
    if (++q.fails >= MC5_ROUTE_FAILS)
        q.flags |= F_PAUSE, q.pauseMs = now, s.st.paused++;
}

// ---- own messages waiting for their ACK ---------------------------------------------------------------------------------

// The ACK `ack` of station `hash` arrived. True when a wait matches; `targeted` when one of them was a targeted attempt. A path ACK ends the
// wait. A plain one only its failure count: a relay that listens for MeshCom 4 turns the path ACK into a plain one, which may come first.
bool waitTake(Mc5RouteState &s, uint16_t hash, uint16_t ack, bool done, bool &targeted)
{
    bool found = false;
    for (Mc5RouteWait &w : s.wait)
        if (w.used && w.hash == hash && (w.id & 0x3FF) == ack)
            found = true, targeted = targeted || w.targeted, w.targeted = false, w.used = !done;
    return found;
}

// An own message `id` to `to` goes out. A repeat (same core, other id) takes the place of its message; if that was a targeted attempt, it failed.
void waitPut(Mc5RouteState &s, const Mc5Station &to, uint32_t id, bool targeted, uint32_t now)
{
    const uint16_t h = hashOf(to);
    Mc5RouteWait *w = nullptr;
    for (Mc5RouteWait &x : s.wait)
        if (x.used && x.hash == h && pnRetryCore(x.id) == pnRetryCore(id))
            w = &x;
    Mc5RoutePeer *q = w && w->targeted && w->id != id ? peerFind(s, to) : nullptr;
    if (q)
        failed(s, *q, now);
    if (!w)
        w = &slotFor(s.wait, MC5_ROUTE_WAITS, now);
    w->id = id, w->ms = now, w->hash = h, w->used = true, w->targeted = targeted;
}

// ---- what a frame for this node teaches -----------------------------------------------------------------------------------

// An ACK (4 or 16) from a station: only an ACK that an own message waits for counts. A targeted attempt that is acknowledged worked.
void learnAck(Mc5RouteState &s, const Mc5Frame &f, const Info &i, uint16_t me, uint32_t now)
{
    Mc5Station st;
    station(st, f.call, f.ssid);
    bool tg = false;
    if (!waitTake(s, hashOf(st), i.ack, f.type == MC5_T_PATH_ACK, tg))
        return;
    Mc5RoutePeer *q = peerFind(s, st);
    if (!q && f.type == MC5_T_PATH_ACK)
        q = &peerNew(s, st, now);
    if (!q)
        return;
    q->usedMs = now;
    if (tg)
    {
        q->fails = 0, q->flags &= ~F_PAUSE;
        if (q->flags & F_TO)
            q->toMs = now;
    }
    if (f.type == MC5_TEXT_ACK)
    {
        if (f.targeted)
            q->flags |= F_BACK;   // it found its way back
        return;
    }
    learnTo(s, *q, i.path, me, now);
    learnFrom(*q, f, (uint16_t)(0x8000 | (f.id & 0x3FF)), me);   // not an ACK number: this `from` is of an ACK
    q->flags &= ~F_BACK;
}

// The delivery of a store node (msgstore_glue.cpp glueDeliver()): call and counter of the sender, sent with hop 0 and the store node as the
// only relay. A frame of a sender with --maxhop 1 looks the same after one relay; its ACK then floods without a path.
bool storeDelivery(const Mc5Frame &f) { return f.type == MC5_TEXT && !f.targeted && f.hop == 0 && f.relayCount == 1; }

// A message (0 or 17) for this node: its path back, and with type 17 the path to the sender.
void learnMsg(Mc5RouteState &s, const Mc5Frame &f, const Info &i, uint16_t me, uint32_t now)
{
    Mc5Station st;
    station(st, f.call, f.ssid);
    Mc5RoutePeer *q = peerFind(s, st);
    if (!q)
        q = &peerNew(s, st, now);
    q->usedMs = now;
    if ((q->flags & F_LAST) && q->lastId == f.id)   // the first copy of an id counts
        return;
    q->flags |= F_LAST, q->lastId = f.id;
    if (storeDelivery(f))   // MC5-ROUTE-02: not the way the sender's frames take. Its id is noted: a copy can come back over a gateway
        return;
    learnFrom(*q, f, (uint16_t)(f.id & 0x3FF), me);
    if (f.type == MC5_T_TEXT_PATH)
        learnTo(s, *q, i.path, me, now);
}

// ---- carry entries and forwarded ids -------------------------------------------------------------------------------

Mc5RouteCarry *carryFind(Mc5RouteState &s, uint32_t id)
{
    for (uint8_t k = 0; k < MC5_ROUTE_CARRY; k++)
        if (s.carry[k].used && s.carry[k].id == id)
            return &s.carry[k];
    return nullptr;
}

void carryPut(Mc5RouteState &s, const Mc5Frame &f, const Info &i, const Mc5Path &p, bool targeted, uint32_t now)
{
    Mc5RouteCarry &c = slotFor(s.carry, MC5_ROUTE_CARRY, now);
    c.id = f.id, c.ms = now, c.type = f.type, c.hop = (uint8_t)(f.hop - 1), c.used = true, c.targeted = targeted, c.path = p, c.extra = i.path;
    s.st.relayed++;
}

bool sentHas(const Mc5RouteState &s, uint32_t id)
{
    for (uint8_t k = 0; k < MC5_ROUTE_SENT; k++)
        if (s.sent[k] == id)
            return true;
    return false;
}

static_assert(256 % MC5_ROUTE_SENT == 0, "the counter of the sent ids wraps with the table");

void sentAdd(Mc5RouteState &s, uint32_t id)
{
    if (!sentHas(s, id))
        s.sent[s.sentNext++ % MC5_ROUTE_SENT] = id;   // 32 divides 256: the counter wraps with the table
}

void sentDel(Mc5RouteState &s, uint32_t id)
{
    for (uint32_t &x : s.sent)
        if (x == id)
            x = 0;
}

// A foreign frame goes out: record the id and take its carry entry. False: there is none (evicted, expired, or never stored).
bool takeCarry(Mc5RouteState &s, uint32_t id, Mc5RouteCarry &e)
{
    sentAdd(s, id);
    Mc5RouteCarry *c = carryFind(s, id);
    if (!c)
        return false;
    e = *c;
    c->used = false;
    return true;
}

// The MeshCom 5 copy of a foreign frame: put back what the MeshCom 4 frame could not carry. Without an entry the copy goes as it is.
bool copyForeign(Mc5RouteState &s, Mc5Frame &f, const Info &i, uint8_t *out)
{
    Mc5RouteCarry e;
    if (!takeCarry(s, f.id, e) || e.path.count > MC5_RELAYS_MAX)
        return false;
    setPath(f, e.path, e.hop, e.targeted);
    if ((e.type == MC5_T_PATH_ACK && f.type == MC5_TEXT_ACK) || (e.type == MC5_T_TEXT_PATH && f.type == MC5_TEXT))
    {
        const int n = body(e.type, i, e.extra, out);   // too long: the copy keeps the plain type, with the path
        if (n)
            setBody(f, e.type, out, n);
    }
    return true;
}

// Own text ACK: targeted when the message came targeted and the way is usable, else a path ACK with the way the message took.
bool copyAck(Mc5RouteState &s, Mc5Frame &f, const Info &i, uint8_t *out)
{
    Mc5RoutePeer *q = peerFind(s, i.to);
    if (!q || !(q->flags & F_FROM) || q->fromNo != i.ack)   // the way of that message is not known
        return false;
    if ((q->flags & F_TGT) && usable(*q))
    {
        setPath(f, q->to, q->to.count, true);
        s.st.targeted++;
        return true;
    }
    const int n = body(MC5_T_PATH_ACK, i, q->from, out);
    if (n)
        setBody(f, MC5_T_PATH_ACK, out, n), s.st.pathAck++;
    return n != 0;
}

// Own personal message with ACK request. Targeted: first attempt, priority 0, plain or table text, usable path.
bool copyMsg(Mc5RouteState &s, Mc5Frame &f, const Info &i, uint32_t gwId, uint32_t now, uint8_t *out)
{
    if (!f.ackRequest)
        return false;
    Mc5RoutePeer *q = peerFind(s, i.to);
    const bool tg = pnRetryId(f.id, gwId, 0) == f.id && f.prio == 0 && f.textKind <= 1 && q && usable(*q);   // a repeat floods
    waitPut(s, i.to, f.id, tg, now);
    if (!tg)
        return false;
    setPath(f, q->to, q->to.count, true);
    s.st.targeted++;
    if (!(q->flags & F_BACK) && (q->flags & F_FROM))   // the peer does not know its way back yet
    {
        const int n = body(MC5_T_TEXT_PATH, i, q->from, out);
        if (n)
            setBody(f, MC5_T_TEXT_PATH, out, n), s.st.withBack++;
    }
    return true;
}

// A frame to forward on a path: its turn, not done yet, and no copy of it waits for the MeshCom 5 copy. Recorded as forwarded at once.
Mc5RouteVerdict forwardTargeted(Mc5RouteState &s, const Mc5Frame &f, const Info &i, uint16_t me, uint32_t now)
{
    if (f.relay[f.relayCount - f.hop] != me || sentHas(s, f.id) || carryFind(s, f.id))
    {
        s.st.silent++;
        return MC5_RR_SILENT;
    }
    carryPut(s, f, i, pathOf(f), true, now);
    sentAdd(s, f.id);
    return MC5_RR_FORWARD;
}

// A flooded frame to relay: the raw path with this node appended is kept for the copy. A known id is dropped by the MeshCom 4 relay.
void relayFlooded(Mc5RouteState &s, const Mc5Frame &f, const Info &i, uint16_t me, bool known, uint32_t now)
{
    Mc5Path p = pathOf(f);
    if (known || carryFind(s, f.id) || p.count >= MC5_RELAYS_MAX || has(p, me))
        return;
    p.hash[p.count++] = me;
    carryPut(s, f, i, p, false, now);
}
}

bool mc5RouteHandles(const Mc5Frame &f)
{
    return (f.type == MC5_TEXT && f.destKind == MC5_TO_CALL) || f.type == MC5_TEXT_ACK || f.type == MC5_T_PATH_ACK || f.type == MC5_T_TEXT_PATH;
}

Mc5RouteVerdict mc5RouteOnRx(Mc5RouteState &s, const Mc5Frame &f, const Mc5Station &own, bool known, bool relayOn, uint32_t now)
{
    if (!mc5RouteHandles(f))
        return MC5_RR_NORMAL;
    sweep(s, now);
    const bool tg = f.targeted;
    const Mc5RouteVerdict no = tg ? MC5_RR_SILENT : MC5_RR_NORMAL;   // what a frame gets that is not for forwarding
    Info i;
    if (f.relayCount > MC5_RELAYS_MAX || (tg && f.hop > f.relayCount) || is(f.call, f.ssid, own) || !parse(f, i))
        return no;
    const uint16_t me = hashOf(own);
    if (is(i.to.call, i.to.ssid, own))
    {
        if (f.track)
            return no;   // from a station with the track flag nothing is learned
        if (f.type == MC5_TEXT_ACK || f.type == MC5_T_PATH_ACK)
            learnAck(s, f, i, me, now);
        else
            learnMsg(s, f, i, me, now);
        return no;
    }
    if (!relayOn || f.hop == 0)
        return no;
    if (tg)
        return forwardTargeted(s, f, i, me, now);
    relayFlooded(s, f, i, me, known, now);
    return no;
}

void mc5RouteDropped(Mc5RouteState &s, uint32_t id)
{
    Mc5RouteCarry *c = carryFind(s, id);
    if (c)
    {
        if (c->targeted)
            sentDel(s, id);   // recorded at the FORWARD; an id that went out earlier (no carry entry any more) stays
        c->used = false;
    }
    for (Mc5RouteWait &w : s.wait)
        if (w.used && w.id == id)
            w.used = false;
}

int mc5RoutePlain(Mc5Frame &f)
{
    if (!mc5RouteHandles(f))
        return 0;
    Info i;
    if (f.relayCount > MC5_RELAYS_MAX || (f.targeted && f.hop > f.relayCount) || !parse(f, i))
        return MC5_E_RANGE;
    if (f.targeted)
        f.relayCount = (uint8_t)(f.relayCount - f.hop), f.targeted = false;
    if (f.type == MC5_T_PATH_ACK || f.type == MC5_T_TEXT_PATH)
    {
        const bool ack = f.type == MC5_T_PATH_ACK;
        f.type = ack ? MC5_TEXT_ACK : MC5_TEXT;
        f.destKind = MC5_TO_CALL, f.destGroup = 0, f.destSsid = i.to.ssid;
        memset(f.destName, 0, sizeof f.destName);
        memcpy(f.destName, i.to.call, sizeof i.to.call);
        f.rej = i.rej, f.ackNo = i.ack, f.ackRequest = i.ackReq, f.textKind = i.textKind, f.text = i.text, f.textLen = i.textLen;
    }
    return 0;
}

bool mc5RouteOnCopy(Mc5RouteState &s, Mc5Frame &f, const Mc5Station &own, uint32_t gwId, bool enabled, uint32_t now, uint8_t *out)
{
    const bool mine = is(f.call, f.ssid, own);
    const bool part = f.type == MC5_TEXT_PART && !mine;   // a text "(1/2) ..." of a relayed frame became type 6: nothing to put back
    Info i;
    if (!part && ((f.type != MC5_TEXT && f.type != MC5_TEXT_ACK) || !mc5RouteHandles(f) || !parse(f, i)))
        return false;
    sweep(s, now);
    if (part)
    {
        Mc5RouteCarry e;
        takeCarry(s, f.id, e);   // records the id, frees the entry, leaves the frame
        return false;
    }
    if (!mine)
        return copyForeign(s, f, i, out);
    if (!enabled || f.relayCount || f.targeted)
        return false;
    return f.type == MC5_TEXT_ACK ? copyAck(s, f, i, out) : copyMsg(s, f, i, gwId, now, out);
}

bool mc5RouteList(const Mc5RouteState &s, uint8_t n, uint32_t now, Mc5RouteView &v)
{
    for (uint8_t k = 0; k < MC5_ROUTE_PEERS; k++)
    {
        const Mc5RoutePeer &q = s.peer[k];
        if (!(q.flags & F_USED) || n--)
            continue;
        v.peer = q.peer;
        v.known = (q.flags & F_TO) && age(now, q.toMs) < MC5_ROUTE_LIFE_MS;
        v.paused = (q.flags & F_PAUSE) && age(now, q.pauseMs) < MC5_ROUTE_PAUSE_MS;
        v.backKnown = (q.flags & F_BACK) != 0;
        v.relays = q.to.count;
        v.fails = q.fails;
        v.ageS = age(now, q.toMs) / 1000;
        return true;
    }
    return false;
}
