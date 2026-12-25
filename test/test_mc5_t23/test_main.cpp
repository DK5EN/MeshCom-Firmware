// MC5-APP-01: type 23 body (EMCOM key), src/mc5_t23.cpp. Hand-written vectors, limits, truncations, canary, 100,000 random bodies.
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

const size_t kLen = 101;   // 1 flags + 4 created + 32 pub + 64 sig

// Vector A: not revoked, created 0x01020304, pub 0x10..0x2F, sig 0x40..0x7F.
const uint8_t kA[kLen] = {
    0x00,                                       // flags: not revoked
    0x01, 0x02, 0x03, 0x04,                     // created, big endian
    0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x18, 0x19, 0x1A, 0x1B, 0x1C, 0x1D, 0x1E, 0x1F,   // pub 0..15
    0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x28, 0x29, 0x2A, 0x2B, 0x2C, 0x2D, 0x2E, 0x2F,   // pub 16..31
    0x40, 0x41, 0x42, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49, 0x4A, 0x4B, 0x4C, 0x4D, 0x4E, 0x4F,   // sig 0..15
    0x50, 0x51, 0x52, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58, 0x59, 0x5A, 0x5B, 0x5C, 0x5D, 0x5E, 0x5F,   // sig 16..31
    0x60, 0x61, 0x62, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69, 0x6A, 0x6B, 0x6C, 0x6D, 0x6E, 0x6F,   // sig 32..47
    0x70, 0x71, 0x72, 0x73, 0x74, 0x75, 0x76, 0x77, 0x78, 0x79, 0x7A, 0x7B, 0x7C, 0x7D, 0x7E, 0x7F};  // sig 48..63

Mc5Key makeA()
{
    Mc5Key k;
    memset(&k, 0, sizeof k);
    k.created = 0x01020304u;
    for (int i = 0; i < 32; i++)
        k.pub[i] = (uint8_t)(0x10 + i);
    for (int i = 0; i < 64; i++)
        k.sig[i] = (uint8_t)(0x40 + i);
    return k;
}

bool same(const Mc5Key &a, const Mc5Key &b)
{
    return a.revoke == b.revoke && a.created == b.created && !memcmp(a.pub, b.pub, 32) && !memcmp(a.sig, b.sig, 64);
}

bool zeroed(const Mc5Key &k)
{
    Mc5Key z;
    memset(&z, 0, sizeof z);
    return same(k, z);
}
}  // namespace

void setUp(void) {}
void tearDown(void) {}

void test_vector_a_both_directions(void)
{
    uint8_t out[MC5_TEXT_MAX];
    const Mc5Key k = makeA();
    TEST_ASSERT_EQUAL_INT(101, mc5T23Encode(k, out, sizeof out));
    TEST_ASSERT_EQUAL_MEMORY(kA, out, kLen);
    Mc5Key d;
    TEST_ASSERT_EQUAL_INT(0, mc5T23Decode(kA, kLen, d));
    TEST_ASSERT_TRUE(same(k, d));
}

void test_vector_b_revoked_extremes(void)
{
    uint8_t b[kLen];
    memset(b, 0xFF, sizeof b);
    b[0] = 0x01;                // flags: revoked
    b[1] = b[2] = b[3] = b[4] = 0xFF;   // created 4294967295
    Mc5Key d;
    TEST_ASSERT_EQUAL_INT(0, mc5T23Decode(b, kLen, d));
    TEST_ASSERT_TRUE(d.revoke);
    TEST_ASSERT_EQUAL_UINT32(0xFFFFFFFFu, d.created);
    TEST_ASSERT_EQUAL_UINT8(0xFF, d.pub[31]);
    TEST_ASSERT_EQUAL_UINT8(0xFF, d.sig[63]);
    uint8_t out[MC5_TEXT_MAX];
    TEST_ASSERT_EQUAL_INT(101, mc5T23Encode(d, out, sizeof out));
    TEST_ASSERT_EQUAL_MEMORY(b, out, kLen);
}

void test_vector_c_zeros(void)
{
    uint8_t b[kLen];
    memset(b, 0, sizeof b);
    Mc5Key d;
    d.revoke = true;
    TEST_ASSERT_EQUAL_INT(0, mc5T23Decode(b, kLen, d));
    TEST_ASSERT_TRUE(zeroed(d));
    uint8_t out[MC5_TEXT_MAX];
    TEST_ASSERT_EQUAL_INT(101, mc5T23Encode(d, out, sizeof out));
    TEST_ASSERT_EQUAL_MEMORY(b, out, kLen);
}

void test_size_is_101_and_fits_195(void)
{
    // The body is always exactly 101 bytes, well inside the 195 of MC5_TEXT_MAX; there is no larger content.
    uint8_t out[MC5_TEXT_MAX];
    const Mc5Key k = makeA();
    TEST_ASSERT_EQUAL_INT(101, mc5T23Encode(k, out, sizeof out));
    TEST_ASSERT_TRUE(101 <= MC5_TEXT_MAX);
    TEST_ASSERT_EQUAL_INT(MC5_E_LENGTH, mc5T23Encode(k, out, 100));
    TEST_ASSERT_EQUAL_INT(101, mc5T23Encode(k, out, 101));
}

