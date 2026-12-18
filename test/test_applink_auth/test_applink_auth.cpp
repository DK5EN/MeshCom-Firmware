#include <unity.h>
#include <string.h>
#include <stdio.h>
#include "applink_auth.h"
#include "../support/repo_file.h"
#include "../support/src_pin.h"

void setUp(void) {}
void tearDown(void) {}

static void nonce_seq(uint8_t n[APPLINK_NONCE_LEN])
{
    for (int i = 0; i < APPLINK_NONCE_LEN; i++)
        n[i] = (uint8_t)i;
}

static void to_hex(const uint8_t *b, size_t n, char *o)
{
    hexLower(b, n, o);
}

void test_mac_vector(void)
{
    uint8_t n[16], mac[32];
    char hex[65];
    nonce_seq(n);
    TEST_ASSERT_TRUE(alAuthExpectedMac("secret", n, mac));
    to_hex(mac, 32, hex);
    // python3: hmac.new(b'secret', b'MCAPPLINK1'+bytes(range(16)), sha256).hexdigest()
    TEST_ASSERT_EQUAL_STRING("d9682ef87ae8fab2245f1e213ad150c0c66f4d4eeae96883339c22f3f1e9a4c0", hex);
}

void test_trailing_spaces_stripped(void)
{
    uint8_t n[16], a[32], b[32];
    nonce_seq(n);
    TEST_ASSERT_TRUE(alAuthExpectedMac("secret", n, a));
    TEST_ASSERT_TRUE(alAuthExpectedMac("secret    ", n, b));
    TEST_ASSERT_EQUAL_MEMORY(a, b, 32);
    TEST_ASSERT_TRUE(alAuthCheck(a, "secret   ", n));
}

void test_empty_password_refused(void)
{
    uint8_t n[16], a[32];
    nonce_seq(n);
    TEST_ASSERT_FALSE(alAuthExpectedMac("", n, a));
    TEST_ASSERT_FALSE(alAuthExpectedMac("      ", n, a));
    TEST_ASSERT_FALSE(alAuthExpectedMac(NULL, n, a));
    memset(a, 0, 32);
    TEST_ASSERT_FALSE(alAuthCheck(a, "", n));
}

void test_challenge_exact(void)
{
    uint8_t n[16];
    char o[256];
    nonce_seq(n);
    size_t l = alAuthChallengeJson(n, "DK5EN-1", "4.35a.11.21", "HELTEC_V3", o, sizeof(o));
    const char *want = "{\"t\":\"chal\",\"v\":2,\"nonce\":\"000102030405060708090a0b0c0d0e0f\","
                       "\"call\":\"DK5EN-1\",\"fw\":\"4.35a.11.21\",\"hw\":\"HELTEC_V3\"}";
    TEST_ASSERT_EQUAL_STRING(want, o);
    TEST_ASSERT_EQUAL_UINT32(strlen(want), l);
}

void test_challenge_escaping_and_small_buffer(void)
{
    uint8_t n[16];
    char o[256];
    nonce_seq(n);
    alAuthChallengeJson(n, "a\"b\\c\n\x01", "f", "h", o, sizeof(o));
    TEST_ASSERT_NOT_NULL(strstr(o, "\"call\":\"a\\\"b\\\\c\",\"fw\""));
    size_t full = alAuthChallengeJson(n, "x", "y", "z", o, sizeof(o));
    char small[64];
    TEST_ASSERT_EQUAL_UINT32(0, alAuthChallengeJson(n, "x", "y", "z", small, sizeof(small)));
    TEST_ASSERT_EQUAL_UINT32(0, alAuthChallengeJson(n, "x", "y", "z", o, full)); // no room for NUL
    TEST_ASSERT_EQUAL_UINT32(full, alAuthChallengeJson(n, "x", "y", "z", o, full + 1));
}

void test_small_messages(void)
{
    char o[128];
    const char *ok257 = "{\"t\":\"ok\",\"mtu\":257,\"caps\":[\"bye\",\"status\"],\"boot\":305419896}";
    TEST_ASSERT_EQUAL_UINT32(strlen(ok257), alAuthOkJson(257, 0x12345678u, false, o, sizeof(o)));
    TEST_ASSERT_EQUAL_STRING(ok257, o);
    alAuthOkJson(0, 0, false, o, sizeof(o));
    TEST_ASSERT_EQUAL_STRING("{\"t\":\"ok\",\"mtu\":0,\"caps\":[\"bye\",\"status\"]}", o);
    alAuthOkJson(257, 4294967295u, false, o, sizeof(o));
    TEST_ASSERT_NOT_NULL(strstr(o, "\"boot\":4294967295}"));
    alAuthErrJson("auth", o, sizeof(o));
    TEST_ASSERT_EQUAL_STRING("{\"t\":\"err\",\"code\":\"auth\"}", o);
    alHbJson(o, sizeof(o));
    TEST_ASSERT_EQUAL_STRING("{\"t\":\"hb\"}", o);
    alByeJson("takeover", 0, NULL, NULL, o, sizeof(o));
    TEST_ASSERT_EQUAL_STRING("{\"t\":\"bye\",\"reason\":\"takeover\"}", o);
    TEST_ASSERT_EQUAL_UINT32(0, alHbJson(o, 5));
}

