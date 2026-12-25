// Web server request path: fixed requests against recorded results.
//
//   pio test -e native_web_diff
//
// The unit under test is the working-tree request path, cut out by name (live/web_request_live.cpp, generated). After
// every edit of an extracted function of src/web_functions/ or src/url_decode.cpp regenerate it from the repository root:
//     python3 test/test_web_diff/live/extract_live.py
// test_live_copy_is_current goes red when an extracted segment of the source is no longer verbatim in the working tree.
//
// test_cases_match_the_record runs every request of cases.txt under every profile and compares handler calls, status,
// error id and a hash of the run record (every byte written, the close, the fake clock, the serial lines) with the rows
// there. The other tests state their expected values here.
#include <dirent.h>
#include <unity.h>

#include "fnv1a.h"
#include "msgstore_api.h" // MSGSTORE_SLOTS_MAX: the live unit defines its own copy (extract_live.py), pinned below
#include "web_io.h" // webStatusText (inline, pure); webSendFixedHead is tested through its live copy
#include "web_request.h" // WebHeadAcc: its heap block is watched by the allocator hooks below
#include "web_route.h" // reads no build macro: the feature mask is computed in web_functions.cpp

#include "../support/repo_file.h"
#include "../support/command_source.h"
#include "rig/web_cases.h"
#include "rig/web_rig.h"

#include <sanitizer/allocator_interface.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <set>
#include <string>
#include <vector>

static_assert(MSGSTORE_SLOTS_MAX == 50, "extract_live.py defines MSGSTORE_SLOTS_MAX 50 for the live unit: update it");

namespace web_live
{
void work_webpage_live(void);
struct LiveSrc // generated table in live/web_request_live.cpp: verbatim source text of every extracted segment
{
    const char *file;
    const char *what;
    const char *text;
};
extern const LiveSrc kLiveSrc[];
extern const unsigned long kLiveSrcCount;
extern String web_header; // the head String of the live unit: test_live_leaves_no_request_bytes reads its buffer
}

void setUp(void) {}
void tearDown(void) {}

static const WebProfile kProfiles[] = {
    {"open", "", "", false, false},
    {"password", "secret-pw", "", false, false},
    {"au-session+webhost", "", "node.example.org", true, false},
    {"password+session", "secret-pw", "", false, true},
};
static const size_t kProfileCount = sizeof(kProfiles) / sizeof(kProfiles[0]);

// ---------------------------------------------------------------------------------------------- the recorded cases

// one expected-result row: "<profile> | <handler trace> | <status> | <error id> | <hash of the run record>"
static std::string resultRow(const char *profile)
{
    const WebRigState &r = webRig();
    std::string trace;
    for (const std::string &t : r.trace)
        trace += (trace.empty() ? "" : " ; ") + webRigEsc(t);
    const std::string status = r.out.compare(0, 9, "HTTP/1.1 ") == 0 ? r.out.substr(9, 3) : "-";
    std::string err = "-";
    const size_t at = r.out.find("\"err\":\"");
    if (at != std::string::npos)
        err = r.out.substr(at + 7, r.out.find('"', at + 7) - at - 7);
    const std::string rec = webRigRecord();
    char h[16];
    snprintf(h, sizeof(h), "%08x", (unsigned)fnv1aBuf(FNV1A_INIT, rec.data(), rec.size()));
    return std::string(profile) + " | " + (trace.empty() ? "-" : trace) + " | " + status + " | " + err + " | " + h;
}

// WEB_DIFF_RECORD=1 rewrites the answer and result rows of cases.txt from today's code and then FAILS, so a recording
// run is never a verdict
static void test_cases_match_the_record(void)
{
    const WebCaseFile f = webCasesLoad();
    const char *env = getenv("WEB_DIFF_RECORD");
    const bool record = env != NULL && env[0] != 0;
    TEST_ASSERT_EQUAL_INT_MESSAGE(WEB_CASES_COUNT, (int)f.cases.size(), "a new case: raise WEB_CASES_COUNT (rig/web_cases.h)");
    const std::set<std::string> known(f.answers.begin(), f.answers.end());
    std::set<std::string> used;
    std::vector<std::string> answers; // in order of first appearance
    std::string cases;
    int bad = 0;
    static char first[1600];
    for (const WebCase &c : f.cases)
    {
        cases += "\ncase " + c.name + "\nreq " + webRigEsc(c.req) + "\n";
        if (!record)
            TEST_ASSERT_EQUAL_size_t_MESSAGE(kProfileCount, c.rows.size(), c.name.c_str());
        for (size_t p = 0; p < kProfileCount; p++)
        {
            webRigBegin(c.req, false, kProfiles[p]);
            web_live::work_webpage_live();
            const std::string row = resultRow(kProfiles[p].name);
            cases += row + "\n";
            const std::string &out = webRig().out;
            const std::string m = c.name + " [" + kProfiles[p].name + "]: " + webRigEsc(out.substr(0, 200));
            if (out.compare(0, 9, "HTTP/1.1 ") == 0)
            {
                const size_t nl = out.find('\n'); // the status line ends in CR LF, without a blank before it
                TEST_ASSERT_TRUE_MESSAGE(nl != std::string::npos && nl >= 2 && out[nl - 1] == '\r' && out[nl - 2] != ' ', m.c_str());
            }
            if (out.compare(0, 9, "HTTP/1.1 ") == 0 && (out[9] == '4' || out[9] == '5'))
            {
                const std::string a = webRigEsc(out);
                if (used.insert(a).second)
                    answers.push_back(a);
                if (!record && known.count(a) == 0 && bad++ == 0)
                    snprintf(first, sizeof(first), "%s [%s]: error answer not listed in cases.txt: %.900s", c.name.c_str(), kProfiles[p].name, a.c_str());
            }
            if (!record && row != c.rows[p] && bad++ == 0)
                snprintf(first, sizeof(first), "%s: want '%.700s' / got '%.700s'", c.name.c_str(), c.rows[p].c_str(), row.c_str());
        }
    }
    if (record)
    {
        std::string text = f.header;
        text += "\n";
        for (const std::string &a : answers)
            text += "answer " + a + "\n";
        text += cases;
        FILE *o = repo_fopen(WEB_CASES_FILE, "wb");
        TEST_ASSERT_NOT_NULL(o);
        TEST_ASSERT_EQUAL_size_t(text.size(), fwrite(text.data(), 1, text.size(), o));
        TEST_ASSERT_EQUAL_INT(0, fclose(o));
        TEST_FAIL_MESSAGE("WEB_DIFF_RECORD is set: cases.txt was rewritten, review the diff and run without it");
    }
    static char head[1700];
    snprintf(head, sizeof(head), "%d rows differ; first: %s", bad, first);
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, bad, head);
    TEST_ASSERT_EQUAL_size_t_MESSAGE(known.size(), used.size(), "cases.txt lists an error answer no case produces");
}

