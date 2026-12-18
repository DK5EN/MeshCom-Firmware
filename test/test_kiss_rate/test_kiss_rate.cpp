// Native suite for the KISS admission verdicts in src/kiss_rate.h (KISS-RATE-01 W1).
//   /tmp/bulkpr/piolock.sh pio test -e native_kiss_rate
#include <unity.h>
#include <stdint.h>
#include <string.h>
#include <stdio.h>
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

// ---- TX-result mapping and payload encoding (the KISS glue calls these) ----

static void test_verdict_code_every_verdict(void) {
    TEST_ASSERT_EQUAL_UINT8(0x05, kissRateVerdictCode(KR_INTERVAL));
    TEST_ASSERT_EQUAL_UINT8(0x06, kissRateVerdictCode(KR_BUSY));
    TEST_ASSERT_EQUAL_UINT8(0x07, kissRateVerdictCode(KR_BUDGET));
    TEST_ASSERT_EQUAL_UINT8(0x08, kissRateVerdictCode(KR_RETRYCAP));
    TEST_ASSERT_EQUAL_UINT8(0x00, kissRateVerdictCode(KR_OK));   // no refusal
}

static void test_send_result_code_every_bp_result(void) {
    TEST_ASSERT_EQUAL_UINT8(0x01, kissRateSendResultCode(BP_SEND_OK));
    TEST_ASSERT_EQUAL_UINT8(0x06, kissRateSendResultCode(BP_SEND_REFUSED));
    TEST_ASSERT_EQUAL_UINT8(0x06, kissRateSendResultCode(BP_SEND_DROPPED));
    TEST_ASSERT_EQUAL_UINT8(0x04, kissRateSendResultCode(BP_SEND_INVALID));
}

static void test_encode_ok_carries_msg_id_le(void) {
    uint8_t b[8]; memset(b, 0xEE, sizeof b);
    TEST_ASSERT_EQUAL_UINT32(5, kissTxResEncode(b, 0x01, 0x04030201u, 0));
    const uint8_t want[] = {0x01, 0x01, 0x02, 0x03, 0x04};
    TEST_ASSERT_EQUAL_UINT8_ARRAY(want, b, 5);
    TEST_ASSERT_EQUAL_UINT8(0xEE, b[5]);                          // nothing past the payload
    // OK never carries wait bytes, even when one is given
    TEST_ASSERT_EQUAL_UINT32(5, kissTxResEncode(b, 0x01, 0xA1B2C3D4u, 99));
    const uint8_t want2[] = {0x01, 0xD4, 0xC3, 0xB2, 0xA1};
    TEST_ASSERT_EQUAL_UINT8_ARRAY(want2, b, 5);
}

static void test_encode_wait_for_5_6_7(void) {
    const uint8_t codes[] = {0x05, 0x06, 0x07};
    for (uint8_t c : codes) {
        uint8_t b[8]; memset(b, 0xEE, sizeof b);
        TEST_ASSERT_EQUAL_UINT32(3, kissTxResEncode(b, c, 0, 0x0102));
        TEST_ASSERT_EQUAL_UINT8(c, b[0]);
        TEST_ASSERT_EQUAL_UINT8(0x02, b[1]);   // low byte first
        TEST_ASSERT_EQUAL_UINT8(0x01, b[2]);
        TEST_ASSERT_EQUAL_UINT8(0xEE, b[3]);
        TEST_ASSERT_EQUAL_UINT32(1, kissTxResEncode(b, c, 0, 0));   // wait 0: status byte only
        TEST_ASSERT_EQUAL_UINT8(c, b[0]);
    }
}

static void test_encode_no_wait_for_other_codes(void) {
    const uint8_t codes[] = {0x02, 0x03, 0x04, 0x08};
    for (uint8_t c : codes) {
        uint8_t b[8]; memset(b, 0xEE, sizeof b);
        TEST_ASSERT_EQUAL_UINT32(1, kissTxResEncode(b, c, 0x11223344u, 300));
        TEST_ASSERT_EQUAL_UINT8(c, b[0]);
        TEST_ASSERT_EQUAL_UINT8(0xEE, b[1]);
    }
}

