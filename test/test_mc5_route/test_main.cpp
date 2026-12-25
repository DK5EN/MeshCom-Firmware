// Host test for src/mc5_route.cpp (MC5-ROUTE-01): decision tables per call, then the host simulation (sim.h) with the real codec and both
// real converters: chains of 0 to 7 relays, the cases of the table "Host simulation" in docs/campaign-mc5-routing-20261218.md, relays with a
// queue, dropped relays, a full carry table, an online gateway, restarts, forged ACKs, damaged frames. Hostile input: ASan/UBSan.
//
//   pio test -e native_mc5_route
//
// -DOLD_LOGIC builds the tests of the review items 1 to 5 against the module before the review (see sim.h): they must fail there.

#include <unity.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sim.h"

void setUp(void) {}
void tearDown(void) {}

#define T0 0xFFFFF000u   // the clock wraps after 4 s: pause (60 min) and life (48 h) cross it

struct Rng
{
    uint64_t s;
    uint32_t next()
    {
        s ^= s >> 12;
        s ^= s << 25;
        s ^= s >> 27;
        return (uint32_t)((s * 0x2545F4914F6CDD1DULL) >> 32);
    }
    uint32_t below(uint32_t n) { return next() % n; }
};

// ---- fixtures for the decision tables ---------------------------------------------------------------------------------------

static Mc5Station stn(const char *call, uint8_t ssid)
{
    Mc5Station s;
    memset(&s, 0, sizeof s);
    strcpy(s.call, call);
    s.ssid = ssid;
    return s;
}
static const Mc5Station OWN = stn("SIMO", 1), PA = stn("SIMA", 1), PB = stn("SIMB", 1), PZ = stn("SIMZ", 1);
static uint16_t H(const Mc5Station &s) { return mc5CallHash(s.call, s.ssid, 0); }
typedef std::vector<uint16_t> Hs;

struct Fr { Mc5Frame f; uint8_t buf[MC5_TEXT_MAX]; Fr() { memset(&f, 0, sizeof f); memset(buf, 0, sizeof buf); } Fr(const Fr &) = delete; };

static Mc5Path path(const Hs &h)
{
    Mc5Path p;
    memset(&p, 0, sizeof p);
    p.count = (uint8_t)h.size();
    for (size_t i = 0; i < h.size(); i++)
        p.hash[i] = h[i];
    return p;
}

// type 0 (to a station), 4, 16 or 17 from `from` to `to`; `back` is the body path of types 16 and 17; `ack` is the ACK number
static void fill(Fr &x, uint8_t type, const Mc5Station &from, const Mc5Station &to, uint32_t id, const Hs &rel, uint8_t hop, bool tg, const Hs &back = Hs(),
                 unsigned ack = 0)
{
    Mc5Frame &f = x.f;
    memset(&f, 0, sizeof f);
    f.type = type;
    strcpy(f.call, from.call);
    f.ssid = from.ssid;
    f.id = id;
    f.hop = hop;
    f.targeted = tg;
    f.relayCount = (uint8_t)rel.size();
    for (size_t i = 0; i < rel.size() && i < MC5_RELAYS_MAX; i++)
        f.relay[i] = rel[i];
    static const uint8_t HEY[3] = {'h', 'e', 'y'};
    if (type == MC5_T_PATH_ACK)
    {
        Mc5PathAck v = {to, false, (uint16_t)ack, path(back)};
        const int n = mc5T16Encode(v, x.buf, sizeof x.buf);
        TEST_ASSERT_TRUE(n > 0);
        f.text = x.buf, f.textLen = (uint8_t)n;
    }
    else if (type == MC5_T_TEXT_PATH)
    {
        Mc5TextPath v = {to, true, 0, path(back), HEY, 3};
        const int n = mc5T17Encode(v, x.buf, sizeof x.buf);
        TEST_ASSERT_TRUE(n > 0);
        f.text = x.buf, f.textLen = (uint8_t)n;
    }
    else
    {
        f.destKind = MC5_TO_CALL;
        strcpy(f.destName, to.call);
        f.destSsid = to.ssid;
        if (type == MC5_TEXT_ACK)
            f.ackNo = (uint16_t)ack;
        else
            f.text = HEY, f.textLen = 3, f.ackRequest = true;
    }
}

static Mc5RoutePeer *peerOf(Mc5RouteState &s, const Mc5Station &p)
{
    for (auto &q : s.peer)
        if (q.flags && !strcmp(q.peer.call, p.call) && q.peer.ssid == p.ssid)
            return &q;
    return nullptr;
}
static bool view(const Mc5RouteState &s, const Mc5Station &p, uint32_t now, Mc5RouteView &v)
{
    for (uint8_t n = 0; mc5RouteList(s, n, now, v); n++)
        if (!strcmp(v.peer.call, p.call) && v.peer.ssid == p.ssid)
            return true;
    return false;
}
static int peers(const Mc5RouteState &s)
{
    Mc5RouteView v;
    int n = 0;
    while (mc5RouteList(s, (uint8_t)n, 0, v))
        n++;
    return n;
}
static int carries(const Mc5RouteState &s)
{
    int n = 0;
    for (auto &c : s.carry)
        n += c.used;
    return n;
}
#ifndef OLD_LOGIC
static int waits(const Mc5RouteState &s)
{
    int n = 0;
    for (auto &w : s.wait)
        n += w.used;
    return n;
}
#endif

struct St
{
    Mc5RouteState s;
    uint32_t now = T0;
    St() { memset(&s, 0, sizeof s); }
    Mc5RouteVerdict rx(Fr &x, bool relayOn = true, bool known = false) { return routeRx(s, x.f, OWN, known, relayOn, now); }
    bool copy(Fr &x, uint8_t *body, bool enabled = true) { return mc5RouteOnCopy(s, x.f, OWN, 0, enabled, now, body); }
    void dropped(uint32_t id) { routeDropped(s, id); }
};

// sends the own message `id` (counter low bits) to PA through the copy; returns the frame type after the copy
static uint8_t sendOwn(St &t, uint32_t id, Fr &x, uint8_t *body, bool *changed = nullptr, const Mc5Station &to = PA, uint8_t prio = 0)
{
    fill(x, MC5_TEXT, OWN, to, id, Hs{}, 7, false);
    x.f.prio = prio;
    const bool c = t.copy(x, body);
    if (changed)
        *changed = c;
    return x.f.type;
}

// the repeat (first one) of an own message
static bool repeatOf(St &t, uint32_t id, const Mc5Station &to = PA, uint8_t k = 1)
{
    uint8_t body[MC5_TEXT_MAX];
    Fr r;
    fill(r, MC5_TEXT, OWN, to, pnRetryId(id, 0, k), Hs{}, 7, false);
    return t.copy(r, body);
}

static uint32_t seqNo = 0x20100;   // counters of the messages the helpers send: apart from the fixed ones of the tests

// A way to `p`: an own message goes out flooded (priority `prio` 1 floods also over a usable path), `p` answers with a path ACK carrying
// `way` as the path to it. `rel` is the path the ACK travelled. Returns the id of the message.
static uint32_t learnPath(St &t, const Mc5Station &p, const Hs &way, const Hs &rel = Hs(), uint8_t prio = 0)
{
    uint8_t body[MC5_TEXT_MAX];
    Fr m, a;
    const uint32_t id = seqNo++;
    sendOwn(t, id, m, body, nullptr, p, prio);
    fill(a, MC5_T_PATH_ACK, p, OWN, 0x30000 + (seqNo & 0xFFF), rel, 3, false, way, id & 0x3FF);
    t.rx(a);
    return id;
}

// failures of the path to PA: a targeted message and its repeat
static void failOnce(St &t, uint32_t id)
{
    uint8_t body[MC5_TEXT_MAX];
    Fr x;
    bool ch;
    sendOwn(t, id, x, body, &ch);
    TEST_ASSERT_TRUE(ch);
    repeatOf(t, id);
}

// ---- learning ---------------------------------------------------------------------------------------------------------------

static void test_first_copy_counts_and_a_repeat_keeps_the_path(void)
{
    St t;
    uint8_t body[MC5_TEXT_MAX];
    Fr a, b, d;
    fill(a, MC5_TEXT, PA, OWN, 0x20007, Hs{1, 2}, 3, false);
    TEST_ASSERT_EQUAL_INT(MC5_RR_NORMAL, t.rx(a));   // for this node: the normal receive path
    fill(b, MC5_TEXT, PA, OWN, 0x20007, Hs{9}, 3, false);   // a later copy of the same id
    t.rx(b);
    Mc5RoutePeer *q = peerOf(t.s, PA);
    TEST_ASSERT_NOT_NULL(q);
    TEST_ASSERT_EQUAL_UINT8(2, q->from.count);
    TEST_ASSERT_EQUAL_UINT16(2, q->from.hash[1]);
    TEST_ASSERT_EQUAL_UINT16(7, q->fromNo);
    learnPath(t, PA, Hs{5, 6});
    Mc5RouteView v;
    TEST_ASSERT_TRUE(view(t.s, PA, t.now, v));
    TEST_ASSERT_TRUE(v.known);
    fill(d, MC5_TEXT, PA, OWN, 0x20007 | 1u << 10, Hs{3}, 3, false);   // same core, other id: a repeat. The path to the peer stays
    t.rx(d);
    TEST_ASSERT_TRUE(view(t.s, PA, t.now, v));
    TEST_ASSERT_TRUE(v.known);
    TEST_ASSERT_EQUAL_UINT16(3, peerOf(t.s, PA)->from.hash[0]);
    Fr ack;   // and its ACK goes out flooded, as a path ACK, on this first repeat
    fill(ack, MC5_TEXT_ACK, OWN, PA, 0x40001, Hs{}, 7, false, Hs(), 7);
    TEST_ASSERT_TRUE(t.copy(ack, body));
    TEST_ASSERT_EQUAL_UINT8(MC5_T_PATH_ACK, ack.f.type);
    TEST_ASSERT_FALSE(ack.f.targeted);
}

static void test_type_17_and_16_for_this_node(void)
{
    St t;
    uint8_t body[MC5_TEXT_MAX];
    Fr a, b;
    fill(a, MC5_T_TEXT_PATH, PA, OWN, 0x20001, Hs{1}, 2, false, Hs{8, 9});
    TEST_ASSERT_EQUAL_INT(MC5_RR_NORMAL, t.rx(a));
    Mc5RoutePeer *q = peerOf(t.s, PA);
    TEST_ASSERT_NOT_NULL(q);
    TEST_ASSERT_EQUAL_UINT8(2, q->to.count);
    TEST_ASSERT_EQUAL_UINT16(9, q->to.hash[1]);
    TEST_ASSERT_EQUAL_UINT8(1, q->from.count);
    TEST_ASSERT_EQUAL_UINT16(1, q->fromNo);
    // a path ACK is believed when an own message of that counter waits for it
    Fr m;
    sendOwn(t, 0x20005, m, body, nullptr, PB);
    fill(b, MC5_T_PATH_ACK, PB, OWN, 0x30001, Hs{7}, 2, false, Hs{4}, 5);
    t.rx(b);
    q = peerOf(t.s, PB);
    TEST_ASSERT_NOT_NULL(q);
    TEST_ASSERT_EQUAL_UINT16(4, q->to.hash[0]);
    TEST_ASSERT_EQUAL_UINT16(7, q->from.hash[0]);
    TEST_ASSERT_EQUAL_UINT16(0x8000 | 1, q->fromNo);   // of an ACK: no message counter
    Mc5RouteView v;
    TEST_ASSERT_TRUE(view(t.s, PB, t.now, v));
    TEST_ASSERT_FALSE(v.backKnown);
    // a plain ACK of an unknown station teaches nothing
    Fr c, d;
    fill(c, MC5_TEXT_ACK, PZ, OWN, 0x30009, Hs{}, 2, false, Hs(), 5);
    t.rx(c);
    TEST_ASSERT_NULL(peerOf(t.s, PZ));
    // a flooded ACK of the next message: its way back stays unknown; a targeted one: it found its way back
    Fr m2, m3;
    sendOwn(t, 0x20006, m2, body, nullptr, PB);
    fill(d, MC5_TEXT_ACK, PB, OWN, 0x3000A, Hs{2}, 2, false, Hs(), 6);
    t.rx(d);
    TEST_ASSERT_TRUE(view(t.s, PB, t.now, v));
    TEST_ASSERT_FALSE(v.backKnown);
    sendOwn(t, 0x20007, m3, body, nullptr, PB);
    fill(d, MC5_TEXT_ACK, PB, OWN, 0x3000B, Hs{2}, 1, true, Hs(), 7);
    t.rx(d);
    TEST_ASSERT_TRUE(view(t.s, PB, t.now, v));
    TEST_ASSERT_TRUE(v.backKnown);
}

static void test_targeted_attempt_ack_failures_and_pause(void)
{
    St t;
    uint8_t body[MC5_TEXT_MAX];
    Fr x;
    learnPath(t, PA, Hs{4});   // path to A [4], way back unknown
    bool ch;
    TEST_ASSERT_EQUAL_UINT8(MC5_T_TEXT_PATH, sendOwn(t, 0x20005, x, body, &ch));   // A does not know its way back: type 17
    TEST_ASSERT_TRUE(ch);
    TEST_ASSERT_TRUE(x.f.targeted);
    TEST_ASSERT_EQUAL_UINT8(1, x.f.relayCount);
    TEST_ASSERT_EQUAL_UINT8(1, x.f.hop);
    TEST_ASSERT_EQUAL_UINT16(4, x.f.relay[0]);
    Mc5TextPath tp;
    TEST_ASSERT_EQUAL_INT(0, mc5T17Decode(x.f.text, x.f.textLen, tp));
    TEST_ASSERT_EQUAL_UINT8(0, tp.back.count);
    TEST_ASSERT_EQUAL_STRING("SIMA", tp.to.call);
    // ACK of the targeted attempt (type 4, targeted: A found its way back)
    Fr k;
    fill(k, MC5_TEXT_ACK, PA, OWN, 0x30002, Hs{4}, 0, true, Hs(), 5);
    t.now += 1000;
    t.rx(k);
    Mc5RouteView v;
    TEST_ASSERT_TRUE(view(t.s, PA, t.now, v));
    TEST_ASSERT_TRUE(v.backKnown);
    TEST_ASSERT_EQUAL_UINT8(0, v.fails);
    // the next one is plain targeted (type 0): the peer knows its way back
    Fr y;
    TEST_ASSERT_EQUAL_UINT8(MC5_TEXT, sendOwn(t, 0x20006, y, body, &ch));
    TEST_ASSERT_TRUE(ch && y.f.targeted);
    // failure 1: the repeat floods and counts once; the same repeat again is no second failure
    Fr r1, r2;
    fill(r1, MC5_TEXT, OWN, PA, pnRetryId(0x20006, 0, 1), Hs{}, 7, false);
    TEST_ASSERT_FALSE(t.copy(r1, body));
    TEST_ASSERT_FALSE(r1.f.targeted);
    fill(r2, MC5_TEXT, OWN, PA, pnRetryId(0x20006, 0, 1), Hs{}, 7, false);
    TEST_ASSERT_FALSE(t.copy(r2, body));
    TEST_ASSERT_TRUE(view(t.s, PA, t.now, v));
    TEST_ASSERT_EQUAL_UINT8(1, v.fails);
    // the same id again (ring resend) goes out targeted as before and is no failure
    Fr z;
    fill(z, MC5_TEXT, OWN, PA, 0x20007, Hs{}, 7, false);
    TEST_ASSERT_TRUE(t.copy(z, body));
    Fr z2;
    fill(z2, MC5_TEXT, OWN, PA, 0x20007, Hs{}, 7, false);
    TEST_ASSERT_TRUE(t.copy(z2, body));
    TEST_ASSERT_TRUE(view(t.s, PA, t.now, v));
    TEST_ASSERT_EQUAL_UINT8(1, v.fails);
    // failure 2: pause; the path stays in the table; the same path learned again keeps the pause
    Fr r3;
    fill(r3, MC5_TEXT, OWN, PA, pnRetryId(0x20007, 0, 2), Hs{}, 7, false);
    TEST_ASSERT_FALSE(t.copy(r3, body));
    TEST_ASSERT_TRUE(view(t.s, PA, t.now, v));
    TEST_ASSERT_TRUE(v.paused && v.known);
    TEST_ASSERT_EQUAL_UINT8(2, v.fails);
    Fr p1;
    sendOwn(t, 0x20008, p1, body, &ch);
    TEST_ASSERT_FALSE(ch);   // flooding for 60 min
    Fr same;
    fill(same, MC5_T_PATH_ACK, PA, OWN, 0x30003, Hs{}, 3, false, Hs{4}, 8);   // the ACK of that flooded message: the same path
    t.rx(same);
    TEST_ASSERT_TRUE(view(t.s, PA, t.now, v));
    TEST_ASSERT_TRUE(v.paused);
    TEST_ASSERT_EQUAL_UINT8(2, v.fails);
    t.now += MC5_ROUTE_PAUSE_MS - 1;
    Fr p2;
    sendOwn(t, 0x20009, p2, body, &ch);
    TEST_ASSERT_FALSE(ch);
    t.now += 1;
    Fr p3;
    sendOwn(t, 0x2000A, p3, body, &ch);
    TEST_ASSERT_TRUE(ch && p3.f.targeted);   // the pause is over (the clock wrapped on the way)
    // two failures again, then a different path: counter and pause cleared, used at once
    Fr q1, q2;
    fill(q1, MC5_TEXT, OWN, PA, pnRetryId(0x2000A, 0, 1), Hs{}, 7, false);
    t.copy(q1, body);
    sendOwn(t, 0x2000B, q2, body);
    Fr q3;
    fill(q3, MC5_TEXT, OWN, PA, pnRetryId(0x2000B, 0, 1), Hs{}, 7, false);
    t.copy(q3, body);
    TEST_ASSERT_TRUE(view(t.s, PA, t.now, v));
    TEST_ASSERT_TRUE(v.paused);
    Fr q4, diff;
    sendOwn(t, 0x2000C, q4, body, &ch);
    TEST_ASSERT_FALSE(ch);
    fill(diff, MC5_T_PATH_ACK, PA, OWN, 0x30004, Hs{}, 3, false, Hs{7, 4}, 0xC);
    t.rx(diff);
    TEST_ASSERT_TRUE(view(t.s, PA, t.now, v));
    TEST_ASSERT_FALSE(v.paused);
    TEST_ASSERT_EQUAL_UINT8(0, v.fails);
    Fr nx;
    sendOwn(t, 0x2000D, nx, body, &ch);
    TEST_ASSERT_TRUE(ch && nx.f.targeted);
    TEST_ASSERT_EQUAL_UINT8(2, nx.f.relayCount);
    TEST_ASSERT_EQUAL_UINT16(7, nx.f.relay[0]);
}

