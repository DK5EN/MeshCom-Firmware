// MC5-APP-01: host simulation of the MeshCom 5 transfer. N nodes, each with the real Mc5XferTx, Mc5XferRx and Mc5Seen; a half-duplex
// shared channel with time, airtime from a formula, random loss per link, collisions, listen-before-send with a random wait; every
// frame really goes through mc5Encode, mc5Decode, mc5Relay and the body decoder. Fake apps on both sides. Test code: heap, STL and
// logging are fine here; the modules under test have none of them.
//
// The "glue" (what the later firmware does between radio, relay and the two state machines) is in the glue* members; they are small
// on purpose: glueFrameFromOut, glueOnFrame, glueDeliver, glueOffer, glueStatus, glueForward, gluePump, gluePathOf, glueBackPathWanted.
#pragma once

#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <deque>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "mc5_body.h"
#include "mc5_codec.h"
#include "mc5_relay.h"
#include "mc5_xfer.h"

namespace sim
{
const int NMAX = 10;
const uint32_t TICK_MS = 35;     // = one CSMA slot (CSMA_SLOT_SIZE)
const uint32_t CAD_MS = 28;     // a transmission younger than this is not heard yet by the listen-before-send check
const size_t RELAYQ_MAX = 4;      // MC5_APP_RADIO_OUT: frames waiting for the radio, own and relay together
// The wait before every send (src/csma_timing.h, configuration_global.h, OnRxDone, loraTxNormalEnd): after EVERY frame heard and after every own
// send a node is quiet for a hold that depends on the class of what it wants to send; then one CAD scan: free = send, busy = start again.
//   normal messages (priorities 1 to 3): 3000 ms + 0..10 slots of 35 ms; after 20 s of waiting 500..1500 ms, after 60 s 100 ms (age floor);
//     on retries 5/6 and 2/3 of the base, from the third retry 100 ms
//   frames of types 16 to 23 today: the relay class, 4500 ms + 0..10 slots ("today"); proposed: a short hold of their own, HoldCfg ("new")
const uint32_t CSMA_SLOT_MS = 35, CSMA_NORMAL_BASE_MS = 3000, CSMA_RAPID_MS = 100;
#ifdef MC5_HOLD_T_BASE_MS   // the numbers of the proposal (src/mc5_xfer.h), when the sources have it
#define SIM_HOLD_DEFAULTS MC5_HOLD_T_BASE_MS, MC5_HOLD_T_SLOTS, MC5_HOLD_F_BASE_MS, MC5_HOLD_F_SLOTS
#else
#define SIM_HOLD_DEFAULTS 300u, 10u, 500u, 40u
#endif
struct HoldCfg
{
    uint32_t tBase, tSlots;   // frames with a given way (targeted)
    uint32_t fBase, fSlots;   // flooded frames
    HoldCfg() : tBase(0), tSlots(0), fBase(0), fSlots(0) { set(SIM_HOLD_DEFAULTS); }
    void set(uint32_t a, uint32_t b, uint32_t c, uint32_t d) { tBase = a; tSlots = b; fBase = c; fSlots = d; }
};
const uint64_t LOCK_MS = 60;     // preamble: 12.25 symbols of 4.1 ms
const unsigned CAPTURE_PM = 500; // a frame that was there first survives an interferer in half of the cases

// SF10, 250 kHz, CR 4/5, preamble 8, explicit header, CRC on, no low data rate optimisation.
inline uint32_t airMs(size_t len)
{
    const double tsym = 1024.0 / 250.0;
    const double pl = (double)len;
    double sym = ceil((8.0 * pl - 4.0 * 10 + 28 + 16) / (4.0 * 10)) * 5.0;
    if (sym < 0)
        sym = 0;
    return (uint32_t)ceil((8 + 4.25 + 8 + sym) * tsym);
}

struct Rng
{
    uint64_t s;
    void seed(uint64_t x)
    {
        s = (x + 1) * 0x9E3779B97F4A7C15ull ^ 0xD1B54A32D192ED03ull;
        for (int i = 0; i < 8; i++)
            next();
    }
    uint32_t next()
    {
        s ^= s << 13;
        s ^= s >> 7;
        s ^= s << 17;
        return (uint32_t)(s >> 16);
    }
    uint32_t below(uint32_t n) { return n ? next() % n : 0; }
    uint32_t range(uint32_t lo, uint32_t hi) { return lo + below(hi - lo + 1); }   // both included
    bool permille(unsigned p) { return below(1000) < p; }
};

inline void digestOf(const uint8_t *p, size_t n, uint8_t out[8])   // stands in for SHA-256: the state machines never look at it
{
    uint64_t h = 1469598103934665603ull;
    for (size_t i = 0; i < n; i++)
        h = (h ^ p[i]) * 1099511628211ull;
    for (int i = 0; i < 8; i++)
        out[i] = (uint8_t)(h >> (56 - 8 * i));
}

struct Wire { uint8_t b[MC5_FRAME_MAX]; uint8_t len; uint8_t type; bool relayed; bool targeted; bool normal; bool fromTx; };
struct TxRec { int node; uint64_t start, end; Wire w; };

struct Object { std::vector<uint8_t> data; uint8_t digest[8]; };

struct SApp   // the app of the sending node
{
    bool started = false, gotFinal = false;
    uint16_t xid = 0;
    uint32_t size = 0;
    uint8_t blockLen = 0;
    uint8_t finalState = 0, finalReason = 0, lastDone = 0, lastTotal = 0;
    uint64_t tStart = 0, tFinal = 0;
    unsigned reports = 0, needs = 0, dataOk = 0, dataRefused = 0;
};

struct Store   // what one app holds of one incoming object
{
    uint32_t size = 0;
    uint8_t blockLen = 0, total = 0;
    std::vector<uint8_t> data;
    std::vector<uint8_t> have;   // per block 0/1
    uint8_t map[32];
    uint8_t digest[8];
    unsigned doneTries = 0;
    bool doneSent = false;
    Store() { memset(map, 0, sizeof map); memset(digest, 0, sizeof digest); }
    unsigned count() const { unsigned c = 0; for (size_t i = 0; i < have.size(); i++) c += have[i]; return c; }
};

struct RApp   // the app of the receiving node
{
    bool present = true;
    std::map<uint16_t, Store> st;
    bool finalSeen = false;
    uint16_t finalXid = 0;
    uint8_t finalState = 0, finalReason = 0;
    uint64_t tFinal = 0;
    unsigned badContent = 0, dupDiff = 0, dupSame = 0, offers = 0, doneRefused = 0;
};

struct Node
{
    Mc5Station me;
    uint16_t hash = 0;
    bool up = true;
    Mc5Seen seen;
    Mc5XferTx tx;
    Mc5XferRx rx;
    std::deque<Wire> relayQ, ownQ;
    uint32_t idCtr = 0;
    bool sending = false, boSet = false;
    uint64_t boEnd = 0;
    uint64_t lastEvent = 0;          // the last frame heard or sent: the holds count from here
    uint32_t holdT = 0, holdF = 0, slotN = 0, jitN = 0;   // drawn at that event: targeted, flooded, normal slots, age-floor jitter
    int cadAttempt = 0;
    std::deque<uint64_t> normalQ;    // normal messages waiting: the time they were queued
    std::deque<uint32_t> normalBase; // and their hold: 3000 (text, ACK), 4500 (relay), 5500 (position, heartbeat: never an age floor)
    bool appReady = true;
    std::vector<Mc5Station> blocked;
    SApp sa;
    RApp ra;
    unsigned sent[32], sentRelay[32], relayDrops = 0;
    Node() { memset(&seen, 0, sizeof seen); memset(&tx, 0, sizeof tx); memset(&rx, 0, sizeof rx); memset(sent, 0, sizeof sent); memset(sentRelay, 0, sizeof sentRelay); }
};

enum EvKind { EV_START, EV_TXDATA, EV_RXHAVE, EV_RXSTORE, EV_RXDONE, EV_FN };
struct Sim;
struct Ev
{
    int kind = EV_FN;
    int node = 0;
    uint16_t xid = 0;
    int index = 0;
    std::vector<uint8_t> data;
    std::function<void(Sim &)> fn;
};

inline bool sameSt(const Mc5Station &a, const Mc5Station &b) { return a.ssid == b.ssid && strncmp(a.call, b.call, sizeof a.call) == 0; }

struct Sim
{
    Rng rng;
    uint64_t t = 0;
    uint32_t epoch = 0;
    int n = 0;
    bool hear[NMAX][NMAX];            // hear[a][b]: b hears a
    uint16_t lossPm[NMAX][NMAX];      // per mille, a to b
    Node *nd;
    std::vector<TxRec> log;
    std::vector<size_t> open;
    std::multimap<uint64_t, Ev> evq;
    std::map<uint16_t, Object> truth;   // what the sending app holds, by transfer number
    std::function<void(Sim &)> hook;    // every tick, after the events
    std::function<bool(int, const Wire &)> jam;   // true: this transmission is lost for everybody
    std::deque<std::string> lines;
    unsigned collisions = 0, lost = 0, delivered = 0, decodeFail = 0, sendFail = 0;
    int mac_mode = 2;    // 0: short random wait of the first version, 1: holds as the firmware has them today, 2: the proposed short hold
    HoldCfg hold;
    uint32_t normalMinMs = 0, normalMaxMs = 0;    // every node sends a normal message this often (0: none)
    uint64_t nextNormal[NMAX];
    bool normalClasses = true;    // normal messages of every class, not only texts (bench 2026-12-19: a heartbeat at the relay stopped an object)
    bool echoOn = true;           // the sender is told when it hears its block from the first relay
    bool normalShares = true;     // false: a normal message before one of ours waits its own long hold (the rule until 2026-12-19)
    struct NWait { uint32_t ms; bool xfer, text; };
    std::vector<NWait> normalWaits;
    unsigned normalSent = 0;
    bool echo = false;   // print the log lines at once
    bool trace = false;  // log every frame on the channel
    uint32_t chatterMinMs = 0, chatterMaxMs = 0;   // background traffic: every node floods a type 18 frame this often (0: none)
    uint64_t nextChat[NMAX];

