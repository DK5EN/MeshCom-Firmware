// test_aprs_path_scan: the range scan of src/aprs_path_scan.h (path, last hop / destination call, source call,
// comma count, terminator found, next index, and the payload range) against fixed expected values. Used here
// exactly as decodeAPRS() uses it. Two forms: fixed fields for the edge cases and an FNV-1a sum over every
// scanned field of the large runs.
//
// Inputs: every frame of the four repository corpora (on-air captures and harvested logs) scanned from every
// start offset; every byte sequence up to 5 bytes over an alphabet holding each byte class the scan
// distinguishes; 200,000 seeded random frames; and fixed edge cases (120-byte cap, field truncation).
#include <unity.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <string>
#include "repo_file.h"
#include "aprs_path_scan.h"
#include "fnv1a.h"

#define BUF_LEN 255        // UDP_TX_BUF_SIZE
#define PATH_LEN_Z 121     // MC_PATH_LEN
#define CALL_LEN_Z 21      // MC_CALL_LEN_Z

void setUp(void) {}
void tearDown(void) {}

static const uint8_t TERMS[] = {'>', 0x3A, 0x21, 0x40};
static unsigned long g_scans = 0;
static uint32_t g_sum = FNV1A_INIT;

struct PathOut
{
    char path[PATH_LEN_Z];
    char last[CALL_LEN_Z];
    char call[CALL_LEN_Z]; // source field only
    uint8_t cnt;           // source field only: msg_last_path_cnt
    bool found;
    uint16_t inext;        // unchanged (= inext_in) unless found
};

static void scanPath(const uint8_t *buf, uint16_t start, uint16_t rsize, uint8_t term, bool source, uint16_t inext_in,
                     PathOut &o)
{
    memset(&o, 0, sizeof(o));
    const AprsPathField f = aprsPathScan(buf, start, rsize, term);
    o.inext = f.found ? (uint16_t)(f.end + 1) : inext_in;
    o.found = f.found;
    aprsPathCopy(o.path, sizeof(o.path), buf, f.start, f.end);
    aprsPathCopy(o.last, sizeof(o.last), buf, f.last_start, f.end);
    if (source)
    {
        aprsPathCopy(o.call, sizeof(o.call), buf, f.start, f.first_end);
        o.cnt = (uint8_t)(1 + f.commas);
    }
}

struct PayloadOut
{
    int len;
    char text[BUF_LEN];
    bool found;
    uint16_t inext;
};

static void scanPayload(const uint8_t *buf, uint16_t inext_in, uint16_t rsize, PayloadOut &o)
{
    memset(&o, 0, sizeof(o));
    bool found = false;
    const uint16_t pend = aprsPayloadScan(buf, inext_in, rsize, (uint16_t)(BUF_LEN - 1), &found);
    const int n = (int)(pend - inext_in);
    if (n > 0)
        memcpy(o.text, buf + inext_in, (size_t)n);
    o.len = n;
    o.found = found;
    o.inext = found ? (uint16_t)(pend + 1) : inext_in;
}

// Scan one buffer from one start with every terminator the decoder uses, source and destination form, and add
// every field to the sum.
static void checkAll(const uint8_t *buf, uint16_t rsize, uint16_t start)
{
    for (size_t t = 0; t < sizeof(TERMS); t++)
    {
        for (int source = 0; source < 2; source++)
        {
            PathOut o;
            const uint16_t inext_in = (uint16_t)(start + 7); // any value; must survive unchanged when not found
            scanPath(buf, start, rsize, TERMS[t], source != 0, inext_in, o);
            g_scans++;
            g_sum = fnv1aAdd(g_sum, o.found);
            g_sum = fnv1aAdd(g_sum, o.inext);
            g_sum = fnv1aAdd(g_sum, o.cnt);
            g_sum = fnv1aAdd(fnv1aStr(g_sum, o.path), 0x100);   // 0x100 = separator, no byte value
            g_sum = fnv1aAdd(fnv1aStr(g_sum, o.last), 0x100);
            g_sum = fnv1aAdd(fnv1aStr(g_sum, o.call), 0x100);
        }
    }
}