static void test_life_of_48_hours_is_refreshed_by_an_ack(void)
{
    St t;
    uint8_t body[MC5_TEXT_MAX];
    Fr x;
    learnPath(t, PA, Hs{4});
    bool ch;
    const uint32_t h = 3600000u;
    t.now += 47 * h;
    sendOwn(t, 0x20005, x, body, &ch);
    TEST_ASSERT_TRUE(ch);
    Fr k;
    fill(k, MC5_TEXT_ACK, PA, OWN, 0x30002, Hs{4}, 0, true, Hs(), 5);
    t.rx(k);   // refreshes the life
    t.now += 47 * h;
    Fr y;
    sendOwn(t, 0x20006, y, body, &ch);
    TEST_ASSERT_TRUE(ch);   // 94 h after the learning, 47 h after the ACK
    t.now += 2 * h;
    Fr z;
    sendOwn(t, 0x20007, z, body, &ch);
    TEST_ASSERT_FALSE(ch);   // 49 h after the last ACK
}

static void test_empty_path_is_a_valid_neighbour(void)
{
    St t;
    uint8_t body[MC5_TEXT_MAX];
    Fr x;
    learnPath(t, PA, Hs{});
    Mc5RouteView v;
    TEST_ASSERT_TRUE(view(t.s, PA, t.now, v));
    TEST_ASSERT_TRUE(v.known);
    TEST_ASSERT_EQUAL_UINT8(0, v.relays);
    bool ch;
    sendOwn(t, 0x20005, x, body, &ch);
    TEST_ASSERT_TRUE(ch);
    TEST_ASSERT_TRUE(x.f.targeted);
    TEST_ASSERT_EQUAL_UINT8(0, x.f.relayCount);
    TEST_ASSERT_EQUAL_UINT8(0, x.f.hop);
}

// Item 1: a targeted ACK only when the acknowledged message itself came targeted and the way is usable; else a path ACK.
static void test_own_ack_is_targeted_only_for_a_targeted_message(void)
{
    St t;
    uint8_t body[MC5_TEXT_MAX];
    Fr m, ack, other;
    fill(m, MC5_TEXT, PA, OWN, 0x20009, Hs{1, 2}, 3, false);
    t.rx(m);
    fill(ack, MC5_TEXT_ACK, OWN, PA, 0x40001, Hs{}, 7, false, Hs(), 9);
    ack.f.rej = true;
    TEST_ASSERT_TRUE(t.copy(ack, body));
    TEST_ASSERT_EQUAL_UINT8(MC5_T_PATH_ACK, ack.f.type);
    TEST_ASSERT_FALSE(ack.f.targeted);
    Mc5PathAck pa;
    TEST_ASSERT_EQUAL_INT(0, mc5T16Decode(ack.f.text, ack.f.textLen, pa));
    TEST_ASSERT_EQUAL_UINT16(9, pa.ackNo);
    TEST_ASSERT_TRUE(pa.rej);   // the rejection goes with it
    TEST_ASSERT_EQUAL_UINT8(2, pa.path.count);
    TEST_ASSERT_EQUAL_UINT16(1, pa.path.hash[0]);
    TEST_ASSERT_EQUAL_STRING("SIMA", pa.to.call);
    fill(other, MC5_TEXT_ACK, OWN, PA, 0x40002, Hs{}, 7, false, Hs(), 10);   // an ACK of a message whose way is not known
    TEST_ASSERT_FALSE(t.copy(other, body));
    TEST_ASSERT_EQUAL_UINT8(MC5_TEXT_ACK, other.f.type);
    // type 17 teaches the way to A. The message came flooded: its ACK is a path ACK although the way is usable (A may have lost its table)
    Fr u, ack2;
    fill(u, MC5_T_TEXT_PATH, PA, OWN, 0x2000A, Hs{3}, 3, false, Hs{8});
    t.rx(u);
    fill(ack2, MC5_TEXT_ACK, OWN, PA, 0x40003, Hs{}, 7, false, Hs(), 10);
    TEST_ASSERT_TRUE(t.copy(ack2, body));
    TEST_ASSERT_EQUAL_UINT8(MC5_T_PATH_ACK, ack2.f.type);
    TEST_ASSERT_FALSE(ack2.f.targeted);
    // the next one came targeted (hop 0 at this node): its ACK goes over the way
    Fr u2, ack3;
    fill(u2, MC5_T_TEXT_PATH, PA, OWN, 0x2000B, Hs{3}, 0, true, Hs{8});
    t.rx(u2);
    fill(ack3, MC5_TEXT_ACK, OWN, PA, 0x40004, Hs{}, 7, false, Hs(), 11);
    TEST_ASSERT_TRUE(t.copy(ack3, body));
    TEST_ASSERT_EQUAL_UINT8(MC5_TEXT_ACK, ack3.f.type);
    TEST_ASSERT_TRUE(ack3.f.targeted);
    TEST_ASSERT_EQUAL_UINT8(1, ack3.f.relayCount);
    TEST_ASSERT_EQUAL_UINT8(1, ack3.f.hop);
    TEST_ASSERT_EQUAL_UINT16(8, ack3.f.relay[0]);
    // a repeat of the message (flooded, first repeat) after a targeted original: path ACK at once
    Fr u4, u5, ack5;
    fill(u4, MC5_TEXT, PA, OWN, 0x2000D, Hs{3}, 0, true);
    t.rx(u4);
    fill(u5, MC5_TEXT, PA, OWN, 0x2000D | 1u << 10, Hs{3}, 5, false);
    t.rx(u5);
    fill(ack5, MC5_TEXT_ACK, OWN, PA, 0x40006, Hs{}, 7, false, Hs(), 13);
    TEST_ASSERT_TRUE(t.copy(ack5, body));
    TEST_ASSERT_EQUAL_UINT8(MC5_T_PATH_ACK, ack5.f.type);
    // the message came targeted but the way is paused: path ACK
    failOnce(t, 0x20020);
    failOnce(t, 0x20021);
    Mc5RouteView v;
    TEST_ASSERT_TRUE(view(t.s, PA, t.now, v) && v.paused);
    Fr u3, ack4;
    fill(u3, MC5_TEXT, PA, OWN, 0x2000C, Hs{3}, 0, true);
    t.rx(u3);
    fill(ack4, MC5_TEXT_ACK, OWN, PA, 0x40005, Hs{}, 7, false, Hs(), 12);
    TEST_ASSERT_TRUE(t.copy(ack4, body));
    TEST_ASSERT_EQUAL_UINT8(MC5_T_PATH_ACK, ack4.f.type);
    TEST_ASSERT_FALSE(ack4.f.targeted);
}

// MC5-ROUTE-02: a store node delivers with the call and the counter of the sender, hop 0 and itself as the only relay. That is not the way
// from the sender: no path ACK names it, and it is not handed to the sender as its way back.
static void test_store_node_delivery_teaches_no_path(void)
{
    uint8_t body[MC5_TEXT_MAX];
    St t;
    Fr d, ack;
    fill(d, MC5_TEXT, PA, OWN, 0x50009, Hs{77}, 0, false);
    TEST_ASSERT_EQUAL_INT(MC5_RR_NORMAL, t.rx(d));   // display and ACK as always
    fill(ack, MC5_TEXT_ACK, OWN, PA, 0x40001, Hs{}, 7, false, Hs(), 9);
    TEST_ASSERT_FALSE(t.copy(ack, body));   // plain flooded ACK
    TEST_ASSERT_EQUAL_UINT8(MC5_TEXT_ACK, ack.f.type);
    // the same delivery again, back over the server and a gateway (hop count and path start anew, seen on the bench): teaches nothing either
    Fr g, ackg;
    fill(g, MC5_TEXT, PA, OWN, 0x50009, Hs{98}, 4, false);
    t.rx(g, true, true);
    fill(ackg, MC5_TEXT_ACK, OWN, PA, 0x40002, Hs{}, 7, false, Hs(), 9);
    TEST_ASSERT_FALSE(t.copy(ackg, body));
    // the way of the sender's own frame stays, also when the delivery of the same message comes after it
    St u;
    Fr m, d2, ack2;
    fill(m, MC5_TEXT, PA, OWN, 0x20009, Hs{1, 2}, 3, false);
    u.rx(m);
    fill(d2, MC5_TEXT, PA, OWN, 0x50009, Hs{77}, 0, false);
    u.rx(d2);
    fill(ack2, MC5_TEXT_ACK, OWN, PA, 0x40001, Hs{}, 7, false, Hs(), 9);
    TEST_ASSERT_TRUE(u.copy(ack2, body));
    Mc5PathAck pa;
    TEST_ASSERT_EQUAL_INT(0, mc5T16Decode(ack2.f.text, ack2.f.textLen, pa));
    TEST_ASSERT_EQUAL_UINT8(2, pa.path.count);
    TEST_ASSERT_EQUAL_UINT16(1, pa.path.hash[0]);
    // an own message over a known path: no way back (type 17) that names the store node
    St w;
    Fr d3, x;
    fill(d3, MC5_TEXT, PA, OWN, 0x5000A, Hs{77}, 0, false);
    learnPath(w, PA, Hs{5, 6}, Hs{8, 9});
    w.rx(d3);
    TEST_ASSERT_EQUAL_UINT8(MC5_T_TEXT_PATH, sendOwn(w, 0x20030, x, body));
    Mc5TextPath tp;
    TEST_ASSERT_EQUAL_INT(0, mc5T17Decode(x.f.text, x.f.textLen, tp));
    TEST_ASSERT_EQUAL_UINT8(2, tp.back.count);
    TEST_ASSERT_EQUAL_UINT16(8, tp.back.hash[0]);
    // not a delivery: hops left, two relays, heard directly, or targeted (hop 0 is the normal end of a path)
    const struct { Hs rel; uint8_t hop; bool tg; } no[] = {{Hs{77}, 1, false}, {Hs{77, 78}, 0, false}, {Hs{}, 0, false}, {Hs{77}, 0, true}};
    for (const auto &n : no)
    {
        St v;
        Fr f;
        fill(f, MC5_TEXT, PA, OWN, 0x20009, n.rel, n.hop, n.tg);
        v.rx(f);
        TEST_ASSERT_NOT_NULL(peerOf(v.s, PA));
        TEST_ASSERT_EQUAL_UINT16(9, peerOf(v.s, PA)->fromNo);
    }
}

// Item 5: the server flag does not stop learning (every gateway sets it when it relays); the track flag does.
static void test_server_flag_teaches_and_track_flag_does_not(void)
{
    St t;
    uint8_t body[MC5_TEXT_MAX];
    Fr w, a, b, c;
    sendOwn(t, 0x20005, w, body, nullptr, PA);
    fill(a, MC5_T_PATH_ACK, PA, OWN, 0x30001, Hs{}, 3, false, Hs{4}, 5);
    a.f.server = true;
    t.rx(a);
    Mc5RouteView v;
    TEST_ASSERT_TRUE(view(t.s, PA, t.now, v) && v.known && v.relays == 1);
    fill(b, MC5_TEXT, PB, OWN, 0x20001, Hs{1}, 3, false);
    b.f.server = true;
    t.rx(b);
    TEST_ASSERT_EQUAL_UINT16(1, peerOf(t.s, PB)->from.hash[0]);
    fill(c, MC5_T_TEXT_PATH, PZ, OWN, 0x20002, Hs{1}, 3, false, Hs{3});
    c.f.server = true;
    t.rx(c);
    TEST_ASSERT_TRUE(view(t.s, PZ, t.now, v) && v.known);
    // track flag: nothing, for no type
    St u;
    Fr w2, a2, b2, c2;
    sendOwn(u, 0x20005, w2, body, nullptr, PA);
    fill(a2, MC5_T_PATH_ACK, PA, OWN, 0x30001, Hs{}, 3, false, Hs{4}, 5);
    a2.f.track = true;
    u.rx(a2);
    fill(b2, MC5_TEXT, PA, OWN, 0x20001, Hs{1}, 3, false);
    b2.f.track = true;
    u.rx(b2);
    fill(c2, MC5_T_TEXT_PATH, PA, OWN, 0x20002, Hs{1}, 3, false, Hs{3});
    c2.f.track = true;
    u.rx(c2);
    TEST_ASSERT_EQUAL_INT(0, peers(u.s));
}

static void test_17_peers_longest_unused_goes(void)
{
    St t;
    char call[8];
    for (int i = 0; i < 16; i++)
    {
        snprintf(call, sizeof call, "SIX%c", 'A' + i);
        Fr f;
        fill(f, MC5_TEXT, stn(call, 1), OWN, 0x20001 + (uint32_t)i, Hs{}, 3, false);
        t.now = T0 + 1000u * (uint32_t)i;
        t.rx(f);
    }
    TEST_ASSERT_EQUAL_INT(16, peers(t.s));
    Fr again;
    fill(again, MC5_TEXT, stn("SIXA", 1), OWN, 0x20101, Hs{}, 3, false);   // the oldest is used again: the next oldest is SIXB
    t.now = T0 + 20000;
    t.rx(again);
    Fr n17;
    fill(n17, MC5_TEXT, stn("SIXX", 1), OWN, 0x20102, Hs{}, 3, false);
    t.now += 1000;
    t.rx(n17);
    TEST_ASSERT_EQUAL_INT(16, peers(t.s));
    TEST_ASSERT_NOT_NULL(peerOf(t.s, stn("SIXA", 1)));
    TEST_ASSERT_NULL(peerOf(t.s, stn("SIXB", 1)));
    TEST_ASSERT_NOT_NULL(peerOf(t.s, stn("SIXX", 1)));
    TEST_ASSERT_NOT_NULL(peerOf(t.s, stn("SIXC", 1)));
}

// ---- relay decisions --------------------------------------------------------------------------------------------------------