static const char *HEX64 = "d9682ef87ae8fab2245f1e213ad150c0c66f4d4eeae96883339c22f3f1e9a4c0";

static AlCtl parse(const char *s, uint8_t *mac)
{
    return alCtlParse(s, strlen(s), mac);
}

void test_parse_auth_ok_and_uppercase(void)
{
    uint8_t mac[32], n[16], want[32];
    nonce_seq(n);
    alAuthExpectedMac("secret", n, want);
    char j[200];
    snprintf(j, sizeof(j), "{\"t\":\"auth\",\"mac\":\"%s\"}", HEX64);
    memset(mac, 0, 32);
    TEST_ASSERT_EQUAL_INT(AL_CTL_AUTH, parse(j, mac));
    TEST_ASSERT_EQUAL_MEMORY(want, mac, 32);
    TEST_ASSERT_TRUE(alAuthCheck(mac, "secret", n));
    char up[65];
    for (int i = 0; i < 65; i++)
        up[i] = (HEX64[i] >= 'a' && HEX64[i] <= 'f') ? (char)(HEX64[i] - 32) : HEX64[i];
    snprintf(j, sizeof(j), "{\"t\":\"auth\",\"mac\":\"%s\"}", up);
    memset(mac, 0, 32);
    TEST_ASSERT_EQUAL_INT(AL_CTL_AUTH, parse(j, mac));
    TEST_ASSERT_EQUAL_MEMORY(want, mac, 32);
}

void test_parse_bad_mac_lengths_and_chars(void)
{
    uint8_t mac[32];
    char j[200];
    snprintf(j, sizeof(j), "{\"t\":\"auth\",\"mac\":\"%.63s\"}", HEX64);
    TEST_ASSERT_EQUAL_INT(AL_CTL_BAD, parse(j, mac));
    snprintf(j, sizeof(j), "{\"t\":\"auth\",\"mac\":\"%s0\"}", HEX64);
    TEST_ASSERT_EQUAL_INT(AL_CTL_BAD, parse(j, mac));
    // exactly 64 chars, one of them not a hex digit (length check passes, only the hex check can reject)
    static const struct
    {
        size_t pos;
        char c;
    } badAt[] = {{0, 'z'}, {1, 'z'}, {31, 'g'}, {32, ' '}, {62, 'G'}, {63, 'z'}, {63, ' '}, {10, '-'}, {20, '\\'}};
    for (size_t b = 0; b < sizeof(badAt) / sizeof(badAt[0]); b++)
    {
        char m[65];
        memcpy(m, HEX64, 65);
        TEST_ASSERT_EQUAL_UINT32(64, strlen(m));
        m[badAt[b].pos] = badAt[b].c;
        TEST_ASSERT_EQUAL_UINT32(64, strlen(m));
        snprintf(j, sizeof(j), "{\"t\":\"auth\",\"mac\":\"%s\"}", m);
        TEST_ASSERT_EQUAL_INT_MESSAGE(AL_CTL_BAD, parse(j, mac), m);
    }
    // the unmodified 64 chars still parse
    snprintf(j, sizeof(j), "{\"t\":\"auth\",\"mac\":\"%s\"}", HEX64);
    TEST_ASSERT_EQUAL_INT(AL_CTL_AUTH, parse(j, mac));
    TEST_ASSERT_EQUAL_INT(AL_CTL_BAD, parse("{\"t\":\"auth\"}", mac));
}

void test_parse_hb_unknown_garbage(void)
{
    uint8_t mac[32];
    TEST_ASSERT_EQUAL_INT(AL_CTL_HB, parse("{\"t\":\"hb\"}", mac));
    TEST_ASSERT_EQUAL_INT(AL_CTL_UNKNOWN, parse("{\"t\":\"zzz\"}", mac));
    TEST_ASSERT_EQUAL_INT(AL_CTL_UNKNOWN, parse("{\"t\":5}", mac));
    TEST_ASSERT_EQUAL_INT(AL_CTL_BAD, parse("{\"x\":1}", mac));
    TEST_ASSERT_EQUAL_INT(AL_CTL_BAD, parse("", mac));
    TEST_ASSERT_EQUAL_INT(AL_CTL_BAD, parse("garbage", mac));
    TEST_ASSERT_EQUAL_INT(AL_CTL_BAD, parse("{", mac));
    TEST_ASSERT_EQUAL_INT(AL_CTL_BAD, parse("{\"t\":\"hb\"", mac));
    TEST_ASSERT_EQUAL_INT(AL_CTL_BAD, parse("{\"t\":\"hb", mac));
    TEST_ASSERT_EQUAL_INT(AL_CTL_BAD, parse("{}", mac));
    TEST_ASSERT_EQUAL_INT(AL_CTL_BAD, alCtlParse(NULL, 3, mac));
}

