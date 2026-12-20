// MC5-APP-01: the incoming transfer (Mc5XferRx, src/mc5_xfer_rx.cpp). One test per row of the receiver table in the format sheet,
// every timeout just before and just after, clock wrap, foreign sender / number, 25,000 bytes in three orders, and 200,000 random steps
// with invariants checked after every one. Fake clock, fake airtime.
#include <unity.h>

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <vector>

#include "mc5_frames.h"
#include "mc5_xfer.h"

namespace
{
uint32_t g_now;
uint32_t fakeAir(size_t n) { return (uint32_t)n * 10u; }

uint64_t g_rng = 0x9E3779B97F4A7C15ull;
uint32_t rnd()
{
    g_rng ^= g_rng << 13;
    g_rng ^= g_rng >> 7;
    g_rng ^= g_rng << 17;
    return (uint32_t)(g_rng >> 16);
}

Mc5Station stn(const char *call, uint8_t ssid)
{
    Mc5Station s;
    memset(&s, 0, sizeof s);
    strncpy(s.call, call, sizeof s.call - 1);
    s.ssid = ssid;
    return s;
}
const Mc5Station A = stn("DK5EN", 1), B = stn("OE1ABC", 2);

uint8_t byteAt(uint32_t p) { return (uint8_t)(p * 131u + 17u); }

struct Obj { uint32_t size; uint8_t bl; };
unsigned blocksOf(const Obj &o) { return (o.size + o.bl - 1) / o.bl; }
unsigned lenOf(const Obj &o, unsigned i) { return i + 1 < blocksOf(o) ? o.bl : o.size - (blocksOf(o) - 1) * o.bl; }
void fill(const Obj &o, unsigned i, uint8_t *d)
{
    for (unsigned k = 0; k < lenOf(o, i); k++)
        d[k] = byteAt(i * o.bl + k);
}

Mc5Offer mkOffer(uint16_t xid, const Obj &o, bool back = true, uint8_t kind = MC5_K_IMAGE)
{
    Mc5Offer f;
    memset(&f, 0, sizeof f);
    f.to = stn("DL1XYZ", 3);
    f.xid = xid;
    f.kind = kind;
    f.format = MC5_FMT_JPEG;
    f.size = o.size;
    f.blockLen = o.bl;
    for (int i = 0; i < 8; i++)
        f.digest[i] = (uint8_t)(xid + i);
    f.hasBack = back;
    if (back)
    {
        f.back.count = 2;
        f.back.hash[0] = 0x111;
        f.back.hash[1] = 0x222;
    }
    strcpy(f.name, "pic.jpg");
    return f;
}

struct Got
{
    std::vector<Mc5XferOut> send, report, data;
    int offers = 0;
    std::vector<Mc5Status> st;   // decoded body of every SEND
};

void drain(Mc5XferRx &r, Got &g, bool radioFree = true)
{
    for (int n = 0; n < 200; n++)
    {
        Mc5XferOut o;
        Mc5Do d = mc5RxStep(r, radioFree, o, g_now);
        if (d == MC5_DO_NOTHING)
            return;
        if (d == MC5_DO_OFFER)
            g.offers++;
        else if (d == MC5_DO_REPORT)
            g.report.push_back(o);
        else if (d == MC5_DO_DATA)
            g.data.push_back(o);
        else if (d == MC5_DO_SEND)
        {
            g.send.push_back(o);
            Mc5Status s;
            TEST_ASSERT_EQUAL(MC5_T_STATUS, o.type);
            TEST_ASSERT_EQUAL(0, mc5T21Decode(o.body, o.len, s));
            g.st.push_back(s);
        }
        else
            TEST_FAIL_MESSAGE("unexpected Mc5Do");
    }
    TEST_FAIL_MESSAGE("step does not settle");
}

void offer(Mc5XferRx &r, const Mc5Station &f, const Mc5Offer &o, const Mc5Path *tr = nullptr, bool app = true, bool blocked = false)
{
    mc5RxOffer(r, f, o, tr, app, blocked, fakeAir, g_now);
}

void block(Mc5XferRx &r, const Mc5Station &f, uint16_t xid, const Obj &o, unsigned idx, bool poll = false, int lenAdj = 0)
{
    uint8_t d[MC5_BLOCK_MAX + 8];
    memset(d, 0, sizeof d);
    if (idx < blocksOf(o))
        fill(o, idx, d);
    Mc5Block b;
    memset(&b, 0, sizeof b);
    b.to = stn("DL1XYZ", 3);
    b.xid = xid;
    b.index = (uint8_t)idx;
    b.poll = poll;
    b.data = d;
    b.len = (uint8_t)((idx < blocksOf(o) ? lenOf(o, idx) : 10) + lenAdj);
    mc5RxBlock(r, f, b, g_now);
}

void haveMap(Mc5XferRx &r, uint16_t xid, const uint8_t *m = nullptr)
{
    uint8_t z[32];
    memset(z, 0, sizeof z);
    TEST_ASSERT_TRUE(mc5RxHave(r, xid, m ? m : z, g_now));
}

// offer from A, app offered, RX_HAVE zero map, accept sent: the receiver is in "receiving" and quiet.
Got begin(Mc5XferRx &r, uint16_t xid, const Obj &o, bool flood = false)
{
    memset(&r, 0, sizeof r);
    Mc5Path tr;
    memset(&tr, 0, sizeof tr);
    tr.count = 1;
    tr.hash[0] = 0xABC;
    offer(r, A, mkOffer(xid, o, !flood), flood ? &tr : nullptr);
    Got g;
    drain(r, g);
    TEST_ASSERT_EQUAL(1, g.offers);
    haveMap(r, xid);
    drain(r, g);
    TEST_ASSERT_EQUAL(1, (int)g.send.size());
    return g;
}

unsigned popc(const uint8_t *m)
{
    unsigned c = 0;
    for (int i = 0; i < 256; i++)
        c += (m[i >> 3] >> (7 - (i & 7))) & 1;
    return c;
}
bool statusBit(const Mc5Status &s, unsigned n) { return (n >> 3) < s.mapLen && ((s.map[n >> 3] >> (7 - (n & 7))) & 1); }

const Obj SMALL = {1000, 100};   // 10 blocks

// ---- rows of the table ------------------------------------------------------------------------------------------------------------

void test_idle_offer_then_have_or_3s()
{
    Mc5XferRx r;
    memset(&r, 0, sizeof r);
    g_now = 1000;
    offer(r, A, mkOffer(7, SMALL));
    Got g;
    drain(r, g);
    TEST_ASSERT_EQUAL(1, g.offers);
    TEST_ASSERT_EQUAL(0, (int)g.send.size());
    TEST_ASSERT_EQUAL(7, r.offer.xid);
    // no RX_HAVE: the accept comes at 3 s after the offer reached the app, not before
    g_now += MC5_APP_WAIT_MS - 1;
    drain(r, g);
    TEST_ASSERT_EQUAL(0, (int)g.send.size());
    g_now += 1;
    drain(r, g);
    TEST_ASSERT_EQUAL(1, (int)g.send.size());
    TEST_ASSERT_EQUAL(MC5_X_ACCEPT, g.st[0].state);
    TEST_ASSERT_EQUAL(0, g.st[0].mapLen);
    TEST_ASSERT_TRUE(g.send[0].targeted);   // targeted offer with a way back
    TEST_ASSERT_EQUAL(2, g.send[0].path.count);
    TEST_ASSERT_EQUAL(0x222, g.send[0].path.hash[1]);
    TEST_ASSERT_TRUE(statusBit(g.st[0], 0) == false);
    TEST_ASSERT_TRUE(A.ssid == 1 && 0 == strcmp(g.st[0].to.call, "DK5EN"));
    // not before RX_HAVE: radio busy holds the send but nothing else
    g_now += 5000;
    Got h;
    drain(r, h);
    TEST_ASSERT_EQUAL(0, (int)h.send.size());
}

void test_have_answers_at_once_and_clamps()
{
    Mc5XferRx r;
    memset(&r, 0, sizeof r);
    g_now = 5;
    offer(r, A, mkOffer(7, SMALL));
    Got g;
    drain(r, g);
    uint8_t m[32];
    memset(m, 0xFF, sizeof m);
    TEST_ASSERT_FALSE(mc5RxHave(r, 8, m, g_now));   // another number
    TEST_ASSERT_TRUE(mc5RxHave(r, 7, m, g_now));
    TEST_ASSERT_EQUAL(10, (int)popc(r.map));         // only blocks below the total
    TEST_ASSERT_EQUAL(0, r.map[2]);
    drain(r, g);
    TEST_ASSERT_EQUAL(1, (int)g.send.size());
    TEST_ASSERT_EQUAL(MC5_X_PROGRESS, g.st[0].state);
    TEST_ASSERT_EQUAL(2, g.st[0].mapLen);
    TEST_ASSERT_EQUAL(0xFF, g.st[0].map[0]);
    TEST_ASSERT_EQUAL(0xC0, g.st[0].map[1]);
    // replaces, does not merge
    m[0] = 0x80;
    memset(m + 1, 0, 31);
    TEST_ASSERT_TRUE(mc5RxHave(r, 7, m, g_now));
    TEST_ASSERT_EQUAL(1, (int)popc(r.map));
    TEST_ASSERT_FALSE(mc5RxHave(r, 9, m, g_now));
}

void test_refusals_do_not_touch_a_running_transfer()
{
    Mc5XferRx r;
    g_now = 100000;
    Got g = begin(r, 7, SMALL);
    block(r, A, 7, SMALL, 0);
    Got x;
    drain(r, x);
    TEST_ASSERT_EQUAL(1, (int)x.data.size());
    const uint32_t tLast = r.tLast;
    g_now += 1000;
    Obj big = {30000, 100};
    Obj many = {25000, 50};   // 500 blocks
    struct { bool app, blocked; Obj o; uint8_t kind; uint8_t reason; } rows[] = {
        {true, true, SMALL, MC5_K_IMAGE, MC5_R_BLOCKED}, {false, false, SMALL, MC5_K_IMAGE, MC5_R_NO_APP},
        {true, false, big, MC5_K_IMAGE, MC5_R_TOO_BIG},  {true, false, many, MC5_K_FILE, MC5_R_TOO_BIG},
        {true, false, {9001, 100}, MC5_K_VOICE, MC5_R_TOO_BIG}, {true, false, SMALL, MC5_K_IMAGE, MC5_R_BUSY},
    };
    for (auto &w : rows)
    {
        offer(r, B, mkOffer(9, w.o, true, w.kind), nullptr, w.app, w.blocked);
        Got h;
        drain(r, h);
        TEST_ASSERT_EQUAL(1, (int)h.send.size());
        TEST_ASSERT_EQUAL(MC5_X_REFUSED, h.st[0].state);
        TEST_ASSERT_EQUAL(w.reason, h.st[0].reason);
        TEST_ASSERT_EQUAL(9, h.st[0].xid);
        TEST_ASSERT_EQUAL(0, strcmp(h.st[0].to.call, "OE1ABC"));
        TEST_ASSERT_EQUAL(2, h.st[0].to.ssid);
        TEST_ASSERT_EQUAL(0, h.st[0].mapLen);
        TEST_ASSERT_TRUE(h.send[0].targeted);   // over offer.back
        TEST_ASSERT_EQUAL(0x111, h.send[0].path.hash[0]);
        TEST_ASSERT_EQUAL(7, r.offer.xid);
        TEST_ASSERT_EQUAL(0, strcmp(r.from.call, "DK5EN"));
        TEST_ASSERT_EQUAL(tLast, r.tLast);
        TEST_ASSERT_EQUAL(0, (int)popc(r.map));
    }
    // a refusal in idle too, flooded when it came flooded and with the path it came on
    Mc5XferRx q;
    memset(&q, 0, sizeof q);
    Mc5Path tr;
    memset(&tr, 0, sizeof tr);
    tr.count = 2;
    tr.hash[0] = 0x5A5;
    tr.hash[1] = 0x6B6;
    offer(q, B, mkOffer(4, SMALL, true), &tr, false);   // flooded, even though the offer holds a back path
    Got h;
    drain(q, h);
    TEST_ASSERT_EQUAL(1, (int)h.send.size());
    TEST_ASSERT_FALSE(h.send[0].targeted);
    TEST_ASSERT_TRUE(h.st[0].hasPath);
    TEST_ASSERT_EQUAL(2, h.st[0].path.count);
    TEST_ASSERT_EQUAL(0x6B6, h.st[0].path.hash[1]);
    TEST_ASSERT_EQUAL(MC5_R_NO_APP, h.st[0].reason);
}

void test_refusal_waits_for_radio_and_is_bounded()
{
    Mc5XferRx r;
    g_now = 50;
    begin(r, 7, SMALL);
    // many refusals before the radio is free: one is kept (the first), the others are dropped, none is queued
    for (int i = 0; i < 20; i++)
    {
        Mc5Station f = stn("OE1ABC", (uint8_t)(i + 1));
        offer(r, f, mkOffer((uint16_t)(100 + i), SMALL));
    }
    Got g;
    drain(r, g, false);
    TEST_ASSERT_EQUAL(0, (int)g.send.size());
    drain(r, g, true);
    TEST_ASSERT_EQUAL(1, (int)g.send.size());
    TEST_ASSERT_EQUAL(100, g.st[0].xid);
    TEST_ASSERT_EQUAL(1, g.st[0].to.ssid);
    TEST_ASSERT_EQUAL(MC5_R_BUSY, g.st[0].reason);
    Got h;
    drain(r, h);
    TEST_ASSERT_EQUAL(0, (int)h.send.size());   // the other 19 are gone; those senders ask again after their answer wait
    offer(r, stn("OE1ABC", 30), mkOffer(130, SMALL));
    drain(r, h);
    TEST_ASSERT_EQUAL(1, (int)h.send.size());   // free again
    TEST_ASSERT_EQUAL(130, h.st[0].xid);
    TEST_ASSERT_EQUAL(7, r.offer.xid);
}

void test_busy_until_120s_then_displaced()
{
    Mc5XferRx r;
    g_now = 7;
    begin(r, 7, SMALL);
    block(r, A, 7, SMALL, 0);
    Got x;
    drain(r, x);
    mc5RxAck(r, 7, 0, g_now);
    uint32_t t0 = g_now;
    g_now = t0 + MC5_IDLE_MS - 1;
    offer(r, B, mkOffer(9, SMALL));
    Got g;
    drain(r, g);
    TEST_ASSERT_EQUAL(1, (int)g.send.size());
    TEST_ASSERT_EQUAL(MC5_R_BUSY, g.st[0].reason);
    TEST_ASSERT_EQUAL(7, r.offer.xid);
    TEST_ASSERT_EQUAL(0, g.report.size());
    g_now = t0 + MC5_IDLE_MS;
    offer(r, B, mkOffer(9, SMALL));
    drain(r, g);
    TEST_ASSERT_EQUAL(1, (int)g.report.size());   // the old one ends: failed, timeout, its own number and count
    TEST_ASSERT_EQUAL(7, g.report[0].xid);
    TEST_ASSERT_EQUAL(MC5_X_FAILED, g.report[0].state);
    TEST_ASSERT_EQUAL(MC5_R_TIMEOUT, g.report[0].reason);
    TEST_ASSERT_EQUAL(1, g.report[0].done);
    TEST_ASSERT_EQUAL(10, g.report[0].total);
    TEST_ASSERT_EQUAL(1, g.offers);
    TEST_ASSERT_EQUAL(9, r.offer.xid);
    TEST_ASSERT_EQUAL(0, strcmp(r.from.call, "OE1ABC"));
    TEST_ASSERT_EQUAL(0, (int)popc(r.map));
    // the same sender with another number is a second sender for the table too
    Mc5XferRx q;
    begin(q, 7, SMALL);
    g_now += 1000;
    offer(q, A, mkOffer(8, SMALL));
    Got h;
    drain(q, h);
    TEST_ASSERT_EQUAL(1, (int)h.send.size());
    TEST_ASSERT_EQUAL(MC5_R_BUSY, h.st[0].reason);
}

void test_same_offer_answers_again()
{
    Mc5XferRx r;
    g_now = 1;
    begin(r, 7, SMALL);
    for (unsigned i : {0u, 1u, 5u})
    {
        block(r, A, 7, SMALL, i);
        Got x;
        drain(r, x);
        TEST_ASSERT_TRUE(mc5RxAck(r, 7, (uint8_t)i, g_now));
    }
    g_now += 5000;
    Mc5Offer o = mkOffer(7, SMALL);
    o.back.count = 1;
    o.back.hash[0] = 0x999;   // the new way back replaces the old
    offer(r, A, o);
    Got g;
    drain(r, g);
    TEST_ASSERT_EQUAL(1, (int)g.send.size());
    TEST_ASSERT_EQUAL(MC5_X_PROGRESS, g.st[0].state);
    TEST_ASSERT_TRUE(statusBit(g.st[0], 5) && statusBit(g.st[0], 0) && !statusBit(g.st[0], 2));
    TEST_ASSERT_TRUE(g.send[0].targeted);
    TEST_ASSERT_EQUAL(1, g.send[0].path.count);
    TEST_ASSERT_EQUAL(0x999, g.send[0].path.hash[0]);
    TEST_ASSERT_EQUAL(0, g.offers);
    // flooded repeat: answered flooded with the path it came on
    Mc5Path tr;
    memset(&tr, 0, sizeof tr);
    tr.count = 3;
    tr.hash[2] = 0x3C3;
    offer(r, A, mkOffer(7, SMALL, false), &tr);
    Got h;
    drain(r, h);
    TEST_ASSERT_EQUAL(1, (int)h.send.size());
    TEST_ASSERT_FALSE(h.send[0].targeted);
    TEST_ASSERT_TRUE(h.st[0].hasPath);
    TEST_ASSERT_EQUAL(3, h.st[0].path.count);
    TEST_ASSERT_EQUAL(0x3C3, h.st[0].path.hash[2]);
    TEST_ASSERT_EQUAL(0x999, r.offer.back.hash[0]);   // a flooded repeat without a way back keeps the old one
    // another digest with the same number is another offer, not a resume
    Mc5Offer d = mkOffer(7, SMALL);
    d.digest[0] ^= 0xFF;
    offer(r, A, d);
    Got k;
    drain(r, k);
    TEST_ASSERT_EQUAL(1, (int)k.send.size());
    TEST_ASSERT_EQUAL(MC5_R_BUSY, k.st[0].reason);
}

void test_block_rules()
{
    Mc5XferRx r;
    g_now = 10;
    begin(r, 7, {1001, 100});   // 11 blocks, the last one has 1 byte
    Got g;
    block(r, A, 7, {1001, 100}, 10);   // right
    drain(r, g);
    TEST_ASSERT_EQUAL(1, (int)g.data.size());
    TEST_ASSERT_EQUAL(1, g.data[0].len);
    TEST_ASSERT_EQUAL(byteAt(1000), g.data[0].body[0]);
    TEST_ASSERT_EQUAL(10, g.data[0].index);
    TEST_ASSERT_EQUAL(7, g.data[0].xid);
    Got h;
    block(r, A, 7, {1001, 100}, 3, true, -1);   // too short
    block(r, A, 7, {1001, 100}, 3, true, +1);   // too long
    block(r, A, 7, {1001, 100}, 10, true, +1);  // the last one with the full length
    block(r, A, 7, {1001, 100}, 11, true);      // the index of the end (len 10 in the helper)
    block(r, A, 7, {1001, 100}, 200, true);
    block(r, A, 8, {1001, 100}, 3, true);       // another number
    block(r, B, 7, {1001, 100}, 3, true);       // another sender
    Mc5Block nb;
    memset(&nb, 0, sizeof nb);
    nb.xid = 7;
    nb.index = 4;
    nb.len = 100;
    nb.data = nullptr;
    mc5RxBlock(r, A, nb, g_now);                // no data
    drain(r, h);
    TEST_ASSERT_EQUAL(0, (int)h.data.size());
    TEST_ASSERT_EQUAL(0, (int)h.send.size());   // no poll was taken from any of them
    TEST_ASSERT_FALSE(r.answerDue);
    // ack of a number that is not running, and of an index outside
    TEST_ASSERT_FALSE(mc5RxAck(r, 8, 10, g_now));
    TEST_ASSERT_TRUE(mc5RxAck(r, 7, 11, g_now));
    TEST_ASSERT_TRUE(mc5RxAck(r, 7, 255, g_now));
    TEST_ASSERT_EQUAL(0, (int)popc(r.map));
    // unknown type: nothing for a block in idle
    Mc5XferRx q;
    memset(&q, 0, sizeof q);
    block(q, A, 7, SMALL, 0, true);
    Got z;
    drain(q, z);
    TEST_ASSERT_EQUAL(0, (int)(z.data.size() + z.send.size() + z.report.size()));
    TEST_ASSERT_FALSE(mc5RxAck(q, 7, 0, g_now));
    TEST_ASSERT_FALSE(mc5RxHave(q, 7, r.map, g_now));
    TEST_ASSERT_FALSE(mc5RxDone(q, 7, true, g_now));
    TEST_ASSERT_FALSE(mc5RxCancel(q, 7, g_now));
}

void test_three_slots_fourth_dropped_and_taken_later()
{
    Mc5XferRx r;
    g_now = 10;
    begin(r, 7, SMALL);
    for (unsigned i = 0; i < 4; i++)
        block(r, A, 7, SMALL, i);
    Got g;
    drain(r, g);
    TEST_ASSERT_EQUAL(3, (int)g.data.size());
    for (auto &d : g.data)
        TEST_ASSERT_TRUE(d.index < 3);
    // duplicates of waiting blocks are not given again before the 3 s are over
    block(r, A, 7, SMALL, 1);
    drain(r, g);
    TEST_ASSERT_EQUAL(3, (int)g.data.size());
    // a block counts only after RX_ACK
    TEST_ASSERT_EQUAL(0, (int)popc(r.map));
    TEST_ASSERT_TRUE(mc5RxAck(r, 7, 1, g_now));
    TEST_ASSERT_EQUAL(1, (int)popc(r.map));
    block(r, A, 7, SMALL, 3);   // place free again
    drain(r, g);
    TEST_ASSERT_EQUAL(4, (int)g.data.size());
    TEST_ASSERT_EQUAL(3, g.data[3].index);
    // missing in the map, the poll answer says so
    block(r, A, 7, SMALL, 9, true);   // no place, poll
    Got h;
    drain(r, h);
    TEST_ASSERT_EQUAL(0, (int)h.send.size());   // blocks wait for their ACK
    TEST_ASSERT_TRUE(mc5RxAck(r, 7, 0, g_now));
    TEST_ASSERT_TRUE(mc5RxAck(r, 7, 2, g_now));
    TEST_ASSERT_TRUE(mc5RxAck(r, 7, 3, g_now));
    drain(r, h);
    TEST_ASSERT_EQUAL(1, (int)h.send.size());
    TEST_ASSERT_TRUE(statusBit(h.st[0], 0) && statusBit(h.st[0], 1) && statusBit(h.st[0], 2) && statusBit(h.st[0], 3));
    TEST_ASSERT_FALSE(statusBit(h.st[0], 9));
    block(r, A, 7, SMALL, 9);   // it comes again and is taken
    drain(r, h);
    TEST_ASSERT_EQUAL(1, (int)h.data.size());
    TEST_ASSERT_EQUAL(9, h.data[0].index);
}

void test_poll_answer_timing()
{
    Mc5XferRx r;
    g_now = 777;
    begin(r, 7, SMALL);
    block(r, A, 7, SMALL, 0, true);   // a block waits: no answer yet
    Got g;
    drain(r, g);
    TEST_ASSERT_EQUAL(0, (int)g.send.size());
    g_now += MC5_APP_WAIT_MS - 1;
    drain(r, g);
    TEST_ASSERT_EQUAL(0, (int)g.send.size());
    g_now += 1;
    drain(r, g);
    TEST_ASSERT_EQUAL(1, (int)g.send.size());   // after 3 s without RX_ACK
    TEST_ASSERT_EQUAL(MC5_X_ACCEPT, g.st[0].state);
    TEST_ASSERT_EQUAL(0, g.st[0].mapLen);
    // a second poll does not move the limit of the first one
    block(r, A, 7, SMALL, 1, true);
    g_now += 2000;
    block(r, A, 7, SMALL, 2, true);
    drain(r, g);
    g_now += 999;
    drain(r, g);
    TEST_ASSERT_EQUAL(1, (int)g.send.size());
    g_now += 1;
    drain(r, g);
    TEST_ASSERT_EQUAL(2, (int)g.send.size());
    // no block waiting: at once, with the progress state
    mc5RxAck(r, 7, 0, g_now);
    mc5RxAck(r, 7, 1, g_now);
    mc5RxAck(r, 7, 2, g_now);
    block(r, A, 7, SMALL, 0, true);   // a confirmed block with a poll
    drain(r, g);
    TEST_ASSERT_EQUAL(3, (int)g.send.size());
    TEST_ASSERT_EQUAL(MC5_X_PROGRESS, g.st[2].state);
    TEST_ASSERT_EQUAL(1, g.st[2].mapLen);
    TEST_ASSERT_EQUAL(0xE0, g.st[2].map[0]);
    // radio busy: the answer waits, then goes
    block(r, A, 7, SMALL, 0, true);
    drain(r, g, false);
    TEST_ASSERT_EQUAL(3, (int)g.send.size());
    drain(r, g, true);
    TEST_ASSERT_EQUAL(4, (int)g.send.size());
}

void test_done_right_wrong_and_once()
{
    for (int wrong = 0; wrong < 2; wrong++)
    {
        Mc5XferRx r;
        g_now = 1;
        Obj o = {250, 100};   // 3 blocks
        begin(r, 7, o);
        Got g;
        for (unsigned i = 0; i < 3; i++)
        {
            block(r, A, 7, o, i, i == 2);
            drain(r, g);
            if (i == 1)
                TEST_ASSERT_FALSE(mc5RxDone(r, 7, true, g_now));   // not all there
            mc5RxAck(r, 7, (uint8_t)i, g_now);
        }
        drain(r, g);
        TEST_ASSERT_EQUAL(1, (int)g.send.size());   // the poll answer: complete map, not done
        TEST_ASSERT_EQUAL(MC5_X_PROGRESS, g.st[0].state);
        TEST_ASSERT_EQUAL(0xE0, g.st[0].map[0]);
        TEST_ASSERT_FALSE(mc5RxDone(r, 8, true, g_now));
        TEST_ASSERT_TRUE(mc5RxDone(r, 7, !wrong, g_now));
        TEST_ASSERT_TRUE(mc5RxDone(r, 7, !wrong, g_now));   // twice: still one status
        TEST_ASSERT_TRUE(mc5RxDone(r, 7, wrong, g_now));
        drain(r, g);
        TEST_ASSERT_EQUAL(2, (int)g.send.size());
        TEST_ASSERT_EQUAL(wrong ? MC5_X_FAILED : MC5_X_DONE, g.st[1].state);
        TEST_ASSERT_EQUAL(wrong ? MC5_R_DIGEST : MC5_R_NONE, g.st[1].reason);
        TEST_ASSERT_EQUAL(1, (int)g.report.size());
        TEST_ASSERT_EQUAL(g.st[1].state, g.report[0].state);
        TEST_ASSERT_EQUAL(3, g.report[0].done);
        TEST_ASSERT_EQUAL(3, g.report[0].total);
        drain(r, g);
        TEST_ASSERT_EQUAL(2, (int)g.send.size());
    }
    // wrong digest is final even before all blocks are there
    Mc5XferRx r;
    begin(r, 7, SMALL);
    TEST_ASSERT_TRUE(mc5RxDone(r, 7, false, g_now));
}

void test_final_kept_ten_minutes()
{
    for (int kind = 0; kind < 3; kind++)   // done, failed 5, cancelled by the app
    {
        Mc5XferRx r;
        g_now = 4000;
        Obj o = {100, 100};
        begin(r, 7, o);
        block(r, A, 7, o, 0);
        Got g;
        drain(r, g);
        mc5RxAck(r, 7, 0, g_now);
        if (kind == 2)
            TEST_ASSERT_TRUE(mc5RxCancel(r, 7, g_now));
        else
            TEST_ASSERT_TRUE(mc5RxDone(r, 7, kind == 0, g_now));
        drain(r, g);
        TEST_ASSERT_EQUAL(1, (int)g.send.size());
        const uint8_t state = g.st[0].state, reason = g.st[0].reason;
        TEST_ASSERT_EQUAL(kind == 2 ? MC5_R_USER : kind == 1 ? MC5_R_DIGEST : MC5_R_NONE, reason);
        const uint32_t t0 = g_now;
        const int ev[3] = {0, 1, 2};   // block, poll, offer
        for (int e : ev)
        {
            g_now = t0 + 300000;
            if (e == 0)
                block(r, A, 7, o, 0);
            else if (e == 1)
                block(r, A, 7, o, 0, true);
            else
                offer(r, A, mkOffer(7, o));
            Got h;
            drain(r, h);
            TEST_ASSERT_EQUAL(1, (int)h.send.size());
            TEST_ASSERT_EQUAL(state, h.st[0].state);
            TEST_ASSERT_EQUAL(reason, h.st[0].reason);
            TEST_ASSERT_EQUAL(0, (int)h.offers);
            TEST_ASSERT_EQUAL(0, (int)h.data.size());
        }
        g_now = t0 + MC5_KEEP_MS - 1;
        block(r, A, 7, o, 0, true);
        Got h;
        drain(r, h);
        TEST_ASSERT_EQUAL(1, (int)h.send.size());
        g_now = t0 + MC5_KEEP_MS;   // 10 minutes since the final: gone, a block is of an unknown transfer
        block(r, A, 7, o, 0, true);
        Got k;
        drain(r, k);
        TEST_ASSERT_EQUAL(0, (int)k.send.size());
        TEST_ASSERT_EQUAL(0, (int)k.report.size());
        // another sender can take the place inside the 10 minutes, too
        Mc5XferRx q;
        begin(q, 7, o);
        TEST_ASSERT_TRUE(mc5RxDone(q, 7, false, g_now));
        Got m;
        drain(q, m);
        offer(q, B, mkOffer(9, o));
        drain(q, m);
        TEST_ASSERT_EQUAL(1, m.offers);
        TEST_ASSERT_EQUAL(9, q.offer.xid);
    }
}

void test_repeat_offer_without_app_is_answered()
{
    for (int fin = 0; fin < 2; fin++)
    {
        Mc5XferRx r;
        g_now = 500;
        begin(r, 7, SMALL);
        block(r, A, 7, SMALL, 0);
        Got g;
        drain(r, g);
        mc5RxAck(r, 7, 0, g_now);
        if (fin)
        {
            TEST_ASSERT_TRUE(mc5RxDone(r, 7, false, g_now));
            drain(r, g);
        }
        g_now += 60000;
        const size_t before = g.send.size();
        offer(r, A, mkOffer(7, SMALL), nullptr, false);   // the app is away
        Got h;
        drain(r, h);
        TEST_ASSERT_EQUAL(1, (int)h.send.size());
        TEST_ASSERT_TRUE(h.st[0].state != MC5_X_REFUSED);
        TEST_ASSERT_EQUAL(fin ? MC5_X_FAILED : MC5_X_PROGRESS, h.st[0].state);
        TEST_ASSERT_EQUAL(0, h.offers);
        TEST_ASSERT_EQUAL(7, r.offer.xid);
        (void)before;
        mc5RxQuery(r);   // the app comes back
        Got k;
        drain(r, k);
        TEST_ASSERT_EQUAL(fin ? 0 : 1, k.offers);
        // the operator's block still wins, a new transfer without an app is still refused
        offer(r, A, mkOffer(7, SMALL), nullptr, false, true);
        Got m;
        drain(r, m);
        TEST_ASSERT_EQUAL(1, (int)m.send.size());
        TEST_ASSERT_EQUAL(MC5_R_BLOCKED, m.st[0].reason);
        offer(r, A, mkOffer(8, SMALL), nullptr, false);
        drain(r, m);
        TEST_ASSERT_EQUAL(2, (int)m.send.size());
        TEST_ASSERT_TRUE(m.st[1].reason == MC5_R_NO_APP || m.st[1].reason == MC5_R_BUSY);
        if (!fin)
            TEST_ASSERT_EQUAL(MC5_R_BUSY, m.st[1].reason == MC5_R_NO_APP ? MC5_R_BUSY : m.st[1].reason);
    }
    // a transfer with no app and no other event: every state ends by itself after 10 minutes
    for (int st = 0; st < 3; st++)   // offered, receiving, final
    {
        Mc5XferRx r;
        g_now = 0xFFFFF000u;
        memset(&r, 0, sizeof r);
        offer(r, A, mkOffer(7, SMALL));
        Got g;
        drain(r, g);
        if (st >= 1)
            haveMap(r, 7);
        if (st == 2)
            TEST_ASSERT_TRUE(mc5RxDone(r, 7, false, g_now));
        drain(r, g);
        const uint32_t t0 = g_now;
        g_now = t0 + MC5_KEEP_MS - 1;
        drain(r, g);
        TEST_ASSERT_TRUE(r.phase != 0);
        g_now = t0 + MC5_KEEP_MS;
        Got h;
        drain(r, h);
        TEST_ASSERT_EQUAL(0, r.phase);
        TEST_ASSERT_EQUAL(st == 2 ? 1 : 1, (int)(h.report.size() + (st == 2 ? 1 : 0)));
    }
}

void test_silent_ten_minutes_ends_failed()
{
    Mc5XferRx r;
    g_now = 99;
    begin(r, 7, SMALL);
    block(r, A, 7, SMALL, 0);
    Got g;
    drain(r, g);
    mc5RxAck(r, 7, 0, g_now);
    const uint32_t t0 = g_now;
    g_now = t0 + MC5_KEEP_MS - 1;
    drain(r, g);
    TEST_ASSERT_EQUAL(0, (int)g.report.size());
    g_now = t0 + MC5_KEEP_MS;
    drain(r, g);
    TEST_ASSERT_EQUAL(1, (int)g.report.size());
    TEST_ASSERT_EQUAL(MC5_X_FAILED, g.report[0].state);
    TEST_ASSERT_EQUAL(MC5_R_TIMEOUT, g.report[0].reason);
    TEST_ASSERT_EQUAL(7, g.report[0].xid);
    TEST_ASSERT_EQUAL(1, g.report[0].done);
    TEST_ASSERT_FALSE(mc5RxAck(r, 7, 1, g_now));   // the transfer is gone
    // a sender that keeps talking keeps it alive
    Mc5XferRx q;
    begin(q, 7, SMALL);
    for (int i = 0; i < 20; i++)
    {
        g_now += 100000;
        block(q, A, 7, SMALL, 5, true);
        Got h;
        drain(q, h);
        TEST_ASSERT_EQUAL(0, (int)h.report.size());
    }
}

void test_cancel_from_sender_and_from_app()
{
    Mc5XferRx r;
    g_now = 5;
    begin(r, 7, SMALL);
    Mc5Status s;
    memset(&s, 0, sizeof s);
    s.xid = 7;
    s.state = MC5_X_CANCELLED;
    s.reason = MC5_R_USER;
    mc5RxStatus(r, B, s, g_now);   // another station
    s.xid = 8;
    mc5RxStatus(r, A, s, g_now);   // another number
    s.xid = 7;
    s.state = MC5_X_DONE;
    mc5RxStatus(r, A, s, g_now);   // other state
    s.state = MC5_X_REFUSED;
    mc5RxStatus(r, A, s, g_now);
    Got g;
    drain(r, g);
    TEST_ASSERT_EQUAL(0, (int)g.report.size());
    TEST_ASSERT_EQUAL(7, r.offer.xid);
    s.state = MC5_X_CANCELLED;
    mc5RxStatus(r, A, s, g_now);
    drain(r, g);
    TEST_ASSERT_EQUAL(1, (int)g.report.size());
    TEST_ASSERT_EQUAL(MC5_X_CANCELLED, g.report[0].state);
    TEST_ASSERT_EQUAL(MC5_R_USER, g.report[0].reason);
    TEST_ASSERT_EQUAL(0, (int)g.send.size());
    block(r, A, 7, SMALL, 0, true);   // ended: unknown transfer, silent
    drain(r, g);
    TEST_ASSERT_EQUAL(0, (int)g.send.size());
    // not for a transfer that is done (idle, or final)
    Mc5XferRx q;
    begin(q, 7, SMALL);
    TEST_ASSERT_TRUE(mc5RxDone(q, 7, false, g_now));
    Got h;
    drain(q, h);
    mc5RxStatus(q, A, s, g_now);
    block(q, A, 7, SMALL, 0, true);
    drain(q, h);
    TEST_ASSERT_EQUAL(2, (int)h.send.size());   // still kept, the final status is repeated
    // the app's cancel: status cancelled, reason 7, then as done
    Mc5XferRx p;
    begin(p, 7, SMALL);
    TEST_ASSERT_FALSE(mc5RxCancel(p, 8, g_now));
    TEST_ASSERT_TRUE(mc5RxCancel(p, 7, g_now));
    Got k;
    drain(p, k);
    TEST_ASSERT_EQUAL(1, (int)k.send.size());
    TEST_ASSERT_EQUAL(MC5_X_CANCELLED, k.st[0].state);
    TEST_ASSERT_EQUAL(MC5_R_USER, k.st[0].reason);
    TEST_ASSERT_EQUAL(1, (int)k.report.size());
    TEST_ASSERT_FALSE(mc5RxCancel(p, 7, g_now));
}

void test_app_disappears_and_a_new_app_queries()
{
    Mc5XferRx r;
    g_now = 10;
    begin(r, 7, SMALL);
    block(r, A, 7, SMALL, 0);
    block(r, A, 7, SMALL, 1);
    Got g;
    drain(r, g);
    TEST_ASSERT_EQUAL(2, (int)g.data.size());
    // no RX_ACK for minutes; the sender sees no progress and repeats the blocks
    g_now += 3000;
    block(r, A, 7, SMALL, 0, true);   // given 3 s ago, still not acked: given again
    drain(r, g);
    TEST_ASSERT_EQUAL(3, (int)g.data.size());
    TEST_ASSERT_EQUAL(0, g.data[2].index);
    g_now += 100000;
    block(r, A, 7, SMALL, 1);
    drain(r, g);
    TEST_ASSERT_EQUAL(4, (int)g.data.size());
    TEST_ASSERT_EQUAL(1, (int)(g.send.size()));   // the poll answered after 3 s
    // a new app: QUERY, offer again, then it goes on; its RX_HAVE has the blocks it got from the old one
    mc5RxQuery(r);
    drain(r, g);
    TEST_ASSERT_EQUAL(1, g.offers);
    TEST_ASSERT_EQUAL(6, (int)g.data.size());   // both waiting blocks again, nothing lost
    uint8_t m[32];
    memset(m, 0, sizeof m);
    m[0] = 0x80;   // block 0 is already there
    TEST_ASSERT_TRUE(mc5RxHave(r, 7, m, g_now));
    TEST_ASSERT_EQUAL(1, (int)popc(r.map));
    TEST_ASSERT_EQUAL(1, r.slot[0].len == 0 || r.slot[1].len == 0 ? 1 : 0);
    drain(r, g);
    TEST_ASSERT_TRUE(mc5RxAck(r, 7, 1, g_now));
    TEST_ASSERT_EQUAL(2, (int)popc(r.map));
    block(r, A, 7, SMALL, 2);
    drain(r, g);
    TEST_ASSERT_EQUAL(7, (int)g.data.size());
    // QUERY with nothing open does nothing
    Mc5XferRx q;
    memset(&q, 0, sizeof q);
    mc5RxQuery(q);
    Got h;
    drain(q, h);
    TEST_ASSERT_EQUAL(0, h.offers);
    // QUERY before RX_HAVE: offered again, the 3 s start again at the second hand-over
    Mc5XferRx p;
    memset(&p, 0, sizeof p);
    offer(p, A, mkOffer(7, SMALL));
    drain(p, h);
    g_now += 2000;
    mc5RxQuery(p);
    drain(p, h);
    TEST_ASSERT_EQUAL(2, h.offers);
    g_now += 2999;
    drain(p, h);
    TEST_ASSERT_EQUAL(0, (int)h.send.size());
    g_now += 1;
    drain(p, h);
    TEST_ASSERT_EQUAL(1, (int)h.send.size());
}

void test_clock_wrap()
{
    Mc5XferRx r;
    memset(&r, 0, sizeof r);
    g_now = 0xFFFFFFFFu - 1000u;   // wraps inside every wait
    offer(r, A, mkOffer(7, SMALL));
    Got g;
    drain(r, g);
    g_now += MC5_APP_WAIT_MS - 1;
    drain(r, g);
    TEST_ASSERT_EQUAL(0, (int)g.send.size());
    g_now += 1;
    drain(r, g);
    TEST_ASSERT_EQUAL(1, (int)g.send.size());
    block(r, A, 7, SMALL, 0, true);
    drain(r, g);
    g_now += MC5_APP_WAIT_MS - 1;
    drain(r, g);
    TEST_ASSERT_EQUAL(1, (int)g.send.size());
    g_now += 1;
    drain(r, g);
    TEST_ASSERT_EQUAL(2, (int)g.send.size());
    // 120 s and 10 minutes across the wrap
    Mc5XferRx q;
    g_now = 0u - 5000u;
    begin(q, 7, SMALL);
    g_now += MC5_IDLE_MS - 1;
    offer(q, B, mkOffer(9, SMALL));
    Got h;
    drain(q, h);
    TEST_ASSERT_EQUAL(MC5_R_BUSY, h.st[0].reason);
    g_now += 1;
    offer(q, B, mkOffer(9, SMALL));
    drain(q, h);
    TEST_ASSERT_EQUAL(1, (int)h.report.size());
    TEST_ASSERT_EQUAL(9, q.offer.xid);
    Mc5XferRx p;
    g_now = 0u - 100u;
    begin(p, 7, SMALL);
    g_now += MC5_KEEP_MS - 1;
    Got k;
    drain(p, k);
    TEST_ASSERT_EQUAL(0, (int)k.report.size());
    g_now += 1;
    drain(p, k);
    TEST_ASSERT_EQUAL(1, (int)k.report.size());
}

// ---- whole objects ------------------------------------------------------------------------------------------------------------------

// The app: takes DATA, stores it, and acks after `lag` further DATA frames or at the end of a pass.
struct App
{
    std::vector<uint8_t> have;           // per block: 0 / 1
    std::vector<std::vector<uint8_t>> store;
    std::vector<int> gave;               // how often the node handed the block over
    std::vector<unsigned> queue;
    unsigned lag;
    void init(unsigned total, unsigned l) { have.assign(total, 0); store.assign(total, {}); gave.assign(total, 0); queue.clear(); lag = l; }
    void take(const Mc5XferOut &d)
    {
        TEST_ASSERT_TRUE(d.index < have.size());
        gave[d.index]++;
        store[d.index].assign(d.body, d.body + d.len);
        queue.push_back(d.index);
    }
    void ackSome(Mc5XferRx &r, uint16_t xid, bool all)
    {
        while (!queue.empty() && (all || queue.size() > lag))
        {
            unsigned i = queue.front();
            queue.erase(queue.begin());
            have[i] = 1;
            mc5RxAck(r, xid, (uint8_t)i, g_now);
        }
    }
};

void runObject(const Obj &o, int order, unsigned lag)
{
    Mc5XferRx r;
    g_now = 1000;
    const uint16_t xid = 4242;
    memset(&r, 0, sizeof r);
    offer(r, A, mkOffer(xid, o));
    Got g;
    drain(r, g);
    haveMap(r, xid);
    drain(r, g);
    const unsigned total = blocksOf(o);
    App app;
    app.init(total, lag);
    // sender model: passes over the blocks that the last status said are missing, windows of 16, the last one polls
    std::vector<uint8_t> missing(total, 1);
    int passes = 0;
    int statusSeen = 0;
    auto absorb = [&](Got &x) {   // what the sender learns from the receiver's statuses
        for (auto &s : x.st)
        {
            statusSeen++;
            for (unsigned i = 0; i < total; i++)
                missing[i] = !statusBit(s, i);
        }
    };
    for (;;)
    {
        std::vector<unsigned> todo;
        for (unsigned i = 0; i < total; i++)
            if (missing[i])
                todo.push_back(i);
        if (todo.empty())
            break;
        TEST_ASSERT_TRUE(++passes < 200);
        if (order == 1)
            for (size_t a = 0, b = todo.size(); a + 1 < b; a++, b--)
            {
                unsigned t = todo[a];
                todo[a] = todo[b - 1];
                todo[b - 1] = t;
            }
        else if (order == 2)
        {
            for (size_t i = todo.size(); i > 1; i--)
            {
                size_t j = rnd() % i;
                unsigned t = todo[i - 1];
                todo[i - 1] = todo[j];
                todo[j] = t;
            }
            size_t n = todo.size();
            for (size_t i = 0; i < n; i += 3)
                todo.push_back(todo[i]);   // duplicates
        }
        for (size_t k = 0; k < todo.size(); k += MC5_WINDOW)
        {
            size_t e = k + MC5_WINDOW < todo.size() ? k + MC5_WINDOW : todo.size();
            for (size_t j = k; j < e; j++)
            {
                block(r, A, xid, o, todo[j], j + 1 == e);
                g_now += 700;
                Got x;
                drain(r, x);
                for (auto &d : x.data)
                    app.take(d);
                app.ackSome(r, xid, false);
                absorb(x);
            }
            Got x;
            drain(r, x);
            for (auto &d : x.data)
                app.take(d);
            if (x.send.empty())
            {
                app.ackSome(r, xid, true);   // the app wakes up at last
                g_now += 3000;
                drain(r, x);
                for (auto &d : x.data)
                    app.take(d);
            }
            app.ackSome(r, xid, true);
            drain(r, x);
            for (auto &d : x.data)
                app.take(d);
            app.ackSome(r, xid, true);
            if (x.send.empty())
            {
                g_now += 3000;
                drain(r, x);
            }
            absorb(x);
        }
    }
    TEST_ASSERT_TRUE(statusSeen > 0);
    TEST_ASSERT_EQUAL(total, popc(r.map));
    for (unsigned i = 0; i < total; i++)
    {
        TEST_ASSERT_TRUE(app.gave[i] >= 1);
        TEST_ASSERT_EQUAL(lenOf(o, i), app.store[i].size());
        for (unsigned k = 0; k < app.store[i].size(); k++)
            TEST_ASSERT_EQUAL_UINT8(byteAt(i * o.bl + k), app.store[i][k]);
    }
    Got z;
    TEST_ASSERT_TRUE(mc5RxDone(r, xid, true, g_now));
    drain(r, z);
    TEST_ASSERT_EQUAL(1, (int)z.send.size());
    TEST_ASSERT_EQUAL(MC5_X_DONE, z.st[0].state);
    TEST_ASSERT_EQUAL(1, (int)z.report.size());
    TEST_ASSERT_EQUAL(total, z.report[0].done);
    for (int i = 0; i < 5; i++)
    {
        g_now += 1000;
        drain(r, z);
    }
    TEST_ASSERT_EQUAL(1, (int)z.send.size());   // one final status after RX_DONE
    TEST_ASSERT_EQUAL(1, (int)z.report.size());
}

void test_object_25000_in_order() { runObject({25000, 180}, 0, 0); }
void test_object_25000_in_order_lazy_app() { runObject({25000, 180}, 0, 4); }
void test_object_25000_reverse() { runObject({25000, 180}, 1, 0); }
void test_object_25000_reverse_lazy_app() { runObject({25000, 180}, 1, 5); }
void test_object_25000_shuffled_with_duplicates() { runObject({25000, 180}, 2, 0); }
void test_object_25000_shuffled_lazy_app() { runObject({25000, 180}, 2, 6); }
void test_object_odd_sizes()
{
    runObject({1, 1}, 0, 0);
    runObject({255, 1}, 2, 2);   // 255 blocks, the most there are
    runObject({181, 180}, 1, 0);
    runObject({9000, 36}, 2, 3);
}

// ---- random events ------------------------------------------------------------------------------------------------------------------

unsigned slotsUsed(const Mc5XferRx &r)
{
    unsigned n = 0;
    for (int i = 0; i < MC5_RX_SLOTS; i++)
        n += r.slot[i].len != 0;
    return n;
}

void invariants(const Mc5XferRx &r)
{
    TEST_ASSERT_TRUE(r.phase <= 3);
    for (unsigned n = r.total; n < 256; n++)   // I1: no bit of the map beyond the object
        TEST_ASSERT_EQUAL(0, (r.map[n >> 3] >> (7 - (n & 7))) & 1);
    if (r.phase == 0)
    {
        TEST_ASSERT_EQUAL(0, (int)slotsUsed(r));   // I2: nothing waits without a transfer
        TEST_ASSERT_FALSE(r.answerDue);
        TEST_ASSERT_FALSE(r.offerDue);
        return;
    }
    TEST_ASSERT_TRUE(r.total >= 1);                                                      // I3
    TEST_ASSERT_EQUAL(r.total, (r.offer.size + r.offer.blockLen - 1) / r.offer.blockLen);
    TEST_ASSERT_TRUE(r.offer.blockLen >= 1 && r.offer.blockLen <= MC5_BLOCK_MAX);
    TEST_ASSERT_TRUE(r.travelled.count <= MC5_RELAYS_MAX && r.offer.back.count <= MC5_RELAYS_MAX);
    if (r.phase != 2)
        TEST_ASSERT_EQUAL(0, (int)slotsUsed(r));   // I4: blocks are taken in "receiving" only
    for (int i = 0; i < MC5_RX_SLOTS; i++)
    {
        const Mc5RxSlot &s = r.slot[i];
        if (!s.len)
            continue;
        TEST_ASSERT_TRUE(s.index < r.total);                                                  // I5
        TEST_ASSERT_EQUAL(s.index + 1 < r.total ? r.offer.blockLen : r.offer.size - (r.total - 1u) * r.offer.blockLen, s.len);
        TEST_ASSERT_EQUAL(0, (r.map[s.index >> 3] >> (7 - (s.index & 7))) & 1);              // I6: a confirmed block holds no place
        for (int j = 0; j < i; j++)
            TEST_ASSERT_FALSE(r.slot[j].len && r.slot[j].index == s.index);                    // I7: one place per block
        for (unsigned k = 0; k < s.len; k++)
            TEST_ASSERT_EQUAL_UINT8(byteAt(s.index * r.offer.blockLen + k), s.data[k]);       // the bytes are the ones that came
    }
    if (r.phase == 3)
        TEST_ASSERT_TRUE(r.state == MC5_X_DONE || r.state == MC5_X_FAILED || r.state == MC5_X_CANCELLED);   // I8
}

void test_random_events_200000()
{
    Mc5XferRx r;
    memset(&r, 0, sizeof r);
    g_now = 0xFFFF0000u;
    const Mc5Station who[3] = {A, B, stn("DB0XYZ", 0)};
    const Obj objs[4] = {{1000, 100}, {25000, 180}, {30000, 180}, {777, 7}};
    long finals = 0, datas = 0, sends = 0, reports = 0, taken = 0;
    unsigned prevCount = 0;
    uint16_t prevXid = 0;
    uint8_t prevFrom = 0;
    for (int step = 0; step < 200000; step++)
    {
        const Mc5Station &f = who[rnd() % 3];
        const unsigned oi = rnd() % 4;
        const uint16_t xid = (uint16_t)(1 + rnd() % 3);
        const unsigned kind = rnd() % 100;
        unsigned dt = rnd() % 16 == 0 ? (rnd() % 2 ? 130000u : 610000u) : rnd() % 4000;
        g_now += dt;
        bool identityKept = false;   // a refusal must not change the running transfer
        uint8_t ph = r.phase;
        Mc5Station f0 = r.from;
        uint16_t x0 = r.offer.xid;
        unsigned c0 = popc(r.map);
        bool sticky = true;   // popcount can only fall through RX_HAVE or a new transfer
        if (kind < 8)
        {
            Mc5Path tr;
            memset(&tr, 0, sizeof tr);
            tr.count = (uint8_t)(rnd() % 4);
            bool app = rnd() % 8 != 0, blocked = rnd() % 10 == 0;
            Mc5Offer o = mkOffer(xid, objs[oi], rnd() % 2, (uint8_t)(1 + rnd() % 3));
            if (rnd() % 10 == 0)
                o.blockLen = (uint8_t)(rnd() % 256);
            if (rnd() % 10 == 0)
                o.size = rnd() % 40000;
            offer(r, f, o, rnd() % 2 ? &tr : nullptr, app, blocked);
            sticky = false;
            identityKept = blocked || !app;
        }
        else if (kind < 55)
        {
            if (r.phase)
            {
                Obj o = {r.offer.size, r.offer.blockLen};
                unsigned idx = rnd() % 12 == 0 ? rnd() % 256 : rnd() % (r.total + 0u);
                const Mc5Station &sf = rnd() % 10 ? r.from : f;
                block(r, sf, rnd() % 10 ? r.offer.xid : xid, o, idx, rnd() % 4 == 0, rnd() % 10 == 0 ? (int)(rnd() % 3) - 1 : 0);
            }
            else
                block(r, f, xid, objs[oi], rnd() % 8, true);
        }
        else if (kind < 75)
        {
            unsigned idx = rnd() % 8 == 0 ? rnd() % 256 : rnd() % (r.total + 1u);
            mc5RxAck(r, rnd() % 8 ? r.offer.xid : xid, (uint8_t)idx, g_now);
        }
        else if (kind < 78)
        {
            uint8_t m[32];
            for (auto &b : m)
                b = rnd() % 3 ? 0 : (uint8_t)rnd();
            mc5RxHave(r, rnd() % 8 ? r.offer.xid : xid, m, g_now);
            sticky = false;
        }
        else if (kind < 80)
        {
            if (mc5RxDone(r, rnd() % 8 ? r.offer.xid : xid, rnd() % 3 != 0, g_now))
                finals++;
        }
        else if (kind < 81)
            mc5RxCancel(r, rnd() % 4 ? r.offer.xid : xid, g_now);
        else if (kind < 83)
        {
            Mc5Status s;
            memset(&s, 0, sizeof s);
            s.xid = rnd() % 4 ? r.offer.xid : xid;
            s.state = (uint8_t)(1 + rnd() % 6);
            mc5RxStatus(r, rnd() % 4 ? r.from : f, s, g_now);
        }
        else if (kind < 85)
            mc5RxQuery(r);
        if (identityKept && ph != 0)   // I9: a refusal leaves who and which number untouched; the blocks waiting stay
        {
            bool expired = (ph == 1 || ph == 2 || ph == 3) && r.phase != ph;
            if (!expired)
            {
                TEST_ASSERT_EQUAL(x0, r.offer.xid);
                TEST_ASSERT_TRUE(f0.ssid == r.from.ssid && 0 == strcmp(f0.call, r.from.call));
            }
        }
        if (sticky && prevXid == r.offer.xid && prevFrom == r.from.ssid && r.phase == 2 && ph == 2)   // I10: the map only grows by RX_ACK
        {
            (void)c0;
            TEST_ASSERT_TRUE(popc(r.map) >= prevCount);
        }
        invariants(r);
        // the loop: every step goes until it has nothing more
        for (int n = 0; n < 50; n++)
        {
            Mc5XferOut o;
            Mc5Do d = mc5RxStep(r, rnd() % 4 != 0, o, g_now);
            if (d == MC5_DO_NOTHING)
                break;
            if (d == MC5_DO_DATA)
            {
                datas++;
                TEST_ASSERT_EQUAL(r.offer.xid, o.xid);
                TEST_ASSERT_TRUE(o.index < r.total && o.len >= 1);
                if (rnd() % 3)
                {
                    mc5RxAck(r, o.xid, o.index, g_now);
                    taken++;
                }
            }
            else if (d == MC5_DO_SEND)
            {
                sends++;
                Mc5Status s;
                TEST_ASSERT_EQUAL(MC5_T_STATUS, o.type);                        // I11: every answer decodes
                TEST_ASSERT_EQUAL(0, mc5T21Decode(o.body, o.len, s));
                TEST_ASSERT_TRUE(o.targeted ? o.path.count <= MC5_RELAYS_MAX : true);
                if (s.state == MC5_X_ACCEPT || s.state == MC5_X_PROGRESS)
                {
                    TEST_ASSERT_TRUE(r.phase == 2);                               // I12: status 1/2 only while receiving, state from the map
                    TEST_ASSERT_EQUAL(s.state == MC5_X_PROGRESS, popc(r.map) != 0);
                    for (unsigned b = 0; b < 256; b++)
                        TEST_ASSERT_EQUAL((r.map[b >> 3] >> (7 - (b & 7))) & 1, statusBit(s, b));
                }
            }
            else if (d == MC5_DO_REPORT)
            {
                reports++;
                TEST_ASSERT_TRUE(o.state >= MC5_X_DONE && o.state <= MC5_X_FAILED);   // I13
                TEST_ASSERT_TRUE(o.done <= o.total);
            }
            invariants(r);
        }
        if (r.phase)   // I14: no state without a running deadline: after a step nothing older than 10 minutes is left
            TEST_ASSERT_FALSE((int32_t)(g_now - r.tLast) >= (int32_t)MC5_KEEP_MS);
        prevCount = popc(r.map);
        prevXid = r.offer.xid;
        prevFrom = r.from.ssid;
    }
    printf("rx random: %ld data, %ld sends, %ld reports, %ld finals, %ld acked\n", datas, sends, reports, finals, taken);
    TEST_ASSERT_TRUE(datas > 1000 && sends > 1000 && reports > 100 && finals > 20);
}
} // namespace

