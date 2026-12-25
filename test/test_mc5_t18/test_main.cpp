// MeshCom 5 type 18 (time): src/mc5_t18.cpp. Hand-written vectors, limits, truncations, cap, 100,000 random bodies under ASan/UBSan.
#include <unity.h>

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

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

int decodeCopy(const uint8_t *p, size_t n, Mc5Time &v)
{
    uint8_t *b = heapCopy(p, n);
    const int rc = mc5T18Decode(b, n, v);
    free(b);
    return rc;
}

bool zeroed(const Mc5Time &v)
{
    return v.utc == 0 && v.source == 0 && v.errSec == 0;
}

const uint8_t kA[6] = {
    0x65, 0x7D, 0x6B, 0x80,  // utc 0x657D6B80 = 1702464384 (2023-12-13 11:26:24 UTC)
    0x01,                    // source 1 = NTP
    0x02                     // largest error 2 s
};
const uint8_t kB[6] = {
    0xFF, 0xFF, 0xFF, 0xFF,  // utc 4294967295 (any 32 bit value is valid)
    0x03,                    // source 3 = RTC
    0xFF                     // error 255 = not known
};
const uint8_t kC[6] = {
    0x00, 0x00, 0x00, 0x00,  // utc 0
    0x00,                    // source 0 = not known
    0x00                     // error 0 s
};
} // namespace

void setUp() {}
void tearDown() {}

void test_vector_a()
{
    Mc5Time v;
    TEST_ASSERT_EQUAL_INT(0, decodeCopy(kA, 6, v));
    TEST_ASSERT_EQUAL_UINT32(0x657D6B80u, v.utc);
    TEST_ASSERT_EQUAL_UINT8(MC5_TIME_NTP, v.source);
    TEST_ASSERT_EQUAL_UINT8(2, v.errSec);
    uint8_t out[6];
    TEST_ASSERT_EQUAL_INT(6, mc5T18Encode(v, out, 6));
    TEST_ASSERT_EQUAL_MEMORY(kA, out, 6);
}

void test_vector_b_and_c()
{
    const uint8_t *vec[2] = {kB, kC};
    for (int i = 0; i < 2; i++)
    {
        Mc5Time v;
        TEST_ASSERT_EQUAL_INT(0, decodeCopy(vec[i], 6, v));
        uint8_t out[6];
        TEST_ASSERT_EQUAL_INT(6, mc5T18Encode(v, out, 6));
        TEST_ASSERT_EQUAL_MEMORY(vec[i], out, 6);
    }
    Mc5Time v;
    decodeCopy(kB, 6, v);
    TEST_ASSERT_EQUAL_UINT32(0xFFFFFFFFu, v.utc);
    TEST_ASSERT_EQUAL_UINT8(MC5_TIME_RTC, v.source);
    TEST_ASSERT_EQUAL_UINT8(255, v.errSec);
    decodeCopy(kC, 6, v);
    TEST_ASSERT_TRUE(zeroed(v));
}

// The body is fixed: 6 bytes, far below the 195 byte limit, and a 7th byte is refused.
void test_size()
{
    Mc5Time v = {1, MC5_TIME_GPS, 3};
    uint8_t out[200];
    TEST_ASSERT_EQUAL_INT(6, mc5T18Encode(v, out, sizeof out));
    TEST_ASSERT_EQUAL_INT(6, mc5T18Encode(v, out, 195));
    uint8_t seven[7] = {0, 0, 0, 1, 1, 0, 0};
    TEST_ASSERT_EQUAL_INT(MC5_E_LENGTH, decodeCopy(seven, 7, v));
    TEST_ASSERT_TRUE(zeroed(v));
}

void test_source_limits()
{
    uint8_t out[6];
    for (unsigned s = 0; s < 256; s++)
    {
        Mc5Time v = {123456u, (uint8_t)s, 7};
        const int rc = mc5T18Encode(v, out, 6);
        if (s <= 3)
            TEST_ASSERT_EQUAL_INT(6, rc);
        else
            TEST_ASSERT_EQUAL_INT(MC5_E_RANGE, rc);
        uint8_t b[6] = {0, 1, 0xE2, 0x40, (uint8_t)s, 7};
        Mc5Time d;
        const int rd = decodeCopy(b, 6, d);
        if (s <= 3)
        {
            TEST_ASSERT_EQUAL_INT(0, rd);
            TEST_ASSERT_EQUAL_UINT8((uint8_t)s, d.source);
        }
        else
        {
            TEST_ASSERT_EQUAL_INT(MC5_E_RANGE, rd);
            TEST_ASSERT_TRUE(zeroed(d));
        }
    }
}

