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

static void test_alt_in_range()
{
    TEST_ASSERT_TRUE(altInRange(-1000));
    TEST_ASSERT_TRUE(altInRange(ALT_UNSET));
    TEST_ASSERT_TRUE(altInRange(0));
    TEST_ASSERT_TRUE(altInRange(40000));
    TEST_ASSERT_FALSE(altInRange(-1001));
    TEST_ASSERT_FALSE(altInRange(40001));
    TEST_ASSERT_FALSE(altInRange(2147483647));
}

static void test_baro_alt_from_base()
{
    // the base pair itself reads back as the base altitude, whatever the absolute pressure is
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 495.0f, baroAltFromBase(958.8f, 958.8f, 495.0f));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, -430.0f, baroAltFromBase(1050.0f, 1050.0f, -430.0f));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.0f, baroAltFromBase(1013.25f, 1013.25f, 0.0f));
    // 1 hPa lower than the base = about 8.3 m higher near 1000 hPa; never anchored on 1013.25
    TEST_ASSERT_FLOAT_WITHIN(0.3f, 495.0f + 8.4f, baroAltFromBase(957.8f, 958.8f, 495.0f));
    TEST_ASSERT_TRUE(baroAltFromBase(1013.25f, 958.8f, 495.0f) < 495.0f);
}

static void test_baro_alt_from_base_unknown()
{
    TEST_ASSERT_TRUE(isnan(baroAltFromBase(958.8f, 0.0f, 495.0f)));    // base pressure not anchored yet
    TEST_ASSERT_TRUE(isnan(baroAltFromBase(958.8f, NAN, 495.0f)));
    TEST_ASSERT_TRUE(isnan(baroAltFromBase(0.0f, 958.8f, 495.0f)));    // no reading
    TEST_ASSERT_TRUE(isnan(baroAltFromBase(NAN, 958.8f, 495.0f)));
    TEST_ASSERT_TRUE(isnan(baroAltFromBase(958.8f, 958.8f, NAN)));
    TEST_ASSERT_TRUE(isnan(baroAltFromBase(-1.0f, 958.8f, 495.0f)));
}

static void test_relatch_due_uses_the_gate()
{
    TEST_ASSERT_TRUE(altRelatchDue(true, true, true, 506.0f, 500.0f));
    TEST_ASSERT_TRUE(altRelatchDue(true, true, true, 494.0f, 500.0f));
    TEST_ASSERT_FALSE(altRelatchDue(true, true, true, 505.0f, 500.0f));   // > 5 m, not >= 5 m
    TEST_ASSERT_FALSE(altRelatchDue(false, true, true, 520.0f, 500.0f));  // not settled once yet
    TEST_ASSERT_FALSE(altRelatchDue(true, false, true, 520.0f, 500.0f));  // not settled now
    TEST_ASSERT_FALSE(altRelatchDue(true, true, false, 520.0f, 500.0f));  // no base to move away from
    TEST_ASSERT_FALSE(altRelatchDue(true, true, true, NAN, 500.0f));
}

static void test_ema_step_settles_after_ten_fixes()
{
    int fixes = 0;
    bool settled = true;
    int ema = ALT_UNSET;
    // first fix seeds from the stored altitude (495), not from the sample
    ema = altEmaStep(ema, 495, 500, &fixes, &settled);
    TEST_ASSERT_EQUAL_INT(495, ema);   // (495*10+500)/11
    TEST_ASSERT_FALSE(settled);
    for (int i = 1; i < ALT_EMA_SETTLED_FIXES - 1; i++)
    {
        ema = altEmaStep(ema, 495, 500, &fixes, &settled);
        TEST_ASSERT_FALSE(settled);
    }
    ema = altEmaStep(ema, 495, 500, &fixes, &settled);
    TEST_ASSERT_TRUE(settled);
    TEST_ASSERT_EQUAL_INT(ALT_EMA_SETTLED_FIXES, fixes);
    // nothing stored: the first sample is the value; an EMA value of -1 m is a real value on the next step
    fixes = 0;
    ema = altEmaStep(ALT_UNSET, ALT_UNSET, -1, &fixes, &settled);
    TEST_ASSERT_EQUAL_INT(-1, ema);
    ema = altEmaStep(ema, ALT_UNSET, 10, &fixes, &settled);
    TEST_ASSERT_EQUAL_INT(((-1 * 10) + 10) / 11, ema);
}

// Round 2: truncation biased the average ~5 m low under GPS noise (typed 495 settled near 490).
static void test_ema_rounds_symmetrically_no_downward_bias()
{
    int fixes = 0;
    bool settled = false;
    int ema = ALT_UNSET;
    for (int i = 0; i < 400; i++)
        ema = altEmaStep(ema, 495, (i & 1) ? 490 : 500, &fixes, &settled);
    TEST_ASSERT_INT_WITHIN(1, 495, ema);
    fixes = 0;
    ema = ALT_UNSET;
    for (int i = 0; i < 400; i++)
        ema = altEmaStep(ema, -430, (i & 1) ? -435 : -425, &fixes, &settled);
    TEST_ASSERT_INT_WITHIN(1, -430, ema);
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
    RUN_TEST(test_alt_in_range);
    RUN_TEST(test_baro_alt_from_base);
    RUN_TEST(test_baro_alt_from_base_unknown);
    RUN_TEST(test_relatch_due_uses_the_gate);
    RUN_TEST(test_ema_step_settles_after_ten_fixes);
    RUN_TEST(test_ema_rounds_symmetrically_no_downward_bias);
    return UNITY_END();
}
