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
#include <msgid_counter.h>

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

// ---- send side: fake sendMessage() that applies the limits the real one applies --------------------------------

struct Sent { std::string msg; unsigned id; };

struct Fake
{
    std::vector<Sent> sent;
    LtSendEnv env;
    int counter = 0;           // node_msgid
    int failAt = -1;           // index of the call that returns -2
    int roomRc = 0;
    unsigned roomCalls = 0, roomParts = 0;
    bool dm = false;
    unsigned refusedLength = 0;   // calls the real sendMessage() would have refused for length
    unsigned hops = 3, src = 9, via = 0;
};

static Fake *g;

// sendMessage(): 160 incl. {DEST}, then 6 + source + 1 + path + 1 + payload + hops * 10 (+ 4 for a DM) <= frame limit
static int fakeSend(void *, char *msg, int len, unsigned int *id)
{
    std::string m(msg, (size_t)len);
    if((int)g->sent.size() == g->failAt)
        return -2;
    size_t lead = 0;
    if(m.size() && m[0] == ':')
        lead = (m.size() > 1 && m[1] == ':') ? 2 : 1;
    std::string body = m.substr(lead);
    size_t tag = 0, destLen = 1;
    bool dm = false;
    if(!body.empty() && body[0] == '{')
    {
        size_t e = body.find('}');
        if(e != std::string::npos && e < 11)
        {
            tag = e + 1;
            destLen = e - 1;
            dm = g->dm;
        }
    }
    size_t decoded = ltDecodedLen(body.c_str(), body.size());
    size_t payload = decoded - tag;
    if(decoded > 160 || 6 + g->src + 1 + destLen + (g->via ? g->via + 1 : 0) + 1 + payload + g->hops * 10 + (dm ? 4 : 0) > 245)
        g->refusedLength++;
    Sent s;
    s.msg = m;
    s.id = (0xABCDu << 10) | ((unsigned)g->counter & 0x3FF);
    g->counter = msgIdAdvance(g->counter);
    if(id)
        *id = s.id;
    g->sent.push_back(s);
    return 0;
}
static int fakeRoom(void *, unsigned parts, const char *, const char *)
{
    g->roomCalls++;
    g->roomParts = parts;
    return g->roomRc;
}
static bool fakeIsDm(void *, const char *) { return g->dm; }

static void setup(Fake &f)
{
    g = &f;
    memset(&f.env, 0, sizeof(f.env));
    f.env.base.srcLen = (uint8_t)f.src;
    f.env.base.viaLen = (uint8_t)f.via;
    f.env.base.hops = (uint8_t)f.hops;
    f.env.base.hopReserve = 10;
    f.env.base.frameLimit = 245;
    f.env.maxParts = LT_SEND_PARTS;
    f.env.send = fakeSend;
    f.env.room = fakeRoom;
    f.env.isDm = fakeIsDm;
}

static int go(Fake &f, const std::string &t, LtSendOut *out)
{
    static char buf[3 + LT_WIRE_MAX + 1];
    return ltSendText(t.c_str(), t.size(), &f.env, buf, sizeof(buf), out);
}

static std::string words(size_t bytes)
{
    std::string s;
    unsigned k = 0;
    while(s.size() < bytes)
        s += "w" + std::to_string(k++) + " ";
    return s.substr(0, bytes);
}

void test_budget_formula(void)
{
    LtBudgetIn b = {};
    b.srcLen = 9; b.hops = 3; b.hopReserve = 10; b.frameLimit = 245;
    // group text, no tag: 245 - (6 + 9 + 1 + 1 + 1 + 30) = 197 -> the 160 wins
    TEST_ASSERT_EQUAL_UINT(160, ltPartBudget(&b));
    b.hops = 8;                                        // 245 - (18 + 80) = 147
    TEST_ASSERT_EQUAL_UINT(147, ltPartBudget(&b));
    b.tag = true; b.destLen = 9; b.dm = true;          // path 9, +4: 245 - (6+9+1+9+1+80+4) = 135; wire 160 - 11 = 149
    TEST_ASSERT_EQUAL_UINT(135, ltPartBudget(&b));
    b.viaLen = 5;                                      // "VIA,DEST": 6 more
    TEST_ASSERT_EQUAL_UINT(129, ltPartBudget(&b));
    b.hops = 15;                                       // 245 - 150 - ... still positive, then nothing
    TEST_ASSERT_TRUE(ltPartBudget(&b) < 129);
    b.srcLen = 200; b.hops = 15;
    TEST_ASSERT_EQUAL_UINT(0, ltPartBudget(&b));
    b = {}; b.tag = true; b.destLen = 9; b.hopReserve = 10; b.frameLimit = 245;   // wire limit: 160 - 11
    TEST_ASSERT_EQUAL_UINT(149, ltPartBudget(&b));
}