void test_parse_whitespace_order_unknown_keys(void)
{
    uint8_t mac[32];
    char j[300];
    snprintf(j, sizeof(j),
             " {\n \"x\" : [1,{\"a\":\"}\"}] , \"mac\" :\t\"%s\" ,\"y\":null, \"t\" : \"auth\" } ", HEX64);
    TEST_ASSERT_EQUAL_INT(AL_CTL_AUTH, parse(j, mac));
    TEST_ASSERT_EQUAL_INT(AL_CTL_HB, parse("{ \"extra\":true , \"t\" : \"hb\" }", mac));
}

void test_check_wrong_mac_and_password(void)
{
    uint8_t n[16], mac[32];
    nonce_seq(n);
    alAuthExpectedMac("secret", n, mac);
    TEST_ASSERT_TRUE(alAuthCheck(mac, "secret", n));
    TEST_ASSERT_FALSE(alAuthCheck(mac, "Secret", n));
    mac[31] ^= 1;
    TEST_ASSERT_FALSE(alAuthCheck(mac, "secret", n));
    mac[31] ^= 1;
    n[0] ^= 1;
    TEST_ASSERT_FALSE(alAuthCheck(mac, "secret", n));
}

void test_lockout_four_fails_no_lock_fifth_locks(void)
{
    AlLockout l;
    alLockoutInit(&l);
    for (uint32_t i = 0; i < 4; i++)
        alLockoutFail(&l, 1, 1000 + i * 1000);
    TEST_ASSERT_FALSE(alLockoutActive(&l, 1, 5000));
    alLockoutFail(&l, 1, 5000);
    TEST_ASSERT_TRUE(alLockoutActive(&l, 1, 5001));
    TEST_ASSERT_EQUAL_UINT32(60000 - 1, alLockoutRemainingMs(&l, 1, 5001));
}

void test_lockout_spread_fails_do_not_lock(void)
{
    AlLockout l;
    alLockoutInit(&l);
    for (uint32_t i = 0; i < 20; i++)
        alLockoutFail(&l, 1, i * 20000); // 3 per minute at most
    TEST_ASSERT_FALSE(alLockoutActive(&l, 1, 20 * 20000));
}

void test_lockout_expires_after_60s(void)
{
    AlLockout l;
    alLockoutInit(&l);
    for (uint32_t i = 0; i < 5; i++)
        alLockoutFail(&l, 1, 100 + i);
    TEST_ASSERT_TRUE(alLockoutActive(&l, 1, 100 + 4 + 59999));
    TEST_ASSERT_FALSE(alLockoutActive(&l, 1, 104 + 60000));
    TEST_ASSERT_EQUAL_UINT32(0, alLockoutRemainingMs(&l, 1, 104 + 60000));
    // fresh count after expiry: 4 more fails do not re-lock
    for (uint32_t i = 0; i < 4; i++)
        alLockoutFail(&l, 1, 70000 + i);
    TEST_ASSERT_FALSE(alLockoutActive(&l, 1, 70010));
}

void test_lockout_millis_wrap(void)
{
    AlLockout l;
    alLockoutInit(&l);
    uint32_t t = 0xFFFFFFFFu - 2000u;
    for (int i = 0; i < 5; i++)
        alLockoutFail(&l, 1, t + (uint32_t)i * 1000u); // crosses the wrap
    TEST_ASSERT_TRUE(alLockoutActive(&l, 1, t + 5000u));
    TEST_ASSERT_TRUE(alLockoutActive(&l, 1, t + 4000u + 59999u));
    TEST_ASSERT_FALSE(alLockoutActive(&l, 1, t + 4000u + 60000u));
}

void test_lockout_stale_failures_pruned_by_poll_before_wrap(void)
{
    // probe: 4 failures at t=0..3, a full 2^32 ms wrap passes, one more failure at t=100
    AlLockout l;
    alLockoutInit(&l);
    for (uint32_t i = 0; i < 4; i++)
        alLockoutFail(&l, 1, i);
    // every connection attempt polls alLockoutActive; poll once per 2^28 ms (about 3 days) across the wrap
    for (uint32_t t = 1u << 28; t != 0; t += (1u << 28))
        TEST_ASSERT_FALSE(alLockoutActive(&l, 1, t));
    alLockoutFail(&l, 1, 100);
    TEST_ASSERT_FALSE(alLockoutActive(&l, 1, 101));
    // and the lockout still works afterwards
    for (uint32_t i = 1; i < 5; i++)
        alLockoutFail(&l, 1, 100 + i);
    TEST_ASSERT_TRUE(alLockoutActive(&l, 1, 110));
}

void test_lockout_poll_inside_window_keeps_failures(void)
{
    AlLockout l;
    alLockoutInit(&l);
    for (uint32_t i = 0; i < 4; i++)
        alLockoutFail(&l, 1, 1000 + i);
    TEST_ASSERT_FALSE(alLockoutActive(&l, 1, 30000));  // poll must not forget fresh failures
    alLockoutFail(&l, 1, 59999);                       // 5th inside 60 s of the first
    TEST_ASSERT_TRUE(alLockoutActive(&l, 1, 60000));
    // poll past the window of 4 failures drops them
    alLockoutInit(&l);
    for (uint32_t i = 0; i < 4; i++)
        alLockoutFail(&l, 1, 1000 + i);
    TEST_ASSERT_FALSE(alLockoutActive(&l, 1, 1000 + 60000));
    alLockoutFail(&l, 1, 62000);
    TEST_ASSERT_FALSE(alLockoutActive(&l, 1, 62001));
}

