// LIVE-FU-03 (c): ArduinoJson overflow checks. A document that overflowed
// (allocation failed) or that does not fit its output buffer must not be
// emitted; the builders return 0 and leave an empty string.
//
// Shared-main note: Unity needs ONE main per suite. test_parse_checks.cpp (F1b)
// owns main(); this file exposes run_json_overflow_tests(), called from that main.

#include <unity.h>
#include <string.h>
#include <stdio.h>

#include <ArduinoJson.h>
#include <ble_json_frame.h>
#include <extern_msg_json.h>
#include <extern_notice_json.h>
#include <extern_tele_json.h>


// Allocator that always fails: every JsonDocument built on it overflows.
struct FailAlloc : ArduinoJson::Allocator
{
    void *allocate(size_t) override { return nullptr; }
    void deallocate(void *) override {}
    void *reallocate(void *, size_t) override { return nullptr; }
};

static void test_msg_oversized_not_emitted(void)
{
    static char big[600];
    memset(big, 'a', sizeof(big) - 1);
    char out[200];
    memset(out, 'X', sizeof(out));
    size_t n = externMsgJson(out, sizeof(out), "lora", "DK5EN-1", "9999", big, "AABBCCDD",
                             nullptr, 35, "p", -90, 5, 43, 0x03, 3);
    TEST_ASSERT_EQUAL_UINT(0, (unsigned)n);
    TEST_ASSERT_EQUAL_CHAR(0, out[0]);
}

static void test_msg_fits_still_emitted(void)
{
    char out[EXTERN_MSG_JSON_BUF];
    size_t n = externMsgJson(out, sizeof(out), "lora", "DK5EN-1", "9999", "hi", "AABBCCDD",
                             nullptr, 35, "p", -90, 5, 43, 0x03, 3);
    TEST_ASSERT_GREATER_THAN_UINT(0, (unsigned)n);
    TEST_ASSERT_EQUAL_UINT(strlen(out), (unsigned)n);
}

static void test_notice_oversized_not_emitted(void)
{
    static char big[600];
    memset(big, 'b', sizeof(big) - 1);
    char out[200];
    memset(out, 'X', sizeof(out));
    size_t n = externNoticeJson(out, sizeof(out), "DK5EN-99", 35, "p", 0x1234u, big, "*");
    TEST_ASSERT_EQUAL_UINT(0, (unsigned)n);
    TEST_ASSERT_EQUAL_CHAR(0, out[0]);
}

static void test_tele_too_small_not_emitted(void)
{
    char out[40];
    memset(out, 'X', sizeof(out));
    TEST_ASSERT_EQUAL_UINT(0, (unsigned)externTeleJsonNode(out, sizeof(out), "DK5EN-1",
                                                           1, 2, 3, 4, 5, 6, 7, "0101"));
    TEST_ASSERT_EQUAL_CHAR(0, out[0]);
    memset(out, 'X', sizeof(out));
    TEST_ASSERT_EQUAL_UINT(0, (unsigned)externTeleJsonLora(out, sizeof(out), "DK5EN-1", 90,
                                                           1, 2, 3, 4, 5, 6, 7, 8, "0101", 1.5f));
    TEST_ASSERT_EQUAL_CHAR(0, out[0]);
}

static void test_doc_fits_flags_alloc_failure(void)
{
    FailAlloc alloc;
    JsonDocument doc(&alloc);
    doc["TYP"] = "MH";
    doc["CALL"] = "DK5EN-1";
    TEST_ASSERT_TRUE(doc.overflowed());
    bool warned = false;
    TEST_ASSERT_FALSE(jsonDocFits(doc, 4096, "test", warned));
    TEST_ASSERT_TRUE(warned);
}

// cap includes the terminating NUL: a document of measureJson == cap-1 bytes is emitted, == cap is refused.
static void test_doc_fits_boundary(void)
{
    JsonDocument doc;
    doc["TYP"] = "MH";
    doc["CALL"] = "DK5EN-1";
    const size_t len = measureJson(doc);
    TEST_ASSERT_FALSE(doc.overflowed());
    bool warned = false;
    TEST_ASSERT_TRUE(jsonDocFits(doc, len + 1, "test", warned));    // len == cap - 1: emitted
    TEST_ASSERT_FALSE(warned);
    TEST_ASSERT_FALSE(jsonDocFits(doc, len, "test", warned));       // len == cap: refused
    TEST_ASSERT_TRUE(warned);
    warned = false;
    TEST_ASSERT_FALSE(jsonDocFits(doc, len - 1, "test", warned));   // len == cap + 1: refused
    // the emitted size really fits: serializeJson into a cap-sized buffer keeps the NUL
    char buf[64];
    TEST_ASSERT_TRUE(len + 1 <= sizeof(buf));
    TEST_ASSERT_EQUAL_UINT(len, (unsigned)serializeJson(doc, buf, len + 1));
    TEST_ASSERT_EQUAL_UINT(len, (unsigned)strlen(buf));
}

static void test_failsoft_overflowed_doc_returns_zero(void)
{
    FailAlloc alloc;
    JsonDocument doc(&alloc);
    doc["TYP"] = "MH";
    uint8_t buf[256];
    memset(buf, 0, sizeof(buf));
    buf[0] = 0x44;
    TEST_ASSERT_EQUAL_UINT16(0, bleJsonFrameFailSoft(doc, buf, sizeof(buf), 244));
}

void run_json_overflow_tests(void)
{
    RUN_TEST(test_msg_oversized_not_emitted);
    RUN_TEST(test_msg_fits_still_emitted);
    RUN_TEST(test_notice_oversized_not_emitted);
    RUN_TEST(test_tele_too_small_not_emitted);
    RUN_TEST(test_doc_fits_flags_alloc_failure);
    RUN_TEST(test_doc_fits_boundary);
    RUN_TEST(test_failsoft_overflowed_doc_returns_zero);
}