static void test_targeted_turn_rule(void)
{
    St t;
    const uint16_t me = H(OWN);
    const Hs p{0x1111, me, 0x3333};
    Fr f;
    fill(f, MC5_T_TEXT_PATH, PA, PZ, 0x50001, p, 3, true, Hs{7});   // index 0 is not me
    TEST_ASSERT_EQUAL_INT(MC5_RR_SILENT, t.rx(f));
    fill(f, MC5_T_TEXT_PATH, PA, PZ, 0x50001, p, 1, true, Hs{7});   // index 2
    TEST_ASSERT_EQUAL_INT(MC5_RR_SILENT, t.rx(f));
    fill(f, MC5_T_TEXT_PATH, PA, PZ, 0x50001, p, 0, true, Hs{7});   // hop 0
    TEST_ASSERT_EQUAL_INT(MC5_RR_SILENT, t.rx(f));
    fill(f, MC5_T_TEXT_PATH, PA, PZ, 0x50001, p, 4, true, Hs{7});   // hop above the count
    TEST_ASSERT_EQUAL_INT(MC5_RR_SILENT, t.rx(f));
    fill(f, MC5_T_TEXT_PATH, PA, PZ, 0x50001, Hs{1, 2, 3}, 2, true, Hs{7});   // not in the path
    TEST_ASSERT_EQUAL_INT(MC5_RR_SILENT, t.rx(f));
    fill(f, MC5_T_TEXT_PATH, PA, PZ, 0x50001, p, 2, true, Hs{7});
    TEST_ASSERT_EQUAL_INT(MC5_RR_SILENT, t.rx(f, false));   // --mesh off
    TEST_ASSERT_EQUAL_INT(0, carries(t.s));                 // nothing was recorded: the copy whose turn it is still goes out
    TEST_ASSERT_EQUAL_INT(MC5_RR_FORWARD, t.rx(f));
    TEST_ASSERT_EQUAL_INT(1, carries(t.s));
    TEST_ASSERT_EQUAL_INT(MC5_RR_SILENT, t.rx(f));   // a copy while the first waits for its copy
    Fr cp;
    uint8_t body[MC5_TEXT_MAX];
    fill(cp, MC5_TEXT, PA, PZ, 0x50001, Hs{0x1111}, 2, false);   // the MeshCom 4 copy: one relay resolved
    cp.f.ackRequest = true;
    TEST_ASSERT_TRUE(t.copy(cp, body));
    TEST_ASSERT_EQUAL_INT(0, carries(t.s));
    TEST_ASSERT_EQUAL_UINT8(MC5_T_TEXT_PATH, cp.f.type);
    TEST_ASSERT_TRUE(cp.f.targeted);
    TEST_ASSERT_EQUAL_UINT8(3, cp.f.relayCount);
    TEST_ASSERT_EQUAL_UINT8(1, cp.f.hop);
    TEST_ASSERT_EQUAL_UINT16(me, cp.f.relay[1]);
    Mc5TextPath tp;
    TEST_ASSERT_EQUAL_INT(0, mc5T17Decode(cp.f.text, cp.f.textLen, tp));
    TEST_ASSERT_EQUAL_UINT16(7, tp.back.hash[0]);
    TEST_ASSERT_EQUAL_STRING("SIMZ", tp.to.call);
    // already forwarded: again, also when the id is known
    TEST_ASSERT_EQUAL_INT(MC5_RR_SILENT, t.rx(f));
    TEST_ASSERT_EQUAL_INT(0, carries(t.s));
    // a known id does not stop the first forward
    Fr g;
    fill(g, MC5_T_TEXT_PATH, PA, PZ, 0x50003, p, 2, true, Hs{7});
    TEST_ASSERT_EQUAL_INT(MC5_RR_FORWARD, t.rx(g, true, true));
    // own frame and an echo
    Fr own;
    fill(own, MC5_T_TEXT_PATH, OWN, PZ, 0x50002, p, 2, true, Hs{7});
    TEST_ASSERT_EQUAL_INT(MC5_RR_SILENT, t.rx(own));
    fill(own, MC5_TEXT, OWN, PZ, 0x50002, Hs{}, 2, false);
    TEST_ASSERT_EQUAL_INT(MC5_RR_NORMAL, t.rx(own));
    TEST_ASSERT_EQUAL_INT(1, carries(t.s));   // only the one of g
}

// Item 2: a flooded frame whose id is known gets no carry entry (the MeshCom 4 relay drops it); it must not block a later targeted copy.
static void test_flooded_and_known_has_no_carry_entry(void)
{
    St t;
    const uint16_t me = H(OWN);
    Fr a, b, c;
    fill(a, MC5_TEXT, PA, PZ, 0x5001, Hs{0x77}, 6, false);
    TEST_ASSERT_EQUAL_INT(MC5_RR_NORMAL, t.rx(a, true, true));
    TEST_ASSERT_EQUAL_INT(0, carries(t.s));
    TEST_ASSERT_EQUAL_INT(MC5_RR_NORMAL, t.rx(a, true, false));
    TEST_ASSERT_EQUAL_INT(1, carries(t.s));
    // an early targeted copy (not its turn), a flooded copy of the id heard and not relayed, then the turn
    St u;
    fill(a, MC5_TEXT, PA, PZ, 0x5002, Hs{0x1111, me}, 2, true);
    TEST_ASSERT_EQUAL_INT(MC5_RR_SILENT, u.rx(a));
    fill(b, MC5_TEXT, PA, PZ, 0x5002, Hs{0x77}, 6, false);
    TEST_ASSERT_EQUAL_INT(MC5_RR_NORMAL, u.rx(b, true, true));
    TEST_ASSERT_EQUAL_INT(0, carries(u.s));
    fill(c, MC5_TEXT, PA, PZ, 0x5002, Hs{0x1111, me}, 1, true);
    TEST_ASSERT_EQUAL_INT(MC5_RR_FORWARD, u.rx(c, true, true));
}

static void test_flooded_carry_entries(void)
{
    St t;
    const uint16_t me = H(OWN);
    Fr f;
    uint8_t body[MC5_TEXT_MAX];
    fill(f, MC5_T_PATH_ACK, PB, PA, 0x60001, Hs{5, 6}, 4, false, Hs{1, 2}, 33);
    TEST_ASSERT_EQUAL_INT(MC5_RR_NORMAL, t.rx(f));
    TEST_ASSERT_EQUAL_INT(1, carries(t.s));
    TEST_ASSERT_EQUAL_INT(MC5_RR_NORMAL, t.rx(f));   // the first copy stays
    TEST_ASSERT_EQUAL_INT(1, carries(t.s));
    Fr cp;   // the copy: the MeshCom 4 frame lost the unresolved relays and became a type 4
    fill(cp, MC5_TEXT_ACK, PB, PA, 0x60001, Hs{5}, 3, false, Hs(), 33);
    TEST_ASSERT_TRUE(t.copy(cp, body));
    TEST_ASSERT_EQUAL_UINT8(MC5_T_PATH_ACK, cp.f.type);
    TEST_ASSERT_FALSE(cp.f.targeted);
    TEST_ASSERT_EQUAL_UINT8(3, cp.f.relayCount);
    TEST_ASSERT_EQUAL_UINT16(me, cp.f.relay[2]);
    TEST_ASSERT_EQUAL_UINT16(5, cp.f.relay[0]);
    TEST_ASSERT_EQUAL_UINT8(3, cp.f.hop);
    Mc5PathAck pa;
    TEST_ASSERT_EQUAL_INT(0, mc5T16Decode(cp.f.text, cp.f.textLen, pa));
    TEST_ASSERT_EQUAL_UINT8(2, pa.path.count);   // the body path is the one received
    // no entry: unchanged
    Fr nc, ref;
    fill(nc, MC5_TEXT, PB, PA, 0x60002, Hs{5}, 3, false);
    ref.f = nc.f;
    TEST_ASSERT_FALSE(t.copy(nc, body));
    TEST_ASSERT_EQUAL_INT(0, memcmp(&ref.f, &nc.f, sizeof ref.f));
    // not stored: own hash in the list, hop 0, list full, --mesh off, id known
    fill(f, MC5_TEXT, PB, PA, 0x60003, Hs{5, me}, 4, false);
    t.rx(f);
    fill(f, MC5_TEXT, PB, PA, 0x60004, Hs{5}, 0, false);
    t.rx(f);
    Hs full;
    for (uint16_t i = 0; i < MC5_RELAYS_MAX; i++)
        full.push_back((uint16_t)(0x100 + i));
    fill(f, MC5_TEXT, PB, PA, 0x60005, full, 4, false);
    t.rx(f);
    fill(f, MC5_TEXT, PB, PA, 0x60006, Hs{5}, 4, false);
    t.rx(f, false);
    t.rx(f, true, true);
    TEST_ASSERT_EQUAL_INT(0, carries(t.s));
    // the carry table holds 8: the oldest goes
    for (uint32_t i = 0; i < MC5_ROUTE_CARRY + 1; i++)
    {
        fill(f, MC5_TEXT, PB, PA, 0x61000 + i, Hs{5}, 4, false);
        t.rx(f);
        t.now += 1000;
    }
    TEST_ASSERT_EQUAL_INT(MC5_ROUTE_CARRY, carries(t.s));
    Fr o, n;
    fill(o, MC5_TEXT, PB, PA, 0x61000, Hs{}, 3, false);
    TEST_ASSERT_FALSE(t.copy(o, body));
    fill(n, MC5_TEXT, PB, PA, 0x61008, Hs{}, 3, false);
    TEST_ASSERT_TRUE(t.copy(n, body));
    TEST_ASSERT_EQUAL_UINT8(2, n.f.relayCount);
}

// Item 3: carry entries go by the copy, by mc5RouteDropped() and by time; the id of a FORWARD is recorded at once.
static void test_carry_entry_freed_by_dropped_and_by_time(void)
{
    St t;
    const uint16_t me = H(OWN);
    uint8_t body[MC5_TEXT_MAX];
    Fr f, cp;
    fill(f, MC5_TEXT, PA, PZ, 0x50001, Hs{me, 0x33}, 2, true);
    TEST_ASSERT_EQUAL_INT(MC5_RR_FORWARD, t.rx(f));
    TEST_ASSERT_EQUAL_INT(1, carries(t.s));
    t.dropped(0x50001);   // the relay did not go out: entry and "forwarded" are taken back, the frame may be forwarded again
    TEST_ASSERT_EQUAL_INT(0, carries(t.s));
    TEST_ASSERT_EQUAL_INT(MC5_RR_FORWARD, t.rx(f));
    fill(cp, MC5_TEXT, PA, PZ, 0x50001, Hs{}, 1, false);
    TEST_ASSERT_TRUE(t.copy(cp, body));
    t.dropped(0x50001);   // it went out: nothing to take back
    TEST_ASSERT_EQUAL_INT(MC5_RR_SILENT, t.rx(f));
    // a flooded entry
    Fr g;
    fill(g, MC5_TEXT, PA, PZ, 0x50002, Hs{0x77}, 6, false);
    t.rx(g);
    TEST_ASSERT_EQUAL_INT(1, carries(t.s));
    t.dropped(0x50002);
    TEST_ASSERT_EQUAL_INT(0, carries(t.s));
    // by time: a copy that never came
    t.rx(g);
    t.now += MC5_ROUTE_CARRY_MS - 1;
    Fr c1;
    fill(c1, MC5_TEXT, PA, PZ, 0x50002, Hs{0x77}, 5, false);
    TEST_ASSERT_TRUE(t.copy(c1, body));
    TEST_ASSERT_EQUAL_UINT8(2, c1.f.relayCount);
    t.rx(g);
    t.now += MC5_ROUTE_CARRY_MS;
    Fr c2, ref;
    fill(c2, MC5_TEXT, PA, PZ, 0x50002, Hs{0x77}, 5, false);
    ref.f = c2.f;
    TEST_ASSERT_FALSE(t.copy(c2, body));
    TEST_ASSERT_EQUAL_INT(0, memcmp(&ref.f, &c2.f, sizeof ref.f));
    TEST_ASSERT_EQUAL_INT(0, carries(t.s));
}

// Item 3: an expired targeted entry never turns a later frame with the same id into a targeted frame on its old path.
static void test_expired_targeted_entry_is_not_put_on_a_later_frame(void)
{
    St t;
    const uint16_t me = H(OWN);
    uint8_t body[MC5_TEXT_MAX];
    Fr a, b, c;
    fill(a, MC5_TEXT, PA, PZ, 0x5003, Hs{me, 0x22}, 2, true);
    TEST_ASSERT_EQUAL_INT(MC5_RR_FORWARD, t.rx(a));   // never sent: the ring was full
    t.now += 5u * 24 * 3600000u;
    fill(b, MC5_TEXT, PA, PZ, 0x5003, Hs{0x99}, 6, false);
    t.rx(b);
    fill(c, MC5_TEXT, PA, PZ, 0x5003, Hs{0x99}, 5, false);
    TEST_ASSERT_TRUE(t.copy(c, body));
    TEST_ASSERT_FALSE(c.f.targeted);
    TEST_ASSERT_EQUAL_UINT8(2, c.f.relayCount);
    TEST_ASSERT_EQUAL_UINT16(0x99, c.f.relay[0]);
    TEST_ASSERT_EQUAL_UINT16(me, c.f.relay[1]);
    TEST_ASSERT_EQUAL_UINT8(5, c.f.hop);
}

// Item 3: the table is full: the oldest by time goes, not the one in slot 0 or the newest.
static void test_full_carry_table_drops_the_oldest_by_time(void)
{
    St t;
    uint8_t body[MC5_TEXT_MAX];
    Fr f;
    for (uint32_t i = 0; i < MC5_ROUTE_CARRY; i++)
    {
        fill(f, MC5_TEXT, PA, PZ, 0x6000 + i, Hs{0x77}, 5, false);
        t.now += 1000;
        t.rx(f);
    }
    Fr cp;
    fill(cp, MC5_TEXT, PA, PZ, 0x6000, Hs{}, 4, false);
    TEST_ASSERT_TRUE(t.copy(cp, body));   // slot 0 is free
    fill(f, MC5_TEXT, PA, PZ, 0x6100, Hs{0x77}, 5, false);
    t.now += 1000;
    t.rx(f);   // the newest sits in slot 0
    fill(f, MC5_TEXT, PA, PZ, 0x6101, Hs{0x77}, 5, false);
    t.now += 1000;
    t.rx(f);   // the table is full: 0x6001 goes
    for (uint32_t id : {0x6001u, 0x6100u, 0x6101u, 0x6002u, 0x6007u})
    {
        Fr q;
        fill(q, MC5_TEXT, PA, PZ, id, Hs{}, 4, false);
        TEST_ASSERT_EQUAL_INT_MESSAGE(id != 0x6001u, t.copy(q, body), "entry kept or evicted");
    }
}

// Item 3: an evicted targeted entry never leads to a second transmission of the id: it was recorded at the FORWARD.
static void test_evicted_targeted_entry_is_not_forwarded_twice(void)
{
    St t;
    const uint16_t me = H(OWN);
    uint8_t body[MC5_TEXT_MAX];
    Fr a, f, cp, ref;
    fill(a, MC5_TEXT, PA, PZ, 0x50001, Hs{me}, 1, true);
    TEST_ASSERT_EQUAL_INT(MC5_RR_FORWARD, t.rx(a));
    for (uint32_t i = 0; i < MC5_ROUTE_CARRY; i++)   // flooded traffic: the table is full, the oldest (the targeted one) goes
    {
        fill(f, MC5_TEXT, PB, PZ, 0x7000 + i, Hs{0x77}, 5, false);
        t.now += 1000;
        t.rx(f);
    }
    TEST_ASSERT_EQUAL_INT(MC5_RR_SILENT, t.rx(a));   // heard again before its copy is made: already forwarded, although the entry is gone
    fill(cp, MC5_TEXT, PA, PZ, 0x50001, Hs{}, 0, false);
    ref.f = cp.f;
    TEST_ASSERT_FALSE(t.copy(cp, body));   // no entry: the copy is left as it is
    TEST_ASSERT_EQUAL_INT(0, memcmp(&ref.f, &cp.f, sizeof ref.f));
    TEST_ASSERT_EQUAL_INT(MC5_RR_SILENT, t.rx(a));   // heard again: already forwarded
}

