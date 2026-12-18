// MeshCom 5 text compression (campaign MC5-CODEC-01): src/mc5_text.cpp against test/golden/mc5/text.txt,
// round trips, every cap size, the reject rules and 300,000 random inputs under ASan/UBSan.
#include <unity.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <string>
#include <vector>

#include "../support/repo_file.h"
#include "mc5_text.h"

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

// Exactly sized heap copies: ASan flags every byte read or written past them.
uint8_t *heapCopy(const uint8_t *p, size_t n)
{
    uint8_t *b = (uint8_t *)malloc(n ? n : 1);
    if (n)
        memcpy(b, p, n);
    return b;
}

std::vector<uint8_t> fromHex(const std::string &s)
{
    std::vector<uint8_t> v;
    for (size_t i = 0; i + 1 < s.size(); i += 2)
        v.push_back((uint8_t)strtoul(s.substr(i, 2).c_str(), NULL, 16));
    return v;
}

struct Row
{
    bool plain;
    std::vector<uint8_t> coded, text;
};

std::vector<Row> loadGolden()
{
    std::vector<Row> rows;
    const std::string all = repo_slurp("test/golden/mc5/text.txt");
    size_t pos = 0;
    while (pos < all.size())
    {
        size_t nl = all.find('\n', pos);
        if (nl == std::string::npos)
            nl = all.size();
        const std::string line = all.substr(pos, nl - pos);
        pos = nl + 1;
        if (line.empty() || line[0] == '#')
            continue;
        const size_t bar = line.find('|');
        TEST_ASSERT_TRUE_MESSAGE(bar != std::string::npos, "golden line without |");
        Row r;
        r.plain = line.substr(0, bar) == "-";
        if (!r.plain)
            r.coded = fromHex(line.substr(0, bar));
        r.text = fromHex(line.substr(bar + 1));
        rows.push_back(r);
    }
    return rows;
}

// pack into an exactly cap-sized heap buffer
size_t packExact(const std::vector<uint8_t> &t, size_t cap, std::vector<uint8_t> &coded)
{
    uint8_t *in = heapCopy(t.data(), t.size());
    uint8_t *out = (uint8_t *)malloc(cap ? cap : 1);
    const size_t n = mc5TextPack(in, t.size(), out, cap);
    TEST_ASSERT_TRUE(n <= cap);
    coded.assign(out, out + n);
    free(out);
    free(in);
    return n;
}

int unpackExact(const std::vector<uint8_t> &c, size_t cap, std::vector<uint8_t> &text)
{
    uint8_t *in = heapCopy(c.data(), c.size());
    uint8_t *out = (uint8_t *)malloc(cap ? cap : 1);
    const int n = mc5TextUnpack(in, c.size(), out, cap);
    TEST_ASSERT_TRUE(n <= (int)cap);
    text.clear();
    if (n > 0)
        text.assign(out, out + n);
    free(out);
    free(in);
    return n;
}
} // namespace

void test_golden_both_ways()
{
    const std::vector<Row> rows = loadGolden();
    TEST_ASSERT_TRUE_MESSAGE(rows.size() >= 50, "text.txt has fewer than 50 lines");
    size_t coded = 0;
    for (size_t i = 0; i < rows.size(); i++)
    {
        char msg[48];
        snprintf(msg, sizeof(msg), "golden row %u", (unsigned)i);
        std::vector<uint8_t> c, t;
        const size_t n = packExact(rows[i].text, 1024, c);
        if (rows[i].plain)
        {
            TEST_ASSERT_EQUAL_UINT_MESSAGE(0, n, msg);
            continue;
        }
        coded++;
        TEST_ASSERT_TRUE_MESSAGE(c == rows[i].coded, msg);
        TEST_ASSERT_EQUAL_INT_MESSAGE((int)rows[i].text.size(), unpackExact(rows[i].coded, 1024, t), msg);
        TEST_ASSERT_TRUE_MESSAGE(t == rows[i].text, msg);
    }
    TEST_ASSERT_TRUE_MESSAGE(coded >= 30, "too few coded golden rows");
}

