// Gateway over the phone, pure part (src/phone_gw_core.h) and the two pieces it stands on: the 0x47 slot
// (src/ble_phone_drain.h) and the phone way of src/gw_link_status.cpp. Contract: docs/phone-gateway-api.md.
//
//   pio test -e native_phone_gw_core
#include <unity.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ble_phone_drain.h"
#include "gw_link_status.h"
#include "phone_gw_core.h"

static PgwState st;
static PgwInputs in;
static PgwOutputs out;

void setUp(void)
{
    gwLinkResetForTest();
    pgwInit(&st, 6);   // first session number: 7
    memset(&in, 0, sizeof(in));
    in.now = 1000;
    in.gwOn = in.swOn = in.codeSet = in.proven = in.ble = true;
    in.mtu = 247;
}

void tearDown(void) {}

static PgwOutputs &tick(uint32_t afterMs = 0)
{
    in.now += afterMs;
    pgwTick(&st, in, &out);
    return out;
}

// HELLO, OPEN taken by Bluetooth, STATE 0: an open relay, no own address.
static void openRelay()
{
    pgwOnHello(&st);
    TEST_ASSERT_TRUE(tick().sendOpen);
    pgwOpenTaken(&st, in.now);
    TEST_ASSERT_TRUE(pgwOnState(&st, st.session, 0, in.now));
    TEST_ASSERT_TRUE(tick().sendKeep);
}

// ---------------------------------------------------------------- the byte examples of the interface

static void test_example_hello_state_down(void)
{
    const uint8_t hello[] = {0x04, 0x47, 0x01, 0x01};
    const uint8_t state[] = {0x09, 0x47, 0x02, 0x07, 0x00, 0xC0, 0x00, 0x02, 0x01};
    const uint8_t down[] = {0x09, 0x47, 0x03, 0x07, 0x00, 0x01, 0x0A, 0x0B, 0x0C};
    PgwIn f;
    TEST_ASSERT_TRUE(pgwDecode(hello, sizeof(hello), &f));
    TEST_ASSERT_EQUAL(PGW_OP_HELLO, f.op);
    TEST_ASSERT_EQUAL(1, f.version);
    TEST_ASSERT_TRUE(pgwDecode(state, sizeof(state), &f));
    TEST_ASSERT_EQUAL(PGW_OP_STATE, f.op);
    TEST_ASSERT_EQUAL(7, f.session);
    TEST_ASSERT_EQUAL(0, f.state);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(state + 5, f.ip, 4);
    TEST_ASSERT_TRUE(pgwDecode(down, sizeof(down), &f));
    TEST_ASSERT_EQUAL(PGW_OP_DOWN, f.op);
    TEST_ASSERT_EQUAL(0x01, f.part);
    TEST_ASSERT_EQUAL(3, f.dlen);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(down + 6, f.data, 3);
    // a frame that claims more than was received, a node op, an unknown op
    TEST_ASSERT_FALSE(pgwDecode(down, sizeof(down) - 1, &f));
    const uint8_t open[] = {0x03, 0x47, 0x81};
    const uint8_t unknown[] = {0x03, 0x47, 0x10};
    TEST_ASSERT_FALSE(pgwDecode(open, sizeof(open), &f));
    TEST_ASSERT_FALSE(pgwDecode(unknown, sizeof(unknown), &f));
}

static void test_example_open_close(void)
{
    const uint8_t open[] = {0x47, 0x10, 0x81, 0x07, 0xC6, 0x07, 0x09, 0x31, 0x39, 0x32, 0x2E, 0x30, 0x2E, 0x32, 0x2E, 0x31};
    const uint8_t close[] = {0x47, 0x05, 0x82, 0x07, 0x01};
    uint8_t b[PHONE_GW_MAX];
    TEST_ASSERT_EQUAL(sizeof(open), pgwEncodeOpen(b, 7, 1990, "192.0.2.1"));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(open, b, sizeof(open));
    TEST_ASSERT_EQUAL(sizeof(close), pgwEncodeClose(b, 7, PGW_CLOSE_OWN_NET));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(close, b, sizeof(close));
    TEST_ASSERT_EQUAL(0, pgwEncodeOpen(b, 7, 1990, ""));
    char longName[65];
    memset(longName, 'a', 64);
    longName[64] = 0;
    TEST_ASSERT_EQUAL(0, pgwEncodeOpen(b, 7, 1990, longName));
    longName[63] = 0;
    TEST_ASSERT_EQUAL(70, pgwEncodeOpen(b, 7, 1990, longName));
}

