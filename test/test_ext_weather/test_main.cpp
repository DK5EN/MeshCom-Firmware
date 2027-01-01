// Host tests for src/ext_weather.h: wind and rain supplied over UDP ("tele"). Header-only, real code.
#include <unity.h>
#include <math.h>
#include "ext_weather.h"

void setUp(void) { extWxClearAll(); }
void tearDown(void) {}

static void test_zero_is_a_reading(void)
{
    float v = -1.0f;
    TEST_ASSERT_FALSE(extWxGet(EXTWX_WIND, 1000, &v));
    TEST_ASSERT_TRUE(extWxSet(EXTWX_WIND, 0.0f, 1000));
    TEST_ASSERT_TRUE(extWxGet(EXTWX_WIND, 1000, &v));
    TEST_ASSERT_EQUAL_FLOAT(0.0f, v);
    TEST_ASSERT_TRUE(extWxSet(EXTWX_RAIN1H, 0.0f, 0));   // stamp 0 is a time like any other
    TEST_ASSERT_TRUE(extWxGet(EXTWX_RAIN1H, 5, &v));
}

static void test_expires_two_hours_after_the_last_receive(void)
{
    float v;
    extWxSet(EXTWX_WDIR, 90.0f, 1000);
    TEST_ASSERT_TRUE(extWxGet(EXTWX_WDIR, 1000u + 7200000u, &v));
    extWxSet(EXTWX_WDIR, 91.0f, 1000u + 7200000u);   // a new receive restarts the two hours
    TEST_ASSERT_TRUE(extWxGet(EXTWX_WDIR, 1000u + 2u * 7200000u, &v));
    TEST_ASSERT_FALSE(extWxGet(EXTWX_WDIR, 1000u + 2u * 7200000u + 1u, &v));
    TEST_ASSERT_FALSE(extWxGet(EXTWX_WDIR, 1000u + 7200000u, &v));   // once expired it stays gone
}

static void test_millis_wrap(void)
{
    float v;
    extWxSet(EXTWX_GUST, 12.0f, 0xFFFFFF00u);
    TEST_ASSERT_TRUE(extWxGet(EXTWX_GUST, 0x00000100u, &v));
    TEST_ASSERT_FALSE(extWxGet(EXTWX_GUST, 0x00000100u + 7200000u, &v));
}

static void test_ranges_keep_the_old_value(void)
{
    const float max[EXTWX_N] = {400.0f, 400.0f, 360.0f, 500.0f, 2000.0f};
    for (int i = 0; i < EXTWX_N; i++)
    {
        const ExtWx f = (ExtWx)i;
        TEST_ASSERT_TRUE(extWxSet(f, max[i], 10));
        TEST_ASSERT_FALSE(extWxSet(f, max[i] + 0.5f, 10));
        TEST_ASSERT_FALSE(extWxSet(f, -0.5f, 10));
        TEST_ASSERT_FALSE(extWxSet(f, NAN, 10));
        float v = 0.0f;
        TEST_ASSERT_TRUE(extWxGet(f, 10, &v));
        TEST_ASSERT_EQUAL_FLOAT(max[i], v);
        extWxClear(f);
        TEST_ASSERT_FALSE(extWxGet(f, 10, &v));
    }
}

static void test_names_and_text(void)
{
    const char *const names[EXTWX_N] = {"wind", "gust", "wdir", "rain1h", "rain24h"};
    for (int i = 0; i < EXTWX_N; i++)
        TEST_ASSERT_EQUAL_STRING(names[i], extWxName((ExtWx)i));
    char b[12] = "x";
    TEST_ASSERT_FALSE(extWxText("wind", 10, b, sizeof(b)));
    TEST_ASSERT_EQUAL_STRING("", b);
    extWxSet(EXTWX_WIND, 12.34f, 10);
    extWxSet(EXTWX_WDIR, 270.0f, 10);
    extWxSet(EXTWX_RAIN24H, 0.0f, 10);
    TEST_ASSERT_TRUE(extWxText("wind", 10, b, sizeof(b)));
    TEST_ASSERT_EQUAL_STRING("12.3", b);
    TEST_ASSERT_TRUE(extWxText("wdir", 10, b, sizeof(b)));
    TEST_ASSERT_EQUAL_STRING("270", b);
    TEST_ASSERT_TRUE(extWxText("rain24h", 10, b, sizeof(b)));
    TEST_ASSERT_EQUAL_STRING("0.0", b);
    TEST_ASSERT_FALSE(extWxText("temp", 10, b, sizeof(b)));
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_zero_is_a_reading);
    RUN_TEST(test_expires_two_hours_after_the_last_receive);
    RUN_TEST(test_millis_wrap);
    RUN_TEST(test_ranges_keep_the_old_value);
    RUN_TEST(test_names_and_text);
    return UNITY_END();
}
