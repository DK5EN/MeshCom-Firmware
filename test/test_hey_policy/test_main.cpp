// Native suite for hey_policy.h (F6, docs/soak-20260928-impl-plan.md "Gateway
// flag design"): a gateway must not trickle-suppress its HEY once its last own
// HEY is at least TRICKLE_IMAX_S old; non-gateways keep plain RFC 6206.
//
//   pio test -e native -f test_hey_policy

#include <unity.h>

#include <stdint.h>
#include <stdio.h>

#include <hey_policy.h>

#define IMAX_MS (1800UL * 1000UL)   // TRICKLE_IMAX_S = 1800 (30 min)
#define K 2
// next decision "now" (0) reduces the gateway rule to the plain age test

void setUp(void) {}
void tearDown(void) {}

static void test_below_k_never_suppressed(void)
{
    TEST_ASSERT_FALSE(heyShouldSuppress(0, K, false, 0, 0, IMAX_MS));
    TEST_ASSERT_FALSE(heyShouldSuppress(1, K, false, 0, 0, IMAX_MS));
    TEST_ASSERT_FALSE(heyShouldSuppress(1, K, true, 0, 0, IMAX_MS));
}

static void test_non_gateway_unchanged(void)
{
    // >= k consistent: suppressed regardless of how old the last own HEY is.
    TEST_ASSERT_TRUE(heyShouldSuppress(K, K, false, 0, 0, IMAX_MS));
    TEST_ASSERT_TRUE(heyShouldSuppress(K, K, false, IMAX_MS - 1, 0, IMAX_MS));
    TEST_ASSERT_TRUE(heyShouldSuppress(K, K, false, IMAX_MS, 0, IMAX_MS));
    TEST_ASSERT_TRUE(heyShouldSuppress(K + 5, K, false, 0xFFFFFFFFu, 0, IMAX_MS));
}

static void test_gateway_suppressed_while_last_hey_younger_than_imax(void)
{
    TEST_ASSERT_TRUE(heyShouldSuppress(K, K, true, 0, 0, IMAX_MS));
    TEST_ASSERT_TRUE(heyShouldSuppress(K, K, true, IMAX_MS - 1, 0, IMAX_MS));
}

static void test_gateway_not_suppressed_at_or_beyond_imax(void)
{
    TEST_ASSERT_FALSE(heyShouldSuppress(K, K, true, IMAX_MS, 0, IMAX_MS));
    TEST_ASSERT_FALSE(heyShouldSuppress(K, K, true, IMAX_MS + 1, 0, IMAX_MS));
    TEST_ASSERT_FALSE(heyShouldSuppress(K + 9, K, true, 3 * IMAX_MS, 0, IMAX_MS));
}

static void test_never_sent_counts_as_infinitely_old(void)
{
    uint32_t since = heySinceLastOwn(123456u, 0u, false);
    TEST_ASSERT_EQUAL_UINT32(0xFFFFFFFFu, since);
    TEST_ASSERT_FALSE(heyShouldSuppress(K, K, true, since, 0, IMAX_MS));
    // A non-gateway that never sent is still suppressed (plain trickle).
    TEST_ASSERT_TRUE(heyShouldSuppress(K, K, false, since, 0, IMAX_MS));
}

static void test_since_last_own_simple(void)
{
    TEST_ASSERT_EQUAL_UINT32(1000u, heySinceLastOwn(5000u, 4000u, true));
    TEST_ASSERT_EQUAL_UINT32(0u, heySinceLastOwn(4000u, 4000u, true));
}

static void test_millis_wraparound(void)
{
    // last HEY 10 s before the 32-bit wrap, now 20 s after it: 30 s old.
    uint32_t last = 0xFFFFFFFFu - 10000u + 1u;   // 4294957296
    uint32_t now  = 20000u;
    uint32_t since = heySinceLastOwn(now, last, true);
    TEST_ASSERT_EQUAL_UINT32(30000u, since);
    TEST_ASSERT_TRUE(heyShouldSuppress(K, K, true, since, 0, IMAX_MS));

    // 30 min after a HEY sent just before the wrap: not suppressed.
    now = (uint32_t)(last + IMAX_MS);
    since = heySinceLastOwn(now, last, true);
    TEST_ASSERT_EQUAL_UINT32((uint32_t)IMAX_MS, since);
    TEST_ASSERT_FALSE(heyShouldSuppress(K, K, true, since, 0, IMAX_MS));
}