// Whatever the settings, no part is one the real sendMessage() would refuse for its length.
void test_parts_never_refused(void)
{
    for(int iter = 0; iter < 3000; iter++)
    {
        Fake f;
        f.hops = rnd() % 9;
        f.src = 4 + rnd() % 6;
        f.via = rnd() % 3 == 0 ? 3 + rnd() % 12 : 0;
        f.dm = rnd() % 2;
        f.counter = (int)(rnd() % 1000);
        setup(f);
        std::string t = randomText(150 + rnd() % 551, (rnd() % 3) * 10);
        if(t.empty())
            continue;
        if(rnd() % 3)
            t = (rnd() % 2 ? ":{DL1ABC-12}" : ":{2321}") + t;
        else if(rnd() % 2)
            t = "::" + t;
        else
            t = ":" + t;
        LtSendOut out;
        int rc = go(f, t, &out);
        TEST_ASSERT_EQUAL_INT(0, rc);
        TEST_ASSERT_EQUAL_UINT(out.parts, out.sent);
        if(out.parts > 1)
            TEST_ASSERT_EQUAL_UINT(0, f.refusedLength);   // all or nothing: a part is never refused for its length
        else
            TEST_ASSERT_EQUAL_size_t(1, f.sent.size());
    }
}

void test_single_call_cases(void)
{
    Fake f;
    setup(f);
    LtSendOut out;
    const std::string longText = words(400);
    std::string cases[] = {
        ":hello", ":{DL1ABC-12}hello", "::console", "-help", ":{ping}", ":{DL1ABC-12}{ping}" + longText,
        ":{DL1ABC-12}{CET}2026" + longText, ":{2321}{mcp}" + longText, ":{DL1ABC-12}{SET}" + longText,
        ":RM1 12 cmd " + longText, ":{DL1ABC-12}RM1 12 cmd " + longText, ":{BAD" + longText, ":{}" , ":{DL1ABC}",
        ":" + words(160), ":{2321}" + words(100), "hello without colon"};
    for(const std::string &c : cases)
    {
        f.sent.clear();
        f.roomCalls = 0;
        int rc = go(f, c, &out);
        TEST_ASSERT_EQUAL_INT(0, rc);
        TEST_ASSERT_EQUAL_size_t(1, f.sent.size());                 // exactly one call ...
        TEST_ASSERT_TRUE(f.sent[0].msg == c);                       // ... with the caller's bytes
        TEST_ASSERT_EQUAL_UINT(0, f.roomCalls);
        TEST_ASSERT_EQUAL_UINT(1, out.parts);
    }
    // a text 5 parts cannot carry: one call too, sendMessage() refuses it with its own notice
    f.sent.clear();
    std::string huge = ":" + words(1500);
    go(f, huge, &out);
    TEST_ASSERT_EQUAL_size_t(1, f.sent.size());
    TEST_ASSERT_TRUE(f.sent[0].msg == huge);
    // the sendMessage() errors of a single message are handed back as they are
    f.failAt = 0;
    f.sent.clear();
    TEST_ASSERT_EQUAL_INT(-2, go(f, ":hello", &out));
    TEST_ASSERT_EQUAL_UINT(0, out.sent);
}

