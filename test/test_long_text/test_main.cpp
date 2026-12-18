// Host test for src/long_text.h (MC5-FORMAT-01): cut a long text into numbered parts, read the prefix back.
//
//   pio test -e native_long_text

#include <unity.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <string>
#include <vector>

#include <long_text.h>

void setUp(void) {}
void tearDown(void) {}

static bool validUtf8(const std::string &s)
{
    size_t i = 0;
    while(i < s.size())
    {
        unsigned char c = (unsigned char)s[i];
        size_t n = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 0;
        if(n == 0 || i + n > s.size())
            return false;
        for(size_t k = 1; k < n; k++)
            if(((unsigned char)s[i + k] & 0xC0) != 0x80)
                return false;
        i += n;
    }
    return true;
}

// Plan, build every part, check every rule, return the parts and the joined text.
struct Result
{
    unsigned parts;
    std::string joined;
    std::vector<std::string> texts;
};

static Result run(const std::string &text, size_t budget, unsigned maxParts = 16)
{
    Result r;
    LongTextPlan plan;
    r.parts = ltPlan(text.c_str(), text.size(), budget, (uint8_t)maxParts, &plan);
    TEST_ASSERT_TRUE(r.parts <= maxParts);
    if(r.parts == 0)
        return r;
    uint8_t skip = 0;
    const uint8_t marker = ltMarkerOf(text.c_str(), text.size(), &skip);
    for(unsigned i = 0; i < r.parts; i++)
    {
        char out[300];
        size_t n = ltBuildPart(text.c_str(), text.size(), &plan, i, out, sizeof(out));
        TEST_ASSERT_TRUE(n > 0);
        TEST_ASSERT_EQUAL_UINT(strlen(out), n);
        TEST_ASSERT_TRUE(n <= budget);
        std::string part(out, n);
        TEST_ASSERT_TRUE(validUtf8(part));
        r.texts.push_back(part);
        if(r.parts == 1)
        {
            TEST_ASSERT_TRUE(part == text);
            r.joined = part;
            break;
        }
        LongTextInfo info;
        TEST_ASSERT_TRUE(ltParsePrefix(out, n, &info));
        TEST_ASSERT_EQUAL_UINT(i + 1, info.part);
        TEST_ASSERT_EQUAL_UINT(r.parts, info.total);
        TEST_ASSERT_EQUAL_UINT(marker, info.marker);
        TEST_ASSERT_EQUAL_UINT(ltPrefixLen(marker, i + 1, r.parts), info.prefix_len);
        TEST_ASSERT_TRUE(n > info.prefix_len);
        r.joined.append(part, info.prefix_len, std::string::npos);
    }
    if(r.parts > 1)
    {
        std::string want = text.substr(skip);
        TEST_ASSERT_TRUE(r.joined == want);
    }
    return r;
}

static uint32_t rng = 12345;
static uint32_t rnd(void) { rng = rng * 1664525u + 1013904223u; return rng >> 8; }

static std::string randomText(size_t bytes, unsigned spaceWeight)
{
    static const char *chars[] = {"a", "b", "Z", "7", ".", "\xC3\xA4", "\xC3\x9F", "\xE2\x82\xAC", "\xE4\xB8\xAD", "\xF0\x9F\x98\x80"};
    std::string s;
    while(true)
    {
        std::string c;
        if(rnd() % 100 < spaceWeight)
            c = " ";
        else
            c = chars[rnd() % 10];
        if(s.size() + c.size() > bytes)
            break;
        s += c;
    }
    return s;
}

void test_property_random(void)
{
    for(int iter = 0; iter < 6000; iter++)
    {
        size_t budget = 20 + rnd() % 141;                 // 20..160
        size_t maxBytes = 700;
        std::string t = randomText(1 + rnd() % maxBytes, (rnd() % 4) * 8);
        if(t.empty())
            continue;
        if(rnd() % 5 == 0)
            t = (rnd() % 2 ? "[EMCOM] " : "[EMCOM!] ") + t;
        Result r = run(t, budget);
        if(r.parts == 0)
        {
            // refusing is only allowed when the text really does not fit into 16 parts' worth of room
            size_t room = budget > 20 ? budget - 20 : 0;
            TEST_ASSERT_TRUE(t.size() > room * 16 / 2 || t.size() > 16 * (budget - 22));
        }
    }
}

