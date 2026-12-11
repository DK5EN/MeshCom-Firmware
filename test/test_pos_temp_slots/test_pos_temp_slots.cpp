// posTempSlots() -- TEMP-SWAP-01: swap of the /T= and /O= position tags.
//
//   pio test -e native -f test_pos_temp_slots

#include <unity.h>

#include <math.h>

#include <pos_temp_slots.h>
#include <string>
#include "../support/repo_file.h"

void setUp(void) {}
void tearDown(void) {}

static void test_swap_off_is_identity(void)
{
    float t = -1, o = -1;
    posTempSlots(false, 21.5f, 18.25f, &t, &o);
    TEST_ASSERT_EQUAL_FLOAT(21.5f, t);
    TEST_ASSERT_EQUAL_FLOAT(18.25f, o);
}

static void test_swap_on_exchanges(void)
{
    float t = -1, o = -1;
    posTempSlots(true, 21.5f, 18.25f, &t, &o);
    TEST_ASSERT_EQUAL_FLOAT(18.25f, t);
    TEST_ASSERT_EQUAL_FLOAT(21.5f, o);
}

static void test_swap_on_without_ds18b20(void)
{
    float t = -1, o = -1;
    posTempSlots(true, 21.5f, 0.0f, &t, &o);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, t);
    TEST_ASSERT_EQUAL_FLOAT(21.5f, o);
}

static void test_both_zero(void)
{
    float t = -1, o = -1;
    posTempSlots(true, 0.0f, 0.0f, &t, &o);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, t);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, o);
    posTempSlots(false, 0.0f, 0.0f, &t, &o);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, t);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, o);
}

static void test_negative_values(void)
{
    float t = 0, o = 0;
    posTempSlots(true, -12.5f, -3.0f, &t, &o);
    TEST_ASSERT_EQUAL_FLOAT(-3.0f, t);
    TEST_ASSERT_EQUAL_FLOAT(-12.5f, o);
    posTempSlots(false, -12.5f, -3.0f, &t, &o);
    TEST_ASSERT_EQUAL_FLOAT(-12.5f, t);
    TEST_ASSERT_EQUAL_FLOAT(-3.0f, o);
}

static void test_nan_passes_through(void)
{
    float t = 0, o = 0;
    posTempSlots(false, NAN, 5.0f, &t, &o);
    TEST_ASSERT_TRUE(isnan(t));
    TEST_ASSERT_EQUAL_FLOAT(5.0f, o);
    posTempSlots(true, NAN, 5.0f, &t, &o);
    TEST_ASSERT_EQUAL_FLOAT(5.0f, t);
    TEST_ASSERT_TRUE(isnan(o));
}

/* The helper only matters if the encoder calls it: posTempSlots( must sit inside
 * PositionToAPRS(), before the /T= and /O= tags are formatted. */
static void test_encoder_calls_helper_before_tags(void)
{
    const std::string src = repo_slurp("src/loop_functions.cpp");
    const size_t fn = src.find("String PositionToAPRS(");
    TEST_ASSERT_TRUE_MESSAGE(fn != std::string::npos, "PositionToAPRS not found");
    const size_t end = src.find("\n}\n", fn);
    const std::string body = src.substr(fn, end - fn);
    const size_t call = body.find("posTempSlots(meshcom_settings.node_temp_swap");
    const size_t t_tag = body.find("\"/T=%.1f\"");
    const size_t o_tag = body.find("\"/O=%.1f\"");
    TEST_ASSERT_TRUE_MESSAGE(call != std::string::npos, "PositionToAPRS does not call posTempSlots");
    TEST_ASSERT_TRUE(t_tag != std::string::npos && o_tag != std::string::npos);
    TEST_ASSERT_TRUE_MESSAGE(call < t_tag && call < o_tag, "posTempSlots must run before the tags are formatted");
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_swap_off_is_identity);
    RUN_TEST(test_swap_on_exchanges);
    RUN_TEST(test_swap_on_without_ds18b20);
    RUN_TEST(test_both_zero);
    RUN_TEST(test_negative_values);
    RUN_TEST(test_nan_passes_through);
    RUN_TEST(test_encoder_calls_helper_before_tags);
    return UNITY_END();
}
