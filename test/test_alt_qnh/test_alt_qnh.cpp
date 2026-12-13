// Host tests for src/alt_qnh.h (WEBUI-EXT-APRSWX wave 6). Run: pio test -e native_aprswx -f test_alt_qnh
#include <unity.h>
#include <math.h>

#include "alt_qnh.h"

void setUp() {}
void tearDown() {}

static void test_alt_known()
{
    TEST_ASSERT_FALSE(altKnown(-1));
    TEST_ASSERT_TRUE(altKnown(0));
    TEST_ASSERT_TRUE(altKnown(-430));
    TEST_ASSERT_TRUE(altKnown(495));
}

static void test_qnh_zero_alt()
{
    TEST_ASSERT_EQUAL_FLOAT(1005.5f, qnhFromQfe(1005.5f, 10.0f, 0));
}

static void test_qnh_495()
{
    TEST_ASSERT_FLOAT_WITHIN(0.5f, 1014.6f, qnhFromQfe(958.8f, 23.2f, 495));
}

static void test_qnh_invalid()
{
    TEST_ASSERT_TRUE(isnan(qnhFromQfe(958.8f, 20.0f, ALT_UNSET)));
    TEST_ASSERT_TRUE(isnan(qnhFromQfe(NAN, 20.0f, 495)));
    TEST_ASSERT_TRUE(isnan(qnhFromQfe(0.0f, 20.0f, 495)));
}

static void test_qnh_nan_temp()
{
    TEST_ASSERT_EQUAL_FLOAT(qnhFromQfe(958.8f, 15.0f, 495), qnhFromQfe(958.8f, NAN, 495));
}

static void test_qnh_monotonic()
{
    float prev = qnhFromQfe(950.0f, 15.0f, 0);
    for (int h = 100; h <= 1000; h += 100)
    {
        float q = qnhFromQfe(950.0f, 15.0f, h);
        TEST_ASSERT_TRUE(q > prev);
        prev = q;
    }
}

static void test_store_due()
{
    const uint32_t H = ALT_STORE_MIN_INTERVAL_MS;
    TEST_ASSERT_FALSE(altStoreDue(100, 200, false, 0, false, 0));
    TEST_ASSERT_FALSE(altStoreDue(100, ALT_UNSET, true, 0, false, 0));
    TEST_ASSERT_TRUE(altStoreDue(ALT_UNSET, 200, true, 0, false, 0));
    TEST_ASSERT_FALSE(altStoreDue(100, 105, true, 0, false, 0));
    TEST_ASSERT_FALSE(altStoreDue(100, 95, true, 0, false, 0));
    TEST_ASSERT_TRUE(altStoreDue(100, 106, true, 0, false, 0));
    TEST_ASSERT_TRUE(altStoreDue(100, 94, true, 0, false, 0));
    TEST_ASSERT_FALSE(altStoreDue(100, 110, true, 1000, true, 1000 + H - 1));
    TEST_ASSERT_TRUE(altStoreDue(100, 110, true, 1000, true, 1000 + H));
    // millis wrap: last store shortly before 2^32, now shortly after
    TEST_ASSERT_FALSE(altStoreDue(100, 110, true, 0xFFFFF000u, true, 0x00001000u));
    TEST_ASSERT_TRUE(altStoreDue(100, 110, true, 0xFFFFF000u, true, 0xFFFFF000u + H));
}

static void test_migrate()
{
    TEST_ASSERT_EQUAL_INT(ALT_UNSET, altMigrateLegacyZero(0, false));
    TEST_ASSERT_EQUAL_INT(0, altMigrateLegacyZero(0, true));
    TEST_ASSERT_EQUAL_INT(495, altMigrateLegacyZero(495, false));
    TEST_ASSERT_EQUAL_INT(-1, altMigrateLegacyZero(-1, false));
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_alt_known);
    RUN_TEST(test_qnh_zero_alt);
    RUN_TEST(test_qnh_495);
    RUN_TEST(test_qnh_invalid);
    RUN_TEST(test_qnh_nan_temp);
    RUN_TEST(test_qnh_monotonic);
    RUN_TEST(test_store_due);
    RUN_TEST(test_migrate);
    return UNITY_END();
}