static void test_other_frames_and_disabled_are_not_changed(void)
{
    St t;
    uint8_t body[MC5_TEXT_MAX];
    learnPath(t, PA, Hs{4});   // a usable path to A
    Fr base, x;
    fill(base, MC5_TEXT, OWN, PA, 0x20005, Hs{}, 7, false);
    TEST_ASSERT_TRUE(t.copy(base, body));   // control: this one goes targeted
    struct Case { const char *name; void (*mod)(Mc5Frame &); } cases[] = {
        {"emcom", [](Mc5Frame &f) { f.prio = 1; }},
        {"urgent", [](Mc5Frame &f) { f.prio = 2; }},
        {"group", [](Mc5Frame &f) { f.destKind = MC5_TO_GROUP; f.destGroup = 9999; }},
        {"all", [](Mc5Frame &f) { f.destKind = MC5_TO_ALL; }},
        {"service", [](Mc5Frame &f) { f.destKind = MC5_TO_SERVICE; }},
        {"no ack request", [](Mc5Frame &f) { f.ackRequest = false; }},
        {"text kind 2", [](Mc5Frame &f) { f.textKind = 2; }},
        {"part", [](Mc5Frame &f) { f.type = MC5_TEXT_PART; f.part = 1; f.total = 2; }},
        {"rm1", [](Mc5Frame &f) { f.type = MC5_RM; }},
        {"position", [](Mc5Frame &f) { f.type = MC5_POS; }},
        {"hey", [](Mc5Frame &f) { f.type = MC5_HEY; }},
    };
    for (auto &c : cases)
    {
        fill(x, MC5_TEXT, OWN, PA, 0x20006, Hs{}, 7, false);
        c.mod(x.f);
        const Mc5Frame before = x.f;
        TEST_ASSERT_FALSE_MESSAGE(t.copy(x, body), c.name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, memcmp(&before, &x.f, sizeof before), c.name);
    }
    // disabled: own frames never change, foreign ones are handed on with their path
    Fr y, ack, fo, cp;
    fill(y, MC5_TEXT, OWN, PA, 0x20007, Hs{}, 7, false);
    const Mc5Frame b2 = y.f;
    TEST_ASSERT_FALSE(t.copy(y, body, false));
    TEST_ASSERT_EQUAL_INT(0, memcmp(&b2, &y.f, sizeof b2));
    fill(ack, MC5_TEXT_ACK, OWN, PA, 0x40001, Hs{}, 7, false, Hs(), 5);
    TEST_ASSERT_FALSE(t.copy(ack, body, false));
    TEST_ASSERT_EQUAL_UINT8(MC5_TEXT_ACK, ack.f.type);
    fill(fo, MC5_TEXT, PB, PZ, 0x60001, Hs{5}, 4, false);
    t.rx(fo);
    fill(cp, MC5_TEXT, PB, PZ, 0x60001, Hs{}, 3, false);
    TEST_ASSERT_TRUE(t.copy(cp, body, false));
    TEST_ASSERT_EQUAL_UINT8(2, cp.f.relayCount);
}

static void test_plain_form_and_damaged_bodies(void)
{
    St t;
    Fr f;
    fill(f, MC5_T_TEXT_PATH, PA, PB, 0x70001, Hs{1, 2, 3}, 2, true, Hs{4});
    TEST_ASSERT_EQUAL_INT(0, mc5RoutePlain(f.f));
    TEST_ASSERT_EQUAL_UINT8(MC5_TEXT, f.f.type);
    TEST_ASSERT_FALSE(f.f.targeted);
    TEST_ASSERT_EQUAL_UINT8(1, f.f.relayCount);   // the relays passed: relay count - hop
    TEST_ASSERT_EQUAL_UINT8(MC5_TO_CALL, f.f.destKind);
    TEST_ASSERT_EQUAL_STRING("SIMB", f.f.destName);
    TEST_ASSERT_TRUE(f.f.ackRequest);
    TEST_ASSERT_EQUAL_UINT8(3, f.f.textLen);
    TEST_ASSERT_EQUAL_INT(0, mc5RoutePlain(f.f));   // twice: no change
    TEST_ASSERT_EQUAL_UINT8(1, f.f.relayCount);
    Fr g;
    fill(g, MC5_T_PATH_ACK, PA, PB, 0x70002, Hs{1, 2}, 3, false, Hs{4}, 77);
    TEST_ASSERT_EQUAL_INT(0, mc5RoutePlain(g.f));
    TEST_ASSERT_EQUAL_UINT8(MC5_TEXT_ACK, g.f.type);
    TEST_ASSERT_EQUAL_UINT16(77, g.f.ackNo);
    TEST_ASSERT_EQUAL_UINT8(2, g.f.relayCount);
    Fr h;
    fill(h, MC5_T_PATH_ACK, PA, PB, 0x70003, Hs{1}, 2, true, Hs{4}, 77);   // hop above the count
    TEST_ASSERT_TRUE(mc5RoutePlain(h.f) < 0);
    Fr k;
    fill(k, MC5_T_PATH_ACK, PA, PB, 0x70004, Hs{1}, 1, false, Hs{4}, 77);
    k.f.textLen = 3;   // the body does not decode
    TEST_ASSERT_TRUE(mc5RoutePlain(k.f) < 0);
    TEST_ASSERT_EQUAL_INT(MC5_RR_NORMAL, t.rx(k));
    k.f.targeted = true;
    TEST_ASSERT_EQUAL_INT(MC5_RR_SILENT, t.rx(k));
    TEST_ASSERT_EQUAL_INT(0, carries(t.s));
    TEST_ASSERT_EQUAL_INT(0, peers(t.s));
    Fr pos;
    pos.f.type = MC5_POS;
    TEST_ASSERT_EQUAL_INT(0, mc5RoutePlain(pos.f));
    TEST_ASSERT_EQUAL_INT(MC5_RR_NORMAL, t.rx(pos));
}

// Item 4: the same path learned again keeps failures and pause, in every order of events.
static void test_same_path_again_keeps_failures_and_pause(void)
{
    St t;
    Fr m, m2, u;
    Mc5RouteView v;
    learnPath(t, PA, Hs{4});
    failOnce(t, 0x20020);
    failOnce(t, 0x20021);
    TEST_ASSERT_TRUE(view(t.s, PA, t.now, v) && v.paused && v.fails == 2);
    fill(m, MC5_TEXT, PA, OWN, 0x20030, Hs{3}, 3, false);   // the peer writes, then repeats its message
    t.rx(m);
    fill(m2, MC5_TEXT, PA, OWN, 0x20030 | 1u << 10, Hs{3}, 3, false);
    t.rx(m2);
    learnPath(t, PA, Hs{4});   // the same path by a path ACK
    TEST_ASSERT_TRUE(view(t.s, PA, t.now, v) && v.paused && v.fails == 2 && v.known);
    fill(u, MC5_T_TEXT_PATH, PA, OWN, 0x20031, Hs{3}, 3, false, Hs{4});   // and by a message with a path
    t.rx(u);
    TEST_ASSERT_TRUE(view(t.s, PA, t.now, v) && v.paused && v.fails == 2);
    // one failure: the path ACK of a flooded message does not clear it
    St w;
    learnPath(w, PA, Hs{4});
    failOnce(w, 0x20020);
    fill(m, MC5_TEXT, PA, OWN, 0x20030, Hs{3}, 3, false);
    w.rx(m);
    fill(m2, MC5_TEXT, PA, OWN, 0x20030 | 1u << 10, Hs{3}, 3, false);
    w.rx(m2);
    learnPath(w, PA, Hs{4}, Hs(), 1);
    TEST_ASSERT_TRUE(view(w.s, PA, w.now, v) && !v.paused && v.fails == 1);
    fill(u, MC5_T_TEXT_PATH, PA, OWN, 0x20031, Hs{3}, 3, false, Hs{4});
    w.rx(u);
    TEST_ASSERT_TRUE(view(w.s, PA, w.now, v) && v.fails == 1);
    // a different path starts again
    learnPath(w, PA, Hs{7}, Hs(), 1);
    TEST_ASSERT_TRUE(view(w.s, PA, w.now, v) && v.fails == 0 && v.relays == 1);
    TEST_ASSERT_EQUAL_UINT16(7, peerOf(w.s, PA)->to.hash[0]);
}

#ifndef OLD_LOGIC
static void test_plain_ack_before_the_path_ack_counts_once_and_the_path_is_learned(void)
{
    St t;
    uint8_t body[MC5_TEXT_MAX];
    Fr m, plain, path, x;
    sendOwn(t, 0x20005, m, body);
    fill(plain, MC5_TEXT_ACK, PA, OWN, 0x30001, Hs{2}, 3, false, Hs(), 5);   // a plain ACK copy built by a relay that listens for MeshCom 4 arrives first
    t.rx(plain);
    fill(path, MC5_T_PATH_ACK, PA, OWN, 0x30001, Hs{2}, 3, false, Hs{4, 5}, 5);   // the path ACK itself still teaches
    t.rx(path);
    TEST_ASSERT_EQUAL_INT(1, peers(t.s));
    TEST_ASSERT_EQUAL_INT(0, waits(t.s));
    sendOwn(t, 0x20006, m, body);
    fill(path, MC5_T_PATH_ACK, PA, OWN, 0x30002, Hs{2}, 3, false, Hs{4, 5}, 6);   // the path ACK first: read
    t.rx(path);
    Mc5RouteView v;
    TEST_ASSERT_TRUE(view(t.s, PA, t.now, v) && v.known && v.relays == 2);
    fill(plain, MC5_TEXT_ACK, PA, OWN, 0x30002, Hs{2}, 3, false, Hs(), 6);   // and the plain copy after it changes nothing
    t.rx(plain);
    TEST_ASSERT_TRUE(view(t.s, PA, t.now, v) && v.known && v.relays == 2);
    failOnce(t, 0x20008);
    bool ch;
    sendOwn(t, 0x20007, x, body, &ch);
    TEST_ASSERT_TRUE(ch);
    Fr a1;
    fill(a1, MC5_TEXT_ACK, PA, OWN, 0x30003, Hs{}, 3, false, Hs(), 7);
    t.rx(a1);
    TEST_ASSERT_TRUE(view(t.s, PA, t.now, v) && v.fails == 0);   // the ACK of the targeted attempt clears the failure
    failOnce(t, 0x20009);
    t.rx(a1);   // a second copy of that ACK clears nothing
    TEST_ASSERT_TRUE(view(t.s, PA, t.now, v) && v.fails == 1);
}
#endif


// ---- host simulation --------------------------------------------------------------------------------------------------------


static std::string nm(int i) { return std::string("SIM") + (char)('A' + i) + "-1"; }

static Net *chain(int relays, bool unresolved = true)
{
    Net *net = new Net;
    net->unresolved = unresolved;
    for (int i = 0; i < relays + 2; i++)
        net->add(nm(i));
    for (int i = 0; i + 1 < relays + 2; i++)
        net->both(i, i + 1);
    net->finish();
    return net;
}

static Hs hashesOf(Net &net, int from, int to)   // relay hashes of the nodes from..to
{
    Hs h;
    for (int i = from; i <= to; i++)
        h.push_back(mc5CallHash(net.n[(size_t)i]->st.call, net.n[(size_t)i]->st.ssid, 0));
    return h;
}

static std::vector<TxRec> logOf(const Net &net, uint32_t id, size_t from = 0)
{
    std::vector<TxRec> r;
    for (size_t i = from; i < net.log.size(); i++)
        if (net.log[i].id == id)
            r.push_back(net.log[i]);
    return r;
}

// every frame of the log from `from` with the type of an ACK (4 or 16), by the sender
static std::vector<TxRec> acksOf(const Net &net, size_t from)
{
    std::vector<TxRec> r;
    for (size_t i = from; i < net.log.size(); i++)
        if (net.log[i].type == MC5_TEXT_ACK || net.log[i].type == MC5_T_PATH_ACK)
            r.push_back(net.log[i]);
    return r;
}

static void oneChain(int k, bool unresolved)
{
    char msg[64];
    snprintf(msg, sizeof msg, "relays %d unresolved %d", k, unresolved);
    Net *np = chain(k, unresolved);
    Net &net = *np;
    Node &A = *net.n[0], &B = *net.n[(size_t)k + 1];
    // first message: floods, the path ACK carries the path
    const uint32_t id1 = A.send(B.call, "first message");
    net.run();
    TEST_ASSERT_EQUAL_INT_MESSAGE(1, (int)B.shown.size(), msg);
    TEST_ASSERT_EQUAL_STRING_MESSAGE("first message", B.shown[0].text.c_str(), msg);
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(id1, B.shown[0].id, msg);
    TEST_ASSERT_EQUAL_STRING_MESSAGE(A.call.c_str(), B.shown[0].from.c_str(), msg);
    TEST_ASSERT_EQUAL_INT_MESSAGE(k, (int)B.shown[0].relays.size(), msg);   // the raw path arrived whole, with no neighbour matrix too
    const Hs want = hashesOf(net, 1, k);
    for (int i = 0; i < k; i++)
        TEST_ASSERT_EQUAL_UINT16_MESSAGE(want[(size_t)i], B.shown[0].relays[(size_t)i], msg);
    TEST_ASSERT_TRUE_MESSAGE(A.acked.count(id1 & 0x3FF), msg);
    TEST_ASSERT_TRUE_MESSAGE(net.once(), msg);
    for (int i = 0; i <= k; i++)
        TEST_ASSERT_EQUAL_INT_MESSAGE(1, net.n[(size_t)i]->txCount(id1), msg);
    Mc5RouteView v;
    TEST_ASSERT_TRUE_MESSAGE(view(A.rs, B.st, net.now, v), msg);
    TEST_ASSERT_TRUE_MESSAGE(v.known, msg);
    TEST_ASSERT_EQUAL_INT_MESSAGE(k, v.relays, msg);
    TEST_ASSERT_FALSE_MESSAGE(v.backKnown, msg);
    {
        std::vector<TxRec> a = acksOf(net, 0);
        TEST_ASSERT_TRUE_MESSAGE(!a.empty() && a[0].type == MC5_T_PATH_ACK && !a[0].targeted, msg);
    }
    // second message: targeted with the return path (type 17), the ACK comes back targeted
    size_t mark = net.log.size();
    const uint32_t id2 = A.send(B.call, "second message");
    net.run();
    std::vector<TxRec> l = logOf(net, id2, mark);
    TEST_ASSERT_EQUAL_INT_MESSAGE(k + 1, (int)l.size(), msg);
    for (auto &r : l)
    {
        TEST_ASSERT_TRUE_MESSAGE(r.targeted && r.type == MC5_T_TEXT_PATH && r.relays == k, msg);
        TEST_ASSERT_TRUE_MESSAGE(r.hop == k - (r.node == 0 ? 0 : r.node), msg);   // hop falls by one per relay
    }
    TEST_ASSERT_EQUAL_INT_MESSAGE(2, (int)B.shown.size(), msg);
    TEST_ASSERT_EQUAL_STRING_MESSAGE("second message", B.shown[1].text.c_str(), msg);
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(id2, B.shown[1].id, msg);
    std::vector<TxRec> acks = acksOf(net, mark);
    TEST_ASSERT_EQUAL_INT_MESSAGE(k + 1, (int)acks.size(), msg);
    for (auto &r : acks)
        TEST_ASSERT_TRUE_MESSAGE(r.targeted && r.type == MC5_TEXT_ACK, msg);
    TEST_ASSERT_TRUE_MESSAGE(A.acked.count(id2 & 0x3FF), msg);
    TEST_ASSERT_TRUE_MESSAGE(view(A.rs, B.st, net.now, v) && v.backKnown && v.fails == 0, msg);
    TEST_ASSERT_TRUE_MESSAGE(view(B.rs, A.st, net.now, v) && v.known && v.relays == k, msg);
    TEST_ASSERT_TRUE_MESSAGE(net.once(), msg);
    // ten more: the listed relays only, once each, plain type 0 now
    for (int m = 0; m < 10; m++)
    {
        mark = net.log.size();
        char text[32];
        snprintf(text, sizeof text, "message number %d", m);
        const uint32_t id = A.send(B.call, text);
        net.run();
        l = logOf(net, id, mark);
        TEST_ASSERT_EQUAL_INT_MESSAGE(k + 1, (int)l.size(), msg);
        for (auto &r : l)
            TEST_ASSERT_TRUE_MESSAGE(r.targeted && r.type == MC5_TEXT, msg);
        TEST_ASSERT_EQUAL_INT_MESSAGE(3 + m, (int)B.shown.size(), msg);
        TEST_ASSERT_EQUAL_STRING_MESSAGE(text, B.shown.back().text.c_str(), msg);
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(id, B.shown.back().id, msg);
        TEST_ASSERT_TRUE_MESSAGE(A.acked.count(id & 0x3FF), msg);
        TEST_ASSERT_EQUAL_INT_MESSAGE(k + 1, (int)acksOf(net, mark).size(), msg);
    }
    TEST_ASSERT_TRUE_MESSAGE(net.once(), msg);
    // the relays carry nothing and have forgotten the carry entries
    for (int i = 1; i <= k; i++)
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, carries(net.n[(size_t)i]->rs), msg);
    delete np;
}

static void test_chains_of_0_to_7_relays_flooded_then_targeted(void)
{
    for (int k = 0; k <= 7; k++)
    {
        oneChain(k, true);    // no relay can resolve a hash
        oneChain(k, false);   // every relay knows every callsign
    }
}

