// test_web_query -- src/web_functions/web_query.h: unit cases per function and a table of queries with fixed results.
//
// url_decode.cpp is compiled by including it here (env native_web_query has test_build_src = no).
#include <string.h>
#include <string>
#include <unity.h>

#include "../../src/url_decode.cpp"
#include "../../src/web_functions/web_query.h"

void setUp() {}
void tearDown() {}

static WebSpan sp(const char *s)
{
    WebSpan r;
    r.p = s;
    r.n = (uint16_t)strlen(s);
    return r;
}
static std::string str(WebSpan s) { return std::string(s.p ? s.p : "", s.n); }

// ---------- (1) unit cases ----------
void test_first(void)
{
    WebSpan k, v;
    TEST_ASSERT_FALSE(webQueryFirst(sp(""), &k, &v));
    TEST_ASSERT_FALSE(webQueryFirst(sp("setcall"), &k, &v)); // D2
    TEST_ASSERT_TRUE(webQueryFirst(sp("a=b"), &k, &v));
    TEST_ASSERT_EQUAL_STRING("a", str(k).c_str());
    TEST_ASSERT_EQUAL_STRING("b", str(v).c_str());
    TEST_ASSERT_TRUE(webQueryFirst(sp("a=b=c&d=e"), &k, &v)); // '=' and '&' stay in the value
    TEST_ASSERT_EQUAL_STRING("a", str(k).c_str());
    TEST_ASSERT_EQUAL_STRING("b=c&d=e", str(v).c_str());
    TEST_ASSERT_TRUE(webQueryFirst(sp("a="), &k, &v));
    TEST_ASSERT_EQUAL_UINT(0, v.n);
    TEST_ASSERT_TRUE(webQueryFirst(sp("=x"), &k, &v));
    TEST_ASSERT_EQUAL_UINT(0, k.n);
    TEST_ASSERT_EQUAL_STRING("x", str(v).c_str());
    WebSpan nul = {NULL, 0};
    TEST_ASSERT_FALSE(webQueryFirst(nul, &k, &v));
}

void test_get(void)
{
    WebSpan v;
    TEST_ASSERT_FALSE(webQueryGet(sp(""), "x", &v));
    TEST_ASSERT_FALSE(webQueryGet(sp("page=n"), "x", &v));
    TEST_ASSERT_TRUE(webQueryGet(sp("page=n&x=64&y=1"), "x", &v));
    TEST_ASSERT_EQUAL_STRING("64", str(v).c_str());
    TEST_ASSERT_TRUE(webQueryGet(sp("x=1"), "x", &v)); // first field
    TEST_ASSERT_EQUAL_STRING("1", str(v).c_str());
    TEST_ASSERT_FALSE(webQueryGet(sp("xx=1"), "x", &v)); // key is a prefix of another key
    TEST_ASSERT_FALSE(webQueryGet(sp("a=1&xx=2"), "x", &v));
    TEST_ASSERT_FALSE(webQueryGet(sp("a=1&x"), "x", &v)); // no '='
    TEST_ASSERT_TRUE(webQueryGet(sp("a=1&x="), "x", &v)); // empty value
    TEST_ASSERT_EQUAL_UINT(0, v.n);
    TEST_ASSERT_TRUE(webQueryGet(sp("x=1&x=2"), "x", &v)); // repeated: first
    TEST_ASSERT_EQUAL_STRING("1", str(v).c_str());
    TEST_ASSERT_FALSE(webQueryGet(sp("ax=1"), "x", &v)); // not after '&'
    TEST_ASSERT_FALSE(webQueryGet(sp("a=x=1"), "x", &v)); // '=' in a value is not a field start
    TEST_ASSERT_FALSE(webQueryGet(sp("x=1"), "", &v));
    TEST_ASSERT_FALSE(webQueryGet(sp("x=1"), NULL, &v));
    TEST_ASSERT_FALSE(webQueryGet(sp("x"), "x", &v)); // exact end, nothing after the key
    TEST_ASSERT_TRUE(webQueryGet(sp("tocall=A&message=hi"), "message", &v));
    TEST_ASSERT_EQUAL_STRING("hi", str(v).c_str());
}