// ---------------------------------------------------------------------------------------------- tests

// staleness: the generated live copy must still match the source it was cut from. Every extracted segment is
// stored verbatim in web_live::kLiveSrc; it has to occur exactly once in its file of the working tree.
// kLiveSources names those files as literals in this suite, so tools/regression_select.py (which follows the
// string literals of a suite that reads files) runs native_web_diff when one of them changes.
static const char *const kLiveSources[] = {
    "src/web_functions/web_functions.cpp",
    "src/web_functions/web_rm_handlers.cpp",
    "src/web_functions/web_io.cpp",
    "src/web_functions/web_nodefunctioncalls.cpp",
    "src/web_functions/web_config.cpp",
    "src/url_decode.cpp",
};

static void test_live_copy_is_current(void)
{
    TEST_ASSERT_GREATER_THAN_UINT(10, web_live::kLiveSrcCount);
    for (unsigned long i = 0; i < web_live::kLiveSrcCount; i++)
    {
        const web_live::LiveSrc &l = web_live::kLiveSrc[i];
        bool listed = false;
        for (const char *s : kLiveSources)
            listed = listed || std::string(s) == l.file;
        TEST_ASSERT_TRUE_MESSAGE(listed, (std::string("live source not in kLiveSources: ") + l.file).c_str());
        const std::string file = repo_slurp(l.file);
        const std::string text = l.text;
        const std::string msg = std::string("stale live copy, regenerate with python3 test/test_web_diff/live/extract_live.py: ") + l.what;
        const size_t at = file.find(text);
        TEST_ASSERT_TRUE_MESSAGE(at != std::string::npos, msg.c_str());
        TEST_ASSERT_TRUE_MESSAGE(file.find(text, at + 1) == std::string::npos, msg.c_str());
    }
}

// decision (c) of web_route.h: the dispatcher wipes the request head (web_header) and the request line (wg_path) on EVERY
// exit after the head is complete (guard 403, AU-busy 503, asset, login, logout, dispatch). The rig String keeps the bytes of
// a shortened or destroyed String in its buffer like a real one (stubs/Arduino.h), so after every recorded request under every
// profile the live web_header buffer must hold nothing but the wipe byte, and no String may die holding the request line.
static void test_live_leaves_no_request_bytes(void)
{
    const WebCaseFile f = webCasesLoad();
    int bad = 0;
    size_t armed = 0;
    char first[400] = "";
    for (const WebCase &c : f.cases)
    {
        const std::string &n = c.name;
        const std::string &bytes = c.req;
        for (size_t p = 0; p < kProfileCount; p++)
        {
            webRigBegin(bytes, false, kProfiles[p]);
            web_live::web_header = String(); // an empty buffer: a leftover of an earlier request is not blamed on this one
            armed += webRigProbeArm(webRigRequestPath(webRig().in)) ? 1 : 0;
            web_live::work_webpage_live();
            webRigProbeDisarm();
            const std::string img = web_live::web_header.bufferImage();
            const size_t at = img.find_first_not_of(std::string("x\0", 2));
            const bool headLeak = at != std::string::npos;
            const bool lineLeak = webRigProbeLeaks() != 0;
            if ((headLeak || lineLeak) && bad++ == 0)
            {
                std::string m = n + " [" + kProfiles[p].name + "]:";
                if (headLeak)
                    m += " web_header buffer holds request bytes '" + webRigEsc(img.substr(at, 40)) + "';";
                if (lineLeak)
                    m += " a String died holding the request line (wg_path);";
                snprintf(first, sizeof(first), "%s", m.c_str());
            }
        }
    }
    char head[500];
    snprintf(head, sizeof(head), "%d of %zu runs leave request bytes behind; first: %s", bad, f.cases.size() * kProfileCount, first);
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, bad, head);
    TEST_ASSERT_GREATER_OR_EQUAL_size_t_MESSAGE(400, armed, "the request-line probe must have been armed for most runs");
}

// d787c11b held the request-head accumulator (WebHeadAcc, ~2.4 kB) in one heap block for the life of the server (-2.3 kB idle
// heap on the T-Beam). work_webpage() now allocates it per request and frees it on exit. The ASan allocator hooks count the
// blocks of exactly that size that are alive.
static long g_accLive = 0;
static long g_accEver = 0;
static long g_accDirty = 0; // blocks freed with a byte of the request (cookie, login line, head) still in them
extern "C" void __sanitizer_malloc_hook(const volatile void *, size_t size)
{
    if (size == sizeof(WebHeadAcc))
    {
        g_accLive++;
        g_accEver++;
    }
}
extern "C" void __sanitizer_free_hook(const volatile void *ptr)
{
    // the size of a freed block is not passed: ask the allocator
    if (ptr != NULL && __sanitizer_get_allocated_size(const_cast<void *>(ptr)) == sizeof(WebHeadAcc))
    {
        g_accLive--;
        const volatile unsigned char *b = (const volatile unsigned char *)ptr; // still readable: the hook runs before the free
        for (size_t i = 0; i < sizeof(WebHeadAcc); i++)
            if (b[i] != 0)
            {
                g_accDirty++;
                break;
            }
    }
}
// the live copy allocates through this one (declared by extract_live.py): one request can be made to find no heap
static bool g_accFailOnce = false;
namespace web_live
{
void *malloc(size_t n)
{
    if (g_accFailOnce && n == sizeof(WebHeadAcc))
    {
        g_accFailOnce = false;
        return NULL;
    }
    return ::malloc(n);
}
} // namespace web_live

