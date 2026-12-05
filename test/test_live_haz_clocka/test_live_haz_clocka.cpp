// LIVE-HAZ-01 W3 clock-a: LIVE-12 source pins (D2: clock valid when year >= build year).
#include <regex>
#include <string>
#include <unity.h>

#include "../support/repo_file.h"

void setUp() {}
void tearDown() {}

static size_t count_of(const std::string &s, const char *needle)
{
    size_t n = 0, pos = 0;
    const std::string nd(needle);
    while ((pos = s.find(nd, pos)) != std::string::npos)
    {
        n++;
        pos += nd.size();
    }
    return n;
}

// expected_neg: how many of the calls are negated (the old "<=" / "<" gates); pins the polarity of each conversion
static void check_file(const char *rel, size_t expected_calls, size_t expected_neg = 0)
{
    const std::string src = repo_slurp(rel);
    const std::regex lit("(node_date_year|Year\\(\\)|Year|gpsData\\.year|year|tm_year \\+ 1900)\\s*(>=|<=|>|<)\\s*20\\d\\d");
    std::smatch m;
    if (std::regex_search(src, m, lit))
        TEST_FAIL_MESSAGE((std::string(rel) + ": literal-year clock check remains: " + m.str(0)).c_str());
    TEST_ASSERT_EQUAL_UINT32_MESSAGE((uint32_t)expected_calls, (uint32_t)count_of(src, "mcClockYearValid("), rel);
    TEST_ASSERT_EQUAL_UINT32_MESSAGE((uint32_t)expected_neg, (uint32_t)count_of(src, "!mcClockYearValid("), rel);
}

void test_esp32_main() { check_file("src/esp32/esp32_main.cpp", 6, 1); }
void test_nrf52_main() { check_file("src/nrf52/nrf52_main.cpp", 5, 1); }
void test_clock() { check_file("src/clock.cpp", 2, 1); }
void test_gps_functions() { check_file("src/gps_functions.cpp", 3); }
void test_tdeck_pro() { check_file("src/t-deck-pro/tdeck_pro.cpp", 1); }
void test_phone_commands() { check_file("src/phone_commands.cpp", 1); }
void test_command_functions() { check_file("src/command_functions.cpp", 2); }
void test_loop_functions() { check_file("src/loop_functions.cpp", 1); }

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_esp32_main);
    RUN_TEST(test_nrf52_main);
    RUN_TEST(test_clock);
    RUN_TEST(test_gps_functions);
    RUN_TEST(test_tdeck_pro);
    RUN_TEST(test_phone_commands);
    RUN_TEST(test_command_functions);
    RUN_TEST(test_loop_functions);
    return UNITY_END();
}