    Sim() : nd(new Node[NMAX]) { memset(hear, 0, sizeof hear); memset(lossPm, 0, sizeof lossPm); memset(nextChat, 0, sizeof nextChat); memset(nextNormal, 0, sizeof nextNormal); }
    ~Sim() { delete[] nd; }
    Sim(const Sim &) = delete;
    Sim &operator=(const Sim &) = delete;

    uint32_t now32() const { return (uint32_t)(t + epoch); }

    void lg(int node, const char *fmt, ...)
    {
        char buf[200];
        va_list ap;
        va_start(ap, fmt);
        vsnprintf(buf, sizeof buf, fmt, ap);
        va_end(ap);
        char ln[260];
        snprintf(ln, sizeof ln, "%8.3f n%d %s", (double)t / 1000.0, node, buf);
        if (echo)
            puts(ln);
        lines.push_back(ln);
        if (lines.size() > 400)
            lines.pop_front();
    }

    // ---- setup -----------------------------------------------------------------------------------------------------------
    void init(int count, uint64_t seed, bool wrapClock)
    {
        n = count;
        rng.seed(seed);
        epoch = wrapClock ? 0xFFFFFFFFu - 20000u - rng.below(40000) : 1000u + rng.below(100000);
        for (int i = 0; i < n; i++)
        {
            Node &x = nd[i];
            memset(&x.me, 0, sizeof x.me);
            snprintf(x.me.call, sizeof x.me.call, "SIM%c", 'A' + i);
            for (x.me.ssid = (uint8_t)(i + 1);; x.me.ssid++)   // distinct relay hashes: a clash is a topic of the relay test
            {
                x.hash = mc5CallHash(x.me.call, x.me.ssid, 0);
                bool clash = false;
                for (int j = 0; j < i; j++)
                    clash = clash || nd[j].hash == x.hash;
                if (!clash)
                    break;
            }
            x.idCtr = rng.next();
            x.lastEvent = 0;
            evArm(x);
        }
    }
    void link(int a, int b, unsigned lossPermille)
    {
        hear[a][b] = hear[b][a] = true;
        lossPm[a][b] = lossPm[b][a] = (uint16_t)lossPermille;
    }
    int nodeOfHash(uint16_t h) const
    {
        for (int i = 0; i < n; i++)
            if (nd[i].hash == h)
                return i;
        return -1;
    }
    // shortest way in links, -1 when there is none; nodes marked down are not used
    int hops(int a, int b) const
    {
        int d[NMAX];
        for (int i = 0; i < n; i++)
            d[i] = -1;
        d[a] = 0;
        std::deque<int> q(1, a);
        while (!q.empty())
        {
            int x = q.front();
            q.pop_front();
            for (int y = 0; y < n; y++)
                if (hear[x][y] && d[y] < 0 && nd[y].up)
                {
                    d[y] = d[x] + 1;
                    q.push_back(y);
                }
        }
        return d[b];
    }

