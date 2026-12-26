// Source pins: checks on the text of a function the host suites cannot link.
#ifndef TEST_SUPPORT_SRC_PIN_H
#define TEST_SUPPORT_SRC_PIN_H

#include <string>
#include <unity.h>

// Text from `sig` to the closing brace in column 0; fails the test when the function is not there.
static inline std::string src_fn_body(const std::string &src, const char *sig)
{
    const size_t a = src.find(sig);
    TEST_ASSERT_TRUE_MESSAGE(a != std::string::npos, sig);
    const size_t b = src.find("\n}\n", a);
    TEST_ASSERT_TRUE_MESSAGE(b != std::string::npos, "function end");
    return src.substr(a, b - a);
}

// The text without comments, so that a comment can neither satisfy nor break a pin. Does not know string literals:
// "//" inside a string is cut too.
static inline std::string src_strip_comments(const std::string &s)
{
    std::string out;
    for (size_t i = 0; i < s.size();)
    {
        if (s.compare(i, 2, "//") == 0)
        {
            while (i < s.size() && s[i] != '\n')
                i++;
        }
        else if (s.compare(i, 2, "/*") == 0)
        {
            const size_t e = s.find("*/", i + 2);
            i = (e == std::string::npos) ? s.size() : e + 2;
        }
        else
            out += s[i++];
    }
    return out;
}

static inline bool src_has(const std::string &s, const char *needle) { return s.find(needle) != std::string::npos; }

static inline int src_count(const std::string &s, const char *needle)
{
    int n = 0;
    for (size_t p = s.find(needle); p != std::string::npos; p = s.find(needle, p + 1))
        n++;
    return n;
}

// every needle is there, in this order
static inline bool src_in_order(const std::string &s, const char *const *needles, int count)
{
    size_t p = 0;
    for (int i = 0; i < count; i++)
    {
        p = s.find(needles[i], p);
        if (p == std::string::npos)
            return false;
        p++;
    }
    return true;
}

#endif