static void test_example_up_frames(void)
{
    static PgwSplitter s;
    memset(&s, 0, sizeof(s));
    uint8_t b[PHONE_GW_MAX];
    const uint8_t four[] = {1, 2, 3, 4};
    const uint8_t up[] = {0x47, 0x0A, 0x83, 0x07, 0x00, 0x01, 0x01, 0x02, 0x03, 0x04};
    TEST_ASSERT_TRUE(pgwSplitStart(&s, four, 4, 247));
    TEST_ASSERT_EQUAL(sizeof(up), pgwSplitFrame(&s, 7, b));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(up, b, sizeof(up));

    pgwSplitReset(&s);
    uint8_t big[PGW_UP_MAX];
    memset(big, 0x55, sizeof(big));
    s.next = 1;
    TEST_ASSERT_TRUE(pgwSplitStart(&s, big, sizeof(big), 247));
    const uint8_t first[] = {0x47, 0xF4, 0x83, 0x07, 0x01, 0x02};
    const uint8_t second[] = {0x47, 0x3B, 0x83, 0x07, 0x01, 0x12};
    TEST_ASSERT_EQUAL(6 + 238, pgwSplitFrame(&s, 7, b));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(first, b, 6);
    TEST_ASSERT_TRUE(phoneGwOutOk(b, 244));
    pgwSplitAdvance(&s);
    TEST_ASSERT_EQUAL(6 + 53, pgwSplitFrame(&s, 7, b));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(second, b, 6);
    pgwSplitAdvance(&s);
    TEST_ASSERT_FALSE(pgwSplitBusy(&s));
    TEST_ASSERT_EQUAL(0, pgwSplitFrame(&s, 7, b));
}

// ---------------------------------------------------------------- split and join

static void splitRound(uint16_t mtu, size_t n, unsigned wantParts)
{
    static PgwSplitter s;
    static PgwJoiner j;
    memset(&s, 0, sizeof(s));
    memset(&j, 0, sizeof(j));
    uint8_t data[PGW_UP_MAX], got[PGW_UP_MAX], b[PHONE_GW_MAX];
    for (size_t i = 0; i < n; i++)
        data[i] = (uint8_t)(i * 7 + 1);
    TEST_ASSERT_TRUE(pgwSplitStart(&s, data, n, mtu));
    TEST_ASSERT_FALSE(pgwSplitStart(&s, data, n, mtu));   // busy
    size_t len = 0, joined = 0, chunk = 0;
    unsigned parts = 0;
    for (size_t f = pgwSplitFrame(&s, 7, b); f != 0; f = pgwSplitFrame(&s, 7, b))
    {
        TEST_ASSERT_TRUE(f <= (size_t)(mtu - 3) && f <= PHONE_GW_MAX);
        TEST_ASSERT_EQUAL(f, b[1]);
        TEST_ASSERT_EQUAL(parts, b[5] >> 4);
        TEST_ASSERT_EQUAL(wantParts, b[5] & 0x0F);
        if (parts == 0)
            chunk = f - 6;
        else if (parts + 1 < wantParts)
            TEST_ASSERT_EQUAL(chunk, f - 6);
        memcpy(got + len, b + 6, f - 6);
        len += f - 6;
        if (n <= PGW_DOWN_MAX)
            joined = pgwJoinFeed(&j, b[4], b[5], b + 6, f - 6, 100 + parts);
        parts++;
        pgwSplitAdvance(&s);
    }
    TEST_ASSERT_EQUAL(wantParts, parts);
    TEST_ASSERT_EQUAL(n, len);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(data, got, n);
    if (n <= PGW_DOWN_MAX)
    {
        TEST_ASSERT_EQUAL(n, joined);
        TEST_ASSERT_EQUAL_HEX8_ARRAY(data, j.buf, n);
        TEST_ASSERT_EQUAL(0, j.buf[n]);
    }
}

static void test_split_join_mtu_100_185_247(void)
{
    splitRound(100, 291, 4);
    splitRound(185, 291, 2);
    splitRound(247, 291, 2);
    splitRound(100, 255, 3);
    splitRound(185, 255, 2);
    splitRound(247, 255, 2);
    splitRound(517, 291, 2);   // the frame stays at 244
    splitRound(100, 91, 1);
    splitRound(100, 92, 2);
    static PgwSplitter s;
    memset(&s, 0, sizeof(s));
    uint8_t d[PGW_UP_MAX + 1] = {0};
    TEST_ASSERT_FALSE(pgwSplitStart(&s, d, 291, 99));    // below the MTU floor
    TEST_ASSERT_FALSE(pgwSplitStart(&s, d, 292, 247));
    TEST_ASSERT_FALSE(pgwSplitStart(&s, d, 0, 247));
    TEST_ASSERT_TRUE(pgwSplitStart(&s, d, 1, 247));
    TEST_ASSERT_EQUAL(0, s.number);
    pgwSplitAdvance(&s);
    TEST_ASSERT_TRUE(pgwSplitStart(&s, d, 1, 247));
    TEST_ASSERT_EQUAL(1, s.number);                      // one up per datagram
}