void test_lockout_success_clears(void)
{
    AlLockout l;
    alLockoutInit(&l);
    for (uint32_t i = 0; i < 4; i++)
        alLockoutFail(&l, 1, 1000 + i);
    alLockoutSuccess(&l, 1);
    alLockoutFail(&l, 1, 2000);
    TEST_ASSERT_FALSE(alLockoutActive(&l, 1, 2001));
    // the success cleared the four: four more still do not lock
    for (uint32_t i = 0; i < 3; i++)
        alLockoutFail(&l, 1, 2002 + i);
    TEST_ASSERT_FALSE(alLockoutActive(&l, 1, 2010));
    alLockoutFail(&l, 1, 2011);
    TEST_ASSERT_TRUE(alLockoutActive(&l, 1, 2012));
}

void test_bye_fields_and_omissions(void)
{
    char o[160];
    alByeJson("takeover", 30, "DK5EN-9", "192.168.1.7", o, sizeof(o));
    TEST_ASSERT_EQUAL_STRING("{\"t\":\"bye\",\"reason\":\"takeover\",\"back\":30,\"by\":\"DK5EN-9\",\"ip\":\"192.168.1.7\"}", o);
    alByeJson("reboot", 15, NULL, NULL, o, sizeof(o));
    TEST_ASSERT_EQUAL_STRING("{\"t\":\"bye\",\"reason\":\"reboot\",\"back\":15}", o);
    alByeJson("takeover", 0, "X", NULL, o, sizeof(o));
    TEST_ASSERT_EQUAL_STRING("{\"t\":\"bye\",\"reason\":\"takeover\",\"by\":\"X\"}", o);
    alByeJson("takeover", 0, NULL, "10.0.0.1", o, sizeof(o));
    TEST_ASSERT_EQUAL_STRING("{\"t\":\"bye\",\"reason\":\"takeover\",\"ip\":\"10.0.0.1\"}", o);
    alByeJson("a\"b", 65535, "c\\d\n", "e\"", o, sizeof(o));
    TEST_ASSERT_EQUAL_STRING("{\"t\":\"bye\",\"reason\":\"a\\\"b\",\"back\":65535,\"by\":\"c\\\\d\",\"ip\":\"e\\\"\"}", o);
    TEST_ASSERT_EQUAL_UINT32(0, alByeJson("takeover", 30, "DK5EN-9", "1.2.3.4", o, 20));
}

void test_challenge_version_2(void)
{
    uint8_t n[16];
    char o[256];
    nonce_seq(n);
    alAuthChallengeJson(n, "c", "f", "h", o, sizeof(o));
    TEST_ASSERT_NOT_NULL(strstr(o, "\"t\":\"chal\",\"v\":2,"));
    TEST_ASSERT_EQUAL_STRING("[\"bye\",\"status\"]", APPLINK_CAPS_JSON);
}

static AlCtl parseR(const char *s, uint32_t *boot, uint32_t *last)
{
    uint8_t mac[32];
    return alCtlParseEx(s, strlen(s), mac, boot, last);
}

void test_resume_parse(void)
{
    uint32_t b = 99, l = 99;
    TEST_ASSERT_EQUAL_INT(AL_CTL_RESUME, parseR("{\"t\":\"resume\",\"boot\":305419896,\"last\":42}", &b, &l));
    TEST_ASSERT_EQUAL_UINT32(305419896u, b);
    TEST_ASSERT_EQUAL_UINT32(42u, l);
    TEST_ASSERT_EQUAL_INT(AL_CTL_RESUME, parseR("{ \"last\" : 4294967295 , \"t\":\"resume\", \"boot\":0}", &b, &l));
    TEST_ASSERT_EQUAL_UINT32(4294967295u, l);
    TEST_ASSERT_EQUAL_UINT32(0u, b);
    TEST_ASSERT_EQUAL_INT(AL_CTL_RESUME, parseR("{\"t\":\"resume\",\"boot\":1,\"last\":2,\"x\":[1,2]}", &b, &l));
    // the three-argument alCtlParse still works for every other type
    uint8_t mac[32];
    TEST_ASSERT_EQUAL_INT(AL_CTL_HB, alCtlParse("{\"t\":\"hb\"}", 10, mac));
}

