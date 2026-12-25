// FORMAL-02 wave 7a: src/num_parse.h (mcParseInt, mcParseDec3, mcTrimSpan, mcFormatDec3), and a table of what
// each web input field accepts (mcTrimSpan, then the helper with the range of the field).
#include <unity.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <msgstore_api.h> // MSGSTORE_SLOTS_MAX (50): --storeslots 1..50, mailbox slots 0..49; MSGSTORE_HOLD_MAX_H
#include <num_parse.h>

void setUp(void) {}
void tearDown(void) {}

static bool I(const char *s, int32_t lo, int32_t hi, int32_t *o) { return mcParseInt(s, strlen(s), lo, hi, o); }
static bool D(const char *s, int32_t lo, int32_t hi, int32_t *o) { return mcParseDec3(s, strlen(s), lo, hi, o); }

struct Case { const char *s; bool ok; int32_t v; };

static void test_int_table(void)
{
    static const Case t[] = {
        {"0", true, 0}, {"-0", true, 0}, {"5", true, 5}, {"-5", true, -5}, {"007", true, 7},
        {"49", true, 49}, {"50", true, 50}, {"51", false, 0}, {"-50", true, -50}, {"-51", false, 0},
        {"", false, 0}, {"-", false, 0}, {"+5", false, 0}, {" 5", false, 0}, {"5 ", false, 0},
        {"5x", false, 0}, {"x5", false, 0}, {"1.5", false, 0}, {"1,5", false, 0}, {"--5", false, 0},
        {"5-", false, 0}, {"abc", false, 0}, {"nan", false, 0}, {"0x10", false, 0},
    };
    for (const Case &c : t)
    {
        int32_t o = 12345;
        bool r = I(c.s, -50, 50, &o);
        TEST_ASSERT_EQUAL_MESSAGE(c.ok, r, c.s);
        TEST_ASSERT_EQUAL_INT32_MESSAGE(c.ok ? c.v : 12345, o, c.s); // untouched on refusal
    }
    int32_t o = 7;
    TEST_ASSERT_FALSE(mcParseInt(0, 0, 0, 9, &o));
    TEST_ASSERT_FALSE(mcParseInt("5", 0, 0, 9, &o)); // n == 0
    TEST_ASSERT_FALSE(mcParseInt("5", 1, 9, 0, &o)); // lo > hi
    TEST_ASSERT_TRUE(mcParseInt("12x", 2, 0, 99, &o)); // only n bytes count
    TEST_ASSERT_EQUAL_INT32(12, o);
    TEST_ASSERT_FALSE(mcParseInt("1\0" "2", 3, 0, 99, &o)); // embedded NUL
}

static void test_int_edges(void)
{
    int32_t o = 0;
    TEST_ASSERT_TRUE(I("1", 1, 168, &o) && o == 1);
    TEST_ASSERT_TRUE(I("168", 1, 168, &o) && o == 168);
    TEST_ASSERT_FALSE(I("0", 1, 168, &o));
    TEST_ASSERT_FALSE(I("169", 1, 168, &o));
    TEST_ASSERT_TRUE(I("2147483647", INT32_MIN, INT32_MAX, &o) && o == INT32_MAX);
    TEST_ASSERT_TRUE(I("-2147483648", INT32_MIN, INT32_MAX, &o) && o == INT32_MIN);
    TEST_ASSERT_FALSE(I("2147483648", INT32_MIN, INT32_MAX, &o));
    TEST_ASSERT_FALSE(I("-2147483649", INT32_MIN, INT32_MAX, &o));
    TEST_ASSERT_FALSE(I("4294967296", INT32_MIN, INT32_MAX, &o));
    TEST_ASSERT_FALSE(I("99999999999999999999999999999999", INT32_MIN, INT32_MAX, &o));
    TEST_ASSERT_TRUE(I("00000000000000000000000000000000000000042", 0, 100, &o) && o == 42);
    TEST_ASSERT_TRUE(I("-00000000000000000000000000000000000000000", INT32_MIN, 0, &o) && o == 0);
    TEST_ASSERT_FALSE(I("-2147483648", -2147483647, 0, &o)); // lo edge: INT32_MIN below lo
    TEST_ASSERT_TRUE(I("2147483647", INT32_MAX, INT32_MAX, &o) && o == INT32_MAX);
    std::string longs(100000, '9'); // 100k digits: no UB, refused
    TEST_ASSERT_FALSE(mcParseInt(longs.c_str(), longs.size(), INT32_MIN, INT32_MAX, &o));
    std::string zeros(100000, '0');
    TEST_ASSERT_TRUE(mcParseInt(zeros.c_str(), zeros.size(), INT32_MIN, INT32_MAX, &o) && o == 0);
}

