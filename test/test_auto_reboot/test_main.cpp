// P-0423: src/auto_reboot.h (announce-once plan, seconds left) and source pins on the console command handler.
#include <string>
#include <unity.h>
#include "auto_reboot.h"
#include "../support/repo_file.h"
#include "../support/command_source.h"

void setUp(void) {}
void tearDown(void) {}

static void test_fresh_arm_announces(void)
{
    AutoRebootPlan p = autoRebootPlan(0, 1000, 15000);
    TEST_ASSERT_EQUAL_UINT32(16000u, p.at_ms);
    TEST_ASSERT_TRUE(p.announce);
}

static void test_second_arm_same_line_is_silent(void)
{
    AutoRebootPlan a = autoRebootPlan(0, 1000, 15000);
    AutoRebootPlan b = autoRebootPlan(a.at_ms, 1005, 15000);
    TEST_ASSERT_FALSE(b.announce);
    TEST_ASSERT_EQUAL_UINT32(16005u, b.at_ms);   // last one wins
}

static void test_later_arm_announces(void)
{
    AutoRebootPlan a = autoRebootPlan(0, 1000, 15000);
    AutoRebootPlan b = autoRebootPlan(a.at_ms, 4000, 15000);
    TEST_ASSERT_TRUE(b.announce);
}

static void test_wrap(void)
{
    AutoRebootPlan a = autoRebootPlan(0, 0xFFFFFFF0u, 15000);
    TEST_ASSERT_EQUAL_UINT32(0xFFFFFFF0u + 15000u, a.at_ms);
    TEST_ASSERT_TRUE(a.announce);
    AutoRebootPlan b = autoRebootPlan(a.at_ms, 0xFFFFFFF5u, 15000);
    TEST_ASSERT_FALSE(b.announce);
    AutoRebootPlan c = autoRebootPlan(a.at_ms, 0x00000FF0u, 15000);
    TEST_ASSERT_TRUE(c.announce);
}

static void test_at_never_zero(void)
{
    AutoRebootPlan p = autoRebootPlan(0, 0xFFFFFFFFu - 4999u, 5000);
    TEST_ASSERT_EQUAL_UINT32(1u, p.at_ms);
    p = autoRebootPlan(0, 0, 0);
    TEST_ASSERT_EQUAL_UINT32(1u, p.at_ms);
}

static void test_seconds_left(void)
{
    TEST_ASSERT_EQUAL_UINT32(0u, autoRebootSecondsLeft(0, 5000));
    TEST_ASSERT_EQUAL_UINT32(15u, autoRebootSecondsLeft(16000, 1000));
    TEST_ASSERT_EQUAL_UINT32(15u, autoRebootSecondsLeft(16000, 1001));   // rounds up
    TEST_ASSERT_EQUAL_UINT32(1u, autoRebootSecondsLeft(16000, 15999));
    TEST_ASSERT_EQUAL_UINT32(0u, autoRebootSecondsLeft(16000, 16000));   // due
    TEST_ASSERT_EQUAL_UINT32(0u, autoRebootSecondsLeft(16000, 20000));   // overdue
}

static void test_seconds_left_wrap(void)
{
    const uint32_t at = 0xFFFFFFF0u + 5000u;
    TEST_ASSERT_EQUAL_UINT32(5u, autoRebootSecondsLeft(at, 0xFFFFFFF0u));
    TEST_ASSERT_EQUAL_UINT32(0u, autoRebootSecondsLeft(at, at + 10));
}

// --setcall NEW --setctry EU8: the silent 15 s arm of --setcall must not swallow the --setctry text.
static void test_silent_arm_does_not_swallow_announced_one(void)
{
    uint32_t deadline = 0, announced = 0;
    TEST_ASSERT_FALSE(autoRebootArm(&deadline, &announced, 1000, 15000, false));
    TEST_ASSERT_EQUAL_UINT32(16000u, deadline);
    TEST_ASSERT_TRUE(autoRebootArm(&deadline, &announced, 1003, 15000, true));
    TEST_ASSERT_EQUAL_UINT32(16003u, deadline);
    // --setssid X --setpwd Y: the second announced arm on the same line stays silent
    TEST_ASSERT_FALSE(autoRebootArm(&deadline, &announced, 1006, 15000, true));
    TEST_ASSERT_EQUAL_UINT32(16006u, deadline);
    // a new command 4 s later announces again
    TEST_ASSERT_TRUE(autoRebootArm(&deadline, &announced, 5000, 15000, true));
}

