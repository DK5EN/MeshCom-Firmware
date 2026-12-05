// Native suite for the KISS admission verdicts in src/kiss_rate.h (KISS-RATE-01 W1).
//   /tmp/bulkpr/piolock.sh pio test -e native_kiss_rate
#include <unity.h>
#include <stdint.h>
#include <kiss_rate.h>

void setUp(void) {}
void tearDown(void) {}

static KissRateVerdictT adm(KissRate& s, uint32_t now, uint32_t air = 1000, uint32_t key = 1,
                            bool uw = false, int depth = 0, int bp = 0, uint16_t* wait = nullptr) {
    return kissRateAdmit(s, now, air, key, uw, depth, bp, wait);
}

static void test_first_ok(void) {
    KissRate s; kissRateInit(s);
    TEST_ASSERT_EQUAL(KR_OK, adm(s, 5));
}

static void test_interval(void) {
    KissRate s; kissRateInit(s);
    uint16_t w = 0;
    kissRateCharge(s, 1000, 1000, 1);
    TEST_ASSERT_EQUAL(KR_INTERVAL, adm(s, 1000 + 3500, 1000, 2, false, 0, 0, &w));
    TEST_ASSERT_EQUAL_UINT16(7, w);  // 6500 ms left, rounded up
    TEST_ASSERT_EQUAL(KR_INTERVAL, adm(s, 1000 + KISS_MIN_INTERVAL_MS - 1, 1000, 2));
    TEST_ASSERT_EQUAL(KR_OK, adm(s, 1000 + KISS_MIN_INTERVAL_MS, 1000, 2));
}

static void test_budget_and_window_roll(void) {
    KissRate s; kissRateInit(s);
    uint16_t w = 0;
    uint32_t t = 0;
    for (int i = 0; i < 15; i++) {
        TEST_ASSERT_EQUAL(KR_OK, adm(s, t, 1000, 100 + i));
        kissRateCharge(s, t, 1000, 100 + i);
        t += KISS_MIN_INTERVAL_MS;
    }
    // t = 150 s, used 15 s of 15 s
    TEST_ASSERT_EQUAL(KR_BUDGET, adm(s, t, 1000, 200, false, 0, 0, &w));
    TEST_ASSERT_EQUAL_UINT16(150, w);  // window ends at 300 s
    TEST_ASSERT_EQUAL(KR_OK, adm(s, KISS_WINDOW_MS, 1000, 200));
    TEST_ASSERT_EQUAL(KR_OK, adm(s, KISS_WINDOW_MS + 5, 1000, 201));
}

static void test_busy_beats_all(void) {
    KissRate s; kissRateInit(s);
    kissRateCharge(s, 0, KISS_AIRTIME_BUDGET_MS, 7);
    TEST_ASSERT_EQUAL(KR_BUSY, adm(s, 1, 1000, 7, true));
    TEST_ASSERT_EQUAL(KR_BUSY, adm(s, 1, 1000, 7, false, KISS_BUSY_DEPTH));
    TEST_ASSERT_EQUAL(KR_BUSY, adm(s, 1, 1000, 7, false, 0, 1));
    TEST_ASSERT_EQUAL(KR_OK, adm(s, 400000, 1000, 7, false, KISS_BUSY_DEPTH - 1, 0));
}

static void test_retry_cap(void) {
    KissRate s; kissRateInit(s);
    uint32_t t = 0;
    for (int i = 0; i < 1 + KISS_RETRY_MAX; i++) {  // 4 copies
        TEST_ASSERT_EQUAL(KR_OK, adm(s, t, 100, 42));
        kissRateCharge(s, t, 100, 42);
        t += KISS_MIN_INTERVAL_MS;
    }
    uint16_t w = 0;
    TEST_ASSERT_EQUAL(KR_RETRYCAP, adm(s, t, 100, 42, false, 0, 0, &w));
    TEST_ASSERT_EQUAL_UINT16(560, w);  // first copy at 0, expires at 600 s, now 40 s
    TEST_ASSERT_EQUAL(KR_OK, adm(s, t, 100, 43));  // other key unaffected
    TEST_ASSERT_EQUAL(KR_OK, adm(s, KISS_RETRY_WINDOW_MS, 100, 42));
}

