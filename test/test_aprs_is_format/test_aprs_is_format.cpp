// Host tests for the APRS-IS line builders. Run: pio test -e native_aprswx
// The passcode below is a fictitious test value.
#include <unity.h>
#include <string.h>

#include "aprs_is_format.h"

#include "../../src/aprs_is_format.cpp"
#include "../../src/hmac_sha256.cpp"
#include "../../src/aprs_is_buf.h"
#include "../support/repo_file.h"
#include "../support/src_pin.h"
#include <string>

void setUp() {}
void tearDown() {}

static char out[200];

static void test_line_with_ssid()
{
    TEST_ASSERT_TRUE(aprsIsFormatWxLine(out, sizeof(out), "SO2MK-13", "5213.78N/02100.73E_.../...g...t071h45b10132"));
    TEST_ASSERT_EQUAL_STRING("SO2MK-13>APRS,TCPIP*:!5213.78N/02100.73E_.../...g...t071h45b10132", out);
}

static void test_line_call_trailing_spaces()
{
    TEST_ASSERT_TRUE(aprsIsFormatWxLine(out, sizeof(out), "SO2MK-13   ", "BODY"));
    TEST_ASSERT_EQUAL_STRING("SO2MK-13>APRS,TCPIP*:!BODY", out);
}

static void test_line_rejects_empty()
{
    TEST_ASSERT_FALSE(aprsIsFormatWxLine(out, sizeof(out), "", "BODY"));
    TEST_ASSERT_FALSE(aprsIsFormatWxLine(out, sizeof(out), "SO2MK", ""));
    TEST_ASSERT_FALSE(aprsIsFormatWxLine(out, 8, "SO2MK", "BODY"));
}

// Review finding 1: a call with header delimiters must never reach the line builders.
static void test_line_rejects_malformed_call()
{
    TEST_ASSERT_FALSE(aprsIsFormatWxLine(out, sizeof(out), "AB>X", "BODY"));
    TEST_ASSERT_EQUAL_STRING("", out);
    TEST_ASSERT_FALSE(aprsIsFormatWxLine(out, sizeof(out), "AB:X", "BODY"));
    TEST_ASSERT_FALSE(aprsIsFormatWxLine(out, sizeof(out), "AB,X", "BODY"));
    TEST_ASSERT_FALSE(aprsIsFormatWxLine(out, sizeof(out), "-5", "BODY"));
    TEST_ASSERT_FALSE(aprsIsFormatWxLine(out, sizeof(out), "ABCDEFG-1", "BODY"));
}

static void test_call_valid_accepts_plain_and_ssid()
{
    TEST_ASSERT_TRUE(aprsIsCallValid("SO2MK"));
    TEST_ASSERT_TRUE(aprsIsCallValid("SO2MK-13"));
    TEST_ASSERT_TRUE(aprsIsCallValid("SO2MK-1"));
    TEST_ASSERT_TRUE(aprsIsCallValid("OE1KBC-WX"));   // alphanumeric SSID (APRS-IS allows it)
    TEST_ASSERT_TRUE(aprsIsCallValid("ABCDEF-12"));   // 6 + 1 + 2 = 9 characters, the maximum
    TEST_ASSERT_TRUE(aprsIsCallValid("A"));
}

static void test_call_valid_rejects_header_breakers()
{
    TEST_ASSERT_FALSE(aprsIsCallValid("AB>X"));
    TEST_ASSERT_FALSE(aprsIsCallValid("AB:X"));
    TEST_ASSERT_FALSE(aprsIsCallValid("AB,X"));
    TEST_ASSERT_FALSE(aprsIsCallValid("AB X"));
    TEST_ASSERT_FALSE(aprsIsCallValid("AB*"));
    TEST_ASSERT_FALSE(aprsIsCallValid("AB/X"));
}

