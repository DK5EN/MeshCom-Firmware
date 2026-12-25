// LIVE-FU-03 leads e, f, g: reentrant localtime, checked number parsing.
#include <unity.h>
#include <string>
#include <web_functions/web_coord.h>
#include <string.h>
#include "repo_file.h"
#include "rm_parse_arg.h"

void setUp(void) {}
void tearDown(void) {}

static bool has(const std::string &s, const char *needle) { return s.find(needle) != std::string::npos; }

void test_g_garbage_never_matches_stored_zero(void)
{
    TEST_ASSERT_FALSE(webCoordMatches(0.0, "abc"));
    TEST_ASSERT_FALSE(webCoordMatches(0.0, ""));
    TEST_ASSERT_FALSE(webCoordMatches(0.0, "49.9x"));
    TEST_ASSERT_FALSE(webCoordMatches(0.0, nullptr));
    TEST_ASSERT_TRUE(webCoordMatches(0.0, "0"));
    TEST_ASSERT_TRUE(webCoordMatches(49.997, "-49.997 "));
}

void test_e_time_functions_uses_localtime_r(void)
{
    std::string s = repo_slurp("src/time_functions.cpp");
    TEST_ASSERT_TRUE(has(s, "localtime_r("));
    TEST_ASSERT_FALSE(has(s, "localtime(&"));
}

// Parse seam of the pin / gpio argument as wired in rm_exec_write.cpp (rmParsePinArg, src/rm_parse_arg.h).
static bool pinArg(const char *s, int32_t *v)
{
    return rmParsePinArg(s, strlen(s), v);
}

static void expectPin(const char *s, int32_t want)
{
    int32_t v = -99;
    TEST_ASSERT_TRUE_MESSAGE(pinArg(s, &v), s);
    TEST_ASSERT_EQUAL_INT32(want, v);
}

static void expectRefused(const char *s)
{
    int32_t v = -99;
    TEST_ASSERT_FALSE_MESSAGE(pinArg(s, &v), s);
    TEST_ASSERT_EQUAL_INT32(-99, v);   // *out untouched on refusal
}

void test_f_pin_arg_accepts_what_atoi_accepted(void)
{
    expectPin("5", 5);
    expectPin(" 5 ", 5);
    expectPin("\t12\t", 12);
    expectPin("0", 0);
    expectPin("48", 48);
}

// An RM line can end in CR or LF; atoi ignored it, so the checked parse must too.
void test_f_pin_arg_trailing_cr_lf(void)
{
    expectPin("5\r", 5);
    expectPin("5\n", 5);
    expectPin("5 \r\n", 5);
}

void test_f_pin_arg_refuses_garbage(void)
{
    expectRefused("");
    expectRefused("   ");
    expectRefused("x");
    expectRefused("5x");
    expectRefused("5 6");
    expectRefused("49");
    expectRefused("-1");
    expectRefused("+5");
}

void run_json_overflow_tests(void);   // test_json_overflow.cpp

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_g_garbage_never_matches_stored_zero);
    RUN_TEST(test_e_time_functions_uses_localtime_r);
    RUN_TEST(test_f_pin_arg_accepts_what_atoi_accepted);
    RUN_TEST(test_f_pin_arg_trailing_cr_lf);
    RUN_TEST(test_f_pin_arg_refuses_garbage);
    run_json_overflow_tests();
    return UNITY_END();
}
