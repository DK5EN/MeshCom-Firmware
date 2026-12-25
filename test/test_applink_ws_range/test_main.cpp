// test_applink_ws_range: the AppLink frame decoder (src/applink_ws.cpp) at its limits and error cases. Every
// fixed stream is fed in one piece and byte by byte with the same expected events; generated streams and noise are
// pinned by a checksum over everything the decoder reports.
//
//   pio test -e native_applink_ws -f test_applink_ws_range
#include <unity.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include "applink_ws.h"
#include "fnv1a.h"

void setUp(void) {}
void tearDown(void) {}

static uint32_t g_s = 0xC0FFEEu;
static uint32_t rnd(void)
{
    g_s = g_s * 1664525u + 1013904223u;
    return g_s >> 8;
}

// One client frame: FIN/opcode byte, masked length (7, 16 or 64 bit), mask, masked payload. Mostly well formed,
// sometimes broken on purpose (RSV bits, unmasked, wrong opcode, control frame too long or fragmented).
static size_t frame(uint8_t *out, size_t cap, uint8_t op, bool fin, size_t plen)
{
    size_t p = 0;
    uint8_t b0 = (uint8_t)((fin ? 0x80 : 0) | (op & 0x0F));
    if (rnd() % 60 == 0) b0 |= 0x40;               // RSV1
    out[p++] = b0;
    const bool masked = rnd() % 50 != 0;
    const int form = plen < 126 ? (rnd() % 8 ? 0 : 1) : (plen <= 0xFFFF ? 1 : 2);
    if (form == 0) out[p++] = (uint8_t)((masked ? 0x80 : 0) | plen);
    else if (form == 1) { out[p++] = (uint8_t)((masked ? 0x80 : 0) | 126); out[p++] = (uint8_t)(plen >> 8); out[p++] = (uint8_t)plen; }
    else { out[p++] = (uint8_t)((masked ? 0x80 : 0) | 127); for (int k = 7; k >= 0; k--) out[p++] = (uint8_t)((uint64_t)plen >> (8 * k)); }
    uint8_t m[4];
    for (int k = 0; k < 4; k++) m[k] = (uint8_t)rnd();
    if (masked) for (int k = 0; k < 4; k++) out[p++] = m[k];
    for (size_t k = 0; k < plen && p < cap; k++) out[p++] = (uint8_t)(rnd() ^ (masked ? m[k & 3] : 0));
    return p;
}

// Feeds the stream in random chunks and folds every call into h: consumed count, event, and the public outputs.
static uint32_t feedRandom(uint32_t h, const uint8_t *s, size_t len)
{
    AlWsDecoder d;
    alWsDecoderInit(&d);
    size_t off = 0;
    int guard = 0;
    while (off < len && guard++ < 100000)
    {
        size_t chunk = 1 + rnd() % 64;
        if (rnd() % 4 == 0) chunk = len - off;  // sometimes everything at once
        if (chunk > len - off) chunk = len - off;
        AlWsEvent ev = AL_WS_NONE;
        const size_t used = alWsFeed(&d, s + off, chunk, &ev);
        h = fnv1aAdd(h, (uint32_t)used);
        h = fnv1aAdd(h, ev);
        h = fnv1aAdd(h, (uint32_t)d.msg_len);
        h = fnv1aBuf(h, d.msg, d.msg_len);
        h = fnv1aAdd(h, (uint32_t)d.ctl_len);
        h = fnv1aBuf(h, d.ctl, d.ctl_len);
        h = fnv1aAdd(h, d.close_code);
        h = fnv1aAdd(h, d.error_code);
        if (ev == AL_WS_ERROR) return h;        // stays in error
        if (used == 0 && chunk > 0) return h;   // nothing consumed: stuck
        off += used;
    }
    return h;
}