static void test_dec_table(void)
{
    static const Case t[] = {
        {"0", true, 0}, {"-0", true, 0}, {"-0,0", true, 0}, {"-0.000", true, 0}, {"5", true, 5000},
        {"1.25", true, 1250}, {"1,25", true, 1250}, {"-0,5", true, -500}, {"-0.5", true, -500},
        {"0.001", true, 1}, {"-0.001", true, -1}, {"1.50", true, 1500}, {"1.5", true, 1500},
        {"49.999", true, 49999}, {"50", true, 50000}, {"50.000", true, 50000}, {"50.001", false, 0},
        {"-50", true, -50000}, {"-50,000", true, -50000}, {"-50.001", false, 0},
        {"0.0004", false, 0}, {"1.2345", false, 0}, {"1.5abc", false, 0}, {"5x", false, 0},
        {"", false, 0}, {"-", false, 0}, {".", false, 0}, {",", false, 0}, {"5.", false, 0},
        {".5", false, 0}, {"-.5", false, 0}, {"1.2.3", false, 0}, {"1,2,3", false, 0},
        {"1.2,3", false, 0}, {"+1.5", false, 0}, {" 1.5", false, 0}, {"1.5 ", false, 0},
        {"nan", false, 0}, {"inf", false, 0}, {"1e3", false, 0}, {"1.5-", false, 0},
    };
    for (const Case &c : t)
    {
        int32_t o = 12345;
        bool r = D(c.s, -50000, 50000, &o);
        TEST_ASSERT_EQUAL_MESSAGE(c.ok, r, c.s);
        TEST_ASSERT_EQUAL_INT32_MESSAGE(c.ok ? c.v : 12345, o, c.s);
    }
}

static void test_dec_edges(void)
{
    int32_t o = 0;
    // windcal 0.1 .. 100
    TEST_ASSERT_TRUE(D("0.1", 100, 100000, &o) && o == 100);
    TEST_ASSERT_FALSE(D("0.099", 100, 100000, &o));
    TEST_ASSERT_TRUE(D("100", 100, 100000, &o) && o == 100000);
    TEST_ASSERT_FALSE(D("100.001", 100, 100000, &o));
    TEST_ASSERT_FALSE(D("0", 100, 100000, &o));
    TEST_ASSERT_TRUE(D("2147483.647", INT32_MIN, INT32_MAX, &o) && o == INT32_MAX);
    TEST_ASSERT_FALSE(D("2147483.648", INT32_MIN, INT32_MAX, &o));
    TEST_ASSERT_TRUE(D("-2147483.648", INT32_MIN, INT32_MAX, &o) && o == INT32_MIN);
    TEST_ASSERT_FALSE(D("-2147483.649", INT32_MIN, INT32_MAX, &o));
    TEST_ASSERT_FALSE(D("2147484", INT32_MIN, INT32_MAX, &o));
    TEST_ASSERT_FALSE(D("99999999999999999999999999999", INT32_MIN, INT32_MAX, &o));
    TEST_ASSERT_FALSE(D("0.5", 2, 1, &o)); // lo > hi
    TEST_ASSERT_TRUE(D("000000000000000000000000001,5", 0, 5000, &o) && o == 1500);
    std::string longs(100000, '9');
    TEST_ASSERT_FALSE(mcParseDec3(longs.c_str(), longs.size(), INT32_MIN, INT32_MAX, &o));
    std::string zeros(100000, '0');
    TEST_ASSERT_TRUE(mcParseDec3(zeros.c_str(), zeros.size(), INT32_MIN, INT32_MAX, &o) && o == 0);
    TEST_ASSERT_FALSE(mcParseDec3(0, 0, 0, 9, &o));
    TEST_ASSERT_FALSE(mcParseDec3("1.5", 0, 0, 9000, &o));
    TEST_ASSERT_TRUE(mcParseDec3("1.59", 3, 0, 9000, &o) && o == 1500); // n cuts the input
}

