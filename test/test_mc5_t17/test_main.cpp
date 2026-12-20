// MC5-APP-01: body of type 17 (text with return path), src/mc5_t17.cpp against the sheet in
// docs/architecture/13-mc5-frame-format.md. Hand-written vectors, limits, truncations, canary, 100,000 random bodies.
#include <unity.h>

#include <stdint.h>
#include <string.h>

#include <string>
#include <vector>

#include "mc5_body.h"
#include "mc5_frames.h"

void setUp(void) {}
void tearDown(void) {}

namespace
{
uint64_t g_rng = 0x2545F4914F6CDD1Dull;
uint32_t rnd()
{
    g_rng ^= g_rng << 13;
    g_rng ^= g_rng >> 7;
    g_rng ^= g_rng << 17;
    return (uint32_t)(g_rng >> 16);
}

std::vector<uint8_t> fromHex(const std::string &s)
{
    std::vector<uint8_t> v;
    for (size_t i = 0; i + 1 < s.size(); i += 2)
        v.push_back((uint8_t)strtoul(s.substr(i, 2).c_str(), NULL, 16));
    return v;
}

Mc5Station st(const char *call, uint8_t ssid)
{
    Mc5Station s;
    memset(&s, 0, sizeof s);
    strncpy(s.call, call, 9);
    s.ssid = ssid;
    return s;
}

// Value with `relays` hashes and `n` text bytes (filled from `fill`).
Mc5TextPath mk(const char *call, uint8_t relays, const uint8_t *text, uint8_t n)
{
    Mc5TextPath v;
    memset(&v, 0, sizeof v);
    v.to = st(call, 7);
    v.back.count = relays;
    for (uint8_t i = 0; i < relays; i++)
        v.back.hash[i] = (uint16_t)(0x0101 * (i + 1));
    v.text = text;
    v.textLen = n;
    return v;
}

const uint8_t kBuf[256] = {0};

std::vector<uint8_t> enc(const Mc5TextPath &v)
{
    uint8_t out[300];
    const int n = mc5T17Encode(v, out, sizeof out);
    TEST_ASSERT_TRUE(n > 0);
    return std::vector<uint8_t>(out, out + n);
}

bool same(const Mc5TextPath &a, const Mc5TextPath &b)
{
    return !strcmp(a.to.call, b.to.call) && a.to.ssid == b.to.ssid && a.ackRequest == b.ackRequest && a.textKind == b.textKind &&
           a.back.count == b.back.count && !memcmp(a.back.hash, b.back.hash, sizeof a.back.hash) && a.textLen == b.textLen &&
           !memcmp(a.text, b.text, a.textLen);
}

void checkVector(const char *hex, const Mc5TextPath &want)
{
    const std::vector<uint8_t> b = fromHex(hex);
    Mc5TextPath got;
    TEST_ASSERT_EQUAL_INT(0, mc5T17Decode(b.data(), b.size(), got));
    TEST_ASSERT_TRUE(same(want, got));
    TEST_ASSERT_TRUE(got.text >= b.data() && got.text + got.textLen <= b.data() + b.size());   // points into the input
    uint8_t out[300];
    const int n = mc5T17Encode(want, out, sizeof out);
    TEST_ASSERT_EQUAL_INT((int)b.size(), n);
    TEST_ASSERT_EQUAL_MEMORY(b.data(), out, b.size());
}

void test_vector_ack_kind2_two_relays(void)
{
    // 44 4B 35 45 4E 81 : "DK5EN", 0x80 + SSID 1 | 05 : ACK request (bit 0), text kind 2 (bits 1,2 = 10) | 02 : two relays
    // AB CD, 12 34 : relay hashes | 48 69 : text "Hi"
    const uint8_t t[] = {0x48, 0x69};
    Mc5TextPath w = mk("DK5EN", 2, t, 2);
    w.to.ssid = 1;
    w.ackRequest = true;
    w.textKind = 2;
    w.back.hash[0] = 0xABCD;
    w.back.hash[1] = 0x1234;
    checkVector("444B35454E81" "05" "02ABCD1234" "4869", w);
}

void test_vector_kind3_one_relay_binary_text(void)
{
    // 39 EE : "9", 0x80 + SSID 110 | 06 : no ACK request, text kind 3 | 01 FFFF : one relay | 00 FF 7F : text bytes
    const uint8_t t[] = {0x00, 0xFF, 0x7F};
    Mc5TextPath w = mk("9", 1, t, 3);
    w.to.ssid = 110;
    w.textKind = 3;
    w.back.hash[0] = 0xFFFF;
    checkVector("39EE" "06" "01FFFF" "00FF7F", w);
}

void test_vector_smallest(void)
{
    // 41 80 : "A", SSID 0 | 00 : no flags | 00 : direct | 78 : text "x" (5 bytes, the smallest body)
    const uint8_t t[] = {0x78};
    Mc5TextPath w = mk("A", 0, t, 1);
    w.to.ssid = 0;
    checkVector("4180" "00" "00" "78", w);
}

// Largest text for a call length and relay count: 195 - (call + 1 SSID byte + 1 flags + 1 count + 2 * relays).
void limit(const char *call, uint8_t relays)
{
    const int head = (int)strlen(call) + 1 + 1 + 1 + 2 * relays;
    const int most = 195 - head;
    uint8_t text[256];
    for (int i = 0; i < 256; i++)
        text[i] = (uint8_t)(i * 7 + 3);
    Mc5TextPath v = mk(call, relays, text, (uint8_t)most);
    const std::vector<uint8_t> b = enc(v);
    TEST_ASSERT_EQUAL_INT(195, (int)b.size());
    Mc5TextPath d;
    TEST_ASSERT_EQUAL_INT(0, mc5T17Decode(b.data(), b.size(), d));
    TEST_ASSERT_TRUE(same(v, d));
    uint8_t out[300];
    v.textLen = (uint8_t)(most + 1);
    TEST_ASSERT_EQUAL_INT(MC5_E_LENGTH, mc5T17Encode(v, out, sizeof out));
    std::vector<uint8_t> over = b;
    over.push_back(0);
    TEST_ASSERT_EQUAL_INT(MC5_E_LENGTH, mc5T17Decode(over.data(), over.size(), d));
    TEST_ASSERT_EQUAL_INT(0, d.textLen);
}

void test_limit_no_relay_short_call(void) { limit("A", 0); }    // 4 bytes of head, 191 bytes of text
void test_limit_no_relay_long_call(void) { limit("ABCDEFGHI", 0); }   // 12 bytes of head, 183 of text
void test_limit_15_relays_short_call(void) { limit("A", 15); }  // 34 bytes of head, 161 of text
void test_limit_15_relays_long_call(void) { limit("ABCDEFGHI", 15); }   // 42 bytes of head, 153 of text

void test_text_length_limits(void)
{
    uint8_t out[300];
    Mc5TextPath v = mk("A", 0, kBuf, 0);
    TEST_ASSERT_EQUAL_INT(MC5_E_LENGTH, mc5T17Encode(v, out, sizeof out));   // text is 1 byte or more
    v.text = NULL;
    TEST_ASSERT_EQUAL_INT(MC5_E_LENGTH, mc5T17Encode(v, out, sizeof out));
    v.textLen = 1;
    TEST_ASSERT_EQUAL_INT(MC5_E_RANGE, mc5T17Encode(v, out, sizeof out));    // no data behind the pointer
    const std::vector<uint8_t> b = fromHex("418000" "00");                   // header only, no text
    Mc5TextPath d;
    TEST_ASSERT_EQUAL_INT(MC5_E_LENGTH, mc5T17Decode(b.data(), b.size(), d));
    TEST_ASSERT_EQUAL_INT(1, mc5T17Decode(NULL, 0, d) == MC5_E_LENGTH);
}

void test_station_limits(void)
{
    uint8_t out[300];
    const uint8_t t[] = {1};
    Mc5TextPath v = mk("A", 0, t, 1);
    v.to.ssid = 110;
    TEST_ASSERT_EQUAL_INT(5, mc5T17Encode(v, out, sizeof out));
    v.to.ssid = 111;
    TEST_ASSERT_EQUAL_INT(MC5_E_RANGE, mc5T17Encode(v, out, sizeof out));
    v.to = st("", 0);
    TEST_ASSERT_EQUAL_INT(MC5_E_RANGE, mc5T17Encode(v, out, sizeof out));
    memcpy(v.to.call, "ABCDEFGHIJ", 10);   // no NUL: ten characters
    v.to.ssid = 0;
    TEST_ASSERT_EQUAL_INT(MC5_E_RANGE, mc5T17Encode(v, out, sizeof out));
    v.to = st("a", 0);
    TEST_ASSERT_EQUAL_INT(MC5_E_RANGE, mc5T17Encode(v, out, sizeof out));
    Mc5TextPath d;
    std::vector<uint8_t> b = fromHex("41EE000078");   // SSID 110 is valid
    TEST_ASSERT_EQUAL_INT(0, mc5T17Decode(b.data(), b.size(), d));
    b = fromHex("41EF000078");                         // SSID 111
    TEST_ASSERT_EQUAL_INT(MC5_E_RANGE, mc5T17Decode(b.data(), b.size(), d));
    b = fromHex("80000078");                           // empty call
    TEST_ASSERT_EQUAL_INT(MC5_E_RANGE, mc5T17Decode(b.data(), b.size(), d));
    b = fromHex("61800000" "78");                      // lower case
    TEST_ASSERT_EQUAL_INT(MC5_E_RANGE, mc5T17Decode(b.data(), b.size(), d));
    b = fromHex("4142434445464748494A80000078");      // ten characters
    TEST_ASSERT_EQUAL_INT(MC5_E_RANGE, mc5T17Decode(b.data(), b.size(), d));
    TEST_ASSERT_EQUAL_INT(0, d.textLen);
}

void test_flags(void)
{
    uint8_t out[300];
    const uint8_t t[] = {1};
    Mc5TextPath v = mk("A", 0, t, 1);
    for (uint8_t k = 0; k <= 3; k++)
        for (int a = 0; a < 2; a++)
        {
            v.textKind = k;
            v.ackRequest = a != 0;
            TEST_ASSERT_EQUAL_INT(5, mc5T17Encode(v, out, sizeof out));
            TEST_ASSERT_EQUAL_HEX8((uint8_t)(a | k << 1), out[2]);
            Mc5TextPath d;
            TEST_ASSERT_EQUAL_INT(0, mc5T17Decode(out, 5, d));
            TEST_ASSERT_EQUAL_UINT8(k, d.textKind);
            TEST_ASSERT_EQUAL_INT(a, d.ackRequest);
        }
    v.textKind = 4;
    TEST_ASSERT_EQUAL_INT(MC5_E_RANGE, mc5T17Encode(v, out, sizeof out));
    v.textKind = 255;
    TEST_ASSERT_EQUAL_INT(MC5_E_RANGE, mc5T17Encode(v, out, sizeof out));
    for (int f = 8; f < 256; f++)   // every reserved bit, alone and mixed
    {
        uint8_t b[] = {0x41, 0x80, (uint8_t)f, 0x00, 0x78};
        Mc5TextPath d;
        TEST_ASSERT_EQUAL_INT(MC5_E_RANGE, mc5T17Decode(b, sizeof b, d));
        TEST_ASSERT_EQUAL_INT(0, d.textLen);
    }
}

void test_path_limits(void)
{
    uint8_t out[300];
    const uint8_t t[] = {1};
    Mc5TextPath v = mk("A", 15, t, 1);
    TEST_ASSERT_EQUAL_INT(2 + 1 + 1 + 30 + 1, mc5T17Encode(v, out, sizeof out));
    v.back.count = 16;
    TEST_ASSERT_EQUAL_INT(MC5_E_RANGE, mc5T17Encode(v, out, sizeof out));
    uint8_t b[64] = {0x41, 0x80, 0x00, 16};
    Mc5TextPath d;
    TEST_ASSERT_EQUAL_INT(MC5_E_RANGE, mc5T17Decode(b, 40, d));
    b[3] = 15;
    TEST_ASSERT_EQUAL_INT(0, mc5T17Decode(b, 4 + 30 + 1, d));
    TEST_ASSERT_EQUAL_UINT8(15, d.back.count);
    TEST_ASSERT_EQUAL_INT(MC5_E_LENGTH, mc5T17Decode(b, 4 + 30, d));   // no text left
}

void test_every_truncation(void)
{
    const uint8_t t[] = {0x48, 0x69};
    Mc5TextPath v = mk("DK5EN", 2, t, 2);
    v.ackRequest = true;
    v.textKind = 1;
    const std::vector<uint8_t> b = enc(v);
    Mc5TextPath d;
    // The text is the rest: a cut inside it is a shorter valid text. Only cuts into the head must fail.
    const size_t head = b.size() - 2;
    for (size_t n = 0; n <= head; n++)
    {
        TEST_ASSERT_EQUAL_INT(MC5_E_LENGTH, mc5T17Decode(b.data(), n, d));
        TEST_ASSERT_EQUAL_INT(0, d.textLen);
        TEST_ASSERT_NULL(d.text);
    }
    TEST_ASSERT_EQUAL_INT(0, mc5T17Decode(b.data(), head + 1, d));
    TEST_ASSERT_EQUAL_INT(1, d.textLen);
}

void test_cap_and_canary(void)
{
    const uint8_t t[] = {0x48, 0x69, 0x21};
    const Mc5TextPath v = mk("DK5EN", 3, t, 3);
    const int n = (int)enc(v).size();
    for (int cap = 0; cap <= n + 2; cap++)
    {
        uint8_t buf[300];
        memset(buf, 0xA5, sizeof buf);
        const int r = mc5T17Encode(v, buf, (size_t)cap);
        if (cap >= n)
            TEST_ASSERT_EQUAL_INT(n, r);
        else
            TEST_ASSERT_EQUAL_INT(MC5_E_LENGTH, r);
        for (size_t i = (size_t)cap; i < sizeof buf; i++)
            TEST_ASSERT_EQUAL_HEX8(0xA5, buf[i]);   // nothing behind out[cap - 1]
    }
}

void test_decoder_clears_on_error(void)
{
    Mc5TextPath d;
    memset(&d, 0x5A, sizeof d);
    const uint8_t b[] = {0x41, 0x80, 0x08, 0x00, 0x78};
    TEST_ASSERT_EQUAL_INT(MC5_E_RANGE, mc5T17Decode(b, sizeof b, d));
    const uint8_t zero[sizeof d] = {0};
    TEST_ASSERT_EQUAL_MEMORY(zero, &d, sizeof d);
}

void test_random_bodies(void)
{
    int accepted = 0;
    for (int i = 0; i < 100000; i++)
    {
        uint8_t b[200];
        size_t len;
        if (i % 2)   // a plausible body with random content
        {
            const uint8_t t[8] = {1, 2, 3, 4, 5, 6, 7, 8};
            Mc5TextPath v = mk("DK5EN", (uint8_t)(rnd() % 16), t, (uint8_t)(1 + rnd() % 8));
            v.ackRequest = rnd() & 1;
            v.textKind = (uint8_t)(rnd() & 3);
            len = (size_t)mc5T17Encode(v, b, sizeof b);
            b[rnd() % len] ^= (uint8_t)(1u << (rnd() % 8));   // single-bit change
        }
        else
        {
            len = rnd() % 60;
            for (size_t k = 0; k < len; k++)
                b[k] = (uint8_t)rnd();
            if (len > 2 && (rnd() & 3))   // steer towards a valid head
            {
                b[0] = (uint8_t)('A' + rnd() % 26);
                b[1] = (uint8_t)(0x80 + rnd() % 111);
                b[2] &= 7;
                b[3] &= 15;
            }
        }
        Mc5TextPath d;
        if (mc5T17Decode(b, len, d) == 0)
        {
            accepted++;
            uint8_t out[300];
            const int n = mc5T17Encode(d, out, sizeof out);
            TEST_ASSERT_EQUAL_INT((int)len, n);
            TEST_ASSERT_EQUAL_MEMORY(b, out, len);
        }
        else
            TEST_ASSERT_EQUAL_INT(0, d.textLen);
    }
    TEST_ASSERT_TRUE(accepted > 1000);
}
}   // namespace

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_vector_ack_kind2_two_relays);
    RUN_TEST(test_vector_kind3_one_relay_binary_text);
    RUN_TEST(test_vector_smallest);
    RUN_TEST(test_limit_no_relay_short_call);
    RUN_TEST(test_limit_no_relay_long_call);
    RUN_TEST(test_limit_15_relays_short_call);
    RUN_TEST(test_limit_15_relays_long_call);
    RUN_TEST(test_text_length_limits);
    RUN_TEST(test_station_limits);
    RUN_TEST(test_flags);
    RUN_TEST(test_path_limits);
    RUN_TEST(test_every_truncation);
    RUN_TEST(test_cap_and_canary);
    RUN_TEST(test_decoder_clears_on_error);
    RUN_TEST(test_random_bodies);
    return UNITY_END();
}