void test_resume_parse_bad(void)
{
    uint32_t b, l;
    const char *bad[] = {
        "{\"t\":\"resume\"}",
        "{\"t\":\"resume\",\"boot\":1}",
        "{\"t\":\"resume\",\"last\":1}",
        "{\"t\":\"resume\",\"boot\":-1,\"last\":1}",
        "{\"t\":\"resume\",\"boot\":1,\"last\":-5}",
        "{\"t\":\"resume\",\"boot\":4294967296,\"last\":1}",
        "{\"t\":\"resume\",\"boot\":1,\"last\":99999999999999999999}",
        "{\"t\":\"resume\",\"boot\":\"1\",\"last\":1}",
        "{\"t\":\"resume\",\"boot\":1,\"last\":1.5}",
        "{\"t\":\"resume\",\"boot\":1,\"last\":1e3}",
        "{\"t\":\"resume\",\"boot\":true,\"last\":1}",
        "{\"t\":\"resume\",\"boot\":,\"last\":1}",
        "{\"t\":\"resume\",\"boot\":1,\"last\":}",
    };
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++)
        TEST_ASSERT_EQUAL_INT_MESSAGE(AL_CTL_BAD, parseR(bad[i], &b, &l), bad[i]);
}

void test_ok_resume_cap_and_bound(void)
{
    char o[96];  // the buffer alHandleAuth uses
    const char *want = "{\"t\":\"ok\",\"mtu\":257,\"caps\":[\"bye\",\"status\",\"resume\"],\"boot\":1}";
    TEST_ASSERT_EQUAL_UINT32(strlen(want), alAuthOkJson(257, 1, true, o, sizeof(o)));
    TEST_ASSERT_EQUAL_STRING(want, o);
    size_t n = alAuthOkJson(65535, 0xFFFFFFFFu, true, o, sizeof(o));
    TEST_ASSERT_TRUE(n > 0 && n < sizeof(o));
}

void test_sq_gap_json(void)
{
    char o[64];
    TEST_ASSERT_EQUAL_UINT32(strlen("{\"t\":\"sq\",\"n\":7}"), alSqJson(7, o, sizeof(o)));
    TEST_ASSERT_EQUAL_STRING("{\"t\":\"sq\",\"n\":7}", o);
    alSqJson(4294967295u, o, sizeof(o));
    TEST_ASSERT_EQUAL_STRING("{\"t\":\"sq\",\"n\":4294967295}", o);
    alGapJson(3, 9, o, sizeof(o));
    TEST_ASSERT_EQUAL_STRING("{\"t\":\"gap\",\"from\":3,\"to\":9}", o);
    TEST_ASSERT_EQUAL_UINT32(0, alSqJson(7, o, 5));
}

void test_lockout_per_ip(void)
{
    AlLockout l;
    alLockoutInit(&l);
    for (uint32_t i = 0; i < 5; i++)
        alLockoutFail(&l, 0xA, 1000 + i);
    TEST_ASSERT_TRUE(alLockoutActive(&l, 0xA, 1010));
    TEST_ASSERT_FALSE(alLockoutActive(&l, 0xB, 1010));
    TEST_ASSERT_EQUAL_UINT32(0, alLockoutRemainingMs(&l, 0xB, 1010));
    TEST_ASSERT_EQUAL_UINT32(60000 - 6, alLockoutRemainingMs(&l, 0xA, 1010));
    // B has its own count
    for (uint32_t i = 0; i < 4; i++)
        alLockoutFail(&l, 0xB, 2000 + i);
    TEST_ASSERT_FALSE(alLockoutActive(&l, 0xB, 2010));
    // ip 0 (unknown) is its own bucket
    for (uint32_t i = 0; i < 5; i++)
        alLockoutFail(&l, 0, 3000 + i);
    TEST_ASSERT_TRUE(alLockoutActive(&l, 0, 3010));
    TEST_ASSERT_FALSE(alLockoutActive(&l, 0xC, 3010));
    // expiry 60 s after the lock
    TEST_ASSERT_TRUE(alLockoutActive(&l, 0xA, 1004 + 59999));
    TEST_ASSERT_FALSE(alLockoutActive(&l, 0xA, 1004 + 60000));
}

void test_lockout_global_cap(void)
{
    AlLockout l;
    alLockoutInit(&l);
    // 20 failures, 2 per IP over 10 IPs (table holds 8, eviction in between), inside 60 s
    for (uint32_t i = 0; i < 20; i++)
        alLockoutFail(&l, 100 + (i % 10), 1000 + i * 100);
    for (uint32_t ip = 100; ip < 110; ip++)
        TEST_ASSERT_TRUE(alLockoutActive(&l, ip, 4000));
    TEST_ASSERT_TRUE(alLockoutActive(&l, 777, 4000));  // an IP that never failed
    TEST_ASSERT_TRUE(alLockoutRemainingMs(&l, 777, 4000) > 0);
    // 19 are not enough
    alLockoutInit(&l);
    for (uint32_t i = 0; i < 19; i++)
        alLockoutFail(&l, 100 + (i % 10), 1000 + i * 100);
    TEST_ASSERT_FALSE(alLockoutActive(&l, 777, 4000));
    // 20 spread over more than 60 s do not lock
    alLockoutInit(&l);
    for (uint32_t i = 0; i < 20; i++)
        alLockoutFail(&l, 100 + (i % 10), 1000 + i * 4000);
    TEST_ASSERT_FALSE(alLockoutActive(&l, 777, 1000 + 20 * 4000));
    // global lock expires after 60 s
    alLockoutInit(&l);
    for (uint32_t i = 0; i < 20; i++)
        alLockoutFail(&l, 100 + i, 1000 + i);
    TEST_ASSERT_TRUE(alLockoutActive(&l, 5, 1019 + 59999));
    TEST_ASSERT_FALSE(alLockoutActive(&l, 5, 1019 + 60000));
}