static void test_call_valid_rejects_bad_shape()
{
    TEST_ASSERT_FALSE(aprsIsCallValid(NULL));
    TEST_ASSERT_FALSE(aprsIsCallValid(""));
    TEST_ASSERT_FALSE(aprsIsCallValid("-5"));          // empty base
    TEST_ASSERT_FALSE(aprsIsCallValid("ABCDEFG-1"));   // base longer than 6
    TEST_ASSERT_FALSE(aprsIsCallValid("ABCDEFG"));
    TEST_ASSERT_FALSE(aprsIsCallValid("SO2MK-"));      // empty SSID
    TEST_ASSERT_FALSE(aprsIsCallValid("SO2MK-123"));   // SSID longer than 2
    TEST_ASSERT_FALSE(aprsIsCallValid("SO2MK-1-2"));   // second dash
    TEST_ASSERT_FALSE(aprsIsCallValid("so2mk"));       // lower case: the command upper-cases before storing
}

// Review finding 2 (option B): the WX call is required and must differ from the node call.
static void test_wx_call_requires_setting()
{
    char c[16];
    TEST_ASSERT_FALSE(aprsIsWxCall(c, sizeof(c), "", "SO2MK-12"));
    TEST_ASSERT_EQUAL_STRING("", c);
    TEST_ASSERT_FALSE(aprsIsWxCall(c, sizeof(c), " ", "SO2MK-12"));
    TEST_ASSERT_FALSE(aprsIsWxCall(c, sizeof(c), NULL, "SO2MK-12"));
}

static void test_wx_call_rejects_node_call()
{
    char c[16];
    TEST_ASSERT_FALSE(aprsIsWxCall(c, sizeof(c), "SO2MK-12", "SO2MK-12"));
    TEST_ASSERT_EQUAL_STRING("", c);
    TEST_ASSERT_FALSE(aprsIsWxCall(c, sizeof(c), "SO2MK-12 ", "SO2MK-12"));
}

static void test_wx_call_accepts_separate_ssid()
{
    char c[16];
    TEST_ASSERT_TRUE(aprsIsWxCall(c, sizeof(c), "SO2MK-13 ", "SO2MK-12"));
    TEST_ASSERT_EQUAL_STRING("SO2MK-13", c);
    TEST_ASSERT_TRUE(aprsIsWxCall(c, sizeof(c), "SO2MK-13", ""));   // no node call yet: still usable
    TEST_ASSERT_EQUAL_STRING("SO2MK-13", c);
}

static void test_wx_call_rejects_malformed()
{
    char c[16];
    TEST_ASSERT_FALSE(aprsIsWxCall(c, sizeof(c), "AB>X", "SO2MK-12"));
    TEST_ASSERT_FALSE(aprsIsWxCall(c, sizeof(c), "-5", "SO2MK-12"));
    TEST_ASSERT_FALSE(aprsIsWxCall(c, sizeof(c), "ABCDEFG-1", "SO2MK-12"));
}

static void test_login()
{
    TEST_ASSERT_TRUE(aprsIsFormatLogin(out, sizeof(out), "SO2MK-13", "00000", "4.40a"));
    TEST_ASSERT_EQUAL_STRING("user SO2MK-13 pass 00000 vers MeshCom 4.40a\r\n", out);
}

static void test_login_empty_pass_is_receive_only()
{
    TEST_ASSERT_TRUE(aprsIsFormatLogin(out, sizeof(out), "SO2MK-13", "", "4.40a"));
    TEST_ASSERT_NOT_NULL(strstr(out, "pass -1 "));
}

static void test_login_rejects_malformed_call()
{
    TEST_ASSERT_FALSE(aprsIsFormatLogin(out, sizeof(out), "AB>X", "00000", "4.40a"));
    TEST_ASSERT_EQUAL_STRING("", out);
    TEST_ASSERT_FALSE(aprsIsFormatLogin(out, sizeof(out), "AB,X", "00000", "4.40a"));
    TEST_ASSERT_FALSE(aprsIsFormatLogin(out, sizeof(out), "", "00000", "4.40a"));
}

// ---- per-cycle buffer block (src/aprs_is_buf.h) ----
static int g_alloc_calls, g_free_calls, g_fail_alloc;
static unsigned char g_seen[sizeof(AprsIsBuf)];
static bool g_seen_valid;

static void *hook_alloc(size_t n)
{
    g_alloc_calls++;
    if(g_fail_alloc)
        return NULL;
    void *p = malloc(n);
    memset(p, 0xA5, n);   // dirty heap: the helper must zero it itself
    return p;
}