    // ---- events ----------------------------------------------------------------------------------------------------------
    void at(uint64_t when, const Ev &e) { evq.insert(std::make_pair(when, e)); }
    void after(uint64_t ms, const Ev &e) { at(t + ms, e); }
    void doAt(uint64_t when, std::function<void(Sim &)> fn)
    {
        Ev e;
        e.kind = EV_FN;
        e.fn = fn;
        at(when, e);
    }

    // The sending app starts a transfer to `dst` of `size` bytes at `when`.
    void addTransfer(int src, int dst, uint32_t size, uint8_t blockLen, uint16_t xid, uint64_t when, bool wrongDigest = false, uint8_t kind = MC5_K_FILE)
    {
        Object o;
        o.data.resize(size);
        for (uint32_t i = 0; i < size; i++)
            o.data[i] = (uint8_t)rng.next();
        digestOf(o.data.data(), size, o.digest);
        if (wrongDigest)
            o.digest[0] ^= 0x5A;   // the offer claims another digest than the content has
        truth[xid] = o;
        Node &s = nd[src];
        Mc5Offer off;
        memset(&off, 0, sizeof off);
        off.to = nd[dst].me;
        off.xid = xid;
        off.kind = kind;
        off.format = 0;
        off.size = size;
        off.blockLen = blockLen;
        memcpy(off.digest, o.digest, 8);
        snprintf(off.name, sizeof off.name, "obj%u.bin", (unsigned)xid);
        doAt(when, [=](Sim &sm) {
            Node &x = sm.nd[src];
            SApp &a = x.sa;
            a = SApp();
            a.xid = xid;
            a.size = size;
            a.blockLen = blockLen;
            a.tStart = sm.t;
            bool ok = mc5TxStart(x.tx, off, airMs, sm.now32());
            a.started = ok;
            sm.lg(src, "app: TX_START xid=%u size=%u -> %s", (unsigned)xid, (unsigned)size, ok ? "ok" : "REFUSED by node");
        });
        (void)s;
    }

    // ---- node actions (used by scenarios) --------------------------------------------------------------------------------
    void killNode(int i)
    {
        nd[i].up = false;
        nd[i].relayQ.clear();
        nd[i].ownQ.clear();
        lg(i, "node dies");
    }
    void restartNode(int i, uint32_t appBackMs)   // state lost, the app keeps its blocks and comes back with QUERY
    {
        Node &x = nd[i];
        memset(&x.seen, 0, sizeof x.seen);
        memset(&x.tx, 0, sizeof x.tx);
        memset(&x.rx, 0, sizeof x.rx);
        x.relayQ.clear();
        x.ownQ.clear();
        x.idCtr = rng.next();
        x.appReady = false;
        x.sa.started = false;
        lg(i, "node restarts, state lost");
        doAt(t + appBackMs, [=](Sim &sm) { sm.appBack(i, false); });
    }
    void appAway(int i)
    {
        nd[i].ra.present = false;
        nd[i].appReady = false;   // the session is over
        lg(i, "app away");
    }
    void appBack(int i, bool emptyStore)
    {
        Node &x = nd[i];
        x.ra.present = true;
        if (emptyStore)
            x.ra.st.clear();
        x.appReady = true;
        mc5RxQuery(x.rx);
        lg(i, "app back%s, QUERY", emptyStore ? " with an empty store" : "");
    }
    void cancelTx(int i)
    {
        Node &x = nd[i];
        bool r = mc5TxCancel(x.tx, x.sa.xid, now32());
        lg(i, "app: CANCEL outgoing -> %d", (int)r);
    }
    void cancelRx(int i)
    {
        Node &x = nd[i];
        bool r = mc5RxCancel(x.rx, x.rx.offer.xid, now32());
        lg(i, "app: CANCEL incoming -> %d", (int)r);
    }

    // ---- glue: what the firmware does between radio, relay decision and state machines ----------------------------------------
    static Mc5Station gluePrefix(const Mc5Frame &f)   // sender of a received frame
    {
        Mc5Station s;
        memset(&s, 0, sizeof s);
        memcpy(s.call, f.call, 9);
        s.ssid = f.ssid;
        return s;
    }
    static Mc5Path gluePathOf(const Mc5Frame &f)   // the relay hashes of a frame, in the order they stand
    {
        Mc5Path p;
        memset(&p, 0, sizeof p);
        p.count = f.relayCount;
        for (uint8_t i = 0; i < f.relayCount && i < MC5_RELAYS_MAX; i++)
            p.hash[i] = f.relay[i];
        return p;
    }
    // Own frame from a SEND of a state machine: targeted: relay list = path, hop = path.count; flooded: hop MC5_OFFER_HOPS.
    static bool glueFrameFromOut(const Node &x, const Mc5XferOut &o, uint32_t id, Mc5Frame &f)
    {
        memset(&f, 0, sizeof f);
        f.type = o.type;
        memcpy(f.call, x.me.call, 9);
        f.ssid = x.me.ssid;
        f.id = id;
        f.targeted = o.targeted;
        if (o.targeted)
        {
            f.relayCount = o.path.count;
            f.hop = o.path.count;
            for (uint8_t i = 0; i < o.path.count; i++)
                f.relay[i] = o.path.hash[i];
        }
        else
            f.hop = MC5_OFFER_HOPS;
        f.text = o.body;
        f.textLen = o.len;
        return true;
    }
    // A flooded status that comes to the sender collects the way back; it is for this transfer only when sender and number fit.
    static bool glueBackPathWanted(const Node &x, const Mc5Station &from, const Mc5Status &s)
    {
        return x.tx.phase != 0 && s.xid == x.tx.offer.xid && sameSt(from, x.tx.offer.to);
    }

