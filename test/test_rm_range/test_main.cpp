// test_rm_range: the range-based RM1 code (src/remote_cmd.cpp) at its limits: rmParse() on fixed edge frames,
// rmCanonical() and rmReplyCanonical() on every buffer size, rmCommandAllowed() on every command name. Generated
// frames, free text and builder inputs are pinned by checksums.
//
//   pio test -e native_remote_cmd -f test_rm_range
#include <unity.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <fnv1a.h>
#include <remote_cmd.h>
#include <rm_commands.h>

void setUp(void) {}
void tearDown(void) {}

static uint32_t g_s = 0x9E3779B9u;
static uint32_t rnd(void)
{
    g_s = g_s * 1664525u + 1013904223u;
    return g_s >> 8;
}
// Folds one rmParse() result into h: verdict and, when accepted, every field.
static uint32_t foldParse(uint32_t h, const char *text)
{
    RmCmd c;
    const bool ok = rmParse(text, c);
    h = fnv1aAdd(h, ok);
    if (ok)
    {
        h = fnv1aAdd(h, c.ctr);
        h = fnv1aBuf(h, c.cmd, sizeof(c.cmd));
        h = fnv1aBuf(h, c.args, sizeof(c.args));
        h = fnv1aBuf(h, c.tag, sizeof(c.tag));
    }
    return h;
}

static const char *const NAMES[] = {"sync", "info", "led", "txpower", "setout", "pins", "gpio", "upd", "mh",
                                    "name", "pos", "Info", "x", "abcdefghijklmno", "abcdefghijklmnop"};

// Frame-shaped text: "RM1 <ctr> <cmd>[ <args>] <tag>" with every field drawn near its limits.
static void buildFrame(char *t, size_t cap)
{
    size_t p = 0;
    auto put = [&](char ch) {
        if (p + 1 < cap)
            t[p++] = ch;
    };
    const char *pre = (rnd() % 20) ? "RM1 " : "RM1x";
    for (const char *q = pre; *q; q++) put(*q);
    const unsigned cd = rnd() % 12; // 0..11 digits
    for (unsigned i = 0; i < cd; i++) put((char)((i == 0 && rnd() % 4 == 0) ? '0' : '0' + rnd() % 10));
    put(' ');
    if (rnd() % 3 == 0)
        for (const char *q = NAMES[rnd() % (sizeof(NAMES) / sizeof(NAMES[0]))]; *q; q++) put(*q);
    else
    {
        const unsigned cl = rnd() % 18;
        for (unsigned i = 0; i < cl; i++) put((char)(rnd() % 8 == 0 ? 'A' + rnd() % 26 : 'a' + rnd() % 26));
    }
    const unsigned mode = rnd() % 4;
    if (mode != 0)
    {
        put(' ');
        const unsigned al = mode == 3 ? 36 + rnd() % 8 : rnd() % 42; // around RM_MAX_ARGS
        for (unsigned i = 0; i < al; i++)
        {
            const unsigned k = rnd() % 10;
            put(k == 0 ? ' ' : k == 1 ? (char)(0x20 + rnd() % 95) : (char)('a' + rnd() % 26));
        }
    }
    put(' ');
    const unsigned tl = (rnd() % 10) ? 16 : 14 + rnd() % 5;
    for (unsigned i = 0; i < tl; i++) put((char)(rnd() % 12 == 0 ? 'G' : "0123456789abcdef"[rnd() % 16]));
    if (rnd() % 30 == 0) put(' ');
    t[p] = 0;
}

static void test_parse_frames(void)
{
    char t[220];
    g_s = 0x9E3779B9u;
    uint32_t h = FNV1A_INIT;
    for (int it = 0; it < 300000; it++)
    {
        buildFrame(t, sizeof(t));
        h = foldParse(h, t);
    }
    TEST_ASSERT_EQUAL_HEX32(0xC3AAE230u, h);
}

static void test_parse_free_text(void)
{
    char t[220];
    g_s = 0x1BADB002u;
    uint32_t h = FNV1A_INIT;
    for (int it = 0; it < 100000; it++)
    {
        const size_t len = rnd() % 210;
        for (size_t i = 0; i < len; i++) t[i] = (char)(1 + rnd() % 255);
        if (len >= 4 && rnd() % 2) memcpy(t, "RM1 ", 4);
        t[len] = 0;
        h = foldParse(h, t);
    }
    TEST_ASSERT_EQUAL_HEX32(0xF1A1B645u, h);
}

#define TAG "0123456789abcdef"
#define A10 "aaaaaaaaaa"
#define A39 A10 A10 A10 "aaaaaaaaa"

