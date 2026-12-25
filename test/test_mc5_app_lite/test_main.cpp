// src/mc5_app.cpp as the classic ESP32 boards build it (MC5_APP_PHONE 0, src/mc5_build.h): no own transfers and no phone frames,
// but every frame of other nodes is relayed as on the other boards, and the time frame works.
#include <unity.h>

#include <stdint.h>
#include <string.h>

#include <vector>

#include "mc5_app.h"
#include "mc5_body.h"

#if MC5_APP_PHONE
#error "this suite is for MC5_APP_PHONE 0"
#endif

typedef std::vector<uint8_t> Bytes;

static bool g_listen, g_relay, g_live;
static uint32_t g_id, g_now, g_phone, g_times;

static bool ioListen5() { return g_listen; }
static void ioOwn(Mc5Station &me) { mc5CallParse("DK5AA-1", me.call, me.ssid); }
static uint32_t ioNewId() { return g_id++; }
static bool ioBlocked(const char *call) { return !strcmp(call, "DK5BB-1"); }
static uint32_t ioAir(size_t len) { return (uint32_t)len * 4u; }
static bool ioPhoneOut(const uint8_t *, size_t) { g_phone++; return true; }
static size_t ioPhoneMax() { return 0; }
static int ioSendText(uint8_t, const char *, const char *, size_t, uint32_t &, uint8_t &) { return 1; }
static bool ioRelayOn() { return g_relay; }
static bool ioLiveTime(uint64_t &utcMs, uint8_t &source) { utcMs = 1800000000000ull + g_now; source = MC5_TIME_NTP; return g_live; }
static void ioTimeIn(const Mc5TimeFields &, const char *) { g_times++; }

static void advance(uint32_t ms)
{
    for(uint32_t t = 0; t < ms; t += 50)
        mc5AppStep(g_now += 50);
}

void setUp()
{
    g_listen = g_relay = true;
    g_live = false;
    g_id = 1;
    g_now = 1000;
    g_phone = g_times = 0;
    const Mc5AppIo io = {ioListen5, ioOwn, ioNewId, ioBlocked, ioAir, ioPhoneOut, ioPhoneMax, ioSendText, ioRelayOn, ioLiveTime, ioTimeIn};
    mc5AppInit(io);
    advance(50);
}
void tearDown() { TEST_ASSERT_EQUAL_UINT32(0, g_phone); }

static void hear(uint8_t type, const char *from, uint32_t id, const Bytes &body, uint8_t hop = 3, bool targeted = false, std::vector<uint16_t> relays = {})
{
    Mc5Frame f;
    memset(&f, 0, sizeof f);
    f.type = type;
    TEST_ASSERT_TRUE(mc5CallParse(from, f.call, f.ssid));
    f.id = id;
    f.hop = hop;
    f.targeted = targeted;
    f.relayCount = (uint8_t)relays.size();
    for(size_t i = 0; i < relays.size(); i++)
        f.relay[i] = relays[i];
    f.text = body.data();
    f.textLen = (uint8_t)body.size();
    uint8_t b[MC5_FRAME_MAX];
    const int n = mc5Encode(f, b, sizeof b);
    TEST_ASSERT_TRUE(n > 0);
    mc5AppRadioIn(b, (size_t)n);
    advance(50);
}

static uint8_t g_buf[MC5_FRAME_MAX];
static Mc5Frame taken(bool sent = true)
{
    Mc5Frame f;
    const size_t n = mc5AppTxTake(g_buf, sizeof g_buf);
    TEST_ASSERT_TRUE(n > 0);
    TEST_ASSERT_EQUAL_INT(0, mc5Decode(g_buf, n, f));
    mc5AppTxEnded(sent, g_now);
    return f;
}

// a piece of a transfer between two other stations
static Bytes blockBody()
{
    Mc5Block b;
    memset(&b, 0, sizeof b);
    uint8_t out[MC5_TEXT_MAX];
    static const uint8_t data[32] = {1, 2, 3};
    TEST_ASSERT_TRUE(mc5CallParse("DK5ZZ-9", b.to.call, b.to.ssid));
    b.xid = 7;
    b.data = data;
    b.len = sizeof data;
    const int n = mc5T20Encode(b, out, sizeof out);
    TEST_ASSERT_TRUE(n > 0);
    return Bytes(out, out + n);
}