static void hook_free(void *p)
{
    g_free_calls++;
    memcpy(g_seen, p, sizeof(g_seen));   // what the allocator would see at free()
    g_seen_valid = true;
    free(p);
}

static void buf_reset_hooks()
{
    g_alloc_calls = g_free_calls = g_fail_alloc = 0;
    g_seen_valid = false;
}

static void test_buf_alloc_is_zeroed()
{
    buf_reset_hooks();
    AprsIsBuf *b = NULL;
    TEST_ASSERT_TRUE(aprsIsBufAlloc(&b, hook_alloc));
    TEST_ASSERT_NOT_NULL(b);
    const unsigned char *p = (const unsigned char *)b;
    for(size_t i = 0; i < sizeof(AprsIsBuf); i++)
        TEST_ASSERT_EQUAL_UINT8(0, p[i]);
    TEST_ASSERT_EQUAL(sizeof(b->line), 200);
    TEST_ASSERT_EQUAL(sizeof(b->login), 96);
    TEST_ASSERT_EQUAL(sizeof(b->rx), 160);
    aprsIsBufRelease(&b, hook_free);
}

static void test_buf_release_wipes_and_nulls()
{
    buf_reset_hooks();
    AprsIsBuf *b = NULL;
    TEST_ASSERT_TRUE(aprsIsBufAlloc(&b, hook_alloc));
    memset(b->line, 'L', sizeof(b->line));
    memset(b->login, 'P', sizeof(b->login));
    memset(b->rx, 'R', sizeof(b->rx));
    b->rx_len = 77;
    aprsIsBufRelease(&b, hook_free);
    TEST_ASSERT_NULL(b);
    TEST_ASSERT_EQUAL(1, g_free_calls);
    TEST_ASSERT_TRUE(g_seen_valid);
    for(size_t i = 0; i < sizeof(g_seen); i++)
        TEST_ASSERT_EQUAL_UINT8(0, g_seen[i]);
}

static void test_buf_double_release_is_harmless()
{
    buf_reset_hooks();
    AprsIsBuf *b = NULL;
    aprsIsBufRelease(&b, hook_free);   // never allocated
    TEST_ASSERT_EQUAL(0, g_free_calls);
    TEST_ASSERT_TRUE(aprsIsBufAlloc(&b, hook_alloc));
    aprsIsBufRelease(&b, hook_free);
    aprsIsBufRelease(&b, hook_free);
    TEST_ASSERT_NULL(b);
    TEST_ASSERT_EQUAL(1, g_free_calls);
}

static void test_buf_no_memory_is_reported()
{
    buf_reset_hooks();
    g_fail_alloc = 1;
    AprsIsBuf *b = NULL;
    TEST_ASSERT_FALSE(aprsIsBufAlloc(&b, hook_alloc));
    TEST_ASSERT_NULL(b);
    aprsIsBufRelease(&b, hook_free);
    TEST_ASSERT_EQUAL(0, g_free_calls);
}

static void test_buf_alloc_twice_keeps_block()
{
    buf_reset_hooks();
    AprsIsBuf *b = NULL;
    TEST_ASSERT_TRUE(aprsIsBufAlloc(&b, hook_alloc));
    AprsIsBuf *first = b;
    TEST_ASSERT_TRUE(aprsIsBufAlloc(&b, hook_alloc));
    TEST_ASSERT_TRUE(first == b);
    TEST_ASSERT_EQUAL(1, g_alloc_calls);
    aprsIsBufRelease(&b, hook_free);
}

