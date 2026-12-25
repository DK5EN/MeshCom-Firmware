// Host test for src/web_functions/web_body.h -- the request body accumulator (FORMAL-02 wave 7a).
//
//   pio test -e native_web_body   (host only, no hardware)
//
// 1. Unit cases: Content-Length edge values, push beyond want/cap, NUL bytes, short end, exact-cap buffer (ASan).
// 2. Table: (buffer size, announced length, delivered bytes) -> result code and byte count, at the limits
//    buffer size minus 1, 0, plus 1, over a scripted byte source (bytes + "stalls after k bytes").

#include <unity.h>

#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>

#include <web_functions/web_body.h>

void setUp(void) {}
void tearDown(void) {}

// ---------------------------------------------------------------- scripted source

struct Src
{
    std::vector<char> bytes;
    size_t            pos = 0;
    // stall: the source delivers bytes.size() bytes, then nothing (idle deadline / disconnect)
    bool available() const { return pos < bytes.size(); }
    int  read() { return (unsigned char)bytes[pos++]; }
};

// ---------------------------------------------------------------- driver over the accumulator

static int8_t drive(WebBodyAcc &a, char *buf, size_t cap, long cl, Src &s)
{
    int8_t b = webBodyBegin(&a, buf, cap, cl);
    if (b < 0)
        return b;
    while (a.got < a.want && s.available())
        webBodyPush(&a, (char)s.read());
    return webBodyEnd(&a);
}

// ---------------------------------------------------------------- unit cases

static void test_begin_edges(void)
{
    const size_t cap = 8;
    char *buf = (char *)malloc(cap); // exactly cap bytes: ASan flags any write at or past cap
    WebBodyAcc a;
    const long nolen[] = {-5, -1, 0, LONG_MIN};
    for (long v : nolen)
        TEST_ASSERT_EQUAL_INT(WB_NOLEN, webBodyBegin(&a, buf, cap, v));
    TEST_ASSERT_EQUAL_INT(0, webBodyBegin(&a, buf, cap, 1));
    TEST_ASSERT_EQUAL_INT(1, a.want);
    TEST_ASSERT_EQUAL_INT(0, webBodyBegin(&a, buf, cap, (long)cap - 1));
    TEST_ASSERT_EQUAL_INT(7, a.want);
    const long big[] = {(long)cap, (long)cap + 1, 65535, 65536, 70000, LONG_MAX};
    for (long v : big)
        TEST_ASSERT_EQUAL_INT(WB_SIZE, webBodyBegin(&a, buf, cap, v));
    if (sizeof(long) > 4)
    {
        TEST_ASSERT_EQUAL_INT(WB_SIZE, webBodyBegin(&a, buf, cap, (long)INT32_MAX + 1));
        TEST_ASSERT_EQUAL_INT(WB_SIZE, webBodyBegin(&a, buf, cap, (long)4294967296LL + 3)); // would truncate to 3
    }
    TEST_ASSERT_EQUAL_INT(WB_NOLEN, webBodyBegin(&a, buf, cap, 0));
    TEST_ASSERT_EQUAL_CHAR('\0', buf[0]);
    free(buf);
}

static void test_cap_zero_and_huge_cap(void)
{
    WebBodyAcc a;
    char c = 'x';
    TEST_ASSERT_EQUAL_INT(WB_SIZE, webBodyBegin(&a, &c, 0, 1));
    TEST_ASSERT_EQUAL_CHAR('x', c); // untouched
    TEST_ASSERT_FALSE(webBodyPush(&a, 'a'));
    char *buf = (char *)malloc(70000);
    TEST_ASSERT_EQUAL_INT(0, webBodyBegin(&a, buf, 70000, 100));
    TEST_ASSERT_EQUAL_UINT16(65535, a.cap);
    TEST_ASSERT_EQUAL_INT(WB_SIZE, webBodyBegin(&a, buf, 70000, 65535)); // want >= clamped cap
    free(buf);
}

static void test_push_bounds(void)
{
    const size_t cap = 4;
    char *buf = (char *)malloc(cap);
    WebBodyAcc a;
    TEST_ASSERT_EQUAL_INT(0, webBodyBegin(&a, buf, cap, 3));
    TEST_ASSERT_TRUE(webBodyPush(&a, 'a'));
    TEST_ASSERT_TRUE(webBodyPush(&a, 'b'));
    TEST_ASSERT_TRUE(webBodyPush(&a, 'c'));
    TEST_ASSERT_FALSE(webBodyPush(&a, 'd')); // beyond want
    TEST_ASSERT_FALSE(webBodyPush(&a, 'e'));
    TEST_ASSERT_EQUAL_UINT16(3, a.got);
    TEST_ASSERT_EQUAL_INT(0, webBodyEnd(&a));
    TEST_ASSERT_EQUAL_STRING("abc", buf); // NUL landed at buf[3] == cap-1, inside the buffer
    free(buf);
}

