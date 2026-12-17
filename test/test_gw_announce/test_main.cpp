// Native suite for gw_announce.h (GWUP-01): H/HG follows server liveness with a
// 5 min hold between changes.
//
//   pio test -e native_gw_announce

#include <unity.h>

#include <stdint.h>

#include <gw_announce.h>

#define HOLD GW_ANNOUNCE_MIN_CHANGE_MS

static GwAnnounce s;

void setUp(void) { gwAnnounceInit(s); }
void tearDown(void) {}

static void test_init_state(void)
{
    TEST_ASSERT_FALSE(s.announced_gw);
    TEST_ASSERT_FALSE(s.changed_once);
}

static void test_boot_server_answers_hg_at_once(void)
{
    TEST_ASSERT_TRUE(gwAnnounceUpdate(s, true, true, 1000));
    TEST_ASSERT_TRUE(s.announced_gw);
}

static void test_boot_no_server_stays_h_no_change(void)
{
    TEST_ASSERT_FALSE(gwAnnounceUpdate(s, true, false, 1000));
    TEST_ASSERT_FALSE(s.announced_gw);
    TEST_ASSERT_FALSE(s.changed_once);
}

static void test_loss_waits_for_hold(void)
{
    TEST_ASSERT_TRUE(gwAnnounceUpdate(s, true, true, 10000));
    TEST_ASSERT_FALSE(gwAnnounceUpdate(s, true, false, 10000 + 60000));
    TEST_ASSERT_TRUE(s.announced_gw);
    TEST_ASSERT_FALSE(gwAnnounceUpdate(s, true, false, 10000 + HOLD - 1));
    TEST_ASSERT_TRUE(gwAnnounceUpdate(s, true, false, 10000 + HOLD));
    TEST_ASSERT_FALSE(s.announced_gw);
}

static void test_flapping_30s_one_change_per_hold(void)
{
    uint32_t t = 0;
    int changes = 0;
    bool alive = true;
    for (; t <= 2 * HOLD; t += 30000) {
        if (gwAnnounceUpdate(s, true, alive, t)) changes++;
        alive = !alive;
    }
    // t = 0 (free), HOLD, 2*HOLD at most.
    TEST_ASSERT_TRUE(changes <= 3);
    TEST_ASSERT_TRUE(changes >= 1);
}

static void test_flapping_no_second_change_within_hold(void)
{
    TEST_ASSERT_TRUE(gwAnnounceUpdate(s, true, true, 0));
    int changes = 0;
    bool alive = false;
    for (uint32_t t = 30000; t < HOLD; t += 30000) {
        if (gwAnnounceUpdate(s, true, alive, t)) changes++;
        alive = !alive;
    }
    TEST_ASSERT_EQUAL_INT(0, changes);
}

static void test_recovery_after_hold(void)
{
    TEST_ASSERT_TRUE(gwAnnounceUpdate(s, true, true, 0));
    TEST_ASSERT_TRUE(gwAnnounceUpdate(s, true, false, HOLD));
    TEST_ASSERT_FALSE(gwAnnounceUpdate(s, true, true, HOLD + 1000));
    TEST_ASSERT_FALSE(s.announced_gw);
    TEST_ASSERT_TRUE(gwAnnounceUpdate(s, true, true, 2 * HOLD));
    TEST_ASSERT_TRUE(s.announced_gw);
}

static void test_gateway_off_immediate(void)
{
    TEST_ASSERT_TRUE(gwAnnounceUpdate(s, true, true, 0));
    TEST_ASSERT_TRUE(gwAnnounceUpdate(s, false, true, 1000));
    TEST_ASSERT_FALSE(s.announced_gw);
    TEST_ASSERT_FALSE(gwAnnounceUpdate(s, false, true, 2000));
}

static void test_wrap_around(void)
{
    uint32_t t0 = 0xFFFFFFFFUL - 1000UL;
    TEST_ASSERT_TRUE(gwAnnounceUpdate(s, true, true, t0));
    TEST_ASSERT_FALSE(gwAnnounceUpdate(s, true, false, t0 + 60000UL));   // wrapped, 60 s
    TEST_ASSERT_FALSE(gwAnnounceUpdate(s, true, false, t0 + (uint32_t)(HOLD - 1)));
    TEST_ASSERT_TRUE(gwAnnounceUpdate(s, true, false, t0 + (uint32_t)HOLD));
}

static void test_no_change_returns_false(void)
{
    TEST_ASSERT_TRUE(gwAnnounceUpdate(s, true, true, 0));
    for (uint32_t t = 1000; t < 3 * HOLD; t += 7000)
        TEST_ASSERT_FALSE(gwAnnounceUpdate(s, true, true, t));
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_init_state);
    RUN_TEST(test_boot_server_answers_hg_at_once);
    RUN_TEST(test_boot_no_server_stays_h_no_change);
    RUN_TEST(test_loss_waits_for_hold);
    RUN_TEST(test_flapping_30s_one_change_per_hold);
    RUN_TEST(test_flapping_no_second_change_within_hold);
    RUN_TEST(test_recovery_after_hold);
    RUN_TEST(test_gateway_off_immediate);
    RUN_TEST(test_wrap_around);
    RUN_TEST(test_no_change_returns_false);
    return UNITY_END();
}