void test_random_bytes_round_trip()
{
    int packed = 0;
    for (int it = 0; it < 4000; it++)
    {
        std::vector<uint8_t> t(1 + rnd() % MC5_TEXT_MAX);
        const unsigned span = (it & 1) ? 256 : 26; // 26 = lowercase letters, compresses
        for (size_t i = 0; i < t.size(); i++)
            t[i] = (uint8_t)((it & 1) ? rnd() : 'a' + rnd() % span);
        std::vector<uint8_t> c, back;
        const size_t n = packExact(t, 4096, c);
        if (n == 0)
            continue;
        packed++;
        TEST_ASSERT_TRUE(n < t.size() && t.size() <= MC5_TEXT_MAX);
        TEST_ASSERT_TRUE(c.back() != 0);
        TEST_ASSERT_EQUAL_INT((int)t.size(), unpackExact(c, t.size(), back));
        TEST_ASSERT_TRUE(back == t);
    }
    TEST_ASSERT_TRUE(packed > 500);
}

void test_random_text_round_trip()
{
    static const char *words[] = {"hallo", "wir",    "sind",  "heute", "am",    "see",  "und",  "73",
                                  "de",    "DK5EN-1", "Q0ABC", "danke", "gut",   "ciao", "buon", "giorno",
                                  "dzien", "merci",  "hola",  "cómo",  "größe", "Zürich", "\xF0\x9F\x98\x80"};
    int packed = 0;
    for (int it = 0; it < 4000; it++)
    {
        std::string s;
        const unsigned nw = 1 + rnd() % 18;
        for (unsigned w = 0; w < nw; w++)
        {
            s += words[rnd() % (sizeof(words) / sizeof(words[0]))];
            s += (rnd() % 8 == 0) ? "," : "";
            s += ' ';
        }
        if (rnd() % 3 == 0)
            s.erase(s.size() - 1);
        std::vector<uint8_t> t(s.begin(), s.end()), c, back;
        const size_t n = packExact(t, 4096, c);
        if (n == 0)
            continue;
        packed++;
        TEST_ASSERT_EQUAL_INT((int)t.size(), unpackExact(c, t.size(), back));
        TEST_ASSERT_TRUE(back == t);
    }
    TEST_ASSERT_TRUE(packed > 3000);
}

void test_every_cap_size()
{
    const std::vector<Row> rows = loadGolden();
    int checked = 0;
    for (size_t r = 0; r < rows.size(); r++)
    {
        if (rows[r].plain || rows[r].text.size() > 200)
            continue;
        const size_t L = rows[r].coded.size(), N = rows[r].text.size();
        checked++;
        for (size_t cap = 0; cap <= L + 2; cap++)
        {
            std::vector<uint8_t> c;
            const size_t n = packExact(rows[r].text, cap, c);
            if (cap < L)
                TEST_ASSERT_EQUAL_UINT(0, n);
            else
            {
                TEST_ASSERT_EQUAL_UINT(L, n);
                TEST_ASSERT_TRUE(c == rows[r].coded);
            }
        }
        for (size_t cap = 0; cap <= N + 2; cap++)
        {
            std::vector<uint8_t> t;
            const int n = unpackExact(rows[r].coded, cap, t);
            if (cap < N)
                TEST_ASSERT_EQUAL_INT(-1, n);
            else
            {
                TEST_ASSERT_EQUAL_INT((int)N, n);
                TEST_ASSERT_TRUE(t == rows[r].text);
            }
        }
    }
    TEST_ASSERT_TRUE(checked >= 30);
}

