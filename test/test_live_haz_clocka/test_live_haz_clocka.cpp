// LIVE-HAZ-01 W3 clock-a: LIVE-12 source pins (D2: clock valid when year >= build year).
#include <regex>
#include <string>
#include <unity.h>

#include "../support/command_source.h"
#include "../support/repo_file.h"

void setUp() {}
void tearDown() {}

// code without // and /* */ comments: a pin must not be satisfied (or hidden) by a comment
static std::string strip_comments(const std::string &s)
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
// A swap of two gates keeps the counts but changes this string. A call on a line that also validates the date
// fields (mcDtValid, the --settime / phone settime handlers) is 'd' when its polarity matches the connective
// (`!valid || ...` rejects, `valid && ...` accepts) and 'x' when it does not.
static std::string polarity(const std::string &code)
{
    std::string pol;
    const std::string key = "mcClockYearValid(";
    for (size_t pos = code.find(key); pos != std::string::npos; pos = code.find(key, pos + 1))
    {
        const bool neg = pos > 0 && code[pos - 1] == '!';
        size_t eol = code.find('\n', pos);
        if (eol == std::string::npos)
            eol = code.size();
        const std::string rest = code.substr(pos, eol - pos);
        if (rest.find("mcDtValid(") != std::string::npos)
            pol += (neg ? rest.find("||") != std::string::npos : rest.find("&&") != std::string::npos) ? 'd' : 'x';
        else
            pol += neg ? 'n' : 'p';
    }
    return pol;
}

// pol: the expected polarity string, one letter per call (see polarity()); its length is the call count
static void check_file(const char *rel, const char *pol)
{
    const std::string code = strip_comments(repo_slurp(rel));
    // a literal 20xx floor on a clock year; the upper bound "<= 2100" stays allowed
    const std::regex lit("(node_date_year|Year\\(\\)|Year|gpsData\\.year|year|tm_year\\s*\\+\\s*1900)\\s*(>=|<=|>|<)\\s*20[0-9][0-9](?![0-9])");
    for (std::sregex_iterator it(code.begin(), code.end(), lit), end; it != end; ++it)
        if (it->str(0).find("2100") == std::string::npos)
            TEST_FAIL_MESSAGE((std::string(rel) + ": literal-year clock check remains: " + it->str(0)).c_str());
    TEST_ASSERT_EQUAL_STRING_MESSAGE(pol, polarity(code).c_str(), rel);
}

void test_esp32_main() { check_file("src/esp32/esp32_main.cpp", "pppnpp"); }
void test_nrf52_main() { check_file("src/nrf52/nrf52_main.cpp", "ppppnp"); /* RTC-06 adds one year-valid gate */ }
void test_clock() { check_file("src/clock.cpp", "ppn"); /* LOG-FORMAT-01: sys.clock waits for a valid year */ }
// #1451: one gate for the GPS clock, gpsClockUsable() in gps_filter.cpp
void test_gps_functions()
{
    check_file("src/gps_functions.cpp", "");
    TEST_ASSERT_EQUAL_STRING("p", polarity(strip_comments(repo_slurp("src/gps_filter.cpp"))).c_str());
}
void test_tdeck_pro() { check_file("src/t-deck-pro/tdeck_pro.cpp", "pp"); }
void test_phone_commands() { check_file("src/phone_commands.cpp", "dd"); }
// every command file: --settime (two gates with mcDtValid) is in cmd_system.cpp, one plain gate in cmd_mesh.cpp, none elsewhere
void test_command_code()
{
    for (const char *rel : COMMAND_SOURCE_FILES)
    {
        const std::string f = rel;
        check_file(rel, f == "src/commands/cmd_system.cpp" ? "dd" : f == "src/commands/cmd_mesh.cpp" ? "p" : "");
    }
}
void test_loop_functions() { check_file("src/loop_functions.cpp", "p"); }

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_esp32_main);
    RUN_TEST(test_nrf52_main);
    RUN_TEST(test_clock);
    RUN_TEST(test_gps_functions);
    RUN_TEST(test_tdeck_pro);
    RUN_TEST(test_phone_commands);
    RUN_TEST(test_command_code);
    RUN_TEST(test_loop_functions);
    return UNITY_END();
}