static size_t count_all(const std::string &s, const char *needle)
{
    size_t n = 0, pos = 0;
    while ((pos = s.find(needle, pos)) != std::string::npos) { n++; pos += 1; }
    return n;
}

static void test_source_pins(void)
{
    const std::string src = command_source();
    // (a) raw writes of rebootAuto: its definition, the arming glue and one cancel (spaces optional)
    size_t arms = 0;
    for (size_t pos = src.find("rebootAuto"); pos != std::string::npos; pos = src.find("rebootAuto", pos + 1))
    {
        size_t q = pos + 10;
        while (q < src.size() && src[q] == ' ') q++;
        if (q + 1 < src.size() && src[q] == '=' && src[q + 1] != '=')
            arms++;
    }
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(3, arms, "rebootAuto written outside the definition, the armAutoReboot glue and the cancel");
    // the cancel: a refused network address must not be booted with (cmd_network.cpp)
    TEST_ASSERT_EQUAL_UINT32(1, count_all(src, " rebootAuto = 0;") - count_all(src, "unsigned long rebootAuto = 0;"));
    TEST_ASSERT_TRUE(src.find("unsigned long rebootAuto = 0;") != std::string::npos);
    TEST_ASSERT_TRUE(src.find("rebootAuto = deadline;") != std::string::npos);
    // per-site delays and announce flags (P-0423 operator decision: --wifiap on stays 5 s, now says 5)
    TEST_ASSERT_EQUAL_UINT32(5, count_all(src, "armAutoReboot(15000, true)"));
    TEST_ASSERT_EQUAL_UINT32(1, count_all(src, "armAutoReboot(15000, false)"));
    TEST_ASSERT_EQUAL_UINT32(7, count_all(src, "armAutoReboot(5000, true)"));
    TEST_ASSERT_EQUAL_UINT32(1, count_all(src, "armAutoReboot(60000, false)"));   // incomplete fixed IP
    // --cleanflash: the loop must run on until the restart, it sends the warning to the phone
    const std::string wipe = command_handler("cleanflash");
    TEST_ASSERT_TRUE(wipe.find("armAutoReboot(5000, true)") != std::string::npos);
    TEST_ASSERT_TRUE(wipe.find("delay(") == std::string::npos);
    TEST_ASSERT_EQUAL_UINT32(6, count_all(src, "armAutoReboot(5000, false)"));
    TEST_ASSERT_EQUAL_UINT32(1, count_all(src, "armAutoReboot(2000, false)"));
    const std::string ap = command_handler("wifiap on");
    const size_t apArm = ap.find("armAutoReboot(");
    TEST_ASSERT_TRUE(apArm != std::string::npos);
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, ap.compare(apArm, 30, "armAutoReboot(5000, true); // "), "--wifiap on must arm 5 s and say so");
    // (b) no hardcoded delay texts
    TEST_ASSERT_EQUAL_UINT32(0, count_all(src, "Reboot after 15 sec."));
    TEST_ASSERT_EQUAL_UINT32(0, count_all(src, "Reboot after 5 sec."));
    // (c) --info shows a pending reboot
    TEST_ASSERT_TRUE(src.find("REBOOT pending in") != std::string::npos);
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_fresh_arm_announces);
    RUN_TEST(test_second_arm_same_line_is_silent);
    RUN_TEST(test_later_arm_announces);
    RUN_TEST(test_wrap);
    RUN_TEST(test_at_never_zero);
    RUN_TEST(test_seconds_left);
    RUN_TEST(test_seconds_left_wrap);
    RUN_TEST(test_silent_arm_does_not_swallow_announced_one);
    RUN_TEST(test_source_pins);
    return UNITY_END();
}
