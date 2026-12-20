// MeshCom 5 type 22 (EMCOM proof): src/mc5_t22.cpp. Hand-written vectors, limits, truncations, caps, 100,000 random bodies.
#include <unity.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <string>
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

std::string rep(const char *s, int n)
{
    std::string r;
    while (n-- > 0)
        r += s;
    return r;
}

std::vector<uint8_t> fromHex(const std::string &s)
{
    std::vector<uint8_t> v;
    for (size_t i = 0; i + 1 < s.size(); i += 2)
        v.push_back((uint8_t)strtoul(s.substr(i, 2).c_str(), NULL, 16));
    return v;
}

// Exactly sized heap copy: ASan flags every byte read past it.
int decodeHeap(const std::vector<uint8_t> &b, Mc5Proof &v)
{
    uint8_t *h = (uint8_t *)malloc(b.size() ? b.size() : 1);
    if (!b.empty())
        memcpy(h, &b[0], b.size());
    const int r = mc5T22Decode(h, b.size(), v);
    free(h);
    return r;
}

Mc5Proof sample(unsigned count)
{
    Mc5Proof p;
    memset(&p, 0, sizeof p);
    p.keyId[0] = 1; p.keyId[1] = 2; p.keyId[2] = 3; p.keyId[3] = 4;
    p.utc = 0x5F5E1000u;
    p.count = (uint8_t)count;
    for (unsigned i = 0; i < count; i++)
    {
        p.entry[i].id = (0x00010000u * (i + 1)) | (0x123u + i);
        for (int k = 0; k < 8; k++)
            p.entry[i].hash[k] = (uint8_t)(0x10 * i + k);
    }
    for (int k = 0; k < 64; k++)
        p.sig[k] = (uint8_t)(0xA0 + k);
    return p;
}

std::vector<uint8_t> enc(const Mc5Proof &p)
{
    uint8_t buf[MC5_TEXT_MAX];
    const int n = mc5T22Encode(p, buf, sizeof buf);
    TEST_ASSERT_TRUE(n > 0);
    return std::vector<uint8_t>(buf, buf + n);
}
} // namespace

void setUp(void) {}
void tearDown(void) {}

void test_vector_one_message()
{
    const std::vector<uint8_t> b = fromHex(
        "01020304"                // key number
        "5F5E1000"                // UTC 1600000000
        "01"                      // count 1
        "00000123"                // id (bits 10, 11 are 0)
        "1122334455667788"        // hash
        + rep("A5", 64));         // signature
    TEST_ASSERT_EQUAL(73 + 12, (int)b.size());
    Mc5Proof v;
    TEST_ASSERT_EQUAL(0, decodeHeap(b, v));
    const uint8_t key[4] = {1, 2, 3, 4};
    TEST_ASSERT_EQUAL_MEMORY(key, v.keyId, 4);
    TEST_ASSERT_EQUAL_UINT32(1600000000u, v.utc);
    TEST_ASSERT_EQUAL(1, v.count);
    TEST_ASSERT_EQUAL_UINT32(0x123u, v.entry[0].id);
    const uint8_t h[8] = {0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88};
    TEST_ASSERT_EQUAL_MEMORY(h, v.entry[0].hash, 8);
    for (int k = 0; k < 64; k++)
        TEST_ASSERT_EQUAL_UINT8(0xA5, v.sig[k]);
    for (int i = 1; i < MC5_PROOF_MAX; i++)   // unused entries stay zero
        TEST_ASSERT_EQUAL_UINT32(0, v.entry[i].id);
    uint8_t out[MC5_TEXT_MAX];
    TEST_ASSERT_EQUAL(85, mc5T22Encode(v, out, sizeof out));
    TEST_ASSERT_EQUAL_MEMORY(&b[0], out, 85);
}