static void test_random_streams(void)
{
    static uint8_t s[40000];
    g_s = 0xC0FFEEu;
    uint32_t h = FNV1A_INIT;
    for (int it = 0; it < 10000; it++)
    {
        size_t len = 0;
        const int frames = 1 + rnd() % 12;
        bool inFrag = false;
        for (int f = 0; f < frames && len + 400 < sizeof(s); f++)
        {
            const uint32_t k = rnd() % 20;
            uint8_t op;
            bool fin = true;
            size_t plen;
            if (k < 3) { op = 0x9 + rnd() % 2; plen = rnd() % (k == 0 ? 130 : 126); }          // ping / pong
            else if (k == 3) { op = 0x8; plen = rnd() % 4 == 0 ? 1 : 2 + rnd() % 20; }          // close
            else if (k == 4) { op = (uint8_t)(rnd() % 16); plen = rnd() % 40; }                 // any opcode
            else if (k < 9) { op = inFrag ? 0x0 : 0x1 + rnd() % 2; fin = rnd() % 2; plen = rnd() % 160; inFrag = !fin; }
            else { op = inFrag ? 0x0 : 0x1 + rnd() % 2; fin = true; inFrag = false;
                   const uint32_t z = rnd() % 10;
                   plen = z < 3 ? 295 + rnd() % 10 : z < 5 ? rnd() % 300 : z < 6 ? 60000 + rnd() % 10000 : rnd() % 64; }
            len += frame(s + len, sizeof(s) - len, op, fin, plen);
        }
        if (rnd() % 10 == 0) // raw noise tail
            for (int n = rnd() % 64; n > 0 && len < sizeof(s); n--) s[len++] = (uint8_t)rnd();
        h = feedRandom(h, s, len);
    }
    TEST_ASSERT_EQUAL_HEX32(0xFEF4ACC8u, h);
}

// Byte streams with no structure at all.
static void test_noise(void)
{
    uint8_t s[512];
    g_s = 0xBADF00Du;
    uint32_t h = FNV1A_INIT;
    for (int it = 0; it < 20000; it++)
    {
        const size_t len = rnd() % sizeof(s);
        for (size_t k = 0; k < len; k++) s[k] = (uint8_t)rnd();
        if (len && rnd() % 2) s[0] = (uint8_t)(0x80 | (1 + rnd() % 2));   // plausible first byte
        if (len > 1 && rnd() % 2) s[1] |= 0x80;                           // masked
        h = feedRandom(h, s, len);
    }
    TEST_ASSERT_EQUAL_HEX32(0x698273F8u, h);
}

// ---- fixed streams ------------------------------------------------------------------------------------------

// One client frame with a fixed mask. form: 0 = shortest length field, 126 / 127 = that extended length field.
// Payload bytes come from pl, or (uint8_t)(first + k) when pl is null.
static std::string mk(uint8_t b0, size_t plen, size_t first = 0, int form = 0, const uint8_t *pl = nullptr,
                      bool masked = true)
{
    static const uint8_t m[4] = {0x11, 0x22, 0x33, 0x44};
    std::string f(1, (char)b0);
    const uint8_t mb = masked ? 0x80 : 0;
    if (form == 0) form = plen < 126 ? 1 : (plen <= 0xFFFF ? 126 : 127);
    if (form == 1) f += (char)(mb | plen);
    else
    {
        f += (char)(mb | form);
        for (int k = (form == 126 ? 1 : 7); k >= 0; k--) f += (char)(uint8_t)((uint64_t)plen >> (8 * k));
    }
    if (masked) f.append((const char *)m, 4);
    for (size_t k = 0; k < plen; k++)
    {
        const uint8_t v = pl ? pl[k] : (uint8_t)(first + k);
        f += (char)(uint8_t)(masked ? v ^ m[k & 3] : v);
    }
    return f;
}

// Decodes the stream in chunks of at most `step` bytes; returns the events as "BIN:300;PING:5;ERR:1009;".
// TEXT and BIN check the message bytes (0, 1, 2, ... across fragments).
static std::string run(const std::string &s, size_t step)
{
    AlWsDecoder d;
    alWsDecoderInit(&d);
    std::string log;
    size_t off = 0;
    while (off < s.size())
    {
        const size_t chunk = s.size() - off < step ? s.size() - off : step;
        AlWsEvent ev = AL_WS_NONE;
        const size_t used = alWsFeed(&d, (const uint8_t *)s.data() + off, chunk, &ev);
        off += used;
        char e[32] = "";
        if (ev == AL_WS_TEXT || ev == AL_WS_BINARY)
        {
            for (size_t k = 0; k < d.msg_len; k++)
                TEST_ASSERT_EQUAL_UINT8((uint8_t)k, d.msg[k]);
            snprintf(e, sizeof(e), "%s:%u;", ev == AL_WS_TEXT ? "TEXT" : "BIN", (unsigned)d.msg_len);
        }
        else if (ev == AL_WS_PING) snprintf(e, sizeof(e), "PING:%u;", (unsigned)d.ctl_len);
        else if (ev == AL_WS_PONG) snprintf(e, sizeof(e), "PONG:%u;", (unsigned)d.ctl_len);
        else if (ev == AL_WS_CLOSE) snprintf(e, sizeof(e), "CLOSE:%u;", (unsigned)d.close_code);
        else if (ev == AL_WS_ERROR) snprintf(e, sizeof(e), "ERR:%u;", (unsigned)d.error_code);
        log += e;
        if (ev == AL_WS_ERROR) break;
        TEST_ASSERT_TRUE(used > 0);
    }
    return log;
}