void test_lockout_success_clears_only_that_ip(void)
{
    AlLockout l;
    alLockoutInit(&l);
    for (uint32_t i = 0; i < 4; i++)
    {
        alLockoutFail(&l, 0xA, 1000 + i);
        alLockoutFail(&l, 0xB, 1000 + i);
    }
    alLockoutSuccess(&l, 0xA);
    alLockoutFail(&l, 0xA, 2000);
    alLockoutFail(&l, 0xB, 2000);
    TEST_ASSERT_FALSE(alLockoutActive(&l, 0xA, 2001));
    TEST_ASSERT_TRUE(alLockoutActive(&l, 0xB, 2001));
    // success of an IP that is locked frees it (login cannot happen while locked, but the call must be safe)
    alLockoutSuccess(&l, 0xB);
    TEST_ASSERT_FALSE(alLockoutActive(&l, 0xB, 2002));
    alLockoutSuccess(&l, 0xDEAD);  // unknown IP: no-op
}

// Advisor W1: fresh addresses must not evict a locked IP (that would hand it new tries) while an
// unlocked slot can go instead. 5 + 8 failures stay below the global cap of 20.
void test_lockout_eviction_keeps_locked_ip(void)
{
    AlLockout L;
    alLockoutInit(&L);
    const uint32_t A = 0x0A000001u;
    uint32_t t = 1000;
    for (int i = 0; i < APPLINK_LOCK_FAILS; i++)
        alLockoutFail(&L, A, t++);
    TEST_ASSERT_TRUE(alLockoutActive(&L, A, t));
    for (uint32_t ip = 0x0A000100u; ip < 0x0A000100u + APPLINK_LOCK_IPS; ip++)
        alLockoutFail(&L, ip, t++);
    TEST_ASSERT_TRUE(alLockoutActive(&L, A, t));
}

void test_lockout_table_eviction_forgets_oldest(void)
{
    AlLockout l;
    alLockoutInit(&l);
    // 8 IPs with 1 failure each, IP 1 oldest
    for (uint32_t ip = 1; ip <= 8; ip++)
        alLockoutFail(&l, ip, ip * 1000);
    alLockoutFail(&l, 9, 9000);  // evicts IP 1
    // IP 2 kept its failure: 4 more lock it; IP 1 lost its: 4 more do not
    for (uint32_t i = 0; i < 4; i++)
        alLockoutFail(&l, 2, 10000 + i);
    TEST_ASSERT_TRUE(alLockoutActive(&l, 2, 10010));
    for (uint32_t i = 0; i < 4; i++)
        alLockoutFail(&l, 1, 11000 + i);
    TEST_ASSERT_FALSE(alLockoutActive(&l, 1, 11010));
}

void test_lockout_wrap_per_ip_and_global(void)
{
    AlLockout l;
    alLockoutInit(&l);
    uint32_t t = 0xFFFFFFFFu - 2000u;
    for (uint32_t i = 0; i < 5; i++)
        alLockoutFail(&l, 7, t + i * 1000u);
    TEST_ASSERT_TRUE(alLockoutActive(&l, 7, t + 5000u));
    TEST_ASSERT_FALSE(alLockoutActive(&l, 8, t + 5000u));
    TEST_ASSERT_FALSE(alLockoutActive(&l, 7, t + 4000u + 60000u));
    // stale failures of several IPs are pruned by polling before a full wrap
    alLockoutInit(&l);
    for (uint32_t i = 0; i < 4; i++)
        alLockoutFail(&l, 20 + i, i);
    for (uint32_t tt = 1u << 28; tt != 0; tt += (1u << 28))
        TEST_ASSERT_FALSE(alLockoutActive(&l, 20, tt));
    for (uint32_t i = 0; i < 4; i++)
        alLockoutFail(&l, 20, 100 + i);
    TEST_ASSERT_FALSE(alLockoutActive(&l, 20, 110));
}

void test_lockout_tick_prunes_before_wrap(void)
{
    // A2: no connection attempt for 49.7 days. Without a tick the 5 failures of t=0..4000 look fresh again at
    // now = 2^32 + 10000 (wrapped 10000); a tick during the quiet time has pruned them.
    AlLockout l, m;
    alLockoutInit(&l);
    alLockoutInit(&m);
    for (uint32_t i = 0; i < 5; i++)
    {
        alLockoutFail(&l, 7, i * 1000u);
        alLockoutFail(&m, 7, i * 1000u);
    }
    alLockoutTick(&l, 200000u);
    for (int i = 0; i < APPLINK_LOCK_IPS; i++)
        TEST_ASSERT_EQUAL(0, l.n[i]);
    TEST_ASSERT_FALSE(alLockoutActive(&l, 7, 10000u));  // 2^32 + 10000 wrapped
    TEST_ASSERT_TRUE(alLockoutActive(&m, 7, 10000u));   // the failure being fixed: stale entry looks fresh
    // tick prunes expired entries of several IPs and the global list
    alLockoutInit(&l);
    for (uint32_t i = 0; i < 3; i++)
        alLockoutFail(&l, 20 + i, i * 100u);
    alLockoutTick(&l, 1000000u);
    for (int i = 0; i < APPLINK_LOCK_IPS; i++)
        TEST_ASSERT_EQUAL(0, l.n[i]);
    TEST_ASSERT_EQUAL(0, l.g_n);
}