void test_vector_two_messages()
{
    const std::vector<uint8_t> b = fromHex(
        "DEADBEEF"                // key number
        "FFFFFFFF"                // UTC maximum
        "02"                      // count 2
        "FFFFF3FF" "0102030405060708"   // id with every allowed bit set, hash
        "00000000" "F1F2F3F4F5F6F7F8"   // id 0, hash
        + rep("00FF", 32));       // signature
    TEST_ASSERT_EQUAL(73 + 24, (int)b.size());
    Mc5Proof v;
    TEST_ASSERT_EQUAL(0, decodeHeap(b, v));
    TEST_ASSERT_EQUAL_UINT8(0xDE, v.keyId[0]);
    TEST_ASSERT_EQUAL_UINT8(0xEF, v.keyId[3]);
    TEST_ASSERT_EQUAL_UINT32(0xFFFFFFFFu, v.utc);
    TEST_ASSERT_EQUAL(2, v.count);
    TEST_ASSERT_EQUAL_UINT32(0xFFFFF3FFu, v.entry[0].id);
    TEST_ASSERT_EQUAL_UINT8(0x01, v.entry[0].hash[0]);
    TEST_ASSERT_EQUAL_UINT32(0, v.entry[1].id);
    TEST_ASSERT_EQUAL_UINT8(0xF8, v.entry[1].hash[7]);
    TEST_ASSERT_EQUAL_UINT8(0x00, v.sig[0]);
    TEST_ASSERT_EQUAL_UINT8(0xFF, v.sig[63]);
    uint8_t out[MC5_TEXT_MAX];
    TEST_ASSERT_EQUAL(97, mc5T22Encode(v, out, sizeof out));
    TEST_ASSERT_EQUAL_MEMORY(&b[0], out, 97);
}

void test_smallest_and_largest()
{
    TEST_ASSERT_EQUAL(85, (int)enc(sample(1)).size());
    const std::vector<uint8_t> big = enc(sample(10));
    TEST_ASSERT_EQUAL(193, (int)big.size());   // 73 + 12 * 10, fits the 195 bytes of a body
    TEST_ASSERT_TRUE(big.size() <= MC5_TEXT_MAX);
    Mc5Proof v, s = sample(10);
    TEST_ASSERT_EQUAL(0, decodeHeap(big, v));
    TEST_ASSERT_EQUAL_MEMORY(&s, &v, sizeof s);
    // one more message: count 11 refused in both directions
    Mc5Proof c = sample(10);
    c.count = 11;
    uint8_t out[300];
    TEST_ASSERT_EQUAL(MC5_E_RANGE, mc5T22Encode(c, out, sizeof out));
    std::vector<uint8_t> b = big;
    b.insert(b.begin() + 9 + 120, 12, 0);
    b[8] = 11;
    TEST_ASSERT_EQUAL(MC5_E_LENGTH, decodeHeap(b, v));   // 205 bytes: more than a body can hold
    b = big;
    b[8] = 11;
    TEST_ASSERT_EQUAL(MC5_E_RANGE, decodeHeap(b, v));    // right length, count 11
}

void test_count_limits()
{
    uint8_t out[MC5_TEXT_MAX];
    Mc5Proof v = sample(1);
    v.count = 0;
    TEST_ASSERT_EQUAL(MC5_E_RANGE, mc5T22Encode(v, out, sizeof out));
    v.count = 255;
    TEST_ASSERT_EQUAL(MC5_E_RANGE, mc5T22Encode(v, out, sizeof out));
    std::vector<uint8_t> b = enc(sample(1));
    b[8] = 0;
    TEST_ASSERT_EQUAL(MC5_E_RANGE, decodeHeap(b, v));
    TEST_ASSERT_EQUAL(0, v.count);
    b[8] = 255;
    TEST_ASSERT_EQUAL(MC5_E_RANGE, decodeHeap(b, v));
    for (unsigned c = 1; c <= 10; c++)
        TEST_ASSERT_EQUAL((int)(73 + 12 * c), (int)enc(sample(c)).size());
}

void test_id_bits()
{
    uint8_t out[MC5_TEXT_MAX];
    const uint32_t bad[] = {0x400u, 0x800u, 0xC00u, 0x00010400u, 0x80000800u};
    for (unsigned i = 0; i < sizeof bad / sizeof bad[0]; i++)
    {
        Mc5Proof p = sample(3);
        p.entry[2].id = bad[i];
        TEST_ASSERT_EQUAL(MC5_E_RANGE, mc5T22Encode(p, out, sizeof out));
        std::vector<uint8_t> b = enc(sample(3));
        const size_t at = 9 + 12 * 2;
        b[at] = (uint8_t)(bad[i] >> 24); b[at + 1] = (uint8_t)(bad[i] >> 16);
        b[at + 2] = (uint8_t)(bad[i] >> 8); b[at + 3] = (uint8_t)bad[i];
        Mc5Proof v;
        TEST_ASSERT_EQUAL(MC5_E_RANGE, decodeHeap(b, v));
        TEST_ASSERT_EQUAL_UINT32(0, v.entry[0].id);   // zeroed on an error
        TEST_ASSERT_EQUAL(0, v.count);
    }
    Mc5Proof p = sample(1);
    p.entry[0].id = 0x00000200u | 0x00000100u;   // bits 8 and 9 are fine
    TEST_ASSERT_EQUAL(85, mc5T22Encode(p, out, sizeof out));
    p.entry[0].id = 0xFFFFF3FFu;
    TEST_ASSERT_EQUAL(85, mc5T22Encode(p, out, sizeof out));
    // an unused entry is not looked at
    p = sample(1);
    p.entry[5].id = 0xFFFFFFFFu;
    TEST_ASSERT_EQUAL(85, mc5T22Encode(p, out, sizeof out));
}

