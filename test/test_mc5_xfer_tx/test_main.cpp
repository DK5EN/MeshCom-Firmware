// MC5-APP-01: outgoing transfer, src/mc5_xfer_tx.cpp. One test per row of the sender table, timeouts just before and after, clock wrap,
// foreign senders and numbers, a simulated chain (25,000 bytes), and 200,000 random steps with invariants after every step.
#include <unity.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <vector>

#include "mc5_xfer.h"

void setUp(void) {}
void tearDown(void) {}

namespace
{
const uint32_t T0 = 0xFFFFF000u;   // every test starts shortly before the wrap of the 32 bit clock
const uint16_t XID = 0x1234;

uint32_t fakeAir(size_t n) { return (uint32_t)n * 10u + 50u; }   // ms; linear, so the longer frame is the longer wait

// The estimate of the frame length the module hands to air(): body, 20 header bytes, 2 per relay hash.
size_t frameLen(size_t body, unsigned R) { return body + 20u + 2u * R; }
uint32_t waitFlood() { return 3000u + 10u * (fakeAir(150) + MC5_HOLD_F_MAX_MS) + 2000u; }
uint32_t waitTarg(unsigned R) { return 3000u + 2u * (R + 1u) * (fakeAir(242) + MC5_HOLD_T_MAX_MS) + 2000u; }
uint32_t share(size_t body, unsigned R) { return 2u * (R + 1u) * fakeAir(frameLen(body, R)); }

uint64_t g_rng = 0x9E3779B97F4A7C15ull;
uint32_t rnd()
{
    g_rng ^= g_rng << 13;
    g_rng ^= g_rng >> 7;
    g_rng ^= g_rng << 17;
    return (uint32_t)(g_rng >> 16);
}

uint8_t pat(unsigned idx, unsigned j) { return (uint8_t)(idx * 37u + j * 11u + 5u); }

Mc5Station rxStation()
{
    Mc5Station s;
    memset(&s, 0, sizeof s);
    strcpy(s.call, "DL1ABC");
    s.ssid = 2;
    return s;
}

Mc5Offer mkOffer(uint32_t size, uint8_t bl, uint16_t xid = XID)
{
    Mc5Offer o;
    memset(&o, 0, sizeof o);
    o.to = rxStation();
    o.xid = xid;
    o.kind = MC5_K_IMAGE;
    o.format = MC5_FMT_JPEG;
    o.size = size;
    o.blockLen = bl;
    for (int i = 0; i < 8; i++)
        o.digest[i] = (uint8_t)(0xA0 + i);
    strcpy(o.name, "pic.jpg");
    return o;
}

Mc5Path mkPath(unsigned n, uint16_t base)
{
    Mc5Path p;
    memset(&p, 0, sizeof p);
    p.count = (uint8_t)n;
    for (unsigned i = 0; i < n && i < MC5_RELAYS_MAX; i++)
        p.hash[i] = (uint16_t)(base + i);
    return p;
}

Mc5Status mkStatus(const std::vector<int> &blocks, uint8_t state = MC5_X_PROGRESS, int R = -1, uint16_t xid = XID, uint8_t reason = 0)
{
    Mc5Status s;
    memset(&s, 0, sizeof s);
    s.to = rxStation();   // not checked by the sender
    s.xid = xid;
    s.state = state;
    s.reason = reason;
    for (size_t i = 0; i < blocks.size(); i++)
    {
        s.map[blocks[i] >> 3] |= (uint8_t)(0x80 >> (blocks[i] & 7));
        if ((unsigned)(blocks[i] >> 3) + 1 > s.mapLen)
            s.mapLen = (uint8_t)((blocks[i] >> 3) + 1);
    }
    if (R >= 0)
    {
        s.hasPath = true;
        s.path = mkPath((unsigned)R, 0x100);
    }
    return s;
}

std::vector<int> range(int a, int b)   // a .. b-1
{
    std::vector<int> v;
    for (int i = a; i < b; i++)
        v.push_back(i);
    return v;
}

// ---- a rig for the table rows: the test is the clock, the radio, the app and the receiver ----
struct Rig
{
    Mc5XferTx t;
    Mc5XferOut o;
    uint32_t now;
    unsigned R;
    Rig() : now(T0), R(2) { memset(&t, 0, sizeof t); memset(&o, 0, sizeof o); }
    // The radio is part of the rig: a frame handed over is sent at once, the clock moves to the end of its transmission and mc5TxSent()
    // is called there (as src/mc5_app.cpp does). sendAir = airtime of the last frame; it counts when a test counts from the start.
    uint32_t sendAir = 0;
    bool autoSent = true, autoEcho = true;
    Mc5Do step(bool free = true)
    {
        memset(&o, 0, sizeof o);
        Mc5Do d = mc5TxStep(t, free, o, now);
        if (d == MC5_DO_SEND)
        {
            sendAir = fakeAir(frameLen(o.len, o.targeted ? t.path.count : 0u));
            if (autoSent)
            {
                now += sendAir;
                mc5TxSent(t, true, now);
                if (autoEcho)
                    t.waitEcho = false;   // the relay was heard in time: only the channel share counts
            }
        }
        return d;
    }
    void expectNothing(bool free = true) { TEST_ASSERT_EQUAL(MC5_DO_NOTHING, step(free)); }
    void start(uint32_t size = 1000, uint8_t bl = 100) { TEST_ASSERT_TRUE(mc5TxStart(t, mkOffer(size, bl), fakeAir, now)); }
    void status(const Mc5Status &s) { mc5TxStatus(t, rxStation(), s, now); }
    // The status of the answer to the flooded offer, with the way back.
    void accept(const std::vector<int> &blocks = std::vector<int>())
    {
        mc5TxBackPath(t, mkPath(R, 0x200));
        status(mkStatus(blocks, MC5_X_ACCEPT, (int)R));
    }
    // flooded offer out, accept in, targeted offer out, accept in: ready to ask the app
    void toSend(uint32_t size = 1000, uint8_t bl = 100)
    {
        start(size, bl);
        TEST_ASSERT_EQUAL(MC5_DO_SEND, step());
        accept();
        TEST_ASSERT_EQUAL(MC5_DO_REPORT, step());   // accepted
        TEST_ASSERT_EQUAL(MC5_DO_SEND, step());
        TEST_ASSERT_TRUE(o.targeted);
        status(mkStatus(range(0, 0), MC5_X_ACCEPT));
        TEST_ASSERT_EQUAL(MC5_DO_REPORT, step());   // accepted
    }
    // Give the app's answer for what was asked.
    void give(unsigned idx)
    {
        std::vector<uint8_t> d(idx + 1 < t.total ? t.offer.blockLen : t.offer.size - (t.total - 1u) * t.offer.blockLen);
        for (size_t j = 0; j < d.size(); j++)
            d[j] = pat(idx, (unsigned)j);
        TEST_ASSERT_TRUE(mc5TxData(t, XID, (uint8_t)idx, d.data(), d.size()));
    }
    Mc5Block blockOut()
    {
        Mc5Block b;
        TEST_ASSERT_EQUAL(MC5_T_BLOCK, o.type);
        TEST_ASSERT_TRUE(o.targeted);
        TEST_ASSERT_EQUAL(R, o.path.count);
        TEST_ASSERT_EQUAL(0, mc5T20Decode(o.body, o.len, b));
        for (unsigned j = 0; j < b.len; j++)
            TEST_ASSERT_EQUAL_UINT8(pat(b.index, j), b.data[j]);
        return b;
    }
    // Ask, answer and send blocks until the one with poll bit went out; returns the sent indexes. The clock moves by the channel share.
    std::vector<int> sendWindow(std::vector<int> *polls = nullptr)
    {
        std::vector<int> sent;
        for (int guard = 0; guard < 2000; guard++)
        {
            Mc5Do d = step();
            if (d == MC5_DO_NEED)
            {
                for (unsigned k = 0; k < o.count; k++)
                    give(o.index + k);
            }
            else if (d == MC5_DO_SEND)
            {
                Mc5Block b = blockOut();
                sent.push_back(b.index);
                if (b.poll)
                {
                    if (polls)
                        polls->push_back(b.index);
                    return sent;
                }
                now += share(o.len, R);
            }
            else if (d == MC5_DO_NOTHING)
                now += 100;
        }
        TEST_FAIL_MESSAGE("window never ended");
        return sent;
    }
    void expectFinal(uint8_t state, uint8_t reason)
    {
        TEST_ASSERT_EQUAL(MC5_DO_REPORT, step());
        TEST_ASSERT_EQUAL(XID, o.xid);
        TEST_ASSERT_EQUAL(state, o.state);
        TEST_ASSERT_EQUAL(reason, o.reason);
        expectNothing();
    }
};

// ===== start =====
void test_start_validation()
{
    Rig r;
    Mc5Offer o = mkOffer(1000, 100);
    TEST_ASSERT_FALSE(mc5TxStart(r.t, o, nullptr, r.now));
    o.xid = 0;
    TEST_ASSERT_FALSE(mc5TxStart(r.t, o, fakeAir, r.now));
    o = mkOffer(0, 100);
    TEST_ASSERT_FALSE(mc5TxStart(r.t, o, fakeAir, r.now));
    o = mkOffer(1000, 0);
    TEST_ASSERT_FALSE(mc5TxStart(r.t, o, fakeAir, r.now));
    o = mkOffer(1000, 181);
    TEST_ASSERT_FALSE(mc5TxStart(r.t, o, fakeAir, r.now));
    o = mkOffer(25001, 180);
    TEST_ASSERT_FALSE(mc5TxStart(r.t, o, fakeAir, r.now));
    o = mkOffer(25000, 98);   // 256 blocks
    TEST_ASSERT_FALSE(mc5TxStart(r.t, o, fakeAir, r.now));
    o = mkOffer(9001, 100);
    o.kind = MC5_K_VOICE;
    TEST_ASSERT_FALSE(mc5TxStart(r.t, o, fakeAir, r.now));
    o = mkOffer(1000, 100);
    o.kind = 9;
    TEST_ASSERT_FALSE(mc5TxStart(r.t, o, fakeAir, r.now));
    r.expectNothing();   // nothing started
    TEST_ASSERT_TRUE(mc5TxStart(r.t, mkOffer(25000, 98 + 1), fakeAir, r.now));   // 255 blocks is the limit
    TEST_ASSERT_EQUAL(253, r.t.total);
    TEST_ASSERT_FALSE(mc5TxStart(r.t, mkOffer(1000, 100, 9), fakeAir, r.now));   // a transfer runs
}

// ===== seek =====
void test_seek_floods_offer_tries_times_then_failed_8()
{
    Rig r;
    r.start();
    const uint32_t W = waitFlood();
    for (int k = 0; k < MC5_OFFER_TRIES; k++)
    {
        TEST_ASSERT_EQUAL(MC5_DO_SEND, r.step());
        TEST_ASSERT_EQUAL(MC5_T_OFFER, r.o.type);
        TEST_ASSERT_FALSE(r.o.targeted);
        TEST_ASSERT_EQUAL(0, r.o.path.count);
        Mc5Offer d;
        TEST_ASSERT_EQUAL(0, mc5T19Decode(r.o.body, r.o.len, d));
        TEST_ASSERT_FALSE(d.hasBack);
        TEST_ASSERT_EQUAL(XID, d.xid);
        r.now += W - 1;
        r.expectNothing();   // just before
        r.now += 1;
    }
    r.expectFinal(MC5_X_FAILED, MC5_R_NO_PATH);   // just after the third wait
    TEST_ASSERT_TRUE(mc5TxStart(r.t, mkOffer(1000, 100), fakeAir, r.now));   // a new transfer can start
}

void test_seek_status_rules()
{
    Rig r;
    r.start();
    TEST_ASSERT_EQUAL(MC5_DO_SEND, r.step());
    r.status(mkStatus(range(0, 0), MC5_X_ACCEPT));   // without a path: not an answer to the seek
    r.now += 10;
    r.expectNothing();
    Mc5Station other = rxStation();
    other.ssid = 3;
    mc5TxStatus(r.t, other, mkStatus(range(0, 0), MC5_X_ACCEPT, 1), r.now);   // another station
    r.status(mkStatus(range(0, 0), MC5_X_ACCEPT, 1, XID + 1));              // another number
    r.expectNothing();
    r.now += waitFlood();
    TEST_ASSERT_EQUAL(MC5_DO_SEND, r.step());   // still seeking: the second offer is flooded
    TEST_ASSERT_FALSE(r.o.targeted);
    r.R = 3;
    r.accept(range(0, 4));   // accept with a map: kept
    TEST_ASSERT_EQUAL(MC5_DO_REPORT, r.step());
    TEST_ASSERT_EQUAL(MC5_X_ACCEPT, r.o.state);
    TEST_ASSERT_EQUAL(MC5_DO_SEND, r.step());   // targeted offer with the way back
    TEST_ASSERT_TRUE(r.o.targeted);
    TEST_ASSERT_EQUAL(3, r.o.path.count);
    TEST_ASSERT_EQUAL(0x100, r.o.path.hash[0]);
    Mc5Offer d;
    TEST_ASSERT_EQUAL(0, mc5T19Decode(r.o.body, r.o.len, d));
    TEST_ASSERT_TRUE(d.hasBack);
    TEST_ASSERT_EQUAL(3, d.back.count);
    TEST_ASSERT_EQUAL(0x200, d.back.hash[0]);
    TEST_ASSERT_EQUAL(0x202, d.back.hash[2]);
    TEST_ASSERT_EQUAL(4, r.t.map[0] ? 4 : 0);
}

// ===== greet =====
void test_greet_no_answer_then_seek_again_then_failed_6()
{
    Rig r;
    r.start();
    TEST_ASSERT_EQUAL(MC5_DO_SEND, r.step());
    r.accept();
    TEST_ASSERT_EQUAL(MC5_DO_REPORT, r.step());
    const uint32_t W = waitTarg(r.R);
    for (int round = 0; round < 2; round++)
    {
        for (int k = 0; k < MC5_OFFER_TRIES; k++)
        {
            TEST_ASSERT_EQUAL(MC5_DO_SEND, r.step());
            TEST_ASSERT_TRUE(r.o.targeted);
            TEST_ASSERT_EQUAL(2, r.o.path.count);
            r.now += W - 1;
            r.expectNothing();
            r.now += 1;
        }
        if (round == 0)
        {
            TEST_ASSERT_EQUAL(MC5_DO_SEND, r.step());   // once more seek: a flooded offer
            TEST_ASSERT_FALSE(r.o.targeted);
            Mc5Offer d;
            TEST_ASSERT_EQUAL(0, mc5T19Decode(r.o.body, r.o.len, d));
            TEST_ASSERT_FALSE(d.hasBack);   // the old way back is dropped
            r.accept();
            TEST_ASSERT_EQUAL(MC5_DO_REPORT, r.step());
        }
    }
    r.expectFinal(MC5_X_FAILED, MC5_R_TIMEOUT);
}

void test_second_seek_fails_with_8()
{
    Rig r;
    r.start();
    TEST_ASSERT_EQUAL(MC5_DO_SEND, r.step());
    r.accept();
    TEST_ASSERT_EQUAL(MC5_DO_REPORT, r.step());
    for (int k = 0; k < MC5_OFFER_TRIES; k++)
    {
        TEST_ASSERT_EQUAL(MC5_DO_SEND, r.step());
        r.now += waitTarg(r.R);
    }
    for (int k = 0; k < MC5_OFFER_TRIES; k++)   // second round: flooded, nobody answers
    {
        TEST_ASSERT_EQUAL(MC5_DO_SEND, r.step());
        TEST_ASSERT_FALSE(r.o.targeted);
        r.now += waitFlood();
    }
    r.expectFinal(MC5_X_FAILED, MC5_R_NO_PATH);
}

void test_greet_status_goes_to_send()
{
    Rig r;
    r.toSend();
    TEST_ASSERT_EQUAL(MC5_DO_NEED, r.step());
    TEST_ASSERT_EQUAL(0, r.o.index);
    TEST_ASSERT_EQUAL(2, r.o.count);
    TEST_ASSERT_EQUAL(XID, r.o.xid);
}

// ===== send =====
void test_send_asks_again_after_3s_xfer_tries_times_then_cancelled_6()
{
    Rig r;
    r.toSend();
    for (int k = 0; k < MC5_XFER_TRIES; k++)
    {
        TEST_ASSERT_EQUAL(MC5_DO_NEED, r.step());
        TEST_ASSERT_EQUAL(0, r.o.index);
        TEST_ASSERT_EQUAL(2, r.o.count);
        r.now += MC5_APP_WAIT_MS - 1;
        r.expectNothing();   // just before
        r.now += 1;
    }
    TEST_ASSERT_EQUAL(MC5_DO_REPORT, r.step());   // after the last wait: cancelled, reason 6
    TEST_ASSERT_EQUAL(MC5_X_CANCELLED, r.o.state);
    TEST_ASSERT_EQUAL(MC5_R_TIMEOUT, r.o.reason);
    TEST_ASSERT_EQUAL(MC5_DO_SEND, r.step());   // and the receiver is told
    TEST_ASSERT_EQUAL(MC5_T_STATUS, r.o.type);
    Mc5Status s;
    TEST_ASSERT_EQUAL(0, mc5T21Decode(r.o.body, r.o.len, s));
    TEST_ASSERT_EQUAL(MC5_X_CANCELLED, s.state);
    r.expectNothing();
    TEST_ASSERT_TRUE(mc5TxStart(r.t, mkOffer(1000, 100), fakeAir, r.now));
}

void test_late_answer_of_the_app_resets_the_ask_count()
{
    Rig r;
    r.toSend();
    TEST_ASSERT_EQUAL(MC5_DO_NEED, r.step());
    for (int k = 0; k < 3; k++)
    {
        r.now += MC5_APP_WAIT_MS;
        TEST_ASSERT_EQUAL(MC5_DO_NEED, r.step());
    }
    r.give(0);   // block 0 arrives after 4 asks
    r.give(1);
    TEST_ASSERT_EQUAL(MC5_DO_SEND, r.step());
    TEST_ASSERT_EQUAL(0, r.blockOut().index);
    const size_t blen = r.o.len;
    r.expectNothing();   // both slots are taken: block 0 stays for a repeated poll
    r.now += share(blen, r.R);
    TEST_ASSERT_EQUAL(MC5_DO_SEND, r.step());
    TEST_ASSERT_EQUAL(1, r.blockOut().index);
    TEST_ASSERT_EQUAL(MC5_DO_NEED, r.step());   // block 0 is free now: the next one is asked for at once
    TEST_ASSERT_EQUAL(2, r.o.index);
    TEST_ASSERT_EQUAL(1, r.o.count);
}

void test_data_rules()
{
    Rig r;
    uint8_t buf[200] = {0};
    TEST_ASSERT_FALSE(mc5TxData(r.t, XID, 0, buf, 100));   // idle
    r.toSend(1050, 100);
    TEST_ASSERT_FALSE(mc5TxData(r.t, XID, 0, buf, 100));   // not asked for yet
    TEST_ASSERT_EQUAL(MC5_DO_NEED, r.step());
    TEST_ASSERT_FALSE(mc5TxData(r.t, XID + 1, 0, buf, 100));   // another transfer
    TEST_ASSERT_FALSE(mc5TxData(r.t, XID, 0, buf, 99));        // wrong length
    TEST_ASSERT_FALSE(mc5TxData(r.t, XID, 0, buf, 101));
    TEST_ASSERT_FALSE(mc5TxData(r.t, XID, 0, nullptr, 100));
    TEST_ASSERT_FALSE(mc5TxData(r.t, XID, 2, buf, 100));   // not asked
    TEST_ASSERT_FALSE(mc5TxData(r.t, XID, 200, buf, 100));
    TEST_ASSERT_TRUE(mc5TxData(r.t, XID, 0, buf, 100));
    TEST_ASSERT_FALSE(mc5TxData(r.t, XID, 0, buf, 100));   // twice
    TEST_ASSERT_TRUE(mc5TxData(r.t, XID, 1, buf, 100));
    // the last block (index 10) is 50 bytes
    for (int i = 0; i < 40; i++)
    {
        Mc5Do d = r.step();
        if (d == MC5_DO_NEED && r.o.index == 10)
            break;
        if (d == MC5_DO_NEED)
            for (unsigned k = 0; k < r.o.count; k++)
                r.give(r.o.index + k);
        if (d == MC5_DO_SEND)
            r.now += share(r.o.len, r.R);
        if (d == MC5_DO_NOTHING)
            r.now += 10;
    }
    TEST_ASSERT_FALSE(mc5TxData(r.t, XID, 10, buf, 100));
    TEST_ASSERT_TRUE(mc5TxData(r.t, XID, 10, buf, 50));
}

void test_window_of_16_with_poll_on_the_last()
{
    Rig r;
    r.toSend(5000, 100);   // 50 blocks
    std::vector<int> polls;
    std::vector<int> w = r.sendWindow(&polls);
    TEST_ASSERT_EQUAL(16, (int)w.size());
    for (int i = 0; i < 16; i++)
        TEST_ASSERT_EQUAL(i, w[i]);
    TEST_ASSERT_EQUAL(1, (int)polls.size());
    TEST_ASSERT_EQUAL(15, polls[0]);
    for (int i = 0; i < 100; i++)   // no 17th block before the status
    {
        r.now += 1000;
        Mc5Do d = r.step();
        TEST_ASSERT_TRUE(d == MC5_DO_NOTHING || d == MC5_DO_SEND);   // SEND only the poll again
        if (d == MC5_DO_SEND)
            TEST_ASSERT_EQUAL(15, r.blockOut().index);
        if (d == MC5_DO_SEND)
            break;
    }
}

void test_poll_status_missing_blocks_then_only_those()
{
    Rig r;
    r.toSend(5000, 100);
    r.sendWindow();
    std::vector<int> have = range(0, 16);
    have.erase(have.begin() + 9);
    have.erase(have.begin() + 3);   // 3 and 9 are missing
    r.now += 5000;
    r.status(mkStatus(have));
    TEST_ASSERT_EQUAL(MC5_DO_REPORT, r.step());   // progress
    TEST_ASSERT_EQUAL(MC5_X_PROGRESS, r.o.state);
    TEST_ASSERT_EQUAL(14, r.o.done);
    TEST_ASSERT_EQUAL(50, r.o.total);
    std::vector<int> polls;
    // "next window": the next 16 missing blocks from the cursor, and 3, 9 are behind it: they come when the cursor wraps
    std::vector<int> w = r.sendWindow(&polls);
    TEST_ASSERT_EQUAL(16, (int)w.size());
    TEST_ASSERT_EQUAL(16, w[0]);
    TEST_ASSERT_EQUAL(31, w[15]);
    r.now += 3000;
    r.status(mkStatus(range(0, 32)));
    r.step();   // report
    w = r.sendWindow();
    TEST_ASSERT_EQUAL(16, (int)w.size());
    TEST_ASSERT_EQUAL(32, w[0]);
    r.now += 3000;
    r.status(mkStatus(range(0, 48)));
    r.step();
    w = r.sendWindow();   // 48, 49 and then, wrapping, nothing is missing
    TEST_ASSERT_EQUAL(2, (int)w.size());
    TEST_ASSERT_EQUAL(49, w[1]);
}

void test_only_missing_blocks_are_sent_again_after_wrap()
{
    Rig r;
    r.toSend(3000, 100);   // 30 blocks
    r.sendWindow();
    std::vector<int> have = range(0, 16);
    have.erase(have.begin() + 9);
    have.erase(have.begin() + 3);
    r.status(mkStatus(have));
    r.step();
    std::vector<int> w = r.sendWindow();   // 16..29 (14 blocks), poll on 29
    TEST_ASSERT_EQUAL(14, (int)w.size());
    r.status(mkStatus(range(16, 30)));
    r.step();
    w = r.sendWindow();   // wrap: exactly 3 and 9
    TEST_ASSERT_EQUAL(2, (int)w.size());
    TEST_ASSERT_EQUAL(3, w[0]);
    TEST_ASSERT_EQUAL(9, w[1]);
}

void test_map_is_never_taken_back()
{
    Rig r;
    r.toSend(3000, 100);
    r.sendWindow();
    r.status(mkStatus(range(0, 16)));
    r.step();
    r.status(mkStatus(range(0, 4)));   // an older, shorter status
    r.status(mkStatus(range(0, 0)));   // an empty one
    r.status(mkStatus(range(2, 5), MC5_X_ACCEPT));
    for (int i = 0; i < 16; i++)
        TEST_ASSERT_TRUE(r.t.map[i >> 3] & (0x80 >> (i & 7)));
    TEST_ASSERT_EQUAL(0xFF, r.t.map[1]);
    r.step();   // phase send now: the same holds there
    r.status(mkStatus(range(0, 2)));
    TEST_ASSERT_EQUAL(0xFF, r.t.map[1]);
    std::vector<int> w = r.sendWindow();
    TEST_ASSERT_EQUAL(16, w[0]);   // not 0..3 again
}

// Another app took over at the receiver: its RX_HAVE is empty. Answers to an offer replace the map.
void test_takeover_empty_map_in_greet()
{
    Rig r;
    r.start(3000, 100);
    TEST_ASSERT_EQUAL(MC5_DO_SEND, r.step());
    r.accept(range(0, 10));
    TEST_ASSERT_EQUAL(MC5_DO_REPORT, r.step());
    TEST_ASSERT_EQUAL(MC5_DO_SEND, r.step());   // targeted offer
    r.status(mkStatus(range(0, 0), MC5_X_ACCEPT));
    TEST_ASSERT_EQUAL(0, r.t.map[0]);
    TEST_ASSERT_EQUAL(1, r.t.shrinks);
    TEST_ASSERT_EQUAL(MC5_DO_REPORT, r.step());
    TEST_ASSERT_EQUAL(0, r.o.done);
    std::vector<int> w = r.sendWindow();
    TEST_ASSERT_EQUAL(0, w[0]);   // everything again from block 0
}

void test_takeover_empty_map_in_verify()
{
    Rig r;
    r.toSend(1000, 100);
    r.sendWindow();
    r.status(mkStatus(range(0, 10)));
    r.step();
    r.now += MC5_VERIFY_MS;
    TEST_ASSERT_EQUAL(MC5_DO_SEND, r.step());   // the probe
    r.status(mkStatus(range(0, 0), MC5_X_ACCEPT));
    TEST_ASSERT_EQUAL(0, r.t.map[0]);
    TEST_ASSERT_EQUAL(1, r.t.shrinks);
    TEST_ASSERT_EQUAL(MC5_DO_REPORT, r.step());   // not progress, but the app sees 0 of 10
    TEST_ASSERT_EQUAL(0, r.o.done);
    std::vector<int> w = r.sendWindow();   // state send, first window
    TEST_ASSERT_EQUAL(0, w[0]);
    TEST_ASSERT_EQUAL(10, (int)w.size());
}

void test_takeover_empty_map_in_poll_goes_through_seek()
{
    Rig r;
    r.toSend(3000, 100);
    r.sendWindow();
    r.status(mkStatus(range(0, 16)));
    r.step();
    r.sendWindow();   // poll 1 of the second window; tries is 1 again after progress
    for (int k = 1; k < MC5_XFER_TRIES; k++)
    {
        r.status(mkStatus(range(0, 0), MC5_X_ACCEPT));   // an empty map in poll: only added to, no progress
        TEST_ASSERT_EQUAL(0xFF, r.t.map[0]);
        TEST_ASSERT_EQUAL(0, r.t.shrinks);
        r.sendWindow();
    }
    r.status(mkStatus(range(0, 0), MC5_X_ACCEPT));   // the last poll without progress: seek again
    TEST_ASSERT_EQUAL(MC5_DO_SEND, r.step());
    TEST_ASSERT_EQUAL(MC5_T_OFFER, r.o.type);
    TEST_ASSERT_FALSE(r.o.targeted);
    r.accept();   // the seek answer replaces the map: empty
    TEST_ASSERT_EQUAL(0, r.t.map[0]);
    TEST_ASSERT_EQUAL(1, r.t.shrinks);
    TEST_ASSERT_EQUAL(MC5_DO_REPORT, r.step());
    TEST_ASSERT_EQUAL(MC5_DO_SEND, r.step());   // greet
    r.status(mkStatus(range(0, 0), MC5_X_ACCEPT));
    TEST_ASSERT_EQUAL(MC5_DO_REPORT, r.step());
    std::vector<int> w = r.sendWindow();
    TEST_ASSERT_EQUAL(0, w[0]);   // everything again
}

void test_fourth_shrink_ends_the_transfer()
{
    Rig r;
    r.toSend(1000, 100);
    for (int k = 1; k <= 4; k++)
    {
        r.sendWindow();
        r.status(mkStatus(range(0, 10)));
        r.step();
        r.now += MC5_VERIFY_MS;
        TEST_ASSERT_EQUAL(MC5_DO_SEND, r.step());
        r.status(mkStatus(range(0, 0), MC5_X_ACCEPT));   // the answer to the probe takes it back
        if (k < 4)
        {
            TEST_ASSERT_EQUAL(k, r.t.shrinks);
            TEST_ASSERT_EQUAL(MC5_DO_REPORT, r.step());
        }
    }
    r.expectFinal(MC5_X_FAILED, MC5_R_TIMEOUT);
}

void test_status_filter()
{
    Rig r;
    r.toSend(1000, 100);   // 10 blocks, map of at most 2 bytes
    uint8_t before[32];
    memcpy(before, r.t.map, 32);
    r.status(mkStatus(range(0, 2), MC5_X_PROGRESS, -1, XID + 1));   // another number
    Mc5Station other = rxStation();
    strcpy(other.call, "DL1ABD");
    mc5TxStatus(r.t, other, mkStatus(range(0, 2)), r.now);
    other = rxStation();
    other.ssid = 0;
    mc5TxStatus(r.t, other, mkStatus(range(0, 2)), r.now);
    Mc5Status s = mkStatus(range(0, 2));
    s.mapLen = 3;   // a map longer than the block count: 10 blocks need 2 bytes
    s.map[2] = 1;
    r.status(s);
    s = mkStatus(range(0, 2));
    s.map[1] |= 0x20;   // block 10 does not exist
    s.mapLen = 2;
    r.status(s);
    s = mkStatus(range(0, 2));
    s.state = 0;
    r.status(s);
    s.state = 7;
    r.status(s);
    s = mkStatus(range(0, 2));
    s.hasPath = true;
    s.path.count = 16;
    r.status(s);
    s = mkStatus(range(0, 2));
    s.mapLen = 40;   // longer than the field
    r.status(s);
    TEST_ASSERT_EQUAL_MEMORY(before, r.t.map, 32);
    TEST_ASSERT_EQUAL(MC5_DO_NEED, r.step());   // still sending
    r.status(mkStatus(range(0, 2)));   // the right one
    TEST_ASSERT_EQUAL(0xC0, r.t.map[0]);
}

void test_cache_never_more_than_two_ahead()
{
    Rig r;
    r.toSend(5000, 100);
    int outstanding = 0;
    for (int i = 0; i < 400; i++)
    {
        Mc5Do d = r.step();
        if (d == MC5_DO_NEED)
        {
            TEST_ASSERT_TRUE(r.o.count >= 1 && r.o.count <= 2);
            outstanding = 0;
            for (int k = 0; k < 2; k++)
                if (r.t.cacheIdx[k] != 0xFF)
                    outstanding++;
            TEST_ASSERT_TRUE(outstanding <= 2);
            for (unsigned k = 0; k < r.o.count; k++)
                r.give(r.o.index + k);
        }
        else if (d == MC5_DO_SEND)
        {
            Mc5Block b = r.blockOut();
            if (b.poll)
                break;
            r.now += share(r.o.len, r.R);
        }
        else
            r.now += 10;
    }
}

// ===== poll, verify =====
void test_poll_no_answer_repeats_polls_then_seek_then_failed_6()
{
    Rig r;
    r.toSend(1000, 100);   // 10 blocks, one window
    for (int round = 0; round < 2; round++)
    {
        std::vector<int> polls;
        std::vector<int> w = r.sendWindow(&polls);
        TEST_ASSERT_EQUAL(10, (int)w.size());
        int sent = round == 0 ? 1 : 1;
        (void)sent;
        const uint32_t W = waitTarg(r.R);
        for (int k = 1; k < MC5_XFER_TRIES; k++)   // the poll block again, up to the last poll
        {
            r.now += W - 1;
            TEST_ASSERT_TRUE(r.step() != MC5_DO_SEND);   // just before
            r.now += 1;
            TEST_ASSERT_EQUAL(MC5_DO_SEND, r.step());
            TEST_ASSERT_EQUAL(9, r.blockOut().index);
            TEST_ASSERT_TRUE(r.blockOut().poll);
        }
        r.now += W - 1;
        TEST_ASSERT_TRUE(r.step() != MC5_DO_SEND);
        r.now += 1;
        if (round == 0)
        {
            TEST_ASSERT_EQUAL(MC5_DO_SEND, r.step());   // once more seek: flooded offer
            TEST_ASSERT_EQUAL(MC5_T_OFFER, r.o.type);
            TEST_ASSERT_FALSE(r.o.targeted);
            r.accept();
            TEST_ASSERT_EQUAL(MC5_DO_REPORT, r.step());
            TEST_ASSERT_EQUAL(MC5_DO_SEND, r.step());   // targeted offer
            r.status(mkStatus(range(0, 0), MC5_X_ACCEPT));
            r.step();
        }
    }
    r.expectFinal(MC5_X_FAILED, MC5_R_TIMEOUT);
}

void test_progress_resets_the_poll_count()
{
    Rig r;
    r.toSend(16000, 100);   // 160 blocks, 10 windows
    int polls = 0;
    for (int w = 0; w < 6; w++)   // six windows, each answered with progress after 3 polls
    {
        r.sendWindow();
        polls++;
        for (int k = 0; k < 3; k++)
        {
            r.now += waitTarg(r.R);
            TEST_ASSERT_EQUAL(MC5_DO_SEND, r.step());
            polls++;
        }
        r.status(mkStatus(range(0, 16 * (w + 1))));
        r.step();
    }
    TEST_ASSERT_TRUE(polls >= 20);   // more than 5 polls in all, no failure
}

void test_answers_without_progress_end_like_silence()
{
    Rig r;
    r.toSend(1000, 100);
    for (int k = 0; k < MC5_XFER_TRIES - 1; k++)
    {
        r.sendWindow();
        r.status(mkStatus(range(0, 0)));   // an answer, but the map has not grown
    }
    r.sendWindow();   // the last poll
    r.status(mkStatus(range(0, 0)));
    TEST_ASSERT_EQUAL(MC5_DO_SEND, r.step());   // seek again
    TEST_ASSERT_EQUAL(MC5_T_OFFER, r.o.type);
    TEST_ASSERT_FALSE(r.o.targeted);
}

void test_verify_probes_then_failed_6()
{
    Rig r;
    r.toSend(1000, 100);
    r.sendWindow();
    r.status(mkStatus(range(0, 10)));
    TEST_ASSERT_EQUAL(MC5_DO_REPORT, r.step());
    TEST_ASSERT_EQUAL(10, r.o.done);
    const uint32_t t0 = r.now;
    r.now = t0 + MC5_VERIFY_MS - 1;
    r.expectNothing();   // just before 15 s
    r.now = t0 + MC5_VERIFY_MS;
    for (int k = 0; k < MC5_XFER_TRIES; k++)
    {
        TEST_ASSERT_EQUAL(MC5_DO_SEND, r.step());
        TEST_ASSERT_EQUAL(MC5_T_OFFER, r.o.type);
        TEST_ASSERT_TRUE(r.o.targeted);
        r.now += waitTarg(r.R) - 1;
        r.expectNothing();
        r.now += 1;
    }
    r.expectFinal(MC5_X_FAILED, MC5_R_TIMEOUT);
}

void test_verify_status_with_map_does_not_end_and_done_ends()
{
    Rig r;
    r.toSend(1000, 100);
    r.sendWindow();
    r.status(mkStatus(range(0, 10)));
    r.step();
    r.now += MC5_VERIFY_MS;
    TEST_ASSERT_EQUAL(MC5_DO_SEND, r.step());
    r.status(mkStatus(range(0, 10)));   // answer to the question: full map, not done yet
    r.expectNothing();
    Mc5Status s = mkStatus(range(0, 10), MC5_X_DONE);
    r.status(s);
    TEST_ASSERT_EQUAL(MC5_DO_REPORT, r.step());
    TEST_ASSERT_EQUAL(MC5_X_DONE, r.o.state);
    TEST_ASSERT_EQUAL(10, r.o.done);
    TEST_ASSERT_EQUAL(10, r.o.total);
    r.expectNothing();
}

// ===== any phase: terminal statuses, cancel =====
// phase 0 = seek, 1 greet, 2 send, 3 poll, 4 poll due, 5 verify
void toPhase(Rig &r, int ph)
{
    r.start(1000, 100);
    if (ph == 0)
        return;
    TEST_ASSERT_EQUAL(MC5_DO_SEND, r.step());
    r.accept();
    TEST_ASSERT_EQUAL(MC5_DO_REPORT, r.step());
    if (ph == 1)
        return;
    TEST_ASSERT_EQUAL(MC5_DO_SEND, r.step());
    r.status(mkStatus(range(0, 0), MC5_X_ACCEPT));
    r.step();
    if (ph == 2)
        return;
    r.sendWindow();
    if (ph == 3)
        return;
    if (ph == 4)
    {
        r.now += waitTarg(r.R);
        r.step();   // poll again; due again after the next wait
        r.now += waitTarg(r.R);
        return;
    }
    r.status(mkStatus(range(0, 10)));
    r.step();
}

void test_terminal_status_in_every_phase()
{
    const uint8_t states[4] = {MC5_X_DONE, MC5_X_REFUSED, MC5_X_CANCELLED, MC5_X_FAILED};
    const uint8_t reasons[4] = {0, MC5_R_BUSY, MC5_R_USER, MC5_R_DIGEST};
    for (int ph = 0; ph <= 5; ph++)
        for (int k = 0; k < 4; k++)
        {
            Rig r;
            toPhase(r, ph);
            Mc5Status s = mkStatus(range(0, 0), states[k], -1, XID, reasons[k]);
            r.status(s);
            TEST_ASSERT_EQUAL(MC5_DO_REPORT, r.step());
            TEST_ASSERT_EQUAL(states[k], r.o.state);
            TEST_ASSERT_EQUAL(reasons[k], r.o.reason);
            if (states[k] == MC5_X_DONE)
                TEST_ASSERT_EQUAL(10, r.o.done);
            r.now += 60000;
            r.expectNothing();   // one report, no frame
            TEST_ASSERT_TRUE(mc5TxStart(r.t, mkOffer(500, 100), fakeAir, r.now));
        }
}

void test_cancel_in_every_phase()
{
    for (int ph = 0; ph <= 5; ph++)
    {
        Rig r;
        toPhase(r, ph);
        TEST_ASSERT_FALSE(mc5TxCancel(r.t, XID + 1, r.now));
        TEST_ASSERT_TRUE(mc5TxCancel(r.t, XID, r.now));
        TEST_ASSERT_FALSE(mc5TxCancel(r.t, XID, r.now));   // already ending
        int reports = 0, sends = 0;
        for (int i = 0; i < 10; i++)
        {
            Mc5Do d = r.step();
            if (d == MC5_DO_REPORT)
            {
                reports++;
                TEST_ASSERT_EQUAL(MC5_X_CANCELLED, r.o.state);
                TEST_ASSERT_EQUAL(MC5_R_USER, r.o.reason);
            }
            if (d == MC5_DO_SEND)
            {
                sends++;
                Mc5Status s;
                TEST_ASSERT_EQUAL(MC5_T_STATUS, r.o.type);
                TEST_ASSERT_EQUAL(0, mc5T21Decode(r.o.body, r.o.len, s));
                TEST_ASSERT_EQUAL(MC5_X_CANCELLED, s.state);
                TEST_ASSERT_EQUAL(MC5_R_USER, s.reason);
                TEST_ASSERT_EQUAL(ph >= 1 ? 1 : 0, r.o.targeted);   // the way is known from greet on
                if (ph >= 1)
                    TEST_ASSERT_EQUAL(r.R, r.o.path.count);
            }
        }
        TEST_ASSERT_EQUAL(1, reports);
        TEST_ASSERT_EQUAL(ph >= 1 ? 1 : 0, sends);
        TEST_ASSERT_FALSE(mc5TxCancel(r.t, XID, r.now));   // idle
        TEST_ASSERT_TRUE(mc5TxStart(r.t, mkOffer(500, 100), fakeAir, r.now));
    }
}

void test_cancel_before_anything_went_out_sends_nothing()
{
    Rig r;
    r.start();
    TEST_ASSERT_TRUE(mc5TxCancel(r.t, XID, r.now));
    TEST_ASSERT_EQUAL(MC5_DO_REPORT, r.step());
    r.expectNothing();
}

void test_cancel_frame_waits_for_the_radio_and_gives_up()
{
    Rig r;
    toPhase(r, 3);
    TEST_ASSERT_TRUE(mc5TxCancel(r.t, XID, r.now));
    TEST_ASSERT_EQUAL(MC5_DO_REPORT, r.step(false));
    r.now += 59999;
    r.expectNothing(false);
    TEST_ASSERT_FALSE(mc5TxStart(r.t, mkOffer(500, 100), fakeAir, r.now));   // the cancel frame is still due
    r.now += 2;
    r.expectNothing(false);   // 60 s over: dropped quietly
    TEST_ASSERT_TRUE(mc5TxStart(r.t, mkOffer(500, 100), fakeAir, r.now));
}

// ===== radio busy: nothing is sent, the timers start at the real hand-over =====
// B1: both cache slots taken (the poll block and a block ahead), none free for the block wanted: the sender must not hang.
void test_no_hang_when_both_slots_are_taken()
{
    Rig r;
    r.toSend(5000, 100);
    r.sendWindow();                       // poll block 15 sits in a slot
    r.status(mkStatus(range(0, 16)));
    r.step();                             // report; window 16.. is next
    const int other = r.t.cacheIdx[0] == 15 ? 1 : 0;
    r.t.cacheIdx[other] = 17;             // the block after the wanted one (16) is already there
    r.t.cacheLen[other] = 100;
    TEST_ASSERT_EQUAL(MC5_DO_NEED, r.step());
    TEST_ASSERT_EQUAL(16, r.o.index);     // block 16 gets the slot of 17; the poll block stays
    TEST_ASSERT_TRUE(r.t.cacheIdx[0] == 15 || r.t.cacheIdx[1] == 15);   // the poll block is kept for a repeated poll
}

// B1 safety net: a send phase with no block sent and no progress for 10 minutes ends failed, reason 6 (here: the radio is never free).
void test_send_watchdog_ends_after_10_minutes()
{
    Rig r;
    r.toSend(5000, 100);
    const uint32_t t0 = r.now;
    TEST_ASSERT_EQUAL(MC5_DO_NEED, r.step());
    r.give(0);
    r.give(1);
    for (uint32_t dt = 0; dt < 600000u - 1000u; dt += 1000)
    {
        r.now = t0 + dt;
        r.expectNothing(false);
    }
    r.now = t0 + 599999u;
    r.expectNothing(false);   // just before
    r.now = t0 + 600000u;
    r.expectFinal(MC5_X_FAILED, MC5_R_TIMEOUT);   // just after
}

// B2: after progress the way may be lost again: seek once more, not failed.
void test_floods_count_is_reset_by_progress()
{
    Rig r;
    r.toSend(3000, 100);
    r.sendWindow();                       // all polls unanswered: seek again (second round)
    for (int k = 1; k < MC5_XFER_TRIES; k++)
    {
        r.now += waitTarg(r.R);
        TEST_ASSERT_EQUAL(MC5_DO_SEND, r.step());
    }
    r.now += waitTarg(r.R);
    TEST_ASSERT_EQUAL(MC5_DO_SEND, r.step());
    TEST_ASSERT_FALSE(r.o.targeted);      // flooded
    r.accept();
    TEST_ASSERT_EQUAL(MC5_DO_REPORT, r.step());
    TEST_ASSERT_EQUAL(MC5_DO_SEND, r.step());
    r.status(mkStatus(range(0, 0), MC5_X_ACCEPT));
    TEST_ASSERT_EQUAL(MC5_DO_REPORT, r.step());
    r.sendWindow();
    r.status(mkStatus(range(0, 16)));     // blocks got through
    r.step();
    r.sendWindow();                       // and the way is lost again
    for (int k = 1; k < MC5_XFER_TRIES; k++)
    {
        r.now += waitTarg(r.R);
        TEST_ASSERT_EQUAL(MC5_DO_SEND, r.step());
    }
    r.now += waitTarg(r.R);
    TEST_ASSERT_EQUAL(MC5_DO_SEND, r.step());   // seek a third time, not failed
    TEST_ASSERT_EQUAL(MC5_T_OFFER, r.o.type);
    TEST_ASSERT_FALSE(r.o.targeted);
}

// B3: MC5_OFFER_TRIES flooded offers before failed 8, not one more.
void test_offer_tries_constant()
{
    Rig r;
    r.start();
    int floods = 0;
    for (int i = 0; i < 2 * MC5_OFFER_TRIES; i++)
    {
        if (r.step() == MC5_DO_SEND)
            floods++;
        r.now += waitFlood();
    }
    TEST_ASSERT_EQUAL(MC5_OFFER_TRIES, floods);
}

void test_radio_busy_delays_the_timers()
{
    Rig r;
    r.start();
    for (int i = 0; i < 20; i++)
    {
        r.expectNothing(false);
        r.now += 1000;
    }
    TEST_ASSERT_EQUAL(MC5_DO_SEND, r.step(true));
    const uint32_t end = r.now;   // the wait is counted from the end of the transmission, not from the start of the transfer
    r.now = end + waitFlood() - 1;
    r.expectNothing(true);
    r.now = end + waitFlood();
    TEST_ASSERT_EQUAL(MC5_DO_SEND, r.step(true));
    // the second wait expires while the radio is busy: nothing, and the offer count is kept
    r.now += waitFlood() + 5000;
    r.expectNothing(false);
    TEST_ASSERT_EQUAL(MC5_DO_SEND, r.step(true));
    for (int k = 3; k < MC5_OFFER_TRIES; k++)
    {
        r.now += waitFlood();
        TEST_ASSERT_EQUAL(MC5_DO_SEND, r.step(true));
    }
    r.now += waitFlood();
    r.expectFinal(MC5_X_FAILED, MC5_R_NO_PATH);
}

void test_block_and_poll_need_a_free_radio()
{
    Rig r;
    r.toSend(1000, 100);
    TEST_ASSERT_EQUAL(MC5_DO_NEED, r.step());
    r.give(0);
    r.give(1);
    r.expectNothing(false);
    TEST_ASSERT_EQUAL(MC5_DO_SEND, r.step(true));   // block 0
    const uint32_t gap = share(r.o.len, r.R) - r.sendAir;   // the clock is at the end of the transmission, the share counts from the start
    r.now += gap - 1;
    r.expectNothing(true);   // the share is not over: block 1 waits, though it is there
    r.now += 1;
    TEST_ASSERT_EQUAL(MC5_DO_SEND, r.step(true));
    TEST_ASSERT_EQUAL(1, r.blockOut().index);
    // late poll: the answer wait starts when the poll block really goes
    r.sendWindow();   // up to the poll
    r.now += waitTarg(r.R) + 7000;
    r.expectNothing(false);
    TEST_ASSERT_EQUAL(MC5_DO_SEND, r.step(true));
    const uint32_t end = r.now;
    r.now = end + waitTarg(r.R) - 1;
    r.expectNothing(true);
}

// ===== the radio reports the end of every transmission: mc5TxSent() =====
// The frame went to the radio queue at `now`, it left (ended) `queued` ms later. Waits count from the end, the share from the start.
void test_answer_wait_starts_at_the_end_of_the_send()
{
    Rig r;
    r.autoSent = false;
    r.start();
    TEST_ASSERT_EQUAL(MC5_DO_SEND, r.step());
    TEST_ASSERT_TRUE(r.t.sentPending);
    r.now += 29999u;
    r.expectNothing();   // until mc5TxSent (or 30 s) nothing else goes
    r.now = T0 + 20000u;
    mc5TxSent(r.t, true, r.now);   // 20 s in the queue and on the air
    TEST_ASSERT_FALSE(r.t.sentPending);
    r.now += waitFlood() - 1;
    r.expectNothing();
    r.now += 1;
    TEST_ASSERT_EQUAL(MC5_DO_SEND, r.step());   // the second offer: the wait was counted from the end
}

void test_share_is_counted_from_start_to_start()
{
    Rig r;
    r.toSend(1000, 100);
    TEST_ASSERT_EQUAL(MC5_DO_NEED, r.step());
    r.give(0);
    r.give(1);
    r.autoSent = false;
    TEST_ASSERT_EQUAL(MC5_DO_SEND, r.step());   // block 0 is queued at T
    const uint32_t T = r.now;
    const uint32_t air = r.sendAir;
    const uint32_t gap = share(r.o.len, r.R);
    r.now = T + 3000u + air;   // it waited 3 s for its hold, then was on the air
    mc5TxSent(r.t, true, r.now);
    r.t.waitEcho = false;   // the relay was heard in time
    const uint32_t start = T + 3000u;
    r.now = start + gap - 1;
    r.expectNothing();
    r.now = start + gap;
    TEST_ASSERT_EQUAL(MC5_DO_SEND, r.step());
    TEST_ASSERT_EQUAL(1, r.blockOut().index);
}

void test_sent_fallback_after_90_s()
{
    Rig r;
    r.autoSent = false;
    r.start();
    TEST_ASSERT_EQUAL(MC5_DO_SEND, r.step());
    r.now = T0 + 89999u;
    r.expectNothing();
    TEST_ASSERT_TRUE(r.t.sentPending);
    TEST_ASSERT_FALSE(mc5TxStart(r.t, mkOffer(500, 100, 9), fakeAir, r.now));
    r.now = T0 + 90000u;   // given up waiting for the report: the offer is taken as sent, its answer wait ran from the queue time
    TEST_ASSERT_TRUE(waitFlood() < 90000u);
    TEST_ASSERT_EQUAL(MC5_DO_SEND, r.step());
}

// Breather: after MC5_BREATH_EVERY_MS of sending the next block waits MC5_BREATH_MS (R = 0: the share is shorter than the breather).
void test_breather_after_10_s_of_sending()
{
    Rig r;
    r.R = 0;
    r.toSend(5000, 100);
    std::vector<uint32_t> start, end;
    for (int i = 0; i < 4000 && start.size() < 14; i++)
    {
        Mc5Do d = r.step();
        if (d == MC5_DO_NEED)
            for (unsigned k = 0; k < r.o.count; k++)
                r.give(r.o.index + k);
        else if (d == MC5_DO_SEND)
        {
            start.push_back(r.now - r.sendAir);
            end.push_back(r.now);
            if (r.blockOut().poll)
                break;
        }
        else
            r.now += 10;
    }
    TEST_ASSERT_TRUE(start.size() >= 8);
    const uint32_t g = share(r.o.len, 0);
    int first = -1;
    for (size_t i = 1; i < start.size(); i++)
    {
        const uint32_t gap = start[i] - start[i - 1];
        if (gap > g + 100u)
        {
            first = (int)i;
            break;
        }
        TEST_ASSERT_TRUE(gap >= g);   // before the breather: exactly the share
    }
    TEST_ASSERT_TRUE(first > 0);
    TEST_ASSERT_TRUE(end[first - 1] - end[0] >= MC5_BREATH_EVERY_MS);          // it came after 10 s of sending
    TEST_ASSERT_TRUE(end[first - 2] - end[0] < MC5_BREATH_EVERY_MS);           // and not earlier
    TEST_ASSERT_TRUE(start[first] - end[first - 1] >= MC5_BREATH_MS);          // and lasted 7 s
}

// Gap between two blocks, start to start. echoAfter: ms after the end of the first one at which the first relay is heard (0: never)
uint32_t echoGap(unsigned relays, uint32_t echoAfter)
{
    Rig r;
    r.R = relays;
    r.autoEcho = false;
    r.toSend(5000, 100);
    uint32_t first = 0, end = 0;
    for (int i = 0; i < 4000; i++)
    {
        if (first && echoAfter && r.now - end >= echoAfter)
        {
            mc5TxEcho(r.t, r.now);
            echoAfter = 0;
        }
        Mc5Do d = r.step();
        if (d == MC5_DO_NEED)
            for (unsigned k = 0; k < r.o.count; k++)
                r.give(r.o.index + k);
        else if (d == MC5_DO_SEND)
        {
            if (first)
                return r.now - r.sendAir - first;
            first = r.now - r.sendAir;
            end = r.now;
        }
        else
            r.now += 10;
    }
    return 0;
}

// Bench 2026-12-19: the next block fell on a relay that still looked for its turn with the last one
void test_next_block_waits_for_the_relay()
{
    const uint32_t soon = echoGap(1, 100);         // heard early: only the channel share counts
    const uint32_t never = echoGap(1, 0);          // not heard: it goes on by itself
    const uint32_t late = echoGap(1, 5500);
    TEST_ASSERT_TRUE(soon > 0);
    TEST_ASSERT_UINT32_WITHIN(20, soon + MC5_ECHO_EXTRA_MS, never);
    TEST_ASSERT_TRUE(late >= 5500 && late < never && late > soon);
    TEST_ASSERT_TRUE(echoGap(2, 3000) > echoGap(1, 3000));   // two relays: the second one sends after the first, hidden from the sender
    TEST_ASSERT_EQUAL_UINT32(echoGap(0, 0), echoGap(0, 100)); // no relay: nothing to wait for
}

// Nothing to wait for after an offer, and an answer of the receiver proves that the relay passed the block on
void test_echo_wait_ends_with_the_answer()
{
    Rig r;
    r.autoEcho = false;
    r.toSend(150, 100);   // 2 blocks: the second one is the poll
    TEST_ASSERT_FALSE(r.t.waitEcho);
    TEST_ASSERT_EQUAL(MC5_DO_NEED, r.step());
    r.give(0);
    r.give(1);
    TEST_ASSERT_EQUAL(MC5_DO_SEND, r.step());
    TEST_ASSERT_TRUE(r.t.waitEcho);
    r.status(mkStatus(range(0, 0), MC5_X_PROGRESS));
    TEST_ASSERT_FALSE(r.t.waitEcho);
    Mc5XferTx o = r.t;    // an offer that leaves after the phase has moved on
    o.sentPending = true;
    o.sentIsBlock = false;
    mc5TxSent(o, true, r.now);
    TEST_ASSERT_FALSE(o.waitEcho);
}

void test_polls_and_offers_are_no_blocks_for_the_breather()
{
    Rig r;
    r.R = 0;
    r.toSend(300, 100);   // 3 blocks, the window ends with the poll
    r.sendWindow();
    const uint32_t tb = r.t.tBreath;
    TEST_ASSERT_TRUE(r.t.breathSet);
    r.now = tb + MC5_BREATH_EVERY_MS + 100000u;   // long since the breather is due
    r.t.tDeadline = r.now;                        // the poll timed out: the poll block again
    TEST_ASSERT_EQUAL(MC5_DO_SEND, r.step());
    TEST_ASSERT_TRUE(r.blockOut().poll);
    TEST_ASSERT_EQUAL(tb, r.t.tBreath);                                  // a poll block again is no block
    TEST_ASSERT_EQUAL(r.now - r.sendAir + share(r.o.len, 0), r.t.tNext);  // and gets no breather
    // a probe (offer) neither
    Rig q;
    q.R = 0;
    q.toSend(100, 100);
    q.sendWindow();
    const uint32_t tb2 = q.t.tBreath;
    q.status(mkStatus(range(0, 1)));
    q.step();
    q.now += MC5_VERIFY_MS + MC5_BREATH_EVERY_MS;
    TEST_ASSERT_EQUAL(MC5_DO_SEND, q.step());
    TEST_ASSERT_EQUAL(MC5_T_OFFER, q.o.type);
    TEST_ASSERT_EQUAL(tb2, q.t.tBreath);
}

// ---- mc5TxSent and the phases ----
void test_cancel_while_the_frame_is_in_the_radio_queue()
{
    Rig r;
    r.autoSent = false;
    r.start();
    TEST_ASSERT_EQUAL(MC5_DO_SEND, r.step());
    TEST_ASSERT_TRUE(mc5TxCancel(r.t, XID, r.now));
    TEST_ASSERT_EQUAL(MC5_DO_REPORT, r.step());   // the app is told at once
    TEST_ASSERT_EQUAL(MC5_X_CANCELLED, r.o.state);
    r.expectNothing();                            // the cancelled status waits for the radio queue
    r.now += 1000;
    mc5TxSent(r.t, true, r.now);
    TEST_ASSERT_EQUAL(MC5_DO_SEND, r.step());
    TEST_ASSERT_EQUAL(MC5_T_STATUS, r.o.type);
    TEST_ASSERT_FALSE(mc5TxStart(r.t, mkOffer(500, 100), fakeAir, r.now));   // the cancel frame is in the queue too
    mc5TxSent(r.t, true, r.now + 100);
    TEST_ASSERT_TRUE(mc5TxStart(r.t, mkOffer(500, 100), fakeAir, r.now + 100));
}

void test_done_before_the_report_of_the_frame_then_new_transfer()
{
    Rig r;
    r.autoSent = false;
    r.start();
    TEST_ASSERT_EQUAL(MC5_DO_SEND, r.step());
    r.status(mkStatus(range(0, 0), MC5_X_REFUSED, -1, XID, MC5_R_BUSY));
    TEST_ASSERT_EQUAL(MC5_DO_REPORT, r.step());   // the report does not wait for the radio
    TEST_ASSERT_EQUAL(MC5_X_REFUSED, r.o.state);
    r.expectNothing();
    // the old frame is still in the queue: a new transfer would take its report for its own first frame
    TEST_ASSERT_FALSE(mc5TxStart(r.t, mkOffer(500, 100), fakeAir, r.now));
    mc5TxSent(r.t, true, r.now + 500);
    TEST_ASSERT_TRUE(mc5TxStart(r.t, mkOffer(500, 100), fakeAir, r.now + 500));
    TEST_ASSERT_EQUAL(MC5_DO_SEND, r.step());
    TEST_ASSERT_TRUE(r.t.sentPending);   // of the new frame only
    // a second report of the old frame (or of none) changes nothing
    r.now += 500;
    mc5TxSent(r.t, true, r.now);
    const uint32_t dl = r.t.tDeadline, nx = r.t.tNext;
    mc5TxSent(r.t, true, r.now + 5000);
    TEST_ASSERT_EQUAL(dl, r.t.tDeadline);
    TEST_ASSERT_EQUAL(nx, r.t.tNext);
}

void test_sent_without_a_frame_is_ignored()
{
    Rig r;
    r.start();
    const uint32_t dl = r.t.tDeadline, nx = r.t.tNext;
    mc5TxSent(r.t, true, r.now + 7000);
    mc5TxSent(r.t, false, r.now + 7000);
    TEST_ASSERT_EQUAL(dl, r.t.tDeadline);
    TEST_ASSERT_EQUAL(nx, r.t.tNext);
    TEST_ASSERT_EQUAL(MC5_DO_SEND, r.step());
}

void test_dropped_frames_do_not_hang_the_transfer()
{
    Rig r;
    r.autoSent = false;
    r.start();
    for (int k = 0; k < MC5_OFFER_TRIES; k++)   // the radio drops every offer
    {
        TEST_ASSERT_EQUAL(MC5_DO_SEND, r.step());
        mc5TxSent(r.t, false, r.now + 10);
        TEST_ASSERT_FALSE(r.t.sentPending);
        r.now += waitFlood();
    }
    r.expectFinal(MC5_X_FAILED, MC5_R_NO_PATH);
}

void test_sent_across_the_clock_wrap()
{
    Rig r;
    r.now = 0xFFFFFF00u;
    r.autoSent = false;
    r.start();
    TEST_ASSERT_EQUAL(MC5_DO_SEND, r.step());
    r.now = 0x00000500u;   // 0x600 ms later, the clock has wrapped
    mc5TxSent(r.t, true, r.now);
    r.now += waitFlood() - 1;
    r.expectNothing();
    r.now += 1;
    TEST_ASSERT_EQUAL(MC5_DO_SEND, r.step());
}

void test_take_over_while_a_frame_is_in_the_queue()
{
    Rig r;
    r.toSend(1000, 100);
    r.sendWindow();
    r.status(mkStatus(range(0, 10)));
    r.step();
    r.now += MC5_VERIFY_MS;
    r.autoSent = false;
    TEST_ASSERT_EQUAL(MC5_DO_SEND, r.step());   // the probe is in the queue
    r.status(mkStatus(range(0, 0), MC5_X_ACCEPT));   // the other app answers with nothing
    TEST_ASSERT_EQUAL(MC5_DO_REPORT, r.step());
    r.expectNothing();   // the new window waits for the report of the probe
    mc5TxSent(r.t, true, r.now + 200);
    r.now += 200;
    TEST_ASSERT_EQUAL(MC5_DO_NEED, r.step());
    TEST_ASSERT_EQUAL(0, r.o.index);
}

// ===== the simulated chain =====
struct Ev { uint32_t at; int kind; Mc5Status st; Mc5Path back; bool useBack; unsigned idx; };

struct Sim
{
    Mc5XferTx t;
    uint32_t now;
    unsigned R;
    uint32_t size;
    uint8_t bl;
    unsigned total;
    unsigned lossTx, lossRx;   // permille per frame
    uint32_t appDelay;
    std::vector<Ev> ev;
    uint32_t busyUntil;
    uint8_t rmap[32];
    bool supplied[255];
    int nBlocks, nPolls, nFlood, nTarg, nNeed, nFinal, nCancel, maxAhead;
    Mc5XferOut fin;
    bool lastValid;
    uint32_t lastT;
    size_t lastLen;
    bool probeSeen;
    bool sentPend;   // the radio reports the end of the transmission to mc5TxSent()
    uint32_t sentAt;

