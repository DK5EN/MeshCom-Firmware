// MC5-APP-01: relay decision (src/mc5_relay.cpp): flooded and targeted forwarding on small networks, the seen list, own frames,
// hash clashes and 200,000 random frames under ASan/UBSan.
#include <unity.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mc5_body.h"
#include "mc5_relay.h"

void setUp() {}
void tearDown() {}

namespace
{
uint64_t g_rng = 0x2545F4914F6CDD1Dull;
uint32_t rnd()
{
    g_rng ^= g_rng << 13;
    g_rng ^= g_rng >> 7;
    g_rng ^= g_rng << 17;
    return (uint32_t)(g_rng >> 16);
}

Mc5Station st(const char *call, uint8_t ssid)
{
    Mc5Station s;
    memset(&s, 0, sizeof s);
    strcpy(s.call, call);
    s.ssid = ssid;
    return s;
}
uint16_t hashOf(const Mc5Station &s) { return mc5CallHash(s.call, s.ssid, 0); }

// A frame from DL1ABC-1 of the given type; body = destination station (types 16, 17, 19, 20, 21) or empty.
struct Body { uint8_t b[16]; uint8_t n; };
Body bodyTo(const Mc5Station &to)
{
    Body r;
    memset(&r, 0, sizeof r);
    Mc5Writer w(r.b, sizeof r.b);
    w.station(to);
    r.n = (uint8_t)(strlen(to.call) + 1);
    return r;
}
Mc5Frame mk(uint8_t type, uint32_t id, const Body *b)
{
    Mc5Frame f;
    memset(&f, 0, sizeof f);
    f.type = type;
    strcpy(f.call, "DL1ABC");
    f.ssid = 1;
    f.id = id;
    f.hop = 3;
    if (b)
    {
        f.text = b->b;
        f.textLen = b->n;
    }
    return f;
}
}

static void test_sizes() { printf("sizeof Mc5Seen %u\n", (unsigned)sizeof(Mc5Seen)); TEST_ASSERT_TRUE(sizeof(Mc5Seen) <= 256); }

// ---- networks ----------------------------------------------------------------------------------------------------------
namespace
{
const int NMAX = 17;
struct Net
{
    int n;
    Mc5Station own[NMAX];
    Mc5Seen seen[NMAX];
    bool hears[NMAX][NMAX];   // hears[a][b]: b hears a
    int fwd[NMAX], dlv[NMAX];
    int order[64], nOrder;    // nodes in the order they forwarded
    void init(int count)
    {
        n = count;
        memset(seen, 0, sizeof seen);
        memset(hears, 0, sizeof hears);
        memset(fwd, 0, sizeof fwd);
        memset(dlv, 0, sizeof dlv);
        nOrder = 0;
        for (int i = 0; i < n; i++)
        {
            char c[10];
            snprintf(c, sizeof c, "N%dX", i);
            own[i] = st(c, (uint8_t)(i + 1));
        }
    }
    void line() { for (int i = 0; i + 1 < n; i++) hears[i][i + 1] = hears[i + 1][i] = true; }
    void ring() { line(); hears[0][n - 1] = hears[n - 1][0] = true; }
    void full() { for (int a = 0; a < n; a++) for (int b = 0; b < n; b++) hears[a][b] = a != b; }
    // `from` has sent frame `f`; run until nothing is left to forward.
    void run(int from, const Mc5Frame &f0)
    {
        struct Item { int to; Mc5Frame f; };
        static Item q[512];
        int head = 0, tail = 0;
        for (int b = 0; b < n; b++) if (hears[from][b]) { q[tail].to = b; q[tail++].f = f0; }
        while (head < tail)
        {
            Item it = q[head++];
            const Mc5RelayDo d = mc5Relay(seen[it.to], it.f, own[it.to]);
            dlv[it.to] += d.deliver;
            if (d.forward)
            {
                fwd[it.to]++;
                if (nOrder < 64) order[nOrder++] = it.to;
                for (int b = 0; b < n; b++) if (hears[it.to][b]) { TEST_ASSERT_TRUE(tail < 512); q[tail].to = b; q[tail++].f = it.f; }
            }
        }
    }
};
Net g;
}