// ---- reference models, written differently (validate by shape, then strtoll on copies) ----
static bool allDigits(const std::string &p) { if (p.empty()) return false; for (char c : p) if (c < '0' || c > '9') return false; return true; }

static bool refInt(const std::string &s, int32_t lo, int32_t hi, int32_t *o)
{
    std::string b = s;
    if (!b.empty() && b[0] == '-') b = b.substr(1);
    if (!allDigits(b)) return false;
    errno = 0;
    long long v = strtoll(s.c_str(), 0, 10); // s is "-?digits" here
    if (errno) return false;
    if (v < lo || v > hi) return false;
    *o = (int32_t)v;
    return true;
}

static bool refDec(const std::string &s, int32_t lo, int32_t hi, int32_t *o)
{
    bool neg = !s.empty() && s[0] == '-';
    std::string b = neg ? s.substr(1) : s;
    size_t sep = b.find_first_of(",.");
    std::string ip = b.substr(0, sep), fp = sep == std::string::npos ? "" : b.substr(sep + 1);
    if (sep != std::string::npos && b.find_first_of(",.", sep + 1) != std::string::npos) return false;
    if (!allDigits(ip)) return false;
    if (sep != std::string::npos && (!allDigits(fp) || fp.size() > 3)) return false;
    while (fp.size() < 3) fp += '0';
    long long v = strtoll(ip.c_str(), 0, 10) * 1000 + strtoll(fp.c_str(), 0, 10);
    if (neg) v = -v;
    if (v < lo || v > hi) return false;
    *o = (int32_t)v;
    return true;
}

static void test_exhaustive(void)
{
    static const char alpha[] = {'0', '1', '5', '9', '-', '+', '.', ',', ' ', 'x'};
    // the brief's alphabet is 0-9; the digits 0,1,5,9 stand for the digit class (each digit weighs the same
    // in the grammar), plus '2' and '7' to reach non-trivial values: 12 symbols
    static const char alpha2[] = {'0', '1', '2', '5', '7', '9', '-', '+', '.', ',', ' ', 'x'};
    (void)alpha;
    const size_t A = sizeof(alpha2);
    struct R { int32_t lo, hi; };
    static const R ri[] = {{-50, 50}, {0, 9}, {INT32_MIN, INT32_MAX}, {10, 700}};
    static const R rd[] = {{-50000, 50000}, {100, 100000}, {INT32_MIN, INT32_MAX}, {-1500, 2250}};
    unsigned long cases = 0, accI = 0, accD = 0;
    for (size_t len = 0; len <= 4; len++)
    {
        size_t total = 1;
        for (size_t k = 0; k < len; k++) total *= A;
        for (size_t idx = 0; idx < total; idx++)
        {
            std::string s;
            size_t x = idx;
            for (size_t k = 0; k < len; k++) { s += alpha2[x % A]; x /= A; }
            for (const R &r : ri)
            {
                int32_t a = -777, b = -888;
                bool ra = mcParseInt(s.data(), s.size(), r.lo, r.hi, &a);
                bool rb = refInt(s, r.lo, r.hi, &b);
                if (ra != rb || (ra && a != b)) TEST_FAIL_MESSAGE(("int mismatch: '" + s + "'").c_str());
                if (!ra && a != -777) TEST_FAIL_MESSAGE("int wrote on refusal");
                accI += ra; cases++;
            }
            for (const R &r : rd)
            {
                int32_t a = -777, b = -888;
                bool ra = mcParseDec3(s.data(), s.size(), r.lo, r.hi, &a);
                bool rb = refDec(s, r.lo, r.hi, &b);
                if (ra != rb || (ra && a != b)) TEST_FAIL_MESSAGE(("dec mismatch: '" + s + "'").c_str());
                if (!ra && a != -777) TEST_FAIL_MESSAGE("dec wrote on refusal");
                accD += ra; cases++;
            }
        }
    }
    printf("exhaustive: %lu comparisons, %lu int accepts, %lu dec accepts\n", cases, accI, accD);
    TEST_ASSERT_TRUE(accI > 1000 && accD > 1000);
}

