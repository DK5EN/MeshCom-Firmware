// Host test for src/mc5_extra.h (MC5-FORMAT-01): scaling and selection of the further position values, round trip
// through the real mc5Encode / mc5Decode.
//
//   pio test -e native_mc5_extra

#include <unity.h>

#include <math.h>
#include <string.h>

#include <mc5_codec.h>
#include <mc5_extra.h>

void setUp(void) {}
void tearDown(void) {}

static Mc5ExtraIn allOn(void)
{
    Mc5ExtraIn in;
    memset(&in, 0, sizeof in);
    in.windOk = in.gustOk = in.powerOk = in.shuntOk = in.ntcOk = in.analogOk = true;
    return in;
}

static void test_all_off_is_empty(void)
{
    Mc5ExtraIn in;
    memset(&in, 0, sizeof in);
    in.windKmh = 12; in.gustKmh = 20; in.powerMw = 5; in.shuntMv = 1; in.ntcC = 20; in.analogV = 1;   // values without the flag
    Mc5Extra out[MC5_EXTRA_MAX];
    TEST_ASSERT_EQUAL_UINT8(0, mc5ExtraSelect(in, out));
}

static void test_scaling_and_order(void)
{
    Mc5ExtraIn in = allOn();
    in.windKmh = 12.34f; in.gustKmh = 20.0f; in.powerMw = 1234.0f; in.shuntMv = 12.34f; in.ntcC = 41.3f; in.analogV = 3.301f;
    Mc5Extra out[MC5_EXTRA_MAX];
    TEST_ASSERT_EQUAL_UINT8(6, mc5ExtraSelect(in, out));
    const uint8_t no[6] = { 1, 2, 7, 8, 9, 10 };
    const int32_t val[6] = { 123, 200, 1234, 1234, 413, 3301 };
    for(int i = 0; i < 6; i++)
    {
        TEST_ASSERT_EQUAL_UINT8(no[i], out[i].no);
        TEST_ASSERT_EQUAL_INT32(val[i], out[i].val);
    }
}

static void test_sign_and_rounding(void)
{
    Mc5ExtraIn in = allOn();
    in.windOk = in.gustOk = in.powerOk = false;
    in.shuntMv = -12.346f;       // -1234.6 -> -1235 (to nearest, away from zero at .5)
    in.ntcC = -5.25f;            // -52.5 -> -53
    in.analogV = 0.0004f;        // 0.4 -> 0
    Mc5Extra out[MC5_EXTRA_MAX];
    TEST_ASSERT_EQUAL_UINT8(3, mc5ExtraSelect(in, out));
    TEST_ASSERT_EQUAL_INT32(-1235, out[0].val);
    TEST_ASSERT_EQUAL_INT32(-53, out[1].val);
    TEST_ASSERT_EQUAL_INT32(0, out[2].val);
    in.analogV = 0.0006f;
    mc5ExtraSelect(in, out);
    TEST_ASSERT_EQUAL_INT32(1, out[2].val);
}

static void test_invalid_left_out(void)
{
    Mc5ExtraIn in = allOn();
    in.windKmh = NAN; in.gustKmh = INFINITY; in.powerMw = -1.0f; in.shuntMv = 90.0f; in.ntcC = -300.0f; in.analogV = 3.0e9f;
    Mc5Extra out[MC5_EXTRA_MAX];
    TEST_ASSERT_EQUAL_UINT8(0, mc5ExtraSelect(in, out));
    in.windKmh = -0.5f; in.gustKmh = -INFINITY; in.powerMw = 3.0e9f; in.shuntMv = NAN; in.ntcC = NAN; in.analogV = NAN;
    TEST_ASSERT_EQUAL_UINT8(0, mc5ExtraSelect(in, out));
}

static void test_one_bad_does_not_drop_the_others(void)
{
    Mc5ExtraIn in = allOn();
    in.windKmh = NAN; in.gustKmh = 7.0f; in.powerMw = 100.0f; in.shuntMv = 1.0f; in.ntcC = 20.0f; in.analogV = NAN;
    Mc5Extra out[MC5_EXTRA_MAX];
    TEST_ASSERT_EQUAL_UINT8(4, mc5ExtraSelect(in, out));
    TEST_ASSERT_EQUAL_UINT8(2, out[0].no);
    TEST_ASSERT_EQUAL_UINT8(9, out[3].no);
}

