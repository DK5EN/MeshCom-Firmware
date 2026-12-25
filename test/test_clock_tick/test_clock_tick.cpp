// CLK-01: tick arithmetic of Clock::CheckEvent() (src/clock_tick.h).
// F3 fix (W2): real elapsed seconds counted, remainder carried (clockTickAdvance).
#include <unity.h>
#include "../support/repo_file.h"
#include <stdint.h>
#include <stdio.h>
#include <string>
#include <fstream>
#include <sstream>
#include <unistd.h>
#include "clock_tick.h"

void setUp() {}
void tearDown() {}

static const uint32_t EDGE[] = {0u, 1u, 999u, 1000u, 1001u, 123456u, 0x7FFFFFFFu, 0x80000000u,
                                0xFFFFFC00u, 0xFFFFFF00u, 0xFFFFFFFFu};

// Row = first argument, column = second argument, both in EDGE order.
// DUE: clockTickDue(now = row, next = column).
static const char *const DUE[11] = {
    "00000000111",
    "10000000111",
    "11000000111",
    "11100000111",
    "11110000111",
    "11111000111",
    "11111100000",
    "01111110000",
    "00000011000",
    "00000011100",
    "00000001110",
};
// SECONDS: clockTickSeconds(start = row, now = column) = ((column - row) mod 2^32) / 1000.
static const uint32_t SECONDS[11][11] = {
    {0, 0, 0, 1, 1, 123, 2147483, 2147483, 4294966, 4294967, 4294967},
    {4294967, 0, 0, 0, 1, 123, 2147483, 2147483, 4294966, 4294967, 4294967},
    {4294966, 4294966, 0, 0, 0, 122, 2147482, 2147482, 4294965, 4294966, 4294966},
    {4294966, 4294966, 4294967, 0, 0, 122, 2147482, 2147482, 4294965, 4294966, 4294966},
    {4294966, 4294966, 4294967, 4294967, 0, 122, 2147482, 2147482, 4294965, 4294966, 4294966},
    {4294843, 4294843, 4294844, 4294844, 4294844, 0, 2147360, 2147360, 4294842, 4294843, 4294843},
    {2147483, 2147483, 2147484, 2147484, 2147484, 2147607, 0, 0, 2147482, 2147483, 2147483},
    {2147483, 2147483, 2147484, 2147484, 2147484, 2147607, 4294967, 0, 2147482, 2147483, 2147483},
    {1, 1, 2, 2, 2, 124, 2147484, 2147484, 0, 0, 1},
    {0, 0, 1, 1, 1, 123, 2147483, 2147483, 4294966, 0, 0},
    {0, 0, 1, 1, 1, 123, 2147483, 2147483, 4294966, 4294967, 0},
};
static const uint32_t REARM[11] = {1000u, 1001u, 1999u, 2000u, 2001u, 124456u, 0x800003E7u, 0x800003E8u,
                                   0xFFFFFFE8u, 0x2E8u, 999u};

void test_helpers_edge_table(void)
{
    for (size_t a = 0; a < 11; a++)
    {
        for (size_t b = 0; b < 11; b++)
        {
            char msg[32];
            snprintf(msg, sizeof(msg), "row %u col %u", (unsigned)a, (unsigned)b);
            TEST_ASSERT_EQUAL_MESSAGE(DUE[a][b] == '1', clockTickDue(EDGE[a], EDGE[b]), msg);
            TEST_ASSERT_EQUAL_UINT32_MESSAGE(SECONDS[a][b], clockTickSeconds(EDGE[a], EDGE[b]), msg);
        }
        TEST_ASSERT_EQUAL_UINT32(REARM[a], clockTickRearm(EDGE[a]));
    }
}

void test_tick_due_after_deadline(void)
{
    TEST_ASSERT_FALSE(clockTickDue(1000, 1000));
    TEST_ASSERT_TRUE(clockTickDue(1001, 1000));
    TEST_ASSERT_FALSE(clockTickDue(999, 1000));
}

