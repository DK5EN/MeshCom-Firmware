// LIVE-HAZ-01 W3 writer "clock-b": source pins for LIVE-12 (D2): no literal 20xx clock floor, build-year floor instead.
#include <unity.h>
#include <cstring>
#include <regex>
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

// code without // and /* */ comments: a pin must not be satisfied (or hidden) by a comment
static std::string stripComments(const std::string &s)
{
    std::string out;
    for (size_t i = 0; i < s.size();)
    {
        if (s.compare(i, 2, "//") == 0)
        {
            while (i < s.size() && s[i] != '\n')
                i++;
        }
        else if (s.compare(i, 2, "/*") == 0)
        {
            const size_t e = s.find("*/", i + 2);
            i = (e == std::string::npos) ? s.size() : e + 2;
        }
        else
            out += s[i++];
    }
    return out;
}

// polarity of every mcClockYearValid( call in source order: 'p' plain, 'n' negated with a directly preceding '!'.
// A swap of two gates keeps the counts but changes this string.
static std::string polarityOf(const std::string &code)
{
    std::string pol;
    const std::string key = "mcClockYearValid(";
    for (size_t p = code.find(key); p != std::string::npos; p = code.find(key, p + 1))
        pol += (p > 0 && code[p - 1] == '!') ? 'n' : 'p';
    return pol;
}

// No literal 20xx floor on a clock year (the upper bound "<= 2100" stays allowed); one mcBuildYear(__DATE__) per
// call; pol = expected polarity string, one letter per call.
static void checkFile(const char *rel, const char *pol)
{
    const std::string code = stripComments(repo_slurp(rel));
    const std::regex lit("(node_date_year|Year\\(\\)|Year|gpsData\\.year|year|tm_year\\s*\\+\\s*1900)\\s*(>=|<=|>|<)\\s*20[0-9][0-9](?![0-9])");
    for (std::sregex_iterator it(code.begin(), code.end(), lit), end; it != end; ++it)
        if (it->str(0).find("2100") == std::string::npos)
            TEST_FAIL_MESSAGE((std::string(rel) + ": literal year floor '" + it->str(0) + "'").c_str());
    TEST_ASSERT_EQUAL_STRING_MESSAGE(pol, polarityOf(code).c_str(), rel);
    TEST_ASSERT_EQUAL_INT_MESSAGE((int)strlen(pol), countOf(code, "mcBuildYear(__DATE__)"), rel);
    TEST_ASSERT_TRUE_MESSAGE(repo_slurp(rel).find("clock_valid.h\"") != std::string::npos, rel);
}

void test_fw_update_net(void) { checkFile("src/esp32/fw_update_net.cpp", "p"); }
void test_rm_au_esp32(void) { checkFile("src/esp32/rm_au_esp32.cpp", "p"); }
void test_rm_runtime(void) { checkFile("src/rm_runtime.cpp", "n"); }
void test_ui_view(void) { checkFile("src/ui_common/ui_view.cpp", "n"); }   // MHeard time of all T-Decks
void test_web_functions(void) { checkFile("src/web_functions/web_functions.cpp", "p"); }
void test_topo_ui(void)
{
    checkFile("src/topo_ui.cpp", "pnnp");
    TEST_ASSERT_TRUE(repo_slurp("src/topo_ui.cpp").find("year <= 2100") != std::string::npos);
}
void test_mh_phone(void) { checkFile("src/mh_phone.cpp", "nn"); }
void test_lora_functions(void) { checkFile("src/lora_functions.cpp", "p"); }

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
    RUN_TEST(test_ui_view);
    RUN_TEST(test_web_functions);
    RUN_TEST(test_topo_ui);
    RUN_TEST(test_mh_phone);
    RUN_TEST(test_lora_functions);
    RUN_TEST(test_fw_update_h_comment);
    RUN_TEST(test_helper_semantics);
    return UNITY_END();
}