static void test_lost_duplicate_foreign_parts(void)
{
    static PgwJoiner j;
    memset(&j, 0, sizeof(j));
    const uint8_t a[] = {1, 2}, b[] = {3, 4}, c[] = {5};
    // lost first part
    TEST_ASSERT_EQUAL(0, pgwJoinFeed(&j, 1, 0x12, b, 2, 0));
    TEST_ASSERT_EQUAL(0, j.have);
    // lost middle part
    TEST_ASSERT_EQUAL(0, pgwJoinFeed(&j, 2, 0x03, a, 2, 0));
    TEST_ASSERT_EQUAL(0, pgwJoinFeed(&j, 2, 0x23, c, 1, 0));
    TEST_ASSERT_EQUAL(0, j.have);
    // duplicated part
    TEST_ASSERT_EQUAL(0, pgwJoinFeed(&j, 3, 0x03, a, 2, 0));
    TEST_ASSERT_EQUAL(0, pgwJoinFeed(&j, 3, 0x13, b, 2, 0));
    TEST_ASSERT_EQUAL(0, pgwJoinFeed(&j, 3, 0x13, b, 2, 0));
    TEST_ASSERT_EQUAL(0, pgwJoinFeed(&j, 3, 0x23, c, 1, 0));
    // foreign number in the middle drops what was there
    TEST_ASSERT_EQUAL(0, pgwJoinFeed(&j, 4, 0x02, a, 2, 0));
    TEST_ASSERT_EQUAL(0, pgwJoinFeed(&j, 9, 0x12, b, 2, 0));
    TEST_ASSERT_EQUAL(0, pgwJoinFeed(&j, 4, 0x12, b, 2, 0));
    // index 0 with another number starts a new datagram
    TEST_ASSERT_EQUAL(0, pgwJoinFeed(&j, 5, 0x02, a, 2, 0));
    TEST_ASSERT_EQUAL(0, pgwJoinFeed(&j, 6, 0x02, b, 2, 0));
    TEST_ASSERT_EQUAL(3, pgwJoinFeed(&j, 6, 0x12, c, 1, 0));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(b, j.buf, 2);
    // count changes, count 0, count 5, index >= count
    TEST_ASSERT_EQUAL(0, pgwJoinFeed(&j, 7, 0x02, a, 2, 0));
    TEST_ASSERT_EQUAL(0, pgwJoinFeed(&j, 7, 0x13, b, 2, 0));
    TEST_ASSERT_EQUAL(0, pgwJoinFeed(&j, 8, 0x00, a, 2, 0));
    TEST_ASSERT_EQUAL(0, pgwJoinFeed(&j, 8, 0x05, a, 2, 0));
    TEST_ASSERT_EQUAL(0, pgwJoinFeed(&j, 8, 0x11, a, 2, 0));
    TEST_ASSERT_EQUAL(0, j.have);
}

static void test_join_timeout_and_length_limit(void)
{
    static PgwJoiner j;
    memset(&j, 0, sizeof(j));
    static uint8_t d[238];
    TEST_ASSERT_EQUAL(0, pgwJoinFeed(&j, 1, 0x02, d, 10, 0));
    TEST_ASSERT_EQUAL(20, pgwJoinFeed(&j, 1, 0x12, d, 10, 9999));
    TEST_ASSERT_EQUAL(0, pgwJoinFeed(&j, 2, 0x02, d, 10, 0));
    TEST_ASSERT_EQUAL(0, pgwJoinFeed(&j, 2, 0x12, d, 10, 10000));
    TEST_ASSERT_EQUAL(1, j.dropped);
    TEST_ASSERT_EQUAL(0, pgwJoinFeed(&j, 3, 0x02, d, 238, 0));
    TEST_ASSERT_EQUAL(255, pgwJoinFeed(&j, 3, 0x12, d, 17, 0));
    TEST_ASSERT_EQUAL(0, pgwJoinFeed(&j, 4, 0x02, d, 238, 0));
    TEST_ASSERT_EQUAL(0, pgwJoinFeed(&j, 4, 0x12, d, 18, 0));   // 256: longer than allowed
    TEST_ASSERT_EQUAL(2, j.dropped);
}

