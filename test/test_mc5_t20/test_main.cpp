// MC5-APP-01: type 20 block (src/mc5_t20.cpp): hand-written vectors, limits, truncations, canary, 100,000 random bodies.
#include <unity.h>

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <vector>

#include "mc5_frames.h"

namespace
{
uint64_t g_rng = 0x9E3779B97F4A7C15ull;
uint32_t rnd()
{
    g_rng ^= g_rng << 13;
    g_rng ^= g_rng >> 7;
    g_rng ^= g_rng << 17;
    return (uint32_t)(g_rng >> 16);
}

// Exactly sized heap copy: ASan flags every byte read past it.
uint8_t *heapCopy(const uint8_t *p, size_t n)
{
    uint8_t *b = (uint8_t *)malloc(n ? n : 1);
    if (n)
        memcpy(b, p, n);
    return b;
}

Mc5Block mk(const char *call, uint8_t ssid, uint16_t xid, uint8_t index, bool poll, const uint8_t *data, uint8_t len)
{
    Mc5Block b;
    memset(&b, 0, sizeof b);
    strncpy(b.to.call, call, 9);
    b.to.ssid = ssid;
    b.xid = xid;
    b.index = index;
    b.poll = poll;
    b.data = data;
    b.len = len;
    return b;
}

uint8_t g_data[200];

int enc(const Mc5Block &b, std::vector<uint8_t> &out)
{
    uint8_t buf[300];
    const int n = mc5T20Encode(b, buf, 300);
    out.assign(buf, buf + (n > 0 ? n : 0));
    return n;
}

bool same(const Mc5Block &a, const Mc5Block &b)
{
    return !strcmp(a.to.call, b.to.call) && a.to.ssid == b.to.ssid && a.xid == b.xid && a.index == b.index && a.poll == b.poll &&
           a.len == b.len && !memcmp(a.data, b.data, a.len);
}
} // namespace

void setUp() { for (int i = 0; i < 200; i++) g_data[i] = (uint8_t)(i * 7 + 3); }
void tearDown() {}

void test_vector_one()
{
    // "DK5EN" 44 4B 35 45 4E, SSID 99 -> 0x80+99 = E3, xid 0x1234, index 2, flags 0 (no poll), data 00 FF 10 (binary incl. 0)
    const uint8_t body[] = {0x44, 0x4B, 0x35, 0x45, 0x4E, 0xE3, 0x12, 0x34, 0x02, 0x00, 0x00, 0xFF, 0x10};
    const uint8_t d[] = {0x00, 0xFF, 0x10};
    const Mc5Block b = mk("DK5EN", 99, 0x1234, 2, false, d, 3);
    uint8_t out[40];
    TEST_ASSERT_EQUAL_INT(13, mc5T20Encode(b, out, sizeof out));
    TEST_ASSERT_EQUAL_MEMORY(body, out, 13);
    Mc5Block g;
    TEST_ASSERT_EQUAL_INT(0, mc5T20Decode(body, sizeof body, g));
    TEST_ASSERT_TRUE(same(b, g));
    TEST_ASSERT_TRUE(g.data == body + 10); // points into the input
}

void test_vector_two()
{
    // "A" 41, SSID 0 -> 80, xid 0xFFFF, index 254 = FE, flags 01 (poll), data 7F
    const uint8_t body[] = {0x41, 0x80, 0xFF, 0xFF, 0xFE, 0x01, 0x7F};
    const uint8_t d[] = {0x7F};
    const Mc5Block b = mk("A", 0, 0xFFFF, 254, true, d, 1);
    uint8_t out[40];
    TEST_ASSERT_EQUAL_INT(7, mc5T20Encode(b, out, sizeof out));
    TEST_ASSERT_EQUAL_MEMORY(body, out, 7);
    Mc5Block g;
    TEST_ASSERT_EQUAL_INT(0, mc5T20Decode(body, sizeof body, g));
    TEST_ASSERT_TRUE(same(b, g));
}

void test_largest_and_smallest()
{
    // largest: 9 characters + SSID 110 (0xEE) + xid 2 + index 1 + flags 1 + 180 data = 194 bytes, fits 195
    const Mc5Block b = mk("ABCDEFGH1", 110, 1, 254, true, g_data, 180);
    std::vector<uint8_t> o;
    TEST_ASSERT_EQUAL_INT(194, enc(b, o));
    TEST_ASSERT_EQUAL_UINT8(0xEE, o[9]);
    Mc5Block g;
    TEST_ASSERT_EQUAL_INT(0, mc5T20Decode(o.data(), o.size(), g));
    TEST_ASSERT_TRUE(same(b, g));
    uint8_t out[195];
    TEST_ASSERT_EQUAL_INT(MC5_E_LENGTH, mc5T20Encode(b, out, 193)); // cap too small
    TEST_ASSERT_EQUAL_INT(194, mc5T20Encode(b, out, 195));
    // one more data byte is refused, both directions
    const Mc5Block c = mk("ABCDEFGH1", 110, 1, 254, true, g_data, 181);
    TEST_ASSERT_EQUAL_INT(MC5_E_LENGTH, enc(c, o));
    std::vector<uint8_t> big(195, 0);
    memcpy(big.data(), "ABCDEFGH1", 9);
    big[9] = 0xEE; big[10] = 0; big[11] = 1; big[12] = 0; big[13] = 0;
    TEST_ASSERT_EQUAL_INT(MC5_E_LENGTH, mc5T20Decode(big.data(), 195, g)); // 181 data bytes
    // smallest: 1 character, 1 data byte = 7 bytes
    const Mc5Block s = mk("A", 0, 1, 0, false, g_data, 1);
    TEST_ASSERT_EQUAL_INT(7, enc(s, o));
}