// ---- mcTrimSpan ----
static std::string trimmed(const std::string &in)
{
    const char *p = in.data();
    size_t n = in.size();
    mcTrimSpan(&p, &n);
    return std::string(p, n);
}

static void test_trim(void)
{
    TEST_ASSERT_EQUAL_STRING("1.5", trimmed(" 1.5").c_str());
    TEST_ASSERT_EQUAL_STRING("1.5", trimmed("1.5 ").c_str());
    TEST_ASSERT_EQUAL_STRING("-2,5", trimmed("\t-2,5\t").c_str());
    TEST_ASSERT_EQUAL_STRING("a b", trimmed("  \t a b \t  ").c_str());
    TEST_ASSERT_EQUAL_STRING("", trimmed("").c_str());
    TEST_ASSERT_EQUAL_STRING("", trimmed(" \t \t").c_str());
    TEST_ASSERT_EQUAL_STRING("\n5", trimmed(" \n5").c_str()); // only space and tab
    TEST_ASSERT_EQUAL_STRING("5\r", trimmed("5\r ").c_str());
    const char *p = 0; size_t n = 3;
    mcTrimSpan(&p, &n); // null span untouched, no crash
    TEST_ASSERT_EQUAL_UINT(3, n);
    mcTrimSpan(0, 0);
    // after the trim the strict helpers accept what the form sends
    int32_t o = 0;
    std::string a = trimmed(" 1.5"), b = trimmed("1.5 "), c = trimmed("\t-2,5\t"), d = trimmed(" 42 ");
    TEST_ASSERT_TRUE(mcParseDec3(a.data(), a.size(), -50000, 50000, &o) && o == 1500);
    TEST_ASSERT_TRUE(mcParseDec3(b.data(), b.size(), -50000, 50000, &o) && o == 1500);
    TEST_ASSERT_TRUE(mcParseDec3(c.data(), c.size(), -50000, 50000, &o) && o == -2500);
    TEST_ASSERT_TRUE(mcParseInt(d.data(), d.size(), 0, 100, &o) && o == 42);
    TEST_ASSERT_FALSE(D(" 1.5", -50000, 50000, &o)); // untrimmed stays strict
    // exhaustive: trimming never grows and strips exactly the leading/trailing space/tab run
    static const char al[] = {' ', '\t', 'a', '\n'};
    for (size_t len = 0; len <= 6; len++)
    {
        size_t total = 1;
        for (size_t k = 0; k < len; k++) total *= sizeof(al);
        for (size_t idx = 0; idx < total; idx++)
        {
            std::string s; size_t x = idx;
            for (size_t k = 0; k < len; k++) { s += al[x % sizeof(al)]; x /= sizeof(al); }
            size_t lo = 0, hi = s.size();
            while (lo < hi && (s[lo] == ' ' || s[lo] == '\t')) lo++;
            while (hi > lo && (s[hi - 1] == ' ' || s[hi - 1] == '\t')) hi--;
            TEST_ASSERT_EQUAL_STRING_MESSAGE(s.substr(lo, hi - lo).c_str(), trimmed(s).c_str(), s.c_str());
        }
    }
}