static void test_rate_limit(void)
{
    PgwRate r;
    memset(&r, 0, sizeof(r));
    pgwRateReset(&r, 0xFFFFFF00u);
    uint32_t now = 0xFFFFFF00u;
    for (int i = 0; i < 5; i++)
        TEST_ASSERT_TRUE(pgwRateAllow(&r, now));   // burst of 5
    TEST_ASSERT_FALSE(pgwRateAllow(&r, now));
    TEST_ASSERT_FALSE(pgwRateAllow(&r, now + 199));
    TEST_ASSERT_TRUE(pgwRateAllow(&r, now + 200));
    TEST_ASSERT_FALSE(pgwRateAllow(&r, now + 200));
    TEST_ASSERT_EQUAL(3, r.dropped);
    now += 100000;   // across the wrap: the budget is capped, not added up
    for (int i = 0; i < 5; i++)
        TEST_ASSERT_TRUE(pgwRateAllow(&r, now));
    TEST_ASSERT_FALSE(pgwRateAllow(&r, now));
}

// ---------------------------------------------------------------- state machine

static void test_needs_everything(void)
{
    TEST_ASSERT_FALSE(tick().sendOpen);   // no HELLO
    pgwOnHello(&st);
    bool *flags[] = {&in.gwOn, &in.swOn, &in.codeSet, &in.proven, &in.ble};
    for (bool *f : flags)
    {
        *f = false;
        TEST_ASSERT_FALSE(tick().sendOpen);
        *f = true;
    }
    in.regBlocked = true;
    TEST_ASSERT_FALSE(tick().sendOpen);
    in.regBlocked = false;
    in.mtu = 99;
    TEST_ASSERT_FALSE(tick().sendOpen);
    in.mtu = 100;
    TEST_ASSERT_TRUE(tick().sendOpen);
    TEST_ASSERT_FALSE(out.flushQueue);     // the own way may still drain it
    TEST_ASSERT_EQUAL(7, st.session);
    TEST_ASSERT_FALSE(pgwMaySendUp(&st));
    TEST_ASSERT_TRUE(pgwOwnMayKeep(&st));   // OPEN alone does not stop the own way
    pgwOnState(&st, 7, 0, in.now);
    TEST_ASSERT_FALSE(pgwOwnMayKeep(&st));
    TEST_ASSERT_TRUE(tick().flushQueue);
    TEST_ASSERT_FALSE(tick().flushQueue);
}

static void test_session_wraps_to_one(void)
{
    pgwInit(&st, 254);   // first OPEN: 255
    pgwOnHello(&st);
    TEST_ASSERT_TRUE(tick().sendOpen);
    TEST_ASSERT_EQUAL(255, st.session);
    pgwOpenTaken(&st, in.now);
    TEST_ASSERT_TRUE(tick(10000).sendOpen);
    TEST_ASSERT_EQUAL(1, st.session);
    TEST_ASSERT_FALSE(out.flushQueue);   // a repeated OPEN leaves the queue alone
}

static void test_lost_open_or_state_repeats_open_with_doubling(void)
{
    pgwOnHello(&st);
    TEST_ASSERT_TRUE(tick().sendOpen);
    TEST_ASSERT_FALSE(tick(600000).sendOpen);   // Bluetooth has not taken it yet: no timer
    uint32_t wait = 10000;
    for (int i = 0; i < 8; i++)
    {
        pgwOpenTaken(&st, in.now);
        const uint8_t before = st.session;
        TEST_ASSERT_FALSE(tick(wait - 1).sendOpen);
        TEST_ASSERT_TRUE(tick(1).sendOpen);
        TEST_ASSERT_EQUAL((uint8_t)(before + 1), st.session);
        wait = wait * 2 > 300000 ? 300000 : wait * 2;
    }
    // a STATE of an old session is ignored
    TEST_ASSERT_FALSE(pgwOnState(&st, (uint8_t)(st.session - 1), 0, in.now));
    TEST_ASSERT_FALSE(pgwMaySendUp(&st));
}

static void test_refused_waits_without_a_timer(void)
{
    pgwOnHello(&st);
    tick();
    pgwOpenTaken(&st, in.now);
    TEST_ASSERT_TRUE(pgwOnState(&st, st.session, 2, in.now));
    TEST_ASSERT_FALSE(pgwOnState(&st, st.session, 4, in.now));
    for (int i = 0; i < 100; i++)
    {
        tick(60000);
        TEST_ASSERT_FALSE(out.sendOpen);
        TEST_ASSERT_FALSE(out.sendKeep);
    }
    TEST_ASSERT_FALSE(pgwMaySendUp(&st));
    TEST_ASSERT_TRUE(pgwOnState(&st, st.session, 0, in.now));
    TEST_ASSERT_TRUE(tick().sendKeep);
    TEST_ASSERT_TRUE(pgwMaySendUp(&st));
}

