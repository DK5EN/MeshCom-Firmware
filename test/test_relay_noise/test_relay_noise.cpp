// Native suite for src/relay_noise.h (RELAY-ORDER-01 option B, plan W1).
//   /tmp/bulkpr/piolock.sh pio test -e native_relay_noise
#include <unity.h>
#include <relay_noise.h>

static const int MAXA = 3;   // CSMA_MAX_ATTEMPTS in configuration_global.h

void setUp(void) {}
void tearDown(void) {}

static void pushN(RelayNoise &r, int n, int16_t rssi, int8_t snr, uint32_t t)
{
    for (int i = 0; i < n; i++) relayNoisePush(r, rssi, snr, t);
}

void test_no_estimate_below_min_samples(void)
{
    RelayNoise r; relayNoiseInit(r);
    int16_t e = 0;
    TEST_ASSERT_FALSE(relayNoiseEstimate(r, 1000, &e));
    pushN(r, RELAY_NOISE_MIN_N - 1, -100, -4, 1000);
    TEST_ASSERT_FALSE(relayNoiseEstimate(r, 1000, &e));
    pushN(r, 1, -100, -4, 1000);
    TEST_ASSERT_TRUE(relayNoiseEstimate(r, 1000, &e));
    TEST_ASSERT_EQUAL_INT16(-96, e);   // -100 - (-4)
}

void test_median_odd_and_even(void)
{
    RelayNoise r; relayNoiseInit(r);
    // 9 samples (snr 0 -> sample = rssi): -110..-102
    for (int i = 0; i < 9; i++) relayNoisePush(r, (int16_t)(-110 + i), 0, 0);
    TEST_ASSERT_EQUAL_INT16(-106, r.median);   // odd: middle value
    relayNoisePush(r, -101, 0, 0);             // 10 samples -110..-101
    TEST_ASSERT_EQUAL_INT16(-106, r.median);   // even: lower of the two middles (-106,-105)
}

void test_snr_filter(void)
{
    TEST_ASSERT_FALSE(relayNoiseSampleOk(-100, 5));
    TEST_ASSERT_FALSE(relayNoiseSampleOk(-100, 6));
    TEST_ASSERT_TRUE(relayNoiseSampleOk(-100, 4));
    TEST_ASSERT_TRUE(relayNoiseSampleOk(-100, -15));
    RelayNoise r; relayNoiseInit(r);
    relayNoisePush(r, -100, 5, 1);
    TEST_ASSERT_EQUAL_UINT8(0, r.n);
    relayNoisePush(r, -100, 4, 1);
    TEST_ASSERT_EQUAL_UINT8(1, r.n);
}

void test_out_of_range_dropped(void)
{
    // sample = rssi - snr
    TEST_ASSERT_FALSE(relayNoiseSampleOk(-136, 0));
    TEST_ASSERT_TRUE(relayNoiseSampleOk(-135, 0));
    TEST_ASSERT_TRUE(relayNoiseSampleOk(-60, 0));
    TEST_ASSERT_FALSE(relayNoiseSampleOk(-59, 0));
    TEST_ASSERT_FALSE(relayNoiseSampleOk(-133, 4));  // sample -137
    TEST_ASSERT_TRUE(relayNoiseSampleOk(-130, 4));   // sample -134
}

void test_outlier_does_not_move_median(void)
{
    RelayNoise r; relayNoiseInit(r);
    pushN(r, 15, -104, 0, 0);
    relayNoisePush(r, -40, 0, 0);
    int16_t e = 0;
    TEST_ASSERT_TRUE(relayNoiseEstimate(r, 0, &e));
    TEST_ASSERT_EQUAL_INT16(-104, e);
}

void test_window_wraps_at_16(void)
{
    RelayNoise r; relayNoiseInit(r);
    pushN(r, 16, -110, 0, 0);
    pushN(r, 16, -100, 0, 0);   // overwrites all
    TEST_ASSERT_EQUAL_UINT8(RELAY_NOISE_N, r.n);
    TEST_ASSERT_EQUAL_INT16(-100, r.median);
}

void test_stale_after_30min_wrap_safe(void)
{
    RelayNoise r; relayNoiseInit(r);
    uint32_t t0 = 0xFFFFF000u;             // close to millis wrap
    pushN(r, 10, -104, 0, t0);
    int16_t e = 0;
    // P4: valid while the newest sample is younger than 30 min, stale at exactly 30 min
    TEST_ASSERT_TRUE(relayNoiseEstimate(r, t0 + RELAY_NOISE_STALE_MS - 1, &e));
    TEST_ASSERT_FALSE(relayNoiseEstimate(r, t0 + RELAY_NOISE_STALE_MS, &e));      // wraps past 0
    TEST_ASSERT_TRUE(relayNoiseEstimate(r, t0 + 5000, &e));
}

void test_penalty_table(void)
{
    struct { int16_t est; uint32_t pen; } t[] = {
        {-118, 0}, {-109, 0}, {-108, 1500}, {-99, 1500}, {-98, 3000},
        {-89, 3000}, {-88, 4500}, {-60, 4500}, {-130, 0},
    };
    for (auto &x : t) TEST_ASSERT_EQUAL_UINT32_MESSAGE(x.pen, relayNoisePenaltyMs(true, x.est), "table");
    TEST_ASSERT_EQUAL_UINT32(0, relayNoisePenaltyMs(false, -60));
}

void test_penalty_cap_zero_disables(void)
{
    TEST_ASSERT_EQUAL_UINT32(0, relayNoisePenaltyMsCap(true, -60, 0));
    TEST_ASSERT_EQUAL_UINT32(1500, relayNoisePenaltyMsCap(true, -60, 1500));
}

void test_apply(void)
{
    TEST_ASSERT_EQUAL_UINT32(5000, relayNoiseApply(3500, true, false, 0, MAXA, 1500, true));
    TEST_ASSERT_EQUAL_UINT32(3500, relayNoiseApply(3500, false, false, 0, MAXA, 1500, true));  // not RF relay
    TEST_ASSERT_EQUAL_UINT32(3500, relayNoiseApply(3500, true, true, 0, MAXA, 1500, true));    // ACK
    TEST_ASSERT_EQUAL_UINT32(120, relayNoiseApply(120, true, false, MAXA, MAXA, 1500, true)); // rapid fire
    TEST_ASSERT_EQUAL_UINT32(5000, relayNoiseApply(3500, true, false, MAXA - 1, MAXA, 1500, true));
    TEST_ASSERT_EQUAL_UINT32(3500, relayNoiseApply(3500, true, false, 0, MAXA, 1500, false)); // runtime switch off
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_no_estimate_below_min_samples);
    RUN_TEST(test_median_odd_and_even);
    RUN_TEST(test_snr_filter);
    RUN_TEST(test_out_of_range_dropped);
    RUN_TEST(test_outlier_does_not_move_median);
    RUN_TEST(test_window_wraps_at_16);
    RUN_TEST(test_stale_after_30min_wrap_safe);
    RUN_TEST(test_penalty_table);
    RUN_TEST(test_penalty_cap_zero_disables);
    RUN_TEST(test_apply);
    return UNITY_END();
}
