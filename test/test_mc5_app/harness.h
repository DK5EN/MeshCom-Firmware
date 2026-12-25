// MC5-APP-01: test harness of src/mc5_app.cpp. Several nodes of the real module in one process (the module keeps its state in one
// struct, mc5AppTestSelect() moves it), a fake radio channel in between, fake apps that speak real 0x4D frames. Test code: heap, STL and
// asserts that only count are fine here; the module under test has none of them.
#pragma once

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <deque>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "mc5_app.h"
#include "mc5_body.h"
#include "mc5_link.h"
#include "../test_mc5_xfer_sim/sim.h"   // sim::airMs, sim::Rng, sim::digestOf

// Host-test hooks of src/mc5_app.cpp (UNIT_TEST only).
size_t mc5AppTestSize();
void mc5AppTestSelect(void *mem);
int mc5AppTestCheck();

namespace h
{
typedef std::vector<uint8_t> Bytes;

inline void put16(Bytes &b, unsigned v) { b.push_back((uint8_t)v); b.push_back((uint8_t)(v >> 8)); }
inline void put32(Bytes &b, uint32_t v) { put16(b, v & 0xFFFF); put16(b, v >> 16); }
inline void putStr(Bytes &b, const std::string &s) { b.push_back((uint8_t)s.size()); b.insert(b.end(), s.begin(), s.end()); }

// ---- frames of the app (app -> node: [length][0x4D][op]...) --------------------------------------------------------------------
inline Bytes appFrame(uint8_t op, const Bytes &fields)
{
    Bytes f;
    f.push_back((uint8_t)(3 + fields.size()));
    f.push_back(MC5_LINK_TYPE);
    f.push_back(op);
    f.insert(f.end(), fields.begin(), fields.end());
    return f;
}
inline Bytes fQuery() { return appFrame(MC5_OP_QUERY, Bytes()); }
inline Bytes fText(uint16_t ref, uint8_t prio, const std::string &dest, bool more, const std::string &text, uint8_t piece = 0)
{
    Bytes b;
    put16(b, ref);
    b.push_back(prio);
    putStr(b, dest);
    b.push_back((uint8_t)(piece << 1 | (more ? 1 : 0)));
    b.insert(b.end(), text.begin(), text.end());
    return appFrame(MC5_OP_SEND_TEXT, b);
}
inline Bytes fTxStart(uint16_t xid, uint8_t kind, uint8_t format, uint32_t size, const uint8_t digest[8], const std::string &dest,
                      const std::string &name)
{
    Bytes b;
    put16(b, xid);
    b.push_back(kind);
    b.push_back(format);
    put32(b, size);
    b.insert(b.end(), digest, digest + 8);
    putStr(b, dest);
    putStr(b, name);
    return appFrame(MC5_OP_TX_START, b);
}
inline Bytes fTxData(uint16_t xid, uint8_t idx, const Bytes &data)
{
    Bytes b;
    put16(b, xid);
    b.push_back(idx);
    b.insert(b.end(), data.begin(), data.end());
    return appFrame(MC5_OP_TX_DATA, b);
}
inline Bytes fOp3(uint8_t op, uint16_t xid, uint8_t x)
{
    Bytes b;
    put16(b, xid);
    b.push_back(x);
    return appFrame(op, b);
}
inline Bytes fCancel(uint16_t xid, uint8_t dir) { return fOp3(MC5_OP_CANCEL, xid, dir); }
inline Bytes fRxAck(uint16_t xid, uint8_t idx) { return fOp3(MC5_OP_RX_ACK, xid, idx); }
inline Bytes fRxDone(uint16_t xid, uint8_t result) { return fOp3(MC5_OP_RX_DONE, xid, result); }
inline Bytes fRxHave(uint16_t xid, const uint8_t map[32])
{
    Bytes b;
    put16(b, xid);
    b.insert(b.end(), map, map + 32);
    return appFrame(MC5_OP_RX_HAVE, b);
}
inline Bytes fBody(uint8_t op, uint16_t ref, const Bytes &body)
{
    Bytes b;
    put16(b, ref);
    b.insert(b.end(), body.begin(), body.end());
    return appFrame(op, b);
}
inline Bytes fProof(uint16_t ref, const Bytes &body) { return fBody(MC5_OP_PROOF_TX, ref, body); }
inline Bytes fKey(uint16_t ref, const Bytes &body) { return fBody(MC5_OP_KEY_TX, ref, body); }

// ---- frames of the node (node -> app: [0x4D][length][op]...) ----------------------------------------------------------------------
struct NF
{
    Bytes f;
    uint8_t op() const { return f.size() > 2 ? f[2] : 0; }
    unsigned u16(size_t o) const { return o + 1 < f.size() ? (unsigned)(f[o] | f[o + 1] << 8) : 0; }
    uint32_t u32(size_t o) const { return u16(o) | (uint32_t)u16(o + 2) << 16; }
    uint8_t u8(size_t o) const { return o < f.size() ? f[o] : 0; }
};
// STATE
inline uint8_t stListen(const NF &s) { return s.u8(4); }
inline uint32_t stFeatures(const NF &s) { return s.u32(5); }
inline unsigned stTx(const NF &s) { return s.u16(24); }
inline unsigned stRx(const NF &s) { return s.u16(26); }
// ERROR
inline uint8_t erOp(const NF &e) { return e.u8(3); }
inline unsigned erRef(const NF &e) { return e.u16(4); }
inline uint8_t erReason(const NF &e) { return e.u8(6); }
// TX_STATE, RX_STATE
inline unsigned xsXid(const NF &e) { return e.u16(3); }
inline uint8_t xsState(const NF &e) { return e.u8(5); }
inline uint8_t xsReason(const NF &e) { return e.u8(6); }
inline uint8_t xsDone(const NF &e) { return e.u8(7); }
inline uint8_t xsTotal(const NF &e) { return e.u8(8); }

// ---- one node ---------------------------------------------------------------------------------------------------------------------
struct Text { uint8_t prio; std::string dest, text; };

struct Ctx
{
    Bytes mem;
    int idx = 0;
    Mc5Station me;
    bool l5 = true;
    bool relay = true;               // --mesh on
    std::set<std::string> blocked;   // base callsigns, all SSIDs
    bool phoneOk = true;
    size_t phoneMax = 244;
    uint32_t idCtr = 0;
    std::vector<NF> inbox;           // frames the node gave to the app
    std::vector<uint32_t> inboxT;    // the time of each one
    unsigned violations = 0;         // frames that broke a rule
    bool session = false;            // the test fed a QUERY in this session
    std::vector<Text> texts;
    int sendRc = 0;
    uint32_t textId = 1000;
    uint8_t textParts = 1;
    unsigned airOut = 0;             // frames this node put on the air
    std::vector<std::string> printed;
    // MC5-TIME-01: the live source and what timeIn() was given
    bool live = false;
    uint64_t utcMs = 1800000000000ull;   // 2027-01-15
    uint8_t timeSrc = MC5_TIME_NTP;
    unsigned liveCalls = 0;
    std::vector<Mc5TimeFields> timeGot;
    std::vector<std::string> timeFrom;
};

inline Ctx *cur = nullptr;
inline uint32_t clockNow = 0;   // time of the last call into the module, for the trace

inline bool ioListen5() { return cur->l5; }
inline void ioOwn(Mc5Station &m) { m = cur->me; }
inline uint32_t ioNewId()
{
    const uint32_t c = cur->idCtr++;   // bits 10 and 11 stay 0
    return ((uint32_t)(cur->idx + 1) << 24) | ((c >> 10) << 12) | (c & 0x3FF);
}
inline bool ioRelayOn() { return cur->relay; }
inline bool ioBlocked(const char *call)
{
    std::string c(call);
    c = c.substr(0, c.find('-'));
    return cur->blocked.count(c) != 0;
}
inline bool ioPhoneOut(const uint8_t *f, size_t n)
{
    if (!cur->phoneOk)
        return false;
    // Rules for everything the node gives to the app.
    if (n < 3 || n > MC5_LINK_MAX || f[0] != MC5_LINK_TYPE || f[1] != n || f[2] < 0x81 || n > cur->phoneMax)
        cur->violations++;
    if (!cur->session)
        cur->violations += 1000;   // a frame to an app that has not sent QUERY
    NF nf;
    nf.f.assign(f, f + n);
    cur->inbox.push_back(nf);
    cur->inboxT.push_back(clockNow);
    return true;
}
inline size_t ioPhoneMax()
{
    return cur->phoneMax;
}
inline int ioSendText(uint8_t prio, const char *dest, const char *text, size_t len, uint32_t &id, uint8_t &parts)
{
    if (cur->sendRc != 0)
        return cur->sendRc;
    Text t;
    t.prio = prio;
    t.dest = dest;
    t.text.assign(text, len);
    cur->texts.push_back(t);
    id = cur->textId++;
    parts = cur->textParts;
    return 0;
}

inline bool ioLiveTime(uint64_t &utc, uint8_t &src)
{
    cur->liveCalls++;
    utc = cur->utcMs;
    src = cur->timeSrc;
    return cur->live;
}
inline void ioTimeIn(const Mc5TimeFields &t, const char *call)
{
    cur->timeGot.push_back(t);
    cur->timeFrom.push_back(call);
}

inline Mc5AppIo makeIo()
{
    Mc5AppIo io;
    memset(&io, 0, sizeof io);
    io.listen5 = ioListen5;
    io.own = ioOwn;
    io.newId = ioNewId;
    io.blocked = ioBlocked;
    io.air = sim::airMs;
    io.phoneOut = ioPhoneOut;
    io.phoneMax = ioPhoneMax;
    io.sendText = ioSendText;
    io.relayOn = ioRelayOn;
    io.liveTime = ioLiveTime;
    io.timeIn = ioTimeIn;
    return io;
}

inline void select(Ctx &c)
{
    cur = &c;
    mc5AppTestSelect(c.mem.data());
}

inline Mc5Station station(const char *s)
{
    Mc5Station m;
    memset(&m, 0, sizeof m);
    mc5CallParse(s, m.call, m.ssid);
    return m;
}

inline std::string callOf(const Mc5Station &m)
{
    char b[16];
    mc5CallFormat(m.call, m.ssid, b, sizeof b);
    return b;
}

// The calls of the module, always with the right instance selected.
inline void init(Ctx &c, int idx, const char *call)
{
    c.mem.assign(mc5AppTestSize() + 16, 0);
    c.idx = idx;
    c.me = station(call);
    select(c);
    mc5AppInit(makeIo());
}
inline void phoneIn(Ctx &c, const Bytes &f, uint32_t now)
{
    select(c);
    clockNow = now;
    if (f.size() >= 3 && f[1] == MC5_LINK_TYPE && f[2] == MC5_OP_QUERY && f[0] >= 3 && f[0] <= f.size())
        c.session = true;
    mc5AppPhoneIn(f.data(), f.size(), now);
}
inline void step(Ctx &c, uint32_t now) { select(c); clockNow = now; mc5AppStep(now); }
inline void timeSwitch(Ctx &c, bool on, uint32_t now, uint32_t rnd) { select(c); mc5AppTimeSwitch(on, now, rnd); }
inline bool timeOn(Ctx &c) { select(c); return mc5AppTimeOn(); }
inline void gone(Ctx &c) { select(c); c.session = false; mc5AppPhoneGone(); }
inline void listenChanged(Ctx &c) { select(c); mc5AppListenChanged(); }
inline void radioIn(Ctx &c, const Bytes &f) { select(c); mc5AppRadioIn(f.data(), f.size()); }
inline bool pending(Ctx &c) { select(c); return mc5AppTxPending(); }
inline Bytes take(Ctx &c)
{
    select(c);
    uint8_t b[MC5_FRAME_MAX];
    const size_t n = mc5AppTxTake(b, sizeof b);
    return Bytes(b, b + n);
}
inline void ended(Ctx &c, bool sent, uint32_t now) { select(c); mc5AppTxEnded(sent, now); }
inline Mc5AppStats stats(Ctx &c) { select(c); return mc5AppStats(); }
inline int check(Ctx &c) { select(c); return mc5AppTestCheck(); }

inline void printLine(const char *t) { cur->printed.push_back(t); }
inline std::vector<std::string> print(Ctx &c)
{
    select(c);
    c.printed.clear();
    mc5AppPrint(printLine);
    return c.printed;
}

// ---- helpers over the frames of a node ----------------------------------------------------------------------------------------------
inline std::vector<NF> framesOf(const Ctx &c, uint8_t op, size_t from = 0)
{
    std::vector<NF> r;
    for (size_t i = from; i < c.inbox.size(); i++)
        if (c.inbox[i].op() == op)
            r.push_back(c.inbox[i]);
    return r;
}
inline bool anyFrom(const Ctx &c, size_t from) { return c.inbox.size() > from; }

// ---- the radio channel and the apps -------------------------------------------------------------------------------------------------------
struct Net;

struct AppRx
{
    std::string from, name;
    uint8_t kind = 0, format = 0, blockLen = 0, digest[8];
    uint32_t size = 0;
    Bytes data;
    std::vector<uint8_t> have;
    bool doneSent = false;
    unsigned offers = 0, stored = 0;
    bool finalSeen = false;
    uint8_t finalState = 0, finalReason = 0;
    AppRx() { memset(digest, 0, sizeof digest); }
    unsigned total() const { return blockLen ? (size + blockLen - 1) / blockLen : 0; }
};
struct AppTx
{
    bool finalSeen = false;
    uint8_t finalState = 0, finalReason = 0, done = 0, total = 0;
    unsigned needs = 0, reports = 0;
};

struct App
{
    Ctx *c = nullptr;
    Net *net = nullptr;
    size_t cursor = 0;
    bool present = true, autoHave = true, autoAck = true;
    std::map<uint16_t, Bytes> objects;   // what this app can send
    std::map<uint16_t, AppTx> tx;
    std::map<uint16_t, AppRx> rx;
    struct Due { uint32_t t; Bytes f; };
    std::deque<Due> out;
    unsigned delayMin = 50, delayMax = 300;
    unsigned wrongBlock = 0;   // blocks that did not fit what was offered