void test_truncations()
{
    for (unsigned c = 1; c <= 10; c += 9)
    {
        const std::vector<uint8_t> b = enc(sample(c));
        Mc5Proof v;
        for (size_t n = 0; n < b.size(); n++)
        {
            const std::vector<uint8_t> t(b.begin(), b.begin() + n);
            const int r = decodeHeap(t, v);
            TEST_ASSERT_TRUE(r == MC5_E_LENGTH || r == MC5_E_RANGE);
            TEST_ASSERT_EQUAL(0, v.count);
        }
        std::vector<uint8_t> x = b;
        x.push_back(0);
        TEST_ASSERT_EQUAL(MC5_E_LENGTH, decodeHeap(x, v));
    }
}

void test_caps()
{
    for (unsigned c = 1; c <= 10; c++)
    {
        const Mc5Proof p = sample(c);
        const int n = (int)(73 + 12 * c);
        uint8_t buf[260];
        for (int cap = 0; cap < n; cap++)
        {
            memset(buf, 0xCC, sizeof buf);
            TEST_ASSERT_EQUAL(MC5_E_LENGTH, mc5T22Encode(p, buf, (size_t)cap));
            for (int k = cap; k < (int)sizeof buf; k++)
                TEST_ASSERT_EQUAL_UINT8(0xCC, buf[k]);
        }
        memset(buf, 0xCC, sizeof buf);
        TEST_ASSERT_EQUAL(n, mc5T22Encode(p, buf, (size_t)n));
        TEST_ASSERT_EQUAL_UINT8(0xCC, buf[n]);
    }
}

void test_random()
{
    int accepted = 0, rejected = 0;
    for (int it = 0; it < 100000; it++)
    {
        std::vector<uint8_t> b;
        const unsigned kind = rnd() % 4;
        if (kind == 0)   // pure noise, any length
        {
            b.resize(rnd() % 200);
            for (size_t i = 0; i < b.size(); i++)
                b[i] = (uint8_t)rnd();
        }
        else             // valid body, random content, then 0..2 single-bit changes
        {
            Mc5Proof p = sample(1 + rnd() % 10);
            for (int k = 0; k < 4; k++) p.keyId[k] = (uint8_t)rnd();
            p.utc = rnd();
            for (unsigned i = 0; i < p.count; i++)
            {
                p.entry[i].id = rnd() & MC5_ID_MASK;
                for (int k = 0; k < 8; k++) p.entry[i].hash[k] = (uint8_t)rnd();
            }
            for (int k = 0; k < 64; k++) p.sig[k] = (uint8_t)rnd();
            b = enc(p);
            for (unsigned f = rnd() % 3 * (kind - 1); f > 0; f--)
                b[rnd() % b.size()] ^= (uint8_t)(1u << (rnd() % 8));
        }
        Mc5Proof v;
        if (decodeHeap(b, v) == 0)
        {
            accepted++;
            uint8_t out[MC5_TEXT_MAX];
            const int n = mc5T22Encode(v, out, sizeof out);
            TEST_ASSERT_EQUAL((int)b.size(), n);
            TEST_ASSERT_EQUAL_MEMORY(&b[0], out, b.size());
        }
        else
        {
            rejected++;
            TEST_ASSERT_EQUAL(0, v.count);
        }
    }
    TEST_ASSERT_TRUE(accepted > 20000);
    TEST_ASSERT_TRUE(rejected > 1000);
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_vector_one_message);
    RUN_TEST(test_vector_two_messages);
    RUN_TEST(test_smallest_and_largest);
    RUN_TEST(test_count_limits);
    RUN_TEST(test_id_bits);
    RUN_TEST(test_truncations);
    RUN_TEST(test_caps);
    RUN_TEST(test_random);
    return UNITY_END();
}
