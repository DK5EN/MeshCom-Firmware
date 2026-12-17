// SENS-07: rate-limit decision of sensorRefreshNow() (src/sensor_refresh.h, header only).
//
//   tools/piolock.sh pio test -e native_sensor_refresh
#include <unity.h>
#include "sensor_refresh.h"

void setUp(void) {}
void tearDown(void) {}

static const uint32_t GAP = SENSOR_REFRESH_MIN_GAP_MS;

void test_default_gap_is_ten_seconds(void)
{
    TEST_ASSERT_EQUAL_UINT32(10000u, SENSOR_REFRESH_MIN_GAP_MS);
}

void test_first_call_is_due_whatever_last_holds(void)
{
    TEST_ASSERT_TRUE(sensorRefreshDue(0, 0, false, GAP));
    TEST_ASSERT_TRUE(sensorRefreshDue(5, 5, false, GAP));
    TEST_ASSERT_TRUE(sensorRefreshDue(123456, 123456, false, GAP));
}

void test_inside_gap_is_skipped(void)
{
    TEST_ASSERT_FALSE(sensorRefreshDue(1000, 1000, true, GAP));
    TEST_ASSERT_FALSE(sensorRefreshDue(1000 + GAP - 1, 1000, true, GAP));
}

void test_at_gap_and_after_is_due(void)
{
    TEST_ASSERT_TRUE(sensorRefreshDue(1000 + GAP, 1000, true, GAP));
    TEST_ASSERT_TRUE(sensorRefreshDue(1000 + GAP + 1, 1000, true, GAP));
    TEST_ASSERT_TRUE(sensorRefreshDue(1000 + 600000u, 1000, true, GAP));
}

void test_zero_gap_is_always_due(void)
{
    TEST_ASSERT_TRUE(sensorRefreshDue(42, 42, true, 0));
}

void test_millis_wrap(void)
{
    const uint32_t last = 0xFFFFFFFFu - 4000u;   // 4001 ms before the wrap
    TEST_ASSERT_FALSE(sensorRefreshDue(last + 4001u, last, true, GAP));      // now == 0 after the wrap, 4001 ms elapsed
    TEST_ASSERT_FALSE(sensorRefreshDue(last + GAP - 1u, last, true, GAP));   // 9999 ms elapsed, across the wrap
    TEST_ASSERT_TRUE(sensorRefreshDue(last + GAP, last, true, GAP));         // exactly the gap, across the wrap
    TEST_ASSERT_TRUE(sensorRefreshDue(last + GAP + 1u, last, true, GAP));
}

void test_last_at_wrap_edge(void)
{
    TEST_ASSERT_FALSE(sensorRefreshDue(0, 0xFFFFFFFFu, true, GAP));          // 1 ms elapsed
    TEST_ASSERT_TRUE(sensorRefreshDue(GAP - 1u, 0xFFFFFFFFu, true, GAP));    // GAP ms elapsed
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_default_gap_is_ten_seconds);
    RUN_TEST(test_first_call_is_due_whatever_last_holds);
    RUN_TEST(test_inside_gap_is_skipped);
    RUN_TEST(test_at_gap_and_after_is_due);
    RUN_TEST(test_zero_gap_is_always_due);
    RUN_TEST(test_millis_wrap);
    RUN_TEST(test_last_at_wrap_edge);
    return UNITY_END();
}
