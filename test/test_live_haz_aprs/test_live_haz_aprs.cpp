// LIVE-HAZ-01 W4 (D6), writer aprs: source pins for src/aprs_functions.cpp. The behaviour cases live in
// test/test_aprs_decode (native_aprs compiles aprs_functions.cpp; this env does not).
#include <unity.h>
#include <regex>
#include <string>
#include "repo_file.h"

void setUp(void) {}
void tearDown(void) {}

// Every sscanf( call must be the condition `if (sscanf(...) == 1/!= 1`, line by line without // comments, and not
// behind a (void) cast: a stored, discarded or merely nearby result does not count.
static void test_kein_sscanf_ergebnis_verworfen(void)
{
    const std::string src = repo_slurp("src/aprs_functions.cpp");
    const std::regex used("\\bif\\s*\\(\\s*sscanf\\([^;]*\\)\\s*(==|!=)\\s*1\\b");
    size_t pos = 0, n = 0;
    while (pos < src.size())
    {
        size_t eol = src.find('\n', pos);
        if (eol == std::string::npos)
            eol = src.size();
        std::string code = src.substr(pos, eol - pos);
        pos = eol + 1;
        const size_t c = code.find("//");
        if (c != std::string::npos)
            code.erase(c);
        if (code.find("sscanf(") == std::string::npos)
            continue;
        n++;
        TEST_ASSERT_TRUE_MESSAGE(std::regex_search(code, used) && code.find("(void)") == std::string::npos, code.c_str());
    }
    TEST_ASSERT_TRUE(n >= 1);
}

int main(int argc, char **argv)
{
    (void)argc; (void)argv;
    UNITY_BEGIN();
    RUN_TEST(test_kein_sscanf_ergebnis_verworfen);
    return UNITY_END();
}