static void expect(const std::string &stream, const char *want, const char *what)
{
    TEST_ASSERT_EQUAL_STRING_MESSAGE(want, run(stream, stream.size()).c_str(), what);
    TEST_ASSERT_EQUAL_STRING_MESSAGE(want, run(stream, 1).c_str(), what);
}

// Messages of 296..302 bytes, whole or in two fragments split at every seventh point: up to 300 accepted.
static void test_limits(void)
{
    for (size_t total = 296; total <= 302; total++)
        for (size_t cut = 0; cut <= total; cut += 7)
        {
            const std::string s = cut == 0 ? mk(0x82, total) : mk(0x02, cut) + mk(0x80, total - cut, cut);
            char want[16], what[40];
            snprintf(what, sizeof(what), "total %u cut %u", (unsigned)total, (unsigned)cut);
            if (total <= 300) snprintf(want, sizeof(want), "BIN:%u;", (unsigned)total);
            else snprintf(want, sizeof(want), "ERR:1009;");
            expect(s, want, what);
        }
}

static void test_frame_cases(void)
{
    expect(mk(0x89, 125), "PING:125;", "control frame of 125");
    expect(mk(0x89, 126), "ERR:1002;", "control frame of 126");
    expect(mk(0x8A, 3), "PONG:3;", "pong");
    expect(mk(0x09, 3), "ERR:1002;", "fragmented ping");
    expect(mk(0x02, 7) + mk(0x89, 5) + mk(0x80, 13, 7), "PING:5;BIN:20;", "ping between two fragments");
    expect(mk(0x01, 7) + mk(0x80, 13, 7), "TEXT:20;", "fragmented text");
    expect(mk(0x80, 3), "ERR:1002;", "continuation without a start");
    expect(mk(0x02, 3) + mk(0x81, 3), "ERR:1002;", "new start inside a fragmented message");
    expect(mk(0x82, 200) + mk(0x82, 200), "BIN:200;BIN:200;", "two messages: the limit is per message");
    expect(mk(0x82, 0), "BIN:0;", "empty message");
    const uint8_t rsvd[] = {0x3, 0x4, 0x5, 0x6, 0x7, 0xB, 0xC, 0xD, 0xE, 0xF};
    for (uint8_t op : rsvd)
        expect(mk((uint8_t)(0x80 | op), 2), "ERR:1002;", "reserved opcode");
    for (int rsv = 0x10; rsv <= 0x40; rsv <<= 1)
        expect(mk((uint8_t)(0x82 | rsv), 2), "ERR:1002;", "RSV bit");
    expect(mk(0x82, 3, 0, 0, nullptr, false), "ERR:1002;", "unmasked");
    expect(mk(0x82, 200, 0, 126), "BIN:200;", "16 bit length");
    expect(mk(0x82, 5, 0, 126), "BIN:5;", "16 bit length, not minimal");
    expect(mk(0x82, 5, 0, 127), "BIN:5;", "64 bit length");
    expect(mk(0x82, 301, 0, 126), "ERR:1009;", "16 bit length over the limit");
    expect(mk(0x82, 301, 0, 127), "ERR:1009;", "64 bit length over the limit");
    const char huge[] = {(char)0x82, (char)0xFF, 0, 0, 0, 1, 0, 0, 0, 0};
    expect(std::string(huge, sizeof(huge)), "ERR:1009;", "length 2^32");
}

static void test_close_cases(void)
{
    expect(mk(0x88, 0), "CLOSE:1005;", "close without code");
    expect(mk(0x88, 1), "ERR:1002;", "close with one byte");
    static const struct { uint16_t code; const char *want; } T[] = {
        {999, "ERR:1002;"},    {1000, "CLOSE:1000;"}, {1003, "CLOSE:1003;"}, {1004, "ERR:1002;"},
        {1005, "ERR:1002;"},   {1006, "ERR:1002;"},   {1007, "CLOSE:1007;"}, {1014, "CLOSE:1014;"},
        {1015, "ERR:1002;"},   {2999, "ERR:1002;"},   {3000, "CLOSE:3000;"}, {4999, "CLOSE:4999;"},
        {5000, "ERR:1002;"},
    };
    for (const auto &t : T)
    {
        const uint8_t pl[2] = {(uint8_t)(t.code >> 8), (uint8_t)t.code};
        expect(mk(0x88, 2, 0, 0, pl), t.want, t.want);
    }
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_limits);
    RUN_TEST(test_frame_cases);
    RUN_TEST(test_close_cases);
    RUN_TEST(test_random_streams);
    RUN_TEST(test_noise);
    return UNITY_END();
}