// Bench 17.12.2026 (G9-HN W6): DK5EN-90 as gateway in a busy neighbourhood sent
// HG at 09:57:39 and the next at 10:55:38, 58 min later. A topology change
// restarted the trickle at Imin after that HEY; every ramp decision point
// (interval 60 ... 960 s) came before the last own HEY was Imax old and was
// suppressed, and the doubling put the next decision a whole Imax after the
// last suppressed one. A gateway that always hears >= k consistent HEYs must
// still never be silent for more than Imax: receivers with older firmware hold
// the gateway flag only 45 min (3 x their 15 min Imax).
#define IMIN_MS (30UL * 1000UL)   // TRICKLE_IMIN_S

// Mirrors the trickle block of esp32_main.cpp / nrf52_main.cpp: t = 0 is the
// boot HEY. Events:
//   shot_ms   an own HEY between two decisions that restarts the trickle at
//             Imin (heyGatewayChanged() + sendHeyShot())
//   reset_ms  a trickle restart at Imin without a HEY (heyGatewayChanged()
//             held by the 30 s shot floor)
//   topo_ms   the first decision at or after it sees a neighbour-count change
//             and resets the interval to Imin before deciding
//   topo_every  additionally every Nth decision sees such a change (0 = never)
// The interval advances like the firmware (min(2 x interval, Imax)), not via
// heyNextDecisionMs(), so a regression there cannot drift the simulation along.
struct SimGaps { uint32_t max_gap; uint32_t min_trickle_gap; };

static SimGaps sim_gateway(uint32_t shot_ms, uint32_t reset_ms, uint32_t topo_ms, int topo_every)
{
    uint32_t interval = IMIN_MS, t = 0, last_own = 0;
    bool last_was_trickle = false;
    SimGaps g = {0, 0xFFFFFFFFu};
    bool shot_done = false, reset_done = false, topo_done = false;
    for(int step = 0; step < 200; step++)
    {
        uint32_t next_t = t + interval;
        if(!shot_done && shot_ms > t && shot_ms <= next_t)
        {
            if(shot_ms - last_own > g.max_gap)
                g.max_gap = shot_ms - last_own;
            last_own = shot_ms;
            last_was_trickle = false;
            interval = IMIN_MS;
            t = shot_ms;
            shot_done = true;
            continue;
        }
        if(!reset_done && reset_ms > t && reset_ms <= next_t)
        {
            interval = IMIN_MS;
            t = reset_ms;
            reset_done = true;
            continue;
        }
        t = next_t;
        if((!topo_done && t >= topo_ms) || (topo_every > 0 && step % topo_every == 0))
        {
            interval = IMIN_MS;
            topo_done = topo_done || t >= topo_ms;
        }
        uint32_t since = heySinceLastOwn(t, last_own, true);
        if(!heyShouldSuppress(K, K, true, since, heyNextDecisionMs(interval, IMAX_MS, 0), IMAX_MS))
        {
            if(since > g.max_gap)
                g.max_gap = since;
            if(last_was_trickle && since < g.min_trickle_gap)
                g.min_trickle_gap = since;
            last_own = t;
            last_was_trickle = true;
        }
        interval = (interval * 2 < IMAX_MS) ? interval * 2 : IMAX_MS;
    }
    return g;
}

static void check_gaps(SimGaps g, const char *what, uint32_t a, uint32_t b)
{
    char msg[80];
    snprintf(msg, sizeof msg, "%s %lu s / %lu s", what, (unsigned long)(a / 1000), (unsigned long)(b / 1000));
    if(g.max_gap > IMAX_MS)
        TEST_ASSERT_LESS_OR_EQUAL_UINT32_MESSAGE(IMAX_MS, g.max_gap, msg);
    // airtime bound: two trickle HEYs of a gateway at least Imax - 960 s apart.
    // A decision with a next step <= 960 s sends only once since >= Imax - 960;
    // one with a longer next step runs on an interval >= 960 s, so it lies at
    // least that far after the decision of the previous HEY.
    const uint32_t min_gap = IMAX_MS - 960000u;
    if(g.min_trickle_gap < min_gap)
        TEST_ASSERT_GREATER_OR_EQUAL_UINT32_MESSAGE(min_gap, g.min_trickle_gap, msg);
}