static void test_table_eviction_oldest(void) {
    KissRate s; kissRateInit(s);
    uint32_t t = 0;
    // fill key 1 to the cap, then 8 further keys: key 1 (oldest) is evicted
    for (int i = 0; i < 1 + KISS_RETRY_MAX; i++) { kissRateCharge(s, t, 10, 1); t += 20000; }
    TEST_ASSERT_EQUAL(KR_RETRYCAP, adm(s, t, 10, 1));
    for (uint32_t k = 2; k <= 1 + KISS_RETRY_SLOTS; k++) { kissRateCharge(s, t, 10, k); t += 20000; }
    TEST_ASSERT_EQUAL(KR_OK, adm(s, t, 10, 1));  // forgotten, not capped
    // newest key still tracked: fill it to the cap
    uint32_t newest = KISS_RETRY_SLOTS + 1;
    for (int i = 0; i < KISS_RETRY_MAX; i++) { kissRateCharge(s, t, 10, newest); t += 20000; }
    TEST_ASSERT_EQUAL(KR_RETRYCAP, adm(s, t, 10, newest));
}

static void test_refused_changes_no_state(void) {
    KissRate s; kissRateInit(s);
    kissRateCharge(s, 1000, 1000, 5);
    KissRate before = s;
    adm(s, 2000, 1000, 5, true);                       // busy
    adm(s, 2000, 1000, 6);                             // interval
    adm(s, 2000, KISS_AIRTIME_BUDGET_MS, 6);           // interval
    TEST_ASSERT_EQUAL_UINT32(before.last_ms, s.last_ms);
    TEST_ASSERT_EQUAL_UINT32(before.window_start_ms, s.window_start_ms);
    TEST_ASSERT_EQUAL_UINT32(before.airtime_used_ms, s.airtime_used_ms);
    for (int i = 0; i < KISS_RETRY_SLOTS; i++) {
        TEST_ASSERT_EQUAL_UINT32(before.retry[i].key, s.retry[i].key);
        TEST_ASSERT_EQUAL_UINT8(before.retry[i].count, s.retry[i].count);
    }
    TEST_ASSERT_EQUAL_UINT32(1, s.refused_busy);
    TEST_ASSERT_EQUAL_UINT32(2, s.refused_interval);
    TEST_ASSERT_EQUAL_UINT32(0, s.refused_budget);
    TEST_ASSERT_EQUAL_UINT32(1, s.accepted);
}

static void test_budget_single_frame_too_big(void) {
    KissRate s; kissRateInit(s);
    TEST_ASSERT_EQUAL(KR_BUDGET, adm(s, 0, KISS_AIRTIME_BUDGET_MS + 1));
    TEST_ASSERT_EQUAL(KR_OK, adm(s, 0, KISS_AIRTIME_BUDGET_MS));
}

static void test_millis_wrap(void) {
    KissRate s; kissRateInit(s);
    uint32_t t0 = 0xFFFFFFFFu - 4000;  // wraps 4 s later
    kissRateCharge(s, t0, 1000, 9);
    TEST_ASSERT_EQUAL(KR_INTERVAL, adm(s, t0 + 9999u, 1000, 10));
    TEST_ASSERT_EQUAL(KR_OK, adm(s, t0 + 10000u, 1000, 10));  // now is small after wrap
    // window across wrap: used stays until window ends
    KissRate w; kissRateInit(w);
    kissRateCharge(w, t0, KISS_AIRTIME_BUDGET_MS, 1);
    TEST_ASSERT_EQUAL(KR_BUDGET, adm(w, t0 + KISS_MIN_INTERVAL_MS, 1000, 2));
    TEST_ASSERT_EQUAL(KR_OK, adm(w, t0 + KISS_WINDOW_MS, 1000, 2));
    // retry cap across wrap
    KissRate r; kissRateInit(r);
    for (int i = 0; i < 1 + KISS_RETRY_MAX; i++) kissRateCharge(r, t0 + i * 10000u, 10, 77);
    TEST_ASSERT_EQUAL(KR_RETRYCAP, adm(r, t0 + 50000u, 10, 77));
    TEST_ASSERT_EQUAL(KR_OK, adm(r, t0 + KISS_RETRY_WINDOW_MS, 10, 77));
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_first_ok);
    RUN_TEST(test_interval);
    RUN_TEST(test_budget_and_window_roll);
    RUN_TEST(test_busy_beats_all);
    RUN_TEST(test_retry_cap);
    RUN_TEST(test_table_eviction_oldest);
    RUN_TEST(test_refused_changes_no_state);
    RUN_TEST(test_budget_single_frame_too_big);
    RUN_TEST(test_millis_wrap);
    return UNITY_END();
}
