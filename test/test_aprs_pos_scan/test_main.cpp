// test_aprs_pos_scan: decodeAPRSPOS(const char *) against fixed expected values. Two forms: a table of payloads
// with every decoded field and an FNV-1a sum over every field of aprsPosition for the large runs.
// Inputs of those runs: the payloads of every corpus frame, generated position beacons with random tags, group
// lists and digital bits, and raw noise.
#include <unity.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <Arduino.h>
#include <aprs_functions.h>
#include <nrf52/WisBlock-API.h>
#include "repo_file.h"
#include "fnv1a.h"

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
static unsigned long g_runs = 0, g_ok = 0;
static uint32_t g_sum = FNV1A_INIT;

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

// every field of aprsPosition, scalars by their bytes
static void sumPos(uint16_t ret, const aprsPosition &a)
{
#define F(f) g_sum = fnv1aBuf(g_sum, &a.f, sizeof(a.f));
    g_sum = fnv1aAdd(g_sum, ret);
    F(lat) F(lat_c) F(lon) F(lon_c) F(alt) F(bat) F(lat_d) F(lon_d) F(aprs_group) F(aprs_symbol) F(press) F(hum)
    F(temp) F(temp2) F(qfe) F(qnh) F(uv) F(gasres) F(co2) F(ncnt) F(version) F(telemetry) F(din) F(vbus)
    F(vcurrent) F(grc) F(grccnt)
#undef F
    g_sum = fnv1aAdd(fnv1aStr(g_sum, a.pos_atxt.c_str()), 0x100);   // 0x100 = separator, no byte value
    g_sum = fnv1aAdd(fnv1aStr(g_sum, a.pos_name.c_str()), 0x100);
}

static void run(const char *payload)
{
    aprsPosition a;
    prefill(a);
    const uint16_t r = decodeAPRSPOS(payload, a);
    g_runs++;
    if (r == 1) g_ok++;
    sumPos(r, a);
}

// The fields that differ from a position that was only initialised, as text.
static std::string describe(const char *payload)
{
    aprsPosition a, d;
    prefill(a);
    prefill(d);
    initAPRSPOS(d);
    const uint16_t r = decodeAPRSPOS(payload, a);
    std::string t = r ? "ok" : "rejected";
    char tmp[120];
#define NUM(f, fmt) if (memcmp(&a.f, &d.f, sizeof(a.f)) != 0) { snprintf(tmp, sizeof(tmp), " " #f "=" fmt, a.f); t += tmp; }
    NUM(lat, "%.2f") NUM(lat_c, "%c") NUM(lon, "%.2f") NUM(lon_c, "%c") NUM(lat_d, "%.4f") NUM(lon_d, "%.4f")
    NUM(aprs_group, "%c") NUM(aprs_symbol, "%c") NUM(alt, "%d") NUM(bat, "%d") NUM(press, "%g") NUM(hum, "%g")
    NUM(temp, "%g") NUM(temp2, "%g") NUM(qfe, "%d") NUM(qnh, "%g") NUM(uv, "%g") NUM(gasres, "%g") NUM(co2, "%g")
    NUM(ncnt, "%d") NUM(version, "%d") NUM(telemetry, "%d") NUM(vbus, "%g") NUM(vcurrent, "%g")
#undef NUM
    if (memcmp(a.din, d.din, sizeof(a.din)) != 0) t += std::string(" din=") + a.din;
    for (int i = 0; i < a.grccnt && i < 6; i++)
    {
        snprintf(tmp, sizeof(tmp), "%s%d", i ? ";" : " grc=", a.grc[i]);
        t += tmp;
    }
    if (a.pos_atxt.length()) t += std::string(" atxt='") + a.pos_atxt.c_str() + "'";
    if (a.pos_name.length()) t += std::string(" name='") + a.pos_name.c_str() + "'";
    return t;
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
            run(m.msg_payload + s);
    }
    fclose(f);
    return n;
}

