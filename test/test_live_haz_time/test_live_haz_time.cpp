// LIVE-HAZ-01 W2 writer "time": source pins for LIVE-08, -09, -13 and the sscanf sites in sendDisplayPosition.
#include <unity.h>
#include <string>
#include "repo_file.h"
#include "clock_valid.h"
#include "num_parse.h"

void setUp(void) {}
void tearDown(void) {}

static std::string fnBody(const std::string &src, const char *sig, size_t span)
{
    size_t p = src.find(sig);
    TEST_ASSERT_TRUE_MESSAGE(p != std::string::npos, sig);
    return src.substr(p, span);
}

static bool has(const std::string &s, const char *n) { return s.find(n) != std::string::npos; }

void test_live08_getUnixClock_zero_init_signed_offset(void)
{
    std::string b = fnBody(repo_slurp("src/loop_functions.cpp"), "unsigned long getUnixClock()", 1400);
    TEST_ASSERT_TRUE_MESSAGE(has(b, "struct tm timeinfo = {};"), "tm not zero-initialised");
    TEST_ASSERT_TRUE_MESSAGE(has(b, "timeinfo.tm_isdst = 0;"), "tm_isdst not set");
    TEST_ASSERT_TRUE_MESSAGE(has(b, "mcUtcOffsetSeconds(meshcom_settings.node_utcoff)"), "offset not via mcUtcOffsetSeconds");
    TEST_ASSERT_FALSE_MESSAGE(has(b, "(unsigned long)(meshcom_settings.node_utcoff"), "unsigned offset cast");
    // node_date_* hold local time (UTC + offset, Clock::setCurrentTime): UTC = local - offset
    TEST_ASSERT_TRUE_MESSAGE(has(b, "(long)ut - (long)ot"), "offset not subtracted");
}

void test_live08_offset_helper_signed(void)
{
    TEST_ASSERT_EQUAL_INT32(-5 * 3600, mcUtcOffsetSeconds(-5.0f));
    TEST_ASSERT_EQUAL_INT32(0, mcUtcOffsetSeconds(NAN));
}

void test_live09_clock_setdate_zero_init(void)
{
    std::string b = fnBody(repo_slurp("src/clock.cpp"), "\tstruct tm suNow", 120);
    TEST_ASSERT_TRUE_MESSAGE(has(b, "struct tm suNow = {};"), "suNow not zero-initialised");
    TEST_ASSERT_TRUE_MESSAGE(has(b, "suNow.tm_isdst = 0;"), "tm_isdst not set");
}

void test_live13_nodetype_initialised(void)
{
    std::string s = repo_slurp("src/loop_functions.cpp");
    TEST_ASSERT_TRUE_MESSAGE(has(s, "char nodetype[5] = \"\";"), "nodetype uninitialised");
}

void test_sscanf_position_sites_checked(void)
{
    std::string s = repo_slurp("src/loop_functions.cpp");
    TEST_ASSERT_FALSE_MESSAGE(has(s, "sscanf(scan_text, \"%d\", &bat);"), "bare bat sscanf");
    TEST_ASSERT_FALSE_MESSAGE(has(s, "sscanf(scan_text, \"%d\", &alt);"), "bare alt sscanf");
    TEST_ASSERT_FALSE_MESSAGE(has(s, "sscanf(scan_text, \"%lf\", &lat);"), "bare lat sscanf");
    TEST_ASSERT_FALSE_MESSAGE(has(s, "sscanf(scan_text, \"%lf\", &lon);"), "bare lon sscanf");
    TEST_ASSERT_FALSE_MESSAGE(has(s, "scanNum(scan_text, &lat);"), "bare lat scanNum");
    TEST_ASSERT_FALSE_MESSAGE(has(s, "scanNum(scan_text, &lon);"), "bare lon scanNum");
    TEST_ASSERT_TRUE_MESSAGE(has(s, "scanNum(scan_text, &dlat) == 1 && isfinite(dlat) && dlat >= -90.0 && dlat <= 90.0"), "lat check");
    TEST_ASSERT_TRUE_MESSAGE(has(s, "scanNum(scan_text, &dlon) == 1 && isfinite(dlon) && dlon >= -180.0 && dlon <= 180.0"), "lon check");
    TEST_ASSERT_TRUE_MESSAGE(has(s, "mcParseInt(scan_text, strlen(scan_text), 0, 100, &ibat)"), "bat check");
    TEST_ASSERT_TRUE_MESSAGE(has(s, "mcParseInt(scan_text, strlen(scan_text), -2000, 300000, &ialt)"), "alt check");
}

void test_parse_ranges_seam(void)
{
    int32_t v = 7;
    TEST_ASSERT_FALSE(mcParseInt("101", 3, 0, 100, &v));
    TEST_ASSERT_EQUAL_INT32(7, v);
    TEST_ASSERT_TRUE(mcParseInt("85", 2, 0, 100, &v));
    TEST_ASSERT_EQUAL_INT32(85, v);
    TEST_ASSERT_FALSE(mcParseInt("abc", 3, 0, 100, &v));
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_live08_getUnixClock_zero_init_signed_offset);
    RUN_TEST(test_live08_offset_helper_signed);
    RUN_TEST(test_live09_clock_setdate_zero_init);
    RUN_TEST(test_live13_nodetype_initialised);
    RUN_TEST(test_sscanf_position_sites_checked);
    RUN_TEST(test_parse_ranges_seam);
    return UNITY_END();
}