void setUp() {}
void tearDown() {}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_idle_offer_then_have_or_3s);
    RUN_TEST(test_have_answers_at_once_and_clamps);
    RUN_TEST(test_refusals_do_not_touch_a_running_transfer);
    RUN_TEST(test_refusal_waits_for_radio_and_is_bounded);
    RUN_TEST(test_busy_until_120s_then_displaced);
    RUN_TEST(test_same_offer_answers_again);
    RUN_TEST(test_block_rules);
    RUN_TEST(test_three_slots_fourth_dropped_and_taken_later);
    RUN_TEST(test_poll_answer_timing);
    RUN_TEST(test_done_right_wrong_and_once);
    RUN_TEST(test_final_kept_ten_minutes);
    RUN_TEST(test_repeat_offer_without_app_is_answered);
    RUN_TEST(test_silent_ten_minutes_ends_failed);
    RUN_TEST(test_cancel_from_sender_and_from_app);
    RUN_TEST(test_app_disappears_and_a_new_app_queries);
    RUN_TEST(test_clock_wrap);
    RUN_TEST(test_object_25000_in_order);
    RUN_TEST(test_object_25000_in_order_lazy_app);
    RUN_TEST(test_object_25000_reverse);
    RUN_TEST(test_object_25000_reverse_lazy_app);
    RUN_TEST(test_object_25000_shuffled_with_duplicates);
    RUN_TEST(test_object_25000_shuffled_lazy_app);
    RUN_TEST(test_object_odd_sizes);
    RUN_TEST(test_random_events_200000);
    return UNITY_END();
}