    Sim(unsigned r, uint32_t sz, uint8_t b, uint32_t start = T0) : now(start), R(r), size(sz), bl(b), lossTx(0), lossRx(0), appDelay(300), busyUntil(start)
    {
        memset(&t, 0, sizeof t);
        total = (size + bl - 1) / bl;
        memset(rmap, 0, sizeof rmap);
        memset(supplied, 0, sizeof supplied);
        nBlocks = nPolls = nFlood = nTarg = nNeed = nFinal = nCancel = maxAhead = 0;
        lastValid = false;
        lastT = 0;
        lastLen = 0;
        probeSeen = false;
        sentPend = false;
        sentAt = 0;
        memset(&fin, 0, sizeof fin);
        TEST_ASSERT_TRUE(mc5TxStart(t, mkOffer(size, bl), fakeAir, now));
    }
    unsigned rcount() const
    {
        unsigned n = 0;
        for (unsigned i = 0; i < total; i++)
            n += (rmap[i >> 3] & (0x80 >> (i & 7))) ? 1u : 0u;
        return n;
    }
    std::vector<int> rblocks() const
    {
        std::vector<int> v;
        for (unsigned i = 0; i < total; i++)
            if (rmap[i >> 3] & (0x80 >> (i & 7)))
                v.push_back((int)i);
        return v;
    }
    bool lost(unsigned permille) { return permille && rnd() % 1000 < permille; }
    void reply(uint8_t state, bool flooded, uint32_t delay)
    {
        if (lost(lossRx))
            return;
        Ev e;
        memset(&e, 0, sizeof e);
        e.at = now + delay;
        e.kind = 1;
        e.st = mkStatus(rblocks(), state, flooded ? (int)R : -1);
        e.useBack = flooded;
        e.back = mkPath(R, 0x200);
        ev.push_back(e);
    }
    void onSend(const Mc5XferOut &o)
    {
        if (lost(lossTx))
            return;
        const uint32_t d = fakeAir(frameLen(o.len, R)) + 200u * (R + 1u);
        if (o.type == MC5_T_OFFER)
        {
            Mc5Offer od;
            TEST_ASSERT_EQUAL(0, mc5T19Decode(o.body, o.len, od));
            if (!o.targeted)
            {
                reply(rcount() ? MC5_X_PROGRESS : MC5_X_ACCEPT, true, d);
                return;
            }
            if (rcount() == total)   // the probe: all there and the digest right
                reply(MC5_X_DONE, false, d);
            else
                reply(rcount() ? MC5_X_PROGRESS : MC5_X_ACCEPT, false, d);
        }
        else if (o.type == MC5_T_BLOCK)
        {
            Mc5Block b;
            TEST_ASSERT_EQUAL(0, mc5T20Decode(o.body, o.len, b));
            rmap[b.index >> 3] |= (uint8_t)(0x80 >> (b.index & 7));
            if (b.poll)
                reply(MC5_X_PROGRESS, false, d);
        }
    }
    void checkSend(const Mc5XferOut &o)
    {
        TEST_ASSERT_TRUE(o.type == MC5_T_OFFER || o.type == MC5_T_BLOCK || o.type == MC5_T_STATUS);
        if (o.type == MC5_T_OFFER)
        {
            if (o.targeted)
            {
                nTarg++;
                TEST_ASSERT_EQUAL(R, o.path.count);
            }
            else
                nFlood++;
            return;
        }
        if (o.type == MC5_T_STATUS)
        {
            nCancel++;
            return;
        }
        Mc5Block b;
        TEST_ASSERT_EQUAL(0, mc5T20Decode(o.body, o.len, b));
        TEST_ASSERT_TRUE(o.targeted);
        TEST_ASSERT_EQUAL(R, o.path.count);
        TEST_ASSERT_TRUE(b.index < total);
        TEST_ASSERT_EQUAL(b.index + 1u < total ? bl : size - (total - 1u) * bl, b.len);
        for (unsigned j = 0; j < b.len; j++)
            TEST_ASSERT_EQUAL_UINT8(pat(b.index, j), b.data[j]);
        TEST_ASSERT_TRUE(supplied[b.index]);   // never a block the app has not given
        nBlocks++;
        if (b.poll)
            nPolls++;
        else
            TEST_ASSERT_FALSE(t.map[b.index >> 3] & (0x80 >> (b.index & 7)));   // only missing blocks, apart from the poll
        if (lastValid)   // channel share: period of block starts
            TEST_ASSERT_TRUE((int32_t)(now - lastT) >= (int32_t)(2u * (R + 1u) * fakeAir(frameLen(lastLen, R))));
        lastValid = true;
        lastT = now;
        lastLen = o.len;
    }
    void tick()
    {
        for (size_t i = 0; i < ev.size();)
        {
            if ((int32_t)(now - ev[i].at) >= 0)
            {
                Ev e = ev[i];
                ev.erase(ev.begin() + (long)i);
                if (e.kind == 1)
                {
                    if (e.useBack)
                        mc5TxBackPath(t, e.back);
                    mc5TxStatus(t, rxStation(), e.st, now);
                }
                else
                {
                    std::vector<uint8_t> d(e.idx + 1 < total ? bl : size - (total - 1u) * bl);
                    for (size_t j = 0; j < d.size(); j++)
                        d[j] = pat(e.idx, (unsigned)j);
                    if (mc5TxData(t, XID, (uint8_t)e.idx, d.data(), d.size()))
                        supplied[e.idx] = true;
                }
            }
            else
                i++;
        }
        if (sentPend && (int32_t)(now - sentAt) >= 0)
        {
            sentPend = false;
            mc5TxSent(t, true, sentAt);
        }
        bool free = (int32_t)(now - busyUntil) >= 0;
        for (int guard = 0; guard < 50; guard++)
        {
            Mc5XferOut o;
            memset(&o, 0, sizeof o);
            Mc5Do d = mc5TxStep(t, free, o, now);
            if (d == MC5_DO_NOTHING)
                return;
            if (d == MC5_DO_SEND)
            {
                TEST_ASSERT_TRUE(free);
                free = false;
                busyUntil = now + fakeAir(frameLen(o.len, R));
                sentPend = true;
                sentAt = busyUntil;
                checkSend(o);
                onSend(o);
            }
            else if (d == MC5_DO_NEED)
            {
                nNeed++;
                TEST_ASSERT_TRUE(o.count >= 1 && o.count <= 2);
                TEST_ASSERT_TRUE(o.index + o.count <= total);
                int asked = 0;
                for (int k = 0; k < 2; k++)
                    asked += t.cacheIdx[k] != 0xFF ? 1 : 0;
                if (asked > maxAhead)
                    maxAhead = asked;
                for (unsigned k = 0; k < o.count; k++)
                {
                    Ev e;
                    memset(&e, 0, sizeof e);
                    e.at = now + appDelay;
                    e.kind = 2;
                    e.idx = o.index + k;
                    ev.push_back(e);
                }
            }
            else if (d == MC5_DO_REPORT)
            {
                if (o.state >= MC5_X_DONE)
                {
                    nFinal++;
                    fin = o;
                }
            }
            else
                TEST_FAIL_MESSAGE("DATA or OFFER from the sender");
        }
        TEST_FAIL_MESSAGE("step never ends");
    }
    bool run(uint32_t maxMs)
    {
        for (uint32_t k = 0; k < maxMs / 10; k++)
        {
            tick();
            if (nFinal && t.phase == 0)
                return true;
            now += 10;
        }
        return false;
    }
};

void chain(unsigned R, uint32_t start)
{
    Sim s(R, 25000, 180, start);
    TEST_ASSERT_TRUE(s.run(3600000));
    TEST_ASSERT_EQUAL(1, s.nFinal);
    TEST_ASSERT_EQUAL(MC5_X_DONE, s.fin.state);
    TEST_ASSERT_EQUAL(139, s.fin.done);
    TEST_ASSERT_EQUAL(139, s.fin.total);
    TEST_ASSERT_EQUAL(139, (int)s.rcount());
    TEST_ASSERT_EQUAL(139, s.nBlocks);   // no block twice, none lost
    TEST_ASSERT_EQUAL(9, s.nPolls);      // 8 windows of 16 and one of 11
    TEST_ASSERT_EQUAL(1, s.nFlood);
    TEST_ASSERT_EQUAL(2, s.nTarg);       // the greeting and the probe
    TEST_ASSERT_EQUAL(0, s.nCancel);
    TEST_ASSERT_TRUE(s.maxAhead <= 2);
    TEST_ASSERT_TRUE(s.nNeed >= 70);
}

void test_chain_25000_direct() { chain(0, T0); }
void test_chain_25000_one_relay() { chain(1, T0); }
void test_chain_25000_four_relays_across_the_wrap() { chain(4, 0xFFFFFFFFu - 20000u); }

void test_chain_with_loss_arrives_byte_for_byte()
{
    for (unsigned R = 0; R <= 4; R += 2)
        for (int seed = 0; seed < 3; seed++)
        {
            g_rng = 0x1234567ull * (uint64_t)(seed + 1) + R;
            Sim s(R, 25000, 180);
            s.lossTx = 50;
            s.lossRx = 50;
            TEST_ASSERT_TRUE(s.run(7200000));
            TEST_ASSERT_EQUAL(1, s.nFinal);
            TEST_ASSERT_EQUAL(MC5_X_DONE, s.fin.state);
            TEST_ASSERT_EQUAL(139, (int)s.rcount());
            TEST_ASSERT_TRUE(s.nBlocks >= 139 && s.nBlocks < 139 * 2);
        }
}

void test_second_transfer_after_the_first()
{
    Sim s(1, 3000, 100);
    TEST_ASSERT_TRUE(s.run(600000));
    TEST_ASSERT_EQUAL(MC5_X_DONE, s.fin.state);
    TEST_ASSERT_TRUE(mc5TxStart(s.t, mkOffer(1000, 100), fakeAir, s.now));
    Mc5XferOut o;
    TEST_ASSERT_EQUAL(MC5_DO_SEND, mc5TxStep(s.t, true, o, s.now));
    TEST_ASSERT_FALSE(o.targeted);
    TEST_ASSERT_EQUAL(0, s.t.map[0]);
    TEST_ASSERT_EQUAL(10, s.t.total);
}

// ===== random events =====
void checkInv(const Mc5XferTx &t, const uint8_t *prevMap, bool sameRun)   // sameRun: no shrink since the last check
{
    if (t.phase == 0 && !t.reportDue)
        return;
    TEST_ASSERT_TRUE(t.total >= 1 && t.total <= 255);
    TEST_ASSERT_TRUE(t.tries <= MC5_XFER_TRIES);
    TEST_ASSERT_TRUE(t.offers <= MC5_XFER_TRIES);
    TEST_ASSERT_TRUE(t.floods >= 1 && t.floods <= 2);
    TEST_ASSERT_TRUE(t.path.count <= MC5_RELAYS_MAX);
    for (unsigned i = t.total; i < 256; i++)
        TEST_ASSERT_FALSE(t.map[i >> 3] & (0x80 >> (i & 7)));   // I1: no bit for a block that does not exist
    if (sameRun)
        for (int i = 0; i < 32; i++)
            TEST_ASSERT_EQUAL(prevMap[i], prevMap[i] & t.map[i]);   // I2: confirmed is never taken back
    for (int i = 0; i < 2; i++)   // I3: cache slots are distinct, in range, of the right length
    {
        if (t.cacheIdx[i] == 0xFF)
        {
            TEST_ASSERT_EQUAL(0, t.cacheLen[i]);
            continue;
        }
        TEST_ASSERT_TRUE(t.cacheIdx[i] < t.total);
        if (t.cacheLen[i])
            TEST_ASSERT_EQUAL(t.cacheIdx[i] + 1u < t.total ? t.offer.blockLen : t.offer.size - (t.total - 1u) * t.offer.blockLen, t.cacheLen[i]);
        if (i == 1)
            TEST_ASSERT_TRUE(t.cacheIdx[0] != t.cacheIdx[1]);
    }
    TEST_ASSERT_TRUE(t.winLeft <= MC5_WINDOW);
}

void test_random_events_200000_steps()
{
    g_rng = 0xC0FFEE1234ull;
    Mc5XferTx t;
    memset(&t, 0, sizeof t);
    uint32_t now = 0xFFFFFF00u;
    bool active = false;
    int starts = 0, finals = 0, sends = 0, needs = 0, blocks = 0;
    uint8_t prev[32];
    memset(prev, 0, sizeof prev);
    bool havePrev = false;
    int shrinkSeen = 0, sentSeen = 0;
    uint8_t prevShrinks = 0;
    uint32_t lastBlock = 0, lastBlockLen = 0;
    bool haveBlock = false;
    unsigned lastBlockR = 0;
    uint8_t data[200];
    for (int i = 0; i < 200; i++)
        data[i] = (uint8_t)rnd();

    for (int step = 0; step < 200000; step++)
    {
        const uint32_t pick = rnd() % 100;
        const uint16_t xid = (rnd() % 10 == 0) ? (uint16_t)rnd() : XID;
        if (pick < 30)
        {
            static const uint32_t jumps[] = {0, 1, 10, 100, 1000, 2999, 3000, 3001, 9000, 15000, 60000};
            now += jumps[rnd() % 11];
        }
        else if (pick < 38)
        {
            Mc5Offer o = mkOffer(1 + rnd() % 30000, (uint8_t)(rnd() % 200), (rnd() % 4 == 0) ? 0 : XID);
            if (rnd() % 2)
                o.size = 100 + rnd() % 2500, o.blockLen = (uint8_t)(50 + rnd() % 100);
            if (mc5TxStart(t, o, fakeAir, now))
            {
                TEST_ASSERT_FALSE(active);
                active = true;
                starts++;
                havePrev = false;
                prevShrinks = 0;
            }
        }
        else if (pick < 55)
        {
            Mc5Status s;
            memset(&s, 0, sizeof s);
            s.xid = xid;
            s.state = (uint8_t)(rnd() % 100 < 96 ? 1 + rnd() % 2 : rnd() % 8);
            s.reason = (uint8_t)(rnd() % 11);
            s.mapLen = (uint8_t)(rnd() % 4 == 0 ? rnd() % 36 : (t.total + 7) / 8);
            for (unsigned k = 0; k < s.mapLen && k < 32; k++)
                s.map[k] = (rnd() % 4) ? 0 : (uint8_t)(rnd() & rnd() & rnd());
            if (s.mapLen > 32)
                s.mapLen = 32;
            if (rnd() % 2)
            {
                s.hasPath = true;
                s.path = mkPath(rnd() % 18 > 15 ? 15 : rnd() % 4, 0x100);
            }
            Mc5Station from = rxStation();
            if (rnd() % 10 == 0)
                from.ssid = (uint8_t)rnd();
            mc5TxStatus(t, from, s, now);
        }
        else if (pick < 75)
        {
            unsigned idx = rnd() % (t.total ? t.total + 1u : 5u);
            if (rnd() % 4 && t.cacheIdx[rnd() % 2] != 0xFF)   // mostly what was asked for
                idx = t.cacheIdx[rnd() % 2] == 0xFF ? idx : t.cacheIdx[(rnd() % 2)];
            unsigned len = (idx + 1 < t.total || rnd() % 3) ? t.offer.blockLen : (t.offer.size - (t.total ? (t.total - 1u) * t.offer.blockLen : 0));
            if (rnd() % 8 == 0)
                len = rnd() % 200;
            mc5TxData(t, xid, (uint8_t)idx, data, len);
        }
        else if (pick < 79)
            mc5TxBackPath(t, mkPath(rnd() % 17, 0x300));
        else if (pick == 98)
            mc5TxSent(t, rnd() % 2, now + rnd() % 20000);   // with or without a frame waiting
        else if (pick == 99)
        {
            if (mc5TxCancel(t, xid, now))
                TEST_ASSERT_TRUE(active);
        }
        const bool free = rnd() % 3 != 0;
        for (int guard = 0;; guard++)
        {
            TEST_ASSERT_TRUE(guard < 40);
            Mc5XferOut o;
            memset(&o, 0, sizeof o);
            Mc5Do d = mc5TxStep(t, free, o, now);
            if (d == MC5_DO_NOTHING)
                break;
            if (d == MC5_DO_SEND)
            {
                sends++;
                TEST_ASSERT_TRUE(free);   // I4: nothing sent while the radio is busy
                TEST_ASSERT_TRUE(active || o.type == MC5_T_STATUS);   // after the end only the cancelled status
                if (o.type == MC5_T_BLOCK)
                {
                    Mc5Block b;
                    TEST_ASSERT_EQUAL(0, mc5T20Decode(o.body, o.len, b));
                    TEST_ASSERT_TRUE(b.index < t.total);
                    blocks++;
                    if (haveBlock)   // I5: period of block starts
                        TEST_ASSERT_TRUE((int32_t)(now - lastBlock) >= (int32_t)(2u * (lastBlockR + 1u) * fakeAir(frameLen(lastBlockLen, lastBlockR))));   // by the path of the block before
                    haveBlock = true;
                    lastBlock = now;
                    lastBlockLen = o.len;
                    lastBlockR = t.path.count;
                }
                else
                    TEST_ASSERT_TRUE(o.type == MC5_T_OFFER || o.type == MC5_T_STATUS);
                {   // the radio reports back: mostly in time, sometimes dropped, twice, late or never (the 30 s fallback)
                    const uint32_t how = rnd() % 100, airMs = fakeAir(frameLen(o.len, o.targeted ? t.path.count : 0u));
                    if (how < 60)
                        mc5TxSent(t, true, now + airMs + rnd() % 3000);
                    else if (how < 75)
                        mc5TxSent(t, false, now + 10);
                    else if (how < 85)
                    {
                        mc5TxSent(t, true, now + airMs);
                        mc5TxSent(t, true, now + airMs + 5000);
                    }
                    sentSeen++;
                }
                break;   // one frame per radio hand-over
            }
            if (d == MC5_DO_NEED)
            {
                needs++;
                TEST_ASSERT_TRUE(o.count >= 1 && o.count <= 2 && o.index + o.count <= t.total);
            }
            if (d == MC5_DO_REPORT && o.state >= MC5_X_DONE)
            {
                TEST_ASSERT_TRUE(active);   // I6: exactly one final report per transfer
                active = false;
                finals++;
            }
            if (d == MC5_DO_REPORT)
                TEST_ASSERT_EQUAL(XID, o.xid);
        }
        if (t.phase == 0)
            haveBlock = false;
        const bool shrank = t.shrinks != prevShrinks && t.phase + t.reportDue != 0 && havePrev && t.shrinks > prevShrinks;
        if (shrank)
            shrinkSeen += t.shrinks - prevShrinks;
        prevShrinks = t.shrinks;
        checkInv(t, prev, havePrev && !shrank);   // I2 holds except across a replacing answer, which counts in `shrinks`
        if (t.phase != 0 || t.reportDue)
        {
            memcpy(prev, t.map, 32);
            havePrev = true;
        }
        if (t.phase == 0 && !t.reportDue)
            TEST_ASSERT_TRUE(!active);   // I7: idle means the final report was given
    }
    // drain whatever still runs
    for (int i = 0; i < 100 && (t.phase != 0 || t.reportDue); i++)
    {
        mc5TxCancel(t, XID, now);
        now += 20000;
        Mc5XferOut o;
        for (int g = 0; g < 40; g++)
        {
            Mc5Do d = mc5TxStep(t, true, o, now);
            if (d == MC5_DO_NOTHING)
                break;
            if (d == MC5_DO_REPORT && o.state >= MC5_X_DONE)
            {
                TEST_ASSERT_TRUE(active);
                active = false;
                finals++;
            }
        }
    }
    TEST_ASSERT_FALSE(active);
    TEST_ASSERT_EQUAL(starts, finals);
    printf("xfer_tx random: %d starts, %d sends (%d blocks), %d needs\n", starts, sends, blocks, needs);
    TEST_ASSERT_TRUE(shrinkSeen > 0 && sentSeen > 1000);
    printf("xfer_tx random shrinks: %d\n", shrinkSeen);
    TEST_ASSERT_TRUE(starts > 500 && blocks > 1000 && needs > 1000);
}
} // namespace

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_start_validation);
    RUN_TEST(test_seek_floods_offer_tries_times_then_failed_8);
    RUN_TEST(test_seek_status_rules);
    RUN_TEST(test_greet_no_answer_then_seek_again_then_failed_6);
    RUN_TEST(test_second_seek_fails_with_8);
    RUN_TEST(test_greet_status_goes_to_send);
    RUN_TEST(test_send_asks_again_after_3s_xfer_tries_times_then_cancelled_6);
    RUN_TEST(test_late_answer_of_the_app_resets_the_ask_count);
    RUN_TEST(test_data_rules);
    RUN_TEST(test_window_of_16_with_poll_on_the_last);
    RUN_TEST(test_poll_status_missing_blocks_then_only_those);
    RUN_TEST(test_only_missing_blocks_are_sent_again_after_wrap);
    RUN_TEST(test_map_is_never_taken_back);
    RUN_TEST(test_takeover_empty_map_in_greet);
    RUN_TEST(test_takeover_empty_map_in_verify);
    RUN_TEST(test_takeover_empty_map_in_poll_goes_through_seek);
    RUN_TEST(test_fourth_shrink_ends_the_transfer);
    RUN_TEST(test_status_filter);
    RUN_TEST(test_cache_never_more_than_two_ahead);
    RUN_TEST(test_poll_no_answer_repeats_polls_then_seek_then_failed_6);
    RUN_TEST(test_progress_resets_the_poll_count);
    RUN_TEST(test_answers_without_progress_end_like_silence);
    RUN_TEST(test_verify_probes_then_failed_6);
    RUN_TEST(test_verify_status_with_map_does_not_end_and_done_ends);
    RUN_TEST(test_terminal_status_in_every_phase);
    RUN_TEST(test_cancel_in_every_phase);
    RUN_TEST(test_cancel_before_anything_went_out_sends_nothing);
    RUN_TEST(test_cancel_frame_waits_for_the_radio_and_gives_up);
    RUN_TEST(test_no_hang_when_both_slots_are_taken);
    RUN_TEST(test_send_watchdog_ends_after_10_minutes);
    RUN_TEST(test_floods_count_is_reset_by_progress);
    RUN_TEST(test_offer_tries_constant);
    RUN_TEST(test_radio_busy_delays_the_timers);
    RUN_TEST(test_block_and_poll_need_a_free_radio);
    RUN_TEST(test_answer_wait_starts_at_the_end_of_the_send);
    RUN_TEST(test_share_is_counted_from_start_to_start);
    RUN_TEST(test_sent_fallback_after_90_s);
    RUN_TEST(test_breather_after_10_s_of_sending);
    RUN_TEST(test_next_block_waits_for_the_relay);
    RUN_TEST(test_echo_wait_ends_with_the_answer);
    RUN_TEST(test_polls_and_offers_are_no_blocks_for_the_breather);
    RUN_TEST(test_cancel_while_the_frame_is_in_the_radio_queue);
    RUN_TEST(test_done_before_the_report_of_the_frame_then_new_transfer);
    RUN_TEST(test_sent_without_a_frame_is_ignored);
    RUN_TEST(test_dropped_frames_do_not_hang_the_transfer);
    RUN_TEST(test_sent_across_the_clock_wrap);
    RUN_TEST(test_take_over_while_a_frame_is_in_the_queue);
    RUN_TEST(test_chain_25000_direct);
    RUN_TEST(test_chain_25000_one_relay);
    RUN_TEST(test_chain_25000_four_relays_across_the_wrap);
    RUN_TEST(test_chain_with_loss_arrives_byte_for_byte);
    RUN_TEST(test_second_transfer_after_the_first);
    RUN_TEST(test_random_events_200000_steps);
    return UNITY_END();
}