static void test_corpora(void)
{
    g_sum = FNV1A_INIT;
    unsigned n = 0;
    n += corpusRun("test/test_aprs_corpus/corpus.txt");
    n += corpusRun("test/test_aprs_fuzz/capture_corpus.txt");
    n += corpusRun("test/test_aprs_fuzz/crc_corpus.txt");
    n += corpusRun("test/test_aprs_fuzz/ack_corpus.txt");
    TEST_ASSERT_GREATER_THAN_UINT(500, n);
    TEST_ASSERT_EQUAL_HEX32(0x315D40B2, g_sum);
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
    g_sum = FNV1A_INIT;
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
        run(s);
    }
    TEST_ASSERT_EQUAL_HEX32(0x11D9C77D, g_sum);
}

static void test_noise(void)
{
    char s[300];
    g_sum = FNV1A_INIT;
    for (int it = 0; it < 50000; it++)
    {
        const size_t n = rnd() % 290;
        for (size_t i = 0; i < n; i++) s[i] = (char)(1 + rnd() % 255);
        s[n] = 0;
        run(s);
    }
    run("");
    TEST_ASSERT_EQUAL_HEX32(0x06B82DFF, g_sum);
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
// (uv = -1).
static float uvOf(const char *payload)
{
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

// Payloads and every field they give. Rows cover each tag letter valid, empty, with spaces, hexadecimal and
// 12 digits long, the group list at 6 and 7 entries, the lat/lon range edge and a missing hemisphere letter.
struct PosRow
{
    const char *payload;
    const char *expect;
};

#define POS "4825.35N/01147.19E-"
static const PosRow ROWS[] = {
    // each tag once, valid
    {POS "Text#Name/B=087/A=001640/P=1002.3/H=55.5/T=21.5/O=-3.25/F=985/Q=1013.2/S=4.2/G=12.3/N7/C=612/R=1;22;232/V=4/U=12.6/I=0.35/Y=2/D=10100101", "ok lat=4825.35 lat_c=N lon=1147.19 lon_c=E lat_d=48.4225 lon_d=11.7865 aprs_symbol=- alt=1640 bat=87 press=1002.3 hum=55.5 temp=21.5 temp2=-3.25 qfe=985 qnh=1013.2 uv=4.2 gasres=12.3 co2=612 ncnt=7 version=4 telemetry=2 vbus=12.6 vcurrent=0.35 din=10100101 grc=1;22;232 atxt='Text' name='Name'"},
    // empty
    {POS "/B=/A=/P=/H=/T=/O=/F=/Q=/S=/G=/N/C=/R=/V=/U=/I=/Y=/D=", "ok lat=4825.35 lat_c=N lon=1147.19 lon_c=E lat_d=48.4225 lon_d=11.7865 aprs_symbol=-"},
    // with spaces
    {POS "/B= 87/A= 1640/T= 21.5/Q= 1013.2/N 7/R= 232/D= 10100101", "ok lat=4825.35 lat_c=N lon=1147.19 lon_c=E lat_d=48.4225 lon_d=11.7865 aprs_symbol=-"},
    {POS " /B=087 /A=001640 /T=21.5 /Q=1013.2 /N7 /R=232; 262 /V=4 /D=10100101 ", "ok lat=4825.35 lat_c=N lon=1147.19 lon_c=E lat_d=48.4225 lon_d=11.7865 aprs_symbol=- alt=1640 bat=87 temp=21.5 qnh=1013.2 ncnt=7 version=4 din=10100101 grc=232 atxt=' '"},
    // hexadecimal and leading zero
    {POS "/B=0x57/A=0x668/P=0x1A/T=0x1A/F=0x3D9/N0x7/C=0x1A/R=0x1A/V=0x1A/Y=010", "ok lat=4825.35 lat_c=N lon=1147.19 lon_c=E lat_d=48.4225 lon_d=11.7865 aprs_symbol=- press=26 temp=26 co2=26 version=26 telemetry=8"},
    // 12 digits
    {POS "/B=123456789012/A=123456789012/P=123456789012/H=123456789012/T=123456789012/O=123456789012/F=123456789012/Q=123456789012/S=123456789012/G=123456789012/N123456789012/C=123456789012/R=123456789012/V=123456789012/U=123456789012/I=123456789012/Y=123456789012/D=101001011010", "ok lat=4825.35 lat_c=N lon=1147.19 lon_c=E lat_d=48.4225 lon_d=11.7865 aprs_symbol=- alt=1234567 bat=1234567 press=1.23457e+06 hum=1.23457e+06 temp=1.23457e+06 temp2=1.23457e+06 qfe=1234567 qnh=1.23457e+06 gasres=1.23457e+06 co2=1.23457e+06 ncnt=123 version=1234567 vbus=1.23457e+06 vcurrent=1.23457e+06"},
    // unknown tag letter: skipped, the neighbours still decode
    {POS "Hi/B=087/X=42/T=21.5", "ok lat=4825.35 lat_c=N lon=1147.19 lon_c=E lat_d=48.4225 lon_d=11.7865 aprs_symbol=- bat=87 temp=21.5 atxt='Hi'"},
    // comment and name
    {POS "a#b#Name", "ok lat=4825.35 lat_c=N lon=1147.19 lon_c=E lat_d=48.4225 lon_d=11.7865 aprs_symbol=- atxt='a#b' name='Name '"},
    {POS "comment only", "ok lat=4825.35 lat_c=N lon=1147.19 lon_c=E lat_d=48.4225 lon_d=11.7865 aprs_symbol=- atxt='comment only '"},
    // group list: 6 entries, a 7th is dropped, a bad entry ends the list
    {POS "/R=1;2;3;4;5;99999", "ok lat=4825.35 lat_c=N lon=1147.19 lon_c=E lat_d=48.4225 lon_d=11.7865 aprs_symbol=- grc=1;2;3;4;5;99999"},
    {POS "/R=1;2;3;4;5;6;7", "ok lat=4825.35 lat_c=N lon=1147.19 lon_c=E lat_d=48.4225 lon_d=11.7865 aprs_symbol=- grc=1;2;3;4;5;6"},
    {POS "/R=100001;0;3", "ok lat=4825.35 lat_c=N lon=1147.19 lon_c=E lat_d=48.4225 lon_d=11.7865 aprs_symbol=- grc=100001"},
    {POS "/R=1;x;3", "ok lat=4825.35 lat_c=N lon=1147.19 lon_c=E lat_d=48.4225 lon_d=11.7865 aprs_symbol=- grc=1"},
    // lat / lon at the range edge
    {"9999.99N/18099.99E-", "ok lat=9999.99 lat_c=N lon=18099.99 lon_c=E lat_d=100.6665 lon_d=181.6665 aprs_symbol=- atxt=' '"},
    {"99999999999N/99999999999E-", "ok lat=99999999999.00 lat_c=N lon=99999999999.00 lon_c=E lat_d=1000000000.6500 lon_d=1000000000.6500 aprs_symbol=- atxt=' '"},
    {"1e99N/01147.19E-", "rejected"},
    {"4825.35N/2.2e11E-", "rejected lat=4825.35 lat_c=N"},
    {"0000.00S/00000.00W-", "ok lat_c=S lon_c=W aprs_symbol=- atxt=' '"},
    // missing hemisphere letter, missing number, nothing
    {"4825.35/01147.19E-", "rejected"},
    {"4825.35N/01147.19-", "rejected lat=4825.35 lat_c=N"},
    {"N/01147.19E-", "rejected"},
    {"4825.35N/E-", "rejected lat=4825.35 lat_c=N"},
    {"", "rejected"},
};
#undef POS

static void test_table(void)
{
    for (const PosRow &r : ROWS)
    {
        const std::string t = describe(r.payload);
        if (getenv("DUMP")) printf("ROW\t%d\t%s\n", (int)(&r - ROWS), t.c_str());
        else TEST_ASSERT_EQUAL_STRING_MESSAGE(r.expect, t.c_str(), r.payload);
    }
}

static void test_counts(void)
{
    TEST_ASSERT_GREATER_THAN_UINT32(200000, (uint32_t)g_runs);
    TEST_ASSERT_GREATER_THAN_UINT32(50000, (uint32_t)g_ok); // accepted positions, so the tag paths ran
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_table);
    RUN_TEST(test_corpora);
    RUN_TEST(test_generated);
    RUN_TEST(test_noise);
    RUN_TEST(test_uv_tag);
    RUN_TEST(test_uv_hostile);
    RUN_TEST(test_counts);
    return UNITY_END();
}
