// test_aprs_pos_scan: decodeAPRSPOS(const char *) after B-APRS-POS-01 (one tag pass, bounded value reads, CheckGroup
// without a String temporary) against the former decoder (aprs_pos_ref.h), every field of aprsPosition compared.
// Inputs: the payloads of every corpus frame, generated position beacons with random tags, group lists and digital
// bits, and raw noise. 2026-11-26.
#include <unity.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <Arduino.h>
#include <aprs_functions.h>
#include <nrf52/WisBlock-API.h>
#include "repo_file.h"
#include "aprs_pos_ref.h"

s_meshcom_settings meshcom_settings;
bool bDisplayInfo = false;
bool bDisplayCont = false;
bool bLORADEBUG = false;
bool bMESH = true;
int BOARD_HARDWARE = 9;
int getMOD(void) { return 3; }
void printAsciiBuffer(unsigned char *buf, int len) { (void)buf; (void)len; }

void setUp(void) {}
void tearDown(void) {}

static uint32_t g_s = 0xA5A5A5u;
static uint32_t rnd(void)
{
    g_s = g_s * 1664525u + 1013904223u;
    return g_s >> 8;
}
static unsigned long g_cmp = 0, g_ok = 0, g_range = 0;

#define SAMEBITS(f) (memcmp(&a.f, &b.f, sizeof(a.f)) == 0)

// initAPRSPOS() leaves some fields as they were (e.g. vbus, vcurrent, grc[]); start both from the same bytes
static void prefill(aprsPosition &x)
{
    x.lat = x.lon = x.lat_d = x.lon_d = -1.5;
    x.lat_c = x.lon_c = x.aprs_group = x.aprs_symbol = '?';
    x.alt = x.bat = x.qfe = x.ncnt = x.version = x.telemetry = x.grccnt = -7;
    x.press = x.hum = x.temp = x.temp2 = x.qnh = x.uv = x.gasres = x.co2 = x.vbus = x.vcurrent = -2.5f;
    memset(x.din, 'z', sizeof(x.din));
    for (int i = 0; i < 6; i++) x.grc[i] = -9;
}

static const char *firstDiff(const aprsPosition &a, const aprsPosition &b)
{
#define D(f) if (!SAMEBITS(f)) return #f;
    D(lat) D(lat_c) D(lon) D(lon_c) D(alt) D(bat) D(lat_d) D(lon_d) D(aprs_group) D(aprs_symbol) D(press) D(hum)
    D(temp) D(temp2) D(qfe) D(qnh) D(uv) D(gasres) D(co2) D(ncnt) D(version) D(telemetry) D(din) D(vbus) D(vcurrent)
    D(grc) D(grccnt)
#undef D
    return 0;
}

static void both(const char *payload, const char *what)
{
    aprsPosition a, b;
    prefill(a);
    prefill(b);
    const uint16_t ra = refDecodeAPRSPOS(payload, a);
    const uint16_t rb = decodeAPRSPOS(payload, b);
    g_cmp++;
    char msg[400];
    snprintf(msg, sizeof(msg), "%s: \"%.300s\"", what, payload);
    // APRS-POS-RANGE-01: the former decoder took a lat/lon such as "1e99" (sscanf reads exponents) and then cast an
    // out-of-range double to int; the decoder now rejects that position. Everything else must stay identical.
    // LIVE-HAZ-01 W8: the reference may now also return 0 later (no E/W hemisphere) with the out-of-range lat already
    // stored, while the decoder rejected at the range check before storing anything: same rule, whatever ra is.
    if (!(a.lat > -2.0e11 && a.lat < 2.0e11 && a.lon > -2.0e11 && a.lon < 2.0e11))
    {
        g_range++;
        TEST_ASSERT_EQUAL_UINT16_MESSAGE(0, rb, msg);
        return;
    }
    if (ra == 1) g_ok++;
    TEST_ASSERT_EQUAL_UINT16_MESSAGE(ra, rb, msg);
    TEST_ASSERT_EQUAL_STRING_MESSAGE(a.pos_atxt.c_str(), b.pos_atxt.c_str(), msg);
    TEST_ASSERT_EQUAL_STRING_MESSAGE(a.pos_name.c_str(), b.pos_name.c_str(), msg);
    const char *d = firstDiff(a, b);
    if (d)
    {
        char m2[460];
        snprintf(m2, sizeof(m2), "field %s differs -- %s", d, msg);
        TEST_FAIL_MESSAGE(m2);
    }
}