static void test_live_holds_no_head_accumulator_between_requests(void)
{
    const WebCaseFile f = webCasesLoad();
    // the counters run from process start: an accumulator an earlier test left allocated counts too
    const long ever0 = g_accEver;
    int runs = 0;
    for (const WebCase &c : f.cases)
    {
        if (runs >= 40)
            break;
        const std::string &n = c.name;
        webRigBegin(c.req, false, kProfiles[0]);
        web_live::work_webpage_live();
        runs++;
        char m[160];
        snprintf(m, sizeof(m), "%s: %ld head accumulator block(s) still allocated after the request (WebHeadAcc held between requests)", n.c_str(), g_accLive);
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, (int)g_accLive, m);
    }
    // each request allocated its own (a second request works again)
    char m[120];
    snprintf(m, sizeof(m), "%d requests allocated the accumulator %ld times, expected once each", runs, g_accEver - ever0);
    TEST_ASSERT_EQUAL_INT_MESSAGE(runs, (int)(g_accEver - ever0), m);
    // every block of the whole run went back to the heap wiped (login line, "mcs=" cookie)
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, (int)g_accDirty, "accumulator freed with request bytes in it");
    // host builds keep a dead memset, the board compilers drop it: pin the volatile wipe in the source
    const std::string src = repo_slurp("src/web_functions/web_functions.cpp");
    TEST_ASSERT_TRUE_MESSAGE(src.find("rm_wipe(web_acc, sizeof(*web_acc));\n    free(web_acc);") != std::string::npos, "rm_wipe(web_acc) must stand right before free(web_acc)");
    TEST_ASSERT_TRUE_MESSAGE(src.find("memset(web_acc") == std::string::npos, "memset before free() is a dead store: use rm_wipe");
    TEST_ASSERT_GREATER_OR_EQUAL_INT(2, runs);
}

// no heap for the accumulator at request time: 503, the client is closed, the next request works
static void test_live_no_heap_for_the_head_answers_503(void)
{
    const std::string bytes = "GET /?page=info HTTP/1.1\r\nHost: n\r\n\r\n";
    webRigBegin(bytes, false, kProfiles[0]);
    g_accFailOnce = true;
    web_live::work_webpage_live();
    TEST_ASSERT_FALSE_MESSAGE(g_accFailOnce, "the accumulator allocation must have been refused");
    TEST_ASSERT_EQUAL_STRING("HTTP/1.1 503 ", webRig().out.substr(0, 13).c_str());
    TEST_ASSERT_TRUE(webRig().out.find("{\"ok\":false,\"err\":\"out of memory\"}") != std::string::npos);
    TEST_ASSERT_TRUE(webRig().stopped);
    webRigBegin(bytes, false, kProfiles[0]);
    web_live::work_webpage_live();
    TEST_ASSERT_EQUAL_STRING("HTTP/1.1 200 ", webRig().out.substr(0, 13).c_str());
    TEST_ASSERT_EQUAL_INT(0, (int)g_accLive);
}

// setparam / getparam read name and value from the parsed query: the value is everything after the first '=' (a
// further '&' stays), setparam without '=' answers 422 and calls no setter, a getparam name stops at the first '=' unless
// that is its first byte, the name is lower-cased and both are percent-decoded (LEGACY).
static void test_param_extraction(void)
{
    struct Case
    {
        const char *line;
        const char *trace;             // the handler call; NULL when refused
        const char *refused = nullptr; // 422 with this body, no setter call
    };
    static const Case cases[] = {
        {"GET /setparam/?atxt=a&b=c HTTP/1.1", "webSetup_setParam name='atxt' value='a&b=c'"},
        {"GET /setparam/?atxt=a%20b%22c HTTP/1.1", "webSetup_setParam name='atxt' value='a bc'"},
        {"GET /setparam/?ATxt=x=y HTTP/1.1", "webSetup_setParam name='atxt' value='x=y'"},
        {"GET /setparam/?atxt= HTTP/1.1", "webSetup_setParam name='atxt' value=''"},
        {"GET /setparam/?=x HTTP/1.1", "webSetup_setParam name='' value='x'"},
        {"GET /setparam/?webserver HTTP/1.1", nullptr, "{\"returncode\":1,\"webserver\":\"\"}"},
        {"GET /setparam/?WebServer%20x HTTP/1.1", nullptr, "{\"returncode\":1,\"webserver x\":\"\"}"},
        {"GET /setparam/? HTTP/1.1", nullptr, "{\"returncode\":1,\"\":\"\"}"},
        {"GET /setparam/ HTTP/1.1", nullptr, "{\"returncode\":1,\"\":\"\"}"},
        {"GET /getparam/?gateway HTTP/1.1", "webSetup_getParam name='gateway'"},
        {"GET /getparam/?Gateway=1&x=2 HTTP/1.1", "webSetup_getParam name='gateway'"},
        {"GET /getparam/?=x HTTP/1.1", "webSetup_getParam name='=x'"},
        {"GET /getparam/?a%20b HTTP/1.1", "webSetup_getParam name='a b'"},
        {"GET /getparam/ HTTP/1.1", "webSetup_getParam name='ram/'"},
    };
    for (const Case &c : cases)
    {
        webRigBegin(std::string(c.line) + "\r\nHost: 192.0.2.10\r\nX-MC: 1\r\n\r\n", false, kProfiles[0]);
        web_live::work_webpage_live();
        const std::string m = std::string(c.line) + ": " + webRigEsc(webRig().out.substr(0, 200));
        if (c.refused != nullptr)
        {
            for (const std::string &t : webRig().trace)
                TEST_ASSERT_TRUE_MESSAGE(t.find("webSetup_setParam") == std::string::npos, m.c_str());
            TEST_ASSERT_TRUE_MESSAGE(webRig().out.compare(0, 12, "HTTP/1.1 422") == 0, m.c_str());
            TEST_ASSERT_TRUE_MESSAGE(webRig().out.find(c.refused) != std::string::npos, m.c_str());
        }
        else
            TEST_ASSERT_EQUAL_STRING_MESSAGE(c.trace, webRig().trace.at(0).c_str(), m.c_str());
    }
    // a raw NUL ends the query text: no '=' left for setparam, the getparam name stops there
    const std::string nul(1, '\0');
    webRigBegin("GET /setparam/?atxt" + nul + "=x HTTP/1.1\r\nHost: 192.0.2.10\r\nX-MC: 1\r\n\r\n", false, kProfiles[0]);
    web_live::work_webpage_live();
    TEST_ASSERT_TRUE(webRig().out.compare(0, 12, "HTTP/1.1 422") == 0);
    TEST_ASSERT_TRUE(webRig().out.find("{\"returncode\":1,\"atxt\":\"\"}") != std::string::npos);
    webRigBegin("GET /getparam/?gate" + nul + "way=1 HTTP/1.1\r\nHost: 192.0.2.10\r\nX-MC: 1\r\n\r\n", false, kProfiles[0]);
    web_live::work_webpage_live();
    TEST_ASSERT_EQUAL_STRING("webSetup_getParam name='gate'", webRig().trace.at(0).c_str());
}

