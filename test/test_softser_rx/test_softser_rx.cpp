// LIVE-HAZ-01 W1 (LIVE-07): bounded soft-serial line buffer, src/softser_rx.h.
#include <unity.h>
#include <string.h>
#include <stdio.h>
#define SOFTSER_PURE_ONLY 1
#include "softser_functions.h"   // LIVE-FU-03: non-blocking receiver (pure part)
#include "../support/repo_file.h"
#include <string>

void setUp(void) {}
void tearDown(void) {}

static void test_printable_flood_is_bounded(void)
{
    SoftserRx r;
    softserRxReset(&r);
    for (int i = 0; i < 10240; i++)
        softserRxPush(&r, 'A');
    TEST_ASSERT_EQUAL_UINT32(SOFTSER_RX_CAP - 1, (uint32_t)r.len);
    TEST_ASSERT_EQUAL_UINT32(10240 - (SOFTSER_RX_CAP - 1), r.dropped);
    TEST_ASSERT_EQUAL_CHAR(0, r.buf[r.len]);
    TEST_ASSERT_EQUAL_UINT32(r.len, (uint32_t)strlen(r.buf));
    TEST_ASSERT_FALSE(r.done);
}

static void test_nonprintable_rendering_matches_legacy(void)
{
    // legacy: (c < 0x20 || c > 0x7f) && c != 0x0d && c != 0x0a -> "<0x%02x>"
    SoftserRx r;
    softserRxReset(&r);
    softserRxPush(&r, 0x01);
    softserRxPush(&r, 0xff);
    softserRxPush(&r, 0x80);
    softserRxPush(&r, 0x0d);
    softserRxPush(&r, 0x0a);
    softserRxPush(&r, 0x7f);
    softserRxPush(&r, 'x');
    TEST_ASSERT_EQUAL_STRING("<0x01><0xff><0x80>\r\n\x7f" "x", r.buf);
    TEST_ASSERT_EQUAL_UINT32(0, r.dropped);

    // exhaustive against the legacy formula
    for (int b = 1; b < 256; b++) {
        softserRxReset(&r);
        softserRxPush(&r, (uint8_t)b);
        char exp[8] = {0};
        if ((b < 0x20 || b > 0x7f) && b != 0x0d && b != 0x0a)
            snprintf(exp, sizeof(exp), "<0x%02x>", b);
        else {
            exp[0] = (char)b;
        }
        TEST_ASSERT_EQUAL_STRING(exp, r.buf);
    }
}

static void test_rendering_never_split(void)
{
    SoftserRx r;
    softserRxReset(&r);
    for (int i = 0; i < SOFTSER_RX_CAP - 3; i++)
        softserRxPush(&r, 'A');
    TEST_ASSERT_EQUAL_UINT32(SOFTSER_RX_CAP - 3, (uint32_t)r.len);
    softserRxPush(&r, 0x01);
    TEST_ASSERT_EQUAL_UINT32(SOFTSER_RX_CAP - 3, (uint32_t)r.len);
    TEST_ASSERT_EQUAL_UINT32(1, r.dropped);
    TEST_ASSERT_EQUAL_CHAR(0, r.buf[r.len]);
    // a printable byte still fits afterwards
    softserRxPush(&r, 'B');
    TEST_ASSERT_EQUAL_UINT32(SOFTSER_RX_CAP - 2, (uint32_t)r.len);
    TEST_ASSERT_EQUAL_UINT32(1, r.dropped);
}

static void test_rendering_exact_fit(void)
{
    SoftserRx r;
    softserRxReset(&r);
    for (int i = 0; i < SOFTSER_RX_CAP - 1 - 6; i++)
        softserRxPush(&r, 'A');
    softserRxPush(&r, 0x01);
    TEST_ASSERT_EQUAL_UINT32(SOFTSER_RX_CAP - 1, (uint32_t)r.len);
    TEST_ASSERT_EQUAL_UINT32(0, r.dropped);
    TEST_ASSERT_EQUAL_CHAR(0, r.buf[r.len]);
}