static void test_r2_hears_a_first_and_transmits_once_after_r1(void)
{
    Net *np = chain(2);
    Net &net = *np;
    Node &A = *net.n[0], &R1 = *net.n[1], &R2 = *net.n[2], &B = *net.n[3];
    A.send(B.call, "learn the path");
    net.run();
    net.link[0][2] = true;   // R2 now hears A directly, before R1 has transmitted
    const size_t mark = net.log.size();
    const uint32_t id = A.send(B.call, "targeted");
    net.run();
    std::vector<TxRec> l = logOf(net, id, mark);
    TEST_ASSERT_EQUAL_INT(3, (int)l.size());
    TEST_ASSERT_EQUAL_INT(0, l[0].node);
    TEST_ASSERT_EQUAL_INT(1, l[1].node);   // R1 first, R2 only after it
    TEST_ASSERT_EQUAL_INT(2, l[2].node);
    // R1 again (a copy heard twice): R2 does not transmit a second time
    net.air.push_back(std::make_pair(1, l[1].b));
    net.run();
    TEST_ASSERT_EQUAL_INT(1, R2.txCount(id));
    TEST_ASSERT_EQUAL_INT(1, R1.txCount(id));
    TEST_ASSERT_EQUAL_INT(2, (int)B.shown.size());
    TEST_ASSERT_TRUE(net.once());
    delete np;
}

static bool findSameHash(const std::string &base, std::string &out)
{
    char b[10];
    uint8_t ss;
    mc5CallParse(base.c_str(), b, ss);
    const uint16_t h = mc5CallHash(b, ss, 0);
    for (char c1 = 'A'; c1 <= 'Z'; c1++)
        for (char c2 = 'A'; c2 <= 'Z'; c2++)
            for (char c3 = 'A'; c3 <= 'Z'; c3++)
                for (int s = 1; s <= 99; s++)
                {
                    char cand[16], bb[10];
                    snprintf(cand, sizeof cand, "SIMX%c%c%c", c1, c2, c3);
                    snprintf(bb, sizeof bb, "%s", cand);
                    if (mc5CallHash(bb, (uint8_t)s, 0) == h)
                    {
                        snprintf(cand, sizeof cand, "SIMX%c%c%c-%d", c1, c2, c3, s);
                        out = cand;
                        return true;
                    }
                }
    return false;
}

static void test_two_nodes_with_one_hash_transmit_once_each_and_b_shows_once(void)
{
    std::string twin;
    TEST_ASSERT_TRUE(findSameHash("SIMB-1", twin));
    Net net;
    net.add("SIMA-1");
    net.add("SIMB-1");
    net.add(twin);
    net.add("SIMD-1");
    net.both(0, 1), net.both(0, 2), net.both(1, 3), net.both(2, 3);
    net.finish();
    Node &A = *net.n[0], &B = *net.n[3];
    A.send(B.call, "first");
    net.run();
    TEST_ASSERT_EQUAL_INT(1, (int)B.shown.size());
    size_t mark = net.log.size();
    const uint32_t id = A.send(B.call, "second");   // type 17: path [h]
    net.run();
    TEST_ASSERT_EQUAL_INT(1, net.n[1]->txCount(id));
    TEST_ASSERT_EQUAL_INT(1, net.n[2]->txCount(id));   // both forward: the hash is the same
    TEST_ASSERT_EQUAL_INT(2, (int)B.shown.size());
    mark = net.log.size();
    const uint32_t id3 = A.send(B.call, "third");
    net.run();
    TEST_ASSERT_EQUAL_INT(3, (int)B.shown.size());
    TEST_ASSERT_EQUAL_INT(1, net.n[1]->txCount(id3));
    TEST_ASSERT_EQUAL_INT(1, net.n[2]->txCount(id3));
    TEST_ASSERT_FALSE(acksOf(net, mark).empty());
    TEST_ASSERT_TRUE(net.once());
}

static void test_relay_dead_repeat_floods_and_a_new_path_is_learned(void)
{
    Net net;
    for (int i = 0; i < 5; i++)
        net.add(nm(i));   // A R1 R3 R2 B  (index 1 = R1, 2 = R3, 3 = R2)
    net.both(0, 1), net.both(1, 3), net.both(0, 2), net.both(2, 3), net.both(3, 4);
    net.finish();
    Node &A = *net.n[0], &B = *net.n[4];
    A.send(B.call, "first");
    net.run();
    Mc5RouteView v;
    TEST_ASSERT_TRUE(view(A.rs, B.st, net.now, v) && v.known && v.relays == 2);
    const Hs first = Hs{peerOf(A.rs, B.st)->to.hash[0], peerOf(A.rs, B.st)->to.hash[1]};
    TEST_ASSERT_EQUAL_UINT16(mc5CallHash(net.n[1]->st.call, 1, 0), first[0]);   // R1 was first
    A.send(B.call, "second");
    net.run();
    TEST_ASSERT_EQUAL_INT(2, (int)B.shown.size());
    net.lose = [](int s, int d, const Bytes &) { return s == 1 || d == 1; };   // R1 dies
    const uint32_t id3 = A.send(B.call, "third");
    net.run();
    TEST_ASSERT_EQUAL_INT(2, (int)B.shown.size());   // targeted over the dead relay: lost, nobody else forwards it
    TEST_ASSERT_FALSE(A.acked.count(id3 & 0x3FF));
    TEST_ASSERT_EQUAL_INT(0, net.n[2]->txCount(id3));
    A.resend(id3, 1);   // the repeat floods; B shows it and answers a flooded message with a flooded path ACK: first repeat is enough
    net.run();
    TEST_ASSERT_EQUAL_INT(3, (int)B.shown.size());
    TEST_ASSERT_EQUAL_STRING("third", B.shown[2].text.c_str());
    TEST_ASSERT_TRUE(A.acked.count(id3 & 0x3FF));
    TEST_ASSERT_TRUE(view(A.rs, B.st, net.now, v) && v.known && !v.paused && v.fails == 0);   // the new path cleared the failure
    TEST_ASSERT_EQUAL_UINT16(mc5CallHash(net.n[2]->st.call, 1, 0), peerOf(A.rs, B.st)->to.hash[0]);
    const size_t mark = net.log.size();
    const uint32_t id4 = A.send(B.call, "fourth");
    net.run();
    for (auto &r : logOf(net, id4, mark))
        TEST_ASSERT_TRUE(r.targeted);
    TEST_ASSERT_TRUE(A.acked.count(id4 & 0x3FF));
    TEST_ASSERT_EQUAL_INT(4, (int)B.shown.size());
    TEST_ASSERT_TRUE(net.once());
}

static void test_ack_lost_repeat_floods_b_shows_once_and_acks_again(void)
{
    Net *np = chain(2);
    Net &net = *np;
    Node &A = *net.n[0], &B = *net.n[3];
    A.send(B.call, "one");
    net.run();
    A.send(B.call, "two");
    net.run();
    TEST_ASSERT_EQUAL_INT(2, (int)B.shown.size());
    net.lose = [](int s, int, const Bytes &) { return s == 3; };   // B's ACKs are lost
    const uint32_t id = A.send(B.call, "three");
    net.run();
    TEST_ASSERT_EQUAL_INT(3, (int)B.shown.size());
    TEST_ASSERT_FALSE(A.acked.count(id & 0x3FF));
    net.lose = nullptr;
    A.resend(id, 1);
    net.run();
    TEST_ASSERT_EQUAL_INT(3, (int)B.shown.size());   // once
    TEST_ASSERT_TRUE(A.acked.count(id & 0x3FF));
    Mc5RouteView v;
    TEST_ASSERT_TRUE(view(A.rs, B.st, net.now, v));
    TEST_ASSERT_EQUAL_UINT8(1, v.fails);   // one failure, counted once; the path learned again is the same
    // B answered the flooded repeat with a flooded path ACK, so A adds the return path again
    TEST_ASSERT_FALSE(v.backKnown);
    const size_t mark = net.log.size();
    const uint32_t id4 = A.send(B.call, "four");
    net.run();
    std::vector<TxRec> l = logOf(net, id4, mark);
    TEST_ASSERT_EQUAL_INT(3, (int)l.size());
    TEST_ASSERT_EQUAL_UINT8(MC5_T_TEXT_PATH, l[0].type);
    TEST_ASSERT_TRUE(A.acked.count(id4 & 0x3FF));
    TEST_ASSERT_TRUE(view(A.rs, B.st, net.now, v) && v.fails == 0 && v.backKnown);
    TEST_ASSERT_TRUE(net.once());
    delete np;
}

static void test_one_way_links_learn_each_direction_separately(void)
{
    Net net;
    for (int i = 0; i < 4; i++)
        net.add(nm(i));   // A R1 B R2
    net.link[0][1] = net.link[1][2] = true;   // A -> R1 -> B
    net.link[2][3] = net.link[3][0] = true;   // B -> R2 -> A
    net.finish();
    Node &A = *net.n[0], &B = *net.n[2];
    A.send(B.call, "first");
    net.run();
    TEST_ASSERT_EQUAL_INT(1, (int)B.shown.size());
    TEST_ASSERT_EQUAL_UINT16(mc5CallHash(net.n[1]->st.call, 1, 0), peerOf(A.rs, B.st)->to.hash[0]);
    TEST_ASSERT_EQUAL_UINT16(mc5CallHash(net.n[3]->st.call, 1, 0), peerOf(A.rs, B.st)->from.hash[0]);
    const uint32_t id = A.send(B.call, "second");
    net.run();
    TEST_ASSERT_EQUAL_UINT16(mc5CallHash(net.n[3]->st.call, 1, 0), peerOf(B.rs, A.st)->to.hash[0]);
    TEST_ASSERT_EQUAL_UINT16(mc5CallHash(net.n[1]->st.call, 1, 0), peerOf(B.rs, A.st)->from.hash[0]);
    TEST_ASSERT_TRUE(A.acked.count(id & 0x3FF));
    const size_t mark = net.log.size();
    const uint32_t id3 = A.send(B.call, "third");
    net.run();
    TEST_ASSERT_TRUE(A.acked.count(id3 & 0x3FF));
    for (auto &r : net.log)
        if (&r - &net.log[0] >= (long)mark)
            TEST_ASSERT_TRUE(r.targeted);
    TEST_ASSERT_TRUE(net.once());
}

static void test_b_restarted_floods_a_path_ack_and_a_adds_the_return_path(void)
{
    Net *np = chain(2);
    Net &net = *np;
    Node &A = *net.n[0], &B = *net.n[3];
    A.send(B.call, "one");
    net.run();
    A.send(B.call, "two");
    net.run();
    A.send(B.call, "three");
    net.run();
    B.rs = Mc5RouteState();
    memset(&B.rs, 0, sizeof B.rs);
    B.seen.clear();
    size_t mark = net.log.size();
    const uint32_t id = A.send(B.call, "after the restart");   // targeted type 0
    net.run();
    TEST_ASSERT_EQUAL_INT(4, (int)B.shown.size());
    TEST_ASSERT_TRUE(A.acked.count(id & 0x3FF));
    std::vector<TxRec> a = acksOf(net, mark);
    TEST_ASSERT_TRUE(!a.empty() && a[0].type == MC5_T_PATH_ACK && !a[0].targeted);   // flooded path ACK
    mark = net.log.size();
    const uint32_t id2 = A.send(B.call, "again");
    net.run();
    std::vector<TxRec> l = logOf(net, id2, mark);
    TEST_ASSERT_EQUAL_UINT8(MC5_T_TEXT_PATH, l[0].type);   // the return path again
    for (auto &r : acksOf(net, mark))
        TEST_ASSERT_TRUE(r.targeted);
    TEST_ASSERT_TRUE(net.once());
    delete np;
}

static void test_b_hears_a_directly_and_shows_once(void)
{
    Net *np = chain(2);
    Net &net = *np;
    Node &A = *net.n[0], &B = *net.n[3];
    A.send(B.call, "one");
    net.run();
    A.send(B.call, "two");
    net.run();
    net.link[0][3] = true;
    const size_t mark = net.log.size();
    const uint32_t id = A.send(B.call, "three");
    net.run();
    TEST_ASSERT_EQUAL_INT(3, (int)B.shown.size());
    TEST_ASSERT_FALSE(acksOf(net, mark).empty());
    int n = 0;
    for (size_t i = mark; i < net.log.size(); i++)
        n += net.log[i].node == 3;
    TEST_ASSERT_EQUAL_INT(1, n);   // B acknowledged once, although it heard the message twice (the copy of R2 has a known id)
    TEST_ASSERT_TRUE(A.acked.count(id & 0x3FF));
    TEST_ASSERT_TRUE(net.once());
    delete np;
}

static void test_return_path_that_does_not_fit_goes_without_it(void)
{
    Net *np = chain(7);
    Net &net = *np;
    Node &A = *net.n[0], &B = *net.n[8];
    A.send(B.call, "first");
    net.run();
    std::string text;
    Rng r{77};
    for (int i = 0; i < 190; i++)
        text += (char)(0x21 + r.below(0x5E));   // does not shrink: no table text
    const size_t mark = net.log.size();
    const uint32_t id = A.send(B.call, text);
    net.run();
    std::vector<TxRec> l = logOf(net, id, mark);
    TEST_ASSERT_EQUAL_INT(8, (int)l.size());
    for (auto &x : l)
        TEST_ASSERT_TRUE(x.targeted && x.type == MC5_TEXT);   // nothing cut off, no return path
    TEST_ASSERT_EQUAL_INT(2, (int)B.shown.size());
    TEST_ASSERT_EQUAL_STRING(text.c_str(), B.shown[1].text.c_str());
    TEST_ASSERT_TRUE(A.acked.count(id & 0x3FF));
    TEST_ASSERT_TRUE(net.once());
    delete np;
}

static void test_always_failing_path_two_failures_then_sixty_minutes_of_flooding(void)
{
    Net *np = chain(2);
    Net &net = *np;
    Node &A = *net.n[0], &B = *net.n[3];
    A.send(B.call, "one");
    net.run();
    A.send(B.call, "two");
    net.run();
    // every targeted frame is lost, flooded ones pass: the path is learned again after each flood
    net.lose = [](int, int, const Bytes &b) { Mc5Frame f; return mc5Decode(b.data(), b.size(), f) == 0 && f.targeted; };
    Mc5RouteView v;
    for (int round = 0; round < 2; round++)
    {
        const uint32_t id = A.send(B.call, "lost");
        net.run();
        TEST_ASSERT_FALSE(A.acked.count(id & 0x3FF));
        A.resend(id, 1);   // the flooded repeat: B answers it with a flooded path ACK at once
        net.run();
        TEST_ASSERT_TRUE(A.acked.count(id & 0x3FF));
    }
    TEST_ASSERT_TRUE(view(A.rs, B.st, net.now, v));
    TEST_ASSERT_TRUE(v.paused);   // although the path was learned again in between
    TEST_ASSERT_EQUAL_UINT8(2, v.fails);
    for (int i = 0; i < 3; i++)
    {
        const size_t mark = net.log.size();
        net.now += 10 * 60000u;
        const uint32_t id = A.send(B.call, "flood");
        net.run();
        for (auto &r : logOf(net, id, mark))
            TEST_ASSERT_FALSE(r.targeted);
        TEST_ASSERT_TRUE(A.acked.count(id & 0x3FF));
    }
    net.lose = nullptr;
    net.now += 40 * 60000u;
    const size_t mark = net.log.size();
    const uint32_t id = A.send(B.call, "targeted again");
    net.run();
    for (auto &r : logOf(net, id, mark))
        TEST_ASSERT_TRUE(r.targeted);
    TEST_ASSERT_TRUE(net.once());
    delete np;
}