void test_lockout_sizeof(void)
{
    char m[48];
    snprintf(m, sizeof(m), "sizeof(AlLockout)=%u", (unsigned)sizeof(AlLockout));
    TEST_MESSAGE(m);
    printf("%s\n", m);
    TEST_ASSERT_TRUE(sizeof(AlLockout) < 300);
}

// Contract: "hw" is the board name ("HELTEC_V3"). The firmware's name table is nbrHardwareName(); where it has no name
// for the board ("no info", or nothing) the node sends the board number instead (operator decision 2026-11-21).
void test_hw_label_name_or_number(void)
{
    char buf[24];
    TEST_ASSERT_EQUAL_STRING("HELTEC_V3", alHwLabel("HELTEC_V3", 43, buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_STRING("RAK4631", alHwLabel("RAK4631", 9, buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_STRING("62", alHwLabel("no info", 62, buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_STRING("62", alHwLabel("", 62, buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_STRING("62", alHwLabel(NULL, 62, buf, sizeof(buf)));
    // the longest names in the table fit the glue buffers (24 B)
    TEST_ASSERT_EQUAL_STRING("ESP32_LORAPRS_RA01", alHwLabel("ESP32_LORAPRS_RA01", 34, buf, sizeof(buf)));
    // a too small buffer truncates instead of overflowing
    char small[4];
    TEST_ASSERT_EQUAL_STRING("HEL", alHwLabel("HELTEC_V3", 43, small, sizeof(small)));
}


// ---- on-demand lockout block: empty test and keep/free decision ----
void test_lockout_empty_states(void)
{
    AlLockout l;
    alLockoutInit(&l);
    TEST_ASSERT_TRUE(alLockoutEmpty(&l));
    alLockoutFail(&l, 0x0A000001, 1000);                  // per-address entry (and a global one)
    TEST_ASSERT_FALSE(alLockoutEmpty(&l));
    alLockoutInit(&l);
    l.g_n = 1;                                            // global-only entry
    TEST_ASSERT_FALSE(alLockoutEmpty(&l));
    alLockoutInit(&l);
    l.n[3] = 1;                                           // per-address only
    TEST_ASSERT_FALSE(alLockoutEmpty(&l));
    alLockoutInit(&l);
    for (int i = 0; i < APPLINK_LOCK_FAILS; i++)          // full, locked list
        alLockoutFail(&l, 0x0A000002, 1000 + (uint32_t)i);
    TEST_ASSERT_FALSE(alLockoutEmpty(&l));
    alLockoutTick(&l, 1000 + APPLINK_LOCK_MS + 10);       // after expiry and pruning
    TEST_ASSERT_TRUE(alLockoutEmpty(&l));
}

void test_lockout_keep_while_locked_and_mem_released(void)
{
    AlLockout l;
    alLockoutInit(&l);
    for (int i = 0; i < APPLINK_LOCK_FAILS; i++)
        alLockoutFail(&l, 0x0A000003, 5000 + (uint32_t)i);
    // connection memory released (network dropped / AppLink off): the block must stay
    TEST_ASSERT_FALSE(alLockoutShouldFree(&l, false, 6000));
    TEST_ASSERT_TRUE(alLockoutActive(&l, 0x0A000003, 6000));   // still locked afterwards
    TEST_ASSERT_FALSE(alLockoutShouldFree(&l, false, 5000 + APPLINK_LOCK_MS - 100));
    TEST_ASSERT_TRUE(alLockoutActive(&l, 0x0A000003, 5000 + APPLINK_LOCK_MS - 100));
    // after the lock time: freed
    TEST_ASSERT_TRUE(alLockoutShouldFree(&l, false, 5000 + APPLINK_LOCK_MS + 100));
}

void test_lockout_never_freed_while_mem_present(void)
{
    AlLockout l;
    alLockoutInit(&l);
    TEST_ASSERT_FALSE(alLockoutShouldFree(&l, true, 1000));   // empty but connections exist
    TEST_ASSERT_TRUE(alLockoutShouldFree(&l, false, 1000));   // empty and no memory
}

void test_lockout_partial_failures_pruned_then_freed(void)
{
    AlLockout l;
    alLockoutInit(&l);
    alLockoutFail(&l, 0x0A000004, 1000);
    TEST_ASSERT_FALSE(alLockoutShouldFree(&l, false, 2000));
    TEST_ASSERT_TRUE(alLockoutShouldFree(&l, false, 1000 + APPLINK_LOCK_WINDOW_MS + 1));
}

// the block of the glues: a lock survives the loss of the connection memory, an empty table is given back
static void test_lockout_block_lifecycle(void)
{
    AlLockout *l = nullptr;
    alLockoutService(&l, false, 1000);   // nothing allocated: harmless
    TEST_ASSERT_NULL(l);
    TEST_ASSERT_TRUE(alLockoutEnsure(&l));
    TEST_ASSERT_TRUE(alLockoutEmpty(l));
    alLockoutService(&l, true, 1000);    // connection memory there: kept
    TEST_ASSERT_NOT_NULL(l);
    for (int i = 0; i < APPLINK_LOCK_FAILS; i++)
        alLockoutFail(l, 42, 1000);
    AlLockout *held = l;
    alLockoutService(&l, false, 2000);   // network gone
    TEST_ASSERT_EQUAL_PTR(held, l);
    TEST_ASSERT_TRUE(alLockoutEnsure(&l)); // network back: same block, still locked
    TEST_ASSERT_EQUAL_PTR(held, l);
    TEST_ASSERT_TRUE(alLockoutActive(l, 42, 3000));
    alLockoutService(&l, false, 1000 + APPLINK_LOCK_MS + APPLINK_LOCK_WINDOW_MS);
    TEST_ASSERT_NULL(l);
}

// alConnRx() accepts a NULL lockout (no lockout at all) and any free() would reset it: pin both glues
static void test_lockout_wiring_of_both_glues(void)
{
    struct { const char *file, *ensure, *release; } g[] = {
        {"src/esp32/applink_esp32.cpp", "static bool memEnsure()", "static void memRelease()"},
        {"src/nrf52/applink_nrf52.cpp", "static bool alMemEnsure()", "static void alMemRelease()"}};
    for (auto &x : g)
    {
        const std::string src = repo_slurp(x.file);
        TEST_ASSERT_EQUAL_INT_MESSAGE(2, src_count(src, "= alConnRx("), x.file);
        TEST_ASSERT_EQUAL_INT_MESSAGE(2, src_count(src, "info, s_lock, now)"), x.file);
        TEST_ASSERT_TRUE_MESSAGE(src_has(src_fn_body(src, x.ensure), "alLockoutEnsure(&s_lock) ?"), x.file);
        TEST_ASSERT_FALSE_MESSAGE(src_has(src_fn_body(src, x.release), "s_lock"), x.file);
        TEST_ASSERT_FALSE_MESSAGE(src_has(src, "free(s_lock)"), x.file);
        TEST_ASSERT_EQUAL_INT_MESSAGE(1, src_count(src, "s_lock = "), x.file);   // the definition only
        TEST_ASSERT_TRUE_MESSAGE(src_has(src_fn_body(src, "void applinkLoop()"), "alLockoutService(&s_lock, s_mem != nullptr, millis());"), x.file);
    }
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_mac_vector);
    RUN_TEST(test_trailing_spaces_stripped);
    RUN_TEST(test_empty_password_refused);
    RUN_TEST(test_challenge_exact);
    RUN_TEST(test_challenge_escaping_and_small_buffer);
    RUN_TEST(test_small_messages);
    RUN_TEST(test_parse_auth_ok_and_uppercase);
    RUN_TEST(test_parse_bad_mac_lengths_and_chars);
    RUN_TEST(test_parse_hb_unknown_garbage);
    RUN_TEST(test_parse_whitespace_order_unknown_keys);
    RUN_TEST(test_check_wrong_mac_and_password);
    RUN_TEST(test_lockout_four_fails_no_lock_fifth_locks);
    RUN_TEST(test_lockout_spread_fails_do_not_lock);
    RUN_TEST(test_lockout_expires_after_60s);
    RUN_TEST(test_lockout_millis_wrap);
    RUN_TEST(test_lockout_stale_failures_pruned_by_poll_before_wrap);
    RUN_TEST(test_lockout_poll_inside_window_keeps_failures);
    RUN_TEST(test_lockout_success_clears);
    RUN_TEST(test_bye_fields_and_omissions);
    RUN_TEST(test_challenge_version_2);
    RUN_TEST(test_lockout_per_ip);
    RUN_TEST(test_lockout_global_cap);
    RUN_TEST(test_lockout_eviction_keeps_locked_ip);
    RUN_TEST(test_lockout_success_clears_only_that_ip);
    RUN_TEST(test_lockout_table_eviction_forgets_oldest);
    RUN_TEST(test_lockout_wrap_per_ip_and_global);
    RUN_TEST(test_lockout_tick_prunes_before_wrap);
    RUN_TEST(test_lockout_sizeof);
    RUN_TEST(test_lockout_empty_states);
    RUN_TEST(test_lockout_keep_while_locked_and_mem_released);
    RUN_TEST(test_lockout_never_freed_while_mem_present);
    RUN_TEST(test_lockout_partial_failures_pruned_then_freed);
    RUN_TEST(test_resume_parse);
    RUN_TEST(test_resume_parse_bad);
    RUN_TEST(test_ok_resume_cap_and_bound);
    RUN_TEST(test_sq_gap_json);
    RUN_TEST(test_hw_label_name_or_number);
    RUN_TEST(test_lockout_block_lifecycle);
    RUN_TEST(test_lockout_wiring_of_both_glues);
    return UNITY_END();
}
