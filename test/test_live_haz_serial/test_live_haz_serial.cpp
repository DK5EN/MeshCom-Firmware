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
    TEST_ASSERT_TRUE_MESSAGE(has(s, "clock.skip src=softser"), "no reject log");
}

// a rejected stamp must not claim the soft serial as time source: the one cTimeSource write sits inside the
// braces of the if(mcParseCompactDateTime( success branch, which is followed by an else
void test_softser_time_source_only_on_success(void)
{
    std::string s = repo_slurp("src/softser_functions.cpp");
    const size_t parse = at(s, "if(mcParseCompactDateTime(");
    const size_t open = s.find('{', parse);
    const size_t close = s.find('}', open);
    TEST_ASSERT_TRUE_MESSAGE(open != std::string::npos && close != std::string::npos, "no success block");
    TEST_ASSERT_TRUE_MESSAGE(has(s.substr(open, close - open), "snprintf(cTimeSource"), "cTimeSource not set in the success branch");
    size_t n = 0;
    for (size_t p = s.find("snprintf(cTimeSource"); p != std::string::npos; p = s.find("snprintf(cTimeSource", p + 1))
        n++;
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(1, (uint32_t)n, "cTimeSource written outside the success branch");
    const size_t nx = s.find_first_not_of(" \t\r\n", close + 1);
    TEST_ASSERT_TRUE_MESSAGE(nx != std::string::npos && s.compare(nx, 4, "else") == 0, "no else (reject) after the success branch");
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
    // LIVE-FU-03: the bounded line buffer moved into the non-blocking state machine in the header
    std::string h = repo_slurp("src/softser_functions.h");
    TEST_ASSERT_FALSE_MESSAGE(has(s, "String tmp_data"), "unbounded String tmp_data still present");
    TEST_ASSERT_TRUE_MESSAGE(has(s, "softserRecvPoll("), "reader does not use the bounded receive state machine");
    TEST_ASSERT_TRUE_MESSAGE(has(h, "softserRxReset("), "state machine does not reset the bounded buffer");
    TEST_ASSERT_TRUE_MESSAGE(has(h, "softserRxPush("), "state machine does not push into the bounded buffer");
    TEST_ASSERT_TRUE_MESSAGE(has(s, "dropped"), "overflow is not reported");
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
