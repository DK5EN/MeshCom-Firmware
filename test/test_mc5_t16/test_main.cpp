// MC5-APP-01: type 16, path ACK. Hand-written vectors, limits, truncations, canary, fuzz.
#include <string.h>

#include <unity.h>

#include "mc5_body.h"

void setUp() {}
void tearDown() {}

static Mc5PathAck mk(const char *call, uint8_t ssid, bool rej, uint16_t ack, uint8_t n)
{
    Mc5PathAck v;
    memset(&v, 0, sizeof v);
    strcpy(v.to.call, call);
    v.to.ssid = ssid;
    v.rej = rej;
    v.ackNo = ack;
    v.path.count = n;
    for (uint8_t i = 0; i < n; i++)
        v.path.hash[i] = (uint16_t)(0x1000 + i * 0x111);
    return v;
}

static bool same(const Mc5PathAck &a, const Mc5PathAck &b) { return memcmp(&a, &b, sizeof a) == 0; }

static void test_vectors()
{
    // DK5EN-1, accept, ack 999, two relays
    const uint8_t a[] = {'D', 'K', '5', 'E', 'N',   // station
                         0x81,                      // SSID 1
                         0x00,                      // flags: accept
                         0x03, 0xE7,                // ack 999
                         0x02,                      // 2 relays
                         0x12, 0x34, 0xAB, 0xCD};   // hashes
    Mc5PathAck v;
    TEST_ASSERT_EQUAL(0, mc5T16Decode(a, sizeof a, v));
    TEST_ASSERT_EQUAL_STRING("DK5EN", v.to.call);
    TEST_ASSERT_EQUAL(1, v.to.ssid);
    TEST_ASSERT_FALSE(v.rej);
    TEST_ASSERT_EQUAL(999, v.ackNo);
    TEST_ASSERT_EQUAL(2, v.path.count);
    TEST_ASSERT_EQUAL_HEX16(0x1234, v.path.hash[0]);
    TEST_ASSERT_EQUAL_HEX16(0xABCD, v.path.hash[1]);
    uint8_t o[64];
    TEST_ASSERT_EQUAL((int)sizeof a, mc5T16Encode(v, o, sizeof o));
    TEST_ASSERT_EQUAL_MEMORY(a, o, sizeof a);

    // A, SSID 110, reject, ack 0, direct
    const uint8_t b[] = {'A', 0x80 + 110, 0x01, 0x00, 0x00, 0x00};
    TEST_ASSERT_EQUAL(0, mc5T16Decode(b, sizeof b, v));
    TEST_ASSERT_EQUAL_STRING("A", v.to.call);
    TEST_ASSERT_EQUAL(110, v.to.ssid);
    TEST_ASSERT_TRUE(v.rej);
    TEST_ASSERT_EQUAL(0, v.ackNo);
    TEST_ASSERT_EQUAL(0, v.path.count);
    TEST_ASSERT_EQUAL((int)sizeof b, mc5T16Encode(v, o, sizeof o));
    TEST_ASSERT_EQUAL_MEMORY(b, o, sizeof b);
}

static void test_sizes()
{
    uint8_t o[200];
    Mc5PathAck v = mk("A", 0, false, 0, 0);
    TEST_ASSERT_EQUAL(6, mc5T16Encode(v, o, sizeof o));
    v = mk("ABCDEFGHI", 110, true, 999, 15);
    // 10 station + 1 flags + 2 ack + 1 count + 30 = 44, far below 195
    TEST_ASSERT_EQUAL(44, mc5T16Encode(v, o, sizeof o));
    Mc5PathAck d;
    TEST_ASSERT_EQUAL(0, mc5T16Decode(o, 44, d));
    TEST_ASSERT_TRUE(same(v, d));
    TEST_ASSERT_EQUAL(MC5_E_LENGTH, mc5T16Decode(o, 195, d));   // longest allowed body is 195; 44 is the true maximum
    // path of 16 relays refused
    v.path.count = 16;
    TEST_ASSERT_EQUAL(MC5_E_RANGE, mc5T16Encode(v, o, sizeof o));
}