// ---- mcFormatDec3 ----
static void test_format(void)
{
    char b[32];
    TEST_ASSERT_EQUAL_UINT(6, mcFormatDec3(-500, b, sizeof(b)));
    TEST_ASSERT_EQUAL_STRING("-0.500", b); // the "%d.%03d" of (m/1000, m%1000) would give "0.500"
    TEST_ASSERT_EQUAL_UINT(5, mcFormatDec3(1250, b, sizeof(b)));
    TEST_ASSERT_EQUAL_STRING("1.250", b);
    TEST_ASSERT_EQUAL_UINT(5, mcFormatDec3(0, b, sizeof(b)));
    TEST_ASSERT_EQUAL_STRING("0.000", b);
    TEST_ASSERT_EQUAL_STRING("-0.001", (mcFormatDec3(-1, b, sizeof(b)), b));
    TEST_ASSERT_EQUAL_STRING("-50.000", (mcFormatDec3(-50000, b, sizeof(b)), b));
    TEST_ASSERT_EQUAL_STRING("100.000", (mcFormatDec3(100000, b, sizeof(b)), b));
    TEST_ASSERT_EQUAL_UINT(12, mcFormatDec3(INT32_MIN, b, sizeof(b)));
    TEST_ASSERT_EQUAL_STRING("-2147483.648", b);
    TEST_ASSERT_EQUAL_UINT(11, mcFormatDec3(INT32_MAX, b, sizeof(b)));
    TEST_ASSERT_EQUAL_STRING("2147483.647", b);
    // capacity: exactly len + 1 fits, one less does not (and the buffer holds an empty string)
    TEST_ASSERT_EQUAL_UINT(12, mcFormatDec3(INT32_MIN, b, 13));
    memset(b, 'x', sizeof(b));
    TEST_ASSERT_EQUAL_UINT(0, mcFormatDec3(INT32_MIN, b, 12));
    TEST_ASSERT_EQUAL_UINT8(0, (uint8_t)b[0]);
    memset(b, 'x', sizeof(b));
    TEST_ASSERT_EQUAL_UINT(0, mcFormatDec3(-500, b, 6));
    TEST_ASSERT_EQUAL_UINT8(0, (uint8_t)b[0]);
    TEST_ASSERT_EQUAL_UINT(6, mcFormatDec3(-500, b, 7));
    TEST_ASSERT_EQUAL_UINT(0, mcFormatDec3(5, b, 0));
    TEST_ASSERT_EQUAL_UINT(0, mcFormatDec3(5, 0, 10));
    // exhaustive -100000..100000 against snprintf of a double, and the round trip through mcParseDec3
    for (int32_t m = -100000; m <= 100000; m++)
    {
        char ref[32];
        snprintf(ref, sizeof(ref), "%.3f", (double)m / 1000.0);
        const size_t n = mcFormatDec3(m, b, sizeof(b));
        if (n != strlen(ref) || strcmp(b, ref) != 0) TEST_FAIL_MESSAGE(ref);
        int32_t back = 99;
        if (!mcParseDec3(b, n, INT32_MIN, INT32_MAX, &back) || back != m) TEST_FAIL_MESSAGE(ref);
    }
    // the extremes round trip too
    static const int32_t ex[] = {INT32_MIN, INT32_MIN + 1, INT32_MAX, INT32_MAX - 1, -999, 999, -1000, 1000};
    for (int32_t m : ex)
    {
        const size_t n = mcFormatDec3(m, b, sizeof(b));
        int32_t back = 99;
        TEST_ASSERT_TRUE(n > 0 && mcParseDec3(b, n, INT32_MIN, INT32_MAX, &back) && back == m);
    }
}

// ---- the web input fields: trim space and tab, then the helper with the range of the field ----
enum Field { F_WINDPIN, F_WINDCAL, F_STORETIME, F_STORESLOTS, F_TEMPOFF, F_MBOX, F_N };
static const char *const fieldName[F_N] = {"windpin", "windcal", "storetime", "storeslots", "tempoff", "mbox"};