static void test_keep_every_30s_and_one_per_10s_for_state(void)
{
    openRelay();
    TEST_ASSERT_FALSE(tick(1000).sendKeep);
    pgwOnState(&st, st.session, 0, in.now);
    TEST_ASSERT_FALSE(tick().sendKeep);      // 1 s after the last one for STATE
    in.now += 9000;
    pgwOnState(&st, st.session, 0, in.now);
    TEST_ASSERT_TRUE(tick().sendKeep);
    TEST_ASSERT_FALSE(tick(29999).sendKeep);
    TEST_ASSERT_TRUE(tick(1).sendKeep);
}

static void test_server_silent_reopens_3_6_12_15(void)
{
    openRelay();
    const uint32_t minute = 60000;
    const uint32_t want[] = {3, 6, 12, 15, 15};
    for (uint32_t m : want)
    {
        const uint8_t before = st.session;
        TEST_ASSERT_FALSE(tick(m * minute - 1).sendOpen);
        TEST_ASSERT_TRUE(tick(1).sendOpen);
        TEST_ASSERT_EQUAL((uint8_t)(before + 1), st.session);
        pgwOpenTaken(&st, in.now);
        TEST_ASSERT_TRUE(pgwOnState(&st, st.session, 0, in.now));
        tick();
    }
    // a server frame sets the pause back to 3 min
    in.relayRx++;
    tick();
    TEST_ASSERT_FALSE(tick(3 * minute - 1).sendOpen);
    TEST_ASSERT_TRUE(tick(1).sendOpen);
}

static void test_own_server_silent_3min(void)
{
    in.ownAddr = true;
    pgwOnHello(&st);
    TEST_ASSERT_FALSE(tick().sendOpen);
    for (int i = 0; i < 10; i++)
    {
        in.ownRx++;
        TEST_ASSERT_FALSE(tick(100000).sendOpen);
    }
    TEST_ASSERT_TRUE(pgwOwnMayKeep(&st));
    TEST_ASSERT_FALSE(tick(179999).sendOpen);
    TEST_ASSERT_TRUE(tick(1).sendOpen);
    TEST_ASSERT_TRUE(pgwOwnMayKeep(&st));
    pgwOnState(&st, st.session, 0, in.now);
    TEST_ASSERT_FALSE(pgwOwnMayKeep(&st));
}

// A short WiFi drop: OPEN goes out, the phone refuses or stays silent, the WiFi comes back. The own way never pauses,
// and the first server frame over it ends the attempt.
static void test_short_drop_does_not_silence_the_own_way(void)
{
    for (int refused = 0; refused < 2; refused++)
    {
        setUp();
        in.ownAddr = true;
        pgwOnHello(&st);
        tick();
        in.ownAddr = false;
        TEST_ASSERT_TRUE(tick(1000).sendOpen);
        pgwOpenTaken(&st, in.now);
        if (refused)
            pgwOnState(&st, st.session, 1, in.now);
        in.ownAddr = true;
        TEST_ASSERT_TRUE(pgwOwnMayKeep(&st));
        TEST_ASSERT_FALSE(tick(4000).sendClose);
        in.ownRx++;
        TEST_ASSERT_TRUE(tick(500).sendClose);
        TEST_ASSERT_EQUAL(PGW_CLOSE_OWN_NET, out.closeReason);
        TEST_ASSERT_FALSE(pgwActive(&st));
        TEST_ASSERT_FALSE(pgwOnState(&st, st.session, 0, in.now));   // a late answer opens nothing
        TEST_ASSERT_FALSE(tick(1000).sendOpen);
    }
}

// The phone gets its internet an hour after OPEN: the first check of the own network still waits 10 min.
static void test_first_check_counts_from_state_0(void)
{
    in.ownAddr = true;
    pgwOnHello(&st);
    tick();
    TEST_ASSERT_TRUE(tick(180000).sendOpen);
    pgwOpenTaken(&st, in.now);
    pgwOnState(&st, st.session, 1, in.now);
    for (int i = 0; i < 60; i++)
        TEST_ASSERT_FALSE(tick(60000).askNtp);
    pgwOnState(&st, st.session, 0, in.now);
    in.relayRx++;
    TEST_ASSERT_FALSE(tick(1000).askNtp);
    in.relayRx++;
    TEST_ASSERT_FALSE(tick(PGW_CHECK_MS - 1001).askNtp);
    in.relayRx++;
    TEST_ASSERT_TRUE(tick(1000).askNtp);
}

