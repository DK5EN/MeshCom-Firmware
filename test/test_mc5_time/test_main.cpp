// MC5-TIME-01: src/mc5_time.cpp, the schedule and the body of the MeshCom 5 time frame (type 18). Pure functions, so every limit is hit
// directly: first frame within 30 s, the spread of the next one, the wrap of millis(), rounding of the send time, the year limits,
// refused sources, damaged bodies.
#include <unity.h>

#include <stdint.h>
#include <string.h>

#include "mc5_time.h"

void setUp() {}
void tearDown() {}

namespace
{
const uint64_t kT2027 = 1800000000ull;   // 2027-01-15 08:00:00 UTC
const uint64_t kT2024 = 1704067200ull;   // 2024-01-01 00:00:00
const uint64_t kT2100 = 4102444800ull;   // 2100-01-01 00:00:00

void put32(uint8_t *b, uint32_t v)   // the time travels big endian
{
    b[0] = (uint8_t)(v >> 24);
    b[1] = (uint8_t)(v >> 16);
    b[2] = (uint8_t)(v >> 8);
    b[3] = (uint8_t)v;
}

Mc5Time decodeBody(const uint8_t *b, int n)
{
    Mc5Time t;
    TEST_ASSERT_EQUAL_INT(0, mc5T18Decode(b, (size_t)n, t));
    return t;
}
}   // namespace

void test_switch_on_first_frame_within_30_s()
{
    const uint32_t rnds[] = {0u, 1u, 29999u, 30000u, 30001u, 123456789u, 0xFFFFFFFFu};
    for (size_t i = 0; i < sizeof rnds / sizeof rnds[0]; i++)
    {
        Mc5TimeSched t;
        memset(&t, 0xAA, sizeof t);
        mc5TimeSwitch(t, true, 5000, rnds[i]);
        TEST_ASSERT_TRUE(t.on);
        TEST_ASSERT_TRUE(t.wait < MC5_TIME_FIRST_MS);
        TEST_ASSERT_FALSE(mc5TimeDue(t, 5000 + t.wait - (t.wait ? 1 : 0)) && t.wait != 0);
        TEST_ASSERT_TRUE(mc5TimeDue(t, 5000 + t.wait));
        TEST_ASSERT_TRUE(mc5TimeDue(t, 5000 + MC5_TIME_FIRST_MS));
    }
}

void test_switch_off_is_never_due()
{
    Mc5TimeSched t;
    mc5TimeSwitch(t, true, 100, 0);
    TEST_ASSERT_TRUE(mc5TimeDue(t, 100));
    mc5TimeSwitch(t, false, 200, 0);
    TEST_ASSERT_FALSE(t.on);
    TEST_ASSERT_FALSE(mc5TimeDue(t, 200));
    TEST_ASSERT_FALSE(mc5TimeDue(t, 200 + MC5_TIME_EVERY_MS * 3));
    Mc5TimeSched z;
    memset(&z, 0, sizeof z);   // a state that was never switched
    TEST_ASSERT_FALSE(mc5TimeDue(z, 12345678u));
}

void test_next_is_30_to_35_minutes()
{
    const uint32_t rnds[] = {0u, 1u, MC5_TIME_SPREAD_MS - 1, MC5_TIME_SPREAD_MS, MC5_TIME_SPREAD_MS + 1, 0xFFFFFFFFu, 987654321u};
    uint32_t lo = 0xFFFFFFFFu, hi = 0;
    for (size_t i = 0; i < sizeof rnds / sizeof rnds[0]; i++)
    {
        Mc5TimeSched t;
        mc5TimeSwitch(t, true, 0, 0);
        mc5TimeNext(t, 1000, rnds[i]);
        TEST_ASSERT_TRUE(t.on);
        TEST_ASSERT_EQUAL_UINT32(1000, t.from);
        TEST_ASSERT_TRUE(t.wait >= MC5_TIME_EVERY_MS && t.wait <= MC5_TIME_EVERY_MS + MC5_TIME_SPREAD_MS);
        lo = t.wait < lo ? t.wait : lo;
        hi = t.wait > hi ? t.wait : hi;
        TEST_ASSERT_FALSE(mc5TimeDue(t, 1000 + t.wait - 1));
        TEST_ASSERT_TRUE(mc5TimeDue(t, 1000 + t.wait));
    }
    TEST_ASSERT_EQUAL_UINT32(MC5_TIME_EVERY_MS, lo);   // rnd 0 gives the lower limit
    TEST_ASSERT_TRUE(hi > MC5_TIME_EVERY_MS + MC5_TIME_SPREAD_MS - 2);
    // a heard frame of another node while switched off keeps it off
    Mc5TimeSched o;
    mc5TimeSwitch(o, false, 0, 0);
    mc5TimeNext(o, 50, 7);
    TEST_ASSERT_FALSE(mc5TimeDue(o, 50 + 2 * MC5_TIME_EVERY_MS));
}