static void test_push_without_begin_ok(void)
{
    char buf[4];
    WebBodyAcc a;
    TEST_ASSERT_EQUAL_INT(WB_SIZE, webBodyBegin(&a, buf, sizeof(buf), 4));
    TEST_ASSERT_FALSE(webBodyPush(&a, 'a')); // failed Begin: nothing accepted
    TEST_ASSERT_EQUAL_UINT16(0, a.got);
}

static void test_nul_bytes(void)
{
    char *buf = (char *)malloc(8);
    WebBodyAcc a;
    TEST_ASSERT_EQUAL_INT(0, webBodyBegin(&a, buf, 8, 5));
    const char in[5] = {'a', '\0', 'b', '\0', 'c'};
    for (char c : in)
        TEST_ASSERT_TRUE(webBodyPush(&a, c));
    TEST_ASSERT_EQUAL_INT(0, webBodyEnd(&a));
    TEST_ASSERT_EQUAL_UINT16(5, a.got);
    TEST_ASSERT_EQUAL_MEMORY(in, buf, 5);
    TEST_ASSERT_EQUAL_CHAR('\0', buf[5]);
    free(buf);
}

static void test_short_end(void)
{
    char *buf = (char *)malloc(8);
    WebBodyAcc a;
    memset(buf, 'Z', 8);
    TEST_ASSERT_EQUAL_INT(0, webBodyBegin(&a, buf, 8, 6));
    webBodyPush(&a, 'x');
    webBodyPush(&a, 'y');
    TEST_ASSERT_EQUAL_INT(WB_SHORT, webBodyEnd(&a));
    TEST_ASSERT_EQUAL_STRING("xy", buf);
    free(buf);
}

static void test_exact_cap_minus_one(void)
{
    const size_t cap = 16;
    char *buf = (char *)malloc(cap);
    WebBodyAcc a;
    TEST_ASSERT_EQUAL_INT(0, webBodyBegin(&a, buf, cap, (long)cap - 1));
    for (size_t i = 0; i < cap + 4; i++)
        webBodyPush(&a, 'k');
    TEST_ASSERT_EQUAL_INT(0, webBodyEnd(&a));
    TEST_ASSERT_EQUAL_UINT16(cap - 1, a.got);
    TEST_ASSERT_EQUAL_CHAR('\0', buf[cap - 1]);
    free(buf);
}

// ---------------------------------------------------------------- reader table

struct Row { size_t cap; long cl; size_t delivered; int result; unsigned got; };

static const Row ROWS[] = {
    {8, -1, 4, WB_NOLEN, 0},
    {8, 0, 4, WB_NOLEN, 0},
    {8, 1, 0, WB_SHORT, 0},
    {8, 6, 6, 0, 6},
    {8, 7, 7, 0, 7},       // cap - 1: the longest body that fits
    {8, 7, 6, WB_SHORT, 6},
    {8, 7, 9, 0, 7},       // surplus bytes stay in the source
    {8, 8, 8, WB_SIZE, 0}, // cap
    {8, 9, 9, WB_SIZE, 0}, // cap + 1
    {261, 260, 260, 0, 260},
    {261, 260, 259, WB_SHORT, 259},
    {261, 261, 261, WB_SIZE, 0},
    {261, 262, 262, WB_SIZE, 0},
    {6145, 6144, 6144, 0, 6144},
    {6145, 6144, 6143, WB_SHORT, 6143},
    {6145, 6145, 6145, WB_SIZE, 0},
};

static void test_reader_table(void)
{
    for (const Row &r : ROWS)
    {
        char msg[64];
        snprintf(msg, sizeof(msg), "cap %u cl %ld delivered %u", (unsigned)r.cap, r.cl, (unsigned)r.delivered);
        Src s;
        for (size_t i = 0; i < r.delivered; i++)
            s.bytes.push_back(i == 3 ? '\0' : (char)('A' + i % 26)); // includes a NUL byte
        char *buf = (char *)malloc(r.cap); // exactly cap bytes: ASan flags any write at or past cap
        memset(buf, 0x55, r.cap);
        WebBodyAcc a;
        const int8_t n = drive(a, buf, r.cap, r.cl, s);
        TEST_ASSERT_EQUAL_INT_MESSAGE(r.result, n, msg);
        TEST_ASSERT_EQUAL_UINT_MESSAGE(r.got, a.got, msg);
        TEST_ASSERT_EQUAL_UINT_MESSAGE(r.got, s.pos, msg);
        if (r.got)
            TEST_ASSERT_EQUAL_MEMORY_MESSAGE(s.bytes.data(), buf, r.got, msg);
        TEST_ASSERT_EQUAL_CHAR_MESSAGE('\0', buf[r.got], msg);
        free(buf);
    }
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_begin_edges);
    RUN_TEST(test_cap_zero_and_huge_cap);
    RUN_TEST(test_push_bounds);
    RUN_TEST(test_push_without_begin_ok);
    RUN_TEST(test_nul_bytes);
    RUN_TEST(test_short_end);
    RUN_TEST(test_exact_cap_minus_one);
    RUN_TEST(test_reader_table);
    return UNITY_END();
}