// the first trace line that starts with prefix
static std::string traceWithPrefix(const char *prefix)
{
    for (const std::string &t : webRig().trace)
        if (t.compare(0, strlen(prefix), prefix) == 0)
            return t;
    return "(none)";
}

static void checkCall(const std::string &req, const char *prefix, const char *want, const char *why)
{
    webRigBegin(req, false, kProfiles[0]);
    web_live::work_webpage_live();
    const std::string m = std::string(why) + ": " + webRigEsc(webRig().out.substr(0, 200));
    TEST_ASSERT_EQUAL_STRING_MESSAGE(want, traceWithPrefix(prefix).c_str(), m.c_str());
}

// call_function and send_message read name / parameter / tocall / message from the parsed query: '&' stays in the
// message, tocall ends at "&message" and is read by its name in either order, the message is cut to 150 bytes on a UTF-8
// boundary, a raw NUL ends the text, "HTTP/1.1" inside the query is plain text, header lines are never read, a mailbox
// slot is a strict number 0..MSGSTORE_SLOTS_MAX-1.
static void test_call_and_send_extraction(void)
{
    const std::string nul(1, '\0');
    const std::string hdr = "\r\nHost: 192.0.2.10\r\nX-MC: 1\r\n";
    const std::string tail = " HTTP/1.1" + hdr + "\r\n";
    struct Case
    {
        std::string line;
        std::string want;
    };
    const std::vector<Case> calls = {
        {"/callfunction/?sendpos", "webFunctionCall name='sendpos' param=''"},
        {"/callfunction/?a=b=c", "webFunctionCall name='a' param='b=c'"},
        {"/callfunction/?a=%20x%20", "webFunctionCall name='a' param=' x '"},
        {"/callfunction/?=x", "webFunctionCall name='=x' param=''"},
        {"/callfunction/?a" + nul + "=b", "webFunctionCall name='a' param=''"},
        {"/callfunction/?a=b&c=d", "webFunctionCall name='a' param='b&c=d'"},
        {"/callfunction/", "webFunctionCall name='ion/' param=''"},
    };
    for (const Case &c : calls)
        checkCall("GET " + c.line + tail, "webFunctionCall", c.want.c_str(), c.line.c_str());
    std::string long_msg = std::string(142, 'a') + "%C3%A4bb"; // the 2-byte char starts at byte 149 of ":{9999}" + text: cut before it
    const std::vector<Case> sends = {
        {"/?sendmessage&tocall=9999&message=hi%20there", "sendMessage len=15 text=':{9999}hi there'"},
        {"/?sendmessage&tocall=ab&messagex=1&message=hi", "sendMessage len=7 text=':{AB}hi'"},
        {"/?sendmessage&tocall=9999&message=", "(none)"},
        {"/?sendmessage&tocall=9999&message=%20%20", "(none)"},
        {"/?sendmessage&tocall=9999&message=a&b=c", "sendMessage len=12 text=':{9999}a&b=c'"},
        {"/?sendmessage&tocall=9999&message=ab" + nul + "cd", "sendMessage len=9 text=':{9999}ab'"},
        {"/?sendmessage&tocall=&message=hi", "sendMessage len=3 text=':hi'"},
        {"/?sendmessage&message=x", "(none)"},
        {"/?sendmessage&tocall=9999&message=" + long_msg, "sendMessage len=149 text=':{9999}" + std::string(142, 'a') + "'"},
    };
    for (const Case &c : sends)
        checkCall("GET " + c.line + tail, "sendMessage", c.want.c_str(), c.line.substr(0, 80).c_str());
    webRigBegin("GET /?sendmessage&message=x" + tail, false, kProfiles[0]);
    web_live::work_webpage_live();
    TEST_ASSERT_TRUE(webRig().out.find("sendmessage failed") != std::string::npos);

    checkCall("GET /?sendmessage&tocall=X HTTP/1.1" + hdr + "Referer: http://192.0.2.10/?&message=hi\r\n\r\n",
              "sendMessage", "(none)", "&message= in a Referer is not read");
    checkCall("GET /callfunction/?aHTTP/1.1=b HTTP/1.1" + hdr + "\r\n", "webFunctionCall",
                           "webFunctionCall name='aHTTP/1.1' param='b'", "B3 HTTP/1.1 in the query");
    checkCall("GET /callfunction/?a=b\t" + nul + "x HTTP/1.1" + hdr + "\r\n", "webFunctionCall",
                           "webFunctionCall name='a' param='b'", "NUL after a tab");
    checkCall("GET /?sendmessage&message=m&tocall=9999 HTTP/1.1" + hdr + "\r\n", "sendMessage",
                           "sendMessage len=20 text=':{9999}m&tocall=9999'",
                           "B11 reversed order");
    checkCall("GET /?sendmessage&message=a&tocall=ab&message=b HTTP/1.1" + hdr + "\r\n", "sendMessage",
                           "sendMessage len=26 text=':{AB}a&tocall=ab&message=b'",
                           "B11 reversed order, a second &message");
    checkCall("GET /?sendmessage&message=m&tocall= HTTP/1.1" + hdr + "\r\n", "sendMessage",
                           "sendMessage len=10 text=':m&tocall='",
                           "B11 reversed order, empty tocall");
    checkCall("GET /callfunction/?mboxpurge=abc HTTP/1.1" + hdr + "\r\n", "msgstorePurge", "(none)", "B5 mboxpurge=abc");
    checkCall("GET /callfunction/?mboxpurge= HTTP/1.1" + hdr + "\r\n", "msgstorePurge", "(none)", "B5 mboxpurge=");
    checkCall("GET /callfunction/?mboxdeliver=3x HTTP/1.1" + hdr + "\r\n", "msgstoreDeliverNow", "(none)", "B5 mboxdeliver=3x");
    checkCall("GET /callfunction/?mboxpurge=50 HTTP/1.1" + hdr + "\r\n", "msgstorePurge", "(none)", "B5 mboxpurge out of range");
    checkCall("GET /callfunction/?mboxpurge=%2049%20" + tail, "msgstorePurge", "msgstorePurge slot=49", "trimmed, last slot");
}