void test_due_wraps_with_millis()
{
    Mc5TimeSched t;
    mc5TimeSwitch(t, true, 0xFFFFFF00u, 0);   // 256 ms before the wrap
    mc5TimeNext(t, 0xFFFFFF00u, 0);
    const uint32_t at = 0xFFFFFF00u + t.wait;   // wraps past zero
    TEST_ASSERT_TRUE(at < 0xFFFFFF00u);
    TEST_ASSERT_FALSE(mc5TimeDue(t, 0xFFFFFF00u));
    TEST_ASSERT_FALSE(mc5TimeDue(t, 0xFFFFFFFFu));
    TEST_ASSERT_FALSE(mc5TimeDue(t, 0u));
    TEST_ASSERT_FALSE(mc5TimeDue(t, at - 1));
    TEST_ASSERT_TRUE(mc5TimeDue(t, at));
    TEST_ASSERT_TRUE(mc5TimeDue(t, at + 1000));
}

void test_body_rounds_the_end_of_the_send()
{
    uint8_t b[16];
    const uint64_t ms = kT2027 * 1000;
    int n = mc5TimeBody(ms, 499, MC5_TIME_NTP, b, sizeof b);   // .499 rounds down
    TEST_ASSERT_EQUAL_INT(6, n);
    TEST_ASSERT_EQUAL_UINT32((uint32_t)kT2027, decodeBody(b, n).utc);
    n = mc5TimeBody(ms, 500, MC5_TIME_NTP, b, sizeof b);   // .500 rounds up
    TEST_ASSERT_EQUAL_UINT32((uint32_t)kT2027 + 1, decodeBody(b, n).utc);
    n = mc5TimeBody(ms + 499, 0, MC5_TIME_GPS, b, sizeof b);
    TEST_ASSERT_EQUAL_UINT32((uint32_t)kT2027, decodeBody(b, n).utc);
    n = mc5TimeBody(ms + 500, 0, MC5_TIME_GPS, b, sizeof b);
    TEST_ASSERT_EQUAL_UINT32((uint32_t)kT2027 + 1, decodeBody(b, n).utc);
    n = mc5TimeBody(ms + 999, 1, MC5_TIME_GPS, b, sizeof b);   // airtime carries it over a second: .999 + .001 = 1.000
    TEST_ASSERT_EQUAL_UINT32((uint32_t)kT2027 + 1, decodeBody(b, n).utc);
    n = mc5TimeBody(ms + 123, 1500, MC5_TIME_NTP, b, sizeof b);   // a long send: 1.623 rounds to 2
    TEST_ASSERT_EQUAL_UINT32((uint32_t)kT2027 + 2, decodeBody(b, n).utc);
    const Mc5Time t = decodeBody(b, n);
    TEST_ASSERT_EQUAL_UINT8(MC5_TIME_NTP, t.source);
    TEST_ASSERT_EQUAL_UINT8(1, t.errSec);
    n = mc5TimeBody(ms, 0, MC5_TIME_GPS, b, sizeof b);
    TEST_ASSERT_EQUAL_UINT8(MC5_TIME_GPS, decodeBody(b, n).source);
}

void test_body_refuses_source_and_buffer()
{
    uint8_t b[16];
    const uint64_t ms = kT2027 * 1000;
    const uint8_t bad[] = {MC5_TIME_UNKNOWN, MC5_TIME_RTC, 4, 5, 127, 255};
    for (size_t i = 0; i < sizeof bad; i++)
        TEST_ASSERT_EQUAL_INT(MC5_E_RANGE, mc5TimeBody(ms, 100, bad[i], b, sizeof b));
    TEST_ASSERT_EQUAL_INT(MC5_E_LENGTH, mc5TimeBody(ms, 100, MC5_TIME_NTP, b, 5));
    TEST_ASSERT_EQUAL_INT(MC5_E_LENGTH, mc5TimeBody(ms, 100, MC5_TIME_NTP, b, 0));
    TEST_ASSERT_EQUAL_INT(6, mc5TimeBody(ms, 100, MC5_TIME_NTP, b, 6));
}