// Every type from 16 to 31 that goes through here, also the pieces of transfers, whatever their body says.
void test_every_type_is_relayed_once()
{
    for(uint8_t type = 16; type <= 31; type++)
    {
        if(type == MC5_RM || type == MC5_T_TIME)
            continue;
        // these types start with the destination station; the others are for everybody or opaque
        const bool toStation = type == MC5_T_PATH_ACK || type == MC5_T_TEXT_PATH || (type >= MC5_T_OFFER && type <= MC5_T_STATUS);
        const Bytes body = toStation ? blockBody() : Bytes(5, 9);
        hear(type, "DK5XX-1", 0x100u + type, body);
        TEST_ASSERT_TRUE_MESSAGE(mc5AppTxPending(), "relayed");
        const Mc5Frame f = taken();
        TEST_ASSERT_EQUAL_UINT8(type, f.type);
        TEST_ASSERT_EQUAL_UINT8(2, f.hop);
        TEST_ASSERT_EQUAL_STRING("DK5XX", f.call);
        TEST_ASSERT_EQUAL_UINT8(body.size(), f.textLen);
        TEST_ASSERT_EQUAL_MEMORY(body.data(), f.text, body.size());
        hear(type, "DK5XX-1", 0x100u + type, body);   // heard again: known
        TEST_ASSERT_FALSE(mc5AppTxPending());
    }
    TEST_ASSERT_EQUAL_UINT32(14, mc5AppStats().relayed);
}

void test_targeted_frame_is_passed_on_only_in_turn()
{
    const uint16_t me = mc5CallHash("DK5AA", 1, 0);
    hear(MC5_T_BLOCK, "DK5XX-1", 1, blockBody(), 2, true, {0x2222, me});
    TEST_ASSERT_FALSE(mc5AppTxPending());
    hear(MC5_T_BLOCK, "DK5XX-1", 2, blockBody(), 1, true, {0x2222, me});
    TEST_ASSERT_TRUE(mc5AppTxPending());
    TEST_ASSERT_TRUE(mc5AppTxTargeted());
    const Mc5Frame f = taken();
    TEST_ASSERT_TRUE(f.targeted);
    TEST_ASSERT_EQUAL_UINT8(0, f.hop);
    TEST_ASSERT_EQUAL_UINT8(2, f.relayCount);
}

void test_blocked_station_and_mesh_off_are_not_relayed()
{
    hear(25, "DK5BB-1", 1, Bytes(3, 1));
    TEST_ASSERT_FALSE(mc5AppTxPending());
    g_relay = false;
    hear(25, "DK5XX-1", 2, Bytes(3, 1));
    TEST_ASSERT_FALSE(mc5AppTxPending());
}

void test_three_failed_sends_or_30_seconds_drop_a_frame()
{
    hear(25, "DK5XX-1", 1, Bytes(3, 1));
    taken(false);
    taken(false);
    TEST_ASSERT_TRUE(mc5AppTxPending());
    taken(false);
    TEST_ASSERT_FALSE(mc5AppTxPending());
    hear(25, "DK5XX-1", 2, Bytes(3, 1));
    advance(29000);
    TEST_ASSERT_TRUE(mc5AppTxPending());
    advance(2000);
    TEST_ASSERT_FALSE(mc5AppTxPending());
    TEST_ASSERT_EQUAL_UINT32(2, mc5AppStats().relayDropped);
}

void test_listening_for_4_empties_the_queues()
{
    hear(25, "DK5XX-1", 1, Bytes(3, 1));
    TEST_ASSERT_TRUE(mc5AppTxPending());
    g_listen = false;
    mc5AppListenChanged();
    TEST_ASSERT_FALSE(mc5AppTxPending());
    hear(25, "DK5XX-1", 2, Bytes(3, 1));
    TEST_ASSERT_FALSE(mc5AppTxPending());
    g_listen = true;
    mc5AppListenChanged();
    hear(25, "DK5XX-1", 3, Bytes(3, 1));
    TEST_ASSERT_TRUE(mc5AppTxPending());
}

void test_time_is_sent_and_received()
{
    mc5AppTimeSwitch(true, g_now, 0);
    advance(5000);
    TEST_ASSERT_FALSE(mc5AppTxPending());   // no live source
    g_live = true;
    for(int i = 0; i < 70 && !mc5AppTxPending(); i++)
        advance(1000);
    TEST_ASSERT_TRUE(mc5AppTxPending());
    const Mc5Frame f = taken();
    TEST_ASSERT_EQUAL_UINT8(MC5_T_TIME, f.type);
    Mc5Time t;
    TEST_ASSERT_EQUAL_INT(0, mc5T18Decode(f.text, f.textLen, t));
    TEST_ASSERT_UINT32_WITHIN(2, 1800000000u + g_now / 1000u, t.utc);
    hear(MC5_T_TIME, "DK5XX-1", 900, Bytes(f.text, f.text + f.textLen), 0);
    TEST_ASSERT_EQUAL_UINT32(1, g_times);
    TEST_ASSERT_FALSE(mc5AppTxPending());   // never relayed
}

int main()
{
    UNITY_BEGIN();
    RUN_TEST(test_every_type_is_relayed_once);
    RUN_TEST(test_targeted_frame_is_passed_on_only_in_turn);
    RUN_TEST(test_blocked_station_and_mesh_off_are_not_relayed);
    RUN_TEST(test_three_failed_sends_or_30_seconds_drop_a_frame);
    RUN_TEST(test_listening_for_4_empties_the_queues);
    RUN_TEST(test_time_is_sent_and_received);
    return UNITY_END();
}