static void test_key_includes_client_nn(void)
{
    const uint32_t a = kissRateKey(':', "DK5EN-1", "hello", "01");
    const uint32_t b = kissRateKey(':', "DK5EN-1", "hello", "02");
    TEST_ASSERT_NOT_EQUAL_UINT32(a, b);
    TEST_ASSERT_EQUAL_UINT32(a, kissRateKey(':', "DK5EN-1", "hello", "01"));
    TEST_ASSERT_NOT_EQUAL_UINT32(kissRateKey(':', "DK5EN-1", "hello", ""), a);

    // same text, new nn each time: never hits the retry cap (5 accepted within 600 s)
    KissRate s; kissRateInit(s);
    uint32_t now = 1000;
    char nn[8];
    for (int i = 0; i < 6; i++) {
        snprintf(nn, sizeof(nn), "%02d", i);
        const uint32_t k = kissRateKey(':', "DK5EN-1", "hello", nn);
        TEST_ASSERT_EQUAL(KR_OK, kissRateAdmit(s, now, 100, k, false, 0, BP_QUIET));
        kissRateCharge(s, now, 100, k);
        now += KISS_MIN_INTERVAL_MS + 1;
    }
    // same text, same nn: capped after 1 + KISS_RETRY_MAX copies
    KissRate c; kissRateInit(c);
    now = 1000;
    const uint32_t k = kissRateKey(':', "DK5EN-1", "hello", "07");
    for (int i = 0; i < 1 + KISS_RETRY_MAX; i++) {
        TEST_ASSERT_EQUAL(KR_OK, kissRateAdmit(c, now, 100, k, false, 0, BP_QUIET));
        kissRateCharge(c, now, 100, k);
        now += KISS_MIN_INTERVAL_MS + 1;
    }
    TEST_ASSERT_EQUAL(KR_RETRYCAP, kissRateAdmit(c, now, 100, k, false, 0, BP_QUIET));
}

// HASH-DRY-01: recorded values, pinned before the FNV-1a code moved into src/fnv1a.h. Bytes >= 0x80 included.
static void test_key_pinned_values(void)
{
    TEST_ASSERT_EQUAL_HEX32(0x805EEB8Eu, kissRateKey(':', "DK5EN-1", "hello", "01"));
    TEST_ASSERT_EQUAL_HEX32(0x5B5035F8u, kissRateKey(':', "", "", ""));
    TEST_ASSERT_EQUAL_HEX32(0x5B5035F8u, kissRateKey(':', nullptr, nullptr, nullptr));
    TEST_ASSERT_EQUAL_HEX32(0x5003D844u, kissRateKey('!', "\xE2\x81", "gr\xC3\xBC\xC3\x9F", "\x80"));
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_first_ok);
    RUN_TEST(test_key_includes_client_nn);
    RUN_TEST(test_interval);
    RUN_TEST(test_budget_and_window_roll);
    RUN_TEST(test_busy_beats_all);
    RUN_TEST(test_retry_cap);
    RUN_TEST(test_table_eviction_oldest);
    RUN_TEST(test_refused_changes_no_state);
    RUN_TEST(test_budget_single_frame_too_big);
    RUN_TEST(test_millis_wrap);
    RUN_TEST(test_verdict_code_every_verdict);
    RUN_TEST(test_send_result_code_every_bp_result);
    RUN_TEST(test_encode_ok_carries_msg_id_le);
    RUN_TEST(test_encode_wait_for_5_6_7);
    RUN_TEST(test_encode_no_wait_for_other_codes);
    RUN_TEST(test_key_pinned_values);
    return UNITY_END();
}