void test_tail(void)
{
    WebSpan v;
    TEST_ASSERT_FALSE(webQueryTail(sp(""), "message", &v));
    TEST_ASSERT_TRUE(webQueryTail(sp("p=s&tocall=A&message=a&b=c=d"), "message", &v));
    TEST_ASSERT_EQUAL_STRING("a&b=c=d", str(v).c_str()); // '&' in the value
    TEST_ASSERT_TRUE(webQueryTail(sp("message="), "message", &v));
    TEST_ASSERT_EQUAL_UINT(0, v.n);
    TEST_ASSERT_FALSE(webQueryTail(sp("messagex=1"), "message", &v));
    TEST_ASSERT_TRUE(webQueryTail(sp("messagex=1&message=2&message=3"), "message", &v));
    TEST_ASSERT_EQUAL_STRING("2&message=3", str(v).c_str()); // first match
    TEST_ASSERT_TRUE(webQueryTail(sp("a=1&b=2"), "b", &v));
    TEST_ASSERT_EQUAL_STRING("2", str(v).c_str());
}

void test_decode(void)
{
    char o[8];
    // exact fit, one over
    TEST_ASSERT_EQUAL_UINT(4, webFieldDecode(sp("abcd"), o, 4, URLD_LEGACY));
    TEST_ASSERT_EQUAL_STRING("abcd", o);
    TEST_ASSERT_EQUAL_UINT((size_t)-1, webFieldDecode(sp("abcde"), o, 4, URLD_LEGACY));
    TEST_ASSERT_EQUAL_UINT((size_t)-1, webFieldDecode(sp("abcde"), o, 4, URLD_STRICT));
    // raw longer than cap but decoded fits
    TEST_ASSERT_EQUAL_UINT(3, webFieldDecode(sp("%41%42%43"), o, 4, URLD_LEGACY));
    TEST_ASSERT_EQUAL_STRING("ABC", o);
    // empty
    TEST_ASSERT_EQUAL_UINT(0, webFieldDecode(sp(""), o, 4, URLD_LEGACY));
    TEST_ASSERT_EQUAL_UINT(0, o[0]);
    WebSpan nul = {NULL, 0};
    TEST_ASSERT_EQUAL_UINT(0, webFieldDecode(nul, o, 4, URLD_LEGACY));
    // cap 0
    TEST_ASSERT_EQUAL_UINT(0, webFieldDecode(sp(""), o, 0, URLD_LEGACY));
    TEST_ASSERT_EQUAL_UINT((size_t)-1, webFieldDecode(sp("a"), o, 0, URLD_LEGACY));
    TEST_ASSERT_EQUAL_UINT(0, webFieldDecode(sp("a"), o, 0, URLD_TRUNC));
    // policies: LEGACY '+' is a space, STRICT keeps '+', STRICT rejects %00, LEGACY drops it
    TEST_ASSERT_EQUAL_UINT(3, webFieldDecode(sp("a+b"), o, 7, URLD_LEGACY));
    TEST_ASSERT_EQUAL_STRING("a b", o);
    TEST_ASSERT_EQUAL_UINT(3, webFieldDecode(sp("a+b"), o, 7, URLD_STRICT));
    TEST_ASSERT_EQUAL_STRING("a+b", o);
    TEST_ASSERT_EQUAL_UINT((size_t)-1, webFieldDecode(sp("a%00b"), o, 7, URLD_STRICT));
    TEST_ASSERT_EQUAL_UINT(2, webFieldDecode(sp("a%00b"), o, 7, URLD_LEGACY));
    // TRUNC: cut at cap, never inside a UTF-8 sequence
    TEST_ASSERT_EQUAL_UINT(4, webFieldDecode(sp("abcdefg"), o, 4, URLD_TRUNC));
    TEST_ASSERT_EQUAL_STRING("abcd", o);
    TEST_ASSERT_EQUAL_UINT(2, webFieldDecode(sp("ab%C3%A4"), o, 3, URLD_TRUNC)); // 2-byte char would be cut: dropped
    TEST_ASSERT_EQUAL_STRING("ab", o);
    TEST_ASSERT_EQUAL_UINT(2, webFieldDecode(sp("ab%C3%A4"), o, 2, URLD_TRUNC));
    TEST_ASSERT_EQUAL_UINT(4, webFieldDecode(sp("ab%C3%A4"), o, 4, URLD_TRUNC)); // fits exactly
    TEST_ASSERT_EQUAL_UINT(2, webFieldDecode(sp("ab%E2%82%AC"), o, 4, URLD_TRUNC)); // 3-byte char cut at 4 -> before it
    TEST_ASSERT_EQUAL_STRING("ab", o);
    // long raw input: no temporary buffer, the cap alone decides
    std::string big(700, 'a');
    WebSpan b = {big.data(), (uint16_t)big.size()};
    char o2[16];
    o2[0] = 'x';
    TEST_ASSERT_EQUAL_UINT((size_t)-1, webFieldDecode(b, o2, 8, URLD_LEGACY));
    TEST_ASSERT_EQUAL_UINT(0, o2[0]); // no partial value left behind
    TEST_ASSERT_EQUAL_UINT(8, webFieldDecode(b, o2, 8, URLD_TRUNC));
    TEST_ASSERT_EQUAL_STRING("aaaaaaaa", o2);
    // long raw, short decoded (the old 640-byte raw cap is gone)
    std::string pc;
    for (int i = 0; i < 300; i++)
        pc += "%41";
    WebSpan p = {pc.data(), (uint16_t)pc.size()};
    char o3[301];
    TEST_ASSERT_EQUAL_UINT(300, webFieldDecode(p, o3, 300, URLD_LEGACY));
    TEST_ASSERT_EQUAL_UINT(0, strspn(o3, "A") != 300);
}