static void test_nul_ends_line(void)
{
    SoftserRx r;
    softserRxReset(&r);
    softserRxPush(&r, 'h');
    softserRxPush(&r, 'i');
    softserRxPush(&r, 0x00);
    TEST_ASSERT_TRUE(r.done);
    softserRxPush(&r, 'x');
    softserRxPush(&r, 0x01);
    TEST_ASSERT_EQUAL_STRING("hi", r.buf);
    TEST_ASSERT_EQUAL_UINT32(2, (uint32_t)r.len);
    TEST_ASSERT_EQUAL_UINT32(0, r.dropped);
}

static void test_reset_clears(void)
{
    SoftserRx r;
    memset(&r, 0xAA, sizeof(r));
    softserRxReset(&r);
    TEST_ASSERT_EQUAL_UINT32(0, (uint32_t)r.len);
    TEST_ASSERT_EQUAL_UINT32(0, r.dropped);
    TEST_ASSERT_FALSE(r.done);
    TEST_ASSERT_EQUAL_CHAR(0, r.buf[0]);
    softserRxPush(&r, 'a');
    softserRxPush(&r, 0);
    softserRxReset(&r);
    TEST_ASSERT_FALSE(r.done);
    TEST_ASSERT_EQUAL_STRING("", r.buf);
}

// ---- LIVE-FU-03: non-blocking receive state machine ----------------------
struct FakeUart {
    const uint8_t *data;
    size_t n, pos;
    int reads;
};
static int fakeRead(void *ctx)
{
    FakeUart *u = (FakeUart *)ctx;
    u->reads++;
    if (u->pos >= u->n)
        return -1;
    return u->data[u->pos++];
}

static void test_poll_idle_when_not_started(void)
{
    SoftserRecv s;
    memset(&s, 0xAA, sizeof(s));
    softserRecvInit(&s);
    FakeUart u = { (const uint8_t *)"x", 1, 0, 0 };
    TEST_ASSERT_EQUAL_INT(SOFTSER_POLL_IDLE, softserRecvPoll(&s, 100, fakeRead, &u, 64));
    TEST_ASSERT_EQUAL_INT(0, u.reads);
}

static void test_poll_no_data_returns_pending_immediately(void)
{
    SoftserRecv s;
    softserRecvStart(&s, 1000);
    FakeUart u = { (const uint8_t *)"", 0, 0, 0 };
    // the legacy reader spun here for up to 6 s; one poll must return at once
    TEST_ASSERT_EQUAL_INT(SOFTSER_POLL_PENDING, softserRecvPoll(&s, 1001, fakeRead, &u, 64));
    TEST_ASSERT_EQUAL_INT(1, u.reads);
}

static void test_poll_line_spans_calls(void)
{
    SoftserRecv s;
    softserRecvStart(&s, 0);
    FakeUart a = { (const uint8_t *)"ab", 2, 0, 0 };
    TEST_ASSERT_EQUAL_INT(SOFTSER_POLL_PENDING, softserRecvPoll(&s, 10, fakeRead, &a, 64));
    FakeUart b = { (const uint8_t *)"cd\0zz", 5, 0, 0 };
    TEST_ASSERT_EQUAL_INT(SOFTSER_POLL_DONE, softserRecvPoll(&s, 20, fakeRead, &b, 64));
    TEST_ASSERT_EQUAL_STRING("abcd", s.rx.buf);
    TEST_ASSERT_EQUAL_UINT32(3, (uint32_t)b.pos);
    TEST_ASSERT_EQUAL_INT(SOFTSER_POLL_IDLE, softserRecvPoll(&s, 30, fakeRead, &b, 64));
}

static void test_poll_byte_budget_bounds_one_call(void)
{
    uint8_t flood[1000];
    memset(flood, 'a', sizeof(flood));
    SoftserRecv s;
    softserRecvStart(&s, 0);
    FakeUart u = { flood, sizeof(flood), 0, 0 };
    softserRecvPoll(&s, 1, fakeRead, &u, 32);
    TEST_ASSERT_TRUE(u.reads <= 32);
}