void test_tick_due_across_millis_rollover(void)
{
    uint32_t start = 0xFFFFFE00u;           // 512 ms before wrap
    uint32_t next  = clockTickRearm(start); // wraps to 488
    TEST_ASSERT_EQUAL_UINT32(488u, next);
    TEST_ASSERT_FALSE(clockTickDue(0xFFFFFFF0u, next));
    TEST_ASSERT_TRUE(clockTickDue(489u, next));
    TEST_ASSERT_EQUAL_UINT32(1u, clockTickSeconds(start, next));
}

void test_fix_F3_3600_late_ticks_count_3600s(void)
{
    // Loop passes every 40 ms, ticks handled up to 40 ms late: the counted seconds must follow
    // real elapsed time (remainder carried), not drift behind it.
    uint32_t now = 0, start = 0, next = clockTickRearm(0), secs = 0;
    while (now < 3744u * 1000u)
    {
        now += 40;
        if (clockTickDue(now, next))
        {
            uint32_t d = clockTickSeconds(start, now);
            secs += d;
            start = clockTickAdvance(start, d);
            next  = clockTickRearm(start);
        }
    }
    TEST_ASSERT_UINT32_WITHIN(1u, 3744u, secs);
}

void test_fix_F3_3s_block_counts_3s(void)
{
    uint32_t start = 0, next = clockTickRearm(0);
    uint32_t now = next + 2000;  // loop blocked: handled at 3000 ms
    TEST_ASSERT_EQUAL_UINT32(3u, (now - start) / 1000);
    TEST_ASSERT_EQUAL_UINT32(3u, clockTickSeconds(start, now));  // helper must account real time
    TEST_ASSERT_EQUAL_UINT32(3000u, clockTickAdvance(start, 3u));
    TEST_ASSERT_EQUAL_UINT32(4000u, clockTickRearm(clockTickAdvance(start, 3u)));
}

// clockTickStep() is the call Clock::CheckEvent() makes: seconds out, start/next moved.
void test_step_late_tick_carries_remainder(void)
{
    uint32_t start = 0, next = clockTickRearm(0);
    const uint32_t secs = clockTickStep(&start, &next, 1040u);   // handled 40 ms late
    TEST_ASSERT_EQUAL_UINT32(1u, secs);
    TEST_ASSERT_EQUAL_UINT32(1000u, start);    // advanced by exactly 1 s, 40 ms stay as lateness
    TEST_ASSERT_EQUAL_UINT32(2000u, next);
    TEST_ASSERT_FALSE(clockTickDue(2000u, next));
    TEST_ASSERT_TRUE(clockTickDue(2001u, next));
}

void test_step_block_across_millis_wrap_counts_70s(void)
{
    uint32_t start = 0xFFFFFE00u;                // 512 ms before the millis() wrap
    uint32_t next  = clockTickRearm(start);
    const uint32_t now = start + 70u * 1000u + 250u;   // loop blocked 70.25 s, now wrapped
    TEST_ASSERT_TRUE(now < start);               // the block really crosses the wrap
    TEST_ASSERT_TRUE(clockTickDue(now, next));
    const uint32_t secs = clockTickStep(&start, &next, now);
    TEST_ASSERT_EQUAL_UINT32(70u, secs);
    TEST_ASSERT_EQUAL_UINT32(0xFFFFFE00u + 70000u, start);
    TEST_ASSERT_EQUAL_UINT32(250u, now - start);       // remainder carried across the wrap
    TEST_ASSERT_EQUAL_UINT32(start + 1000u, next);
    TEST_ASSERT_FALSE(clockTickDue(now, next));        // next deadline is 750 ms ahead
}

void test_step_3600_late_ticks_over_wrap_count_real_seconds(void)
{
    // same loop as the F3 test, driven through clockTickStep() and across the millis() wrap
    uint32_t start = 0xFFFFE000u, next = clockTickRearm(start), now = start, secs = 0;
    const uint32_t t0 = start;
    while ((uint32_t)(now - t0) < 3744u * 1000u)
    {
        now += 40;
        if (clockTickDue(now, next))
            secs += clockTickStep(&start, &next, now);
    }
    TEST_ASSERT_UINT32_WITHIN(1u, 3744u, secs);
}

