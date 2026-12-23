// IMPL-1217 W3 / LIVE-I2C-01: checked bq27220 register helpers (src/t-deck-pro/bq27220.h, pure part).
// The fake bus is bq27220-specific (it records the stop flag of endTransmission, because the gauge
// read is stop-then-read, unlike i2c_bus.h's repeated start). test_i2c_bus keeps its FakeWire inside
// its own test file, so it cannot be included here (shared-module request filed in the report).
#include <unity.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#define BQ27220_PURE_ONLY 1
#include "t-deck-pro/bq27220.h"
#include "../support/repo_file.h"
#include <string>

struct FakeBqWire
{
    int endTxResult = 0;        // endTransmission() result
    size_t reqReturn = 2;       // requestFrom() result
    uint8_t data[8] = {0};
    size_t rd = 0;
    bool failRead = false;      // read() returns -1 at failIdx
    size_t failIdx = 0;
    bool lastStop = false;
    int endTxCalls = 0, reqCalls = 0;
    uint8_t written[8] = {0};
    size_t nWritten = 0;

    void beginTransmission(uint8_t) { nWritten = 0; }
    size_t write(uint8_t b) { if (nWritten < sizeof written) written[nWritten++] = b; return 1; }
    uint8_t endTransmission(bool stop = true) { endTxCalls++; lastStop = stop; return (uint8_t)endTxResult; }
    size_t requestFrom(uint8_t, uint8_t) { reqCalls++; rd = 0; return reqReturn; }
    int read()
    {
        if (failRead && rd == failIdx) { rd++; return -1; }
        return rd < sizeof data ? data[rd++] : -1;
    }
};

void setUp(void) {}
void tearDown(void) {}

static void test_read_ok(void)
{
    FakeBqWire w; w.data[0] = 0x34; w.data[1] = 0x12;
    uint8_t d[2] = {0, 0};
    TEST_ASSERT_TRUE(bq27220ReadBytes(w, 0x55, 0x08, d, 2));
    TEST_ASSERT_EQUAL_HEX8(0x34, d[0]);
    TEST_ASSERT_EQUAL_HEX8(0x12, d[1]);
    TEST_ASSERT_EQUAL_HEX8(0x08, w.written[0]);
    TEST_ASSERT_TRUE(w.lastStop);   // gauge read is stop-then-read
}

static void test_read_nack_is_false_and_skips_request(void)
{
    FakeBqWire w; w.endTxResult = 2;
    uint8_t d[2] = {0, 0};
    TEST_ASSERT_FALSE(bq27220ReadBytes(w, 0x55, 0x08, d, 2));
    TEST_ASSERT_EQUAL_INT(0, w.reqCalls);
}

static void test_read_short_is_false(void)
{
    FakeBqWire w; w.reqReturn = 1;
    uint8_t d[2] = {0, 0};
    TEST_ASSERT_FALSE(bq27220ReadBytes(w, 0x55, 0x08, d, 2));
}

static void test_read_minus_one_is_false(void)
{
    FakeBqWire w; w.failRead = true; w.failIdx = 1;
    uint8_t d[2] = {0, 0};
    TEST_ASSERT_FALSE(bq27220ReadBytes(w, 0x55, 0x08, d, 2));
}

static void test_write_ok_and_nack(void)
{
    FakeBqWire w; const uint8_t b[2] = {0xAA, 0xBB};
    TEST_ASSERT_TRUE(bq27220WriteBytes(w, 0x55, 0x00, b, 2));
    TEST_ASSERT_EQUAL_HEX8(0x00, w.written[0]);
    TEST_ASSERT_EQUAL_HEX8(0xAA, w.written[1]);
    TEST_ASSERT_EQUAL_HEX8(0xBB, w.written[2]);
    FakeBqWire n; n.endTxResult = 3;
    TEST_ASSERT_FALSE(bq27220WriteBytes(n, 0x55, 0x00, b, 2));
}

static void test_u16_ok_updates_cache(void)
{
    FakeBqWire w; w.data[0] = 0x34; w.data[1] = 0x12;
    Bq27220Cache c; bq27220CacheInit(&c);
    bool ok = false;
    TEST_ASSERT_EQUAL_HEX16(0x1234, bq27220ReadU16(w, 0x55, 0x08, &c, &ok));
    TEST_ASSERT_TRUE(ok);
}

static void test_u16_failure_keeps_last_good(void)
{
    FakeBqWire w; w.data[0] = 0x34; w.data[1] = 0x12;
    Bq27220Cache c; bq27220CacheInit(&c);
    bool ok = false;
    bq27220ReadU16(w, 0x55, 0x08, &c, &ok);
    w.endTxResult = 2;   // gauge stops answering
    TEST_ASSERT_EQUAL_HEX16(0x1234, bq27220ReadU16(w, 0x55, 0x08, &c, &ok));
    TEST_ASSERT_FALSE(ok);
}