void test_parts_and_counters(void)
{
    Fake f;
    f.counter = 998;                                    // 998, 999, 0, 1: the wrap inside one text
    setup(f);
    LtSendOut out;
    const std::string body = words(600);
    TEST_ASSERT_EQUAL_INT(0, go(f, ":{DL1ABC-12}" + body, &out));
    TEST_ASSERT_TRUE(out.parts >= 4 && out.parts <= LT_SEND_PARTS);
    TEST_ASSERT_EQUAL_UINT(out.parts, f.sent.size());
    TEST_ASSERT_EQUAL_UINT(f.sent[0].id, out.first);
    TEST_ASSERT_EQUAL_UINT(f.roomParts, out.parts);
    std::string joined;
    unsigned key = ltGroupKey(f.sent[0].id & 0x3FF, 1);
    for(size_t i = 0; i < f.sent.size(); i++)
    {
        const std::string &m = f.sent[i].msg;
        TEST_ASSERT_TRUE(m.compare(0, 12, ":{DL1ABC-12}") == 0);
        LongTextInfo info;
        TEST_ASSERT_TRUE(ltParsePrefix(m.c_str() + 12, m.size() - 12, &info));
        TEST_ASSERT_EQUAL_UINT(i + 1, info.part);
        TEST_ASSERT_EQUAL_UINT(out.parts, info.total);
        const unsigned ctr = f.sent[i].id & 0x3FF;
        TEST_ASSERT_EQUAL_UINT((998 + i) % 1000, ctr);       // consecutive, 999 -> 0
        TEST_ASSERT_EQUAL_UINT(key, ltGroupKey(ctr, info.part));
        joined += m.substr(12 + info.prefix_len);
    }
    TEST_ASSERT_EQUAL_UINT(998, key);
    TEST_ASSERT_TRUE(joined == body);
}

void test_console_and_emcom_lead(void)
{
    Fake f;
    setup(f);
    LtSendOut out;
    std::string body = "[EMCOM] " + words(400);
    TEST_ASSERT_EQUAL_INT(0, go(f, "::" + body, &out));
    TEST_ASSERT_TRUE(out.parts > 1);
    for(const Sent &s : f.sent)
        TEST_ASSERT_TRUE(s.msg.compare(0, 10, "::[EMCOM] ") == 0);
}

void test_refusal_and_error(void)
{
    Fake f;
    setup(f);
    LtSendOut out;
    f.roomRc = -1;                                      // not enough room: nothing sent, the refusal comes back
    TEST_ASSERT_EQUAL_INT(-1, go(f, ":" + words(400), &out));
    TEST_ASSERT_EQUAL_size_t(0, f.sent.size());
    TEST_ASSERT_EQUAL_UINT(0, out.sent);
    f.roomRc = 0;
    f.failAt = 2;                                       // error after two parts: stop, report, no more calls
    f.sent.clear();
    TEST_ASSERT_EQUAL_INT(-2, go(f, ":" + words(600), &out));
    TEST_ASSERT_EQUAL_size_t(2, f.sent.size());
    TEST_ASSERT_EQUAL_UINT(2, out.sent);
    TEST_ASSERT_TRUE(out.parts > 2);
}

void test_msgid_wrap_matches_group_key(void)
{
    // msgIdAdvance() wraps 999 -> 0 (not 1023) and ltGroupKey() counts mod 1000: same wrap
    TEST_ASSERT_EQUAL_INT(0, msgIdAdvance(999));
    for(int c0 = 0; c0 < 1000; c0++)
    {
        int c = c0;
        for(unsigned part = 1; part <= LT_MAX_PARTS; part++)
        {
            TEST_ASSERT_EQUAL_UINT((unsigned)c0, ltGroupKey((unsigned)c, part));
            c = msgIdAdvance(c);
        }
    }
}

// ---- %-escapes (the phone's emoji form; sendMessage() decodes %C2 %EF %E2 %F0 %0A) ----------------------------

void test_escape_helpers(void)
{
    TEST_ASSERT_EQUAL_size_t(12, ltEscapeLen("%F0%9F%98%80", 12, 0));
    TEST_ASSERT_EQUAL_size_t(9, ltEscapeLen("%E2%82%AC", 9, 0));
    TEST_ASSERT_EQUAL_size_t(0, ltEscapeLen("%C3%A4", 6, 0));            // %C3 is not decoded by sendMessage()
    TEST_ASSERT_EQUAL_size_t(3, ltEscapeLen("%0A", 3, 0));
    TEST_ASSERT_EQUAL_size_t(0, ltEscapeLen("a%0A", 4, 0));
    TEST_ASSERT_EQUAL_size_t(3, ltEscapeLen("%F0", 3, 0));              // cut off: clipped at the end
    TEST_ASSERT_EQUAL_size_t(1, ltDecodedLen("%0A", 3) );
    TEST_ASSERT_EQUAL_size_t(4, ltDecodedLen("%F0%9F%98%80", 12));
    TEST_ASSERT_EQUAL_size_t(4, ltDecodedLen("a%C2%A0b", 8));          // 'a', 2 bytes, 'b'
    TEST_ASSERT_EQUAL_size_t(5, ltDecodedLen("ab%E2%82%AC", 11) );
}

