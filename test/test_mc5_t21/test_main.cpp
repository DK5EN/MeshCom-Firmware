// MC5-APP-01: type 21 (status), src/mc5_t21.cpp: hand-written vectors, limits, truncations, canary, 100,000 random bodies.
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

std::vector<uint8_t> fromHex(const std::string &s)
{
    std::vector<uint8_t> v;
    for (size_t i = 0; i + 1 < s.size(); i += 2)
        v.push_back((uint8_t)strtoul(s.substr(i, 2).c_str(), NULL, 16));
    return v;
}

// Exactly sized heap copy: ASan flags every byte read past it.
uint8_t *heapCopy(const uint8_t *p, size_t n)
{
    uint8_t *b = (uint8_t *)malloc(n ? n : 1);
    if (n)
        memcpy(b, p, n);
    return b;
}

int decodeVec(const std::vector<uint8_t> &b, Mc5Status &v)
{
    uint8_t *h = heapCopy(b.data(), b.size());
    const int r = mc5T21Decode(h, b.size(), v);
    free(h);
    return r;
}

Mc5Status base()
{
    Mc5Status v;
    memset(&v, 0, sizeof v);
    strcpy(v.to.call, "DK5EN");
    v.to.ssid = 1;
    v.xid = 7;
    v.state = MC5_X_PROGRESS;
    return v;
}

std::vector<uint8_t> enc(const Mc5Status &v)
{
    uint8_t b[256];
    const int n = mc5T21Encode(v, b, sizeof b);
    TEST_ASSERT_TRUE(n > 0);
    return std::vector<uint8_t>(b, b + n);
}

void same(const Mc5Status &a, const Mc5Status &b)
{
    TEST_ASSERT_EQUAL_STRING(a.to.call, b.to.call);
    TEST_ASSERT_EQUAL_UINT8(a.to.ssid, b.to.ssid);
    TEST_ASSERT_EQUAL_UINT16(a.xid, b.xid);
    TEST_ASSERT_EQUAL_UINT8(a.state, b.state);
    TEST_ASSERT_EQUAL_UINT8(a.reason, b.reason);
    TEST_ASSERT_EQUAL_UINT8(a.mapLen, b.mapLen);
    TEST_ASSERT_EQUAL_MEMORY(a.map, b.map, sizeof a.map);
    TEST_ASSERT_EQUAL(a.hasPath, b.hasPath);
    TEST_ASSERT_EQUAL_UINT8(a.path.count, b.path.count);
    TEST_ASSERT_EQUAL_MEMORY(a.path.hash, b.path.hash, sizeof a.path.hash);
}

// A valid status with the longest content: 9 characters, 15 relays, 32 map bytes.
Mc5Status largest()
{
    Mc5Status v = base();
    strcpy(v.to.call, "ABCDEFGH1");
    v.to.ssid = 110;
    v.xid = 0xFFFF;
    v.state = MC5_X_FAILED;
    v.reason = MC5_R_NOT_LISTENING;
    v.hasPath = true;
    v.path.count = 15;
    for (int i = 0; i < 15; i++)
        v.path.hash[i] = (uint16_t)(0x1000 + i);
    v.mapLen = 32;
    memset(v.map, 0xFF, 31);
    v.map[31] = 0xFE;
    return v;
}
} // namespace

void setUp() {}
void tearDown() {}