void test_body_year_limits()
{
    uint8_t b[16];
    // 2023-12-31 23:59:59 is out, 2024-01-01 00:00:00 is in; also the rounding is what counts
    TEST_ASSERT_EQUAL_INT(MC5_E_RANGE, mc5TimeBody((kT2024 - 1) * 1000, 0, MC5_TIME_NTP, b, sizeof b));
    TEST_ASSERT_EQUAL_INT(MC5_E_RANGE, mc5TimeBody((kT2024 - 1) * 1000 + 499, 0, MC5_TIME_NTP, b, sizeof b));
    TEST_ASSERT_EQUAL_INT(6, mc5TimeBody((kT2024 - 1) * 1000 + 500, 0, MC5_TIME_NTP, b, sizeof b));   // rounds into 2024
    TEST_ASSERT_EQUAL_INT(6, mc5TimeBody(kT2024 * 1000, 0, MC5_TIME_NTP, b, sizeof b));
    TEST_ASSERT_EQUAL_INT(6, mc5TimeBody((kT2100 - 1) * 1000, 0, MC5_TIME_GPS, b, sizeof b));
    TEST_ASSERT_EQUAL_INT(6, mc5TimeBody((kT2100 - 1) * 1000 + 499, 0, MC5_TIME_GPS, b, sizeof b));
    TEST_ASSERT_EQUAL_INT(MC5_E_RANGE, mc5TimeBody((kT2100 - 1) * 1000 + 500, 0, MC5_TIME_GPS, b, sizeof b));   // 2100
    TEST_ASSERT_EQUAL_INT(MC5_E_RANGE, mc5TimeBody(kT2100 * 1000, 0, MC5_TIME_GPS, b, sizeof b));
    TEST_ASSERT_EQUAL_INT(MC5_E_RANGE, mc5TimeBody(0, 0, MC5_TIME_NTP, b, sizeof b));
    TEST_ASSERT_EQUAL_INT(MC5_E_RANGE, mc5TimeBody(0xFFFFFFFFFFFFull, 0, MC5_TIME_NTP, b, sizeof b));   // beyond 32 bit seconds
    TEST_ASSERT_EQUAL_INT(MC5_E_RANGE, mc5TimeBody(0xFFFFFFFFFFFFFFFFull, 0xFFFFFFFFu, MC5_TIME_NTP, b, sizeof b));   // no overflow into range
}

void test_read_gives_the_civil_date()
{
    uint8_t b[16];
    Mc5TimeFields v;
    int n = mc5TimeBody(kT2027 * 1000, 0, MC5_TIME_NTP, b, sizeof b);
    TEST_ASSERT_TRUE(mc5TimeRead(b, (size_t)n, v));
    TEST_ASSERT_EQUAL_UINT16(2027, v.year);
    TEST_ASSERT_EQUAL_UINT16(1, v.month);
    TEST_ASSERT_EQUAL_UINT16(15, v.day);
    TEST_ASSERT_EQUAL_UINT16(8, v.hour);
    TEST_ASSERT_EQUAL_UINT16(0, v.minute);
    TEST_ASSERT_EQUAL_UINT16(0, v.second);
    n = mc5TimeBody(1709164799ull * 1000, 0, MC5_TIME_GPS, b, sizeof b);   // 2024-02-28 23:59:59, leap year
    TEST_ASSERT_TRUE(mc5TimeRead(b, (size_t)n, v));
    TEST_ASSERT_EQUAL_UINT16(2024, v.year);
    TEST_ASSERT_EQUAL_UINT16(2, v.month);
    TEST_ASSERT_EQUAL_UINT16(28, v.day);
    TEST_ASSERT_EQUAL_UINT16(23, v.hour);
    TEST_ASSERT_EQUAL_UINT16(59, v.minute);
    TEST_ASSERT_EQUAL_UINT16(59, v.second);
    n = mc5TimeBody(1709164800ull * 1000, 0, MC5_TIME_GPS, b, sizeof b);   // the 29th
    TEST_ASSERT_TRUE(mc5TimeRead(b, (size_t)n, v));
    TEST_ASSERT_EQUAL_UINT16(2, v.month);
    TEST_ASSERT_EQUAL_UINT16(29, v.day);
    TEST_ASSERT_EQUAL_UINT16(0, v.hour);
    n = mc5TimeBody((kT2100 - 1) * 1000, 0, MC5_TIME_GPS, b, sizeof b);
    TEST_ASSERT_TRUE(mc5TimeRead(b, (size_t)n, v));
    TEST_ASSERT_EQUAL_UINT16(2099, v.year);
    TEST_ASSERT_EQUAL_UINT16(12, v.month);
    TEST_ASSERT_EQUAL_UINT16(31, v.day);
    TEST_ASSERT_EQUAL_UINT16(23, v.hour);
    TEST_ASSERT_EQUAL_UINT16(59, v.second);
}