void test_flags_reserved_bits(void)
{
    Mc5Key d;
    for (int bit = 1; bit < 8; bit++)
    {
        uint8_t b[kLen];
        memcpy(b, kA, kLen);
        b[0] = (uint8_t)(1 << bit);
        TEST_ASSERT_EQUAL_INT(MC5_E_RANGE, mc5T23Decode(b, kLen, d));
        TEST_ASSERT_TRUE(zeroed(d));
        b[0] |= 1;
        TEST_ASSERT_EQUAL_INT(MC5_E_RANGE, mc5T23Decode(b, kLen, d));
        TEST_ASSERT_TRUE(zeroed(d));
    }
    uint8_t b[kLen];
    memcpy(b, kA, kLen);
    b[0] = 1;
    TEST_ASSERT_EQUAL_INT(0, mc5T23Decode(b, kLen, d));
    TEST_ASSERT_TRUE(d.revoke);
}

void test_created_limits(void)
{
    uint8_t out[MC5_TEXT_MAX];
    Mc5Key k = makeA();
    const uint32_t vals[] = {0u, 1u, 0x7FFFFFFFu, 0x80000000u, 0xFFFFFFFFu};
    for (unsigned i = 0; i < sizeof vals / sizeof vals[0]; i++)
    {
        k.created = vals[i];
        TEST_ASSERT_EQUAL_INT(101, mc5T23Encode(k, out, sizeof out));
        Mc5Key d;
        TEST_ASSERT_EQUAL_INT(0, mc5T23Decode(out, 101, d));
        TEST_ASSERT_EQUAL_UINT32(vals[i], d.created);
    }
}

void test_truncations_and_extra_byte(void)
{
    Mc5Key d;
    for (size_t n = 0; n < kLen; n++)
    {
        uint8_t *h = (uint8_t *)malloc(n ? n : 1);   // exact heap copy: ASan sees any read past it
        memcpy(h, kA, n);
        TEST_ASSERT_EQUAL_INT(MC5_E_LENGTH, mc5T23Decode(h, n, d));
        TEST_ASSERT_TRUE(zeroed(d));
        free(h);
    }
    uint8_t b[kLen + 1];
    memcpy(b, kA, kLen);
    b[kLen] = 0;
    TEST_ASSERT_EQUAL_INT(MC5_E_LENGTH, mc5T23Decode(b, kLen + 1, d));
    TEST_ASSERT_TRUE(zeroed(d));
    TEST_ASSERT_EQUAL_INT(MC5_E_LENGTH, mc5T23Decode(nullptr, 5, d));
}

void test_cap_and_canary(void)
{
    const Mc5Key k = makeA();
    for (size_t cap = 0; cap <= kLen; cap++)
    {
        uint8_t buf[kLen + 8];
        memset(buf, 0xA5, sizeof buf);
        const int r = mc5T23Encode(k, buf, cap);
        TEST_ASSERT_EQUAL_INT(cap >= kLen ? 101 : MC5_E_LENGTH, r);
        for (size_t i = cap; i < sizeof buf; i++)
            TEST_ASSERT_EQUAL_UINT8(0xA5, buf[i]);
    }
}

void test_random_bodies(void)
{
    int accepted = 0;
    for (int i = 0; i < 100000; i++)
    {
        uint8_t b[110];
        const size_t n = (i % 4 == 0) ? 101 : rnd() % 110;
        for (size_t j = 0; j < n; j++)
            b[j] = (uint8_t)rnd();
        if (n == 101 && (i & 4))
            b[0] &= 1;   // reach the accepting path often
        Mc5Key d;
        if (mc5T23Decode(b, n, d) == 0)
        {
            accepted++;
            uint8_t out[MC5_TEXT_MAX];
            TEST_ASSERT_EQUAL_INT((int)n, mc5T23Encode(d, out, sizeof out));
            TEST_ASSERT_EQUAL_MEMORY(b, out, n);
        }
        else
            TEST_ASSERT_TRUE(zeroed(d));
    }
    TEST_ASSERT_TRUE(accepted > 1000);
}

void test_bit_flips_of_valid(void)
{
    int accepted = 0;
    for (size_t bit = 0; bit < kLen * 8; bit++)
    {
        uint8_t b[kLen];
        memcpy(b, kA, kLen);
        b[bit / 8] ^= (uint8_t)(1 << (bit % 8));
        Mc5Key d;
        const int r = mc5T23Decode(b, kLen, d);
        if (bit < 8 && bit != 0)
            TEST_ASSERT_EQUAL_INT(MC5_E_RANGE, r);   // bits 1..7 of flags are reserved (bit index 0..7 is byte 0, LSB first)
        if (r == 0)
        {
            accepted++;
            uint8_t out[MC5_TEXT_MAX];
            TEST_ASSERT_EQUAL_INT(101, mc5T23Encode(d, out, sizeof out));
            TEST_ASSERT_EQUAL_MEMORY(b, out, kLen);
        }
    }
    TEST_ASSERT_EQUAL_INT((int)(kLen * 8 - 7), accepted);
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_vector_a_both_directions);
    RUN_TEST(test_vector_b_revoked_extremes);
    RUN_TEST(test_vector_c_zeros);
    RUN_TEST(test_size_is_101_and_fits_195);
    RUN_TEST(test_flags_reserved_bits);
    RUN_TEST(test_created_limits);
    RUN_TEST(test_truncations_and_extra_byte);
    RUN_TEST(test_cap_and_canary);
    RUN_TEST(test_random_bodies);
    RUN_TEST(test_bit_flips_of_valid);
    return UNITY_END();
}