static void test_two_failures_then_a_different_path_is_used_at_once(void)
{
    Net net;
    for (int i = 0; i < 4; i++)
        net.add(nm(i));   // A R1 R3 B
    net.both(0, 1), net.both(1, 3), net.both(0, 2), net.both(2, 3);
    net.finish();
    Node &A = *net.n[0], &B = *net.n[3];
    A.send(B.call, "one");
    net.run();
    A.send(B.call, "two");
    net.run();
    const uint16_t r1 = mc5CallHash(net.n[1]->st.call, 1, 0), r3 = mc5CallHash(net.n[2]->st.call, 1, 0);
    TEST_ASSERT_EQUAL_UINT16(r1, peerOf(A.rs, B.st)->to.hash[0]);
    net.lose = [](int s, int d, const Bytes &b) { Mc5Frame f; return s == 0 && d == 1 && mc5Decode(b.data(), b.size(), f) == 0 && f.targeted; };
    for (int round = 0; round < 2; round++)
    {
        const uint32_t id = A.send(B.call, "lost");
        net.run();
        A.resend(id, 1);
        net.run();
    }
    Mc5RouteView v;
    TEST_ASSERT_TRUE(view(A.rs, B.st, net.now, v) && v.paused);
    net.lose = [](int s, int d, const Bytes &) { return (s == 0 && d == 1) || (s == 1); };   // R1 is gone now: the flood goes over R3
    const uint32_t id = A.send(B.call, "flood");   // flooded (pause): B's ACK is a flooded path ACK and finds the other way
    net.run();
    TEST_ASSERT_TRUE(A.acked.count(id & 0x3FF));
    TEST_ASSERT_EQUAL_UINT16(r3, peerOf(A.rs, B.st)->to.hash[0]);
    TEST_ASSERT_TRUE(view(A.rs, B.st, net.now, v) && !v.paused && v.fails == 0);   // cleared at once
    const size_t mark = net.log.size();
    const uint32_t id2 = A.send(B.call, "targeted");
    net.run();
    for (auto &r : logOf(net, id2, mark))
        TEST_ASSERT_TRUE(r.targeted);
    TEST_ASSERT_TRUE(A.acked.count(id2 & 0x3FF));
    TEST_ASSERT_TRUE(net.once());
}

static void test_never_changed_classes_in_the_simulation(void)
{
    Net *np = chain(2);
    Net &net = *np;
    Node &A = *net.n[0], &B = *net.n[3];
    A.send(B.call, "one");
    net.run();
    A.send(B.call, "two");
    net.run();
    struct { const char *dest, *text; uint8_t type; } c[] = {
        {"SIMD-1", "[EMCOM] help", MC5_TEXT},
        {"SIMD-1", "[EMCOM!] help now", MC5_TEXT},
        {"SIMD-1", "(1/2) part one", MC5_TEXT_PART},
    };
    for (auto &x : c)
    {
        const size_t mark = net.log.size();
        const uint32_t id = A.send(x.dest, x.text);
        net.run();
        std::vector<TxRec> l = logOf(net, id, mark);
        TEST_ASSERT_TRUE_MESSAGE(!l.empty(), x.text);
        for (auto &r : l)
            TEST_ASSERT_TRUE_MESSAGE(!r.targeted && r.type == x.type, x.text);
    }
    const size_t mark = net.log.size();
    const uint32_t g = A.send("9999", "to the group", false);
    net.run();
    for (auto &r : logOf(net, g, mark))
        TEST_ASSERT_TRUE(!r.targeted && r.type == MC5_TEXT);
    TEST_ASSERT_TRUE(net.once());
    delete np;
}

static void test_mesh_off_and_disabled_relays(void)
{
    // R2 with --mesh off: the flood stops there, nothing is stored
    Net *np = chain(2);
    Net &net = *np;
    Node &A = *net.n[0], &R2 = *net.n[2], &B = *net.n[3];
    A.send(B.call, "one");
    net.run();
    A.send(B.call, "two");
    net.run();
    R2.mesh = false;
    const uint32_t relayed = R2.rs.st.relayed;
    const uint32_t id = A.send(B.call, "targeted");   // R2 is on the path but does not relay
    net.run();
    TEST_ASSERT_EQUAL_INT(0, R2.txCount(id));
    TEST_ASSERT_EQUAL_UINT32(relayed, R2.rs.st.relayed);
    TEST_ASSERT_EQUAL_INT(2, (int)B.shown.size());
    R2.mesh = true;
    R2.enabled = false;   // not enabled: foreign frames are still handed on, with the whole raw path
    const uint32_t id2 = A.send(B.call, "again");
    net.run();
    TEST_ASSERT_EQUAL_INT(3, (int)B.shown.size());
    TEST_ASSERT_EQUAL_INT(1, R2.txCount(id2));
    delete np;
    // A not enabled: its own frames go out as before (flooded), B shows them once
    Net *mp = chain(2);
    Net &m2 = *mp;
    Node &A2 = *m2.n[0], &B2 = *m2.n[3];
    A2.send(B2.call, "one");
    m2.run();
    A2.send(B2.call, "two");
    m2.run();
    A2.enabled = false;
    const size_t mark = m2.log.size();
    const uint32_t id3 = A2.send(B2.call, "flood");
    m2.run();
    for (auto &r : logOf(m2, id3, mark))
        TEST_ASSERT_FALSE(r.targeted);
    TEST_ASSERT_EQUAL_INT(3, (int)B2.shown.size());
    TEST_ASSERT_TRUE(m2.once());
    delete mp;
}

#ifndef OLD_LOGIC
// ---- clock, waits, paths, foreign type 6 --------------------------------------------------------------------------------------

static const uint32_t DAY = 24u * 3600000u;

// a path ACK from `p` for the counter `ack` with the path {h}: true when it was believed (the path {h} is the path to p now)
static bool believes(St &t, const Mc5Station &p, unsigned ack, uint16_t h)
{
    Fr a;
    fill(a, MC5_T_PATH_ACK, p, OWN, 0x30000u + h, Hs{}, 3, false, Hs{h}, ack);
    t.rx(a);
    Mc5RoutePeer *q = peerOf(t.s, p);
    return q && q->to.count == 1 && q->to.hash[0] == h;
}

// a plain ACK from `p`, flooded or targeted (it found its way back)
static void ackOf(St &t, const Mc5Station &p, unsigned ack, bool targeted = false)
{
    Fr a;
    fill(a, MC5_TEXT_ACK, p, OWN, 0x30100u + ack, targeted ? Hs{4} : Hs{}, targeted ? 0 : 3, targeted, Hs(), ack);
    t.rx(a);
}

// Item 6: the clock of one task is a few ms behind the one that stamped an entry; ages are right over the whole range; nothing old stays.
static void test_clock_guard_and_the_whole_range(void)
{
    uint8_t body[MC5_TEXT_MAX];
    bool ch;
    {
        St t;
        Fr w, f, x, c;
        learnPath(t, PA, Hs{4});
        sendOwn(t, 0x20005, w, body, nullptr, PB, 1);
        fill(f, MC5_TEXT, PA, PZ, 0x50001, Hs{0x77}, 6, false);
        t.rx(f);
        t.now -= 5;   // all of it is stamped 5 ms ahead of this clock
        sendOwn(t, 0x20006, x, body, &ch);
        TEST_ASSERT_TRUE(ch);   // the path
        fill(c, MC5_TEXT, PA, PZ, 0x50001, Hs{0x77}, 5, false);
        TEST_ASSERT_TRUE(t.copy(c, body));   // the carry entry
        TEST_ASSERT_TRUE(believes(t, PB, 5, 0x61));   // the wait
        failOnce(t, 0x20007);
        failOnce(t, 0x20008);
        t.now -= 5;
        Mc5RouteView v;
        TEST_ASSERT_TRUE(view(t.s, PA, t.now, v) && v.paused);   // the pause
        Fr y;
        sendOwn(t, 0x20009, y, body, &ch);
        TEST_ASSERT_FALSE(ch);
    }
    for (uint32_t gap : {30u * DAY, 48u * DAY})   // more than 24.8 days, less than 49.7
    {
        St t;
        Fr w, f, x, c, pz;
        learnPath(t, PA, Hs{4});
        sendOwn(t, 0x20005, w, body, nullptr, PB, 1);
        fill(f, MC5_TEXT, PA, PZ, 0x50001, Hs{0x77}, 6, false);
        t.rx(f);
        fill(pz, MC5_TEXT, PZ, OWN, 0x20001, Hs{}, 3, false);
        t.rx(pz);
        t.now += gap;
        sendOwn(t, 0x20006, x, body, &ch);
        TEST_ASSERT_FALSE(ch);   // the path ran out
        fill(c, MC5_TEXT, PA, PZ, 0x50001, Hs{0x77}, 5, false);
        TEST_ASSERT_FALSE(t.copy(c, body));   // the carry entry too
        TEST_ASSERT_FALSE(believes(t, PB, 5, 0x61));   // the wait too
        TEST_ASSERT_NULL(peerOf(t.s, PZ));   // and a peer that was silent for days
        TEST_ASSERT_EQUAL_INT(1, waits(t.s));   // only the message just sent
    }
    // path, failures and pause run out together: the same path again starts with no failure
    St u;
    learnPath(u, PA, Hs{4});
    failOnce(u, 0x20020);
    failOnce(u, 0x20021);
    u.now += 49 * 3600000u;
    learnPath(u, PA, Hs{4});
    Mc5RouteView v;
    TEST_ASSERT_TRUE(view(u.s, PA, u.now, v) && v.known && !v.paused && v.fails == 0);
}

// Item 7: every own message to a station with an ACK request gets a wait; only its ACK (same station, same counter) clears it.
static void test_every_own_message_gets_a_wait_and_only_its_ack_clears_it(void)
{
    St t;
    uint8_t body[MC5_TEXT_MAX];
    Fr m1, m2, m3, n1, n2, n3;
    sendOwn(t, 0x20005, m1, body);
    TEST_ASSERT_EQUAL_INT(1, waits(t.s));
    sendOwn(t, 0x20006, m2, body, nullptr, PA, 1);   // EMCOM: floods, but its ACK is still waited for
    fill(m3, MC5_TEXT, OWN, PB, 0x20007, Hs{}, 7, false);
    m3.f.textKind = 2;
    t.copy(m3, body);
    TEST_ASSERT_EQUAL_INT(3, waits(t.s));
    fill(n1, MC5_TEXT, OWN, PA, 0x20008, Hs{}, 7, false);   // no ACK request, group, the module is off: no wait
    n1.f.ackRequest = false;
    t.copy(n1, body);
    fill(n2, MC5_TEXT, OWN, PA, 0x20009, Hs{}, 7, false);
    n2.f.destKind = MC5_TO_GROUP, n2.f.destGroup = 9999;
    t.copy(n2, body);
    fill(n3, MC5_TEXT, OWN, PA, 0x2000A, Hs{}, 7, false);
    t.copy(n3, body, false);
    TEST_ASSERT_EQUAL_INT(3, waits(t.s));
    ackOf(t, PA, 9);   // another counter, another station: nothing is cleared, nothing believed
    ackOf(t, PB, 5);
    TEST_ASSERT_FALSE(believes(t, PA, 9, 0x61));
    TEST_ASSERT_FALSE(believes(t, PB, 5, 0x62));
    TEST_ASSERT_EQUAL_INT(3, waits(t.s));
    ackOf(t, PA, 5);   // a plain ACK: the wait stays for the path ACK, which ends it
    TEST_ASSERT_EQUAL_INT(3, waits(t.s));
    TEST_ASSERT_TRUE(believes(t, PA, 5, 0x65));
    TEST_ASSERT_EQUAL_INT(2, waits(t.s));
    TEST_ASSERT_TRUE(believes(t, PA, 6, 0x63));   // the type 16 of the EMCOM message
    TEST_ASSERT_TRUE(believes(t, PB, 7, 0x64));
    TEST_ASSERT_EQUAL_INT(0, waits(t.s));
}

// Item 7: a path ACK is believed when an own message waits for it: station and counter match, not older than 10 minutes, not answered yet.
static void test_a_path_ack_is_believed_only_for_a_waiting_message(void)
{
    St t;
    uint8_t body[MC5_TEXT_MAX];
    Fr m;
    sendOwn(t, 0x20005, m, body, nullptr, PA, 1);
    TEST_ASSERT_FALSE(believes(t, PA, 6, 0x61));   // another counter
    TEST_ASSERT_FALSE(believes(t, PB, 5, 0x62));   // another station
    TEST_ASSERT_EQUAL_INT(0, peers(t.s));
    TEST_ASSERT_TRUE(believes(t, PA, 5, 0x63));
    TEST_ASSERT_FALSE(believes(t, PA, 5, 0x64));   // answered: the second copy is not read
    TEST_ASSERT_EQUAL_UINT16(0x63, peerOf(t.s, PA)->to.hash[0]);
    sendOwn(t, 0x20006, m, body, nullptr, PA, 1);
    ackOf(t, PA, 6);   // the plain form came first (through a relay that listens for MeshCom 4): the path ACK still teaches, once
    TEST_ASSERT_TRUE(believes(t, PA, 6, 0x65));
    TEST_ASSERT_FALSE(believes(t, PA, 6, 0x68));
    sendOwn(t, 0x20007, m, body, nullptr, PA, 1);
    t.now += MC5_ROUTE_WAIT_MS - 1;
    TEST_ASSERT_TRUE(believes(t, PA, 7, 0x66));
    sendOwn(t, 0x20008, m, body, nullptr, PA, 1);
    t.now += MC5_ROUTE_WAIT_MS;
    TEST_ASSERT_FALSE(believes(t, PA, 8, 0x67));   // too late
    TEST_ASSERT_EQUAL_INT(0, waits(t.s));
}

// Item 7: the table of 8 waits: the oldest by time goes, not the one in slot 0 or the newest.
static void test_full_wait_table_drops_the_oldest_by_time(void)
{
    St t;
    uint8_t body[MC5_TEXT_MAX];
    Fr m;
    for (uint32_t i = 0; i < MC5_ROUTE_WAITS; i++)
    {
        sendOwn(t, 0x20010 + i, m, body, nullptr, PA, 1);
        t.now += 1000;
    }
    ackOf(t, PA, 0x10);   // slot 0 is free
    sendOwn(t, 0x20018, m, body, nullptr, PA, 1);   // the newest sits in slot 0
    t.now += 1000;
    sendOwn(t, 0x20019, m, body, nullptr, PA, 1);   // full: 0x11 goes
    TEST_ASSERT_FALSE(believes(t, PA, 0x11, 0x61));
    TEST_ASSERT_TRUE(believes(t, PA, 0x18, 0x62));
    TEST_ASSERT_TRUE(believes(t, PA, 0x19, 0x63));
    TEST_ASSERT_TRUE(believes(t, PA, 0x12, 0x64));
    TEST_ASSERT_TRUE(believes(t, PA, 0x17, 0x65));
}

// Item 7: a repeat of a targeted attempt counts one failure; messages in flight to one station count each on their own; ACK clears only
// for a targeted attempt; a repeat of anything else is no failure.
static void test_wait_failures_each_message_on_its_own(void)
{
    uint8_t body[MC5_TEXT_MAX];
    bool ch;
    Mc5RouteView v;
    Fr x;
    {
        St t;
        learnPath(t, PA, Hs{4});
        sendOwn(t, 0x20005, x, body, &ch);
        sendOwn(t, 0x20006, x, body, &ch);
        repeatOf(t, 0x20005);
        TEST_ASSERT_TRUE(view(t.s, PA, t.now, v) && v.fails == 1 && !v.paused);
        repeatOf(t, 0x20005, PA, 2);   // the second repeat of the same message: no second failure
        TEST_ASSERT_TRUE(view(t.s, PA, t.now, v) && v.fails == 1);
        repeatOf(t, 0x20006);
        TEST_ASSERT_TRUE(view(t.s, PA, t.now, v) && v.fails == 2 && v.paused);
    }
    {
        St t;   // a flooded first attempt: its repeats are no failure
        learnPath(t, PA, Hs{4});
        sendOwn(t, 0x20005, x, body, &ch, PA, 1);
        TEST_ASSERT_FALSE(ch);
        repeatOf(t, 0x20005);
        repeatOf(t, 0x20005, PA, 2);
        TEST_ASSERT_TRUE(view(t.s, PA, t.now, v) && v.fails == 0);
    }
    {
        St t;   // a repeat of a message that is not in the list, a repeat after the ACK: no failure
        learnPath(t, PA, Hs{4});
        repeatOf(t, 0x20009);
        sendOwn(t, 0x2000A, x, body, &ch);
        ackOf(t, PA, 0xA, true);
        repeatOf(t, 0x2000A);
        TEST_ASSERT_TRUE(view(t.s, PA, t.now, v) && v.fails == 0);
    }
    {
        St t;   // the ACK of a flooded attempt clears no failure, the ACK of a targeted attempt does
        learnPath(t, PA, Hs{4});
        failOnce(t, 0x20020);
        sendOwn(t, 0x20021, x, body, &ch, PA, 1);
        ackOf(t, PA, 0x21);
        TEST_ASSERT_TRUE(view(t.s, PA, t.now, v) && v.fails == 1);
        sendOwn(t, 0x20022, x, body, &ch);
        TEST_ASSERT_TRUE(ch);
        ackOf(t, PA, 0x22, true);
        TEST_ASSERT_TRUE(view(t.s, PA, t.now, v) && v.fails == 0);
    }
    {
        St t;   // mc5RouteDropped(): the own copy was not sent, the attempt does not count
        learnPath(t, PA, Hs{4});
        sendOwn(t, 0x20023, x, body, &ch);
        TEST_ASSERT_EQUAL_INT(1, waits(t.s));
        t.dropped(0x20023);
        TEST_ASSERT_EQUAL_INT(0, waits(t.s));
        repeatOf(t, 0x20023);
        TEST_ASSERT_TRUE(view(t.s, PA, t.now, v) && v.fails == 0);
    }
}

