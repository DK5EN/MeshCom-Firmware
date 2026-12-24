// POSINFO-NEXT-01: clamped NEXT countdown (src/posinfo_next.h), six display sites.
//   pio test -e native -f test_posinfo_next
#include <unity.h>
#include "../support/repo_file.h"
#include "../support/command_source.h"
#include <stdint.h>
#include <fstream>
#include <sstream>
#include <string>

#include <posinfo_next.h>

void setUp(void) {}
void tearDown(void) {}

static void test_overdue_by_one_ms_is_zero(void)
{
    TEST_ASSERT_EQUAL_INT(0, posinfoNextSeconds(120001, 100000, 20));
}

static void test_overdue_30s_window_is_zero(void)
{
    TEST_ASSERT_EQUAL_INT(0, posinfoNextSeconds(150000, 100000, 20));
}

static void test_normal_countdown(void)
{
    TEST_ASSERT_EQUAL_INT(15, posinfoNextSeconds(105000, 100000, 20));
    TEST_ASSERT_EQUAL_INT(0, posinfoNextSeconds(120000, 100000, 20));
    TEST_ASSERT_EQUAL_INT(1800, posinfoNextSeconds(100000, 100000, 1800));
}

static void test_millis_rollover(void)
{
    TEST_ASSERT_EQUAL_INT(18, posinfoNextSeconds(1000, 0xFFFFFF00u, 20));
    TEST_ASSERT_EQUAL_INT(0, posinfoNextSeconds(20000, 0xFFFFFF00u, 20));
}

static std::string slurp(const char *rel)
{
    return repo_slurp(rel);
}

static void test_all_sites_use_the_helper(void)
{
    // ui_view.cpp has the text of all T-Decks; their screens must not count themselves
    const struct { const char *rel; bool uses; } files[] = {
        {"src/web_functions/web_functions.cpp", true}, {"src/loop_functions.cpp", true}, {"src/ui_common/ui_view.cpp", true},
        {"src/t-deck/lv_obj_functions.cpp", false}, {"src/t-deck-pro/ui_deckpro.cpp", false}};
    for (const auto &f : files) {
        const char *rel = f.rel;
        std::string s = slurp(rel);
        TEST_ASSERT_TRUE_MESSAGE((s.find("posinfoNextSeconds(") != std::string::npos) == f.uses, rel);
        TEST_ASSERT_TRUE_MESSAGE(s.find("posinfo_interval * 1000)) - millis()") == std::string::npos, rel);
        TEST_ASSERT_TRUE_MESSAGE(s.find("posinfo_interval*1000)) - millis()") == std::string::npos, rel);
        TEST_ASSERT_TRUE_MESSAGE(s.find("- (int)posinfo_timer)") == std::string::npos, rel);
    }
    // no command file does the old arithmetic itself
    for (const char *rel : COMMAND_SOURCE_FILES) {
        std::string s = slurp(rel);
        TEST_ASSERT_TRUE_MESSAGE(s.find("posinfo_interval * 1000)) - millis()") == std::string::npos, rel);
        TEST_ASSERT_TRUE_MESSAGE(s.find("posinfo_interval*1000)) - millis()") == std::string::npos, rel);
        TEST_ASSERT_TRUE_MESSAGE(s.find("- (int)posinfo_timer)") == std::string::npos, rel);
    }
    // the command code carries two sites (--pos and JSON NEXT)
    std::string c = command_source();
    size_t n = 0, p = 0;
    while ((p = c.find("posinfoNextSeconds(", p)) != std::string::npos) { n++; p++; }
    TEST_ASSERT_EQUAL_UINT_MESSAGE(2, n, "command code NEXT sites");
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_overdue_by_one_ms_is_zero);
    RUN_TEST(test_overdue_30s_window_is_zero);
    RUN_TEST(test_normal_countdown);
    RUN_TEST(test_millis_rollover);
    RUN_TEST(test_all_sites_use_the_helper);
    return UNITY_END();
}
