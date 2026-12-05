// LIVE-05: every mcRandomFill( call in src/ must use its bool result.
#include <unity.h>
#include <string>
#include "repo_file.h"

void setUp() {}
void tearDown() {}

// Every call site of mcRandomFill( in `src` must sit in `if (!mcRandomFill(` or `&& mcRandomFill(`
// or an assignment/return; a bare statement call discards the result.
static void check_file(const char *rel)
{
    const std::string src = repo_slurp(rel);
    const std::string key = "mcRandomFill(";
    int calls = 0;
    for (size_t pos = src.find(key); pos != std::string::npos; pos = src.find(key, pos + 1))
    {
        size_t ls = src.rfind('\n', pos);
        ls = (ls == std::string::npos) ? 0 : ls + 1;
        const std::string pre = src.substr(ls, pos - ls);
        if (pre.find("//") != std::string::npos) continue;           // comment
        if (pre.find("#include") != std::string::npos) continue;
        calls++;
        const bool used = pre.find("if (") != std::string::npos || pre.find("&&") != std::string::npos ||
                          pre.find("= ") != std::string::npos || pre.find("return ") != std::string::npos;
        if (!used) TEST_FAIL_MESSAGE((std::string(rel) + ": mcRandomFill result ignored: " + src.substr(ls, src.find('\n', pos) - ls)).c_str());
    }
    TEST_ASSERT_GREATER_THAN_INT(0, calls);
}

void test_net_console()   { check_file("src/net_console.cpp"); }
void test_kiss()          { check_file("src/kiss_functions.cpp"); }
void test_applink_esp32() { check_file("src/esp32/applink_esp32.cpp"); }

void test_nonce_zero_initialised_and_refused()
{
    const std::string nc = repo_slurp("src/net_console.cpp");
    TEST_ASSERT_NOT_EQUAL(std::string::npos, nc.find("uint8_t nonce[16] = {0};"));
    TEST_ASSERT_NOT_EQUAL(std::string::npos, nc.find("if (!mcRandomFill(nonce"));
    const std::string kf = repo_slurp("src/kiss_functions.cpp");
    TEST_ASSERT_NOT_EQUAL(std::string::npos, kf.find("memset(s_auth_nonce, 0"));
    TEST_ASSERT_NOT_EQUAL(std::string::npos, kf.find("if (!mcRandomFill(s_auth_nonce"));
}

int main()
{
    UNITY_BEGIN();
    RUN_TEST(test_net_console);
    RUN_TEST(test_kiss);
    RUN_TEST(test_applink_esp32);
    RUN_TEST(test_nonce_zero_initialised_and_refused);
    return UNITY_END();
}