    void send(const Bytes &f, uint32_t at);
    void onFrame(const NF &f, uint32_t now, sim::Rng &rng);
    void step(uint32_t now, sim::Rng &rng);
    void start(uint16_t xid, uint8_t kind, uint8_t fmt, const Bytes &data, const std::string &dest, const std::string &name);
};

struct Net
{
    std::vector<Ctx *> n;
    std::vector<App *> apps;      // index = node, may be nullptr
    std::vector<std::vector<bool> > hear;   // hear[a][b]: b hears a
    uint32_t now = 0, busyUntil = 0;
    unsigned lossPermille = 0;
    sim::Rng rng;
    // The wait before every send, as the radio code has it (src/mc5_seq.h; the numbers are the ones of the simulation, sim::HoldCfg): after
    // every frame heard and every own send a node is quiet for a hold of the class of the frame it wants to send, drawn at that event.
    // Own draws here, not the code under test: the class comes from mc5AppTxTargeted().
    bool holds = true;
    sim::HoldCfg holdCfg;
    sim::Rng holdRng;
    struct Hold { uint32_t last = 0, t = 0, f = 0; bool airing = false; };
    std::vector<Hold> hd;
    void evArm(size_t i)
    {
        hd[i].last = now;
        hd[i].t = holdCfg.tBase + sim::CSMA_SLOT_MS * holdRng.below(holdCfg.tSlots + 1);
        hd[i].f = holdCfg.fBase + sim::CSMA_SLOT_MS * holdRng.below(holdCfg.fSlots + 1);
    }
    struct Pend { uint32_t due; int dst; Bytes b; };
    std::vector<Pend> pend;
    struct Air { int src; uint32_t t; Bytes b; };
    std::vector<Air> air;
    unsigned rr = 0;

