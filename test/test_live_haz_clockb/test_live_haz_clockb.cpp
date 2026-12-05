// LIVE-HAZ-01 W3 writer "clock-b": source pins for LIVE-12 (D2): no literal 20xx clock floor, build-year floor instead.
#include <unity.h>
#include <string>
#include "repo_file.h"
#include "clock_valid.h"

void setUp(void) {}
void tearDown(void) {}

static int countOf(const std::string &s, const char *n)
{
    int c = 0;
    for (size_t p = s.find(n); p != std::string::npos; p = s.find(n, p + 1))
        c++;
    return c;
}

// A clock-year comparison against a literal 20xx floor (upper bound "<= 2100" stays allowed).
// expectedNeg: how many of the calls are negated (the old "<" gates); pins the polarity of each conversion
static void checkFile(const char *rel, int expected, int expectedNeg = 0)
{
    std::string s = repo_slurp(rel);
    static const char *const bad[] = {"year > 20", "year >= 20", "year < 20", "1900 < 20", "1900 >= 20", "1900 > 20"};
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++)
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, countOf(s, bad[i]), (std::string(rel) + ": literal year floor '" + bad[i] + "'").c_str());
    TEST_ASSERT_EQUAL_INT_MESSAGE(expected, countOf(s, "mcClockYearValid("), rel);
    TEST_ASSERT_EQUAL_INT_MESSAGE(expected, countOf(s, "mcBuildYear(__DATE__)"), rel);
    TEST_ASSERT_EQUAL_INT_MESSAGE(expectedNeg, countOf(s, "!mcClockYearValid("), rel);
    TEST_ASSERT_TRUE_MESSAGE(s.find("clock_valid.h\"") != std::string::npos, rel);
}

void test_fw_update_net(void) { checkFile("src/esp32/fw_update_net.cpp", 1); }
void test_rm_au_esp32(void) { checkFile("src/esp32/rm_au_esp32.cpp", 1); }
void test_rm_runtime(void) { checkFile("src/rm_runtime.cpp", 1, 1); }
void test_ui_deckpro(void) { checkFile("src/t-deck-pro/ui_deckpro.cpp", 1); }
void test_web_functions(void) { checkFile("src/web_functions/web_functions.cpp", 1); }
void test_topo_ui(void)
{
    checkFile("src/topo_ui.cpp", 4, 2);
    TEST_ASSERT_TRUE(repo_slurp("src/topo_ui.cpp").find("year <= 2100") != std::string::npos);
}
void test_mh_phone(void) { checkFile("src/mh_phone.cpp", 2, 2); }
void test_lora_functions(void) { checkFile("src/lora_functions.cpp", 1); }

void test_fw_update_h_comment(void)
{
    std::string s = repo_slurp("src/fw_update.h");
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, countOf(s, "node_date_year > 2023"), "stale threshold comment");
}

void test_helper_semantics(void)
{
    TEST_ASSERT_TRUE(mcClockYearValid(2026, 2026));
    TEST_ASSERT_FALSE(mcClockYearValid(2025, 2026));
    TEST_ASSERT_TRUE(mcClockYearValid(2024, 0));
    TEST_ASSERT_TRUE(mcBuildYear(__DATE__) >= 2026);
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_fw_update_net);
    RUN_TEST(test_rm_au_esp32);
    RUN_TEST(test_rm_runtime);
    RUN_TEST(test_ui_deckpro);
    RUN_TEST(test_web_functions);
    RUN_TEST(test_topo_ui);
    RUN_TEST(test_mh_phone);
    RUN_TEST(test_lora_functions);
    RUN_TEST(test_fw_update_h_comment);
    RUN_TEST(test_helper_semantics);
    return UNITY_END();
}