void test_utc_and_err_any_value()
{
    const uint32_t utcs[] = {0, 1, 0x7FFFFFFFu, 0x80000000u, 0xFFFFFFFEu, 0xFFFFFFFFu};
    for (size_t i = 0; i < sizeof utcs / sizeof utcs[0]; i++)
        for (unsigned e = 0; e < 256; e += 51)
        {
            Mc5Time v = {utcs[i], MC5_TIME_GPS, (uint8_t)e}, d;
            uint8_t out[6];
            TEST_ASSERT_EQUAL_INT(6, mc5T18Encode(v, out, 6));
            TEST_ASSERT_EQUAL_INT(0, decodeCopy(out, 6, d));
            TEST_ASSERT_EQUAL_UINT32(utcs[i], d.utc);
            TEST_ASSERT_EQUAL_UINT8(MC5_TIME_GPS, d.source);
            TEST_ASSERT_EQUAL_UINT8((uint8_t)e, d.errSec);
        }
}

void test_truncation()
{
    for (size_t n = 0; n < 6; n++)
    {
        Mc5Time v = {9, 9, 9};
        TEST_ASSERT_EQUAL_INT(MC5_E_LENGTH, decodeCopy(kA, n, v));
        TEST_ASSERT_TRUE(zeroed(v));
    }
    uint8_t seven[7];
    memcpy(seven, kA, 6);
    seven[6] = 0;
    Mc5Time v;
    TEST_ASSERT_EQUAL_INT(MC5_E_LENGTH, decodeCopy(seven, 7, v));
    TEST_ASSERT_TRUE(zeroed(v));
}

void test_cap_and_canary()
{
    Mc5Time v = {0x01020304u, MC5_TIME_RTC, 9};
    for (size_t cap = 0; cap < 6; cap++)
    {
        uint8_t buf[16];
        memset(buf, 0xA5, sizeof buf);
        TEST_ASSERT_EQUAL_INT(MC5_E_LENGTH, mc5T18Encode(v, buf, cap));
        for (size_t i = cap; i < sizeof buf; i++)
            TEST_ASSERT_EQUAL_HEX8(0xA5, buf[i]);
    }
    uint8_t buf[8];
    memset(buf, 0xA5, sizeof buf);
    TEST_ASSERT_EQUAL_INT(6, mc5T18Encode(v, buf, 6));
    TEST_ASSERT_EQUAL_HEX8(0xA5, buf[6]);
    TEST_ASSERT_EQUAL_HEX8(0xA5, buf[7]);
    // A bad value with a small cap is refused either way, nothing written behind cap.
    Mc5Time bad = {0, 4, 0};
    memset(buf, 0xA5, sizeof buf);
    const int rc = mc5T18Encode(bad, buf, 3);
    TEST_ASSERT_TRUE(rc == MC5_E_RANGE || rc == MC5_E_LENGTH);
    TEST_ASSERT_EQUAL_HEX8(0xA5, buf[3]);
}

void test_random_and_bitflips()
{
    g_rng = 0x2545F4914F6CDD1Dull;
    unsigned accepted = 0;
    for (int it = 0; it < 100000; it++)
    {
        uint8_t b[8];
        for (int i = 0; i < 8; i++)
            b[i] = (uint8_t)rnd();
        if (it & 1)
            b[4] &= 3;   // reach the accepted region often
        const size_t n = (it % 5 == 0) ? (rnd() % 8) : 6;
        Mc5Time v;
        if (decodeCopy(b, n, v) == 0)
        {
            accepted++;
            uint8_t out[6];
            TEST_ASSERT_EQUAL_INT(6, mc5T18Encode(v, out, 6));
            TEST_ASSERT_EQUAL_MEMORY(b, out, 6);
        }
        else
            TEST_ASSERT_TRUE(zeroed(v));
    }
    TEST_ASSERT_TRUE(accepted > 10000);
    for (int bit = 0; bit < 48; bit++)
    {
        uint8_t b[6];
        memcpy(b, kA, 6);
        b[bit / 8] ^= (uint8_t)(1u << (bit % 8));
        Mc5Time v;
        if (decodeCopy(b, 6, v) == 0)
        {
            uint8_t out[6];
            TEST_ASSERT_EQUAL_INT(6, mc5T18Encode(v, out, 6));
            TEST_ASSERT_EQUAL_MEMORY(b, out, 6);
        }
        else
            TEST_ASSERT_EQUAL_INT(MC5_E_RANGE, decodeCopy(b, 6, v));
    }
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_vector_a);
    RUN_TEST(test_vector_b_and_c);
    RUN_TEST(test_size);
    RUN_TEST(test_source_limits);
    RUN_TEST(test_utc_and_err_any_value);
    RUN_TEST(test_truncation);
    RUN_TEST(test_cap_and_canary);
    RUN_TEST(test_random_and_bitflips);
    return UNITY_END();
}