static void test_flooded_chain()
{
    for (int ring = 0; ring < 2; ring++)
    {
        g.init(5);   // node 0 is the sender (its own frame), nodes 1..4 relay
        if (ring) g.ring(); else g.line();
        Mc5Frame f = mk(25, 77, nullptr);
        f.hop = 7;
        strcpy(f.call, g.own[0].call);
        f.ssid = g.own[0].ssid;
        g.run(0, f);
        TEST_ASSERT_EQUAL(0, g.fwd[0]);   // its own frame and its echo
        for (int i = 1; i < 5; i++)
            TEST_ASSERT_EQUAL_MESSAGE(1, g.fwd[i], ring ? "ring" : "line");
        TEST_ASSERT_EQUAL(4, g.nOrder);
    }
}

static void test_flooded_list_grows()
{
    g.init(4);
    g.line();
    Mc5Frame f = mk(25, 5, nullptr);
    strcpy(f.call, g.own[0].call);
    f.ssid = g.own[0].ssid;
    f.hop = 3;
    Mc5Frame c = f;
    Mc5RelayDo d = mc5Relay(g.seen[1], c, g.own[1]);
    TEST_ASSERT_TRUE(d.forward);
    TEST_ASSERT_EQUAL(2, c.hop);
    TEST_ASSERT_EQUAL(1, c.relayCount);
    TEST_ASSERT_EQUAL_HEX16(hashOf(g.own[1]), c.relay[0]);
    TEST_ASSERT_FALSE(c.targeted);
}

static void test_targeted_chain(int R)
{
    // source, R relays, destination; a full mesh, so every node hears every copy
    for (int mesh = 0; mesh < 2; mesh++)
    {
        g.init(R + 2);
        if (mesh) g.full(); else g.line();
        const int dst = R + 1;
        Body b = bodyTo(g.own[dst]);
        Mc5Frame f = mk(MC5_T_OFFER, 9, &b);
        strcpy(f.call, g.own[0].call);
        f.ssid = g.own[0].ssid;
        f.targeted = true;
        f.relayCount = (uint8_t)R;
        f.hop = (uint8_t)R;
        for (int i = 0; i < R; i++)
            f.relay[i] = hashOf(g.own[i + 1]);
        g.run(0, f);
        TEST_ASSERT_EQUAL(1, g.dlv[dst]);
        for (int i = 0; i <= dst; i++) if (i != dst) TEST_ASSERT_EQUAL(0, g.dlv[i]);
        TEST_ASSERT_EQUAL(R, g.nOrder);
        for (int i = 0; i < R; i++)
        {
            TEST_ASSERT_EQUAL(i + 1, g.order[i]);   // the given order only
            TEST_ASSERT_EQUAL(1, g.fwd[i + 1]);
        }
        TEST_ASSERT_EQUAL(0, g.fwd[0]);
        TEST_ASSERT_EQUAL(0, g.fwd[dst]);
    }
}
static void test_targeted_1() { test_targeted_chain(1); }
static void test_targeted_3() { test_targeted_chain(3); }
static void test_targeted_15() { test_targeted_chain(15); }

static void test_targeted_bystander_silent()
{
    g.init(6);   // 0 source, 1..2 relays, 3 destination, 4..5 bystanders
    g.full();
    Body b = bodyTo(g.own[3]);
    Mc5Frame f = mk(MC5_T_STATUS, 3, &b);
    strcpy(f.call, g.own[0].call);
    f.ssid = g.own[0].ssid;
    f.targeted = true;
    f.relayCount = 2;
    f.hop = 2;
    f.relay[0] = hashOf(g.own[1]);
    f.relay[1] = hashOf(g.own[2]);
    g.run(0, f);
    TEST_ASSERT_EQUAL(0, g.fwd[4] + g.fwd[5]);
    TEST_ASSERT_EQUAL(0, g.dlv[4] + g.dlv[5]);
}