// a single poll must take everything the UART holds (up to the line cap), not 64 bytes
static void test_poll_drains_all_available_in_one_call(void)
{
    uint8_t data[200];
    memset(data, 'b', sizeof(data));
    SoftserRecv s;
    softserRecvStart(&s, 0);
    FakeUart u = { data, sizeof(data), 0, 0 };
    TEST_ASSERT_EQUAL_INT(SOFTSER_POLL_PENDING, softserRecvPoll(&s, 1, fakeRead, &u, SOFTSER_POLL_MAX_BYTES));
    TEST_ASSERT_EQUAL_UINT32(200, (uint32_t)u.pos);
    TEST_ASSERT_TRUE(SOFTSER_POLL_MAX_BYTES > SOFTSER_RX_CAP);
    TEST_ASSERT_TRUE(SOFTSER_ESP_RXBUF >= SOFTSER_RX_CAP);
    TEST_ASSERT_TRUE(SOFTSER_ESP_ISRBUF >= 6 * SOFTSER_ESP_RXBUF);
}

static void test_poll_cap_finishes_line(void)
{
    uint8_t flood[1000];
    memset(flood, 'a', sizeof(flood));
    SoftserRecv s;
    softserRecvStart(&s, 0);
    FakeUart u = { flood, sizeof(flood), 0, 0 };
    SoftserPollState st = SOFTSER_POLL_PENDING;
    for (int i = 0; i < 40 && st == SOFTSER_POLL_PENDING; i++)
        st = softserRecvPoll(&s, 1, fakeRead, &u, 64);
    TEST_ASSERT_EQUAL_INT(SOFTSER_POLL_CAP, st);
    TEST_ASSERT_EQUAL_UINT32(SOFTSER_RX_CAP - 1, (uint32_t)strlen(s.rx.buf));
}

static void test_poll_timeout_finishes_with_partial(void)
{
    SoftserRecv s;
    softserRecvStart(&s, 4000000000u);   // across the uint32 millis wrap
    FakeUart u = { (const uint8_t *)"par", 3, 0, 0 };
    TEST_ASSERT_EQUAL_INT(SOFTSER_POLL_PENDING, softserRecvPoll(&s, 4000000100u, fakeRead, &u, 64));
    FakeUart none = { (const uint8_t *)"", 0, 0, 0 };
    uint32_t after = 4000000000u + SOFTSER_RX_TIMEOUT_MS + 1u;   // wraps past 2^32
    TEST_ASSERT_EQUAL_INT(SOFTSER_POLL_TIMEOUT, softserRecvPoll(&s, after, fakeRead, &none, 64));
    TEST_ASSERT_EQUAL_STRING("par", s.rx.buf);
}

// ---- LIVE-FU-03 rework: source pins on the board-only glue ----------------
// The glue (SoftwareSerial / Serial1 calls) cannot run on the host, so these
// read src/softser_functions.cpp and pin the properties the bench must see.
static std::string fnBody(const std::string &s, const char *sig)
{
    size_t a = s.find(sig);
    TEST_ASSERT_TRUE_MESSAGE(a != std::string::npos, sig);
    size_t b = s.find("\n}\n", a);
    TEST_ASSERT_TRUE_MESSAGE(b != std::string::npos, "function end not found");
    return s.substr(a, b - a);
}
static bool has(const std::string &s, const char *n) { return s.find(n) != std::string::npos; }

static void test_src_getsoftser_does_not_block(void)
{
    std::string body = fnBody(repo_slurp("src/softser_functions.cpp"), "bool getSOFTSER()");
    TEST_ASSERT_FALSE_MESSAGE(has(body, "while"), "getSOFTSER loops again (blocking reader)");
    TEST_ASSERT_FALSE_MESSAGE(has(body, "6000"), "getSOFTSER has the 6 s wait again");
    TEST_ASSERT_FALSE_MESSAGE(has(body, "delay("), "getSOFTSER delays");
    TEST_ASSERT_TRUE_MESSAGE(has(body, "softserRecvStart("), "getSOFTSER does not arm the receiver");
}

static void test_src_appsoftser_polls(void)
{
    std::string body = fnBody(repo_slurp("src/softser_functions.cpp"), "bool appSOFTSER(int ID)");
    TEST_ASSERT_TRUE_MESSAGE(has(body, "pollSOFTSER()"), "appSOFTSER does not poll the receiver");
}

