// Reader of test/test_web_diff/cases.txt: the fixed web requests and their expected results. Used by test_web_diff
// (runs them and compares), test_web_query / test_web_request / test_web_route (use the request bytes).
//
//   # comment
//   answer <escaped bytes>      one line per distinct error answer (status 4xx / 5xx), full text
//   case <name>
//   req <escaped bytes>         \\ \r \n \t and \xNN, everything else printable ASCII as is
//   <profile> | <handler trace> | <status> | <error id> | <FNV-1a of the run record>     four rows, one per profile
#pragma once

#include <stdlib.h>
#include <string>
#include <vector>

#include "../../support/repo_file.h"

#define WEB_CASES_FILE "test/test_web_diff/cases.txt"
#define WEB_CASES_COUNT 129

struct WebCase
{
    std::string name;
    std::string req;               // raw request bytes
    std::vector<std::string> rows; // expected result rows, as written in the file
};

struct WebCaseFile
{
    std::string header;               // the leading comment lines, with their newlines
    std::vector<std::string> answers; // escaped error answers
    std::vector<WebCase> cases;
};

inline std::string webCaseUnescape(const std::string &s)
{
    std::string o;
    for (size_t i = 0; i < s.size(); i++)
    {
        if (s[i] != '\\')
        {
            o += s[i];
            continue;
        }
        const char c = i + 1 < s.size() ? s[++i] : '?';
        if (c == 'x' && i + 2 < s.size())
        {
            o += (char)strtoul(s.substr(i + 1, 2).c_str(), NULL, 16);
            i += 2;
        }
        else if (c == 'r')
            o += '\r';
        else if (c == 'n')
            o += '\n';
        else if (c == 't')
            o += '\t';
        else if (c == '\\')
            o += '\\';
        else
            TEST_FAIL_MESSAGE("cases.txt: unknown escape");
    }
    return o;
}

// fails the test when the file cannot be read or does not hold at least WEB_CASES_COUNT cases
inline WebCaseFile webCasesLoad()
{
    WebCaseFile f;
    const std::string text = repo_slurp(WEB_CASES_FILE);
    for (size_t i = 0; i < text.size();)
    {
        size_t nl = text.find('\n', i);
        if (nl == std::string::npos)
            nl = text.size();
        const std::string l = text.substr(i, nl - i);
        i = nl + 1;
        if (l.empty())
            continue;
        if (l[0] == '#')
            f.header += l + "\n";
        else if (l.compare(0, 7, "answer ") == 0)
            f.answers.push_back(l.substr(7));
        else if (l.compare(0, 5, "case ") == 0)
        {
            WebCase c;
            c.name = l.substr(5);
            f.cases.push_back(c);
        }
        else
        {
            TEST_ASSERT_TRUE_MESSAGE(!f.cases.empty(), "cases.txt: line before the first case");
            if (l.compare(0, 4, "req ") == 0)
                f.cases.back().req = webCaseUnescape(l.substr(4));
            else
                f.cases.back().rows.push_back(l);
        }
    }
    TEST_ASSERT_TRUE_MESSAGE(f.cases.size() >= WEB_CASES_COUNT, "cases.txt holds fewer cases than expected");
    return f;
}