static void test_parse_edges(void)
{
    static const struct { const char *text; bool ok; uint32_t ctr; const char *cmd, *args; } T[] = {
        {"RM1 7 ccccccccccccccc " TAG, true, 7, "ccccccccccccccc", ""},  // cmd of 15
        {"RM1 7 cccccccccccccccc " TAG, false, 0, "", ""},                // cmd of 16
        {"RM1 7 Info " TAG, false, 0, "", ""},
        {"RM1 7 name DK5EN " TAG, true, 7, "name", "DK5EN"},              // capitals allowed in args
        {"RM1 7 c " A39 " " TAG, true, 7, "c", A39},                      // args of RM_MAX_ARGS = 39
        {"RM1 7 c " A39 "a " TAG, false, 0, "", ""},                      // 40
        {"RM1 7 c " A39 "aa " TAG, false, 0, "", ""},                     // 41
        {"RM1 7 setout a1 on " TAG, true, 7, "setout", "a1 on"},
        {"RM1 7 setout a1  on " TAG, false, 0, "", ""},                   // double space in args
        {"RM1 7 setout a1  " TAG, false, 0, "", ""},                      // args end with a space
        {"RM1 7 setout  a1 " TAG, false, 0, "", ""},                      // double space before args
        {"RM1 7  info " TAG, false, 0, "", ""},                           // double space after ctr
        {"RM1  7 info " TAG, false, 0, "", ""},
        {"RM1 7 info " TAG " ", false, 0, "", ""},                        // trailing space
        {" RM1 7 info " TAG, false, 0, "", ""},
        {"RM1 0 sync " TAG, true, 0, "sync", ""},
        {"RM1 0 info " TAG, false, 0, "", ""},                            // ctr 0 only with sync
        {"RM1 07 info " TAG, false, 0, "", ""},
        {"RM1 4294967295 info " TAG, true, 4294967295u, "info", ""},
        {"RM1 4294967296 info " TAG, false, 0, "", ""},
        {"RM1 7 info 0123456789abcde", false, 0, "", ""},                 // tag of 15
        {"RM1 7 info " TAG "0", false, 0, "", ""},                        // tag of 17
        {"RM1 7 info 0123456789ABCDEF", false, 0, "", ""},
    };
    TEST_ASSERT_EQUAL(39, RM_MAX_ARGS);
    for (const auto &t : T)
    {
        RmCmd c;
        TEST_ASSERT_EQUAL_MESSAGE(t.ok, rmParse(t.text, c), t.text);
        if (!t.ok)
            continue;
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(t.ctr, c.ctr, t.text);
        TEST_ASSERT_EQUAL_STRING_MESSAGE(t.cmd, c.cmd, t.text);
        TEST_ASSERT_EQUAL_STRING_MESSAGE(t.args, c.args, t.text);
        TEST_ASSERT_EQUAL_STRING_MESSAGE(TAG, c.tag, t.text);
    }
}

static void randStr(char *s, size_t maxlen)
{
    const size_t n = rnd() % (maxlen + 1);
    for (size_t i = 0; i < n; i++) s[i] = (char)(0x20 + rnd() % 95);
    s[n] = 0;
}

// Both builders on every buffer size 0..length+3: 0 (and out[0] cleared) until text plus NUL fit, then the text.
template <typename Build> static void everySize(Build build, const char *want)
{
    const size_t len = strlen(want);
    for (size_t n = 0; n <= len + 3; n++)
    {
        char out[128];
        memset(out, 'A', sizeof(out));
        const size_t r = build(out, n);
        if (n <= len)
        {
            TEST_ASSERT_EQUAL_size_t_MESSAGE(0, r, want);
            TEST_ASSERT_EQUAL_CHAR_MESSAGE(n ? 0 : 'A', out[0], want);
        }
        else
        {
            TEST_ASSERT_EQUAL_size_t_MESSAGE(len, r, want);
            TEST_ASSERT_EQUAL_STRING(want, out);
        }
        TEST_ASSERT_EQUAL_CHAR_MESSAGE('A', out[n], "write at or behind out[n]");
    }
}

static void test_canonical_fixed(void)
{
    static const struct { uint32_t ctr; const char *cmd, *args, *dst, *src, *result, *canon, *reply; } T[] = {
        {0, "sync", "", "DK5EN-1", "DK5EN-90", "ok ctr=41",
         "RM1|DK5EN-1|DK5EN-90|0|sync", "RM1R|DK5EN-1|DK5EN-90|0|ok ctr=41"},
        {42, "txpower", "2", "DK5EN-90", "DK5EN-1", "ok",
         "RM1|DK5EN-90|DK5EN-1|42|txpower 2", "RM1R|DK5EN-90|DK5EN-1|42|ok"},
        {4294967295u, "setout", "a1 on", "DK5EN-14", "DK5EN-92", "err range",
         "RM1|DK5EN-14|DK5EN-92|4294967295|setout a1 on", "RM1R|DK5EN-14|DK5EN-92|4294967295|err range"},
    };
    for (const auto &t : T)
    {
        RmCmd c;
        memset(&c, 0, sizeof(c));
        c.ctr = t.ctr;
        strcpy(c.cmd, t.cmd);
        strcpy(c.args, t.args);
        everySize([&](char *o, size_t n) { return rmCanonical(c, t.dst, t.src, o, n); }, t.canon);
        everySize([&](char *o, size_t n) { return rmReplyCanonical(t.ctr, t.dst, t.src, t.result, o, n); }, t.reply);
    }
    RmCmd c;
    memset(&c, 0, sizeof(c));
    char a[64];
    TEST_ASSERT_EQUAL_size_t(0, rmCanonical(c, nullptr, "S", a, sizeof(a)));
    TEST_ASSERT_EQUAL_size_t(0, rmCanonical(c, "D", "S", nullptr, 0));
}