void test_vector_map_bits()
{
    // DK5EN-1 | xid 0x0102 | state 2 | reason 0 | flags 0 | map blocks 0, 7, 8, 254
    const std::vector<uint8_t> b = fromHex("444B35454E81" "0102" "02" "00" "00"
                                           "81"   // blocks 0 (bit 7) and 7 (bit 0) of byte 0
                                           "80"   // block 8 = bit 7 of byte 1
                                           "00000000000000000000000000000000000000000000000000000000" "00"   // bytes 2..30 (29 bytes)
                                           "02"); // block 254 = bit 6 of byte 31 counted from the top = value 0x02
    TEST_ASSERT_EQUAL(43, (int)b.size());
    Mc5Status v;
    TEST_ASSERT_EQUAL(0, decodeVec(b, v));
    TEST_ASSERT_EQUAL_STRING("DK5EN", v.to.call);
    TEST_ASSERT_EQUAL(1, v.to.ssid);
    TEST_ASSERT_EQUAL(0x0102, v.xid);
    TEST_ASSERT_EQUAL(MC5_X_PROGRESS, v.state);
    TEST_ASSERT_EQUAL(0, v.reason);
    TEST_ASSERT_FALSE(v.hasPath);
    TEST_ASSERT_EQUAL(32, v.mapLen);
    TEST_ASSERT_EQUAL_HEX8(0x81, v.map[0]);
    TEST_ASSERT_EQUAL_HEX8(0x80, v.map[1]);
    TEST_ASSERT_EQUAL_HEX8(0x02, v.map[31]);
    uint8_t o[64];
    TEST_ASSERT_EQUAL(43, mc5T21Encode(v, o, sizeof o));
    TEST_ASSERT_EQUAL_MEMORY(b.data(), o, 43);
}

void test_vector_path()
{
    // A | xid 0xFFFF | failed | reason 9 | flags 1 (path) | 2 relays 0x1234 0xABCD | no map
    const std::vector<uint8_t> b = fromHex("4180" "FFFF" "06" "09" "01" "02" "1234" "ABCD");
    Mc5Status v;
    TEST_ASSERT_EQUAL(0, decodeVec(b, v));
    TEST_ASSERT_EQUAL_STRING("A", v.to.call);
    TEST_ASSERT_EQUAL(0, v.to.ssid);
    TEST_ASSERT_EQUAL(0xFFFF, v.xid);
    TEST_ASSERT_EQUAL(MC5_X_FAILED, v.state);
    TEST_ASSERT_EQUAL(MC5_R_NOT_LISTENING, v.reason);
    TEST_ASSERT_TRUE(v.hasPath);
    TEST_ASSERT_EQUAL(2, v.path.count);
    TEST_ASSERT_EQUAL_HEX16(0x1234, v.path.hash[0]);
    TEST_ASSERT_EQUAL_HEX16(0xABCD, v.path.hash[1]);
    TEST_ASSERT_EQUAL(0, v.mapLen);
    uint8_t o[64];
    TEST_ASSERT_EQUAL((int)b.size(), mc5T21Encode(v, o, sizeof o));
    TEST_ASSERT_EQUAL_MEMORY(b.data(), o, b.size());
}

void test_vector_minimal_and_path_with_map()
{
    // DK5EN-110 (0x80 + 110 = 0xEE) | xid 1 | accept | reason 0 | flags 0 | map 0x01 = block 7
    std::vector<uint8_t> b = fromHex("444B35454E" "EE" "0001" "01" "00" "00" "01");
    Mc5Status v;
    TEST_ASSERT_EQUAL(0, decodeVec(b, v));
    TEST_ASSERT_EQUAL(110, v.to.ssid);
    TEST_ASSERT_EQUAL(MC5_X_ACCEPT, v.state);
    TEST_ASSERT_EQUAL(1, v.mapLen);
    TEST_ASSERT_EQUAL_HEX8(0x01, v.map[0]);
    uint8_t o[64];
    TEST_ASSERT_EQUAL((int)b.size(), mc5T21Encode(v, o, sizeof o));
    TEST_ASSERT_EQUAL_MEMORY(b.data(), o, b.size());
    // X0 | xid 0x8000 | done | reason 0 | flags 1 | path of 1 relay 0x0001 | map 0xC0 (blocks 0, 1)
    b = fromHex("5880" "8000" "03" "00" "01" "01" "0001" "C0");
    TEST_ASSERT_EQUAL(0, decodeVec(b, v));
    TEST_ASSERT_EQUAL(MC5_X_DONE, v.state);
    TEST_ASSERT_TRUE(v.hasPath);
    TEST_ASSERT_EQUAL(1, v.path.count);
    TEST_ASSERT_EQUAL_HEX8(0xC0, v.map[0]);
    TEST_ASSERT_EQUAL((int)b.size(), mc5T21Encode(v, o, sizeof o));
    TEST_ASSERT_EQUAL_MEMORY(b.data(), o, b.size());
}