static void fillFrame(Mc5Frame &f)
{
    memset(&f, 0, sizeof f);
    f.type = 1;
    strcpy(f.call, "DK5EN");
    f.ssid = 1;
    f.id = 0x1234;
    f.lat = 123456; f.lon = 54321;
    f.symTable = '/'; f.symbol = '#';
}

static void test_round_trip(void)
{
    Mc5ExtraIn in = allOn();
    in.windKmh = 12.3f; in.gustKmh = 25.0f; in.powerMw = 40000.0f; in.shuntMv = -0.5f; in.ntcC = -12.3f; in.analogV = 3.3f;
    static Mc5Frame f, g;
    fillFrame(f);
    TEST_ASSERT_TRUE(mc5ExtraApply(f, in));
    uint8_t buf[255];
    int n = mc5Encode(f, buf, sizeof buf);
    TEST_ASSERT_GREATER_THAN(0, n);
    TEST_ASSERT_EQUAL_INT(0, mc5Decode(buf, (size_t)n, g));
    TEST_ASSERT_EQUAL_UINT8(6, g.extraCount);
    const uint8_t no[6] = { 1, 2, 7, 8, 9, 10 };
    const int32_t val[6] = { 123, 250, 40000, -50, -123, 3300 };
    for(int i = 0; i < 6; i++)
    {
        TEST_ASSERT_EQUAL_UINT8(no[i], g.extra[i].no);
        TEST_ASSERT_EQUAL_INT32(val[i], g.extra[i].val);
    }
}

static void test_apply_nothing_leaves_frame(void)
{
    static Mc5Frame f;
    fillFrame(f);
    Mc5ExtraIn in;
    memset(&in, 0, sizeof in);
    TEST_ASSERT_FALSE(mc5ExtraApply(f, in));
    TEST_ASSERT_EQUAL_UINT8(0, f.extraCount);
}

// A frame with the longest comment and name still encodes with the values, or fails cleanly (the caller keeps the copy without).
static void test_near_size_limit(void)
{
    Mc5ExtraIn in = allOn();
    in.windKmh = 100.0f; in.gustKmh = 150.0f; in.powerMw = 2.0e6f; in.shuntMv = 80.0f; in.ntcC = 85.0f; in.analogV = 3000.0f;
    static Mc5Frame f;
    fillFrame(f);
    static const uint8_t text[32] = "0123456789012345678901234567890";
    f.comment = text; f.commentLen = 31;
    f.name = text; f.nameLen = 31;
    uint8_t small[255];
    int without = mc5Encode(f, small, sizeof small);
    TEST_ASSERT_GREATER_THAN(0, without);
    TEST_ASSERT_TRUE(mc5ExtraApply(f, in));
    int with = mc5Encode(f, small, sizeof small);
    TEST_ASSERT_GREATER_THAN(without, with);
    TEST_ASSERT_LESS_OR_EQUAL(255, with);
    // too small a buffer: an error, nothing written beyond cap
    uint8_t tight[255];
    memset(tight, 0xA5, sizeof tight);
    int r = mc5Encode(f, tight, (size_t)(with - 1));
    TEST_ASSERT_LESS_THAN(0, r);
    for(int i = with - 1; i < 255; i++)
        TEST_ASSERT_EQUAL_UINT8(0xA5, tight[i]);
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_all_off_is_empty);
    RUN_TEST(test_scaling_and_order);
    RUN_TEST(test_sign_and_rounding);
    RUN_TEST(test_invalid_left_out);
    RUN_TEST(test_one_bad_does_not_drop_the_others);
    RUN_TEST(test_round_trip);
    RUN_TEST(test_apply_nothing_leaves_frame);
    RUN_TEST(test_near_size_limit);
    return UNITY_END();
}