    void glueForward(Node &x, const Mc5Frame &f)
    {
        Wire w;
        int len = mc5Encode(f, w.b, sizeof w.b);
        if (len <= 0)
        {
            sendFail++;
            return;
        }
        w.len = (uint8_t)len;
        w.type = f.type;
        w.relayed = true;
        w.targeted = f.targeted;
        w.normal = false;
        w.fromTx = false;
        if (x.relayQ.size() + x.ownQ.size() >= RELAYQ_MAX)
        {
            x.relayDrops++;
            return;
        }
        x.relayQ.push_back(w);
    }

    void glueOffer(Node &x, const Mc5Frame &f, const Mc5Offer &o)
    {
        // flooded: travelled = the relay hashes in the frame; targeted: nullptr
        Mc5Path trav = gluePathOf(f);
        const Mc5Station from = gluePrefix(f);
        bool blocked = false;
        for (size_t i = 0; i < x.blocked.size(); i++)
            blocked = blocked || sameSt(x.blocked[i], from);
        lg((int)(&x - nd), "rx offer xid=%u %s relays=%u", (unsigned)o.xid, f.targeted ? "targeted" : "flooded", (unsigned)f.relayCount);
        mc5RxOffer(x.rx, from, o, f.targeted ? nullptr : &trav, x.appReady, blocked, airMs, now32());
    }

    void glueStatus(Node &x, const Mc5Frame &f, const Mc5Status &s)
    {
        const Mc5Station from = gluePrefix(f);
        lg((int)(&x - nd), "rx status xid=%u state=%u reason=%u map=%u %s", (unsigned)s.xid, (unsigned)s.state, (unsigned)s.reason, (unsigned)s.mapLen,
           f.targeted ? "targeted" : "flooded");
        if (!f.targeted && glueBackPathWanted(x, from, s))
            mc5TxBackPath(x.tx, gluePathOf(f));
        mc5TxStatus(x.tx, from, s, now32());
        mc5RxStatus(x.rx, from, s, now32());
    }

    void glueDeliver(Node &x, const Mc5Frame &f)
    {
        const Mc5Station from = gluePrefix(f);
        if (f.type == MC5_T_OFFER)
        {
            Mc5Offer o;
            if (mc5T19Decode(f.text, f.textLen, o) == 0)
                glueOffer(x, f, o);
            else
                decodeFail++;
        }
        else if (f.type == MC5_T_BLOCK)
        {
            Mc5Block b;
            if (mc5T20Decode(f.text, f.textLen, b) == 0)
                mc5RxBlock(x.rx, from, b, now32());
            else
                decodeFail++;
        }
        else if (f.type == MC5_T_STATUS)
        {
            Mc5Status s;
            if (mc5T21Decode(f.text, f.textLen, s) == 0)
                glueStatus(x, f, s);
            else
                decodeFail++;
        }
    }

    void glueOnFrame(Node &x, Mc5Frame &f)
    {
        const Mc5Frame rxf = f;   // as received; f is changed by the relay decision
        if (echoOn && f.type == MC5_T_BLOCK && f.targeted && f.relayCount > 0 && f.hop + 1 == f.relayCount && sameSt(gluePrefix(f), x.me))
            mc5TxEcho(x.tx, now32());
        Mc5RelayDo d = mc5Relay(x.seen, f, x.me);
        if (trace)
        {
            const char *why = "";
            if (!d.deliver && !d.forward)
            {
                bool inList = false;
                for (uint8_t k = 0; k < rxf.relayCount; k++)
                    inList = inList || rxf.relay[k] == x.hash;
                if (sameSt(gluePrefix(rxf), x.me))
                    why = "own frame";
                else if (rxf.hop == 0)
                    why = "hop limit used up (or destination)";
                else if (rxf.relayCount >= MC5_RELAYS_MAX)
                    why = "relay list full";
                else if (inList)
                    why = "own hash already in the list";
                else
                    why = "id seen before (duplicate) or addressed to this node";
            }
            lg((int)(&x - nd), "  heard (via n%d) type %u id %08x from %s-%u hop %u relays %u -> deliver %d forward %d %s", curTx, (unsigned)rxf.type, (unsigned)rxf.id, rxf.call,
               (unsigned)rxf.ssid, (unsigned)rxf.hop, (unsigned)rxf.relayCount, (int)d.deliver, (int)d.forward, why);
        }
        if (d.deliver)
            glueDeliver(x, rxf);
        if (d.forward)
            glueForward(x, f);
    }

    static bool radioFree(const Node &x) { return !x.sending && x.relayQ.empty() && x.ownQ.empty(); }

    void queueOwn(int i, const Mc5XferOut &o, bool fromTx = false)
    {
        Node &x = nd[i];
        Mc5Frame f;
        glueFrameFromOut(x, o, x.idCtr++, f);
        Wire w;
        int len = mc5Encode(f, w.b, sizeof w.b);
        if (len <= 0)
        {
            sendFail++;
            lg(i, "ENCODE FAILED type %u: %d", (unsigned)o.type, len);
            return;
        }
        w.len = (uint8_t)len;
        w.type = f.type;
        w.relayed = false;
        w.targeted = f.targeted;
        w.normal = false;
        w.fromTx = fromTx;
        mc5SeenOwn(x.seen, f.id);
        x.ownQ.push_back(w);
        describe(i, o);
    }
    void describe(int i, const Mc5XferOut &o)
    {
        if (o.type == MC5_T_BLOCK)
        {
            Mc5Block b;
            if (mc5T20Decode(o.body, o.len, b) == 0)
                lg(i, "tx block idx=%u%s via %u relays", (unsigned)b.index, b.poll ? " POLL" : "", (unsigned)o.path.count);
        }
        else if (o.type == MC5_T_OFFER)
            lg(i, "tx offer %s via %u relays", o.targeted ? "targeted" : "flooded", (unsigned)o.path.count);
        else if (o.type == MC5_T_STATUS)
        {
            Mc5Status s;
            if (mc5T21Decode(o.body, o.len, s) == 0)
                lg(i, "tx status state=%u reason=%u map=%u bytes %s", (unsigned)s.state, (unsigned)s.reason, (unsigned)s.mapLen, o.targeted ? "targeted" : "flooded");
        }
    }