// STATE 0 again: the phone changed its network, the server gets the full 3 min.
static void test_new_connection_restarts_the_server_time(void)
{
    openRelay();
    TEST_ASSERT_FALSE(tick(120000).sendOpen);
    pgwOnState(&st, st.session, 0, in.now);
    TEST_ASSERT_FALSE(tick(PGW_REOPEN_MS - 1).sendOpen);
    TEST_ASSERT_TRUE(tick(1).sendOpen);
}

static void test_way_back_with_ntp_and_doubling(void)
{
    openRelay();          // no address
    in.ownAddr = true;    // WiFi joins later: the first check after the pause since OPEN
    TEST_ASSERT_FALSE(tick(1000).askNtp);
    uint32_t pause = 10UL * 60000UL;
    for (int i = 0; i < 5; i++)
    {
        in.relayRx++;
        tick();
        uint32_t left = pause - (in.now - st.askRefMs);
        in.relayRx++;
        TEST_ASSERT_FALSE(tick(left - 1).askNtp);
        TEST_ASSERT_TRUE(tick(1).askNtp);
        TEST_ASSERT_FALSE(tick(1000).sendClose);   // asked, no answer yet
        in.ntpRx++;
        TEST_ASSERT_TRUE(tick().sendClose);
        TEST_ASSERT_EQUAL(PGW_CLOSE_OWN_NET, out.closeReason);
        TEST_ASSERT_TRUE(pgwOwnMayKeep(&st));
        // the own server stays silent: open again after 3 min, the next check later
        TEST_ASSERT_FALSE(tick(179999).sendOpen);
        TEST_ASSERT_TRUE(tick(1).sendOpen);
        TEST_ASSERT_FALSE(out.flushQueue);
        pgwOpenTaken(&st, in.now);
        pgwOnState(&st, st.session, 0, in.now);
        tick();
        pause = pause * 2 > 3600000UL ? 3600000UL : pause * 2;
        TEST_ASSERT_EQUAL(pause, st.checkMs);
    }
}

static void test_way_back_server_answers_resets_the_pause(void)
{
    openRelay();
    in.ownAddr = true;
    st.checkMs = 40UL * 60000UL;
    in.relayRx++;
    tick(40UL * 60000UL);
    TEST_ASSERT_TRUE(out.askNtp);
    in.ntpRx++;
    TEST_ASSERT_TRUE(tick().sendClose);
    in.ownRx++;
    tick(30000);
    TEST_ASSERT_EQUAL(10UL * 60000UL, st.checkMs);
}

static void test_way_back_without_ntp_stays(void)
{
    openRelay();
    in.ownAddr = true;
    unsigned asked = 0;
    for (int i = 0; i < 3600; i++)
    {
        in.relayRx++;
        tick(1000);
        asked += out.askNtp;
        TEST_ASSERT_FALSE(out.sendClose);
    }
    TEST_ASSERT_EQUAL(6, asked);   // every 10 min for an hour
    TEST_ASSERT_TRUE(pgwMaySendUp(&st));
}

static void test_ntp_reply_nobody_asked_for_is_no_way_back(void)
{
    openRelay();
    in.ownAddr = true;
    tick(1000);
    in.ntpRx++;
    TEST_ASSERT_FALSE(tick(1000).sendClose);
}

static void test_switch_off_bye_and_code_change(void)
{
    openRelay();
    in.swOn = false;
    TEST_ASSERT_TRUE(tick().sendClose);
    TEST_ASSERT_EQUAL(PGW_CLOSE_OFF, out.closeReason);
    TEST_ASSERT_FALSE(tick().sendClose);
    in.swOn = true;
    TEST_ASSERT_TRUE(tick().sendOpen);
    pgwOnBye(&st);
    TEST_ASSERT_TRUE(tick().sendClose);
    TEST_ASSERT_EQUAL(PGW_CLOSE_OFF, out.closeReason);
    TEST_ASSERT_FALSE(tick().sendOpen);
    // code changed: the proof is gone
    pgwOnHello(&st);
    TEST_ASSERT_TRUE(tick().sendOpen);
    in.proven = false;
    TEST_ASSERT_TRUE(tick().sendClose);
    TEST_ASSERT_EQUAL(PGW_CLOSE_RESET, out.closeReason);
    // code set to 0
    in.proven = true;
    TEST_ASSERT_TRUE(tick().sendOpen);
    in.codeSet = false;
    TEST_ASSERT_TRUE(tick().sendClose);
    TEST_ASSERT_EQUAL(PGW_CLOSE_OFF, out.closeReason);
}