void test_pack_returns_zero_when_not_shorter()
{
    std::vector<uint8_t> c;
    TEST_ASSERT_EQUAL_UINT(0, packExact(std::vector<uint8_t>(), 100, c)); // empty text
    TEST_ASSERT_EQUAL_UINT(0, packExact(std::vector<uint8_t>(1, 'A'), 100, c));
    std::vector<uint8_t> all;
    for (int i = 0; i < 256; i++)
        all.push_back((uint8_t)i);
    TEST_ASSERT_EQUAL_UINT(0, packExact(all, 4096, c)); // every byte once: longer than plain
    TEST_ASSERT_EQUAL_UINT(0, packExact(std::vector<uint8_t>(40, 0), 100, c));
}

void test_unpack_reject_rules()
{
    std::vector<uint8_t> hallo(5), coded, t;
    memcpy(hallo.data(), "Hallo", 5);
    TEST_ASSERT_EQUAL_UINT(3, packExact(hallo, 100, coded));
    TEST_ASSERT_EQUAL_INT(5, unpackExact(coded, 100, t));

    TEST_ASSERT_EQUAL_INT(-1, unpackExact(std::vector<uint8_t>(), 100, t)); // empty
    std::vector<uint8_t> z = coded;
    z.push_back(0);
    TEST_ASSERT_EQUAL_INT(-1, unpackExact(z, 100, t)); // last byte 0x00
    TEST_ASSERT_EQUAL_INT(-1, unpackExact(std::vector<uint8_t>(1, 0), 100, t));
    std::vector<uint8_t> longer = coded; // bytes after the end symbol: text (5) is not longer than the input (8)
    for (int i = 0; i < 5; i++)
        longer.push_back(0x11);
    TEST_ASSERT_EQUAL_INT(-1, unpackExact(longer, 100, t));
    TEST_ASSERT_EQUAL_INT(-1, unpackExact(coded, 4, t)); // over cap
    TEST_ASSERT_EQUAL_INT(5, unpackExact(coded, 5, t));
    TEST_ASSERT_EQUAL_INT(-1, unpackExact(coded, 0, t));
}

void test_text_limit()
{
    std::vector<uint8_t> t, c, back;
    for (int i = 0; i < 65; i++)
        t.insert(t.end(), {'e', 'n', ' '});
    TEST_ASSERT_TRUE(packExact(t, 300, c) > 0); // 195 bytes
    TEST_ASSERT_EQUAL_INT(MC5_TEXT_MAX, unpackExact(c, 1000, back));
    t.push_back('e');
    TEST_ASSERT_EQUAL_UINT(0, packExact(t, 300, c)); // 196 bytes
    TEST_ASSERT_EQUAL_INT(-1, unpackExact(std::vector<uint8_t>(1, 0x28), 1000, back)); // would give 293 bytes
}

void test_unpack_random_input_terminates()
{
    for (long it = 0; it < 300000; it++)
    {
        const size_t len = 1 + rnd() % 40;
        const size_t cap = rnd() % 260;
        uint8_t *in = (uint8_t *)malloc(len);
        const unsigned mode = rnd() % 4;
        for (size_t i = 0; i < len; i++)
        {
            in[i] = (uint8_t)rnd();
            if (mode == 1 && rnd() % 2)
                in[i] = 0; // zero runs
            if (mode == 2)
                in[i] = (uint8_t)(rnd() % 2 ? 0xFF : 0x00);
        }
        if (mode == 3 && rnd() % 2)
            in[len - 1] = 0; // last byte 0x00 now and then
        uint8_t *out = (uint8_t *)malloc(cap ? cap : 1);
        const int n = mc5TextUnpack(in, len, out, cap);
        TEST_ASSERT_TRUE(n == -1 || (n > (int)len && n <= (int)cap));
        free(out);
        free(in);
    }
}

void setUp(void) {}
void tearDown(void) {}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_golden_both_ways);
    RUN_TEST(test_random_bytes_round_trip);
    RUN_TEST(test_random_text_round_trip);
    RUN_TEST(test_every_cap_size);
    RUN_TEST(test_pack_returns_zero_when_not_shorter);
    RUN_TEST(test_unpack_reject_rules);
    RUN_TEST(test_text_limit);
    RUN_TEST(test_unpack_random_input_terminates);
    return UNITY_END();
}