static bool parseField(Field field, const std::string &raw, int32_t *o)
{
    const std::string t = trimmed(raw);
    switch (field)
    {
    case F_WINDPIN: return mcParseInt(t.data(), t.size(), 0, 48, o);
    case F_WINDCAL: return mcParseDec3(t.data(), t.size(), 100, 100000, o);
    case F_STORETIME: return mcParseInt(t.data(), t.size(), 1, MSGSTORE_HOLD_MAX_H, o);
    case F_STORESLOTS: return mcParseInt(t.data(), t.size(), 1, MSGSTORE_SLOTS_MAX, o);
    case F_TEMPOFF: return mcParseDec3(t.data(), t.size(), -50000, 50000, o);
    case F_MBOX: return mcParseInt(t.data(), t.size(), 0, MSGSTORE_SLOTS_MAX - 1, o);
    default: return false;
    }
}

#define NO INT32_MIN // refused

// One row per input, one column per field; decimal fields (windcal, tempoff) in thousandths.
static const struct { const char *in; int32_t want[F_N]; } FIELDS[] = {
    // windpin, windcal, storetime, storeslots, tempoff, mbox
    {"0", {0, NO, NO, NO, 0, 0}},
    {"-0", {0, NO, NO, NO, 0, 0}},
    {"1", {1, 1000, 1, 1, 1000, 1}},
    {"007", {7, 7000, 7, 7, 7000, 7}},
    {"5", {5, 5000, 5, 5, 5000, 5}},
    {" 5", {5, 5000, 5, 5, 5000, 5}},
    {"5 ", {5, 5000, 5, 5, 5000, 5}},
    {"\t5\t", {5, 5000, 5, 5, 5000, 5}},
    {"48", {48, 48000, 48, 48, 48000, 48}},
    {"49", {NO, 49000, 49, 49, 49000, 49}},
    {"50", {NO, 50000, 50, 50, 50000, NO}},
    {"51", {NO, 51000, 51, NO, NO, NO}},
    {"100", {NO, 100000, 100, NO, NO, NO}},
    {"168", {NO, NO, 168, NO, NO, NO}},
    {"169", {NO, NO, NO, NO, NO, NO}},
    {"100.001", {NO, NO, NO, NO, NO, NO}},
    {"-1", {NO, NO, NO, NO, -1000, NO}},
    {"-50", {NO, NO, NO, NO, -50000, NO}},
    {"-51", {NO, NO, NO, NO, NO, NO}},
    {"0.1", {NO, 100, NO, NO, 100, NO}},
    {"0.099", {NO, NO, NO, NO, 99, NO}},
    {"50.001", {NO, 50001, NO, NO, NO, NO}},
    {"-50.001", {NO, NO, NO, NO, NO, NO}},
    {"1.5", {NO, 1500, NO, NO, 1500, NO}},
    {"1,5", {NO, 1500, NO, NO, 1500, NO}},
    {"-0,5", {NO, NO, NO, NO, -500, NO}},
    {"", {NO, NO, NO, NO, NO, NO}},
    {"  ", {NO, NO, NO, NO, NO, NO}},
    {"-", {NO, NO, NO, NO, NO, NO}},
    {"+5", {NO, NO, NO, NO, NO, NO}},
    {"+1.5", {NO, NO, NO, NO, NO, NO}},
    {".5", {NO, NO, NO, NO, NO, NO}},
    {"-.5", {NO, NO, NO, NO, NO, NO}},
    {"5.", {NO, NO, NO, NO, NO, NO}},
    {"5,", {NO, NO, NO, NO, NO, NO}},
    {"1 5", {NO, NO, NO, NO, NO, NO}},
    {"1.2345", {NO, NO, NO, NO, NO, NO}},
    {"1.2.3", {NO, NO, NO, NO, NO, NO}},
    {"1,2,3", {NO, NO, NO, NO, NO, NO}},
    {"5x", {NO, NO, NO, NO, NO, NO}},
    {"a", {NO, NO, NO, NO, NO, NO}},
    {"--5", {NO, NO, NO, NO, NO, NO}},
    {"1e1", {NO, NO, NO, NO, NO, NO}},
    {"nan", {NO, NO, NO, NO, NO, NO}},
    {"inf", {NO, NO, NO, NO, NO, NO}},
    {"\n5", {NO, NO, NO, NO, NO, NO}},
    {"5\n", {NO, NO, NO, NO, NO, NO}},
    {"5\r", {NO, NO, NO, NO, NO, NO}},
    {"\r\n5", {NO, NO, NO, NO, NO, NO}},
    {"99999999999", {NO, NO, NO, NO, NO, NO}},
    {"-99999999999", {NO, NO, NO, NO, NO, NO}},
};