static void test_new_login_forgets_hello_and_session(void)
{
    openRelay();
    const uint8_t before = st.session;
    pgwReset(&st);
    TEST_ASSERT_TRUE(pgwOwnMayKeep(&st));
    TEST_ASSERT_FALSE(pgwOnState(&st, before, 0, in.now));
    TEST_ASSERT_FALSE(tick().sendOpen);
    pgwOnHello(&st);
    TEST_ASSERT_TRUE(tick().sendOpen);
    TEST_ASSERT_EQUAL((uint8_t)(before + 1), st.session);
    pgwOnState(&st, st.session, 0, in.now);
    TEST_ASSERT_TRUE(tick().flushQueue);   // first STATE 0 after the login
}

static void test_millis_wrap(void)
{
    in.now = 0xFFFFFFFFu - 5000;
    pgwOnHello(&st);
    TEST_ASSERT_TRUE(tick().sendOpen);
    pgwOpenTaken(&st, in.now);
    TEST_ASSERT_FALSE(tick(9999).sendOpen);
    TEST_ASSERT_TRUE(tick(1).sendOpen);
    in.now = 0xFFFFFFFFu - 100;
    pgwOnState(&st, st.session, 0, in.now);
    TEST_ASSERT_TRUE(tick().sendKeep);
    TEST_ASSERT_TRUE(tick(30000).sendKeep);
    TEST_ASSERT_FALSE(tick(100000).sendOpen);
    TEST_ASSERT_TRUE(tick(50000).sendOpen);
    // an own way dead for 49.7 days does not come alive when the age wraps
    setUp();
    in.ownAddr = true;
    tick();
    tick(180000);
    TEST_ASSERT_TRUE(st.ownDead);
    in.now += 0xFFFFFFFFu - 180000 + 1000;
    pgwOnHello(&st);
    TEST_ASSERT_TRUE(tick().sendOpen);
}

// ---------------------------------------------------------------- random input

static void test_random_bytes_over_the_input(void)
{
    static PgwJoiner j;
    memset(&j, 0, sizeof(j));
    openRelay();
    srand(1451);
    unsigned decoded = 0;
    for (int i = 0; i < 200000; i++)
    {
        const size_t len = (size_t)(rand() % 300);
        uint8_t *b = (uint8_t *)malloc(len ? len : 1);   // exact size: ASan sees a read behind it
        for (size_t k = 0; k < len; k++)
            b[k] = (uint8_t)rand();
        if (len >= 3 && (i & 1))
        {
            b[1] = 0x47;
            b[2] = (uint8_t)(rand() % 6);
            b[0] = (uint8_t)(rand() % 2 ? len : rand());
            if (len >= 6 && (i & 2))
            {
                b[3] = st.session;
                b[4] = (uint8_t)(rand() % 2);
                b[5] = (uint8_t)(((rand() % 5) << 4) | (rand() % 6));
            }
        }
        PgwIn f;
        if (pgwDecode(b, len, &f))
        {
            decoded++;
            if (f.op == PGW_OP_DOWN)
                TEST_ASSERT_TRUE(pgwJoinFeed(&j, f.number, f.part, f.data, f.dlen, in.now) <= PGW_DOWN_MAX);
            else if (f.op == PGW_OP_STATE)
                pgwOnState(&st, f.session, f.state, in.now);
            else if (f.op == PGW_OP_HELLO)
                pgwOnHello(&st);
            else if (f.op == PGW_OP_BYE)
                pgwOnBye(&st);
        }
        free(b);
        if ((i % 100) == 0)
            tick((uint32_t)(rand() % 100000));
    }
    TEST_ASSERT_TRUE(decoded > 1000);
}

// ---------------------------------------------------------------- the Bluetooth slot

static BlePhoneSend s_answer;
static uint8_t s_sent[BLE_PHONE_SLOT_MAX];
static uint16_t s_sentLen;
static BlePhoneSend sink(void *, const uint8_t *buf, uint16_t len)
{
    memcpy(s_sent, buf, len);
    s_sentLen = len;
    return s_answer;
}