    Net() { rng.seed(7); }
    void link(int a, int b) { hear[a][b] = hear[b][a] = true; }
    void resize()
    {
        hear.assign(n.size(), std::vector<bool>(n.size(), false));
        apps.assign(n.size(), nullptr);
        hd.assign(n.size(), Hold());
        holdRng.seed(99);
        for (size_t i = 0; i < n.size(); i++)
            evArm(i);
    }
    void tick(uint32_t ms = 10)
    {
        now += ms;
        for (size_t i = 0; i < pend.size();)
        {
            if ((int32_t)(now - pend[i].due) >= 0)
            {
                radioIn(*n[pend[i].dst], pend[i].b);
                evArm((size_t)pend[i].dst);   // a frame heard
                pend.erase(pend.begin() + i);
            }
            else
                i++;
        }
        for (size_t i = 0; i < n.size(); i++)   // the send is over: the radio says so now, not when the frame was taken
            if (hd[i].airing && (int32_t)(now - busyUntil) >= 0)
            {
                hd[i].airing = false;
                ended(*n[i], true, now);
                evArm(i);
            }
        for (size_t i = 0; i < n.size(); i++)
            if (apps[i])
                apps[i]->step(now, rng);
        for (size_t i = 0; i < n.size(); i++)
            step(*n[i], now);
        if ((int32_t)(now - busyUntil) < 0)
            return;
        for (size_t k = 0; k < n.size(); k++)
        {
            const size_t i = (rr + k) % n.size();
            if (!pending(*n[i]))
                continue;
            select(*n[i]);
            if (holds && (int32_t)(now - (hd[i].last + (mc5AppTxTargeted() ? hd[i].t : hd[i].f))) < 0)
                continue;
            Bytes f = take(*n[i]);
            if (f.empty())
                continue;
            hd[i].airing = true;
            n[i]->airOut++;
            busyUntil = now + sim::airMs(f.size());
            Air a;
            a.src = (int)i;
            a.t = now;
            a.b = f;
            air.push_back(a);
            for (size_t j = 0; j < n.size(); j++)
                if (hear[i][j] && !rng.permille(lossPermille))
                {
                    Pend p;
                    p.due = busyUntil;
                    p.dst = (int)j;
                    p.b = f;
                    pend.push_back(p);
                }
            rr = (unsigned)i + 1;
            break;
        }
    }
    template <class P> bool run(uint32_t maxMs, P pred)
    {
        for (uint32_t t = 0; t < maxMs; t += 10)
        {
            if (pred())
                return true;
            tick(10);
        }
        return pred();
    }
    void runFor(uint32_t ms)
    {
        for (uint32_t t = 0; t < ms; t += 10)
            tick(10);
    }
    void phone(int i, const Bytes &f) { phoneIn(*n[i], f, now); }
    // One line per frame on the air, for a failing test (set MC5_TRACE=1 to see it).
    void dump(size_t from = 0) const
    {
        for (size_t i = from; i < air.size(); i++)
        {
            Mc5Frame f;
            if (mc5Decode(air[i].b.data(), air[i].b.size(), f) != 0)
            {
                printf("%7u n%d undecodable\n", air[i].t, air[i].src);
                continue;
            }
            printf("%7u n%d type %u %s hop %u relays %u len %u", air[i].t, air[i].src, f.type, f.targeted ? "T" : "F", f.hop, f.relayCount, (unsigned)air[i].b.size());
            if (f.type == MC5_T_STATUS)
            {
                Mc5Status s;
                if (mc5T21Decode(f.text, f.textLen, s) == 0)
                    printf("  status %u reason %u map %u xid %u", s.state, s.reason, s.mapLen, s.xid);
            }
            else if (f.type == MC5_T_BLOCK)
            {
                Mc5Block b;
                if (mc5T20Decode(f.text, f.textLen, b) == 0)
                    printf("  block %u%s", b.index, b.poll ? " poll" : "");
            }
            printf("\n");
        }
    }
};

// The link keeps the order of the frames: a later frame is never due before an earlier one.
inline void App::send(const Bytes &f, uint32_t at)
{
    Due d;
    d.t = (!out.empty() && (int32_t)(at - out.back().t) < 0) ? out.back().t : at;
    d.f = f;
    out.push_back(d);
}

inline void App::start(uint16_t xid, uint8_t kind, uint8_t fmt, const Bytes &data, const std::string &dest, const std::string &name)
{
    uint8_t dg[8];
    sim::digestOf(data.data(), data.size(), dg);
    objects[xid] = data;
    phoneIn(*c, fTxStart(xid, kind, fmt, (uint32_t)data.size(), dg, dest, name), net->now);
}

inline void App::onFrame(const NF &f, uint32_t now, sim::Rng &rng)
{
    const uint32_t at = now + rng.range(delayMin, delayMax);
    switch (f.op())
    {
    case MC5_OP_TX_NEED:
    {
        const uint16_t xid = (uint16_t)f.u16(3);
        tx[xid].needs++;
        for (unsigned k = 0; k < f.u8(6); k++)
        {
            const unsigned idx = f.u8(5) + k;
            std::map<uint16_t, Bytes>::iterator o = objects.find(xid);
            if (o == objects.end())
            {
                send(fCancel(xid, 0), at);
                break;
            }
            const size_t from = (size_t)idx * MC5_BLOCK_MAX;
            if (from >= o->second.size())
                continue;
            const size_t n = std::min<size_t>(MC5_BLOCK_MAX, o->second.size() - from);
            send(fTxData(xid, (uint8_t)idx, Bytes(o->second.begin() + from, o->second.begin() + from + n)), at + k);
        }
        break;
    }
    case MC5_OP_TX_STATE:
    {
        AppTx &t = tx[(uint16_t)xsXid(f)];
        t.reports++;
        t.done = xsDone(f);
        t.total = xsTotal(f);
        if (xsState(f) >= MC5_X_DONE)
        {
            t.finalSeen = true;
            t.finalState = xsState(f);
            t.finalReason = xsReason(f);
        }
        break;
    }
    case MC5_OP_RX_OFFER:
    {
        const uint16_t xid = (uint16_t)f.u16(3);
        AppRx &r = rx[xid];
        size_t o = 5;
        const unsigned fl = f.u8(o++);
        r.from.assign((const char *)&f.f[o], fl);
        o += fl;
        r.kind = f.u8(o++);
        r.format = f.u8(o++);
        r.size = f.u32(o);
        o += 4;
        r.blockLen = f.u8(o++);
        memcpy(r.digest, &f.f[o], 8);
        o += 8;
        const unsigned nl = f.u8(o++);
        r.name.assign((const char *)&f.f[o], nl);
        r.offers++;
        if (r.data.size() != r.size)
        {
            r.data.assign(r.size, 0);
            r.have.assign(r.total(), 0);
        }
        if (autoHave)
        {
            uint8_t map[32];
            memset(map, 0, sizeof map);
            for (unsigned i = 0; i < r.have.size(); i++)
                if (r.have[i])
                    map[i >> 3] |= (uint8_t)(0x80 >> (i & 7));
            send(fRxHave(xid, map), at);
        }
        break;
    }
    case MC5_OP_RX_DATA:
    {
        const uint16_t xid = (uint16_t)f.u16(3);
        std::map<uint16_t, AppRx>::iterator it = rx.find(xid);
        if (it == rx.end())
            break;
        AppRx &r = it->second;
        const unsigned idx = f.u8(5);
        const size_t n = f.f.size() - 6;
        const size_t want = idx + 1 < r.total() ? r.blockLen : r.size - (size_t)(r.total() - 1) * r.blockLen;
        if (idx >= r.total() || n != want)
        {
            wrongBlock++;
            break;
        }
        memcpy(&r.data[(size_t)idx * r.blockLen], &f.f[6], n);
        if (!r.have[idx])
            r.stored++;
        r.have[idx] = 1;
        if (autoAck)
            send(fRxAck(xid, (uint8_t)idx), at);
        bool all = true;
        for (size_t i = 0; i < r.have.size(); i++)
            all = all && r.have[i];
        if (all && !r.doneSent)
        {
            r.doneSent = true;
            uint8_t dg[8];
            sim::digestOf(r.data.data(), r.data.size(), dg);
            send(fRxDone(xid, memcmp(dg, r.digest, 8) == 0 ? 0 : 1), at + 20);
        }
        break;
    }
    case MC5_OP_RX_STATE:
    {
        AppRx &r = rx[(uint16_t)xsXid(f)];
        if (xsState(f) >= MC5_X_DONE)
        {
            r.finalSeen = true;
            r.finalState = xsState(f);
            r.finalReason = xsReason(f);
        }
        break;
    }
    default:
        break;
    }
}

inline void App::step(uint32_t now, sim::Rng &rng)
{
    if (!present)
    {
        cursor = c->inbox.size();
        out.clear();
        return;
    }
    while (cursor < c->inbox.size())
        onFrame(c->inbox[cursor++], now, rng);
    while (!out.empty() && (int32_t)(now - out.front().t) >= 0)
    {
        const Bytes f = out.front().f;
        out.pop_front();
        phoneIn(*c, f, now);
    }
}

// A test world: n nodes, a call each, the nodes (index) that have a fake app.
struct World
{
    std::vector<Ctx> ctx;
    std::vector<App> app;
    Net net;
    World(const std::vector<const char *> &calls, const std::vector<bool> &withApp)
    {
        ctx.resize(calls.size());
        app.resize(calls.size());
        for (size_t i = 0; i < calls.size(); i++)
        {
            net.n.push_back(&ctx[i]);
        }
        net.resize();
        for (size_t i = 0; i < calls.size(); i++)
        {
            init(ctx[i], (int)i, calls[i]);
            if (withApp[i])
            {
                app[i].c = &ctx[i];
                app[i].net = &net;
                net.apps[i] = &app[i];
            }
            else
                ctx[i].phoneMax = 0;
        }
    }
    ~World()
    {
        mc5AppTestSelect(nullptr);
        cur = nullptr;
    }
    // every app sends QUERY and the node answers
    void query()
    {
        for (size_t i = 0; i < ctx.size(); i++)
            if (net.apps[i])
                net.phone((int)i, fQuery());
        net.runFor(50);
    }
};
}   // namespace h