    void gluePump(int i)
    {
        Node &x = nd[i];
        if (!x.up)
            return;
        for (int k = 0; k < 64; k++)
        {
            Mc5XferOut o;
            memset(&o, 0, sizeof o);
            Mc5Do d = mc5TxStep(x.tx, radioFree(x), o, now32());
            if (d == MC5_DO_NOTHING)
                break;
            if (d == MC5_DO_SEND)
                queueOwn(i, o, true);
            else if (d == MC5_DO_NEED)
            {
                x.sa.needs++;
                lg(i, "tx NEED idx=%u count=%u", (unsigned)o.index, (unsigned)o.count);
                for (unsigned c = 0; c < o.count; c++)
                {
                    Ev e;
                    e.kind = EV_TXDATA;
                    e.node = i;
                    e.xid = o.xid;
                    e.index = o.index + (int)c;
                    after(rng.range(50, 800), e);   // the app is slow: 50 to 800 ms
                }
            }
            else if (d == MC5_DO_REPORT)
            {
                SApp &a = x.sa;
                a.reports++;
                a.lastDone = o.done;
                a.lastTotal = o.total;
                lg(i, "tx REPORT state=%u reason=%u %u/%u", (unsigned)o.state, (unsigned)o.reason, (unsigned)o.done, (unsigned)o.total);
                if (o.state >= MC5_X_DONE && !a.gotFinal)
                {
                    a.gotFinal = true;
                    a.finalState = o.state;
                    a.finalReason = o.reason;
                    a.tFinal = t;
                }
            }
        }
        for (int k = 0; k < 64; k++)
        {
            Mc5XferOut o;
            memset(&o, 0, sizeof o);
            Mc5Do d = mc5RxStep(x.rx, radioFree(x), o, now32());
            if (d == MC5_DO_NOTHING)
                break;
            if (d == MC5_DO_SEND)
                queueOwn(i, o);
            else if (d == MC5_DO_OFFER)
            {
                RApp &a = x.ra;
                a.offers++;
                lg(i, "rx OFFER to app xid=%u (app %s)", (unsigned)o.xid, a.present ? "there" : "away");
                if (a.present)
                {
                    ensureStore(x, o.xid);
                    Ev e;
                    e.kind = EV_RXHAVE;
                    e.node = i;
                    e.xid = o.xid;
                    after(rng.range(50, 400), e);
                }
            }
            else if (d == MC5_DO_DATA)
            {
                if (x.ra.present)
                {
                    Ev e;
                    e.kind = EV_RXSTORE;
                    e.node = i;
                    e.xid = o.xid;
                    e.index = o.index;
                    e.data.assign(o.body, o.body + o.len);
                    after(rng.range(20, 400), e);
                }
            }
            else if (d == MC5_DO_REPORT)
            {
                RApp &a = x.ra;
                lg(i, "rx REPORT state=%u reason=%u %u/%u", (unsigned)o.state, (unsigned)o.reason, (unsigned)o.done, (unsigned)o.total);
                if (o.state >= MC5_X_DONE)
                {
                    a.finalSeen = true;
                    a.finalXid = o.xid;
                    a.finalState = o.state;
                    a.finalReason = o.reason;
                    a.tFinal = t;
                }
            }
        }
    }

    // ---- the fake receiving app --------------------------------------------------------------------------------------------
    Store &ensureStore(Node &x, uint16_t xid)
    {
        std::map<uint16_t, Store>::iterator it = x.ra.st.find(xid);
        if (it != x.ra.st.end())
            return it->second;
        Store &s = x.ra.st[xid];
        const Mc5Offer &o = x.rx.offer;   // what RX_OFFER told the app
        s.size = o.size;
        s.blockLen = o.blockLen;
        s.total = (uint8_t)((o.size + o.blockLen - 1) / o.blockLen);
        s.data.assign(o.size, 0);
        s.have.assign(s.total, 0);
        memcpy(s.digest, o.digest, 8);
        return s;
    }

    void appEvent(const Ev &e)
    {
        Node &x = nd[e.node];
        switch (e.kind)
        {
        case EV_TXDATA:
        {
            const std::map<uint16_t, Object>::const_iterator o = truth.find(e.xid);
            if (!x.sa.started || o == truth.end() || e.xid != x.sa.xid)
                return;
            const size_t off = (size_t)e.index * x.sa.blockLen;
            if (off >= x.sa.size)
                return;
            const size_t len = std::min<size_t>(x.sa.blockLen, x.sa.size - off);
            if (mc5TxData(x.tx, e.xid, (uint8_t)e.index, o->second.data.data() + off, len))
                x.sa.dataOk++;
            else
                x.sa.dataRefused++;
            return;
        }
        case EV_RXHAVE:
        {
            if (!x.ra.present)
                return;
            std::map<uint16_t, Store>::iterator it = x.ra.st.find(e.xid);
            if (it == x.ra.st.end())
                return;
            Store &s = it->second;
            memset(s.map, 0, sizeof s.map);
            for (unsigned i = 0; i < s.total; i++)
                if (s.have[i])
                    s.map[i >> 3] |= (uint8_t)(0x80 >> (i & 7));
            bool r = mc5RxHave(x.rx, e.xid, s.map, now32());
            lg(e.node, "app: RX_HAVE xid=%u has %u/%u -> %d", (unsigned)e.xid, s.count(), (unsigned)s.total, (int)r);
            maybeDone(e.node, e.xid);
            return;
        }
        case EV_RXSTORE:
        {
            if (!x.ra.present)
                return;
            std::map<uint16_t, Store>::iterator it = x.ra.st.find(e.xid);
            if (it == x.ra.st.end())
                return;
            Store &s = it->second;
            const unsigned idx = (unsigned)e.index;
            const size_t len = e.data.size();
            if (idx >= s.total || len != (idx + 1 < s.total ? s.blockLen : s.size - (size_t)(s.total - 1) * s.blockLen))
            {
                x.ra.badContent++;
                lg(e.node, "app: BAD DATA length idx=%u", idx);
                return;
            }
            const std::map<uint16_t, Object>::const_iterator o = truth.find(e.xid);
            const size_t off = (size_t)idx * s.blockLen;
            if (o != truth.end() && memcmp(o->second.data.data() + off, e.data.data(), len) != 0)
            {
                x.ra.badContent++;
                lg(e.node, "app: BAD CONTENT idx=%u", idx);
            }
            if (s.have[idx])
            {
                if (memcmp(s.data.data() + off, e.data.data(), len) != 0)
                    x.ra.dupDiff++;
                else
                    x.ra.dupSame++;
            }
            else
            {
                memcpy(s.data.data() + off, e.data.data(), len);
                s.have[idx] = 1;
            }
            mc5RxAck(x.rx, e.xid, (uint8_t)idx, now32());
            maybeDone(e.node, e.xid);
            return;
        }
        case EV_RXDONE:
        {
            if (!x.ra.present)
                return;
            std::map<uint16_t, Store>::iterator it = x.ra.st.find(e.xid);
            if (it == x.ra.st.end())
                return;
            Store &s = it->second;
            if (s.count() != s.total)
                return;
            uint8_t d[8];
            digestOf(s.data.data(), s.data.size(), d);
            const bool right = memcmp(d, s.digest, 8) == 0;
            bool r = mc5RxDone(x.rx, e.xid, right, now32());
            lg(e.node, "app: RX_DONE xid=%u digest %s -> %d", (unsigned)e.xid, right ? "right" : "WRONG", (int)r);
            if (!r)
            {
                x.ra.doneRefused++;
                if (++s.doneTries < 10)
                {
                    Ev again = e;
                    after(2000, again);
                }
            }
            return;
        }
        default:
            return;
        }
    }
    void maybeDone(int i, uint16_t xid)
    {
        Store &s = nd[i].ra.st[xid];
        if (s.total && s.count() == s.total && !s.doneSent)
        {
            s.doneSent = true;
            Ev e;
            e.kind = EV_RXDONE;
            e.node = i;
            e.xid = xid;
            after(rng.range(100, 500), e);
        }
    }