static void test_slot_sends_byte_for_byte_and_retries(void)
{
    static BlePhoneSlot slot;
    blePhoneSlotInit(&slot);
    uint8_t f[PHONE_GW_MAX];
    const size_t n = pgwEncodeClose(f, 3, 0);
    TEST_ASSERT_TRUE(blePhoneSlotPutGw(&slot, f, n));
    TEST_ASSERT_FALSE(blePhoneSlotPutGw(&slot, f, n));   // one frame at a time
    s_answer = BLE_SEND_BUSY;
    TEST_ASSERT_EQUAL(BLE_DRAIN_RETRY, blePhoneSlotDrain(&slot, sink, NULL, 247));
    s_answer = BLE_SEND_SENT;
    TEST_ASSERT_EQUAL(BLE_DRAIN_SENT, blePhoneSlotDrain(&slot, sink, NULL, 247));
    TEST_ASSERT_EQUAL(n, s_sentLen);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(f, s_sent, n);
    // not a 0x47 frame of the node: dropped and counted
    const uint8_t app[] = {0x47, 0x03, 0x01};
    TEST_ASSERT_TRUE(blePhoneSlotPutGw(&slot, app, sizeof(app)));
    TEST_ASSERT_EQUAL(0, slot.len);
    TEST_ASSERT_EQUAL(1, slot.bad);
}

// ---------------------------------------------------------------- "server alive" over the relay

static void test_link_status_over_the_phone(void)
{
    char t[96];
    gwLinkSetDest("inet", "srv.example");
    TEST_ASSERT_FALSE(gwLinkServerAlive(true, false, 1000));
    gwLinkPhoneWay(true, "srv.example");
    TEST_ASSERT_FALSE(gwLinkServerAlive(true, true, 1000));
    gwLinkPhoneNoteRx(1000);
    TEST_ASSERT_TRUE(gwLinkServerAlive(true, false, 66000));
    TEST_ASSERT_FALSE(gwLinkServerAlive(false, false, 2000));
    TEST_ASSERT_TRUE(gwLinkAnnounceAlive(true, 2000));
    TEST_ASSERT_EQUAL(0, gwLinkRxCount());          // not a frame of the own way
    TEST_ASSERT_EQUAL(1, gwLinkPhoneRxCount());
    gwLinkFormat(t, sizeof(t), true, false, 4000);
    TEST_ASSERT_EQUAL_STRING("Phone srv.example, connected (last rx 3 s)", t);
    TEST_ASSERT_FALSE(gwLinkServerAlive(true, false, 66001));
    TEST_ASSERT_FALSE(gwLinkServerAlive(true, false, 1000));   // the stale stamp is gone, also after a wrap
    gwLinkPhoneNoteRx(5000);
    gwLinkPhoneWay(false, NULL);
    gwLinkPhoneWay(true, "srv.example");
    TEST_ASSERT_FALSE(gwLinkServerAlive(true, false, 5000));
    gwLinkPhoneWay(false, NULL);
    gwLinkFormat(t, sizeof(t), true, false, 5000);
    TEST_ASSERT_EQUAL_STRING("Internet, no IP address", t);
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_example_hello_state_down);
    RUN_TEST(test_example_open_close);
    RUN_TEST(test_example_up_frames);
    RUN_TEST(test_split_join_mtu_100_185_247);
    RUN_TEST(test_lost_duplicate_foreign_parts);
    RUN_TEST(test_join_timeout_and_length_limit);
    RUN_TEST(test_rate_limit);
    RUN_TEST(test_needs_everything);
    RUN_TEST(test_session_wraps_to_one);
    RUN_TEST(test_lost_open_or_state_repeats_open_with_doubling);
    RUN_TEST(test_refused_waits_without_a_timer);
    RUN_TEST(test_keep_every_30s_and_one_per_10s_for_state);
    RUN_TEST(test_server_silent_reopens_3_6_12_15);
    RUN_TEST(test_own_server_silent_3min);
    RUN_TEST(test_short_drop_does_not_silence_the_own_way);
    RUN_TEST(test_first_check_counts_from_state_0);
    RUN_TEST(test_new_connection_restarts_the_server_time);
    RUN_TEST(test_way_back_with_ntp_and_doubling);
    RUN_TEST(test_way_back_server_answers_resets_the_pause);
    RUN_TEST(test_way_back_without_ntp_stays);
    RUN_TEST(test_ntp_reply_nobody_asked_for_is_no_way_back);
    RUN_TEST(test_switch_off_bye_and_code_change);
    RUN_TEST(test_new_login_forgets_hello_and_session);
    RUN_TEST(test_millis_wrap);
    RUN_TEST(test_random_bytes_over_the_input);
    RUN_TEST(test_slot_sends_byte_for_byte_and_retries);
    RUN_TEST(test_link_status_over_the_phone);
    return UNITY_END();
}
