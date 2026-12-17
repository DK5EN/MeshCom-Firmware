#include <unity.h>
#define MC_FW_BUILD_DATE_OVERRIDE "Mar  3 2026"
#include "fw_expiry.h"

void setUp(void) {}
void tearDown(void) {}

static void test_day_index_epoch(void)
{
    TEST_ASSERT_EQUAL_UINT32(0, fwDayIndex(2000, 1, 1));
    TEST_ASSERT_EQUAL_UINT32(1, fwDayIndex(2000, 1, 2));
    TEST_ASSERT_EQUAL_UINT32(366, fwDayIndex(2001, 1, 1)); // 2000 is a leap year
    TEST_ASSERT_EQUAL_UINT32(9496, fwDayIndex(2025, 12, 31));
}

static void test_day_index_known(void)
{
    // 2026-01-01 = 26*365 + 7 leap days (2000,04,08,12,16,20,24) = 9497
    TEST_ASSERT_EQUAL_UINT32(9497, fwDayIndex(2026, 1, 1));
    TEST_ASSERT_EQUAL_UINT32(9497 + 365, fwDayIndex(2027, 1, 1));
    TEST_ASSERT_EQUAL_UINT32(0, fwDayIndex(1999, 12, 31));
    TEST_ASSERT_EQUAL_UINT32(0, fwDayIndex(2026, 13, 1));
}

static void test_build_day_parse(void)
{
    TEST_ASSERT_EQUAL_UINT32(fwDayIndex(2026, 12, 7), fwBuildDayIndex("Dec  7 2026"));
    TEST_ASSERT_EQUAL_UINT32(fwDayIndex(2026, 12, 17), fwBuildDayIndex("Dec 17 2026"));
    TEST_ASSERT_EQUAL_UINT32(fwDayIndex(2026, 1, 1), fwBuildDayIndex("Jan  1 2026"));
    TEST_ASSERT_EQUAL_UINT32(0, fwBuildDayIndex(nullptr));
    TEST_ASSERT_EQUAL_UINT32(0, fwBuildDayIndex("garbage"));
    TEST_ASSERT_EQUAL_UINT32(0, fwBuildDayIndex("Xyz 10 2026"));
    TEST_ASSERT_EQUAL_UINT32(0, fwBuildDayIndex("Dec"));
}

static void test_expiry_boundary(void)
{
    uint32_t b = fwDayIndex(2026, 12, 7);
    TEST_ASSERT_FALSE(fwExpired(b, b));
    TEST_ASSERT_FALSE(fwExpired(b, b + 364));
    TEST_ASSERT_TRUE(fwExpired(b, b + 365));
    TEST_ASSERT_TRUE(fwExpired(b, b + 366));
    TEST_ASSERT_FALSE(fwExpired(0, 100000));
}

static void test_trusted_sources(void)
{
    TEST_ASSERT_TRUE(fwTimeSourceTrusted("GPS"));
    TEST_ASSERT_TRUE(fwTimeSourceTrusted("NTP"));
    TEST_ASSERT_TRUE(fwTimeSourceTrusted("RTC"));
    TEST_ASSERT_FALSE(fwTimeSourceTrusted("CET"));
    TEST_ASSERT_FALSE(fwTimeSourceTrusted("CMD"));
    TEST_ASSERT_FALSE(fwTimeSourceTrusted("PHONE"));
    TEST_ASSERT_FALSE(fwTimeSourceTrusted("SER"));
    TEST_ASSERT_FALSE(fwTimeSourceTrusted("INIT"));
    TEST_ASSERT_FALSE(fwTimeSourceTrusted(""));
    TEST_ASSERT_FALSE(fwTimeSourceTrusted(nullptr));
}

static void test_trusted_day(void)
{
    const uint32_t b = fwDayIndex(2026, 12, 7);
    // advances
    TEST_ASSERT_EQUAL_UINT32(b + 10, fwTrustedDay(b + 10, true, true, b, b));
    // stored 0 starts at build
    TEST_ASSERT_EQUAL_UINT32(b, fwTrustedDay(0, false, false, 0, b));
    TEST_ASSERT_EQUAL_UINT32(b + 5, fwTrustedDay(b + 5, true, true, 0, b));
    // untrusted source or invalid clock never moves it
    TEST_ASSERT_EQUAL_UINT32(b + 3, fwTrustedDay(b + 300, true, false, b + 3, b));
    TEST_ASSERT_EQUAL_UINT32(b + 3, fwTrustedDay(b + 300, false, true, b + 3, b));
    // 2099 date and date before build ignored
    TEST_ASSERT_EQUAL_UINT32(b + 3, fwTrustedDay(fwDayIndex(2099, 1, 1), true, true, b + 3, b));
    TEST_ASSERT_EQUAL_UINT32(b + 3, fwTrustedDay(b - 1, true, true, b + 3, b));
    // plausibility window edges
    TEST_ASSERT_EQUAL_UINT32(b + 400, fwTrustedDay(b + 400, true, true, b, b));
    TEST_ASSERT_EQUAL_UINT32(b, fwTrustedDay(b + 401, true, true, b, b));
    // never backwards
    TEST_ASSERT_EQUAL_UINT32(b + 50, fwTrustedDay(b + 20, true, true, b + 50, b));
    // unparsable build: unchanged
    TEST_ASSERT_EQUAL_UINT32(7, fwTrustedDay(100, true, true, 7, 0));
}

static void test_build_date_macro(void)
{
    TEST_ASSERT_EQUAL_STRING("Mar  3 2026", FW_BUILD_DATE);
    TEST_ASSERT_EQUAL_UINT32(fwDayIndex(2026, 3, 3), fwBuildDayIndex(FW_BUILD_DATE));
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_day_index_epoch);
    RUN_TEST(test_day_index_known);
    RUN_TEST(test_build_day_parse);
    RUN_TEST(test_expiry_boundary);
    RUN_TEST(test_trusted_sources);
    RUN_TEST(test_trusted_day);
    RUN_TEST(test_build_date_macro);
    return UNITY_END();
}