void test_read_refuses_damaged_and_unusable_bodies()
{
    Mc5TimeFields v;
    const uint8_t good[6] = {0x69, 0x6B, 0x2F, 0x00, MC5_TIME_NTP, 1};   // 2026-01-17, big endian
    TEST_ASSERT_TRUE(mc5TimeRead(good, 6, v));
    TEST_ASSERT_FALSE(mc5TimeRead(good, 5, v));
    TEST_ASSERT_FALSE(mc5TimeRead(good, 7, v));
    TEST_ASSERT_FALSE(mc5TimeRead(good, 0, v));
    TEST_ASSERT_FALSE(mc5TimeRead(nullptr, 6, v));
    for (unsigned src = 0; src < 256; src++)   // only NTP and GPS
    {
        uint8_t b[6];
        memcpy(b, good, 6);
        b[4] = (uint8_t)src;
        TEST_ASSERT_EQUAL(src == MC5_TIME_NTP || src == MC5_TIME_GPS, mc5TimeRead(b, 6, v));
    }
    for (unsigned err = 0; err < 256; err++)   // 0 to 2 s; 255 = not known
    {
        uint8_t b[6];
        memcpy(b, good, 6);
        b[5] = (uint8_t)err;
        TEST_ASSERT_EQUAL(err <= 2, mc5TimeRead(b, 6, v));
    }
    uint8_t b[6];
    memcpy(b, good, 6);
    b[0] = b[1] = b[2] = b[3] = 0;   // 1970
    TEST_ASSERT_FALSE(mc5TimeRead(b, 6, v));
    b[0] = b[1] = b[2] = b[3] = 0xFF;   // 2106
    TEST_ASSERT_FALSE(mc5TimeRead(b, 6, v));
    const uint32_t out[] = {(uint32_t)kT2024 - 1, (uint32_t)kT2100};
    for (size_t i = 0; i < 2; i++)
    {
        put32(b, out[i]);
        TEST_ASSERT_FALSE(mc5TimeRead(b, 6, v));
    }
    const uint32_t in[] = {(uint32_t)kT2024, (uint32_t)kT2100 - 1};
    for (size_t i = 0; i < 2; i++)
    {
        put32(b, in[i]);
        TEST_ASSERT_TRUE(mc5TimeRead(b, 6, v));
    }
}

void test_every_second_of_a_few_days_round_trips()
{
    // body -> read gives the date of the second the body holds, around the leap day and the year change
    const uint64_t starts[] = {1709164800ull - 86400, 1735689600ull - 86400, 1893456000ull - 3600};
    for (size_t k = 0; k < 3; k++)
        for (uint64_t s = starts[k]; s < starts[k] + 3 * 86400; s += 997)
        {
            uint8_t b[8];
            Mc5TimeFields v;
            const int n = mc5TimeBody(s * 1000, 0, MC5_TIME_NTP, b, sizeof b);
            TEST_ASSERT_TRUE(mc5TimeRead(b, (size_t)n, v));
            const uint32_t sod = (uint32_t)(s % 86400);
            TEST_ASSERT_EQUAL_UINT32(sod, v.hour * 3600u + v.minute * 60u + v.second);
        }
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_switch_on_first_frame_within_30_s);
    RUN_TEST(test_switch_off_is_never_due);
    RUN_TEST(test_next_is_30_to_35_minutes);
    RUN_TEST(test_due_wraps_with_millis);
    RUN_TEST(test_body_rounds_the_end_of_the_send);
    RUN_TEST(test_body_refuses_source_and_buffer);
    RUN_TEST(test_body_year_limits);
    RUN_TEST(test_read_gives_the_civil_date);
    RUN_TEST(test_read_refuses_damaged_and_unusable_bodies);
    RUN_TEST(test_every_second_of_a_few_days_round_trips);
    return UNITY_END();
}