// A forced cut (no space) never lands inside an escape, at every offset and every escape kind.
void test_escape_never_split(void)
{
    static const char *esc[] = {"%F0%9F%98%80", "%E2%82%AC", "%C2%A0", "%EF%BF%BD", "%0A"};
    for(size_t k = 0; k < 5; k++)
        for(size_t pre = 0; pre < 40; pre++)
        {
            std::string t = std::string(pre, 'x') + esc[k] + std::string(150, 'y');
            Result r = run(t, 30 + pre % 20);
            TEST_ASSERT_TRUE(r.parts >= 2);
            for(const std::string &p : r.texts)
            {
                // every '%' that starts an escape is whole inside the part
                for(size_t i = 0; i < p.size(); i++)
                {
                    size_t n = ltEscapeLen(p.c_str(), p.size(), i);
                    if(n)
                    {
                        size_t want = (strncmp(p.c_str() + i, "%F0", 3) == 0) ? 12 : (strncmp(p.c_str() + i, "%0A", 3) == 0) ? 3
                                      : (strncmp(p.c_str() + i, "%C2", 3) == 0) ? 6 : 9;
                        TEST_ASSERT_EQUAL_size_t(want, n);
                    }
                }
            }
        }
}

// Sent encoded, each part is decoded once by sendMessage(): the text it makes of the parts is the one it would have
// made of the whole. A text whose decoded form fits is not split just because its encoded form is long.
void test_escape_through_send(void)
{
    Fake f;
    setup(f);
    LtSendOut out;
    std::string emoji = "%F0%9F%98%80";
    std::string fits;
    for(int i = 0; i < 12; i++)
        fits += emoji;                                   // 144 characters encoded, 48 bytes decoded
    TEST_ASSERT_EQUAL_INT(0, go(f, ":" + fits, &out));
    TEST_ASSERT_EQUAL_size_t(1, f.sent.size());
    f.sent.clear();
    std::string over;                                    // 240 characters encoded, 80 decoded: sendMessage() reads 199
    for(int i = 0; i < 20; i++)
        over += emoji;
    TEST_ASSERT_EQUAL_INT(0, go(f, ":" + over, &out));
    TEST_ASSERT_TRUE(out.parts >= 2);
    f.sent.clear();
    std::string t;
    for(int i = 0; i < 20; i++)   // encoded form 340 bytes: planned on that (conservative), 5 parts carry it
        t += "word" + emoji + " ";
    TEST_ASSERT_EQUAL_INT(0, go(f, ":" + t, &out));
    TEST_ASSERT_TRUE(out.parts >= 2);
    std::string joined;
    for(const Sent &s : f.sent)
    {
        LongTextInfo info;
        TEST_ASSERT_TRUE(ltParsePrefix(s.msg.c_str() + 1, s.msg.size() - 1, &info));
        joined += s.msg.substr(1 + info.prefix_len);
        TEST_ASSERT_EQUAL_UINT(0, f.refusedLength);
    }
    TEST_ASSERT_TRUE(joined == t);                       // same bytes, still encoded: decoded once, by sendMessage()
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
    RUN_TEST(test_budget_formula);
    RUN_TEST(test_parts_never_refused);
    RUN_TEST(test_single_call_cases);
    RUN_TEST(test_parts_and_counters);
    RUN_TEST(test_console_and_emcom_lead);
    RUN_TEST(test_refusal_and_error);
    RUN_TEST(test_msgid_wrap_matches_group_key);
    RUN_TEST(test_escape_helpers);
    RUN_TEST(test_escape_never_split);
    RUN_TEST(test_escape_through_send);
    return UNITY_END();
}