void test_fits_unchanged(void)
{
    Result r = run("(2/3) hello", 160);
    TEST_ASSERT_EQUAL_UINT(1, r.parts);
    TEST_ASSERT_TRUE(r.texts[0] == "(2/3) hello");
    r = run(std::string(160, 'x'), 160);
    TEST_ASSERT_EQUAL_UINT(1, r.parts);
    r = run(std::string(161, 'x'), 160);
    TEST_ASSERT_EQUAL_UINT(2, r.parts);
}

void test_empty_and_bad_args(void)
{
    LongTextPlan p;
    TEST_ASSERT_EQUAL_UINT(0, ltPlan("", 0, 160, 16, &p));
    TEST_ASSERT_EQUAL_UINT(0, ltPlan(NULL, 5, 160, 16, &p));
    std::string t(300, 'x');
    TEST_ASSERT_EQUAL_UINT(0, ltPlan(t.c_str(), t.size(), 8, 16, &p));   // no room for a piece
    TEST_ASSERT_EQUAL_UINT(0, ltPlan(t.c_str(), t.size(), 160, 1, &p));  // maxParts 1: does not fit
}

void test_border_9_10(void)
{
    // no spaces: every part carries budget - prefix bytes. Find the lengths around 9 -> 10 parts.
    const size_t B = 50;
    unsigned prev = 0;
    for(size_t len = 51; len < 800; len++)
    {
        Result r = run(std::string(len, 'x'), B);
        if(r.parts == 0)
            break;
        TEST_ASSERT_TRUE(r.parts >= prev);   // never fewer parts for a longer text
        prev = r.parts;
    }
    TEST_ASSERT_TRUE(prev >= 16);   // reaches 16 parts
    // exact edge: 9 parts of (9/9) hold 9*(50-6)=396 bytes; one more needs 10 parts
    Result r9 = run(std::string(9 * 44, 'x'), B, 16);
    TEST_ASSERT_EQUAL_UINT(9, r9.parts);
    Result r10 = run(std::string(9 * 44 + 1, 'x'), B, 16);
    TEST_ASSERT_EQUAL_UINT(10, r10.parts);
    // part 10 of 10 has a two digit prefix
    TEST_ASSERT_TRUE(r10.texts[9].compare(0, 8, "(10/10) ") == 0);
    TEST_ASSERT_TRUE(r10.texts[8].compare(0, 8, "(9/10) x") == 0);
}

void test_border_16_17(void)
{
    const size_t B = 50;
    // 16 parts: 9 with "(i/16) " (7 bytes) -> 43, 7 with "(1x/16) " (8 bytes) -> 42
    size_t cap16 = 9 * 43 + 7 * 42;
    Result r = run(std::string(cap16, 'x'), B, 16);
    TEST_ASSERT_EQUAL_UINT(16, r.parts);
    r = run(std::string(cap16 + 1, 'x'), B, 16);
    TEST_ASSERT_EQUAL_UINT(0, r.parts);
    r = run(std::string(cap16 + 1, 'x'), B, 17);   // maxParts is clamped to 16
    TEST_ASSERT_EQUAL_UINT(0, r.parts);
}

void test_one_long_word_and_spaces(void)
{
    Result r = run(std::string(600, 'w'), 160);
    TEST_ASSERT_TRUE(r.parts >= 4);
    r = run(std::string(500, ' '), 100);
    TEST_ASSERT_TRUE(r.parts >= 5);
    r = run(" " + std::string(400, 'a') + " ", 100);
    TEST_ASSERT_TRUE(r.parts >= 4);
}