static void checkPayload(const uint8_t *buf, uint16_t rsize, uint16_t start)
{
    PayloadOut o;
    scanPayload(buf, start, rsize, o);
    g_scans++;
    g_sum = fnv1aAdd(g_sum, o.found);
    g_sum = fnv1aAdd(g_sum, o.inext);
    g_sum = fnv1aAdd(g_sum, (uint32_t)o.len);
    g_sum = fnv1aBuf(g_sum, o.text, sizeof(o.text));
}

static int hexval(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

// Every "<name> <hex>" line of a corpus, scanned from every start offset 0..len.
static unsigned corpusRun(const char *rel)
{
    FILE *f = repo_fopen(rel, "r");
    char miss[160];
    snprintf(miss, sizeof(miss), "%s not found", rel);
    TEST_ASSERT_NOT_NULL_MESSAGE(f, miss);
    static char line[4096];
    unsigned frames = 0;
    while (fgets(line, sizeof(line), f))
    {
        if (line[0] == '#' || line[0] == '\n' || line[0] == '\r') continue;
        char name[32];
        static char hex[2048];
        if (sscanf(line, "%31s %2047s", name, hex) != 2) continue;
        uint8_t buf[400];
        size_t n = strlen(hex) / 2;
        if (n > sizeof(buf)) n = sizeof(buf);
        bool ok = true;
        for (size_t i = 0; i < n; i++)
        {
            int hi = hexval(hex[2 * i]), lo = hexval(hex[2 * i + 1]);
            if (hi < 0 || lo < 0) { ok = false; break; }
            buf[i] = (uint8_t)(hi * 16 + lo);
        }
        if (!ok) continue;
        frames++;
        for (uint16_t s = 0; s <= n; s++)
        {
            checkAll(buf, (uint16_t)n, s);
            checkPayload(buf, (uint16_t)n, s);
        }
    }
    fclose(f);
    return frames;
}

static void test_corpora(void)
{
    g_sum = FNV1A_INIT;
    unsigned n = 0;
    n += corpusRun("test/test_aprs_corpus/corpus.txt");
    n += corpusRun("test/test_aprs_fuzz/capture_corpus.txt");
    n += corpusRun("test/test_aprs_fuzz/crc_corpus.txt");
    n += corpusRun("test/test_aprs_fuzz/ack_corpus.txt");
    // The corpora hold about 1,500 frames; far fewer means a file was cut or not parsed.
    TEST_ASSERT_GREATER_THAN_UINT(1400, n);
    TEST_ASSERT_EQUAL_HEX32(0xC04CEF13, g_sum);
}

// All sequences up to 5 bytes over one representative of every byte class the loops tell apart: the four
// terminators, the comma, two ordinary printable bytes, the class edges 0x20 and 0x7E, below 0x20, above 0x7E.
static void test_exhaustive_small(void)
{
    static const uint8_t A[] = {'>', ':', '!', '@', ',', 'A', '9', 0x20, 0x7E, 0x1F, 0x7F, 0xC3};
    const unsigned K = sizeof(A);
    uint8_t buf[8];
    g_sum = FNV1A_INIT;
    for (unsigned len = 0; len <= 5; len++)
    {
        unsigned long total = 1;
        for (unsigned i = 0; i < len; i++) total *= K;
        for (unsigned long code = 0; code < total; code++)
        {
            unsigned long c = code;
            for (unsigned i = 0; i < len; i++) { buf[i] = A[c % K]; c /= K; }
            checkAll(buf, (uint16_t)len, 0);
        }
    }
    // payload: NUL, an ordinary byte, a UTF-8 lead byte, a control byte
    static const uint8_t P[] = {0x00, 'A', 0xC3, 0x01};
    uint8_t pb[12];
    for (unsigned len = 0; len <= 10; len++)
    {
        unsigned long total = 1;
        for (unsigned i = 0; i < len; i++) total *= 4;
        for (unsigned long code = 0; code < total; code++)
        {
            unsigned long c = code;
            for (unsigned i = 0; i < len; i++) { pb[i] = P[c % 4]; c /= 4; }
            checkPayload(pb, (uint16_t)len, 0);
        }
    }
    TEST_ASSERT_EQUAL_HEX32(0x1948CB0D, g_sum);
}

// Seeded random frames, length 0..300, bytes weighted towards path-like content.
static void test_random(void)
{
    uint32_t s = 0x1234567u;
    uint8_t buf[300];
    g_sum = FNV1A_INIT;
    for (int it = 0; it < 200000; it++)
    {
        s = s * 1664525u + 1013904223u;
        const uint16_t len = (uint16_t)((s >> 8) % 301);
        for (uint16_t i = 0; i < len; i++)
        {
            s = s * 1664525u + 1013904223u;
            const uint32_t r = s >> 16;
            const uint32_t k = r % 100;
            if (k < 60) buf[i] = (uint8_t)('A' + (r / 100) % 26);
            else if (k < 70) buf[i] = ',';
            else if (k < 75) buf[i] = '-';
            else if (k < 80) buf[i] = (uint8_t)('0' + (r / 100) % 10);
            else if (k < 84) buf[i] = '>';
            else if (k < 88) buf[i] = ':';
            else if (k < 90) buf[i] = '!';
            else if (k < 92) buf[i] = '@';
            else buf[i] = (uint8_t)(r / 100); // any byte
        }
        s = s * 1664525u + 1013904223u;
        const uint16_t start = len ? (uint16_t)((s >> 8) % (len + 1)) : 0;
        checkAll(buf, len, start);
        checkPayload(buf, len, start);
    }
    TEST_ASSERT_EQUAL_HEX32(0xDA53C411, g_sum);
}

// Fields of one scan from `start`: path, last, call (only in the source form), comma count + 1, terminator found
// and the next index (inext_in = 999 when not found).
static void expectPath(const uint8_t *buf, uint16_t rsize, uint16_t start, const char *path, const char *last,
                       const char *call, int cnt, bool found, uint16_t inext, const char *what)
{
    PathOut o;
    scanPath(buf, start, rsize, '>', true, 999, o);
    TEST_ASSERT_EQUAL_STRING_MESSAGE(path, o.path, what);
    TEST_ASSERT_EQUAL_STRING_MESSAGE(last, o.last, what);
    TEST_ASSERT_EQUAL_STRING_MESSAGE(call, o.call, what);
    TEST_ASSERT_EQUAL_INT_MESSAGE(cnt, o.cnt, what);
    TEST_ASSERT_EQUAL_MESSAGE(found, o.found, what);
    TEST_ASSERT_EQUAL_UINT16_MESSAGE(inext, o.inext, what);
}

static void expectPayload(const uint8_t *buf, uint16_t rsize, uint16_t start, int len, bool found, uint16_t inext,
                          const char *what)
{
    PayloadOut o;
    scanPayload(buf, start, rsize, o);
    TEST_ASSERT_EQUAL_INT_MESSAGE(len, o.len, what);
    TEST_ASSERT_EQUAL_MESSAGE(found, o.found, what);
    TEST_ASSERT_EQUAL_UINT16_MESSAGE(inext, o.inext, what);
}

// Fixed edge cases: the 120-byte cap, a path longer than its field (121), calls longer than 21, 120 commas.
static void test_edges(void)
{
    uint8_t buf[300];
    const std::string a120(120, 'A'), a119(119, 'A'), a114(114, 'A'), a20(20, 'A'), b20(20, 'B'), c120(120, ',');

    memset(buf, 'A', sizeof(buf));           // no terminator: the cap at 120 bytes ends the field
    expectPath(buf, 300, 0, a120.c_str(), a20.c_str(), a20.c_str(), 1, false, 999, "cap120");
    expectPath(buf, 300, 6, a120.c_str(), a20.c_str(), a20.c_str(), 1, false, 999, "cap120@6");
    buf[120] = '>';                          // terminator right after the cap: not found
    expectPath(buf, 300, 0, a120.c_str(), a20.c_str(), a20.c_str(), 1, false, 999, "term-after-cap");
    buf[119] = '>';                          // terminator as the 120th byte: found
    expectPath(buf, 300, 0, a119.c_str(), a20.c_str(), a20.c_str(), 1, true, 120, "term-at-cap");

    memset(buf, ',', sizeof(buf));           // 300 commas: the scan stops at 120, cnt 121, empty call and last
    expectPath(buf, 300, 0, c120.c_str(), "", "", 121, false, 999, "commas");

    memset(buf, 'B', sizeof(buf));           // call and last longer than 21: both cut at 20
    buf[30] = ',';
    buf[100] = '>';
    const std::string path = std::string(30, 'B') + "," + std::string(69, 'B');
    expectPath(buf, 300, 0, path.c_str(), b20.c_str(), b20.c_str(), 2, true, 101, "long-calls");

    memset(buf, 'P', sizeof(buf));           // payload: 254 bytes cap, NUL right after the cap is not seen
    expectPayload(buf, 300, 0, 254, false, 0, "payload-cap");
    buf[254] = 0;
    expectPayload(buf, 300, 0, 254, false, 0, "payload-nul-after-cap");
    buf[253] = 0;
    expectPayload(buf, 300, 0, 253, true, 254, "payload-nul-at-cap");
    expectPayload(buf, 300, 299, 1, false, 299, "payload-tail");

    expectPath(buf, 0, 0, "", "", "", 1, false, 999, "empty");               // rsize 0
    expectPath(buf, 10, 10, "", "", "", 1, false, 999, "start=rsize");       // start at the end
    expectPath(buf, 10, 12, "", "", "", 1, false, 999, "start>rsize");       // start past the end (decodeAPRS: inext after a terminator at the end)
}

// The scan itself: the positions it reports.
static void test_scan_fields(void)
{
    const char *fr = "XXXXXXDK5EN-1,OE1ABC-12,DB0XYZ-2>*:text";
    const uint8_t *b = (const uint8_t *)fr;
    AprsPathField f = aprsPathScan(b, 6, (uint16_t)strlen(fr), '>');
    TEST_ASSERT_TRUE(f.found);
    TEST_ASSERT_EQUAL_UINT16(6, f.start);
    TEST_ASSERT_EQUAL_UINT16(32, f.end);        // index of '>'
    TEST_ASSERT_EQUAL_UINT16(13, f.first_end);  // first comma
    TEST_ASSERT_EQUAL_UINT16(24, f.last_start); // after the last comma
    TEST_ASSERT_EQUAL_UINT16(2, f.commas);
    char call[21];
    aprsPathCopy(call, sizeof(call), b, f.start, f.first_end);
    TEST_ASSERT_EQUAL_STRING("DK5EN-1", call);
    aprsPathCopy(call, sizeof(call), b, f.last_start, f.end);
    TEST_ASSERT_EQUAL_STRING("DB0XYZ-2", call);
}

static uint32_t rnd32(void);
// aprsFcsSum() is the plain sum of buf[0..n).
static void test_fcs_sum(void)
{
    uint8_t buf[300];
    for (int it = 0; it < 20000; it++)
    {
        const uint16_t n = (uint16_t)(rnd32() % 300);
        for (uint16_t i = 0; i < n; i++) buf[i] = (uint8_t)rnd32();
        unsigned int ref = 0;
        for (uint16_t ib = 0; ib < n; ib++) ref += (unsigned int)buf[ib];
        TEST_ASSERT_EQUAL_UINT32(ref, aprsFcsSum(buf, n));
    }
    memset(buf, 0xFF, sizeof(buf));
    TEST_ASSERT_EQUAL_UINT32(255u * 299u, aprsFcsSum(buf, 299));
    TEST_ASSERT_EQUAL_UINT32(0, aprsFcsSum(buf, 0));
}

static uint32_t g_r32 = 77u;
static uint32_t rnd32(void)
{
    g_r32 = g_r32 * 1664525u + 1013904223u;
    return g_r32 >> 8;
}

static void test_count_report(void)
{
    // Not a check of behaviour: guards against a loop that silently scans nothing.
    TEST_ASSERT_GREATER_THAN_UINT32(3000000, (uint32_t)g_scans);
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_scan_fields);
    RUN_TEST(test_edges);
    RUN_TEST(test_corpora);
    RUN_TEST(test_exhaustive_small);
    RUN_TEST(test_random);
    RUN_TEST(test_fcs_sum);
    RUN_TEST(test_count_report);
    return UNITY_END();
}