    // ---- channel ---------------------------------------------------------------------------------------------------------
    bool busyFor(int i) const   // listen-before-send
    {
        for (size_t k = 0; k < open.size(); k++)
        {
            const TxRec &r = log[open[k]];
            if (r.node != i && hear[r.node][i] && t >= r.start + CAD_MS)
                return true;
        }
        return false;
    }

    // Overlap at receiver r. Half duplex: a node that sends while the frame arrives loses it. Otherwise the frame that was there first (its
    // preamble was locked at least LOCK_MS before the interferer began) survives with probability CAPTURE_PM, the stronger-signal case of
    // LoRa; everything else is lost.
    int curTx = -1;          // trace: the node whose frame is being delivered
    int collWith = -1;       // trace: the node whose frame was in the way
    uint8_t collType = 0;
    bool collSelfTx = false; // trace: the receiver was sending itself
    bool collided(const TxRec &x, int r)
    {
        bool any = false, first = true;
        collSelfTx = false;
        for (size_t k = log.size(); k-- > 0;)
        {
            const TxRec &y = log[k];
            if (y.start + 4000 < x.start)
                break;
            if (&y == &x || y.start >= x.end || y.end <= x.start)
                continue;
            if (y.node == r)
            {
                collWith = r;
                collType = y.w.type;
                collSelfTx = true;
                return true;
            }
            if (hear[y.node][r])
            {
                any = true;
                collWith = y.node;
                collType = y.w.type;
                first = first && y.start >= x.start + LOCK_MS;
            }
        }
        if (!any)
            return false;
        return !first || !rng.permille(CAPTURE_PM);
    }

    void deliver(size_t idx)
    {
        const TxRec r = log[idx];
        curTx = r.node;
        nd[r.node].sending = false;
        nd[r.node].cadAttempt = 0;   // csma_reset() after the send
        evArm(nd[r.node]);
#ifdef MC5_TX_SENT_API
        if (r.w.fromTx)
            mc5TxSent(nd[r.node].tx, true, now32());   // the frame has left the radio: the waits of the sender start now
#endif
        if (jam && jam(r.node, r.w))
        {
            lost++;
            lg(r.node, "frame type %u JAMMED", (unsigned)r.w.type);
            return;
        }
        for (int i = 0; i < n; i++)
        {
            if (i == r.node || !hear[r.node][i] || !nd[i].up)
                continue;
            if (collided(log[idx], i))
            {
                collisions++;
                if (trace)
                    lg(i, "  COLLISION of frame from n%d with %s n%d type %u", r.node, collSelfTx ? "own send of" : "frame of", collWith, (unsigned)collType);
                continue;
            }
            if (rng.permille(lossPm[r.node][i]))
            {
                lost++;
                if (trace)
                    lg(i, "  LOST at random (frame of n%d type %u)", r.node, (unsigned)r.w.type);
                continue;
            }
            delivered++;
            evArm(nd[i]);
            if (r.w.normal)
                continue;
            Mc5Frame f;
            if (mc5Decode(r.w.b, r.w.len, f) != 0)
            {
                decodeFail++;
                continue;
            }
            glueOnFrame(nd[i], f);
        }
    }

    void startTx(int i)
    {
        Node &x = nd[i];
        Wire w;
        if (!x.relayQ.empty())
        {
            w = x.relayQ.front();
            x.relayQ.pop_front();
        }
        else
        {
            w = x.ownQ.front();
            x.ownQ.pop_front();
        }
        TxRec r;
        r.node = i;
        r.start = t;
        r.end = t + airMs(w.len);
        r.w = w;
        log.push_back(r);
        open.push_back(log.size() - 1);
        x.sending = true;
        if (trace)
            lg(i, "AIR type %u %s len %u (%u ms)", (unsigned)w.type, w.relayed ? "relay" : "own", (unsigned)w.len, (unsigned)(r.end - r.start));
        if (w.type < 32)
            (w.relayed ? x.sentRelay : x.sent)[w.type]++;
        x.boSet = false;
    }