static void test_field_table(void)
{
    for (const auto &row : FIELDS)
        for (int f = 0; f < F_N; f++)
        {
            const std::string msg = std::string(fieldName[f]) + " |" + row.in + "|";
            int32_t o = 12345;
            const bool ok = parseField((Field)f, row.in, &o);
            TEST_ASSERT_EQUAL_MESSAGE(row.want[f] != NO, ok, msg.c_str());
            TEST_ASSERT_EQUAL_INT32_MESSAGE(row.want[f] != NO ? row.want[f] : 12345, o, msg.c_str());
        }
}

// gpio<N>: webGuardIsGpioParam admits only 1+ digits and num.length() <= 3, so the site only ever sees 1..3 digit
// strings: every one of them parses to its value.
static void test_gpio_all_digit_strings(void)
{
    unsigned n = 0;
    for (size_t len = 1; len <= 3; len++)
    {
        size_t total = 1;
        for (size_t k = 0; k < len; k++) total *= 10;
        for (size_t idx = 0; idx < total; idx++)
        {
            std::string s(len, '0'); size_t x = idx;
            for (size_t k = len; k > 0; k--) { s[k - 1] = (char)('0' + x % 10); x /= 10; }
            int32_t o = -1;
            TEST_ASSERT_TRUE_MESSAGE(mcParseInt(s.data(), s.size(), 0, 999, &o), s.c_str());
            TEST_ASSERT_EQUAL_INT_MESSAGE((int)idx, o, s.c_str());
            n++;
        }
    }
    TEST_ASSERT_EQUAL_UINT(1110, n);
}

// LIVE-HAZ-01 W1 (LIVE-01/-02): calendar-checked date/time parsers.
static void dtCheck(bool ok, const McDateTime &o, int y, int mo, int d, int h, int mi, int s)
{
    TEST_ASSERT_TRUE(ok);
    TEST_ASSERT_EQUAL_INT(y, o.y);
    TEST_ASSERT_EQUAL_INT(mo, o.mo);
    TEST_ASSERT_EQUAL_INT(d, o.d);
    TEST_ASSERT_EQUAL_INT(h, o.h);
    TEST_ASSERT_EQUAL_INT(mi, o.mi);
    TEST_ASSERT_EQUAL_INT(s, o.s);
}

static bool dtC(const char *s, McDateTime *o) { return mcParseCompactDateTime(s, s ? strlen(s) : 0, o); }
static bool dtD(const char *s, McDateTime *o) { return mcParseDotDateTime(s, s ? strlen(s) : 0, o); }

