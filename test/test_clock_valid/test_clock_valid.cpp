// LIVE-HAZ-01 W1 (LIVE-08, LIVE-12, D2): build year, clock year validity, UTC offset seconds.
//   pio test -e native_clock_valid
#include <unity.h>

#include <math.h>
#include <stddef.h>
#include <stdint.h>

#include "clock_valid.h"

static_assert(mcBuildYear("Sep 25 2026") == 2026, "mcBuildYear must be constexpr-usable");
static_assert(mcBuildYear("garbage") == 0, "mcBuildYear must be constexpr-usable");

void setUp(void) {}
void tearDown(void) {}

static void test_build_year_parses()
{
    TEST_ASSERT_EQUAL_INT(2026, mcBuildYear("Dec  5 2026"));
    TEST_ASSERT_EQUAL_INT(2027, mcBuildYear("Jan 01 2027"));
    TEST_ASSERT_TRUE(mcBuildYear(__DATE__) >= 2026);
}

static void test_build_year_rejects()
{
    TEST_ASSERT_EQUAL_INT(0, mcBuildYear("garbage"));
    TEST_ASSERT_EQUAL_INT(0, mcBuildYear(""));
    TEST_ASSERT_EQUAL_INT(0, mcBuildYear("Xyz 01 2027"));
    TEST_ASSERT_EQUAL_INT(0, mcBuildYear("Jan 01 20x7"));
    TEST_ASSERT_EQUAL_INT(0, mcBuildYear("Jan 01 202"));
    TEST_ASSERT_EQUAL_INT(0, mcBuildYear(NULL)); // NULL allowed, returns 0
}

static void test_year_valid()
{
    TEST_ASSERT_TRUE(mcClockYearValid(2026, 2026));
    TEST_ASSERT_TRUE(mcClockYearValid(2030, 2026));
    TEST_ASSERT_FALSE(mcClockYearValid(2025, 2026));
    TEST_ASSERT_FALSE(mcClockYearValid(1970, 2026));
}

static void test_year_valid_floor_zero_fallback()
{
    TEST_ASSERT_TRUE(mcClockYearValid(2024, 0));
    TEST_ASSERT_TRUE(mcClockYearValid(2030, 0));
    TEST_ASSERT_FALSE(mcClockYearValid(2023, 0));
    TEST_ASSERT_FALSE(mcClockYearValid(2000, -5));
}

static void test_utc_offset()
{
    TEST_ASSERT_EQUAL_INT32(-43200, mcUtcOffsetSeconds(-12.0f));
    TEST_ASSERT_EQUAL_INT32(50400, mcUtcOffsetSeconds(14.0f));
    TEST_ASSERT_EQUAL_INT32(19800, mcUtcOffsetSeconds(5.5f));
    TEST_ASSERT_EQUAL_INT32(-12600, mcUtcOffsetSeconds(-3.5f));
    TEST_ASSERT_EQUAL_INT32(0, mcUtcOffsetSeconds(0.0f));
    TEST_ASSERT_EQUAL_INT32(50400, mcUtcOffsetSeconds(20.0f));
    TEST_ASSERT_EQUAL_INT32(-43200, mcUtcOffsetSeconds(-20.0f));
    TEST_ASSERT_EQUAL_INT32(0, mcUtcOffsetSeconds(NAN));
    TEST_ASSERT_EQUAL_INT32(0, mcUtcOffsetSeconds(INFINITY));
    TEST_ASSERT_EQUAL_INT32(0, mcUtcOffsetSeconds(-INFINITY));
}

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    UNITY_BEGIN();
    RUN_TEST(test_build_year_parses);
    RUN_TEST(test_build_year_rejects);
    RUN_TEST(test_year_valid);
    RUN_TEST(test_year_valid_floor_zero_fallback);
    RUN_TEST(test_utc_offset);
    return UNITY_END();
}