static void test_turn_not_recorded()
{
    // relay 1 of [r0, r1] hears the original copy (hop 2) before its turn, then the copy of r0 (hop 1)
    Mc5Seen seen;
    memset(&seen, 0, sizeof seen);
    const Mc5Station me = st("RELAY1", 5), r0 = st("RELAY0", 4), dst = st("DEST", 2);
    Body b = bodyTo(dst);
    Mc5Frame f = mk(MC5_T_BLOCK, 11, &b);
    f.targeted = true;
    f.relayCount = 2;
    f.hop = 2;
    f.relay[0] = hashOf(r0);
    f.relay[1] = hashOf(me);
    Mc5Frame c = f;
    Mc5RelayDo d = mc5Relay(seen, c, me);
    TEST_ASSERT_FALSE(d.forward);
    TEST_ASSERT_FALSE(d.deliver);
    TEST_ASSERT_EQUAL(0, memcmp(&c, &f, sizeof c));   // untouched
    c = f;
    c.hop = 1;   // r0 has forwarded
    d = mc5Relay(seen, c, me);
    TEST_ASSERT_TRUE(d.forward);
    TEST_ASSERT_EQUAL(0, c.hop);
    TEST_ASSERT_EQUAL(2, c.relayCount);
    TEST_ASSERT_EQUAL_HEX16(f.relay[1], c.relay[1]);
    c = f;
    c.hop = 1;
    TEST_ASSERT_FALSE(mc5Relay(seen, c, me).forward);   // once per id
    // and the same copy twice
    memset(&seen, 0, sizeof seen);
    c = f; c.hop = 1;
    TEST_ASSERT_TRUE(mc5Relay(seen, c, me).forward);
    c = f; c.hop = 1;
    TEST_ASSERT_FALSE(mc5Relay(seen, c, me).forward);
}

static void test_hash_clash()
{
    // Flooded: a node whose hash is already in the list stays silent (a clash costs one relay, never a loop).
    Mc5Seen seen;
    memset(&seen, 0, sizeof seen);
    const Mc5Station a = st("CLASHA", 1), b = st("CLASHB", 2);
    Mc5Frame f = mk(26, 1, nullptr);
    f.relayCount = 1;
    f.relay[0] = hashOf(a);
    Mc5Frame c = f;
    TEST_ASSERT_FALSE(mc5Relay(seen, c, a).forward);
    // Two nodes with the same hash in a targeted path [X, Y] where both answer to hash H: the node forwards at the copy of its
    // first index only (once per id), and a second node with the same hash forwards the same copy: the next node takes the
    // first and drops the duplicate by its own seen list.
    const uint16_t H = hashOf(a);
    Mc5Seen sa, sb, sn;
    memset(&sa, 0, sizeof sa); memset(&sb, 0, sizeof sb); memset(&sn, 0, sizeof sn);
    const Mc5Station next = st("NEXT", 3), dst = st("DST", 4);
    Body body = bodyTo(dst);
    Mc5Frame t = mk(MC5_T_BLOCK, 2, &body);
    t.targeted = true; t.relayCount = 2; t.hop = 2;
    t.relay[0] = H; t.relay[1] = hashOf(next);
    Mc5Frame ca = t, cb = t;
    TEST_ASSERT_TRUE(mc5Relay(sa, ca, a).forward);
    // b has the same hash: simulate by giving b the hash of a through a station with the same base and ssid
    TEST_ASSERT_TRUE(mc5Relay(sb, cb, st("CLASHA", 1)).forward);
    TEST_ASSERT_EQUAL(0, memcmp(&ca, &cb, sizeof ca));
    Mc5Frame n1 = ca, n2 = cb;
    TEST_ASSERT_TRUE(mc5Relay(sn, n1, next).forward);
    TEST_ASSERT_FALSE(mc5Relay(sn, n2, next).forward);
    (void)b;
    // The same relay twice in the path [H, H]: the second turn is silent (once per id): documented limit.
    Mc5Seen sx;
    memset(&sx, 0, sizeof sx);
    Mc5Frame p = mk(MC5_T_BLOCK, 3, &body);
    p.targeted = true; p.relayCount = 2; p.hop = 2;
    p.relay[0] = H; p.relay[1] = H;
    Mc5Frame q = p;
    TEST_ASSERT_TRUE(mc5Relay(sx, q, a).forward);
    TEST_ASSERT_EQUAL(1, q.hop);
    TEST_ASSERT_FALSE(mc5Relay(sx, q, a).forward);
}