// IDEE-08: an expired firmware does not send from the web page; the answer says so and sendMessage() is not called.
extern bool webRigFwExpired;
static void test_send_message_expired(void)
{
    const char *const tail = " HTTP/1.1\r\nHost: 192.0.2.10\r\nX-MC: 1\r\n\r\n";
    const std::string req = std::string("GET /?sendmessage&tocall=9999&message=hi") + tail;
    webRigFwExpired = true;
    webRigBegin(req, false, kProfiles[0]);
    web_live::work_webpage_live();
    webRigFwExpired = false;
    TEST_ASSERT_TRUE_MESSAGE(webRig().out.find("sendmessage expired") != std::string::npos, webRigEsc(webRig().out).c_str());
    TEST_ASSERT_EQUAL_STRING("(none)", traceWithPrefix("sendMessage").c_str());
    // empty message while expired: unchanged (ok, nothing sent)
    webRigFwExpired = true;
    webRigBegin(std::string("GET /?sendmessage&tocall=9999&message=") + tail, false, kProfiles[0]);
    web_live::work_webpage_live();
    webRigFwExpired = false;
    TEST_ASSERT_TRUE(webRig().out.find("sendmessage expired") == std::string::npos);
    TEST_ASSERT_TRUE(webRig().out.find("sendmessage ok") != std::string::npos);
    // not expired: sent once, ok
    webRigBegin(req, false, kProfiles[0]);
    web_live::work_webpage_live();
    TEST_ASSERT_TRUE(webRig().out.find("sendmessage ok") != std::string::npos);
    int calls = 0;
    for (const std::string &x : webRig().trace)
        if (x.compare(0, 11, "sendMessage") == 0)
            calls++;
    TEST_ASSERT_EQUAL(1, calls);
}

// OTA-BTN-01 (D1): a refused otaupdate answers HTTP 422 {"otaupdate":"failed","why":"<reason>"} (key order fixed, the
// web page follows it); every other failing function keeps {"<name>":"failed"} without "why"; a success is unchanged.
extern const char *webRigOtaRefuseWhy;
static void test_otaupdate_refusal_reports_why(void)
{
    const char *const tail = " HTTP/1.1\r\nHost: 192.0.2.10\r\nX-MC: 1\r\n\r\n";
    const char *const whys[] = {"dio", "nopart", "bootset"};
    for (const char *w : whys)
    {
        webRigOtaRefuseWhy = w;
        webRigBegin(std::string("GET /callfunction/?otaupdate") + tail, false, kProfiles[0]);
        web_live::work_webpage_live();
        webRigOtaRefuseWhy = nullptr;
        const std::string out = webRig().out;
        const std::string want = std::string("{\"otaupdate\":\"failed\",\"why\":\"") + w + "\"}";
        TEST_ASSERT_TRUE_MESSAGE(out.find(want) != std::string::npos, webRigEsc(out).c_str());
        TEST_ASSERT_TRUE_MESSAGE(out.compare(0, 12, "HTTP/1.1 422") == 0, webRigEsc(out.substr(0, 40)).c_str());
    }
    // another failing function: no "why"
    webRigBegin(std::string("GET /callfunction/?nosuchfunction") + tail, false, kProfiles[0]);
    web_live::work_webpage_live();
    TEST_ASSERT_TRUE(webRig().out.find("{\"nosuchfunction\":\"failed\"}") != std::string::npos);
    TEST_ASSERT_TRUE(webRig().out.find("\"why\"") == std::string::npos);
    // success: unchanged
    webRigBegin(std::string("GET /callfunction/?otaupdate") + tail, false, kProfiles[0]);
    web_live::work_webpage_live();
    TEST_ASSERT_TRUE(webRig().out.find("{\"otaupdate\":\"ok\"}") != std::string::npos);
    TEST_ASSERT_TRUE(webRig().out.find("\"why\"") == std::string::npos);
}

// OTA-BTN-01 source pins: the production webFunctionCall sets FAIL explicitly and passes the reason of
// auRebootToSafeboot(); the two refusal paths that printed nothing now print "[ERR];safeboot;<why>".
static void test_otaupdate_why_source_pins(void)
{
    const std::string nf = repo_slurp("src/web_functions/web_nodefunctioncalls.cpp");
    const size_t o = nf.find("\"otaupdate\"");
    TEST_ASSERT_TRUE(o != std::string::npos);
    const std::string blk = nf.substr(o, 700);
    TEST_ASSERT_TRUE(blk.find("--ota-update") != std::string::npos);
    TEST_ASSERT_TRUE(blk.find("returnCode = WF_RETURNCODE_FAIL") != std::string::npos);
    TEST_ASSERT_TRUE(blk.find("auSafebootRefuseWhy()") != std::string::npos);
    const std::string cf = command_source();
    for (const char *s : {"s_auSafebootWhy = \"dio\"", "s_auSafebootWhy = \"nopart\"", "s_auSafebootWhy = \"bootset\"",
                          "[ERR];safeboot;nopart", "[ERR];safeboot;bootset", "[ERR];safeboot;bootloader_dio"})
        TEST_ASSERT_TRUE_MESSAGE(cf.find(s) != std::string::npos, s);
}

