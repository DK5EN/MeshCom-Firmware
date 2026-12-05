// LIVE-HAZ-01 W2 (serial): source pins for LIVE-01, LIVE-02, LIVE-07.
// Parser and buffer behaviour are covered by native_num_parse / native_softser_rx.
#include <unity.h>
#include <string>
#include "../support/repo_file.h"

void setUp(void) {}
void tearDown(void) {}

static bool has(const std::string &s, const char *n) { return s.find(n) != std::string::npos; }

static size_t at(const std::string &s, const char *n)
{
    size_t p = s.find(n);
    TEST_ASSERT_TRUE_MESSAGE(p != std::string::npos, n);
    return p;
}

void test_softser_stamp_uses_checked_parser(void)
{
    std::string s = repo_slurp("src/softser_functions.cpp");
    TEST_ASSERT_FALSE_MESSAGE(has(s, "sscanf"), "sscanf still in softser_functions.cpp");
    size_t parse = at(s, "mcParseCompactDateTime(");
    size_t set = at(s, "MyClock.setCurrentTime(");
    TEST_ASSERT_TRUE_MESSAGE(parse < set, "setCurrentTime before the parse");
    // the call sits inside the success branch: "if(mcParse...)" directly precedes it
    TEST_ASSERT_TRUE_MESSAGE(s.compare(parse - 3, 3, "if(") == 0, "parse result is not an if condition");
    TEST_ASSERT_TRUE_MESSAGE(!has(s.substr(parse, set - parse), "else"), "setCurrentTime not in the success branch");
    TEST_ASSERT_TRUE_MESSAGE(has(s, "reject"), "no reject log");
}

// a rejected stamp must not claim the soft serial as time source
void test_softser_time_source_only_on_success(void)
{
    std::string s = repo_slurp("src/softser_functions.cpp");
    size_t parse = at(s, "mcParseCompactDateTime(");
    size_t els = s.find("else", parse);
    size_t src = at(s, "snprintf(cTimeSource");
    TEST_ASSERT_TRUE_MESSAGE(els != std::string::npos && src < els, "cTimeSource set outside the success branch");
}

void test_rtc_set_uses_checked_parser(void)
{
    std::string s = repo_slurp("src/rtc_functions.cpp");
    TEST_ASSERT_FALSE_MESSAGE(has(s, "sscanf"), "sscanf still in rtc_functions.cpp");
    size_t parse = at(s, "mcParseDotDateTime(");
    size_t adj = at(s, "rtc.adjust(DateTime(dt.y");
    TEST_ASSERT_TRUE_MESSAGE(parse < adj, "rtc.adjust before the parse");
    TEST_ASSERT_TRUE_MESSAGE(has(s.substr(parse, adj - parse), "return"), "no early return on failure");
    TEST_ASSERT_TRUE_MESSAGE(has(s, "mcTrimSpan("), "argument not trimmed");
}

void test_softser_reader_is_bounded(void)
{
    std::string s = repo_slurp("src/softser_functions.cpp");
    TEST_ASSERT_FALSE_MESSAGE(has(s, "String tmp_data"), "unbounded String tmp_data still present");
    TEST_ASSERT_TRUE(has(s, "softserRxReset("));
    TEST_ASSERT_TRUE(has(s, "softserRxPush("));
    TEST_ASSERT_TRUE(has(s, "dropped"));
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_softser_stamp_uses_checked_parser);
    RUN_TEST(test_softser_time_source_only_on_success);
    RUN_TEST(test_rtc_set_uses_checked_parser);
    RUN_TEST(test_softser_reader_is_bounded);
    return UNITY_END();
}