    // The holds are drawn at every event (a frame heard or sent), as the firmware draws its slots at that moment.
    void evArm(Node &x)
    {
        x.lastEvent = t;
        x.slotN = rng.below(11);
        x.jitN = rng.below(1001);
        if (mac_mode == 1)
            x.holdT = x.holdF = 4500 + CSMA_SLOT_MS * rng.below(11);   // the relay class
        else
        {
            x.holdT = hold.tBase + CSMA_SLOT_MS * rng.below(hold.tSlots + 1);
            x.holdF = hold.fBase + CSMA_SLOT_MS * rng.below(hold.fSlots + 1);
        }
    }
    uint64_t readyNormal(const Node &x) const
    {
        const uint32_t cls = x.normalBase.front();
        const uint64_t age = cls == 5500 ? 0 : t - x.normalQ.front();
        uint32_t h;
        if (age >= 60000)
            h = CSMA_RAPID_MS;
        else if (age >= 20000)
            h = 500 + x.jitN;
        else if (x.cadAttempt >= 3)
            h = CSMA_RAPID_MS;
        else
        {
            uint32_t base = cls;
            if (x.cadAttempt >= 2)
                base = base * 2 / 3;
            else if (x.cadAttempt >= 1)
                base = base * 5 / 6;
            h = base + CSMA_SLOT_MS * x.slotN;
        }
        return x.lastEvent + h;
    }
    void startNormal(int i)
    {
        Node &x = nd[i];
        Wire w;
        memset(&w, 0, sizeof w);
        w.len = (uint8_t)rng.range(60, 130);   // 0.5 to 0.9 s on the air
        w.type = 0;
        w.normal = true;
        normalWaits.push_back({(uint32_t)(t - x.normalQ.front()), normalXferAt(x.normalQ.front()), x.normalBase.front() == CSMA_NORMAL_BASE_MS});
        x.normalQ.pop_front();
        x.normalBase.pop_front();
        normalSent++;
        TxRec r;
        r.node = i;
        r.start = t;
        r.end = t + airMs(w.len);
        r.w = w;
        log.push_back(r);
        open.push_back(log.size() - 1);
        x.sending = true;
        if (trace)
            lg(i, "AIR normal message len %u (%u ms)", (unsigned)w.len, (unsigned)(r.end - r.start));
    }
    bool xferActive() const
    {
        for (int i = 0; i < n; i++)
            if (nd[i].sa.started && !nd[i].sa.gotFinal)
                return true;
        return false;
    }
    std::vector<std::pair<uint64_t, uint64_t>> xferSpans;   // when a transfer was running (closed in normalGen)
    bool normalXferAt(uint64_t q) const
    {
        for (size_t k = 0; k < xferSpans.size(); k++)
            if (q >= xferSpans[k].first && q <= xferSpans[k].second)
                return true;
        return false;
    }

    void mac(int i)
    {
        Node &x = nd[i];
        if (!x.up || x.sending)
            return;
        if (mac_mode == 0)
        {
            if (x.relayQ.empty() && x.ownQ.empty())
            {
                x.boSet = false;
                return;
            }
            if (!x.boSet)
            {
                x.boSet = true;
                x.boEnd = t + rng.range(30, 250);
                return;
            }
            if (t < x.boEnd)
                return;
            if (busyFor(i))
            {
                x.boEnd = t + rng.range(30, 250);
                return;
            }
            startTx(i);
            return;
        }
        const bool haveMc = !x.relayQ.empty() || !x.ownQ.empty();
        const bool haveN = !x.normalQ.empty();
        if (!haveMc && !haveN)
            return;
        uint64_t rdyM = ~0ull, rdyN = ~0ull;
        if (haveMc)
        {
            const Wire &w = x.relayQ.empty() ? x.ownQ.front() : x.relayQ.front();
            rdyM = x.lastEvent + (w.targeted ? x.holdT : x.holdF);
        }
        if (haveN)
        {   // as mc5AppGate and mc5AppWaitMs: ours never goes before a normal message; that one may take the turn ours would have
            rdyN = readyNormal(x);
            if (normalShares && haveMc)
                rdyN = rdyM;
            rdyM = ~0ull;
        }
        if (t < std::min(rdyM, rdyN))
            return;
        if (busyFor(i))
        {
            if (!haveMc)   // a scan in the turn of ours does not count for the normal messages
                x.cadAttempt++;
            evArm(x);
            return;
        }
        x.cadAttempt = 0;
        if (!haveN)
            startTx(i);
        else
            startNormal(i);
    }

    // Normal messages (priorities 1 to 3) of every node: the traffic that a transfer must leave room for.
    void normalGen()
    {
        const bool act = xferActive();
        if (act && (xferSpans.empty() || xferSpans.back().second + TICK_MS * 2 < t))
            xferSpans.push_back({t, t});
        else if (act)
            xferSpans.back().second = t;
        for (int i = 0; i < n; i++)
        {
            if (!nd[i].up)
                continue;
            if (nextNormal[i] == 0)
                nextNormal[i] = t + rng.range(1, normalMaxMs);
            if (t < nextNormal[i])
                continue;
            nextNormal[i] = t + rng.range(normalMinMs, normalMaxMs);
            nd[i].normalQ.push_back(t);
            nd[i].normalBase.push_back(normalClasses ? CSMA_NORMAL_BASE_MS + (const uint32_t[3]){0, 1500, 2500}[rng.below(3)] : CSMA_NORMAL_BASE_MS);
        }
    }

    // Other traffic that the transfer has to share the channel with: a flooded type 18 (time) frame, relayed by everybody.
    void chatter()
    {
        for (int i = 0; i < n; i++)
        {
            if (!nd[i].up)
                continue;
            if (nextChat[i] == 0)
                nextChat[i] = t + rng.range(1, chatterMaxMs);
            if (t < nextChat[i] || nd[i].ownQ.size() >= 2)
                continue;
            nextChat[i] = t + rng.range(chatterMinMs, chatterMaxMs);
            Mc5Time v;
            memset(&v, 0, sizeof v);
            v.utc = 1766000000u + (uint32_t)(t / 1000);
            v.source = MC5_TIME_RTC;
            v.errSec = 1;
            Mc5XferOut o;
            memset(&o, 0, sizeof o);
            o.type = MC5_T_TIME;
            o.targeted = false;
            const int len = mc5T18Encode(v, o.body, sizeof o.body);
            o.len = (uint8_t)len;
            queueOwn(i, o);
        }
    }

    void tick()
    {
        for (size_t k = 0; k < open.size();)
        {
            if (log[open[k]].end <= t)
            {
                const size_t idx = open[k];
                open.erase(open.begin() + (long)k);
                deliver(idx);
            }
            else
                k++;
        }
        while (!evq.empty() && evq.begin()->first <= t)
        {
            Ev e = evq.begin()->second;
            evq.erase(evq.begin());
            if (e.kind == EV_FN)
                e.fn(*this);
            else
                appEvent(e);
        }
        if (hook)
            hook(*this);
        if (chatterMaxMs)
            chatter();
        if (normalMaxMs)
            normalGen();
        for (int i = 0; i < n; i++)
            gluePump(i);
        for (int i = 0; i < n; i++)
            mac(i);
        t += TICK_MS;
    }