// bytes were lost: SoftwareSerial default RX buffer is 64, the poll read at most 64 per loop pass
static void test_src_esp_rx_buffer_is_explicit(void)
{
    std::string src = repo_slurp("src/softser_functions.cpp");
    size_t a = src.find("SOFTSER.begin(");
    TEST_ASSERT_TRUE_MESSAGE(a != std::string::npos, "SOFTSER.begin not found");
    std::string call = src.substr(a, src.find(';', a) - a);
    TEST_ASSERT_TRUE_MESSAGE(has(call, "SOFTSER_ESP_RXBUF"), "SOFTSER.begin without explicit RX buffer");
    TEST_ASSERT_TRUE_MESSAGE(has(call, "SOFTSER_ESP_ISRBUF"), "SOFTSER.begin without explicit ISR buffer");
}

static void test_src_poll_drains_all_available(void)
{
    std::string body = fnBody(repo_slurp("src/softser_functions.cpp"), "static void pollSOFTSER()\n{");
    TEST_ASSERT_TRUE_MESSAGE(has(body, "SOFTSER_POLL_MAX_BYTES"), "poll budget is not the named constant");
    TEST_ASSERT_FALSE_MESSAGE(has(body, "NULL, 64)"), "poll reads at most 64 bytes per pass again");
}

// an app trigger during an active receive was dropped silently
static void test_src_trigger_during_receive_is_deferred(void)
{
    std::string src = repo_slurp("src/softser_functions.cpp");
    std::string loopFn = fnBody(src, "bool loopSOFTSER(int ID)");
    size_t act = loopFn.find("softserRecv.active");
    TEST_ASSERT_TRUE_MESSAGE(act != std::string::npos, "no active-receive guard");
    std::string guard = loopFn.substr(act, 300);
    TEST_ASSERT_TRUE_MESSAGE(has(guard, "softserPending = true"), "trigger during receive is not remembered");
    TEST_ASSERT_TRUE_MESSAGE(has(guard, "io.softser what=query why=rx_busy"), "trigger during receive is not logged");
    std::string appFn = fnBody(src, "bool appSOFTSER(int ID)");
    TEST_ASSERT_TRUE_MESSAGE(has(appFn, "softserPending"), "pending query is never run");
}

// the stale-byte drain ran after the command was written and could eat the reply
static void test_src_stale_drain_before_command_write(void)
{
    std::string src = repo_slurp("src/softser_functions.cpp");
    std::string getFn = fnBody(src, "bool getSOFTSER()");
    TEST_ASSERT_FALSE_MESSAGE(has(getFn, "softserReadByte("), "getSOFTSER still drains after the command");
    std::string sendFn = fnBody(src, "bool sendSOFTSER(char cText[100])");
    size_t drain = sendFn.find("softserDrainStale(");
    size_t cmd = sendFn.find("\"%s\\r\"");
    TEST_ASSERT_TRUE_MESSAGE(drain != std::string::npos, "sendSOFTSER does not drain stale bytes");
    TEST_ASSERT_TRUE_MESSAGE(cmd != std::string::npos, "command write not found");
    TEST_ASSERT_TRUE_MESSAGE(drain < cmd, "drain is not before the command write");
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_printable_flood_is_bounded);
    RUN_TEST(test_nonprintable_rendering_matches_legacy);
    RUN_TEST(test_rendering_never_split);
    RUN_TEST(test_rendering_exact_fit);
    RUN_TEST(test_nul_ends_line);
    RUN_TEST(test_reset_clears);
    RUN_TEST(test_poll_idle_when_not_started);
    RUN_TEST(test_poll_no_data_returns_pending_immediately);
    RUN_TEST(test_poll_line_spans_calls);
    RUN_TEST(test_poll_byte_budget_bounds_one_call);
    RUN_TEST(test_poll_drains_all_available_in_one_call);
    RUN_TEST(test_poll_cap_finishes_line);
    RUN_TEST(test_poll_timeout_finishes_with_partial);
    RUN_TEST(test_src_getsoftser_does_not_block);
    RUN_TEST(test_src_appsoftser_polls);
    RUN_TEST(test_src_esp_rx_buffer_is_explicit);
    RUN_TEST(test_src_poll_drains_all_available);
    RUN_TEST(test_src_trigger_during_receive_is_deferred);
    RUN_TEST(test_src_stale_drain_before_command_write);
    return UNITY_END();
}
