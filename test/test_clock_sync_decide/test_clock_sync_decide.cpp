// RTC-06: truth table of mcClockSyncDecide (src/clock_sync_decide.h) against the pre-fix nRF52 logic.
#include <unity.h>
#include "clock_sync_decide.h"
#include "clock_valid.h"

void setUp() {}
void tearDown() {}

// Pre-fix nrf52_main.cpp: bMyClock = true; RTC: false; set true only when no GPS fix and the RTC read was ok.
static bool oldClockValid(const McClockSyncIn &in)
{
    if (!in.rtcPresent)
        return true;
    return !in.gpsFix && in.rtcReadOk;
}

static McClockSyncIn mk(bool rtc, bool rd, bool tsv, bool yok, bool gps)
{
    McClockSyncIn i;
    i.rtcPresent = rtc; i.rtcReadOk = rd; i.timeSrcValid = tsv; i.myClockYearOk = yok; i.gpsFix = gps;
    return i;
}

void test_rtc_gps_fix_syncs_node_date()
{
    McClockSyncIn i = mk(true, false, true, true, true);
    TEST_ASSERT_TRUE(oldClockValid(i) == false);   // the bug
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

void test_only_rtc_gps_case_differs_from_old()
{
    for (int m = 0; m < 32; m++)
    {
        McClockSyncIn i = mk(m & 1, m & 2, m & 4, m & 8, m & 16);
        if (i.rtcReadOk && i.gpsFix)
            continue;   // not reachable: the RTC is only read without a GPS fix
        bool nv = mcClockSyncDecide(i).clockValid;
        bool ov = oldClockValid(i);
        if (nv != ov)
        {
            // only change: RTC board, new valid, old invalid, with GPS/NTP time and a valid year
            TEST_ASSERT_TRUE(i.rtcPresent && nv && !ov && i.timeSrcValid && i.myClockYearOk);
        }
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
    RUN_TEST(test_only_rtc_gps_case_differs_from_old);
    return UNITY_END();
}