// Item 8: a path with the own hash or one hash twice is not learned: body paths of types 16 and 17, and the path a message came.
static void test_paths_with_own_hash_or_a_hash_twice_are_not_learned(void)
{
    const uint16_t me = H(OWN);
    uint8_t body[MC5_TEXT_MAX];
    const Hs bad[] = {Hs{me}, Hs{4, me}, Hs{4, 5, 4}, Hs{4, 4}};
    for (const Hs &b : bad)
    {
        St t;
        Fr m, a, u;
        Mc5RouteView v;
        sendOwn(t, 0x20005, m, body, nullptr, PA, 1);
        fill(a, MC5_T_PATH_ACK, PA, OWN, 0x30001, Hs{}, 3, false, b, 5);
        t.rx(a);
        TEST_ASSERT_TRUE(!view(t.s, PA, t.now, v) || !v.known);
        fill(u, MC5_T_TEXT_PATH, PA, OWN, 0x20001, Hs{}, 3, false, b);
        t.rx(u);
        TEST_ASSERT_TRUE(view(t.s, PA, t.now, v) && !v.known);
    }
    St t;
    Fr m, a;
    Mc5RouteView v;
    sendOwn(t, 0x20005, m, body, nullptr, PA, 1);
    fill(a, MC5_T_PATH_ACK, PA, OWN, 0x30001, Hs{}, 3, false, Hs{4, 5}, 5);
    t.rx(a);
    TEST_ASSERT_TRUE(view(t.s, PA, t.now, v) && v.known && v.relays == 2);
    // the path a message came: an ACK for it goes plain
    const Hs badFrom[] = {Hs{1, me}, Hs{1, 1}};
    uint32_t id = 0x20040;
    for (const Hs &b : badFrom)
    {
        St u;
        Fr f, ack;
        fill(f, MC5_TEXT, PA, OWN, id, b, 3, false);
        u.rx(f);
        fill(ack, MC5_TEXT_ACK, OWN, PA, 0x40001, Hs{}, 7, false, Hs(), (unsigned)(id & 0x3FF));
        TEST_ASSERT_FALSE(u.copy(ack, body));
        id++;
    }
    // a targeted frame heard before the end of its path: only the relays passed are the path back
    for (uint8_t hop = 0; hop <= 2; hop++)
    {
        St u;
        Fr f;
        fill(f, MC5_TEXT, PA, OWN, 0x20050, Hs{1, 2}, hop, true);
        u.rx(f);
        TEST_ASSERT_EQUAL_UINT8(2 - hop, peerOf(u.s, PA)->from.count);
    }
}

// Item 9: a text "(1/2) ..." becomes type 6 on the MeshCom 4 way: the carry entry goes, the id is recorded, the frame stays.
static void test_foreign_type_6_frees_its_carry_entry(void)
{
    St t;
    const uint16_t me = H(OWN);
    uint8_t body[MC5_TEXT_MAX];
    Fr a, c, ref;
    fill(a, MC5_TEXT, PA, PZ, 0x5009, Hs{me}, 1, true);
    TEST_ASSERT_EQUAL_INT(MC5_RR_FORWARD, t.rx(a));
    fill(c, MC5_TEXT, PA, PZ, 0x5009, Hs{}, 0, false);
    c.f.type = MC5_TEXT_PART, c.f.part = 1, c.f.total = 2;
    ref.f = c.f;
    TEST_ASSERT_FALSE(t.copy(c, body));
    TEST_ASSERT_EQUAL_INT(0, memcmp(&ref.f, &c.f, sizeof ref.f));
    TEST_ASSERT_EQUAL_INT(0, carries(t.s));
    TEST_ASSERT_EQUAL_INT(MC5_RR_SILENT, t.rx(a));   // recorded as forwarded
    Fr b, c2;
    fill(b, MC5_TEXT, PA, PZ, 0x500A, Hs{0x77}, 5, false);
    t.rx(b);
    TEST_ASSERT_EQUAL_INT(1, carries(t.s));
    fill(c2, MC5_TEXT, PA, PZ, 0x500A, Hs{0x77}, 4, false);
    c2.f.type = MC5_TEXT_PART, c2.f.part = 1, c2.f.total = 2;
    TEST_ASSERT_FALSE(t.copy(c2, body));
    TEST_ASSERT_EQUAL_INT(0, carries(t.s));
    Fr o;   // an own part is not its business
    fill(o, MC5_TEXT, OWN, PZ, 0x500B, Hs{}, 7, false);
    o.f.type = MC5_TEXT_PART, o.f.part = 1, o.f.total = 2;
    TEST_ASSERT_FALSE(t.copy(o, body));
    TEST_ASSERT_EQUAL_INT(0, waits(t.s));
}
#endif

// ---- simulation: queues, dropped relays, full tables, gateways, restarts, forged ACKs ------------------------------------------

// every frame of the log from `from` that is targeted has the whole path of the chain: never a targeted frame on a wrong path
static void checkTargetedPaths(Net &net, size_t from, int relays)
{
    const Hs ok = hashesOf(net, 1, relays);
    for (size_t i = from; i < net.log.size(); i++)
    {
        const TxRec &r = net.log[i];
        if (!r.targeted)
            continue;
        Mc5Frame f;
        TEST_ASSERT_EQUAL_INT(0, mc5Decode(r.b.data(), r.b.size(), f));
        TEST_ASSERT_EQUAL_INT(relays, f.relayCount);
        for (int k = 0; k < relays; k++)
            TEST_ASSERT_TRUE(f.relay[k] == ok[0] || f.relay[k] == ok[(size_t)relays - 1]);
        TEST_ASSERT_TRUE(f.relay[0] != f.relay[relays - 1]);
    }
}

// Item 1 in the simulation: a sender that restarted and floods learns the path with its first message; B answers a flooded message with
// a path ACK also when it has a usable way to the sender.
static void test_a_restarted_sender_learns_the_path_again_with_one_message(void)
{
    Net *np = chain(2);
    Net &net = *np;
    Node &A = *net.n[0], &B = *net.n[3];
    for (int i = 0; i < 3; i++)
    {
        A.send(B.call, "m");
        net.run();
    }
    A.restart();
    int flooded = 0;
    for (int i = 0; i < 20; i++)
    {
        const size_t mark = net.log.size();
        const uint32_t id = A.send(B.call, "n" + std::to_string(i));
        net.run();
        flooded += !logOf(net, id, mark)[0].targeted;
        TEST_ASSERT_TRUE(A.acked.count(id & 0x3FF));
    }
    TEST_ASSERT_EQUAL_INT(1, flooded);
    TEST_ASSERT_TRUE(net.once());
    delete np;
}

static void test_a_and_b_restarted(void)
{
    Net *np = chain(2);
    Net &net = *np;
    Node &A = *net.n[0], &B = *net.n[3];
    for (int i = 0; i < 3; i++)
    {
        A.send(B.call, "m");
        net.run();
    }
    A.restart();
    B.restart();
    int flooded = 0;
    for (int i = 0; i < 10; i++)
    {
        const size_t mark = net.log.size();
        const uint32_t id = A.send(B.call, "n" + std::to_string(i));
        net.run();
        flooded += !logOf(net, id, mark)[0].targeted;
        TEST_ASSERT_TRUE(A.acked.count(id & 0x3FF));
    }
    TEST_ASSERT_TRUE(flooded <= 2);
    TEST_ASSERT_TRUE(net.once());
    delete np;
}

// Item 3 in the simulation: relays with a queue. R2 hears A directly and transmits after R1, every node once per id, B shows once.
static void test_relays_with_a_queue_transmit_once_and_in_turn(void)
{
    const int delays[][2] = {{0, 0}, {3, 0}, {0, 3}, {5, 2}, {2, 5}, {9, 9}};
    for (auto &d : delays)
        for (int resolved = 0; resolved < 2; resolved++)
        {
            char msg[64];
            snprintf(msg, sizeof msg, "delays %d %d resolved %d", d[0], d[1], resolved);
            Net *np = chain(2, !resolved);
            Net &net = *np;
            Node &A = *net.n[0], &R1 = *net.n[1], &R2 = *net.n[2], &B = *net.n[3];
            A.send(B.call, "learn");
            net.run();
            net.link[0][2] = true;   // R2 hears A directly, before R1 has transmitted
            R1.relayDelay = d[0], R2.relayDelay = d[1];
            const size_t mark = net.log.size();
            std::vector<uint32_t> ids;
            for (int i = 0; i < 3; i++)
                ids.push_back(A.send(B.call, "queued " + std::to_string(i)));   // three before the first goes out
            net.run();
            for (uint32_t id : ids)
            {
                TEST_ASSERT_EQUAL_INT_MESSAGE(1, R1.txCount(id), msg);
                TEST_ASSERT_EQUAL_INT_MESSAGE(1, R2.txCount(id), msg);
                TEST_ASSERT_TRUE_MESSAGE(A.acked.count(id & 0x3FF), msg);
            }
            TEST_ASSERT_EQUAL_INT_MESSAGE(4, (int)B.shown.size(), msg);
            TEST_ASSERT_TRUE_MESSAGE(net.once(), msg);
            TEST_ASSERT_EQUAL_INT_MESSAGE(0, carries(R1.rs) + carries(R2.rs), msg);
            checkTargetedPaths(net, mark, 2);
            // the same frames again (a copy heard twice): nobody transmits a second time
            for (size_t i = mark; i < net.log.size() && i < mark + 30; i++)
                net.air.push_back(std::make_pair(net.log[i].node, net.log[i].b));
            net.run();
            TEST_ASSERT_TRUE_MESSAGE(net.once(), msg);
            TEST_ASSERT_EQUAL_INT_MESSAGE(4, (int)B.shown.size(), msg);
            delete np;
        }
}

// Item 3 in the simulation: a relay that is dropped before it goes out (mc5RouteDropped) takes its entry and "forwarded" back: the same
// frame, heard again, is forwarded once.
static void test_a_suppressed_relay_takes_back_its_entry(void)
{
    for (int delay = 0; delay <= 4; delay += 4)   // dropped at once, and after a queue
    {
        Net *np = chain(2);
        Net &net = *np;
        Node &A = *net.n[0], &R1 = *net.n[1], &B = *net.n[3];
        A.send(B.call, "one");
        net.run();
        A.send(B.call, "two");
        net.run();
        R1.relayDelay = delay;
        R1.suppress = [](uint32_t) { return true; };
        const size_t mark = net.log.size();
        const uint32_t id = A.send(B.call, "targeted but dropped");
        net.run();
        TEST_ASSERT_EQUAL_INT(0, R1.txCount(id));
        TEST_ASSERT_EQUAL_INT(0, carries(R1.rs));
        TEST_ASSERT_EQUAL_INT(2, (int)B.shown.size());
        R1.suppress = nullptr;
        R1.relayDelay = 0;
        net.air.push_back(std::make_pair(0, logOf(net, id, mark)[0].b));   // the frame is heard again
        net.run();
        TEST_ASSERT_EQUAL_INT(1, R1.txCount(id));
        TEST_ASSERT_EQUAL_INT(3, (int)B.shown.size());
        net.air.push_back(std::make_pair(0, logOf(net, id, mark)[0].b));   // and again: once
        net.run();
        TEST_ASSERT_EQUAL_INT(1, R1.txCount(id));
        TEST_ASSERT_EQUAL_INT(3, (int)B.shown.size());
        TEST_ASSERT_TRUE(net.once());
        delete np;
    }
    // a flooded relay that is dropped: nothing stays in the table
    Net *mp = chain(2);
    Net &m2 = *mp;
    m2.n[1]->suppress = [](uint32_t) { return true; };
    m2.n[0]->send(m2.n[3]->call, "flooded and dropped");
    m2.run();
    TEST_ASSERT_EQUAL_INT(0, carries(m2.n[1]->rs));
    TEST_ASSERT_EQUAL_INT(0, m2.n[1]->txCount(m2.log[0].id));
    delete mp;
}

// Item 3 in the simulation: the carry table of a relay is full (a queue of 12 frames): the oldest go, every message is still delivered once and
// no targeted frame has a wrong path.
static void test_a_full_carry_table_loses_nothing_and_misroutes_nothing(void)
{
    for (int resolved = 0; resolved < 2; resolved++)
    {
        Net *np = chain(2, !resolved);
        Net &net = *np;
        Node &A = *net.n[0], &R1 = *net.n[1], &B = *net.n[3];
        R1.relayDelay = 30;
        for (int phase = 0; phase < 3; phase++)   // flooded, then the path is known: targeted
        {
            if (phase == 1)
            {
                A.send(B.call, "learn");
                net.run();
            }
            const size_t mark = net.log.size();
            const size_t shown = B.shown.size();
            std::vector<uint32_t> ids;
            for (int i = 0; i < 12; i++)
                ids.push_back(A.send(B.call, "burst " + std::to_string(phase) + "/" + std::to_string(i)));
            net.run();
            TEST_ASSERT_EQUAL_INT(12, (int)(B.shown.size() - shown));
            for (uint32_t id : ids)
                TEST_ASSERT_TRUE(A.acked.count(id & 0x3FF));
            TEST_ASSERT_TRUE(net.once());
            TEST_ASSERT_EQUAL_INT(0, carries(R1.rs));
            if (phase > 0)
                checkTargetedPaths(net, mark, 2);
        }
        delete np;
    }
}

// Item 5 in the simulation: an online gateway on the path sets the server flag on everything it relays; learning goes on.
static void test_an_online_gateway_on_the_path_does_not_stop_learning(void)
{
    for (int which = 1; which <= 2; which++)
    {
        Net *np = chain(2);
        Net &net = *np;
        Node &A = *net.n[0], &B = *net.n[3];
        net.n[(size_t)which]->gateway = true;
        const uint32_t id1 = A.send(B.call, "first");
        net.run();
        TEST_ASSERT_TRUE(A.acked.count(id1 & 0x3FF));
        Mc5RouteView v;
        TEST_ASSERT_TRUE(view(A.rs, B.st, net.now, v) && v.known && v.relays == 2);
        const size_t mark = net.log.size();
        for (int i = 0; i < 4; i++)
        {
            const uint32_t id = A.send(B.call, "next " + std::to_string(i));
            net.run();
            TEST_ASSERT_TRUE(A.acked.count(id & 0x3FF));
        }
        for (size_t i = mark; i < net.log.size(); i++)
            if (net.log[i].type == MC5_TEXT || net.log[i].type == MC5_T_TEXT_PATH)
                TEST_ASSERT_TRUE(net.log[i].targeted);
        TEST_ASSERT_EQUAL_INT(5, (int)B.shown.size());
        TEST_ASSERT_TRUE(net.once());
        delete np;
    }
}

#ifndef OLD_LOGIC
// Item 7 in the simulation: an ACK with a wrong number, a path ACK with a wrong number and another path: nothing is cleared, nothing learned.
static void test_forged_acks_with_a_wrong_number_teach_and_clear_nothing(void)
{
    Net *np = chain(2);
    Net &net = *np;
    Node &A = *net.n[0], &B = *net.n[3];
    A.send(B.call, "one");
    net.run();
    A.send(B.call, "two");
    net.run();
    net.lose = [](int s, int, const Bytes &) { return s == 3; };   // B's ACKs are lost: A waits
    const uint32_t id = A.send(B.call, "three");
    net.run();
    TEST_ASSERT_FALSE(A.acked.count(id & 0x3FF));
    TEST_ASSERT_EQUAL_INT(2, waits(A.rs));   // "two" got a plain targeted ACK, its entry runs out
    net.lose = nullptr;
    const Mc5Station &b = B.st;
    for (int kind = 0; kind < 2; kind++)
    {
        Fr x;
        fill(x, kind ? MC5_T_PATH_ACK : MC5_TEXT_ACK, b, A.st, 0x7F0000u + (uint32_t)kind, Hs{}, 7, false, Hs{0x1234}, (id & 0x3FF) + 1);
        uint8_t out[255];
        const int n = mc5Encode(x.f, out, sizeof out);
        TEST_ASSERT_TRUE(n > 0);
        net.air.push_back(std::make_pair(3, Bytes(out, out + n)));
    }
    net.run();
    TEST_ASSERT_EQUAL_INT(2, waits(A.rs));
    Mc5RouteView v;
    TEST_ASSERT_TRUE(view(A.rs, B.st, net.now, v) && v.known && v.relays == 2 && v.fails == 0);
    TEST_ASSERT_TRUE(peerOf(A.rs, B.st)->to.hash[0] != 0x1234);
    A.resend(id, 1);   // the real ACK comes
    net.run();
    TEST_ASSERT_TRUE(A.acked.count(id & 0x3FF));
    TEST_ASSERT_EQUAL_INT(1, waits(A.rs));
    TEST_ASSERT_TRUE(net.once());
    delete np;
}