    // Open transfer at a receiving node: the node holds one that the app has not seen ending.
    bool rxOpen(int i) const
    {
        const Node &x = nd[i];
        return x.rx.phase != 0 && !(x.ra.finalSeen && x.ra.finalXid == x.rx.offer.xid);
    }
    bool allEnded() const   // nothing open on any node: both sides of every transfer have ended and told their app
    {
        for (int i = 0; i < n; i++)
        {
            const Node &x = nd[i];
            if (x.up && ((x.sa.started && !x.sa.gotFinal) || x.tx.phase != 0 || rxOpen(i) || x.tx.reportDue || x.rx.reportDue))
                return false;
        }
        return evq.empty();
    }
    bool run(uint64_t maxMs, const std::function<bool(const Sim &)> &stop)
    {
        while (t < maxMs)
        {
            tick();
            if (stop(*this))
                return true;
        }
        return false;
    }

    // ---- measurements ----------------------------------------------------------------------------------------------------
    double shareAt(int m, uint64_t t0, uint64_t t1) const   // sum of airtime heard at (or sent by) node m, over t0..t1
    {
        double sum = 0;
        for (size_t k = 0; k < log.size(); k++)
        {
            const TxRec &r = log[k];
            if (r.node != m && !hear[r.node][m])
                continue;
            const uint64_t a = std::max(r.start, t0), b = std::min(r.end, t1);
            if (b > a)
                sum += (double)(b - a);
        }
        return t1 > t0 ? sum / (double)(t1 - t0) : 0;
    }
    double shareMax(uint64_t t0, uint64_t t1) const
    {
        double m = 0;
        for (int i = 0; i < n; i++)
            m = std::max(m, shareAt(i, t0, t1));
        return m;
    }
    unsigned framesBetween(uint64_t t0, uint64_t t1) const
    {
        unsigned c = 0;
        for (size_t k = 0; k < log.size(); k++)
            if (log[k].start >= t0 && log[k].start <= t1)
                c++;
        return c;
    }
};

// ---- result of one transfer ------------------------------------------------------------------------------------------------
struct Out
{
    bool ok = false;          // sender told "done", receiver app holds the whole object, byte for byte
    bool senderFinal = false, ended = false;
    int violations = 0;       // see viol
    std::string viol;
    double durS = 0, endS = 0, share = 0, fpb = 0;
    uint8_t sState = 0, sReason = 0, rState = 0, rReason = 0;
    bool rxFinal = false;
    unsigned frames = 0, blocks = 0;
};

inline Out collect(const Sim &s, int src, int dst)
{
    Out o;
    const Node &a = s.nd[src];
    const Node &b = s.nd[dst];
    const uint16_t xid = a.sa.xid;
    o.senderFinal = a.sa.gotFinal;
    o.sState = a.sa.finalState;
    o.sReason = a.sa.finalReason;
    o.rxFinal = b.ra.finalSeen && b.ra.finalXid == xid;
    o.rState = o.rxFinal ? b.ra.finalState : 0;
    o.rReason = o.rxFinal ? b.ra.finalReason : 0;
    o.ended = s.allEnded();
    const uint64_t t1 = a.sa.gotFinal ? a.sa.tFinal : s.t;
    o.durS = (double)(t1 - a.sa.tStart) / 1000.0;
    o.endS = (double)(std::max(a.sa.gotFinal ? a.sa.tFinal : s.t, o.rxFinal ? b.ra.tFinal : 0) - a.sa.tStart) / 1000.0;
    o.share = s.shareMax(a.sa.tStart, std::max<uint64_t>(t1, a.sa.tStart + 1));
    o.blocks = (a.sa.size + a.sa.blockLen - 1) / (a.sa.blockLen ? a.sa.blockLen : 1);
    o.frames = s.framesBetween(a.sa.tStart, t1);
    o.fpb = o.blocks ? (double)o.frames / (double)o.blocks : 0;

    // content: the receiving app's store against the object of the sending app
    std::map<uint16_t, Object>::const_iterator tr = s.truth.find(xid);
    std::map<uint16_t, Store>::const_iterator st = b.ra.st.find(xid);
    bool full = false, same = false;
    if (st != b.ra.st.end() && tr != s.truth.end())
    {
        full = st->second.count() == st->second.total && st->second.total > 0;
        same = full && st->second.data == tr->second.data;
    }
    o.ok = a.sa.gotFinal && a.sa.finalState == MC5_X_DONE && same && o.rxFinal && b.ra.finalState == MC5_X_DONE;
    for (int i = 0; i < s.n; i++)
    {
        if (s.nd[i].ra.badContent)
        {
            o.violations++;
            o.viol += " bad-content@" + std::to_string(i);
        }
        if (s.nd[i].ra.dupDiff)
        {
            o.violations++;
            o.viol += " dup-differs@" + std::to_string(i);
        }
    }
    if (s.sendFail || s.decodeFail)
    {
        o.violations++;
        o.viol += " CODEC-REJECTED-A-FRAME(" + std::to_string(s.sendFail) + "/" + std::to_string(s.decodeFail) + ")";
    }
    if (a.sa.gotFinal && a.sa.finalState == MC5_X_DONE && !same)
    {
        o.violations++;
        o.viol += " SENDER-DONE-BUT-NOT-STORED";
    }
    if (o.rxFinal && b.ra.finalState == MC5_X_DONE && !same)
    {
        o.violations++;
        o.viol += " RECEIVER-DONE-BUT-NOT-STORED";
    }
    return o;
}

// Runs one transfer to its end on both sides (or to maxMs).
inline Out runTransfer(Sim &s, int src, int dst, uint64_t maxMs)
{
    s.run(maxMs, [&](const Sim &m) { return m.t > 1000 && m.allEnded() && m.nd[src].sa.started == m.nd[src].sa.gotFinal; });
    return collect(s, src, dst);
}

inline void dumpLog(const Sim &s, size_t last)
{
    size_t from = s.lines.size() > last ? s.lines.size() - last : 0;
    for (size_t i = from; i < s.lines.size(); i++)
        printf("    | %s\n", s.lines[i].c_str());
}
} // namespace sim