static int hexval(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

// The payload of every corpus frame that decodeAPRS() accepts, plus every suffix of it (other start offsets).
static unsigned corpusRun(const char *rel)
{
    FILE *f = repo_fopen(rel, "r");
    TEST_ASSERT_NOT_NULL_MESSAGE(f, rel);
    static char line[4096];
    unsigned n = 0;
    while (fgets(line, sizeof(line), f))
    {
        if (line[0] == '#' || line[0] == '\n' || line[0] == '\r') continue;
        char name[32];
        static char hex[2048];
        if (sscanf(line, "%31s %2047s", name, hex) != 2) continue;
        uint8_t buf[UDP_TX_BUF_SIZE + 8];
        memset(buf, 0, sizeof(buf));
        size_t len = strlen(hex) / 2;
        if (len > UDP_TX_BUF_SIZE) len = UDP_TX_BUF_SIZE;
        bool ok = true;
        for (size_t i = 0; i < len && ok; i++)
        {
            const int hi = hexval(hex[2 * i]), lo = hexval(hex[2 * i + 1]);
            ok = hi >= 0 && lo >= 0;
            buf[i] = (uint8_t)(hi * 16 + lo);
        }
        if (!ok) continue;
        aprsMessage m;
        if (decodeAPRS(buf, (uint16_t)len, m) == 0) continue;
        n++;
        const size_t pl = strlen(m.msg_payload);
        for (size_t s = 0; s <= pl; s++)
            both(m.msg_payload + s, name);
    }
    fclose(f);
    return n;
}

static void test_corpora(void)
{
    unsigned n = 0;
    n += corpusRun("test/test_aprs_corpus/corpus.txt");
    n += corpusRun("test/test_aprs_fuzz/capture_corpus.txt");
    n += corpusRun("test/test_aprs_fuzz/crc_corpus.txt");
    n += corpusRun("test/test_aprs_fuzz/ack_corpus.txt");
    TEST_ASSERT_GREATER_THAN_UINT(500, n);
}

static void put(char *s, size_t &p, size_t cap, const char *t)
{
    while (*t && p + 1 < cap) s[p++] = *t++;
    s[p] = 0;
}

// Generated position beacons: lat/lon in the APRS form, symbol, comment/name, then a random mix of tags.
static void test_generated(void)
{
    static const char TAGS[] = "BAPHTOFQGCVUIYRDNXZS";
    char s[300];
    char tmp[64];
    for (int it = 0; it < 150000; it++)
    {
        size_t p = 0;
        s[0] = 0;
        if (rnd() % 20)
        {
            snprintf(tmp, sizeof(tmp), "%04u.%02u%c%c%05u.%02u%c%c", rnd() % 9100, rnd() % 100, rnd() % 2 ? 'N' : 'S',
                     rnd() % 2 ? '/' : '\\', rnd() % 18100, rnd() % 100, rnd() % 2 ? 'E' : 'W', "&#>-"[rnd() % 4]);
            if (rnd() % 15 == 0) tmp[rnd() % strlen(tmp)] = (char)(0x21 + rnd() % 90); // corrupt one byte
            put(s, p, sizeof(s), tmp);
        }
        if (rnd() % 3 == 0) // comment / name
        {
            const int n = rnd() % 30;
            for (int i = 0; i < n && p + 1 < sizeof(s); i++) s[p++] = (char)(rnd() % 6 == 0 ? '#' : 'a' + rnd() % 26);
            s[p] = 0;
        }
        const int ntags = rnd() % 8;
        for (int k = 0; k < ntags; k++)
        {
            const char tg = TAGS[rnd() % (sizeof(TAGS) - 1)];
            if (tg == 'N') { snprintf(tmp, sizeof(tmp), "/N%u", rnd() % 2 ? 1 + rnd() % 9999 : rnd() % 10); put(s, p, sizeof(s), tmp); continue; }
            snprintf(tmp, sizeof(tmp), "/%c=", tg);
            put(s, p, sizeof(s), tmp);
            const uint32_t v = rnd() % 10;
            if (tg == 'R')
            {
                const int ng = rnd() % 9;
                for (int g = 0; g < ng; g++)
                {
                    snprintf(tmp, sizeof(tmp), "%s%u", g ? ";" : "", rnd() % 4 == 0 ? rnd() % 1000000 : 1 + rnd() % 99999);
                    put(s, p, sizeof(s), tmp);
                }
                if (rnd() % 8 == 0) put(s, p, sizeof(s), ";x");
            }
            else if (tg == 'D')
            {
                const int nb = 6 + rnd() % 5;
                for (int i = 0; i < nb && p + 1 < sizeof(s); i++) s[p++] = (char)(rnd() % 12 == 0 ? '2' : '0' + rnd() % 2);
                s[p] = 0;
            }
            else if (v < 4) { snprintf(tmp, sizeof(tmp), "%d", (int)(rnd() % 200000) - 1000); put(s, p, sizeof(s), tmp); }
            else if (v < 7) { snprintf(tmp, sizeof(tmp), "%.3f", (double)(rnd() % 100000) / 7.0 - 50.0); put(s, p, sizeof(s), tmp); }
            else if (v < 8) put(s, p, sizeof(s), rnd() % 2 ? "0x1A" : "010");
            else if (v < 9) put(s, p, sizeof(s), "123456789012");
            // v == 9: empty value
            if (rnd() % 4 == 0) put(s, p, sizeof(s), " ");
        }
        if (rnd() % 10 == 0 && p > 0) s[rnd() % p] = (char)(0x20 + rnd() % 95);   // stray byte anywhere
        if (rnd() % 10 == 0 && p > 0) s[rnd() % (p + 1)] = 0;                      // cut anywhere
        both(s, "generated");
    }
}

static void test_noise(void)
{
    char s[300];
    for (int it = 0; it < 50000; it++)
    {
        const size_t n = rnd() % 290;
        for (size_t i = 0; i < n; i++) s[i] = (char)(1 + rnd() % 255);
        s[n] = 0;
        both(s, "noise");
    }
    both("", "empty");
}

// POS-CFG-01 wave 3: /S= UV index decodes; absent stays -1; an unknown tag between known ones is skipped
// (what a firmware without /S= does) and the neighbours still decode.
static void test_uv_tag(void)
{
    aprsPosition a;
    TEST_ASSERT_EQUAL_UINT16(1, decodeAPRSPOS("5223.31N/01323.11E#Test/B=087/A=001640/T=21.5/S=4.2/Q=1013.2/N3", a));
    TEST_ASSERT_EQUAL_FLOAT(4.2f, a.uv);
    TEST_ASSERT_EQUAL_INT(87, a.bat);
    TEST_ASSERT_EQUAL_FLOAT(21.5f, a.temp);
    TEST_ASSERT_EQUAL_FLOAT(1013.2f, a.qnh);
    TEST_ASSERT_EQUAL_INT(3, a.ncnt);
    aprsPosition b;
    TEST_ASSERT_EQUAL_UINT16(1, decodeAPRSPOS("5223.31N/01323.11E#Test/B=087/T=21.5/Q=1013.2/N3", b));
    TEST_ASSERT_TRUE(b.uv < 0.0f);   // absent
    TEST_ASSERT_EQUAL_FLOAT(21.5f, b.temp);
}

// POS-CFG-01 wave 3 rework: /S= is decoded only inside 0..20; empty, not a number, negative, huge, exponent, nan = absent
// (uv = -1). Every frame also goes through both(): the reference decoder must agree bit for bit.
static float uvOf(const char *payload)
{
    both(payload, "uv hostile");
    aprsPosition a;
    decodeAPRSPOS(payload, a);
    return a.uv;
}

static void test_uv_hostile(void)
{
    static const char H[] = "5223.31N/01323.11E#Test/B=087/T=21.5";
    char f[200];
#define UVFRAME(tail) (snprintf(f, sizeof(f), "%s%s", H, tail), f)
    TEST_ASSERT_EQUAL_FLOAT(-1.0f, uvOf(UVFRAME("/S=")));              // empty value, end of payload
    TEST_ASSERT_EQUAL_FLOAT(-1.0f, uvOf(UVFRAME("/S=abc")));
    TEST_ASSERT_EQUAL_FLOAT(-1.0f, uvOf(UVFRAME("/S=-1")));
    TEST_ASSERT_EQUAL_FLOAT(-1.0f, uvOf(UVFRAME("/S=-0.5")));
    TEST_ASSERT_EQUAL_FLOAT(-1.0f, uvOf(UVFRAME("/S=99999999999")));   // 7-character value cap, still > 20
    TEST_ASSERT_EQUAL_FLOAT(-1.0f, uvOf(UVFRAME("/S=1e9")));
    TEST_ASSERT_EQUAL_FLOAT(-1.0f, uvOf(UVFRAME("/S=nan")));
    TEST_ASSERT_EQUAL_FLOAT(-1.0f, uvOf(UVFRAME("/S=inf")));
    TEST_ASSERT_EQUAL_FLOAT(-1.0f, uvOf(UVFRAME("/S=20.5")));
    TEST_ASSERT_EQUAL_FLOAT(-1.0f, uvOf(UVFRAME("/S=21")));
    TEST_ASSERT_EQUAL_FLOAT(4.2f, uvOf(UVFRAME("/S=4.2")));            // the very end of the payload
    TEST_ASSERT_EQUAL_FLOAT(0.0f, uvOf(UVFRAME("/S=0")));
    TEST_ASSERT_EQUAL_FLOAT(15.0f, uvOf(UVFRAME("/S=15.0")));
    TEST_ASSERT_EQUAL_FLOAT(20.0f, uvOf(UVFRAME("/S=20")));            // upper bound inclusive
    // Same class as /T=: a "/S=5" inside the free comment text is a tag too (the scanner looks at every '/X=').
    TEST_ASSERT_EQUAL_FLOAT(5.0f, uvOf("5223.31N/01323.11E#Hi /S=5"));
    TEST_ASSERT_EQUAL_FLOAT(5.0f, uvOf("5223.31N/01323.11E#Hi /S=5/T=21.5"));
    {
        aprsPosition t;   // the /T= reference case behaves the same way
        decodeAPRSPOS("5223.31N/01323.11E#Hi /T=7", t);
        TEST_ASSERT_EQUAL_FLOAT(7.0f, t.temp);
    }
#undef UVFRAME
}

// POS-CFG-01 wave 3 rework: old-firmware tolerance. A frame with /S= decoded by a firmware that skips the unknown tag
// (the reference with refMaskUv) must give the same neighbour fields, comment and name as the decoder that reads /S=.
static void test_uv_old_firmware(void)
{
    static const char BASE[] = "5223.31N/01323.11E#Test/B=087/A=001640/T=21.5/Q=1013.2/G=12.3/N3/Y=1";
    static const char *const VALS[] = {"/S=4.2", "/S=", "/S=abc", "/S=99999999999", "/S=nan", "/S=-1"};
    const size_t blen = strlen(BASE);
    unsigned n = 0;
    for (const char *val : VALS)
    {
        for (size_t at = 0; at <= blen; at++)
        {
            if (at != blen && !(BASE[at] == '/' && BASE[at + 1] != 0 && BASE[at + 2] == '=')) continue;   // tag boundaries and the end
            char f[200];
            snprintf(f, sizeof(f), "%.*s%s%s", (int)at, BASE, val, BASE + at);
            aprsPosition oldfw, nw;
            prefill(oldfw);
            prefill(nw);
            refMaskUv = true;
            const uint16_t ro = refDecodeAPRSPOS(f, oldfw);
            refMaskUv = false;
            const uint16_t rn = decodeAPRSPOS(f, nw);
            TEST_ASSERT_EQUAL_FLOAT_MESSAGE(-1.0f, oldfw.uv, f);   // the old firmware has no UV field value
            TEST_ASSERT_EQUAL_UINT16_MESSAGE(ro, rn, f);
            TEST_ASSERT_EQUAL_STRING_MESSAGE(oldfw.pos_atxt.c_str(), nw.pos_atxt.c_str(), f);
            TEST_ASSERT_EQUAL_STRING_MESSAGE(oldfw.pos_name.c_str(), nw.pos_name.c_str(), f);
            nw.uv = oldfw.uv;   // everything but uv
            const aprsPosition &a = oldfw, &b = nw;
            const char *d = firstDiff(a, b);
            char m[260];
            snprintf(m, sizeof(m), "field %s differs -- %s", d ? d : "", f);
            TEST_ASSERT_NULL_MESSAGE(d, m);
            n++;
        }
    }
    TEST_ASSERT_GREATER_THAN_UINT32(30, n);
}

static void test_counts(void)
{
    TEST_ASSERT_GREATER_THAN_UINT32(200000, (uint32_t)g_cmp);
    TEST_ASSERT_GREATER_THAN_UINT32(50000, (uint32_t)g_ok); // accepted positions, so the tag paths ran
    TEST_ASSERT_GREATER_THAN_UINT32(0, (uint32_t)g_range);  // the generator's corrupted bytes do produce exponents
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_corpora);
    RUN_TEST(test_generated);
    RUN_TEST(test_noise);
    RUN_TEST(test_uv_tag);
    RUN_TEST(test_uv_hostile);
    RUN_TEST(test_uv_old_firmware);
    RUN_TEST(test_counts);
    return UNITY_END();
}