void test_until(void)
{
    WebSpan v;
    TEST_ASSERT_FALSE(webQueryUntil(sp(""), "tocall", "&message", &v));
    TEST_ASSERT_FALSE(webQueryUntil(sp("sendmessage&message=m"), "tocall", "&message", &v));
    TEST_ASSERT_TRUE(webQueryUntil(sp("sendmessage&tocall=A&message=hi"), "tocall", "&message", &v));
    TEST_ASSERT_EQUAL_STRING("A", str(v).c_str());
    // today's rule: ends at "&message", not at the next '&'
    TEST_ASSERT_TRUE(webQueryUntil(sp("sendmessage&tocall=A&x=1&message=hi"), "tocall", "&message", &v));
    TEST_ASSERT_EQUAL_STRING("A&x=1", str(v).c_str());
    TEST_ASSERT_TRUE(webQueryGet(sp("sendmessage&tocall=A&x=1&message=hi"), "tocall", &v));
    TEST_ASSERT_EQUAL_STRING("A", str(v).c_str()); // webQueryGet would cut earlier
    // stop absent: to the end
    TEST_ASSERT_TRUE(webQueryUntil(sp("tocall=A&x=1"), "tocall", "&message", &v));
    TEST_ASSERT_EQUAL_STRING("A&x=1", str(v).c_str());
    // stop is a prefix match, as indexOf("&message") is ("&messagex" ends it too)
    TEST_ASSERT_TRUE(webQueryUntil(sp("a&tocall=A&messagex=1&message=2"), "tocall", "&message", &v));
    TEST_ASSERT_EQUAL_STRING("A", str(v).c_str());
    // empty value, stop right behind the '='
    TEST_ASSERT_TRUE(webQueryUntil(sp("a&tocall=&message=2"), "tocall", "&message", &v));
    TEST_ASSERT_EQUAL_UINT(0, v.n);
    // stop BEFORE the key is not looked at (searched from the value start)
    TEST_ASSERT_TRUE(webQueryUntil(sp("a&message=m&tocall=B"), "tocall", "&message", &v));
    TEST_ASSERT_EQUAL_STRING("B", str(v).c_str());
    // NULL / empty stop: to the end; key longer than the literal bound never matches
    TEST_ASSERT_TRUE(webQueryUntil(sp("tocall=A&b=1"), "tocall", NULL, &v));
    TEST_ASSERT_EQUAL_STRING("A&b=1", str(v).c_str());
    TEST_ASSERT_TRUE(webQueryUntil(sp("tocall=A&b=1"), "tocall", "", &v));
    TEST_ASSERT_EQUAL_STRING("A&b=1", str(v).c_str());
    std::string lk(WEB_LIT_MAX + 1, 'k');
    std::string lq = lk + "=1";
    TEST_ASSERT_FALSE(webQueryGet(sp(lq.c_str()), lk.c_str(), &v));
}

// ---------- (2) fixed queries, as the handlers read them ----------
// kind 'P' (setparam / callfunction): webQueryFirst, a = name (cap 32), b = value (cap 200)
// kind 'S' (sendmessage): webQueryUntil("tocall", "&message"), a = tocall (cap 16); webQueryTail("message"), b = text (cap 152)
// kind 'N' (neighbours): webQueryGet("x"), a = value (cap 32), b unused
// "<over>" = the decoded field does not fit its cap
struct Row
{
    char kind;
    std::string query;
    bool ok;
    std::string a, b;
};