void test_fields()
{
    std::vector<uint8_t> o;
    Mc5Block g;
    // xid: 0 refused, 1 and 65535 fine
    TEST_ASSERT_EQUAL_INT(MC5_E_RANGE, enc(mk("A", 0, 0, 0, false, g_data, 1), o));
    TEST_ASSERT_GREATER_THAN_INT(0, enc(mk("A", 0, 1, 0, false, g_data, 1), o));
    TEST_ASSERT_GREATER_THAN_INT(0, enc(mk("A", 0, 65535, 0, false, g_data, 1), o));
    const uint8_t x0[] = {0x41, 0x80, 0, 0, 0, 0, 1};
    TEST_ASSERT_EQUAL_INT(MC5_E_RANGE, mc5T20Decode(x0, sizeof x0, g));
    // index: 254 fine, 255 refused
    TEST_ASSERT_GREATER_THAN_INT(0, enc(mk("A", 0, 1, 254, false, g_data, 1), o));
    TEST_ASSERT_EQUAL_INT(MC5_E_RANGE, enc(mk("A", 0, 1, 255, false, g_data, 1), o));
    const uint8_t i255[] = {0x41, 0x80, 0, 1, 0xFF, 0, 1};
    TEST_ASSERT_EQUAL_INT(MC5_E_RANGE, mc5T20Decode(i255, sizeof i255, g));
    // flags: bit 0 poll fine, every reserved bit refused
    for (int bit = 1; bit < 8; bit++)
    {
        uint8_t f[] = {0x41, 0x80, 0, 1, 0, (uint8_t)(1 << bit), 1};
        TEST_ASSERT_EQUAL_INT(MC5_E_RANGE, mc5T20Decode(f, sizeof f, g));
    }
    // data length: 0 and 181 refused (LENGTH), 1 and 180 fine
    TEST_ASSERT_EQUAL_INT(MC5_E_LENGTH, enc(mk("A", 0, 1, 0, false, g_data, 0), o));
    TEST_ASSERT_EQUAL_INT(MC5_E_LENGTH, enc(mk("A", 0, 1, 0, false, g_data, 181), o));
    TEST_ASSERT_EQUAL_INT(MC5_E_LENGTH, enc(mk("A", 0, 1, 0, false, g_data, 255), o));
    TEST_ASSERT_GREATER_THAN_INT(0, enc(mk("A", 0, 1, 0, false, g_data, 180), o));
    const uint8_t nod[] = {0x41, 0x80, 0, 1, 0, 0};
    TEST_ASSERT_EQUAL_INT(MC5_E_LENGTH, mc5T20Decode(nod, sizeof nod, g));
    // data null with len > 0
    TEST_ASSERT_EQUAL_INT(MC5_E_RANGE, enc(mk("A", 0, 1, 0, false, NULL, 1), o));
    // station: empty, 10 characters, lower case, SSID 111
    TEST_ASSERT_EQUAL_INT(MC5_E_RANGE, enc(mk("", 0, 1, 0, false, g_data, 1), o));
    TEST_ASSERT_EQUAL_INT(MC5_E_RANGE, enc(mk("a", 0, 1, 0, false, g_data, 1), o));
    TEST_ASSERT_EQUAL_INT(MC5_E_RANGE, enc(mk("A", 111, 1, 0, false, g_data, 1), o));
    TEST_ASSERT_GREATER_THAN_INT(0, enc(mk("A", 110, 1, 0, false, g_data, 1), o));
    const uint8_t s10[] = {'A', 'B', 'C', 'D', 'E', 'F', 'G', 'H', 'I', 'J', 0x80, 0, 1, 0, 0, 1};
    TEST_ASSERT_EQUAL_INT(MC5_E_RANGE, mc5T20Decode(s10, sizeof s10, g));
    const uint8_t s111[] = {0x41, 0xEF, 0, 1, 0, 0, 1};
    TEST_ASSERT_EQUAL_INT(MC5_E_RANGE, mc5T20Decode(s111, sizeof s111, g));
    const uint8_t low[] = {0x61, 0x80, 0, 1, 0, 0, 1};
    TEST_ASSERT_EQUAL_INT(MC5_E_RANGE, mc5T20Decode(low, sizeof low, g));
    // an error leaves the struct zeroed
    memset(&g, 0xAA, sizeof g);
    TEST_ASSERT_EQUAL_INT(MC5_E_RANGE, mc5T20Decode(x0, sizeof x0, g));
    TEST_ASSERT_NULL(g.data);
    TEST_ASSERT_EQUAL_UINT8(0, g.len);
    TEST_ASSERT_EQUAL_UINT16(0, g.xid);
    // the data 0x00 survives
    const uint8_t z[] = {0, 0, 0};
    const Mc5Block b = mk("A", 0, 1, 0, false, z, 3);
    TEST_ASSERT_GREATER_THAN_INT(0, enc(b, o));
    TEST_ASSERT_EQUAL_INT(0, mc5T20Decode(o.data(), o.size(), g));
    TEST_ASSERT_EQUAL_UINT8(3, g.len);
}