static void test_hop_rules()
{
    Mc5Seen seen;
    memset(&seen, 0, sizeof seen);
    const Mc5Station me = st("ME1", 1);
    // flooded, hop 0: not forwarded
    Mc5Frame f = mk(25, 1, nullptr);
    f.hop = 0;
    Mc5RelayDo d = mc5Relay(seen, f, me);
    TEST_ASSERT_FALSE(d.forward);
    // for me, hop 0: delivered, not forwarded, and the frame is not changed
    Body b = bodyTo(me);
    Mc5Frame g2 = mk(MC5_T_TEXT_PATH, 2, &b);
    g2.hop = 0;
    d = mc5Relay(seen, g2, me);
    TEST_ASSERT_TRUE(d.deliver);
    TEST_ASSERT_FALSE(d.forward);
    // targeted for me, hop 0 and relay count 0 (direct)
    Mc5Frame g3 = mk(MC5_T_PATH_ACK, 3, &b);
    g3.hop = 0;
    g3.targeted = true;
    d = mc5Relay(seen, g3, me);
    TEST_ASSERT_TRUE(d.deliver);
    // flooded, relay count 15: not forwarded
    Mc5Frame h = mk(26, 4, nullptr);
    h.relayCount = 15;
    for (int i = 0; i < 15; i++) h.relay[i] = (uint16_t)(0x100 + i);
    TEST_ASSERT_FALSE(mc5Relay(seen, h, me).forward);
    h.relayCount = 14;
    TEST_ASSERT_TRUE(mc5Relay(seen, h, me).forward);
    TEST_ASSERT_EQUAL(15, h.relayCount);
    // targeted: hop above relay count is refused, also for the destination
    Mc5Frame k = mk(MC5_T_BLOCK, 5, &b);
    k.targeted = true;
    k.relayCount = 1;
    k.hop = 2;
    k.relay[0] = hashOf(me);
    Mc5Frame k0 = k;
    d = mc5Relay(seen, k, me);
    TEST_ASSERT_FALSE(d.forward);
    TEST_ASSERT_FALSE(d.deliver);
    TEST_ASSERT_EQUAL(0, memcmp(&k, &k0, sizeof k));
    // relay count above 15 (cannot come from the decoder): refused, no array overrun
    Mc5Frame m = mk(25, 6, nullptr);
    m.relayCount = 200;
    TEST_ASSERT_FALSE(mc5Relay(seen, m, me).forward);
    Mc5Frame m2 = mk(25, 7, nullptr);
    m2.targeted = true; m2.relayCount = 200; m2.hop = 15;
    TEST_ASSERT_FALSE(mc5Relay(seen, m2, me).forward);
}

static void test_types()
{
    Mc5Seen seen;
    memset(&seen, 0, sizeof seen);
    const Mc5Station me = st("ME1", 1), other = st("OTHER", 2);
    Body bm = bodyTo(me), bo = bodyTo(other);
    const uint8_t tos[] = {16, 17, 19, 20, 21};
    uint32_t id = 100;
    for (unsigned i = 0; i < sizeof tos; i++)
    {
        Mc5Frame f = mk(tos[i], id++, &bm);   // for me: deliver, never forward
        Mc5RelayDo d = mc5Relay(seen, f, me);
        TEST_ASSERT_TRUE(d.deliver);
        TEST_ASSERT_FALSE(d.forward);
        Mc5Frame g2 = mk(tos[i], id++, &bo);  // for another: forward flooded, not deliver
        d = mc5Relay(seen, g2, me);
        TEST_ASSERT_FALSE(d.deliver);
        TEST_ASSERT_TRUE(d.forward);
        Mc5Frame h = mk(tos[i], id++, &bm);   // from me: nothing
        strcpy(h.call, "ME1");
        h.ssid = 1;
        d = mc5Relay(seen, h, me);
        TEST_ASSERT_FALSE(d.deliver || d.forward);
    }
    // 18: deliver, never forward; 22, 23: deliver and forward; 25 to 31: forward only
    Mc5Frame t18 = mk(18, id++, nullptr);
    Mc5RelayDo d = mc5Relay(seen, t18, me);
    TEST_ASSERT_TRUE(d.deliver); TEST_ASSERT_FALSE(d.forward);
    for (uint8_t t = 22; t <= 23; t++)
    {
        Mc5Frame f = mk(t, id++, nullptr);
        d = mc5Relay(seen, f, me);
        TEST_ASSERT_TRUE(d.deliver); TEST_ASSERT_TRUE(d.forward);
    }
    for (uint8_t t = 25; t <= 31; t++)
    {
        Mc5Frame f = mk(t, id++, nullptr);
        d = mc5Relay(seen, f, me);
        TEST_ASSERT_FALSE(d.deliver); TEST_ASSERT_TRUE(d.forward);
    }
    // 24, below 16 and unknown: nothing
    const uint8_t no[] = {0, 1, 4, 6, 15, 24, 32, 255};
    for (unsigned i = 0; i < sizeof no; i++)
    {
        Mc5Frame f = mk(no[i], id++, &bm);
        d = mc5Relay(seen, f, me);
        TEST_ASSERT_FALSE(d.deliver || d.forward);
    }
}