#endif

// Random nets, queues, losses, repeats and restarts: every node transmits every id at most once, every message is shown at most once.
static void test_random_nets_transmit_every_id_at_most_once(void)
{
    Rng r{0xBADC0DE};
    for (int round = 0; round < 60; round++)
    {
        Rng lr{r.next() | 1};
        Net net;
        const int nodes = 4 + (int)r.below(3);
        for (int i = 0; i < nodes; i++)
            net.add(nm(i));
        net.unresolved = r.below(2) == 0;
        for (int i = 0; i + 1 < nodes; i++)
            net.both(i, i + 1);
        for (int k = 0; k < nodes; k++)
        {
            const int a = (int)r.below((uint32_t)nodes), b = (int)r.below((uint32_t)nodes);
            if (a != b)
                net.both(a, b);
        }
        net.finish();
        for (Node *x : net.n)
        {
            x->relayDelay = (int)r.below(5);
            x->gateway = r.below(5) == 0;
        }
        const uint32_t loss = r.below(4) ? 0 : 15;
        net.lose = [loss, &lr](int, int, const Bytes &) { return loss && lr.below(100) < loss; };
        std::vector<uint32_t> sent;
        for (int m = 0; m < 24; m++)
        {
            Node &a = *net.n[r.below((uint32_t)nodes)];
            Node &b = *net.n[(size_t)((a.idx + 1 + (int)r.below((uint32_t)nodes - 1)) % nodes)];
            const uint32_t id = a.send(b.call, "r" + std::to_string(round) + "." + std::to_string(m));
            if (r.below(3) == 0)
                a.resend(id, (uint8_t)(1 + r.below(2)));
            if (r.below(12) == 0)
                net.n[r.below((uint32_t)nodes)]->restart();
            if (r.below(8) == 0)
                net.now += 20 * 60000u;
            net.run();
            if (r.below(5) == 0)
                a.resend(id, 3);
            net.run();
            TEST_ASSERT_TRUE_MESSAGE(net.once(), "a node transmitted an id twice");
        }
        for (Node *x : net.n)
        {
            std::set<uint32_t> cores;
            for (auto &s : x->shown)
                TEST_ASSERT_TRUE_MESSAGE(cores.insert(pnRetryCore(s.id)).second, "a message shown twice");
        }
    }
}

// ---- random and damaged frames ----------------------------------------------------------------------------------------------

static void checkForward(const Mc5Frame &f, uint16_t me, Mc5RouteVerdict v)
{
    if (v != MC5_RR_FORWARD)
        return;
    TEST_ASSERT_TRUE(mc5RouteHandles(f));
    TEST_ASSERT_TRUE(f.targeted);
    TEST_ASSERT_TRUE(f.hop > 0 && f.hop <= f.relayCount && f.relayCount <= MC5_RELAYS_MAX);
    TEST_ASSERT_EQUAL_UINT16(me, f.relay[f.relayCount - f.hop]);
}

static void test_random_and_damaged_frames_never_crash_and_never_forward_out_of_turn(void)
{
    const uint16_t me = H(OWN);
    // structure level: random fields, also values the decoder would refuse
    Rng r{0xC0FFEE};
    St t;
    uint8_t body[MC5_TEXT_MAX];
    const Mc5Station pool[] = {OWN, PA, PB, PZ, stn("SIM9", 110)};
    const uint16_t hs[] = {me, 0x1111, 0x2222, H(PA)};
    const uint8_t types[] = {0, 4, 16, 17, 6, 24, 1, 2, 5, 18, 31};
    long forwards = 0;
    for (int it = 0; it < 120000; it++)
    {
        if (it % 5000 == 0)
            memset(&t.s, 0, sizeof t.s);
        Fr x;
        Mc5Frame &f = x.f;
        f.type = types[r.below(sizeof types)];
        const Mc5Station &s = pool[r.below(5)];
        strcpy(f.call, s.call);
        f.ssid = r.below(8) ? s.ssid : (uint8_t)r.below(255);
        f.id = r.below(6) ? 0x20000u + r.below(16) : r.next();
        f.server = r.below(8) == 0, f.track = r.below(8) == 0, f.targeted = r.below(2);
        f.hop = (uint8_t)r.below(r.below(4) ? 10 : 256);
        f.relayCount = (uint8_t)(r.below(6) ? r.below(8) : r.below(256));
        for (int i = 0; i < MC5_RELAYS_MAX; i++)
            f.relay[i] = r.below(2) ? hs[r.below(4)] : (uint16_t)r.next();
        if (!r.below(3) && f.relayCount && f.relayCount <= MC5_RELAYS_MAX)   // aim at the turn rule: own hash at its index
        {
            f.targeted = true;
            f.hop = (uint8_t)(1 + r.below(f.relayCount));
            f.relay[f.relayCount - f.hop] = me;
        }
        f.destKind = (uint8_t)r.below(6);
        f.destSsid = r.below(8) ? 1 : (uint8_t)r.below(255);
        strcpy(f.destName, pool[r.below(5)].call);
        if (!r.below(10))
            f.destName[r.below(16)] = (char)r.next();
        f.ackNo = (uint16_t)r.below(1100);
        f.ackRequest = r.below(2);
        f.textKind = (uint8_t)r.below(4);
        f.prio = (uint8_t)r.below(4);
        f.rej = r.below(2);
        static const uint8_t TX[4] = {'a', 'b', 'c', 'd'};
        f.text = TX, f.textLen = 4;
        if (f.type == 16 || f.type == 17)
        {
            const Mc5Station &to = pool[r.below(5)];
            Hs back;
            for (uint32_t i = 0, n = r.below(r.below(8) ? 9 : 16); i < n; i++)
                back.push_back(hs[r.below(4)]);
            if (f.type == 16)
            {
                Mc5PathAck v = {to, false, (uint16_t)r.below(1000), path(back)};
                const int n = mc5T16Encode(v, x.buf, sizeof x.buf);
                f.text = x.buf, f.textLen = (uint8_t)(n > 0 ? n : 0);
            }
            else
            {
                Mc5TextPath v = {to, true, 0, path(back), TX, 4};
                const int n = mc5T17Encode(v, x.buf, sizeof x.buf);
                f.text = x.buf, f.textLen = (uint8_t)(n > 0 ? n : 0);
            }
            if (!r.below(6) && f.textLen)
                x.buf[r.below(f.textLen)] ^= (uint8_t)(1u << r.below(8));
            if (!r.below(10))
                f.textLen = (uint8_t)r.below(256);
        }
        t.now = r.below(40) ? T0 + r.below(1u << 20) : r.next();   // now and then a jump over the whole range, also backwards
        const Mc5RouteVerdict v = routeRx(t.s, f, OWN, r.below(4) == 0, r.below(8) != 0, t.now);
        checkForward(f, me, v);
        forwards += v == MC5_RR_FORWARD;
        Fr y;
        memcpy(&y.f, &f, sizeof f);
        memcpy(y.buf, x.buf, sizeof y.buf);
        if (f.text == x.buf)
            y.f.text = y.buf;
        if (mc5RoutePlain(y.f) == 0)
        {
            TEST_ASSERT_TRUE(!mc5RouteHandles(y.f) || !y.f.targeted);
            TEST_ASSERT_TRUE(!mc5RouteHandles(y.f) || y.f.relayCount <= MC5_RELAYS_MAX);
        }
        Fr z;
        memcpy(&z.f, &f, sizeof f);
        z.f.type = r.below(2) ? 0 : 4;
        z.f.relayCount = (uint8_t)(r.below(3) ? 0 : z.f.relayCount % 16);
        z.f.targeted = r.below(8) == 0;
        z.f.text = TX, z.f.textLen = 4;
        mc5RouteOnCopy(t.s, z.f, OWN, r.below(4), r.below(4) != 0, t.now, body);
        Mc5RouteView vw;
        mc5RouteList(t.s, (uint8_t)r.below(20), t.now, vw);
        if (!r.below(6))
            routeDropped(t.s, f.id);
        TEST_ASSERT_TRUE(carries(t.s) <= MC5_ROUTE_CARRY);
    }
    TEST_ASSERT_TRUE(forwards > 100);   // the generator does reach the forward case
    // bytes level: real frames of a simulated run, damaged
    Net *np = chain(3);
    Net &net = *np;
    Node &A = *net.n[0], &B = *net.n[4];
    A.send(B.call, "one");
    net.run();
    A.send(B.call, "two");
    net.run();
    A.send(B.call, "three");
    net.run();
    std::vector<Bytes> corpus;
    for (auto &tr : net.log)
        corpus.push_back(tr.b);
    TEST_ASSERT_TRUE(corpus.size() > 20);
    long decoded = 0;
    for (int it = 0; it < 130000; it++)
    {
        Bytes b = corpus[r.below((uint32_t)corpus.size())];
        for (uint32_t k = r.below(4); k--;)
            b[r.below((uint32_t)b.size())] ^= (uint8_t)(1u << r.below(8));
        if (!r.below(6))
            b.resize(r.below((uint32_t)b.size() + 1));
        if (!r.below(20))
            for (uint32_t k = r.below(30); k--;)
                b.push_back((uint8_t)r.next());
        uint8_t *heap = (uint8_t *)malloc(b.size() ? b.size() : 1);   // exact size: ASan sees every overread
        memcpy(heap, b.data(), b.size());
        Mc5Frame f;
        if (mc5Decode(heap, b.size(), f) == 0)
        {
            decoded++;
            t.now = T0 + r.below(1u << 20);
            const Mc5RouteVerdict v = routeRx(t.s, f, B.st, r.below(4) == 0, r.below(8) != 0, t.now);
            checkForward(f, H(B.st), v);
            if (mc5RoutePlain(f) == 0)
            {
                Mc4Env env{nullptr, B.call.c_str(), 0x83};
                Mc4Info info;
                uint8_t o[256];
                mc4FromMc5(f, env, o, 255, info);
                uint8_t body2[MC5_TEXT_MAX];
                mc5RouteOnCopy(t.s, f, B.st, 0, true, t.now, body2);
            }
        }
        free(heap);
    }
    TEST_ASSERT_TRUE(decoded > 1000);
    // pure random bytes
    for (int it = 0; it < 20000; it++)
    {
        const size_t n = r.below(256);
        uint8_t *heap = (uint8_t *)malloc(n ? n : 1);
        for (size_t i = 0; i < n; i++)
            heap[i] = (uint8_t)r.next();
        Mc5Frame f;
        if (mc5Decode(heap, n, f) == 0)
        {
            const Mc5RouteVerdict v = routeRx(t.s, f, OWN, false, true, T0);
            checkForward(f, me, v);
            mc5RoutePlain(f);
        }
        free(heap);
    }
    delete np;
}


int main(int, char **)
{
    UNITY_BEGIN();
#ifdef OLD_LOGIC
    // only what the review items 1 to 5 are about
    RUN_TEST(test_first_copy_counts_and_a_repeat_keeps_the_path);
    RUN_TEST(test_own_ack_is_targeted_only_for_a_targeted_message);
    RUN_TEST(test_server_flag_teaches_and_track_flag_does_not);
    RUN_TEST(test_flooded_and_known_has_no_carry_entry);
    RUN_TEST(test_carry_entry_freed_by_dropped_and_by_time);
    RUN_TEST(test_expired_targeted_entry_is_not_put_on_a_later_frame);
    RUN_TEST(test_full_carry_table_drops_the_oldest_by_time);
    RUN_TEST(test_evicted_targeted_entry_is_not_forwarded_twice);
    RUN_TEST(test_same_path_again_keeps_failures_and_pause);
    RUN_TEST(test_a_restarted_sender_learns_the_path_again_with_one_message);
    RUN_TEST(test_a_suppressed_relay_takes_back_its_entry);
    RUN_TEST(test_an_online_gateway_on_the_path_does_not_stop_learning);
#else
    RUN_TEST(test_first_copy_counts_and_a_repeat_keeps_the_path);
    RUN_TEST(test_type_17_and_16_for_this_node);
    RUN_TEST(test_targeted_attempt_ack_failures_and_pause);
    RUN_TEST(test_life_of_48_hours_is_refreshed_by_an_ack);
    RUN_TEST(test_empty_path_is_a_valid_neighbour);
    RUN_TEST(test_own_ack_is_targeted_only_for_a_targeted_message);
    RUN_TEST(test_store_node_delivery_teaches_no_path);
    RUN_TEST(test_server_flag_teaches_and_track_flag_does_not);
    RUN_TEST(test_17_peers_longest_unused_goes);
    RUN_TEST(test_targeted_turn_rule);
    RUN_TEST(test_flooded_and_known_has_no_carry_entry);
    RUN_TEST(test_flooded_carry_entries);
    RUN_TEST(test_carry_entry_freed_by_dropped_and_by_time);
    RUN_TEST(test_expired_targeted_entry_is_not_put_on_a_later_frame);
    RUN_TEST(test_full_carry_table_drops_the_oldest_by_time);
    RUN_TEST(test_evicted_targeted_entry_is_not_forwarded_twice);
    RUN_TEST(test_other_frames_and_disabled_are_not_changed);
    RUN_TEST(test_plain_form_and_damaged_bodies);
    RUN_TEST(test_same_path_again_keeps_failures_and_pause);
    RUN_TEST(test_clock_guard_and_the_whole_range);
    RUN_TEST(test_every_own_message_gets_a_wait_and_only_its_ack_clears_it);
    RUN_TEST(test_a_path_ack_is_believed_only_for_a_waiting_message);
    RUN_TEST(test_full_wait_table_drops_the_oldest_by_time);
    RUN_TEST(test_wait_failures_each_message_on_its_own);
    RUN_TEST(test_paths_with_own_hash_or_a_hash_twice_are_not_learned);
    RUN_TEST(test_foreign_type_6_frees_its_carry_entry);
    RUN_TEST(test_plain_ack_before_the_path_ack_counts_once_and_the_path_is_learned);
    RUN_TEST(test_chains_of_0_to_7_relays_flooded_then_targeted);
    RUN_TEST(test_r2_hears_a_first_and_transmits_once_after_r1);
    RUN_TEST(test_two_nodes_with_one_hash_transmit_once_each_and_b_shows_once);
    RUN_TEST(test_relay_dead_repeat_floods_and_a_new_path_is_learned);
    RUN_TEST(test_ack_lost_repeat_floods_b_shows_once_and_acks_again);
    RUN_TEST(test_one_way_links_learn_each_direction_separately);
    RUN_TEST(test_b_restarted_floods_a_path_ack_and_a_adds_the_return_path);
    RUN_TEST(test_b_hears_a_directly_and_shows_once);
    RUN_TEST(test_return_path_that_does_not_fit_goes_without_it);
    RUN_TEST(test_always_failing_path_two_failures_then_sixty_minutes_of_flooding);
    RUN_TEST(test_two_failures_then_a_different_path_is_used_at_once);
    RUN_TEST(test_never_changed_classes_in_the_simulation);
    RUN_TEST(test_mesh_off_and_disabled_relays);
    RUN_TEST(test_a_restarted_sender_learns_the_path_again_with_one_message);
    RUN_TEST(test_a_and_b_restarted);
    RUN_TEST(test_relays_with_a_queue_transmit_once_and_in_turn);
    RUN_TEST(test_a_suppressed_relay_takes_back_its_entry);
    RUN_TEST(test_a_full_carry_table_loses_nothing_and_misroutes_nothing);
    RUN_TEST(test_an_online_gateway_on_the_path_does_not_stop_learning);
    RUN_TEST(test_forged_acks_with_a_wrong_number_teach_and_clear_nothing);
    RUN_TEST(test_random_nets_transmit_every_id_at_most_once);
    RUN_TEST(test_random_and_damaged_frames_never_crash_and_never_forward_out_of_turn);
#endif
    return UNITY_END();
}
