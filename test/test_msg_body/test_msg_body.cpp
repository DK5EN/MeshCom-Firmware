#include <unity.h>
#include <string.h>
#include <string>
#include "msg_body.h"
#include "../support/repo_file.h"

static std::string vis(const char *s)
{
    return std::string(s, msg_body_visible_len(s, strlen(s)));
}
void setUp() {}
void tearDown() {}

void test_typed_brace() { TEST_ASSERT_EQUAL_STRING("{abc", vis("{abc").c_str()); TEST_ASSERT_EQUAL_STRING("a {abc", vis("a {abc").c_str()); }
void test_marker() { TEST_ASSERT_EQUAL_STRING("hello", vis("hello{123").c_str()); }
void test_braces_in_text() { TEST_ASSERT_EQUAL_STRING("Code {x} test", vis("Code {x} test").c_str()); }
void test_text_braces_then_marker() { TEST_ASSERT_EQUAL_STRING("a{b}c", vis("a{b}c{42").c_str()); }
void test_leading_tag() { TEST_ASSERT_EQUAL_STRING("{CET}2026-11-02", vis("{CET}2026-11-02").c_str()); }
void test_leading_tag_marker() { TEST_ASSERT_EQUAL_STRING("{ping}x", vis("{ping}x{007").c_str()); }
void test_utf8() { TEST_ASSERT_EQUAL_STRING("Zażółć", vis("Zażółć{7").c_str()); }
void test_empty() { TEST_ASSERT_EQUAL_STRING("", vis("").c_str()); }
void test_lone_brace() { TEST_ASSERT_EQUAL_STRING("{", vis("{").c_str()); }
void test_no_digits() { TEST_ASSERT_EQUAL_STRING("x{", vis("x{").c_str()); }
void test_five_digits() { TEST_ASSERT_EQUAL_STRING("x", vis("x{12345").c_str()); }
void test_too_many_digits() { TEST_ASSERT_EQUAL_STRING("x{123456", vis("x{123456").c_str()); }
// Trade-off, same rule as the PN parser (pnPayloadIsPn): a user text ending in "{" + 1..5 digits
// reads as an ACK marker and is hidden. The old code cut everything after the first '{'.
void test_year_reads_as_marker() { TEST_ASSERT_EQUAL_STRING("Meeting ", vis("Meeting {2026").c_str()); }
void test_brace_digits_only() { TEST_ASSERT_EQUAL_STRING("{12", vis("{12").c_str()); }

static size_t count(const std::string &s, const char *what)
{
    size_t n = 0;
    for (size_t at = s.find(what); at != std::string::npos; at = s.find(what, at + 1))
        n++;
    return n;
}

// sendDisplayText() strips the marker once, ahead of the board branches, and no branch reads the raw payload
void test_display_text_strips_once()
{
    const std::string src = repo_slurp("src/loop_functions.cpp");
    const size_t from = src.find("void sendDisplayText(");
    const size_t to = src.find("void init_loop_function()");
    TEST_ASSERT_TRUE(from != std::string::npos && to != std::string::npos && from < to);
    const std::string body = src.substr(from, to - from);

    const size_t strip = body.find("displayPayload(aprsmsg)");
    TEST_ASSERT_TRUE(strip != std::string::npos);
    TEST_ASSERT_EQUAL_UINT(1, count(body, "displayPayload("));
    const size_t firstBoard = body.find("#ifdef BOARD_T5_EPAPER\n\n        int cursor_x");
    TEST_ASSERT_TRUE(firstBoard != std::string::npos && strip < firstBoard);
    TEST_ASSERT_EQUAL_UINT(0, count(body, "foldForDisplay(aprsmsg.msg_payload"));
    TEST_ASSERT_EQUAL_UINT(0, count(body, "text_fold(aprsmsg.msg_payload"));
    TEST_ASSERT_EQUAL_UINT(0, count(body, "gfx_utf8_to_font(aprsmsg.msg_payload"));
    // own message on the T-Deck Pro
    TEST_ASSERT_TRUE(src.find("TDeck_pro_lora_disp(strCall, foldForDisplay(displayPayload(aprsmsg)") != std::string::npos);
    // the DM list of the T114 takes the frame itself
    const std::string t114 = repo_slurp("src/nrf52/t114_dm_list.cpp");
    TEST_ASSERT_TRUE(t114.find("text_fold(aprsmsg.msg_payload, msg_body_visible_len(aprsmsg.msg_payload,") != std::string::npos);
}

int main()
{
    UNITY_BEGIN();
    RUN_TEST(test_typed_brace);
    RUN_TEST(test_display_text_strips_once);
    RUN_TEST(test_marker);
    RUN_TEST(test_braces_in_text);
    RUN_TEST(test_text_braces_then_marker);
    RUN_TEST(test_leading_tag);
    RUN_TEST(test_leading_tag_marker);
    RUN_TEST(test_utf8);
    RUN_TEST(test_empty);
    RUN_TEST(test_lone_brace);
    RUN_TEST(test_no_digits);
    RUN_TEST(test_five_digits);
    RUN_TEST(test_too_many_digits);
    RUN_TEST(test_year_reads_as_marker);
    RUN_TEST(test_brace_digits_only);
    return UNITY_END();
}