void test_smallest_and_largest()
{
    Mc5Status v = base();
    std::vector<uint8_t> b = enc(v);
    TEST_ASSERT_EQUAL(11, (int)b.size());   // 6 station + 2 xid + state + reason + flags
    Mc5Status d;
    TEST_ASSERT_EQUAL(0, decodeVec(b, d));
    same(v, d);

    Mc5Status big = largest();
    b = enc(big);
    TEST_ASSERT_EQUAL(78, (int)b.size());   // 10 + 5 + 31 path + 32 map; fits 195 with room to spare
    TEST_ASSERT_TRUE(b.size() <= MC5_TEXT_MAX);
    TEST_ASSERT_EQUAL(0, decodeVec(b, d));
    same(big, d);
    // one more map byte is refused, both directions
    b.push_back(0x01);
    TEST_ASSERT_EQUAL(MC5_E_RANGE, decodeVec(b, d));
    big.mapLen = 33;
    uint8_t o[256];
    TEST_ASSERT_EQUAL(MC5_E_RANGE, mc5T21Encode(big, o, sizeof o));
}

void test_fields()
{
    Mc5Status v = base(), d;
    uint8_t o[256];
    // xid
    v.xid = 0;
    TEST_ASSERT_EQUAL(MC5_E_RANGE, mc5T21Encode(v, o, sizeof o));
    TEST_ASSERT_EQUAL(MC5_E_RANGE, decodeVec(fromHex("444B35454E81" "0000" "02" "00" "00"), d));
    v.xid = 1;
    TEST_ASSERT_TRUE(mc5T21Encode(v, o, sizeof o) > 0);
    // state 1..6
    for (unsigned s = 0; s < 9; s++)
    {
        v.state = (uint8_t)s;
        const bool good = s >= 1 && s <= 6;
        TEST_ASSERT_EQUAL(good ? 11 : MC5_E_RANGE, mc5T21Encode(v, o, sizeof o));
        char h[40];
        snprintf(h, sizeof h, "444B35454E810001%02X0000", s);
        TEST_ASSERT_EQUAL(good ? 0 : MC5_E_RANGE, decodeVec(fromHex(h), d));
    }
    // reason 0..9
    v.state = 4;
    for (unsigned r = 0; r < 12; r++)
    {
        v.reason = (uint8_t)r;
        const bool good = r <= 9;
        TEST_ASSERT_EQUAL(good ? 11 : MC5_E_RANGE, mc5T21Encode(v, o, sizeof o));
        char h[40];
        snprintf(h, sizeof h, "444B35454E81000104%02X00", r);
        TEST_ASSERT_EQUAL(good ? 0 : MC5_E_RANGE, decodeVec(fromHex(h), d));
    }
    // reserved flag bits, each one alone
    for (int bit = 1; bit < 8; bit++)
    {
        char h[40];
        snprintf(h, sizeof h, "444B35454E8100010200%02X", 1 << bit);
        TEST_ASSERT_EQUAL(MC5_E_RANGE, decodeVec(fromHex(h), d));
    }
    // path count 15 ok, 16 refused (decoder: 16 relays would be 32 bytes)
    v = base();
    v.hasPath = true;
    v.path.count = 16;
    TEST_ASSERT_EQUAL(MC5_E_RANGE, mc5T21Encode(v, o, sizeof o));
    std::vector<uint8_t> b = fromHex("444B35454E8100010200" "01" "10");
    b.resize(b.size() + 32, 0x11);
    TEST_ASSERT_EQUAL(MC5_E_RANGE, decodeVec(b, d));
    // station: bad callsign, ssid 111
    v = base();
    v.to.call[0] = 'a';
    TEST_ASSERT_EQUAL(MC5_E_RANGE, mc5T21Encode(v, o, sizeof o));
    v = base();
    v.to.ssid = 111;
    TEST_ASSERT_EQUAL(MC5_E_RANGE, mc5T21Encode(v, o, sizeof o));
    TEST_ASSERT_EQUAL(MC5_E_RANGE, decodeVec(fromHex("444B35454EEF" "0001" "02" "00" "00"), d));
}