static void test_deliver_once()
{
    Mc5Seen seen;
    memset(&seen, 0, sizeof seen);
    const Mc5Station me = st("ME1", 1);
    Body b = bodyTo(me);
    Mc5Frame f = mk(MC5_T_BLOCK, 50, &b);
    Mc5Frame c = f;
    TEST_ASSERT_TRUE(mc5Relay(seen, c, me).deliver);
    c = f;
    TEST_ASSERT_FALSE(mc5Relay(seen, c, me).deliver);
    Mc5Frame t = mk(18, 51, nullptr);
    c = t;
    TEST_ASSERT_TRUE(mc5Relay(seen, c, me).deliver);
    c = t;
    TEST_ASSERT_FALSE(mc5Relay(seen, c, me).deliver);
}

static void test_bad_destination()
{
    Mc5Seen seen;
    memset(&seen, 0, sizeof seen);
    const Mc5Station me = st("ME1", 1);
    Mc5Frame f = mk(MC5_T_OFFER, 1, nullptr);   // empty body
    TEST_ASSERT_FALSE(mc5Relay(seen, f, me).forward);
    const uint8_t lower[] = {'m', 'e', 0x81};
    f = mk(MC5_T_OFFER, 2, nullptr);
    f.text = lower; f.textLen = sizeof lower;
    TEST_ASSERT_FALSE(mc5Relay(seen, f, me).forward);
    const uint8_t noend[] = {'M', 'E'};   // no SSID byte
    f = mk(MC5_T_OFFER, 3, nullptr);
    f.text = noend; f.textLen = sizeof noend;
    TEST_ASSERT_FALSE(mc5Relay(seen, f, me).forward);
    const uint8_t longcall[] = {'A', 'B', 'C', 'D', 'E', 'F', 'G', 'H', 'I', 'J', 0x81};
    f = mk(MC5_T_OFFER, 4, nullptr);
    f.text = longcall; f.textLen = sizeof longcall;
    TEST_ASSERT_FALSE(mc5Relay(seen, f, me).forward);
    const uint8_t ssid[] = {'A', 0xFF};   // SSID 127
    f = mk(MC5_T_OFFER, 5, nullptr);
    f.text = ssid; f.textLen = sizeof ssid;
    TEST_ASSERT_FALSE(mc5Relay(seen, f, me).forward);
    f = mk(MC5_T_OFFER, 6, nullptr);
    f.textLen = 5;   // pointer null
    TEST_ASSERT_FALSE(mc5Relay(seen, f, me).forward);
    // only the destination is read: a body of garbage after it does not matter
    uint8_t big[40];
    memset(big, 0x55, sizeof big);
    big[0] = 'A'; big[1] = 0x81;
    f = mk(MC5_T_OFFER, 7, nullptr);
    f.text = big; f.textLen = sizeof big;
    TEST_ASSERT_TRUE(mc5Relay(seen, f, me).forward);
}