// B7 (step 5b): setparam refuses a decoded value that contains "--" (also as the splitter sees it after the look-alike dash
// fold) or starts with "&&" (every name except manualcommand), and any decoded value over 200 bytes (manualcommand too);
// 422 {"returncode":1,"<name>":""}, no setter call. "Starts with" is judged on the decoded value as is (no trim); "&&" in
// the middle is allowed (commandAction splits on "--" only).
static void test_b7_value_verdicts(void)
{
    struct Case
    {
        std::string line; // request target after /setparam/?
        const char *name;
        bool refused;
    };
    const std::string v200(200, 'x'), v201(201, 'x');
    const std::vector<Case> cases = {
        {"atxt=a--b", "atxt", false},
        {"atxt=a%20--%20b", "atxt", false},
        {"atxt=--", "atxt", false},
        {"atxt=a--", "atxt", false},
        {"setpwd=my--secret", "setpwd", false},
        {"atxt=a%20--b", "atxt", true}, // CMD-SPLIT-01: a blank, "--" and a letter start a second command
        {"atxt=a%09--b", "atxt", false}, // the decoder drops the tab: a--b
        {"atxt=--b", "atxt", true},
        {"atxt=%26%26x", "atxt", true},
        {"atxt=&&x", "atxt", true},
        {"atxt=a&&b", "atxt", false},
        {"atxt=a%20%26%26%20b", "atxt", false},
        {"atxt=%20&&x", "atxt", false},
        {"atxt=a-b", "atxt", false},
        {"atxt=a%20%E2%80%94x", "atxt", true}, // em dash after a blank, lower-case letter: commandAction folds it to "--"
        {"atxt=a%20%E2%80%94%20b", "atxt", false}, // not followed by a letter: stays a dash
        // the setters trim (tz) and lower-case (webhost) before they build the line: the check sees the value after both
        // (advisor B7: without that, "--webhost \u2014update install" folded to a second command)
        {"webhost=%E2%80%94UPDATE%20install", "webhost", true},
        {"tz=%0D%E2%80%94reboot", "tz", true},
        {"atxt=a%20%E2%80%94X", "atxt", true},
        {"setcall=--setcall%20x", "setcall", true},
        {"manualcommand=--info", "manualcommand", false},
        {"manualcommand=&&info", "manualcommand", false},
        {"manualcommand=--info%20--save", "manualcommand", false},
        {"atxt=" + v200, "atxt", false},
        {"atxt=" + v201, "atxt", true},
        {"manualcommand=" + v200, "manualcommand", false},
        {"manualcommand=" + v201, "manualcommand", true},
        {"atxt=" + std::string(67, 'a') + "%20%20%20" + std::string(130, 'b'), "atxt", false}, // 200 decoded bytes from a longer encoded text
    };
    for (const Case &c : cases)
    {
        const std::string req = "GET /setparam/?" + c.line + " HTTP/1.1\r\nHost: 192.0.2.10\r\nX-MC: 1\r\n\r\n";
        const std::string m = std::string(c.refused ? "refused: " : "accepted: ") + c.line.substr(0, 60);
        webRigBegin(req, false, kProfiles[0]);
        web_live::work_webpage_live();
        const WebRigState &r = webRig();
        const std::string why = m + ": " + webRigEsc(r.out.substr(0, 160));
        if (c.refused)
        {
            for (const std::string &t : r.trace)
                TEST_ASSERT_TRUE_MESSAGE(t.find("webSetup_setParam") == std::string::npos, why.c_str());
            TEST_ASSERT_TRUE_MESSAGE(r.out.compare(0, 12, "HTTP/1.1 422") == 0, why.c_str());
            TEST_ASSERT_TRUE_MESSAGE(r.out.find(std::string("{\"returncode\":1,\"") + c.name + "\":\"\"}") != std::string::npos, why.c_str());
        }
        else
            TEST_ASSERT_TRUE_MESSAGE(r.trace.at(0).find("webSetup_setParam name='") == 0, why.c_str());
    }
}

// B6 past the window: the parser judges only the 1023-byte window, the accumulator every finished head line. A bad
// Content-Length after the window is a 400 too (web_request.h D-4: B6 acts on the accumulator's judgement); no case of cases.txt
// has this shape, so the requests are built here.
static void test_b6_content_length_past_the_window(void)
{
    const WebProfile &open = kProfiles[0];
    const std::string pad = std::string("X-Pad-A: ") + std::string(500, 'a') + "\r\nX-Pad-B: " + std::string(500, 'b') + "\r\n";
    const std::string reqs[2] = {
        "POST /rmsend HTTP/1.1\r\nHost: 192.0.2.10\r\nX-MC: 1\r\n" + pad + "Content-Length: 12abc\r\n\r\nhello world!",
        "POST /rmsend HTTP/1.1\r\nHost: 192.0.2.10\r\nX-MC: 1\r\nContent-Length: 5\r\n" + pad + "Content-Length: 900\r\n\r\nhello",
    };
    for (const std::string &req : reqs)
    {
        TEST_ASSERT_TRUE(req.find("\r\n\r\n") > 1023); // the second Content-Length line lies past the window
        webRigBegin(req, false, open);
        web_live::work_webpage_live();
        const std::string out = webRig().out;
        std::string ltr;
        for (const auto &t : webRig().trace)
            ltr += t + " | ";
        const std::string lm = "live: " + webRigEsc(out.substr(0, 120)) + " trace: " + ltr;
        TEST_ASSERT_TRUE_MESSAGE(out.compare(0, 13, "HTTP/1.1 400 ") == 0, lm.c_str());
        TEST_ASSERT_TRUE(out.find("{\"ok\":false,\"err\":\"bad request\"}") != std::string::npos);
        TEST_ASSERT_TRUE(webRig().trace.empty() || webRig().trace.at(0).find("content_length=") == std::string::npos);
    }
}