// Source pin: the real call site (Clock::CheckEvent in src/clock.cpp) goes through clockTickStep(),
// so the tests above exercise the code that runs on the device and not a copy of it.
static std::string read_repo_file(const char *rel)
{
    return repo_slurp(rel);
}

void test_checkevent_uses_clockTickStep(void)
{
    const std::string src = read_repo_file("src/clock.cpp");
    const size_t start = src.find("Clock::EEvent Clock::CheckEvent()");
    TEST_ASSERT_TRUE_MESSAGE(start != std::string::npos, "CheckEvent() not found");
    const size_t end = src.find("\n//----", start);
    const std::string body = src.substr(start, end == std::string::npos ? std::string::npos : end - start);
    TEST_ASSERT_TRUE_MESSAGE(body.find("clockTickStep(&u32Start_m, &u32Next_m") != std::string::npos,
                             "CheckEvent() no longer calls clockTickStep()");
    TEST_ASSERT_TRUE_MESSAGE(body.find("clockTickAdvance(") == std::string::npos,
                             "CheckEvent() computes the tick arithmetic inline again");
}

// CLK-01 W0 instrument helpers
static void test_instrument_late_and_lost(void)
{
    TEST_ASSERT_EQUAL_UINT32(40u, clockTickLateMs(1040u, 1000u));
    TEST_ASSERT_EQUAL_UINT32(5u, clockTickLateMs(3u, 0xFFFFFFFEu));   // across the millis rollover
    TEST_ASSERT_EQUAL_INT32(0, clockLostMs(1000u, 0u, 1u));
    TEST_ASSERT_EQUAL_INT32(40, clockLostMs(1040u, 0u, 1u));
    // 100 ticks, each handled 40 ms late with the old scheme: 100 s counted, 104 s elapsed
    TEST_ASSERT_EQUAL_INT32(4000, clockLostMs(104000u, 0u, 100u));
    TEST_ASSERT_EQUAL_INT32(0, clockLostMs(984u, 0xFFFFFFF0u, 1u));   // set before the rollover: 1000 ms elapsed
}

static void test_delta_clamp_ms(void)
{
    TEST_ASSERT_EQUAL_INT32(0, clockDeltaClampMs(0));
    TEST_ASSERT_EQUAL_INT32(-1500, clockDeltaClampMs(-1500));
    TEST_ASSERT_EQUAL_INT32(2147483647, clockDeltaClampMs((int64_t)2147483647));
    TEST_ASSERT_EQUAL_INT32(-2147483647 - 1, clockDeltaClampMs((int64_t)-2147483647 - 1));
    // first set after boot: new epoch ~1.78e9 s minus old epoch 0 = ~1.78e12 ms
    TEST_ASSERT_EQUAL_INT32(2147483647, clockDeltaClampMs((int64_t)1780000000 * 1000));
    TEST_ASSERT_EQUAL_INT32(2147483647, clockDeltaClampMs((int64_t)2147483648LL));
    TEST_ASSERT_EQUAL_INT32(-2147483647 - 1, clockDeltaClampMs(-(int64_t)1780000000 * 1000));
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_helpers_edge_table);
    RUN_TEST(test_tick_due_after_deadline);
    RUN_TEST(test_tick_due_across_millis_rollover);
    RUN_TEST(test_fix_F3_3600_late_ticks_count_3600s);
    RUN_TEST(test_fix_F3_3s_block_counts_3s);
    RUN_TEST(test_step_late_tick_carries_remainder);
    RUN_TEST(test_step_block_across_millis_wrap_counts_70s);
    RUN_TEST(test_step_3600_late_ticks_over_wrap_count_real_seconds);
    RUN_TEST(test_checkevent_uses_clockTickStep);
    RUN_TEST(test_instrument_late_and_lost);
    RUN_TEST(test_delta_clamp_ms);
    return UNITY_END();
}
