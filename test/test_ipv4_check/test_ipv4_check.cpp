// The IPv4 setting check (src/ipv4_check.h).
//
//   pio test -e native_ipv4_check

#include <unity.h>

#include "ipv4_check.h"

void setUp(void) {}
void tearDown(void) {}

static void expectSetting(const char *const *values, unsigned n, bool ok)
{
    for (unsigned i = 0; i < n; ++i)
        TEST_ASSERT_EQUAL_MESSAGE(ok, ipv4SettingOk(values[i]), values[i]);
}

static void test_clear_values_and_addresses_pass()
{
    // "none" is what the phone app sends to reset a fixed address
    static const char *const good[] = {"", "none", "NONE", "None", "0.0.0.0", "255.255.255.255",
                                       "192.168.1.50", "10.0.0.1", "192.168.001.010"};
    expectSetting(good, sizeof(good) / sizeof(good[0]), true);
}

static void test_everything_else_is_refused()
{
    static const char *const bad[] = {
        "192.168.1.500", "999.1.1.1", "256.0.0.1", "192.168.1", "192.168.1.", "192.168..1",
        ".168.1.1", "1.2.3.4.5", "1.2.3.4.", "abc", "non", "nonee", "n", "pool.ntp.org",
        "192.168.1.a", "-1.2.3.4", "+1.2.3.4", "0001.2.3.4", "1.2.3.0004", " 192.168.1.1",
        "192.168.1.1 ", "192.168.1.1\r", "192.168.1.1\n", "192. 168.1.1", "192,168,1,1",
        "::1", " ", "none "};
    expectSetting(bad, sizeof(bad) / sizeof(bad[0]), false);
    TEST_ASSERT_FALSE(ipv4SettingOk(nullptr));
}

static void test_mask_must_be_contiguous()
{
    static const char *const good[] = {"", "none", "0.0.0.0", "128.0.0.0", "255.0.0.0", "255.255.240.0",
                                       "255.255.255.0", "255.255.255.252", "255.255.255.255"};
    static const char *const bad[] = {"255.0.255.0", "0.255.255.255", "255.255.255.1", "192.168.1.1",
                                      "0.0.0.1", "255.255.255", "255.255.255.0 ", "abc"};

    for (const char *s : good)
        TEST_ASSERT_TRUE_MESSAGE(ipv4MaskOk(s), s);
    for (const char *s : bad)
        TEST_ASSERT_FALSE_MESSAGE(ipv4MaskOk(s), s);
    TEST_ASSERT_FALSE(ipv4MaskOk(nullptr));
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_clear_values_and_addresses_pass);
    RUN_TEST(test_everything_else_is_refused);
    RUN_TEST(test_mask_must_be_contiguous);
    return UNITY_END();
}