// B10 body: a body that stalls (Content-Length larger than the bytes sent, the peer stays connected) makes the live readers
// return WB_SHORT / "short" (the real handlers answer 408 for it: sub_config_upload, rmAnswer, sub_rm_send; the rig's handlers
// are stubs, so only the reader result is visible here) and the reader fed the watchdog while it waited
static void test_b10_stalled_bodies_read_short_and_feed_the_watchdog(void)
{
    const WebProfile &open = kProfiles[0];
    const char *const head = "Host: 192.0.2.10\r\nX-MC: 1\r\n";
    webRigBegin(std::string("POST /rmsend HTTP/1.1\r\n") + head + "Content-Length: 20\r\n\r\nhello", false, open);
    web_live::work_webpage_live();
    TEST_ASSERT_TRUE(webRig().trace.at(0).find("content_length=20 err=short body='hello'") != std::string::npos);
    const int rmStallFeeds = webRig().wdtFeeds;
    TEST_ASSERT_TRUE(webRig().now - WEB_RIG_T0 >= 2000);

    webRigBegin(std::string("POST /config HTTP/1.1\r\n") + head + "Content-Length: 40\r\n\r\n{\"a\":1}", false, open);
    web_live::work_webpage_live();
    {
        std::string tr;
        for (const auto &t : webRig().trace)
            tr += t + " | ";
        TEST_ASSERT_TRUE_MESSAGE(tr.find("sub_config_upload content_length=40 rc=-3 data=''") != std::string::npos, tr.c_str());
    }
    const int cfgStallFeeds = webRig().wdtFeeds;
    webRigBegin(std::string("POST /config HTTP/1.1\r\n") + head + "Content-Length: 7\r\n\r\n{\"a\":1}", false, open);
    web_live::work_webpage_live();
    // the head loop feeds once per pass as well (~1 per head byte): only the body reader's ~2000 idle polls (1 fake ms
    // each, one feed per pass) explain a margin of 1000 over the same head with a complete body
    TEST_ASSERT_TRUE_MESSAGE(cfgStallFeeds >= webRig().wdtFeeds + 1000, ("config: stalled " + std::to_string(cfgStallFeeds) + ", complete " + std::to_string(webRig().wdtFeeds)).c_str());

    // a body that is complete reads as before, the feed does not change the result
    webRigBegin(std::string("POST /rmsend HTTP/1.1\r\n") + head + "Content-Length: 5\r\n\r\nhello", false, open);
    web_live::work_webpage_live();
    TEST_ASSERT_TRUE(webRig().trace.at(0).find("content_length=5 err=(none) body='hello'") != std::string::npos);
    TEST_ASSERT_TRUE_MESSAGE(rmStallFeeds >= webRig().wdtFeeds + 1000, ("rmsend: stalled " + std::to_string(rmStallFeeds) + ", complete " + std::to_string(webRig().wdtFeeds)).c_str());
}

// B10 head: a connection that sent no byte (browser preconnect) is closed without an answer; one that sent a single byte and
// then nothing gets the 408
static void test_b10_head_stalls_answer_408_and_a_silent_connection_stays_silent(void)
{
    const WebProfile &open = kProfiles[0];
    webRigBegin("", false, open);
    web_live::work_webpage_live();
    TEST_ASSERT_TRUE(webRig().out.empty());
    TEST_ASSERT_EQUAL_INT(0, webRig().stopCalls);
    TEST_ASSERT_TRUE(webRig().wdtFeeds > 0);

    webRigBegin("G", false, open);
    web_live::work_webpage_live();
    TEST_ASSERT_TRUE(webRig().out.find("HTTP/1.1 408 Request Timeout") == 0);
    TEST_ASSERT_EQUAL_INT(1, webRig().stopCalls);
}


// ---- the one fixed-length head writer -------------------------------------------------------------------------
namespace web_live
{
void webSendFixedHead_live(uint16_t status, const char *type, size_t len, const char *extra, const char *cache);
}

static std::string fixedHead(uint16_t st, const char *type, size_t len, const char *extra, const char *cache)
{
    webRigBegin("", false, kProfiles[0]);
    web_live::webSendFixedHead_live(st, type, len, extra, cache);
    return webRig().out;
}

static void test_status_text_table(void)
{
    struct { uint16_t c; const char *t; } k[] = {
        {200, "OK"}, {400, "Bad Request"}, {401, "Unauthorized"}, {403, "Forbidden"}, {404, "Not Found"},
        {405, "Method Not Allowed"}, {408, "Request Timeout"}, {422, "Unprocessable Entity"},
        {431, "Request Header Fields Too Large"}, {500, "Internal Server Error"}, {503, "Service Unavailable"},
        {418, "Unknown"}, {0, "Unknown"}};
    for (const auto &r : k)
        TEST_ASSERT_EQUAL_STRING(r.t, webStatusText(r.c));
}

// each call site's arguments and the bytes they give
static void test_fixed_head_bytes(void)
{
    // 1 deliver_web_asset
    TEST_ASSERT_EQUAL_STRING("HTTP/1.1 200 OK\r\nContent-type:text/css\r\nContent-Encoding: gzip\r\nContent-Length: 123\r\n"
                             "Cache-Control: public, max-age=31536000, immutable\r\nConnection: close\r\n\r\n",
                             fixedHead(200, "text/css", 123, "Content-Encoding: gzip\r\n", "public, max-age=31536000, immutable").c_str());
    // 2 sub_screen_rgb565 (T-Deck INSTRUMENT only)
    TEST_ASSERT_EQUAL_STRING("HTTP/1.1 503 Service Unavailable\r\nRetry-After: 1\r\nContent-Length: 0\r\nConnection: close\r\n\r\n",
                             fixedHead(503, NULL, 0, "Retry-After: 1\r\n", NULL).c_str());
    TEST_ASSERT_EQUAL_STRING("HTTP/1.1 200 OK\r\nContent-type:application/octet-stream\r\nX-Screen-Format: rgb565be\r\nContent-Length: 153600\r\n"
                             "Cache-Control: no-store\r\nConnection: close\r\n\r\n",
                             fixedHead(200, "application/octet-stream", 153600, "X-Screen-Format: rgb565be\r\n", "no-store").c_str());
    // 3 no-heap 503 of work_webpage
    TEST_ASSERT_EQUAL_STRING("HTTP/1.1 503 Service Unavailable\r\nContent-Type: application/json\r\nContent-Length: 34\r\nConnection: close\r\n\r\n",
                             fixedHead(503, NULL, 34, "Content-Type: application/json\r\n", NULL).c_str());
    // 4 AU busy 503
    TEST_ASSERT_EQUAL_STRING("HTTP/1.1 503 Service Unavailable\r\nRetry-After: 10\r\nContent-Type: application/json\r\nContent-Length: 7\r\nConnection: close\r\n\r\n",
                             fixedHead(503, NULL, 7, "Retry-After: 10\r\nContent-Type: application/json\r\n", NULL).c_str());
    // 5 sub_screen_oled
    TEST_ASSERT_EQUAL_STRING("HTTP/1.1 503 Service Unavailable\r\nContent-type:text/plain\r\nX-Reason: display-off\r\nContent-Length: 11\r\n"
                             "Cache-Control: no-store\r\nConnection: close\r\n\r\n",
                             fixedHead(503, "text/plain", 11, "X-Reason: display-off\r\n", "no-store").c_str());
    TEST_ASSERT_EQUAL_STRING("HTTP/1.1 200 OK\r\nContent-type:application/octet-stream\r\nX-Screen-Format: oled1-128x64\r\nContent-Length: 1024\r\n"
                             "Cache-Control: no-store\r\nConnection: close\r\n\r\n",
                             fixedHead(200, "application/octet-stream", 1024, "X-Screen-Format: oled1-128x64\r\n", "no-store").c_str());
    // 6 sub_config_download: CR LF throughout and Cache-Control before Connection
    TEST_ASSERT_EQUAL_STRING("HTTP/1.1 200 OK\r\nContent-type:application/json\r\nContent-Disposition: attachment; filename=\"meshcom-DK5EN-1.json\"\r\n"
                             "Pragma: no-cache\r\nExpires: 0\r\nContent-Length: 900\r\nCache-Control: no-cache, no-store, must-revalidate\r\n"
                             "Connection: close\r\n\r\n",
                             fixedHead(200, "application/json", 900,
                                       "Content-Disposition: attachment; filename=\"meshcom-DK5EN-1.json\"\r\nPragma: no-cache\r\nExpires: 0\r\n",
                                       "no-cache, no-store, must-revalidate").c_str());
}