static void test_seen_list()
{
    Mc5Seen seen;
    memset(&seen, 0, sizeof seen);
    const Mc5Station me = st("ME1", 1);
    for (uint32_t i = 1; i <= 48; i++)
    {
        Mc5Frame f = mk(25, i, nullptr);
        TEST_ASSERT_TRUE(mc5Relay(seen, f, me).forward);
    }
    for (uint32_t i = 1; i <= 48; i++)   // all 48 still known
    {
        Mc5Frame f = mk(25, i, nullptr);
        TEST_ASSERT_FALSE(mc5Relay(seen, f, me).forward);
    }
    Mc5Frame f49 = mk(25, 49, nullptr);   // the 49th pushes out the oldest, id 1
    TEST_ASSERT_TRUE(mc5Relay(seen, f49, me).forward);
    for (uint32_t i = 3; i <= 49; i++)
    {
        Mc5Frame f = mk(25, i, nullptr);
        TEST_ASSERT_FALSE(mc5Relay(seen, f, me).forward);
    }
    // documented limit: id 1 was pushed out, heard again it is forwarded again, and it pushes out id 2
    Mc5Frame f1 = mk(25, 1, nullptr);
    TEST_ASSERT_TRUE(mc5Relay(seen, f1, me).forward);
    Mc5Frame f1b = mk(25, 1, nullptr);
    TEST_ASSERT_FALSE(mc5Relay(seen, f1b, me).forward);
    Mc5Frame f3 = mk(25, 3, nullptr);
    TEST_ASSERT_FALSE(mc5Relay(seen, f3, me).forward);
    TEST_ASSERT_TRUE(seen.next < MC5_SEEN_MAX);
    // a damaged index does not leave the array
    seen.next = 200;
    Mc5Frame fx = mk(25, 9999, nullptr);
    TEST_ASSERT_TRUE(mc5Relay(seen, fx, me).forward);
    TEST_ASSERT_TRUE(seen.next < MC5_SEEN_MAX);
}

static void test_seen_own()
{
    Mc5Seen seen;
    memset(&seen, 0, sizeof seen);
    const Mc5Station me = st("ME1", 1);
    mc5SeenOwn(seen, 700);
    mc5SeenOwn(seen, 700);   // twice: one entry
    unsigned used = 0;
    for (int i = 0; i < MC5_SEEN_MAX; i++) used += seen.flags[i] & 1;
    TEST_ASSERT_EQUAL(1, used);
    // the echo of an own frame from a relay (own sender or a copy with another sender name): nothing new
    Body b = bodyTo(me);
    Mc5Frame e = mk(MC5_T_BLOCK, 700, &b);
    Mc5RelayDo d = mc5Relay(seen, e, me);
    TEST_ASSERT_FALSE(d.deliver || d.forward);
    Mc5Frame e2 = mk(25, 700, nullptr);
    d = mc5Relay(seen, e2, me);
    TEST_ASSERT_FALSE(d.forward);
    // a seen own id also blocks the forward after the frame was delivered here before
    for (uint32_t i = 0; i < 60; i++) mc5SeenOwn(seen, 1000 + i);   // pushes 700 out, no overrun
    TEST_ASSERT_TRUE(seen.next < MC5_SEEN_MAX);
}

static void test_own_sender()
{
    Mc5Seen seen;
    memset(&seen, 0, sizeof seen);
    const Mc5Station me = st("ME1", 1);
    Mc5Frame f = mk(25, 1, nullptr);
    strcpy(f.call, "ME1"); f.ssid = 1;
    TEST_ASSERT_FALSE(mc5Relay(seen, f, me).forward);
    f = mk(25, 2, nullptr);
    strcpy(f.call, "ME1"); f.ssid = 2;   // other SSID is another station
    TEST_ASSERT_TRUE(mc5Relay(seen, f, me).forward);
    // sender not NUL-terminated (untrusted): no overread
    f = mk(25, 3, nullptr);
    memset(f.call, 'A', sizeof f.call);
    TEST_ASSERT_TRUE(mc5Relay(seen, f, me).forward);
}

