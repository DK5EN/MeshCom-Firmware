// MC5-APP-01: type 19 (offer), src/mc5_t19.cpp. Hand-written vectors, every limit, every truncation, every cap,
// 100,000 random bodies and every single-bit change of valid ones under ASan/UBSan.
#include <unity.h>

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <string>
#include <vector>

#include "mc5_frames.h"

namespace
{
typedef std::vector<uint8_t> Bytes;

uint64_t g_rng = 0x2545F4914F6CDD1Dull;
uint32_t rnd()
{
    g_rng ^= g_rng << 13;
    g_rng ^= g_rng >> 7;
    g_rng ^= g_rng << 17;
    return (uint32_t)(g_rng >> 16);
}

Bytes fromHex(const std::string &s)
{
    Bytes v;
    for (size_t i = 0; i + 1 < s.size(); i += 2)
        v.push_back((uint8_t)strtoul(s.substr(i, 2).c_str(), NULL, 16));
    return v;
}

// Exactly sized heap copy: ASan flags every byte read past it.
uint8_t *heapCopy(const Bytes &b)
{
    uint8_t *p = (uint8_t *)malloc(b.size() ? b.size() : 1);
    if (!b.empty())
        memcpy(p, b.data(), b.size());
    return p;
}

int decode(const Bytes &b, Mc5Offer &v)
{
    uint8_t *p = heapCopy(b);
    const int e = mc5T19Decode(p, b.size(), v);
    free(p);
    return e;
}

bool isZero(const Mc5Offer &v)
{
    Mc5Offer z;
    memset(&z, 0, sizeof z);
    return memcmp(&v, &z, sizeof v) == 0;
}

// Encode into an exactly sized heap buffer; returns the code, bytes in `out` on success.
int encode(const Mc5Offer &v, Bytes &out, size_t cap = MC5_TEXT_MAX)
{
    uint8_t *p = (uint8_t *)malloc(cap ? cap : 1);
    const int n = mc5T19Encode(v, p, cap);
    out.assign(p, p + (n > 0 ? n : 0));
    free(p);
    return n;
}

Mc5Offer base()   // the content of vector 1
{
    Mc5Offer v;
    memset(&v, 0, sizeof v);
    strcpy(v.to.call, "DK5EN");
    v.to.ssid = 1;
    v.xid = 0x1234;
    v.kind = MC5_K_IMAGE;
    v.format = MC5_FMT_JPEG;
    v.size = 25000;
    v.blockLen = 180;
    for (int i = 0; i < 8; i++)
        v.digest[i] = (uint8_t)(i + 1);
    strcpy(v.name, "a.jpg");
    return v;
}

// Vector 1: image, no return path. Offsets: station 0..5, xid 6, kind 8, format 9, size 10, blockLen 13, digest 14, flags 22, name 23.
const char *kVec1 =
    "444B35454E81"      // station DK5EN, 0x80 + SSID 1
    "1234"              // transfer number 0x1234
    "01"                // kind 1 image
    "01"                // format 1 JPEG
    "0061A8"            // size 25000
    "B4"                // block length 180 (139 blocks)
    "0102030405060708"  // digest
    "00"                // flags: no return path
    "612E6A7067";       // name "a.jpg"
// Vector 2: voice with a return path of two relays, empty name.
const char *kVec2 =
    "41EE"              // station A, 0x80 + SSID 110
    "FFFF"              // transfer number 65535
    "02"                // kind 2 voice
    "10"                // format 16 Codec2 1200
    "002328"            // size 9000
    "24"                // block length 36 (250 blocks)
    "AAAAAAAAAAAAAAAA"  // digest
    "01"                // flags: return path follows
    "02" "ABCD" "0001"; // path: 2 relays
// Vector 3: smallest body, file of 1 byte, format 255, 19 bytes.
const char *kVec3 =
    "4180" "0001" "03" "FF" "000001" "01" "0000000000000000" "00";

const size_t kNameAt = 23;   // name offset of vector 1

Mc5Offer biggest()   // 98 bytes: 9 character station, 15 relays, 40 byte name
{
    Mc5Offer v = base();
    memcpy(v.to.call, "ABCDEFGH9", 10);
    v.to.ssid = 110;
    v.hasBack = true;
    v.back.count = 15;
    for (int i = 0; i < 15; i++)
        v.back.hash[i] = (uint16_t)(0x1000 + i);
    memset(v.name, 'n', 40);
    v.name[40] = 0;
    return v;
}

void expectSame(const Mc5Offer &a, const Mc5Offer &b)
{
    TEST_ASSERT_EQUAL_STRING(a.to.call, b.to.call);
    TEST_ASSERT_EQUAL_UINT8(a.to.ssid, b.to.ssid);
    TEST_ASSERT_EQUAL_UINT16(a.xid, b.xid);
    TEST_ASSERT_EQUAL_UINT8(a.kind, b.kind);
    TEST_ASSERT_EQUAL_UINT8(a.format, b.format);
    TEST_ASSERT_EQUAL_UINT32(a.size, b.size);
    TEST_ASSERT_EQUAL_UINT8(a.blockLen, b.blockLen);
    TEST_ASSERT_EQUAL_MEMORY(a.digest, b.digest, 8);
    TEST_ASSERT_EQUAL(a.hasBack, b.hasBack);
    TEST_ASSERT_EQUAL_UINT8(a.back.count, b.back.count);
    for (int i = 0; i < a.back.count; i++)
        TEST_ASSERT_EQUAL_UINT16(a.back.hash[i], b.back.hash[i]);
    TEST_ASSERT_EQUAL_STRING(a.name, b.name);
}

void expectEncodes(const Mc5Offer &v, const Bytes &want)
{
    Bytes got;
    TEST_ASSERT_EQUAL((int)want.size(), encode(v, got));
    TEST_ASSERT_TRUE(got == want);
}

void expectEncodeErr(const Mc5Offer &v, int err)
{
    Bytes got;
    TEST_ASSERT_EQUAL(err, encode(v, got));
}

void expectDecodeErr(const Bytes &b, int err)
{
    Mc5Offer v;
    memset(&v, 0x5A, sizeof v);
    TEST_ASSERT_EQUAL(err, decode(b, v));
    TEST_ASSERT_TRUE(isZero(v));
}

Bytes with(Bytes b, size_t at, uint8_t val)
{
    b[at] = val;
    return b;
}

// Vector 1 with size, block length changed (decoder side of the limits).
Bytes vec1Size(uint32_t size, uint8_t blockLen, uint8_t kind = 1)
{
    Bytes b = fromHex(kVec1);
    b[8] = kind;
    b[10] = (uint8_t)(size >> 16);
    b[11] = (uint8_t)(size >> 8);
    b[12] = (uint8_t)size;
    b[13] = blockLen;
    return b;
}

void test_vectors_both_ways()
{
    Mc5Offer v = base();
    expectEncodes(v, fromHex(kVec1));
    Mc5Offer d;
    TEST_ASSERT_EQUAL(0, decode(fromHex(kVec1), d));
    expectSame(v, d);

    Mc5Offer v2;
    memset(&v2, 0, sizeof v2);
    strcpy(v2.to.call, "A");
    v2.to.ssid = 110;
    v2.xid = 0xFFFF;
    v2.kind = MC5_K_VOICE;
    v2.format = MC5_FMT_CODEC2_1200;
    v2.size = 9000;
    v2.blockLen = 36;
    memset(v2.digest, 0xAA, 8);
    v2.hasBack = true;
    v2.back.count = 2;
    v2.back.hash[0] = 0xABCD;
    v2.back.hash[1] = 0x0001;
    expectEncodes(v2, fromHex(kVec2));
    TEST_ASSERT_EQUAL(0, decode(fromHex(kVec2), d));
    expectSame(v2, d);

    Mc5Offer v3;
    memset(&v3, 0, sizeof v3);
    strcpy(v3.to.call, "A");
    v3.xid = 1;
    v3.kind = MC5_K_FILE;
    v3.format = 255;
    v3.size = 1;
    v3.blockLen = 1;
    expectEncodes(v3, fromHex(kVec3));
    TEST_ASSERT_EQUAL(0, decode(fromHex(kVec3), d));
    expectSame(v3, d);
    TEST_ASSERT_EQUAL(19, (int)fromHex(kVec3).size());
}

void test_smallest_and_largest()
{
    Bytes b;
    Mc5Offer d;
    const Mc5Offer big = biggest();
    TEST_ASSERT_EQUAL(98, encode(big, b));   // 10 station + 17 fixed + 31 path + 40 name; 195 would be allowed
    TEST_ASSERT_TRUE(b.size() <= MC5_TEXT_MAX);
    TEST_ASSERT_EQUAL(0, decode(b, d));
    expectSame(big, d);
    // one more name byte is refused in both directions
    Mc5Offer over = big;
    memset(over.name, 'n', 41);
    expectEncodeErr(over, MC5_E_RANGE);
    Bytes b41 = b;
    b41.push_back('n');
    expectDecodeErr(b41, MC5_E_LENGTH);
    // one more relay, one more station character
    over = big;
    over.back.count = 16;
    expectEncodeErr(over, MC5_E_RANGE);
    over = big;
    memcpy(over.to.call, "ABCDEFGH91", 10);
    expectEncodeErr(over, MC5_E_RANGE);
    // no name, no path: 19 bytes
    over = base();
    over.name[0] = 0;
    TEST_ASSERT_EQUAL(23, encode(over, b));
}

void test_fields_encoder()
{
    Mc5Offer v;
    v = base(); v.xid = 0; expectEncodeErr(v, MC5_E_RANGE);
    v = base(); v.xid = 1; Bytes b; TEST_ASSERT_EQUAL(23 + 5, encode(v, b));
    v = base(); v.xid = 0xFFFF; TEST_ASSERT_EQUAL(28, encode(v, b));
    v = base(); v.kind = 0; expectEncodeErr(v, MC5_E_RANGE);
    v = base(); v.kind = 4; expectEncodeErr(v, MC5_E_RANGE);
    v = base(); v.kind = 255; expectEncodeErr(v, MC5_E_RANGE);
    for (int f = 0; f < 256; f++)   // every format is valid with every kind
        for (int k = 1; k <= 3; k++)
        {
            v = base(); v.format = (uint8_t)f; v.kind = (uint8_t)k; v.size = 100; v.blockLen = 100;
            TEST_ASSERT_EQUAL(28, encode(v, b));
        }
    const uint32_t lim[4] = {0, MC5_IMAGE_MAX, MC5_VOICE_MAX, MC5_FILE_MAX};
    for (uint8_t k = 1; k <= 3; k++)
    {
        v = base(); v.kind = k; v.size = lim[k];
        TEST_ASSERT_EQUAL(28, encode(v, b));
        v.size = lim[k] + 1; expectEncodeErr(v, MC5_E_RANGE);
        v.size = 1; TEST_ASSERT_EQUAL(28, encode(v, b));
        v.size = 0; expectEncodeErr(v, MC5_E_RANGE);
        v.size = 0x1000000u; expectEncodeErr(v, MC5_E_RANGE);   // does not fit 3 bytes either
        v.size = 0xFFFFFFFFu; expectEncodeErr(v, MC5_E_RANGE);
    }
    v = base(); v.size = 9000; v.blockLen = 0; expectEncodeErr(v, MC5_E_RANGE);
    v = base(); v.size = 9000; v.blockLen = 181; expectEncodeErr(v, MC5_E_RANGE);
    v = base(); v.size = 9000; v.blockLen = 180; TEST_ASSERT_EQUAL(28, encode(v, b));
    // blocks: 255 allowed, 256 refused (small block length)
    v = base(); v.blockLen = 10; v.size = 2550; TEST_ASSERT_EQUAL(28, encode(v, b));
    v.size = 2551; expectEncodeErr(v, MC5_E_RANGE);
    v.size = 2541; TEST_ASSERT_EQUAL(28, encode(v, b));   // 255 blocks, last one has 1 byte
    v = base(); v.blockLen = 1; v.size = 255; TEST_ASSERT_EQUAL(28, encode(v, b));
    v.size = 256; expectEncodeErr(v, MC5_E_RANGE);
    v = base(); v.blockLen = 98; v.size = 25000; expectEncodeErr(v, MC5_E_RANGE);   // 25000 / 98 = 255.1: 256 blocks
    v.blockLen = 99; TEST_ASSERT_EQUAL(28, encode(v, b));
}

void test_fields_decoder()
{
    Mc5Offer d;
    TEST_ASSERT_EQUAL(0, decode(vec1Size(25000, 180), d));
    expectDecodeErr(vec1Size(25001, 180), MC5_E_RANGE);
    expectDecodeErr(vec1Size(0, 180), MC5_E_RANGE);
    TEST_ASSERT_EQUAL(0, decode(vec1Size(1, 1), d));
    TEST_ASSERT_EQUAL(0, decode(vec1Size(9000, 36, 2), d));
    expectDecodeErr(vec1Size(9001, 36, 2), MC5_E_RANGE);
    TEST_ASSERT_EQUAL(0, decode(vec1Size(25000, 180, 3), d));
    expectDecodeErr(vec1Size(25001, 180, 3), MC5_E_RANGE);
    expectDecodeErr(vec1Size(100, 100, 0), MC5_E_RANGE);
    expectDecodeErr(vec1Size(100, 100, 4), MC5_E_RANGE);
    expectDecodeErr(vec1Size(100, 100, 255), MC5_E_RANGE);
    expectDecodeErr(vec1Size(100, 0), MC5_E_RANGE);
    expectDecodeErr(vec1Size(100, 181), MC5_E_RANGE);
    TEST_ASSERT_EQUAL(0, decode(vec1Size(100, 180), d));
    TEST_ASSERT_EQUAL(0, decode(vec1Size(2550, 10), d));
    expectDecodeErr(vec1Size(2551, 10), MC5_E_RANGE);
    TEST_ASSERT_EQUAL(0, decode(vec1Size(255, 1), d));
    expectDecodeErr(vec1Size(256, 1), MC5_E_RANGE);
    expectDecodeErr(vec1Size(25000, 98), MC5_E_RANGE);
    // xid 0 refused, 1 and 0xFFFF fine
    Bytes b = fromHex(kVec1);
    b[6] = 0; b[7] = 0;
    expectDecodeErr(b, MC5_E_RANGE);
    b[7] = 1;
    TEST_ASSERT_EQUAL(0, decode(b, d));
    TEST_ASSERT_EQUAL_UINT16(1, d.xid);
    // every format with every kind
    for (int f = 0; f < 256; f++)
    {
        b = with(fromHex(kVec1), 9, (uint8_t)f);
        TEST_ASSERT_EQUAL(0, decode(b, d));
        TEST_ASSERT_EQUAL_UINT8((uint8_t)f, d.format);
    }
    // reserved flag bits
    for (int f = 2; f < 256; f++)
        expectDecodeErr(with(fromHex(kVec1), 22, (uint8_t)f), MC5_E_RANGE);
    // flag set but no path bytes: too short
    expectDecodeErr(with(fromHex(kVec3), 18, 1), MC5_E_LENGTH);
}

void test_station_and_path()
{
    Mc5Offer v = base();
    Bytes b;
    v.to.call[0] = 'a'; expectEncodeErr(v, MC5_E_RANGE);
    v = base(); v.to.call[0] = 0; expectEncodeErr(v, MC5_E_RANGE);
    v = base(); v.to.ssid = 110; TEST_ASSERT_EQUAL(28, encode(v, b));
    v = base(); v.to.ssid = 111; expectEncodeErr(v, MC5_E_RANGE);
    Mc5Offer d;
    expectDecodeErr(with(fromHex(kVec1), 0, 'a'), MC5_E_RANGE);
    expectDecodeErr(with(fromHex(kVec1), 5, 0xEF), MC5_E_RANGE);   // SSID code 111
    TEST_ASSERT_EQUAL(0, decode(with(fromHex(kVec1), 5, 0xEE), d));
    expectDecodeErr(with(fromHex(kVec1), 0, 0), MC5_E_RANGE);      // NUL in the callsign
    // path count 15 fine, 16 refused, in the decoder too
    Bytes q = fromHex("41EE" "FFFF" "02" "10" "002328" "24" "AAAAAAAAAAAAAAAA" "01" "10");
    for (int i = 0; i < 16; i++)
    {
        q.push_back(0);
        q.push_back((uint8_t)i);
    }
    expectDecodeErr(q, MC5_E_RANGE);
    q = fromHex("41EE" "FFFF" "02" "10" "002328" "24" "AAAAAAAAAAAAAAAA" "01" "0F");
    for (int i = 0; i < 15; i++)
    {
        q.push_back(0x12);
        q.push_back((uint8_t)i);
    }
    TEST_ASSERT_EQUAL(0, decode(q, d));
    TEST_ASSERT_EQUAL_UINT8(15, d.back.count);
    TEST_ASSERT_EQUAL_UINT16(0x120E, d.back.hash[14]);
}

void test_has_back_rules()
{
    // hasBack false: the encoder ignores back, the decoder leaves it zero
    Mc5Offer v = base();
    v.back.count = 99;
    v.back.hash[0] = 7;
    expectEncodes(v, fromHex(kVec1));
    Mc5Offer d;
    memset(&d, 0x77, sizeof d);
    TEST_ASSERT_EQUAL(0, decode(fromHex(kVec1), d));
    TEST_ASSERT_FALSE(d.hasBack);
    TEST_ASSERT_EQUAL_UINT8(0, d.back.count);
    for (int i = 0; i < MC5_RELAYS_MAX; i++)
        TEST_ASSERT_EQUAL_UINT16(0, d.back.hash[i]);
    // hasBack true with count 0: flagged, one byte path, round trips
    v = base();
    v.hasBack = true;
    Bytes b;
    TEST_ASSERT_EQUAL(29, encode(v, b));
    TEST_ASSERT_EQUAL_UINT8(1, b[22]);
    TEST_ASSERT_EQUAL_UINT8(0, b[23]);
    TEST_ASSERT_EQUAL(0, decode(b, d));
    TEST_ASSERT_TRUE(d.hasBack);
    expectSame(v, d);
    // hasBack true, count 16: refused even though the flag is the only reason
    v.back.count = 16;
    expectEncodeErr(v, MC5_E_RANGE);
}

void test_name_rules()
{
    Bytes b;
    Mc5Offer d;
    for (int c = 0; c < 256; c++)
    {
        const bool ok = !(c < 0x20 || c == 0x7F || c == '/' || c == '\\');
        Mc5Offer v = base();
        v.name[0] = 'x';
        v.name[1] = (char)(c ? c : 'y');   // NUL cannot be in a C string: decoder only
        v.name[2] = 'z';
        v.name[3] = 0;
        if (c)
        {
            TEST_ASSERT_EQUAL(ok ? 23 + 3 : MC5_E_RANGE, encode(v, b));
            if (ok)
                TEST_ASSERT_EQUAL(0, decode(b, d));
        }
        Bytes raw = fromHex(kVec1);
        raw.resize(kNameAt);
        raw.push_back('x'); raw.push_back((uint8_t)c); raw.push_back('z');
        if (ok)
        {
            TEST_ASSERT_EQUAL(0, decode(raw, d));
            TEST_ASSERT_EQUAL_UINT8((uint8_t)c, (uint8_t)d.name[1]);
            TEST_ASSERT_EQUAL_UINT8(0, (uint8_t)d.name[3]);
        }
        else
            expectDecodeErr(raw, MC5_E_RANGE);
    }
    // a name byte is also refused at the first and last place of a 40 byte name
    Mc5Offer v = base();
    memset(v.name, 'n', 40);
    v.name[40] = 0;
    v.name[0] = '/'; expectEncodeErr(v, MC5_E_RANGE);
    v.name[0] = 'n'; v.name[39] = '\\'; expectEncodeErr(v, MC5_E_RANGE);
    v.name[39] = 0x7F; expectEncodeErr(v, MC5_E_RANGE);
    // NUL inside the name (not at the end) in the decoder
    Bytes raw = fromHex(kVec1);
    raw[kNameAt + 2] = 0;
    expectDecodeErr(raw, MC5_E_RANGE);
    // name without terminator in the encoder input
    v = base();
    memset(v.name, 'n', sizeof v.name);
    expectEncodeErr(v, MC5_E_RANGE);
    // empty name
    v = base();
    v.name[0] = 0;
    TEST_ASSERT_EQUAL(23, encode(v, b));
    TEST_ASSERT_EQUAL(0, decode(b, d));
    TEST_ASSERT_EQUAL_STRING("", d.name);
    // UTF-8 is not checked: bytes above 0x7F, also a broken sequence
    raw = fromHex(kVec1);
    raw.resize(kNameAt);
    raw.push_back(0xC3); raw.push_back(0xFF);
    TEST_ASSERT_EQUAL(0, decode(raw, d));
}

void test_truncation()
{
    Bytes bodies[4] = {fromHex(kVec1), Bytes(), fromHex(kVec2), fromHex(kVec3)};
    encode(biggest(), bodies[1]);
    const size_t nameAt[4] = {23, 58, 24, 19};   // start of the name: fixed part 19 (+ station) plus the path
    for (int k = 0; k < 4; k++)
    {
        const Bytes &b = bodies[k];
        const size_t at = nameAt[k];
        Mc5Offer d;
        for (size_t len = 0; len < b.size(); len++)
        {
            const Bytes t(b.begin(), b.begin() + len);
            if (len < at)
                expectDecodeErr(t, MC5_E_LENGTH);
            else   // inside the name (the rest): a shorter name, valid
            {
                TEST_ASSERT_EQUAL(0, decode(t, d));
                Bytes again;
                TEST_ASSERT_EQUAL((int)len, encode(d, again));
                TEST_ASSERT_TRUE(again == t);
            }
        }
        TEST_ASSERT_EQUAL(0, decode(b, d));
    }
    // one byte too many behind a 40 byte name
    Bytes more = bodies[1];
    more.push_back('x');
    expectDecodeErr(more, MC5_E_LENGTH);
    // a body over 195 bytes
    expectDecodeErr(Bytes(196, 0), MC5_E_LENGTH);
    expectDecodeErr(Bytes(), MC5_E_LENGTH);
    Mc5Offer d;
    TEST_ASSERT_EQUAL(MC5_E_LENGTH, mc5T19Decode(NULL, 5, d));
    TEST_ASSERT_TRUE(isZero(d));
}

void test_every_cap()
{
    const Mc5Offer vs[3] = {base(), biggest(), base()};
    for (int k = 0; k < 3; k++)
    {
        Mc5Offer v = vs[k];
        if (k == 2) { v.hasBack = true; v.back.count = 3; }
        Bytes ref;
        const int n = encode(v, ref);
        TEST_ASSERT_TRUE(n > 0);
        for (size_t cap = 0; cap <= (size_t)n + 2; cap++)
        {
            uint8_t buf[260];
            memset(buf, 0xA5, sizeof buf);
            const int r = mc5T19Encode(v, buf, cap);
            if (cap < (size_t)n)
            {
                TEST_ASSERT_EQUAL(MC5_E_LENGTH, r);
                for (size_t i = cap; i < sizeof buf; i++)
                    TEST_ASSERT_EQUAL_UINT8(0xA5, buf[i]);   // canary: nothing behind out[cap - 1]
            }
            else
            {
                TEST_ASSERT_EQUAL(n, r);
                TEST_ASSERT_EQUAL_MEMORY(ref.data(), buf, n);
                for (size_t i = (size_t)n; i < sizeof buf; i++)
                    TEST_ASSERT_EQUAL_UINT8(0xA5, buf[i]);
            }
        }
        // heap buffer of exactly n - 1 bytes under ASan
        Bytes junk;
        TEST_ASSERT_EQUAL(MC5_E_LENGTH, encode(v, junk, (size_t)n - 1));
    }
}

// Round trip check of the property: accepted -> encode(decode(x)) == x.
bool checkProperty(const Bytes &x)
{
    Mc5Offer d;
    const int e = decode(x, d);
    if (e != 0)
    {
        TEST_ASSERT_TRUE(e == MC5_E_RANGE || e == MC5_E_LENGTH);
        TEST_ASSERT_TRUE(isZero(d));
        return false;
    }
    Bytes again;
    TEST_ASSERT_EQUAL((int)x.size(), encode(d, again));
    TEST_ASSERT_TRUE(again == x);
    return true;
}

Mc5Offer randomValid()
{
    Mc5Offer v;
    memset(&v, 0, sizeof v);
    const size_t cl = 1 + rnd() % 9;
    for (size_t i = 0; i < cl; i++)
        v.to.call[i] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789"[rnd() % 36];
    v.to.ssid = (uint8_t)(rnd() % 111);
    v.xid = (uint16_t)(1 + rnd() % 65535);
    v.kind = (uint8_t)(1 + rnd() % 3);
    v.format = (uint8_t)rnd();
    const uint32_t lim = v.kind == MC5_K_VOICE ? MC5_VOICE_MAX : MC5_IMAGE_MAX;
    v.size = 1 + rnd() % lim;
    const uint32_t minLen = (v.size + MC5_BLOCKS_MAX - 1) / MC5_BLOCKS_MAX;
    v.blockLen = (uint8_t)(minLen + rnd() % (MC5_BLOCK_MAX - minLen + 1));
    for (int i = 0; i < 8; i++)
        v.digest[i] = (uint8_t)rnd();
    v.hasBack = rnd() & 1;
    if (v.hasBack)
    {
        v.back.count = (uint8_t)(rnd() % 16);
        for (int i = 0; i < v.back.count; i++)
            v.back.hash[i] = (uint16_t)rnd();
    }
    const size_t nl = rnd() % 41;
    for (size_t i = 0; i < nl; i++)
    {
        uint8_t c;
        do
            c = (uint8_t)rnd();
        while (c < 0x20 || c == 0x7F || c == '/' || c == '\\');
        v.name[i] = (char)c;
    }
    return v;
}

void test_random_and_bit_flips()
{
    int accepted = 0;
    for (int it = 0; it < 100000; it++)
    {
        Bytes x;
        switch (it % 4)
        {
        case 0:   // pure random bytes behind a valid station
            x = fromHex("4180");
            for (size_t i = rnd() % 60; i > 0; i--)
                x.push_back((uint8_t)rnd());
            break;
        case 1:   // fully random
            for (size_t i = rnd() % 100; i > 0; i--)
                x.push_back((uint8_t)rnd());
            break;
        default:  // a valid body with one to three random byte changes, maybe cut or extended
        {
            Bytes ok;
            encode(randomValid(), ok);
            x = ok;
            for (int m = (int)(rnd() % 4); m > 0; m--)
                x[rnd() % x.size()] = (uint8_t)rnd();
            if (rnd() % 8 == 0) x.resize(rnd() % (x.size() + 1));
            if (rnd() % 8 == 0) x.push_back((uint8_t)rnd());
        }
        }
        if (checkProperty(x))
            accepted++;
    }
    TEST_ASSERT_TRUE(accepted > 10000);
    // every single-bit change of valid bodies
    int flipsOk = 0, flips = 0;
    Bytes seeds[5] = {fromHex(kVec1), fromHex(kVec2), fromHex(kVec3), Bytes(), Bytes()};
    encode(biggest(), seeds[3]);
    encode(randomValid(), seeds[4]);
    for (int s = 0; s < 5; s++)
    {
        TEST_ASSERT_TRUE(checkProperty(seeds[s]));
        for (size_t i = 0; i < seeds[s].size() * 8; i++)
        {
            Bytes x = seeds[s];
            x[i / 8] ^= (uint8_t)(1u << (i % 8));
            flips++;
            if (checkProperty(x))
                flipsOk++;
        }
    }
    TEST_ASSERT_TRUE(flipsOk > 100 && flipsOk < flips);
}
}  // namespace

void setUp(void) {}
void tearDown(void) {}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_vectors_both_ways);
    RUN_TEST(test_smallest_and_largest);
    RUN_TEST(test_fields_encoder);
    RUN_TEST(test_fields_decoder);
    RUN_TEST(test_station_and_path);
    RUN_TEST(test_has_back_rules);
    RUN_TEST(test_name_rules);
    RUN_TEST(test_truncation);
    RUN_TEST(test_every_cap);
    RUN_TEST(test_random_and_bit_flips);
    return UNITY_END();
}