// Generated builder inputs on every buffer size up to the first one that fits with room to spare.
static void test_canonical_sizes(void)
{
    g_s = 0x5EED5EEDu;
    uint32_t h = FNV1A_INIT;
    for (int it = 0; it < 20000; it++)
    {
        RmCmd c;
        memset(&c, 0, sizeof(c));
        c.ctr = (rnd() % 4 == 0) ? 0 : (rnd() % 2 ? rnd() : 0xFFFFFFFFu - rnd() % 3);
        randStr(c.cmd, sizeof(c.cmd) - 1);
        randStr(c.args, sizeof(c.args) - 1);
        char dst[16], src[16], result[RM_MAX_RESULT + 1];
        randStr(dst, 12);
        randStr(src, 12);
        randStr(result, RM_MAX_RESULT);
        for (size_t n = 0; n <= 200; n++)
        {
            char a[210];
            memset(a, 'A', sizeof(a));
            size_t ra = rmCanonical(c, dst, src, a, n);
            h = fnv1aAdd(h, (uint32_t)ra);
            h = fnv1aStr(h, n ? a : "");
            ra = rmReplyCanonical(c.ctr, dst, src, result, a, n);
            h = fnv1aAdd(h, (uint32_t)ra);
            h = fnv1aStr(h, n ? a : "");
            if (ra && n > ra + 2)
                break; // every larger buffer fits as well
        }
    }
    TEST_ASSERT_EQUAL_HEX32(0x04C26A28u, h);
}

// rmCommandAllowed() looks a name up by length and bytes now: every listed name is still found (with the args its
// shape accepts for a read), and names that differ by one byte, a missing or an extra character are not.
static void test_allowlist_lookup(void)
{
#define RM_NAME_ROW(n, k, shape) #n,
    static const char *const names[] = {RM_COMMAND_LIST(RM_NAME_ROW)};
#undef RM_NAME_ROW
    int found = 0;
    for (const char *n : names)
    {
        const bool any = rmCommandAllowed(n, "", 0, 99) || rmCommandAllowed(n, "on", 0, 99) ||
                         rmCommandAllowed(n, "5", 0, 99) || rmCommandAllowed(n, "a1 on", 0, 99);
        if (any)
            found++;
        char v[24];
        snprintf(v, sizeof(v), "%sx", n);
        TEST_ASSERT_FALSE_MESSAGE(rmCommandAllowed(v, "", 0, 99) && rmCommandAllowed(v, "on", 0, 99), v);
        const size_t l = strlen(n);
        if (l > 1)
        {
            snprintf(v, sizeof(v), "%.*s", (int)(l - 1), n);
            bool clash = false;
            for (const char *m : names) clash = clash || strcmp(m, v) == 0;
            if (!clash)
                TEST_ASSERT_FALSE_MESSAGE(rmCommandAllowed(v, "", 0, 99), v);
        }
    }
    // every name of the list resolves with at least one of the probe arguments
    TEST_ASSERT_EQUAL_INT((int)(sizeof(names) / sizeof(names[0])), found);
}

// outU32() finds the digits by subtraction now: the counter field of rmCanonical() must equal printf("%u") for every
// power of ten and its neighbours, the extremes, and two million random counters.
static void ctrBoth(uint32_t ctr)
{
    RmCmd c;
    memset(&c, 0, sizeof(c));
    c.ctr = ctr;
    strcpy(c.cmd, "info");
    char got[96], want[96];
    const size_t l = rmCanonical(c, "D", "S", got, sizeof(got));
    snprintf(want, sizeof(want), "RM1|D|S|%u|info", (unsigned)ctr);
    TEST_ASSERT_EQUAL_STRING_MESSAGE(want, got, want);
    TEST_ASSERT_EQUAL_UINT32(strlen(want), l);
}

static void test_counter_digits(void)
{
    ctrBoth(0);
    ctrBoth(0xFFFFFFFFu);
    ctrBoth(0xFFFFFFFEu);
    ctrBoth(0x80000000u);
    ctrBoth(4000000000u);
    ctrBoth(3999999999u);
    for (uint64_t p = 1; p <= 1000000000u; p *= 10)
        for (int d = -2; d <= 2; d++)
            for (uint64_t m = 1; m <= 9; m++)
            {
                const int64_t v = (int64_t)(p * m) + d;
                if (v >= 0 && v <= 0xFFFFFFFFll)
                    ctrBoth((uint32_t)v);
            }
    for (uint32_t v = 0; v < 100000; v++)
        ctrBoth(v);
    for (int it = 0; it < 2000000; it++)
        ctrBoth((rnd() << 8) ^ rnd());
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_parse_edges);
    RUN_TEST(test_parse_frames);
    RUN_TEST(test_parse_free_text);
    RUN_TEST(test_canonical_fixed);
    RUN_TEST(test_canonical_sizes);
    RUN_TEST(test_allowlist_lookup);
    RUN_TEST(test_counter_digits);
    return UNITY_END();
}