// ---- random frames ----------------------------------------------------------------------------------------------------
static void test_fuzz()
{
    const Mc5Station me = st("ME1", 1), other = st("OTHER", 2);
    Mc5Seen seen;
    memset(&seen, 0, sizeof seen);
    Body bm = bodyTo(me), bo = bodyTo(other);
    const uint8_t junk[] = {0x00, 0x41, 0x80, 0xFF, 'A'};
    unsigned fwds = 0, dlvs = 0;
    for (int step = 0; step < 200000; step++)
    {
        const uint32_t r = rnd();
        const uint8_t types[] = {16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 31, 0, 40};
        Mc5Frame f = mk(types[r % sizeof types], rnd() % 64, nullptr);
        const uint32_t s = rnd();
        if (s % 4 == 0) { f.text = bm.b; f.textLen = bm.n; }
        else if (s % 4 == 1) { f.text = bo.b; f.textLen = bo.n; }
        else if (s % 4 == 2) { f.text = junk; f.textLen = (uint8_t)(rnd() % 6); }
        if (s % 16 == 3) { strcpy(f.call, "ME1"); f.ssid = 1; }
        f.targeted = rnd() & 1;
        f.hop = (uint8_t)(rnd() % 17);
        f.relayCount = (uint8_t)(rnd() % 18);
        for (int i = 0; i < MC5_RELAYS_MAX; i++)
            f.relay[i] = (rnd() % 3 == 0) ? hashOf(me) : (uint16_t)rnd();
        const Mc5Frame before = f;
        Mc5Frame c = f;
        const Mc5RelayDo d = mc5Relay(seen, c, me);
        // I1: next stays inside the list
        TEST_ASSERT_TRUE(seen.next < MC5_SEEN_MAX);
        // I2: deliver and forward only for frames that are not mine and types in range
        if (d.deliver || d.forward)
        {
            TEST_ASSERT_TRUE(before.type >= 16 && before.type <= 31 && before.type != 24);
            TEST_ASSERT_TRUE(strcmp(before.call, "ME1") != 0 || before.ssid != 1);
        }
        // I3: a frame is not changed unless it is forwarded
        if (!d.forward)
            TEST_ASSERT_EQUAL(0, memcmp(&c, &before, sizeof c));
        else
        {
            fwds++;
            // I4: forward only with hop > 0, hop down by 1, priority and id and type unchanged
            TEST_ASSERT_TRUE(before.hop > 0);
            TEST_ASSERT_EQUAL(before.hop - 1, c.hop);
            TEST_ASSERT_EQUAL(before.id, c.id);
            TEST_ASSERT_EQUAL(before.prio, c.prio);
            TEST_ASSERT_EQUAL(before.type, c.type);
            TEST_ASSERT_TRUE(before.relayCount <= MC5_RELAYS_MAX);
            // I5: flooded gets exactly its own hash appended, targeted keeps the path
            if (before.targeted)
            {
                TEST_ASSERT_EQUAL(before.relayCount, c.relayCount);
                TEST_ASSERT_TRUE(before.hop <= before.relayCount);
                TEST_ASSERT_EQUAL_HEX16(hashOf(me), before.relay[before.relayCount - before.hop]);
            }
            else
            {
                TEST_ASSERT_EQUAL(before.relayCount + 1, c.relayCount);
                TEST_ASSERT_EQUAL_HEX16(hashOf(me), c.relay[before.relayCount]);
                TEST_ASSERT_TRUE(c.relayCount <= MC5_RELAYS_MAX);
            }
            // I6: the same copy again is never forwarded or delivered twice
            Mc5Frame again = before;
            const Mc5RelayDo d2 = mc5Relay(seen, again, me);
            TEST_ASSERT_FALSE(d2.forward);
            TEST_ASSERT_FALSE(d2.deliver);
            // I7: a frame addressed to me is never forwarded
            TEST_ASSERT_FALSE(before.text == bm.b && (before.type == 16 || before.type == 17 || (before.type >= 19 && before.type <= 21)));
        }
        if (d.deliver) dlvs++;
    }
    printf("fuzz: %u forwards, %u deliveries\n", fwds, dlvs);
    TEST_ASSERT_TRUE(fwds > 1000 && dlvs > 1000);
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_sizes);
    RUN_TEST(test_flooded_chain);
    RUN_TEST(test_flooded_list_grows);
    RUN_TEST(test_targeted_1);
    RUN_TEST(test_targeted_3);
    RUN_TEST(test_targeted_15);
    RUN_TEST(test_targeted_bystander_silent);
    RUN_TEST(test_turn_not_recorded);
    RUN_TEST(test_hash_clash);
    RUN_TEST(test_hop_rules);
    RUN_TEST(test_types);
    RUN_TEST(test_deliver_once);
    RUN_TEST(test_bad_destination);
    RUN_TEST(test_seen_list);
    RUN_TEST(test_seen_own);
    RUN_TEST(test_own_sender);
    RUN_TEST(test_fuzz);
    return UNITY_END();
}
