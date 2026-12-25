// RTC-06: truth table of mcClockSyncDecide (src/clock_sync_decide.h) all reachable inputs as a fixed table.
#include <unity.h>
#include <stdio.h>
#include "clock_sync_decide.h"

void setUp() {}
void tearDown() {}

static McClockSyncIn mk(bool rtc, bool rd, bool tsv, bool yok, bool gps)
{
    McClockSyncIn i;
    i.rtcPresent = rtc; i.rtcReadOk = rd; i.timeSrcValid = tsv; i.myClockYearOk = yok; i.gpsFix = gps;
    return i;
}

void test_rtc_gps_fix_syncs_node_date()
{
    McClockSyncIn i = mk(true, false, true, true, true);
    McClockSyncOut o = mcClockSyncDecide(i);
    TEST_ASSERT_TRUE(o.clockValid);
    TEST_ASSERT_TRUE(o.syncNodeDate);
    TEST_ASSERT_TRUE(o.writeRtc);
}

void test_rtc_ntp_without_rtc_read_syncs()
{
    McClockSyncOut o = mcClockSyncDecide(mk(true, false, true, true, false));
    TEST_ASSERT_TRUE(o.syncNodeDate);
    TEST_ASSERT_FALSE(o.writeRtc);
}

void test_rtc_gps_year_invalid_does_not_sync()
{
    McClockSyncOut o = mcClockSyncDecide(mk(true, false, true, false, true));
    TEST_ASSERT_FALSE(o.clockValid);
    TEST_ASSERT_FALSE(o.syncNodeDate);
    TEST_ASSERT_FALSE(o.writeRtc);
}

void test_no_rtc_always_valid()
{
    for (int m = 0; m < 16; m++)
    {
        McClockSyncIn i = mk(false, m & 1, m & 2, m & 4, m & 8);
        McClockSyncOut o = mcClockSyncDecide(i);
        TEST_ASSERT_TRUE(o.clockValid);
        TEST_ASSERT_TRUE(o.syncNodeDate);
        TEST_ASSERT_FALSE(o.writeRtc);
    }
}

void test_rtc_without_gps_unchanged()
{
    // RTC read ok: valid; RTC read failed and no time source: invalid (as before)
    TEST_ASSERT_TRUE(mcClockSyncDecide(mk(true, true, false, true, false)).clockValid);
    TEST_ASSERT_FALSE(mcClockSyncDecide(mk(true, false, false, false, false)).clockValid);
    TEST_ASSERT_FALSE(mcClockSyncDecide(mk(true, false, false, true, false)).clockValid);
}

// The 24 reachable inputs (the RTC is only read without a GPS fix, so rtcReadOk && gpsFix does not occur).
// syncNodeDate equals clockValid.
void test_reachable_inputs_table()
{
    static const struct { bool rtc, rd, tsv, yok, gps, valid, writeRtc; } T[] = {
        // rtc read tsv year gps   valid writeRtc
        {0, 0, 0, 0, 0, 1, 0},
        {1, 0, 0, 0, 0, 0, 0},
        {0, 1, 0, 0, 0, 1, 0},
        {1, 1, 0, 0, 0, 1, 0},
        {0, 0, 1, 0, 0, 1, 0},
        {1, 0, 1, 0, 0, 0, 0},
        {0, 1, 1, 0, 0, 1, 0},
        {1, 1, 1, 0, 0, 1, 0},
        {0, 0, 0, 1, 0, 1, 0},
        {1, 0, 0, 1, 0, 0, 0},
        {0, 1, 0, 1, 0, 1, 0},
        {1, 1, 0, 1, 0, 1, 0},
        {0, 0, 1, 1, 0, 1, 0},
        {1, 0, 1, 1, 0, 1, 0},
        {0, 1, 1, 1, 0, 1, 0},
        {1, 1, 1, 1, 0, 1, 0},
        {0, 0, 0, 0, 1, 1, 0},
        {1, 0, 0, 0, 1, 0, 0},
        {0, 0, 1, 0, 1, 1, 0},
        {1, 0, 1, 0, 1, 0, 0},
        {0, 0, 0, 1, 1, 1, 0},
        {1, 0, 0, 1, 1, 0, 1},
        {0, 0, 1, 1, 1, 1, 0},
        {1, 0, 1, 1, 1, 1, 1},
    };
    TEST_ASSERT_EQUAL(24, sizeof(T) / sizeof(T[0]));
    for (const auto &t : T)
    {
        char msg[48];
        snprintf(msg, sizeof(msg), "rtc=%d read=%d tsv=%d year=%d gps=%d", t.rtc, t.rd, t.tsv, t.yok, t.gps);
        const McClockSyncOut o = mcClockSyncDecide(mk(t.rtc, t.rd, t.tsv, t.yok, t.gps));
        TEST_ASSERT_EQUAL_MESSAGE(t.valid, o.clockValid, msg);
        TEST_ASSERT_EQUAL_MESSAGE(t.valid, o.syncNodeDate, msg);
        TEST_ASSERT_EQUAL_MESSAGE(t.writeRtc, o.writeRtc, msg);
    }
}

int main()
{
    UNITY_BEGIN();
    RUN_TEST(test_rtc_gps_fix_syncs_node_date);
    RUN_TEST(test_rtc_ntp_without_rtc_read_syncs);
    RUN_TEST(test_rtc_gps_year_invalid_does_not_sync);
    RUN_TEST(test_no_rtc_always_valid);
    RUN_TEST(test_rtc_without_gps_unchanged);
    RUN_TEST(test_reachable_inputs_table);
    return UNITY_END();
}