static void test_fields()
{
    uint8_t o[64];
    Mc5PathAck v = mk("DK5EN", 7, false, 999, 1), d;
    TEST_ASSERT_EQUAL(MC5_E_RANGE, (v.ackNo = 1000, mc5T16Encode(v, o, sizeof o)));
    v.ackNo = 999;
    TEST_ASSERT_TRUE(mc5T16Encode(v, o, sizeof o) > 0);
    v.to.ssid = 110;
    TEST_ASSERT_TRUE(mc5T16Encode(v, o, sizeof o) > 0);
    v.to.ssid = 111;
    TEST_ASSERT_EQUAL(MC5_E_RANGE, mc5T16Encode(v, o, sizeof o));
    v.to.ssid = 0;
    strcpy(v.to.call, "");
    TEST_ASSERT_EQUAL(MC5_E_RANGE, mc5T16Encode(v, o, sizeof o));
    strcpy(v.to.call, "dk5en");
    TEST_ASSERT_EQUAL(MC5_E_RANGE, mc5T16Encode(v, o, sizeof o));
    memset(v.to.call, 'A', 10);   // 10 characters, no NUL
    TEST_ASSERT_EQUAL(MC5_E_RANGE, mc5T16Encode(v, o, sizeof o));

    // decoder: ack number 1000, flags bit 1, SSID 111, bad char, 16 relays
    const uint8_t good[] = {'A', 0x80, 0x00, 0x03, 0xE7, 0x00};
    TEST_ASSERT_EQUAL(0, mc5T16Decode(good, sizeof good, d));
    uint8_t x[sizeof good];
    memcpy(x, good, sizeof x);
    x[3] = 0x03; x[4] = 0xE8;
    TEST_ASSERT_EQUAL(MC5_E_RANGE, mc5T16Decode(x, sizeof x, d));
    memcpy(x, good, sizeof x);
    x[2] = 0x02;
    TEST_ASSERT_EQUAL(MC5_E_RANGE, mc5T16Decode(x, sizeof x, d));
    x[2] = 0x80;
    TEST_ASSERT_EQUAL(MC5_E_RANGE, mc5T16Decode(x, sizeof x, d));
    memcpy(x, good, sizeof x);
    x[1] = 0x80 + 111;
    TEST_ASSERT_EQUAL(MC5_E_RANGE, mc5T16Decode(x, sizeof x, d));
    memcpy(x, good, sizeof x);
    x[0] = 'a';
    TEST_ASSERT_EQUAL(MC5_E_RANGE, mc5T16Decode(x, sizeof x, d));
    memcpy(x, good, sizeof x);
    x[5] = 16;
    TEST_ASSERT_EQUAL(MC5_E_RANGE, mc5T16Decode(x, sizeof x, d));
    x[5] = 15;   // 15 announced but none present
    TEST_ASSERT_EQUAL(MC5_E_LENGTH, mc5T16Decode(x, sizeof x, d));
    // a failed decode leaves the struct zeroed
    d = mk("Z", 1, true, 5, 3);
    TEST_ASSERT_EQUAL(MC5_E_LENGTH, mc5T16Decode(x, sizeof x, d));
    Mc5PathAck z;
    memset(&z, 0, sizeof z);
    TEST_ASSERT_TRUE(same(z, d));
}

static void test_truncation()
{
    uint8_t o[64];
    const Mc5PathAck v = mk("DK5EN", 3, true, 42, 3);
    const int n = mc5T16Encode(v, o, sizeof o);
    TEST_ASSERT_EQUAL(5 + 1 + 1 + 2 + 1 + 6, n);
    Mc5PathAck d;
    for (int l = 0; l < n; l++)
        TEST_ASSERT_EQUAL(MC5_E_LENGTH, mc5T16Decode(o, (size_t)l, d));
    o[n] = 0;
    TEST_ASSERT_EQUAL(MC5_E_LENGTH, mc5T16Decode(o, (size_t)n + 1, d));
    TEST_ASSERT_EQUAL(0, mc5T16Decode(o, (size_t)n, d));
}

static void test_canary()
{
    const Mc5PathAck v = mk("DK5EN", 3, true, 42, 3);
    uint8_t o[64];
    const int n = mc5T16Encode(v, o, sizeof o);
    for (int cap = 0; cap < n; cap++)
    {
        uint8_t b[64];
        memset(b, 0xA5, sizeof b);
        TEST_ASSERT_EQUAL(MC5_E_LENGTH, mc5T16Encode(v, b, (size_t)cap));
        for (size_t i = (size_t)cap; i < sizeof b; i++)
            TEST_ASSERT_EQUAL_HEX8(0xA5, b[i]);
    }
    uint8_t b[64];
    memset(b, 0xA5, sizeof b);
    TEST_ASSERT_EQUAL(n, mc5T16Encode(v, b, (size_t)n));
    TEST_ASSERT_EQUAL_HEX8(0xA5, b[n]);
}

static uint32_t rng = 0x12345678u;
static uint32_t xr()
{
    rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
    return rng;
}

static void roundtrip(const uint8_t *in, size_t len, int &accepted)
{
    Mc5PathAck d;
    if (mc5T16Decode(in, len, d) == 0)
    {
        uint8_t o[200];
        const int n = mc5T16Encode(d, o, sizeof o);
        TEST_ASSERT_EQUAL((int)len, n);
        TEST_ASSERT_EQUAL_MEMORY(in, o, len);
        accepted++;
    }
}

static void test_fuzz()
{
    int accepted = 0;
    for (int i = 0; i < 100000; i++)
    {
        uint8_t b[64];
        const size_t len = xr() % 40;
        for (size_t k = 0; k < sizeof b; k++)
            b[k] = (uint8_t)xr();
        size_t l = len;
        if (i & 1)   // odd rounds: valid layout, random values, so that many bodies are accepted
        {
            const uint8_t n = (uint8_t)(xr() % 17);
            b[0] = (uint8_t)('A' + xr() % 26);
            b[1] = (uint8_t)(0x80 + xr() % 112);
            b[2] = (uint8_t)(xr() % 3);
            b[3] = (uint8_t)(xr() % 5);
            b[5] = n;
            l = 6 + 2 * (size_t)n;
        }
        roundtrip(b, l, accepted);
    }
    int fromValid = 0;
    for (int i = 0; i < 2000; i++)
    {
        uint8_t o[64], b[64];
        const Mc5PathAck v = mk("DK5EN", (uint8_t)(xr() % 111), xr() & 1, (uint16_t)(xr() % 1000), (uint8_t)(xr() % 16));
        const int n = mc5T16Encode(v, o, sizeof o);
        TEST_ASSERT_TRUE(n > 0);
        for (int bit = 0; bit < n * 8; bit++)
        {
            memcpy(b, o, (size_t)n);
            b[bit / 8] ^= (uint8_t)(1u << (bit % 8));
            roundtrip(b, (size_t)n, fromValid);
        }
    }
    TEST_ASSERT_TRUE(accepted > 100);
    TEST_ASSERT_TRUE(fromValid > 100);
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_vectors);
    RUN_TEST(test_sizes);
    RUN_TEST(test_fields);
    RUN_TEST(test_truncation);
    RUN_TEST(test_canary);
    RUN_TEST(test_fuzz);
    return UNITY_END();
}