// no hand-built response head is left in src/web_functions/: every .cpp/.h there is scanned (listed from the directory, so
// a new or renamed file is covered); the only "HTTP/1.1 " literals are the writer (web_io.cpp) and send_http_header's
// format string; the 8 heads call webSendFixedHead
static void test_no_hand_built_response_heads(void)
{
    std::vector<std::string> files;
    DIR *d = opendir(repo_path("src/web_functions").c_str());
    TEST_ASSERT_NOT_NULL_MESSAGE(d, "src/web_functions/ cannot be listed");
    for (struct dirent *e; (e = readdir(d)) != NULL;)
    {
        const std::string f = e->d_name;
        const size_t dot = f.rfind('.');
        if (dot != std::string::npos && (f.substr(dot) == ".cpp" || f.substr(dot) == ".h"))
            files.push_back(f);
    }
    closedir(d);
    TEST_ASSERT_TRUE_MESSAGE(files.size() >= 30, ("only " + std::to_string(files.size()) + " sources listed in src/web_functions/").c_str());
    int wfLiterals = -1;
    for (const std::string &f : files)
    {
        const std::string rel = "src/web_functions/" + f;
        const std::string src = repo_slurp(rel.c_str()); // fails the test when a listed file cannot be read
        size_t at = 0;
        int n = 0;
        while ((at = src.find("\"HTTP/1.1 ", at)) != std::string::npos)
        {
            const std::string line = src.substr(at, src.find('\n', at) - at);
            const bool ok = f == "web_io.cpp" || (f == "web_functions.cpp" && line.find("\"HTTP/1.1 %u %s\\r\\n\"") == 0);
            TEST_ASSERT_TRUE_MESSAGE(ok, (rel + ": hand-built response head: " + line).c_str());
            n++;
            at++;
        }
        if (f == "web_functions.cpp")
            wfLiterals = n;
    }
    TEST_ASSERT_EQUAL_INT_MESSAGE(1, wfLiterals, "web_functions.cpp: only send_http_header's format string");
    const std::string wf = repo_slurp("src/web_functions/web_functions.cpp");
    const std::string os = repo_slurp("src/web_functions/web_oled_shot.cpp");
    const std::string wc = repo_slurp("src/web_functions/web_config.cpp"); // 9g: the config download head moved here
    auto count = [](const std::string &s, const char *needle) {
        int n = 0;
        for (size_t at = 0; (at = s.find(needle, at)) != std::string::npos; at++)
            n++;
        return n;
    };
    TEST_ASSERT_EQUAL_INT_MESSAGE(8, count(wf, "webSendFixedHead(") + count(os, "webSendFixedHead(") + count(wc, "webSendFixedHead("), "all 8 heads (asset, rgb565 x2, no-heap, AU busy, oled x2, config download) call webSendFixedHead");
    TEST_ASSERT_EQUAL_INT(5, count(wf, "webSendFixedHead("));
    TEST_ASSERT_EQUAL_INT(1, count(wc, "webSendFixedHead("));
    TEST_ASSERT_EQUAL_INT(2, count(os, "webSendFixedHead("));
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, count(wf, "Content-Length: "), "web_functions.cpp prints no Content-Length itself");
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, count(wc, "Content-Length: "), "web_config.cpp prints no Content-Length itself");
}


// every route of the table is built under the macros of this build (ESP32, ENABLE_MSGSTORE, OLED_SHOT_WEB), except the
// T-Deck bench screenshot (INSTRUMENT_ENABLED and BOARD_T_DECK, which the rig does not model): the router the rig
// runs can reach every other handler, so a build flag lost from the env cannot hide a route
static void test_every_route_is_built_in_the_rig_build(void)
{
    for (uint8_t r = 0; r < WR_COUNT; r++)
    {
        TEST_ASSERT_TRUE_MESSAGE(webRouteBuiltFor(r, true, true, true, true), "all features on: every route is built");
    }
}

// the config buffer cap used by the stubs is the one of the source
static void test_config_json_max_is_the_source_value(void)
{
    const std::string h = repo_slurp("src/config_json.h");
    TEST_ASSERT_TRUE_MESSAGE(h.find("CONFIG_JSON_MAX 6144") != std::string::npos, "CONFIG_JSON_MAX changed: update -D CONFIG_JSON_MAX in the env");
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_config_json_max_is_the_source_value);
    RUN_TEST(test_status_text_table);
    RUN_TEST(test_fixed_head_bytes);
    RUN_TEST(test_no_hand_built_response_heads);
    RUN_TEST(test_cases_match_the_record);
    RUN_TEST(test_param_extraction);
    RUN_TEST(test_call_and_send_extraction);
    RUN_TEST(test_send_message_expired);
    RUN_TEST(test_otaupdate_refusal_reports_why);
    RUN_TEST(test_otaupdate_why_source_pins);
    RUN_TEST(test_b7_value_verdicts);
    RUN_TEST(test_b10_stalled_bodies_read_short_and_feed_the_watchdog);
    RUN_TEST(test_b10_head_stalls_answer_408_and_a_silent_connection_stays_silent);
    RUN_TEST(test_b6_content_length_past_the_window);
    RUN_TEST(test_live_leaves_no_request_bytes);
    RUN_TEST(test_live_holds_no_head_accumulator_between_requests);
    RUN_TEST(test_live_no_heap_for_the_head_answers_503);
    RUN_TEST(test_live_copy_is_current);
    RUN_TEST(test_every_route_is_built_in_the_rig_build);
    return UNITY_END();
}