void test_truncation()
{
    const Mc5Block b = mk("DK5EN", 7, 0x0102, 9, true, g_data, 20);
    std::vector<uint8_t> o;
    const int n = enc(b, o);
    TEST_ASSERT_EQUAL_INT(5 + 1 + 4 + 20, n);
    // the data is the rest: shorter bodies are valid blocks up to the 1 byte minimum, so only cuts into the fixed part fail
    for (int l = 0; l < 11; l++)
    {
        uint8_t *c = heapCopy(o.data(), l);
        Mc5Block g;
        TEST_ASSERT_EQUAL_INT(MC5_E_LENGTH, mc5T20Decode(c, l, g));
        free(c);
    }
    for (int l = 11; l <= n; l++)
    {
        uint8_t *c = heapCopy(o.data(), l);
        Mc5Block g;
        TEST_ASSERT_EQUAL_INT(0, mc5T20Decode(c, l, g));
        TEST_ASSERT_EQUAL_UINT8(l - 10, g.len);
        free(c);
    }
    // one byte too many on a full block
    const Mc5Block f = mk("DK5EN", 7, 1, 0, false, g_data, 180);
    const int fn = enc(f, o);
    o.push_back(0);
    Mc5Block g;
    TEST_ASSERT_EQUAL_INT(MC5_E_LENGTH, mc5T20Decode(o.data(), fn + 1, g));
}

void test_cap_and_canary()
{
    const Mc5Block b = mk("DK5EN", 7, 5, 3, true, g_data, 30);
    const int n = 5 + 1 + 4 + 30;
    for (int cap = 0; cap < n; cap++)
    {
        uint8_t buf[80];
        memset(buf, 0xCC, sizeof buf);
        TEST_ASSERT_EQUAL_INT(MC5_E_LENGTH, mc5T20Encode(b, buf, cap));
        for (int i = cap; i < 80; i++)
            TEST_ASSERT_EQUAL_UINT8(0xCC, buf[i]);
    }
    uint8_t buf[80];
    memset(buf, 0xCC, sizeof buf);
    TEST_ASSERT_EQUAL_INT(n, mc5T20Encode(b, buf, n));
    TEST_ASSERT_EQUAL_UINT8(0xCC, buf[n]);
}

void test_random()
{
    int accepted = 0;
    for (int it = 0; it < 100000; it++)
    {
        uint8_t buf[200];
        size_t len;
        if (it % 2)
        {
            len = rnd() % 196;
            for (size_t i = 0; i < len; i++)
                buf[i] = (uint8_t)rnd();
        }
        else
        {
            // a valid body with one flipped bit
            const char *calls[] = {"A", "DK5EN", "ABCDEFGH1"};
            const Mc5Block b = mk(calls[rnd() % 3], (uint8_t)(rnd() % 111), (uint16_t)(1 + rnd() % 65535), (uint8_t)(rnd() % 255),
                                  rnd() % 2, g_data, (uint8_t)(1 + rnd() % 180));
            const int n = mc5T20Encode(b, buf, sizeof buf);
            TEST_ASSERT_GREATER_THAN_INT(0, n);
            len = n;
            if (it % 4)
                buf[rnd() % len] ^= (uint8_t)(1u << (rnd() % 8));
        }
        uint8_t *c = heapCopy(buf, len);
        Mc5Block g;
        if (mc5T20Decode(c, len, g) == 0)
        {
            accepted++;
            uint8_t out[200];
            const int n = mc5T20Encode(g, out, sizeof out);
            TEST_ASSERT_EQUAL_INT((int)len, n);
            TEST_ASSERT_EQUAL_MEMORY(buf, out, len);
        }
        free(c);
    }
    TEST_ASSERT_GREATER_THAN_INT(10000, accepted);
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_vector_one);
    RUN_TEST(test_vector_two);
    RUN_TEST(test_largest_and_smallest);
    RUN_TEST(test_fields);
    RUN_TEST(test_truncation);
    RUN_TEST(test_cap_and_canary);
    RUN_TEST(test_random);
    return UNITY_END();
}