static std::string dec(WebSpan s, size_t cap)
{
    char o[256];
    return webFieldDecode(s, o, cap, URLD_LEGACY) == (size_t)-1 ? std::string("<over>") : std::string(o);
}

void test_table(void)
{
    const std::string x16(16, 'T'), x17(17, 'T'), v200(200, 'a'), v201(201, 'a');
    const Row rows[] = {
        {'P', "setcall=AB1CDE-12", true, "setcall", "AB1CDE-12"},
        {'P', "setcall", false, "", ""},        // no '='
        {'P', "", false, "", ""},               // empty query
        {'P', "=v", true, "", "v"},             // '=' first
        {'P', "a=", true, "a", ""},             // empty value
        {'P', "a=b=c", true, "a", "b=c"},       // '=' stays in the value
        {'P', "a=b&c=d", true, "a", "b&c=d"},   // '&' stays in the value
        {'P', "a=1&a=2", true, "a", "1&a=2"},   // repeated name
        {'P', "a=x%26y", true, "a", "x&y"},     // encoded '&'
        {'P', "a=x+y", true, "a", "x y"},       // '+'
        {'P', "a=%C3%A4", true, "a", "\xC3\xA4"},
        {'P', "a=%zz", true, "a", "%zz"},       // no escape: text
        {'P', "a=x%00y", true, "a", "xy"},      // %00 is dropped
        {'P', "a=" + v200, true, "a", v200},
        {'P', "a=" + v201, true, "a", "<over>"},
        {'S', "sendmessage&tocall=9999&message=hi%20there", true, "9999", "hi there"},
        {'S', "sendmessage&tocall=&message=hi", true, "", "hi"},
        {'S', "sendmessage&tocall=A&message=a&b=c", true, "A", "a&b=c"},       // '&' in the text
        {'S', "sendmessage&tocall=A&x=1&message=hi", true, "A&x=1", "hi"},     // tocall ends at "&message" only
        {'S', "sendmessage&message=m&tocall=B", true, "B", "m&tocall=B"},      // message before tocall
        {'S', "sendmessage&tocall=A&message=m&tocall=B", true, "A", "m&tocall=B"}, // doubled
        {'S', "sendmessage&message=m", false, "", ""},                         // no tocall
        {'S', "sendmessage&tocall=A", false, "", ""},                          // no message
        {'S', "sendmessage&tocall=A&messagefoo", false, "", ""},               // "&message" without '='
        {'S', "sendmessage&tocall=" + x16 + "&message=m", true, x16, "m"},
        {'S', "sendmessage&tocall=" + x17 + "&message=m", true, "<over>", "m"},
        {'N', "page=neighbours&x=64", true, "64", ""},
        {'N', "page=neighbours&y=1&x=128", true, "128", ""},
        {'N', "page=neighbours&x=", true, "", ""},
        {'N', "page=neighbours&xx=5", false, "", ""},
    };
    for (const Row &r : rows)
    {
        const WebSpan q = {r.query.data(), (uint16_t)r.query.size()};
        WebSpan k = {NULL, 0}, v = {NULL, 0};
        bool ok = false;
        std::string a, b;
        if (r.kind == 'P')
        {
            ok = webQueryFirst(q, &k, &v);
            if (ok)
                a = dec(k, 32), b = dec(v, 200);
        }
        else if (r.kind == 'S')
        {
            ok = webQueryUntil(q, "tocall", "&message", &k) && webQueryTail(q, "message", &v);
            if (ok)
                a = dec(k, 16), b = dec(v, 152);
        }
        else
        {
            ok = webQueryGet(q, "x", &v);
            if (ok)
                a = dec(v, 32);
        }
        TEST_ASSERT_EQUAL_INT_MESSAGE(r.ok, ok, r.query.c_str());
        TEST_ASSERT_EQUAL_STRING_MESSAGE(r.a.c_str(), a.c_str(), r.query.c_str());
        TEST_ASSERT_EQUAL_STRING_MESSAGE(r.b.c_str(), b.c_str(), r.query.c_str());
    }
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_first);
    RUN_TEST(test_get);
    RUN_TEST(test_tail);
    RUN_TEST(test_until);
    RUN_TEST(test_decode);
    RUN_TEST(test_table);
    return UNITY_END();
}