// Source pins: the three buffers must not come back as statics, the client must use the block and the volatile wipe.
static void test_client_has_no_static_cycle_buffers()
{
    const std::string src = repo_slurp("src/aprs_is_client.cpp");
    TEST_ASSERT_TRUE(src.find("static char s_line[") == std::string::npos);
    TEST_ASSERT_TRUE(src.find("static char s_login[") == std::string::npos);
    TEST_ASSERT_TRUE(src.find("static char s_rx[") == std::string::npos);
    // every ended cycle (sent, failed, aborted) goes through aprsIsReset(): it must release the block
    TEST_ASSERT_TRUE(src_has(src_fn_body(src, "static void aprsIsReset(void)"), "aprsIsBufRelease(&s_buf);"));
    // allocated before the line builder takes the wind window; both early returns after it release
    const std::string st = src_fn_body(src, "static AprsStart aprsIsStartCycle(void)");
    const char *const order[] = {"if(!aprsIsBufAlloc(&s_buf))\n        return APS_NOMEM;", "aprsWxBuildLine(", "aprsIsBufRelease(&s_buf);\n        return built;",
                                 "aprsIsFormatLogin(", "aprsIsBufRelease(&s_buf);\n        return APS_NOCALL;"};
    TEST_ASSERT_TRUE_MESSAGE(src_in_order(st, order, 5), "alloc / build / release order of aprsIsStartCycle");
    // GCC drops a memset right before free(): the release must use the volatile wipe
    const std::string rel = src_fn_body(repo_slurp("src/aprs_is_buf.h"), "static inline void aprsIsBufRelease(");
    const char *const wipe[] = {"hmac_sha256_detail::wipe(*slot, sizeof(AprsIsBuf));", "release(*slot);", "*slot = NULL;"};
    TEST_ASSERT_TRUE(src_in_order(rel, wipe, 3));
    TEST_ASSERT_FALSE(src_has(rel, "memset("));
    TEST_ASSERT_TRUE(src.find("APS_NOMEM") != std::string::npos);
    // the passcode wipe after sending is volatile, never a plain memset
    TEST_ASSERT_TRUE(src.find("memset(s_buf->login") == std::string::npos);
    TEST_ASSERT_TRUE(src.find("hmac_sha256_detail::wipe(s_buf->login") != std::string::npos);
}

// Wind: the own anemometer first, values from outside only without it. Direction and rain come from outside only.
static void test_gather_order_of_wind_and_rain()
{
    const std::string fn = src_fn_body(repo_slurp("src/aprs_is_client.cpp"), "static void aprsWxGather(AprsWxInputs *in, bool consume)");
    const char *const order[] = {"bWINDON && windActive()", "if(in->mph_avg < 0 && in->mph_gust < 0)",
                                 "extWxGet(EXTWX_WIND, now, &x))\n            in->mph_avg = aprsWxKmhToMph(x);",
                                 "extWxGet(EXTWX_GUST, now, &x))\n            in->mph_gust = aprsWxKmhToMph(x);",
                                 "in->wdir_deg = extWxGet(EXTWX_WDIR,", "in->rain1h_mm = extWxGet(EXTWX_RAIN1H,", "in->rain24h_mm = extWxGet(EXTWX_RAIN24H,"};
    TEST_ASSERT_TRUE(src_in_order(fn, order, 7));
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_line_with_ssid);
    RUN_TEST(test_line_call_trailing_spaces);
    RUN_TEST(test_line_rejects_empty);
    RUN_TEST(test_line_rejects_malformed_call);
    RUN_TEST(test_call_valid_accepts_plain_and_ssid);
    RUN_TEST(test_call_valid_rejects_header_breakers);
    RUN_TEST(test_call_valid_rejects_bad_shape);
    RUN_TEST(test_wx_call_requires_setting);
    RUN_TEST(test_wx_call_rejects_node_call);
    RUN_TEST(test_wx_call_accepts_separate_ssid);
    RUN_TEST(test_wx_call_rejects_malformed);
    RUN_TEST(test_login);
    RUN_TEST(test_login_empty_pass_is_receive_only);
    RUN_TEST(test_login_rejects_malformed_call);
    RUN_TEST(test_buf_alloc_is_zeroed);
    RUN_TEST(test_buf_release_wipes_and_nulls);
    RUN_TEST(test_buf_double_release_is_harmless);
    RUN_TEST(test_buf_no_memory_is_reported);
    RUN_TEST(test_buf_alloc_twice_keeps_block);
    RUN_TEST(test_client_has_no_static_cycle_buffers);
    RUN_TEST(test_gather_order_of_wind_and_rain);
    return UNITY_END();
}
