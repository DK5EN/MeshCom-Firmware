// LIVE-05: every mcRandomFill( call in src/ must use its bool result as a condition, and a refusal must leave.
#include <unity.h>
#include <regex>
#include <string>
#include "repo_file.h"

void setUp() {}
void tearDown() {}

// Every call site of mcRandomFill( in `src` must use the bool as a condition: `if (!mcRandomFill(`,
// `... if (mcRandomFill(...) &&`, `return mcRandomFill(` or `bool x = mcRandomFill(`. A bare statement, an
// unrelated `if (` or `= ` earlier on the line, or a mention in a comment does not count.
static std::string code_of(std::string line)
{
    const size_t c = line.find("//");
    if (c != std::string::npos)
        line.erase(c);
    return line;
}

static void check_file(const char *rel)
{
    const std::string src = repo_slurp(rel);
    const std::regex used("^\\s*(if \\(!?mcRandomFill\\(|.*\\bif \\(mcRandomFill\\([^;]*\\)\\s*&&|return mcRandomFill\\(|bool \\w+ = mcRandomFill\\()");
    const std::regex decl("\\bbool\\s+mcRandomFill\\(");
    int calls = 0;
    size_t pos = 0;
    while (pos < src.size())
    {
        size_t eol = src.find('\n', pos);
        if (eol == std::string::npos)
            eol = src.size();
        const std::string line = src.substr(pos, eol - pos);
        const std::string code = code_of(line);
        pos = eol + 1;
        if (code.find("mcRandomFill(") == std::string::npos || code.find("#include") != std::string::npos ||
            std::regex_search(code, decl))
            continue;
        calls++;
        if (!std::regex_search(code, used))
            TEST_FAIL_MESSAGE((std::string(rel) + ": mcRandomFill result not used as a condition: " + line).c_str());
    }
    TEST_ASSERT_GREATER_THAN_INT(0, calls);
}

// the refusal block: leaves the handler (return / continue) and drops the connection; an empty block would go on
// with the zero nonce
static void check_refusal(const char *rel, const char *arg)
{
    const std::string src = repo_slurp(rel);
    const size_t i = src.find(std::string("if (!mcRandomFill(") + arg);
    TEST_ASSERT_TRUE_MESSAGE(i != std::string::npos, rel);
    const size_t b = src.find('{', i);
    const size_t e = src.find('}', b);
    TEST_ASSERT_TRUE_MESSAGE(b != std::string::npos && e != std::string::npos, rel);
    const std::string body = src.substr(b, e - b);
    const bool leaves = body.find("return;") != std::string::npos || body.find("continue;") != std::string::npos;
    const bool drops = body.find("close(") != std::string::npos || body.find("kissDropClient(") != std::string::npos;
    TEST_ASSERT_TRUE_MESSAGE(leaves, (std::string(rel) + ": TRNG refusal does not leave the handler").c_str());
    TEST_ASSERT_TRUE_MESSAGE(drops, (std::string(rel) + ": TRNG refusal does not drop the connection").c_str());
}

void test_net_console()   { check_file("src/net_console.cpp"); }
void test_kiss()          { check_file("src/kiss_functions.cpp"); }
void test_applink_esp32() { check_file("src/esp32/applink_esp32.cpp"); }

void test_nonce_zero_initialised_and_refused()
{
    const std::string nc = repo_slurp("src/net_console.cpp");
    TEST_ASSERT_NOT_EQUAL(std::string::npos, nc.find("uint8_t nonce[16] = {0};"));
    check_refusal("src/net_console.cpp", "nonce");
    const std::string kf = repo_slurp("src/kiss_functions.cpp");
    TEST_ASSERT_NOT_EQUAL(std::string::npos, kf.find("memset(s_auth_nonce, 0"));
    check_refusal("src/kiss_functions.cpp", "s_auth_nonce");
    check_refusal("src/esp32/applink_esp32.cpp", "nonce");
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