static void test_u16_failure_without_history_is_zero_not_garbage(void)
{
    FakeBqWire w; w.endTxResult = 2; w.data[0] = 0xEE; w.data[1] = 0xEE;
    Bq27220Cache c; bq27220CacheInit(&c);
    bool ok = true;
    TEST_ASSERT_EQUAL_HEX16(0, bq27220ReadU16(w, 0x55, 0x08, &c, &ok));
    TEST_ASSERT_FALSE(ok);
}

static void test_u16_cache_is_per_register(void)
{
    FakeBqWire w; Bq27220Cache c; bq27220CacheInit(&c); bool ok;
    w.data[0] = 0x11; w.data[1] = 0x00;
    bq27220ReadU16(w, 0x55, 0x08, &c, &ok);
    w.data[0] = 0x22; w.data[1] = 0x00;
    bq27220ReadU16(w, 0x55, 0x1C, &c, &ok);
    w.endTxResult = 2;
    TEST_ASSERT_EQUAL_HEX16(0x11, bq27220ReadU16(w, 0x55, 0x08, &c, &ok));
    TEST_ASSERT_EQUAL_HEX16(0x22, bq27220ReadU16(w, 0x55, 0x1C, &c, &ok));
}

static void test_cache_full_never_overflows(void)
{
    FakeBqWire w; Bq27220Cache c; bq27220CacheInit(&c); bool ok;
    for (int r = 0; r < 100; r++)
        bq27220ReadU16(w, 0x55, (uint8_t)r, &c, &ok);   // far more registers than slots
    TEST_ASSERT_TRUE(ok);
}

// ---- source pins on the board-only gauge sequences (Wire cannot run on the host) ----
static std::string fnBody(const std::string &s, const char *sig)
{
    size_t a = s.find(sig);
    TEST_ASSERT_TRUE_MESSAGE(a != std::string::npos, sig);
    size_t b = s.find("\n}\n", a);
    TEST_ASSERT_TRUE_MESSAGE(b != std::string::npos, "function end not found");
    return s.substr(a, b - a);
}
static bool has(const std::string &s, const char *n) { return s.find(n) != std::string::npos; }

// one NACK in parameterCheck made result false, the exit command was skipped and the gauge stayed in config-update mode
static void test_src_cfg_update_always_exited(void)
{
    std::string body = fnBody(repo_slurp("src/t-deck-pro/bq27220.cpp"), "bool BQ27220::dateMemoryCheck(");
    TEST_ASSERT_FALSE_MESSAGE(has(body, "if(update && result)"), "exit command only sent when every parameter check passed");
    TEST_ASSERT_TRUE_MESSAGE(has(body, "if(update)"), "no unconditional exit of the update mode");
    TEST_ASSERT_TRUE(has(body, "Control_EXIT_CFG_UPDATE_REINIT"));
}

static void test_src_seal_unseal_check_status_read(void)
{
    std::string src = repo_slurp("src/t-deck-pro/bq27220.cpp");
    const char *fns[2] = { "bool BQ27220::sealAccess(", "bool BQ27220::unsealAccess(" };
    for (int i = 0; i < 2; i++) {
        std::string body = fnBody(src, fns[i]);
        TEST_ASSERT_FALSE_MESSAGE(has(body, "        getOperationStatus(&operat);"), fns[i]);
        TEST_ASSERT_TRUE_MESSAGE(has(body, "if(!getOperationStatus(&operat))"), fns[i]);
    }
}

// the gauge may enter config-update mode after the wait gave up: the timeout path must send the exit command too
static void test_src_cfg_update_timeout_exits(void)
{
    std::string body = fnBody(repo_slurp("src/t-deck-pro/bq27220.cpp"), "bool BQ27220::dateMemoryCheck(");
    size_t t = body.find("batt.fail what=cfg_enter why=mode");
    TEST_ASSERT_TRUE(t != std::string::npos);
    size_t ret = body.find("return false;", t);
    size_t ex = body.find("Control_EXIT_CFG_UPDATE_REINIT", t);
    TEST_ASSERT_TRUE_MESSAGE(ex != std::string::npos && ex < ret, "timeout path returns without the exit command");
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_read_ok);
    RUN_TEST(test_read_nack_is_false_and_skips_request);
    RUN_TEST(test_read_short_is_false);
    RUN_TEST(test_read_minus_one_is_false);
    RUN_TEST(test_write_ok_and_nack);
    RUN_TEST(test_u16_ok_updates_cache);
    RUN_TEST(test_u16_failure_keeps_last_good);
    RUN_TEST(test_u16_failure_without_history_is_zero_not_garbage);
    RUN_TEST(test_u16_cache_is_per_register);
    RUN_TEST(test_cache_full_never_overflows);
    RUN_TEST(test_src_cfg_update_always_exited);
    RUN_TEST(test_src_seal_unseal_check_status_read);
    RUN_TEST(test_src_cfg_update_timeout_exits);
    return UNITY_END();
}
