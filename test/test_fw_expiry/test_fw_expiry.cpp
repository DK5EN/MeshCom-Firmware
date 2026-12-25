#include <string.h>
#include <unity.h>
#ifdef FW_TEST_RELEASE_VIEW
#undef MC_AU_DEV_CHANNEL
#endif
#define MC_FW_BUILD_DATE_OVERRIDE "Mar  3 2026"
#include "fw_expiry.h"

// written out on purpose, not taken from FW_EXPIRY_DAYS: native_fw_expiry (release) and native_fw_expiry_dev
#if defined(MC_AU_DEV_CHANNEL)
static const uint32_t LIFE = 90;
#else
static const uint32_t LIFE = 365;
#endif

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
    TEST_ASSERT_FALSE(fwExpired(b, b + LIFE - 1));
    TEST_ASSERT_TRUE(fwExpired(b, b + LIFE));
    TEST_ASSERT_TRUE(fwExpired(b, b + LIFE + 1));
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
    // date before build ignored
    TEST_ASSERT_EQUAL_UINT32(b + 3, fwTrustedDay(b - 1, true, true, b + 3, b));
    // plausibility window edges
    TEST_ASSERT_EQUAL_UINT32(b + 400, fwTrustedDay(b + 400, true, true, b, b));
    // a trusted day after the window is clamped to build + 400 (the node expires), not ignored
    TEST_ASSERT_EQUAL_UINT32(b + 400, fwTrustedDay(b + 401, true, true, b, b));
    TEST_ASSERT_EQUAL_UINT32(b + 400, fwTrustedDay(fwDayIndex(2099, 1, 1), true, true, b + 3, b));
    TEST_ASSERT_EQUAL_UINT32(b + 400, fwTrustedDay(b + 800, true, true, b, b));
    TEST_ASSERT_TRUE(fwExpired(b, fwTrustedDay(b + 800, true, true, b, b)));
    // clamping needs a trusted source and a valid clock like any other advance
    TEST_ASSERT_EQUAL_UINT32(b + 3, fwTrustedDay(b + 800, true, false, b + 3, b));
    TEST_ASSERT_EQUAL_UINT32(b + 3, fwTrustedDay(b + 800, false, true, b + 3, b));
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

static void test_rtc_trust_rule(void)
{
    const uint32_t b = fwDayIndex(2026, 12, 7);
    // RTC written from a hand-set date (flag off) is not trusted, GPS and NTP always are
    TEST_ASSERT_FALSE(fwSourceTrusted("RTC", false));
    TEST_ASSERT_TRUE(fwSourceTrusted("RTC", true));
    TEST_ASSERT_TRUE(fwSourceTrusted("GPS", false));
    TEST_ASSERT_TRUE(fwSourceTrusted("NTP", false));
    TEST_ASSERT_FALSE(fwSourceTrusted("PHONE", true));
    TEST_ASSERT_FALSE(fwSourceTrusted("{CET}", true));
    TEST_ASSERT_FALSE(fwSourceTrusted(nullptr, true));
    // an untrusted RTC far in the future does not advance the stored day
    TEST_ASSERT_EQUAL_UINT32(b + 3, fwTrustedDay(b + 300, true, fwSourceTrusted("RTC", false), b + 3, b));
    TEST_ASSERT_EQUAL_UINT32(b + 300, fwTrustedDay(b + 300, true, fwSourceTrusted("RTC", true), b + 3, b));
}

static void test_days_left_and_banner(void)
{
    const uint32_t b = fwDayIndex(2026, 12, 7);
    TEST_ASSERT_EQUAL_INT((int)LIFE, fwDaysLeft(b, b));
    TEST_ASSERT_EQUAL_INT(1, fwDaysLeft(b, b + LIFE - 1));
    TEST_ASSERT_EQUAL_INT(0, fwDaysLeft(b, b + LIFE));
    TEST_ASSERT_EQUAL_INT(-5, fwDaysLeft(b, b + LIFE + 5));
    TEST_ASSERT_EQUAL_INT(0, fwBannerKind(b, b));
    TEST_ASSERT_EQUAL_INT(0, fwBannerKind(b, b + LIFE - 30)); // 30 left: no banner yet
    TEST_ASSERT_EQUAL_INT(1, fwBannerKind(b, b + LIFE - 29)); // 29 left
    TEST_ASSERT_EQUAL_INT(1, fwBannerKind(b, b + LIFE - 1));
    TEST_ASSERT_EQUAL_INT(2, fwBannerKind(b, b + LIFE));
    TEST_ASSERT_EQUAL_INT(0, fwBannerKind(0, 1000)); // unparsable build never banners
    TEST_ASSERT_TRUE(fwExpired(b, b + LIFE) == (fwBannerKind(b, b + LIFE) == 2));
}

static void test_banner_format(void)
{
    char b[40];
    TEST_ASSERT_EQUAL_STRING("FW expired - update", fwBannerFormat(2, -3, b, sizeof(b)));
    TEST_ASSERT_EQUAL_STRING("FW expires in 29 d - update", fwBannerFormat(1, 29, b, sizeof(b)));
    TEST_ASSERT_EQUAL_STRING("FW expires in 0 d - update", fwBannerFormat(1, -4, b, sizeof(b)));
    TEST_ASSERT_NULL(fwBannerFormat(0, 100, b, sizeof(b)));
    TEST_ASSERT_NULL(fwBannerFormat(1, 5, nullptr, 0));
}

static void test_banner_format_short(void)
{
    char b[40];
    TEST_ASSERT_EQUAL_STRING("FW expired: update", fwBannerFormatShort(2, -3, b, sizeof(b)));
    TEST_ASSERT_EQUAL_STRING("FW exp in 29d:update", fwBannerFormatShort(1, 29, b, sizeof(b)));
    TEST_ASSERT_EQUAL_STRING("FW exp in 0d:update", fwBannerFormatShort(1, -4, b, sizeof(b)));
    TEST_ASSERT_EQUAL_STRING("FW exp in 99d:update", fwBannerFormatShort(1, 500, b, sizeof(b)));
    TEST_ASSERT_TRUE(strlen(fwBannerFormatShort(1, 99, b, sizeof(b))) <= 21);
    TEST_ASSERT_TRUE(strlen(fwBannerFormatShort(2, 0, b, sizeof(b))) <= 21);
    TEST_ASSERT_NULL(fwBannerFormatShort(0, 100, b, sizeof(b)));
    TEST_ASSERT_NULL(fwBannerFormatShort(1, 5, nullptr, 0));
}

// Downgrade: a stored day from a newer build (beyond this build + 400) is kept, never pulled back, and the node
// counts as expired.
void test_downgrade_keeps_newer_stored_day(void)
{
    const uint32_t b = fwBuildDayIndex("Dec 17 2026");
    TEST_ASSERT_EQUAL_UINT32(b + 500, fwTrustedDay(b + 450, true, true, b + 500, b));
    TEST_ASSERT_EQUAL_UINT32(b + 500, fwTrustedDay(b + 10, true, true, b + 500, b));
    TEST_ASSERT_TRUE(fwExpired(b, b + 500));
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
    RUN_TEST(test_rtc_trust_rule);
    RUN_TEST(test_days_left_and_banner);
    RUN_TEST(test_banner_format);
    RUN_TEST(test_banner_format_short);
    RUN_TEST(test_downgrade_keeps_newer_stored_day);
    return UNITY_END();
}