static void test_gateway_silent_at_most_imax_through_ramp(void)
{
    const uint32_t H = 3600UL * 1000UL, NEVER = 0xFFFFFFFFu;
    // every shot phase in the first hour, every topology change in the hour after it
    for(uint32_t shot = 5000; shot < H; shot += 10000)
        for(uint32_t d = 0; d < H; d += 10000)
            check_gaps(sim_gateway(shot, NEVER, shot + d, 0), "shot, topology change after", shot, d);
    // a trickle restart without HEY at every phase, topology change after it
    for(uint32_t r = 5000; r < H; r += 10000)
        for(uint32_t d = 0; d < H; d += 30000)
            check_gaps(sim_gateway(NEVER, r, r + d, 0), "restart, topology change after", r, d);
}

static void test_gateway_repeated_topology_changes(void)
{
    // a restless neighbourhood: a topology change every Nth decision
    for(int every = 1; every <= 12; every++)
        for(uint32_t shot = 5000; shot < 3600UL * 1000UL; shot += 10000)
            check_gaps(sim_gateway(shot, 0xFFFFFFFFu, 0xFFFFFFFFu, every), "every n-th decision, shot", (uint32_t)every * 1000u, shot);
}

static void test_next_decision(void)
{
    TEST_ASSERT_EQUAL_UINT32(60000u, heyNextDecisionMs(IMIN_MS, IMAX_MS, 0));
    TEST_ASSERT_EQUAL_UINT32(IMAX_MS, heyNextDecisionMs(960000u, IMAX_MS, 0));
    TEST_ASSERT_EQUAL_UINT32(IMAX_MS, heyNextDecisionMs(IMAX_MS, IMAX_MS, 0));
    // ENABLE_SOFTSER adds 10 min to every interval
    TEST_ASSERT_EQUAL_UINT32(IMAX_MS + 600000u, heyNextDecisionMs(IMAX_MS, IMAX_MS, 600000u));
}

static void test_gateway_sends_when_next_decision_would_be_late(void)
{
    // 28.5 min since the last HEY, next decision 30 min away: send now.
    TEST_ASSERT_FALSE(heyShouldSuppress(K, K, true, 1710000u, IMAX_MS, IMAX_MS));
    // 4 min since the last HEY, next decision 8 min away: 12 min < Imax, suppress.
    TEST_ASSERT_TRUE(heyShouldSuppress(K, K, true, 240000u, 480000u, IMAX_MS));
    // exactly Imax at the next decision: send now (the decision fires late, never early)
    TEST_ASSERT_FALSE(heyShouldSuppress(K, K, true, 840000u, 960000u, IMAX_MS));
    // never sent + any next interval: no 32-bit overflow, not suppressed
    TEST_ASSERT_FALSE(heyShouldSuppress(K, K, true, 0xFFFFFFFFu, IMAX_MS, IMAX_MS));
    // a non-gateway ignores the next decision entirely
    TEST_ASSERT_TRUE(heyShouldSuppress(K, K, false, 1710000u, IMAX_MS, IMAX_MS));
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_below_k_never_suppressed);
    RUN_TEST(test_non_gateway_unchanged);
    RUN_TEST(test_gateway_suppressed_while_last_hey_younger_than_imax);
    RUN_TEST(test_gateway_not_suppressed_at_or_beyond_imax);
    RUN_TEST(test_never_sent_counts_as_infinitely_old);
    RUN_TEST(test_since_last_own_simple);
    RUN_TEST(test_millis_wraparound);
    RUN_TEST(test_gateway_silent_at_most_imax_through_ramp);
    RUN_TEST(test_gateway_repeated_topology_changes);
    RUN_TEST(test_next_decision);
    RUN_TEST(test_gateway_sends_when_next_decision_would_be_late);
    return UNITY_END();
}