void test_multibyte_every_offset(void)
{
    const char *glyph[] = {"\xC3\xA4", "\xE2\x82\xAC", "\xF0\x9F\x98\x80"};
    for(int g = 0; g < 3; g++)
        for(size_t lead = 0; lead < 12; lead++)
            for(size_t budget = 20; budget < 70; budget++)
            {
                std::string t(lead, 'a');
                for(int k = 0; k < 120; k++)
                    t += glyph[g];
                Result r = run(t, budget);
                if(r.parts == 0)
                    continue;   // may be too long for 16 parts at small budgets
                for(const std::string &p : r.texts)
                    TEST_ASSERT_TRUE(validUtf8(p));
            }
}

void test_space_stays_at_piece_end(void)
{
    // "aaa bbb ccc ddd" budget room 8 after the prefix "(1/2) " (6): cut after the last space that fits
    Result r = run("aaaa bbbb cccc dddd eeee", 6 + 10, 16);   // room 10 -> "aaaa bbbb " then "cccc dddd " ...
    TEST_ASSERT_TRUE(r.parts >= 2);
    TEST_ASSERT_TRUE(r.texts[0] == "(1/3) aaaa bbbb " || r.texts[0].substr(6) == "aaaa bbbb ");
    // join by plain concatenation restores double spaces and a forced cut alike
    Result r2 = run("one  two   three    four     five      six       seven", 16);
    TEST_ASSERT_TRUE(r2.parts >= 2);
}

void test_emcom_marker_repeated(void)
{
    std::string t = "[EMCOM] ";
    for(int i = 0; i < 40; i++)
        t += "lage ";
    Result r = run(t, 60);
    TEST_ASSERT_TRUE(r.parts >= 2);
    for(const std::string &p : r.texts)
        TEST_ASSERT_TRUE(p.compare(0, 8, "[EMCOM] ") == 0);
    std::string u = "[EMCOM!] ";
    for(int i = 0; i < 40; i++)
        u += "lage ";
    r = run(u, 60);
    TEST_ASSERT_TRUE(r.parts >= 2);
    for(const std::string &p : r.texts)
        TEST_ASSERT_TRUE(p.compare(0, 9, "[EMCOM!] ") == 0);
    // a marker in the middle is no marker
    r = run(std::string(100, 'a') + " [EMCOM] " + std::string(100, 'b'), 80);
    TEST_ASSERT_TRUE(r.parts >= 2);
    TEST_ASSERT_TRUE(r.texts[1].compare(0, 1, "(") == 0);
}

void test_stack_size(void)
{
    TEST_ASSERT_EQUAL_UINT(36, sizeof(LongTextPlan));
}

static bool parses(const char *s, unsigned part, unsigned total, unsigned mark = 0)
{
    LongTextInfo i;
    if(!ltParsePrefix(s, strlen(s), &i))
        return false;
    return i.part == part && i.total == total && i.marker == mark;
}

void test_parser_accepts(void)
{
    TEST_ASSERT_TRUE(parses("(1/2) a", 1, 2));
    TEST_ASSERT_TRUE(parses("(16/16) a", 16, 16));
    TEST_ASSERT_TRUE(parses("(9/10) a", 9, 10));
    TEST_ASSERT_TRUE(parses("[EMCOM] (2/3) a", 2, 3, 1));
    TEST_ASSERT_TRUE(parses("[EMCOM!] (3/3) a", 3, 3, 2));
    TEST_ASSERT_TRUE(parses("(2/3)  b", 2, 3));   // second space belongs to the piece
}

void test_parser_near_misses(void)
{
    const char *bad[] = {
        "(2/3)", "(2/3) ", "(1/1) a", "(0/3) a", "(4/3) a", "(1/17) a", "(01/03) a", "(1/03) a", "(2/3)a", "(2/3)\ta",
        "( 2/3) a", "(2 /3) a", "(2/ 3) a", "(2/3 ) a", "(-2/3) a", "(+2/3) a", "(2/3 a", "2/3) a", "[2/3] a", "(a/b) a",
        "(2/) a", "(/3) a", "(100/200) a", "(2/3,) a", " (2/3) a", "[EMCOM](2/3) a", "[EMCOM]  (2/3) a", "[emcom] (2/3) a",
        "[EMCOM!](2/3) a", "(1/2/3) a", "((2/3)) a", "", "(", "(1", "(1/", "(1/2", "(1/2)"};
    for(size_t k = 0; k < sizeof(bad) / sizeof(bad[0]); k++)
    {
        LongTextInfo i;
        if(ltParsePrefix(bad[k], strlen(bad[k]), &i))
            TEST_FAIL_MESSAGE(bad[k]);
    }
}

