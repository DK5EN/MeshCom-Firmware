// SENS-06: CCS811 driver must never block the main loop (src/mcu811_poll.h, src/mcu811.cpp).
#include <unity.h>
#include "../support/repo_file.h"
#include <cstdint>
#include <string>

#include "mcu811_poll.h"

void setUp(void) {}
void tearDown(void) {}

static void test_never_available_waits_then_gives_up(void)
{
    TEST_ASSERT_EQUAL_INT(MCU811_POLL_WAIT, mcu811PollReady(1000, 1000, false));
    TEST_ASSERT_EQUAL_INT(MCU811_POLL_WAIT, mcu811PollReady(1000, 6000, false));
    TEST_ASSERT_EQUAL_INT(MCU811_POLL_GIVE_UP, mcu811PollReady(1000, 6001, false));
}

static void test_available_is_ready_even_after_deadline(void)
{
    TEST_ASSERT_EQUAL_INT(MCU811_POLL_READY, mcu811PollReady(0, 0, true));
    TEST_ASSERT_EQUAL_INT(MCU811_POLL_READY, mcu811PollReady(0, 60000, true));
}

static void test_millis_wrap(void)
{
    TEST_ASSERT_EQUAL_INT(MCU811_POLL_WAIT, mcu811PollReady(0xFFFFFF00u, 100, false));
    TEST_ASSERT_EQUAL_INT(MCU811_POLL_GIVE_UP, mcu811PollReady(0xFFFFFF00u, 6000, false));
}

// Stub sensor that never becomes available: polling a whole minute costs no blocking time
// (the helper has no sleep primitive; time only advances through the caller-supplied now).
static void test_stub_polling_is_pure(void)
{
    uint32_t start = 500, now = start;
    int waits = 0;
    Mcu811Poll r;
    while ((r = mcu811PollReady(start, now, false)) == MCU811_POLL_WAIT) { waits++; now += 100; }
    TEST_ASSERT_EQUAL_INT(MCU811_POLL_GIVE_UP, r);
    TEST_ASSERT_EQUAL_INT(51, waits);
}

static void test_driver_source_has_no_delay(void)
{
    std::string s = repo_slurp("src/mcu811.cpp");
    TEST_ASSERT_TRUE(s.find("delay(") == std::string::npos);
    TEST_ASSERT_TRUE(s.find("mcu811_poll.h") != std::string::npos);
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_never_available_waits_then_gives_up);
    RUN_TEST(test_available_is_ready_even_after_deadline);
    RUN_TEST(test_millis_wrap);
    RUN_TEST(test_stub_polling_is_pure);
    RUN_TEST(test_driver_source_has_no_delay);
    return UNITY_END();
}