static void test_datetime_compact(void)
{
    McDateTime o;
    memset(&o, 0, sizeof o);
    dtCheck(dtC("20261205134502", &o), o, 2026, 12, 5, 13, 45, 2);
    dtCheck(dtC("19700101000000", &o), o, 1970, 1, 1, 0, 0, 0);
    dtCheck(dtC("20991231235959", &o), o, 2099, 12, 31, 23, 59, 59);
    dtCheck(dtC("20240229120000", &o), o, 2024, 2, 29, 12, 0, 0);
    dtCheck(dtC("20000229120000", &o), o, 2000, 2, 29, 12, 0, 0);

    const char *bad[] = {"", "2026120513450", "202612051345022", "2026120513450x", "2026-205134502",
                         "20261305134502", "20260005134502", "20260230134502", "20250229134502",
                         "21000229134502", "20260431134502", "20261205240000", "20261205136002",
                         "20261205134560", "20261205134502 ", " 20261205134502", "19691231235959",
                         "21000101000000", "20260100134502", "20260132134502"};
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++)
    {
        McDateTime k;
        memset(&k, 0x5a, sizeof k);
        McDateTime ref = k;
        TEST_ASSERT_FALSE_MESSAGE(dtC(bad[i], &k), bad[i]);
        TEST_ASSERT_EQUAL_MEMORY(&ref, &k, sizeof k);
    }
    McDateTime k;
    memset(&k, 0x5a, sizeof k);
    McDateTime ref = k;
    TEST_ASSERT_FALSE(mcParseCompactDateTime(NULL, 14, &k));
    TEST_ASSERT_FALSE(mcParseCompactDateTime("20261205134502", 14, NULL));
    TEST_ASSERT_FALSE(mcParseCompactDateTime("20261205134502", 13, &k)); // length is n, not NUL
    TEST_ASSERT_FALSE(mcParseCompactDateTime("20261205134502x", 15, &k));
    TEST_ASSERT_EQUAL_MEMORY(&ref, &k, sizeof k);
    // n limits the span: trailing bytes after n are ignored
    TEST_ASSERT_TRUE(mcParseCompactDateTime("20261205134502xyz", 14, &k));
}

static void test_datetime_dot(void)
{
    McDateTime o;
    memset(&o, 0, sizeof o);
    dtCheck(dtD("5.12.2026 13:45:2", &o), o, 2026, 12, 5, 13, 45, 2);
    dtCheck(dtD("05.12.2026 13:45:02", &o), o, 2026, 12, 5, 13, 45, 2);
    dtCheck(dtD("1.1.1970 0:0:0", &o), o, 1970, 1, 1, 0, 0, 0);
    dtCheck(dtD("31.12.2099 23:59:59", &o), o, 2099, 12, 31, 23, 59, 59);
    dtCheck(dtD("29.2.2024 1:2:3", &o), o, 2024, 2, 29, 1, 2, 3);

    const char *bad[] = {"", "5.12.2026", "5.12.2026 13:45", "5.12.2026 13:45:", "5.12.26 13:45:02",
                         "5.12.20261 13:45:02", "5.12.2026 13:45:02 ", " 5.12.2026 13:45:02",
                         "5.12.2026 13:45:02x", "a.12.2026 13:45:02", "5.13.2026 13:45:02",
                         "5.0.2026 13:45:02", "0.12.2026 13:45:02", "32.1.2026 0:0:0", "30.2.2026 1:1:1",
                         "29.2.2025 1:1:1", "29.2.2100 1:1:1", "31.4.2026 1:1:1", "5.12.2026 24:0:0",
                         "5.12.2026 1:60:0", "5.12.2026 1:1:60", "5.12.2026 123:1:1", "5.12.1969 1:1:1",
                         "5.12.2100 1:1:1", "5-12-2026 13:45:02", "5.12.2026  13:45:02", "5.12.2026 -1:0:0"};
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++)
    {
        McDateTime k;
        memset(&k, 0x5a, sizeof k);
        McDateTime ref = k;
        TEST_ASSERT_FALSE_MESSAGE(dtD(bad[i], &k), bad[i]);
        TEST_ASSERT_EQUAL_MEMORY(&ref, &k, sizeof k);
    }
    McDateTime k;
    TEST_ASSERT_FALSE(mcParseDotDateTime(NULL, 5, &k));
    TEST_ASSERT_FALSE(mcParseDotDateTime("5.12.2026 13:45:02", 18, NULL));
    TEST_ASSERT_TRUE(mcParseDotDateTime("5.12.2026 13:45:02xyz", 18, &k));
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_int_table);
    RUN_TEST(test_int_edges);
    RUN_TEST(test_dec_table);
    RUN_TEST(test_dec_edges);
    RUN_TEST(test_exhaustive);
    RUN_TEST(test_trim);
    RUN_TEST(test_format);
    RUN_TEST(test_field_table);
    RUN_TEST(test_gpio_all_digit_strings);
    RUN_TEST(test_datetime_compact);
    RUN_TEST(test_datetime_dot);
    return UNITY_END();
}