void test_map_rules()
{
    Mc5Status v = base(), d;
    uint8_t o[256];
    // last byte 0 refused, every length 1..32
    for (unsigned n = 1; n <= 32; n++)
    {
        v.mapLen = (uint8_t)n;
        memset(v.map, 0, sizeof v.map);
        TEST_ASSERT_EQUAL(MC5_E_RANGE, mc5T21Encode(v, o, sizeof o));
        std::vector<uint8_t> b = fromHex("444B35454E8100010200" "00");
        b.resize(11 + n, 0);   // flags 0, then n zero map bytes
        TEST_ASSERT_EQUAL(MC5_E_RANGE, decodeVec(b, d));
        v.map[n - 1] = 0x80;
        TEST_ASSERT_EQUAL((int)(11 + n), mc5T21Encode(v, o, sizeof o));
    }
    // block 255 = bit 0 of byte 31: refused alone and with other bits, both directions
    v.mapLen = 32;
    memset(v.map, 0, sizeof v.map);
    v.map[31] = 0x01;
    TEST_ASSERT_EQUAL(MC5_E_RANGE, mc5T21Encode(v, o, sizeof o));
    v.map[31] = 0x03;
    TEST_ASSERT_EQUAL(MC5_E_RANGE, mc5T21Encode(v, o, sizeof o));
    std::vector<uint8_t> b = fromHex("444B35454E8100010200" "00");
    b.resize(11 + 32, 0);
    b[42] = 0x01;
    TEST_ASSERT_EQUAL(MC5_E_RANGE, decodeVec(b, d));
    b[42] = 0x02;   // block 254: allowed
    TEST_ASSERT_EQUAL(0, decodeVec(b, d));
    // bit 0 of a shorter map is just block 7 etc.
    v.mapLen = 31;
    v.map[30] = 0x01;
    v.map[31] = 0;
    TEST_ASSERT_EQUAL(42, mc5T21Encode(v, o, sizeof o));
    // map pointer data is copied, mapLen bytes only
    v = base();
    v.mapLen = 1;
    v.map[0] = 0x10;
    v.map[1] = 0x77;   // behind mapLen: ignored
    b = enc(v);
    TEST_ASSERT_EQUAL(12, (int)b.size());
    TEST_ASSERT_EQUAL(0, decodeVec(b, d));
    TEST_ASSERT_EQUAL_HEX8(0, d.map[1]);
}

void test_path_ignored_without_flag()
{
    Mc5Status v = base(), d;
    v.path.count = 5;   // hasPath false: the encoder ignores it
    v.path.hash[0] = 0x4242;
    const std::vector<uint8_t> b = enc(v);
    TEST_ASSERT_EQUAL(11, (int)b.size());
    TEST_ASSERT_EQUAL(0, decodeVec(b, d));
    TEST_ASSERT_FALSE(d.hasPath);
    TEST_ASSERT_EQUAL(0, d.path.count);
    TEST_ASSERT_EQUAL(0, d.path.hash[0]);
}

void test_truncations()
{
    Mc5Status vs[3] = {base(), largest(), base()};
    vs[2].hasPath = true;
    vs[2].path.count = 3;
    vs[2].path.hash[2] = 9;
    vs[2].mapLen = 2;
    vs[2].map[1] = 4;
    for (int k = 0; k < 3; k++)
    {
        const std::vector<uint8_t> b = enc(vs[k]);
        // bytes before the map: station, xid, state, reason, flags, path
        size_t head = 6 + 5 + (vs[k].hasPath ? 1 + 2 * (size_t)vs[k].path.count : 0);
        if (k == 1)
            head = 9 + 1 + 5 + 31;
        for (size_t n = 0; n < b.size(); n++)
        {
            Mc5Status d;
            const int r = decodeVec(std::vector<uint8_t>(b.begin(), b.begin() + n), d);
            if (n < head)
                TEST_ASSERT_EQUAL(MC5_E_LENGTH, r);   // header cut: always too short
            else if (r == 0)
            {   // map is the rest: a shorter map may still be a valid body, and then it round trips
                uint8_t o[256];
                TEST_ASSERT_EQUAL((int)n, mc5T21Encode(d, o, sizeof o));
                TEST_ASSERT_EQUAL_MEMORY(b.data(), o, n);
            }
            else
                TEST_ASSERT_EQUAL(MC5_E_RANGE, r);   // last map byte 0
            if (r != 0)
            {
                Mc5Status z;
                memset(&z, 0, sizeof z);
                TEST_ASSERT_EQUAL_MEMORY(&z, &d, sizeof z);
            }
        }
    }
}