void test_group_key(void)
{
    TEST_ASSERT_EQUAL_UINT(5, ltGroupKey(5, 1));
    TEST_ASSERT_EQUAL_UINT(3, ltGroupKey(5, 3));
    TEST_ASSERT_EQUAL_UINT(999, ltGroupKey(1, 3));     // counters wrapped between part 1 and 3: 999, 0, 1
    TEST_ASSERT_EQUAL_UINT(990, ltGroupKey(5, 16));    // part 16 at 5 -> part 1 at 990
    TEST_ASSERT_EQUAL_UINT(0, ltGroupKey(0, 1));
    TEST_ASSERT_EQUAL_UINT(985, ltGroupKey(0, 16));
    for(unsigned c0 = 0; c0 < 1000; c0 += 7)
        for(unsigned part = 1; part <= 16; part++)
            TEST_ASSERT_EQUAL_UINT(c0, ltGroupKey((c0 + part - 1) % 1000, part));
}

void test_may_split(void)
{
    TEST_ASSERT_TRUE(ltMaySplit("hello", false));
    TEST_ASSERT_TRUE(ltMaySplit("[EMCOM] hello", false));
    TEST_ASSERT_TRUE(ltMaySplit("RM10 x", false));    // not an RM1 frame (exact "RM1 " only)
    TEST_ASSERT_TRUE(ltMaySplit(" RM1 x", false));
    TEST_ASSERT_FALSE(ltMaySplit("{ping}", false));
    TEST_ASSERT_FALSE(ltMaySplit("{CET}2026", false));
    TEST_ASSERT_FALSE(ltMaySplit("{mcp}x", false));
    TEST_ASSERT_FALSE(ltMaySplit("{SET}x", false));
    TEST_ASSERT_FALSE(ltMaySplit("RM1 12 ok x", false));
    TEST_ASSERT_FALSE(ltMaySplit("RM1 12 cmd", false));
    TEST_ASSERT_FALSE(ltMaySplit("hello", true));
    TEST_ASSERT_FALSE(ltMaySplit("", false));
    TEST_ASSERT_FALSE(ltMaySplit(NULL, false));
}

void test_build_small_cap(void)
{
    std::string t(300, 'x');
    LongTextPlan p;
    TEST_ASSERT_EQUAL_UINT(2, ltPlan(t.c_str(), t.size(), 160, 16, &p));
    char out[20];
    TEST_ASSERT_EQUAL_UINT(0, ltBuildPart(t.c_str(), t.size(), &p, 0, out, sizeof(out)));   // never truncates
    TEST_ASSERT_EQUAL_UINT(0, out[0]);
    char big[300];
    TEST_ASSERT_EQUAL_UINT(0, ltBuildPart(t.c_str(), t.size(), &p, 2, big, sizeof(big)));   // out of range
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_property_random);
    RUN_TEST(test_fits_unchanged);
    RUN_TEST(test_empty_and_bad_args);
    RUN_TEST(test_border_9_10);
    RUN_TEST(test_border_16_17);
    RUN_TEST(test_one_long_word_and_spaces);
    RUN_TEST(test_multibyte_every_offset);
    RUN_TEST(test_space_stays_at_piece_end);
    RUN_TEST(test_emcom_marker_repeated);
    RUN_TEST(test_stack_size);
    RUN_TEST(test_parser_accepts);
    RUN_TEST(test_parser_near_misses);
    RUN_TEST(test_group_key);
    RUN_TEST(test_may_split);
    RUN_TEST(test_build_small_cap);
    return UNITY_END();
}
