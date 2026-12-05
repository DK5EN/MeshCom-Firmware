// LIVE-HAZ-01 W4 (D6), writer aprs: source pins for src/aprs_functions.cpp. The behaviour cases live in
// test/test_aprs_decode (native_aprs compiles aprs_functions.cpp; this env does not).
#include <unity.h>
#include <string>
#include "repo_file.h"

void setUp(void) {}
void tearDown(void) {}

// Every sscanf( call must have its result used: compared, assigned, or returned.
static void test_kein_sscanf_ergebnis_verworfen(void)
{
    const std::string src = repo_slurp("src/aprs_functions.cpp");
    size_t pos = 0, n = 0;
    while ((pos = src.find("sscanf(", pos)) != std::string::npos)
    {
        size_t ls = src.rfind('\n', pos);
        ls = (ls == std::string::npos) ? 0 : ls + 1;
        const std::string prefix = src.substr(ls, pos - ls);
        const bool comment = prefix.find("//") != std::string::npos;
        if (!comment)
        {
            n++;
            const bool used = prefix.find('=') != std::string::npos || prefix.find("if") != std::string::npos ||
                              prefix.find("return") != std::string::npos || prefix.find('(') != std::string::npos;
            TEST_ASSERT_TRUE_MESSAGE(used, src.substr(ls, 100).c_str());
        }
        pos += 7;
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