void test_cap_and_canary()
{
    const Mc5Status vs[2] = {base(), largest()};
    for (int k = 0; k < 2; k++)
    {
        const int n = (int)enc(vs[k]).size();
        for (int cap = 0; cap < n; cap++)
        {
            uint8_t o[260];
            memset(o, 0xA5, sizeof o);
            TEST_ASSERT_EQUAL(MC5_E_LENGTH, mc5T21Encode(vs[k], o, (size_t)cap));
            for (size_t i = (size_t)cap; i < sizeof o; i++)
                TEST_ASSERT_EQUAL_HEX8(0xA5, o[i]);
        }
        uint8_t o[260];
        memset(o, 0xA5, sizeof o);
        TEST_ASSERT_EQUAL(n, mc5T21Encode(vs[k], o, (size_t)n));
        TEST_ASSERT_EQUAL_HEX8(0xA5, o[n]);
    }
}

void test_random()
{
    int accepted = 0;
    const Mc5Status seeds[3] = {base(), largest(), base()};
    for (int i = 0; i < 100000; i++)
    {
        std::vector<uint8_t> b;
        if (i % 2)
        {   // single-bit change of a valid body
            Mc5Status s = seeds[i % 3];
            if (i % 3 == 2) { s.mapLen = 1 + rnd() % 31; for (int j = 0; j < 31; j++) s.map[j] = (uint8_t)rnd(); s.map[s.mapLen - 1] |= 0x10; }
            b = enc(s);
            const uint32_t bit = rnd() % (b.size() * 8);
            b[bit / 8] ^= (uint8_t)(1u << (bit % 8));
        }
        else
        {   // random bytes behind a plausible head so that many pass
            const size_t n = rnd() % 50;
            b = fromHex("444B35454E81" "0001" "0204" "00");
            b[7] = 1 + rnd() % 3;
            b[8] = 1 + rnd() % 8;   // state 1..8: a few refused
            b[9] = rnd() % 11;
            b[10] = (rnd() % 16 == 0) ? (uint8_t)rnd() : 0;
            for (size_t j = 0; j < n; j++)
                b.push_back((uint8_t)(rnd() % 4 ? 0 : rnd()));
            if (n && (rnd() & 1)) b.back() |= 0x10;
            if (rnd() % 8 == 0 && b.size() > 0) b.resize(rnd() % b.size());
        }
        Mc5Status d;
        const int r = decodeVec(b, d);
        if (r == 0)
        {
            accepted++;
            uint8_t o[256];
            TEST_ASSERT_EQUAL((int)b.size(), mc5T21Encode(d, o, sizeof o));
            TEST_ASSERT_EQUAL_MEMORY(b.data(), o, b.size());
        }
        else
            TEST_ASSERT_TRUE(r == MC5_E_RANGE || r == MC5_E_LENGTH);
    }
    printf("t21 random: %d accepted\n", accepted);
    TEST_ASSERT_TRUE(accepted > 1000);
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_vector_map_bits);
    RUN_TEST(test_vector_path);
    RUN_TEST(test_vector_minimal_and_path_with_map);
    RUN_TEST(test_smallest_and_largest);
    RUN_TEST(test_fields);
    RUN_TEST(test_map_rules);
    RUN_TEST(test_path_ignored_without_flag);
    RUN_TEST(test_truncations);
    RUN_TEST(test_cap_and_canary);
    RUN_TEST(test_random);
    return UNITY_END();
}
