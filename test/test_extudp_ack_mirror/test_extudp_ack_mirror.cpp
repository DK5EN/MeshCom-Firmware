// EXTUDP-STATUS-01 (BULK-PR-01 N2): source pins on the phone-status sites.
// Every place that builds a BLE ack/status frame (buildAckPhoneFrame) must hand the
// same status to the EXTUDP peer: the first externAckMirror() (deferred ring) or
// queueExternAck() (direct, loop task only) after it must carry the status, via and ring
// of plan table 3.1 / 4.2 (table per site below). And OnRxDone() (LoRa task) must never
// send on the EXTUDP socket directly.
//
// Not covered here: the gateway "sent to server" 0x01 site (A9) in loop_functions.cpp;
// wave A3b adds it, and its pin joins this suite then.
#include <unity.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include "repo_file.h"

void setUp(void) {}
void tearDown(void) {}

static const size_t NEAR_CHARS = 2600;   // the mirror follows the BLE frame within ~25 lines

static std::vector<size_t> findAll(const std::string &s, const char *needle)
{
    std::vector<size_t> out;
    for (size_t p = s.find(needle); p != std::string::npos; p = s.find(needle, p + 1))
        out.push_back(p);
    return out;
}

static int lineOf(const std::string &s, size_t pos)
{
    int n = 1;
    for (size_t i = 0; i < pos; i++)
        if (s[i] == '\n') n++;
    return n;
}

// One expectation per buildAckPhoneFrame() site, in source order (plan 3.1 / 4.2).
//   ring: first argument of externAckMirror() ("true" radio ring = LoRa task, "false" loop ring);
//         "" for queueExternAck() (direct send, loop task, no ring argument).
//   status: the token as written in the source; statusVal is the value the plan demands for it.
struct SiteExpect
{
    const char *site;
    const char *call;        // "externAckMirror(" or "queueExternAck("
    const char *ring;
    const char *status;
    int         statusVal;   // -1: a variable (A7: 0x01 or 0x02, set just above the site)
    const char *via;         // literal including the quotes
};

static const SiteExpect LORA_SITES[] = {
    {"A1", "externAckMirror(", "true",  "0x01",              0x01, "\"lora\""},
    {"A2", "externAckMirror(", "true",  "0x00",              0x00, "\"lora\""},
    {"A3", "externAckMirror(", "true",  "0x02",              0x02, "\"lora\""},
    {"A4", "externAckMirror(", "true",  "ACK_STATUS_HELD",   0x04, "\"lora\""},
    {"A5", "externAckMirror(", "true",  "0x01",              0x01, "\"lora\""},
    {"A6", "externAckMirror(", "false", "ACK_STATUS_FAILED", 0x03, "\"lora\""},
};
static const SiteExpect LOOP_SITES[] = {
    {"A9", "externAckMirror(", "false", "0x01",              0x01, "\"udp\""},   // sendMessage(), loop task
};
static const SiteExpect UDP_SITES[] = {
    {"A7", "queueExternAck(",  "",      "ack_status",        -1,   "\"udp\""},
    {"A8", "externAckMirror(", "false", "ACK_STATUS_HELD",   0x04, "\"udp\""},
};

// Arguments of the call that starts at `open` (the '(' index), split on top-level commas.
static std::vector<std::string> callArgs(const std::string &s, size_t open)
{
    std::vector<std::string> args;
    std::string cur;
    int depth = 0;
    bool inStr = false;
    for (size_t i = open; i < s.size(); i++)
    {
        const char c = s[i];
        if (inStr) { cur += c; if (c == '"') inStr = false; continue; }
        if (c == '"') { inStr = true; cur += c; continue; }
        if (c == '(') { if (depth++ == 0) continue; }
        if (c == ')') { if (--depth == 0) break; }
        if (c == ',' && depth == 1) { args.push_back(cur); cur.clear(); continue; }
        cur += c;
    }
    args.push_back(cur);
    for (std::string &a : args)
    {
        const size_t b = a.find_first_not_of(" \t\r\n");
        const size_t e = a.find_last_not_of(" \t\r\n");
        a = (b == std::string::npos) ? "" : a.substr(b, e - b + 1);
    }
    return args;
}

static int tokenValue(const std::string &tok, const std::string &ackHdr)
{
    if (tok.compare(0, 2, "0x") == 0) return (int)strtol(tok.c_str(), nullptr, 16);
    const size_t d = ackHdr.find("#define " + tok);
    if (d == std::string::npos) return -2;
    return (int)strtol(ackHdr.c_str() + ackHdr.find("0x", d), nullptr, 16);
}

// Checks every buildAckPhoneFrame() site of `src` against `ex`. Returns false and fills `why`
// on the first disagreement. The window of a site runs to the next buildAckPhoneFrame( or
// NEAR_CHARS, whichever comes first; the first mirror call in it is the one that counts.
static bool pinText(const std::string &src, const SiteExpect *ex, size_t nEx, const std::string &ackHdr,
                    std::string &why, const char *rel)
{
    const std::vector<size_t> sites = findAll(src, "buildAckPhoneFrame(");
    char buf[240];
    if (sites.size() != nEx)
    {
        snprintf(buf, sizeof(buf), "%s: %u buildAckPhoneFrame() sites, table has %u", rel, (unsigned)sites.size(), (unsigned)nEx);
        why = buf;
        return false;
    }
    for (size_t k = 0; k < nEx; k++)
    {
        const size_t p = sites[k];
        const size_t end = (k + 1 < nEx) ? std::min(sites[k + 1], p + NEAR_CHARS) : p + NEAR_CHARS;
        const std::string win = src.substr(p, end - p);
        const size_t m1 = win.find("externAckMirror("), m2 = win.find("queueExternAck(");
        const size_t m = std::min(m1, m2);
        if (m == std::string::npos)
        {
            snprintf(buf, sizeof(buf), "%s:%d %s: no EXTUDP mirror before the next status frame", rel, lineOf(src, p), ex[k].site);
            why = buf;
            return false;
        }
        const bool isMirror = (m == m1);
        const char *want = ex[k].call;
        if (std::string(want) != (isMirror ? "externAckMirror(" : "queueExternAck("))
        {
            snprintf(buf, sizeof(buf), "%s:%d %s: expected %s", rel, lineOf(src, p), ex[k].site, want);
            why = buf;
            return false;
        }
        const std::vector<std::string> a = callArgs(win, m + strlen(want) - 1);
        const size_t iStatus = isMirror ? 2 : 1, iVia = isMirror ? 4 : 3;
        if (a.size() <= iVia || (isMirror && a[0] != ex[k].ring) || a[iStatus] != ex[k].status || a[iVia] != ex[k].via)
        {
            snprintf(buf, sizeof(buf), "%s:%d %s: expected ring=%s status=%s via=%s, found %s / %s / %s", rel,
                     lineOf(src, p), ex[k].site, ex[k].ring, ex[k].status, ex[k].via,
                     isMirror && a.size() > 0 ? a[0].c_str() : "-", a.size() > iStatus ? a[iStatus].c_str() : "?",
                     a.size() > iVia ? a[iVia].c_str() : "?");
            why = buf;
            return false;
        }
        if (ex[k].statusVal >= 0 && tokenValue(a[iStatus], ackHdr) != ex[k].statusVal)
        {
            snprintf(buf, sizeof(buf), "%s:%d %s: status %s is not 0x%02X", rel, lineOf(src, p), ex[k].site, ex[k].status, ex[k].statusVal);
            why = buf;
            return false;
        }
    }
    return true;
}

static void pinFile(const char *rel, const SiteExpect *ex, size_t nEx)
{
    std::string why;
    const bool ok = pinText(repo_slurp(rel), ex, nEx, repo_slurp("src/ack_attribution.h"), why, rel);
    TEST_ASSERT_TRUE_MESSAGE(ok, why.c_str());
}

static void test_every_lora_status_site_has_an_extudp_mirror(void)
{
    pinFile("src/lora_functions.cpp", LORA_SITES, sizeof(LORA_SITES) / sizeof(LORA_SITES[0]));   // A1..A6
}

static void test_every_udp_frame_status_site_has_an_extudp_mirror(void)
{
    pinFile("src/udp_frame.cpp", UDP_SITES, sizeof(UDP_SITES) / sizeof(UDP_SITES[0]));   // A7, A8
}

static void test_sendmessage_status_site_has_an_extudp_mirror_outside_the_phone_gate(void)
{
    pinFile("src/loop_functions.cpp", LOOP_SITES, sizeof(LOOP_SITES) / sizeof(LOOP_SITES[0]));   // A9
    // D6: the mirror is not inside the hasMsgFromPhone block (an EXTUDP-originated text has no phone)
    const std::string src = repo_slurp("src/loop_functions.cpp");
    const size_t m = src.find("externAckMirror(false, aprsmsg.msg_id");
    TEST_ASSERT_TRUE(m != std::string::npos);
    const std::string before = src.substr(m > 400 ? m - 400 : 0, m > 400 ? 400 : m);
    // top-level gate (4 spaces), not the nested one inside `if(hasMsgFromPhone)` (8 spaces)
    TEST_ASSERT_TRUE_MESSAGE(before.find("\n    if(!bKissOrigin && gwLinkServerAlive(") != std::string::npos, "A9 is not on its own top-level server-alive gate (D6)");
    TEST_ASSERT_TRUE_MESSAGE(before.find("!bDM") != std::string::npos, "A9 lost the !bDM gate");
    // decision 8: own messages only; a KISS client's text (src_override) is not one
    TEST_ASSERT_TRUE_MESSAGE(before.find("!bKissOrigin") != std::string::npos, "A9 mirrors a KISS client's text (decision 8: own messages only)");
}

// ---- BULK-PR-01 wave A3b (loopweb): pinned-source cases for the loop_functions / web hunks ----
static size_t spanOf(const std::string &src, const char *startMark, const char *endMark, std::string &out)
{
    const size_t b = src.find(startMark);
    TEST_ASSERT_TRUE_MESSAGE(b != std::string::npos, startMark);
    const size_t e = src.find(endMark, b);
    TEST_ASSERT_TRUE_MESSAGE(e != std::string::npos, endMark);
    out = src.substr(b, e - b);
    return b;
}

// N3: a KISS-originated text is sent once and labelled kiss_msg (MSG_PRIO_KISS in the ring core)
static void test_sendmessage_labels_a_kiss_text_kiss_msg_and_sends_it_once(void)
{
    std::string body;
    spanOf(repo_slurp("src/loop_functions.cpp"), "int sendMessage(char *msg_text", "bpRoute(bp_state.onSend(txRingDepth(), false", body);
    TEST_ASSERT_TRUE_MESSAGE(body.find("\"kiss_msg\"") != std::string::npos, "sendMessage() has no kiss_msg label");
    TEST_ASSERT_TRUE_MESSAGE(body.find("bKissOrigin ||") != std::string::npos || body.find("bKissOrigin||") != std::string::npos,
                             "a KISS text is not forced to the send-once path");
}

// N1: the tag family comes from posTagSet()
static void test_position_frame_picks_its_tags_with_postagset(void)
{
    const std::string src = repo_slurp("src/loop_functions.cpp");
    TEST_ASSERT_TRUE_MESSAGE(src.find("posTagSet(") != std::string::npos, "PositionToAPRS() does not call posTagSet()");
    TEST_ASSERT_TRUE_MESSAGE(src.find("meshcom_settings.node_inatx") != std::string::npos, "node_inatx not passed to posTagSet()");
    TEST_ASSERT_TRUE_MESSAGE(src.find("posTags == POS_TAGS_INA226") != std::string::npos, "INA226 branch not driven by posTags");
}

// WXPAGE-01 D1: sendDisplayWX() says "no sensor" when no weather sensor is on
static void test_wx_page_says_no_sensor_without_a_sensor(void)
{
    std::string body;
    spanOf(repo_slurp("src/loop_functions.cpp"), "void sendDisplayWX()", "void sendDisplayTime()", body);
    const size_t n = body.find("no sensor"), t = body.find("TEMP : ");
    TEST_ASSERT_TRUE_MESSAGE(n != std::string::npos, "sendDisplayWX() has no 'no sensor' branch");
    TEST_ASSERT_TRUE_MESSAGE(n < t, "'no sensor' branch must come before the TEMP line");
}

// N6 + S5 web: setparam rows, the alarm / polarity handlers and the apply call
static void test_web_setparam_has_the_beeper_and_inatx_rows(void)
{
    const std::string src = repo_slurp("src/web_functions/web_setup.cpp");
    const char *need[] = {"\"beeppin\"", "\"beepled\"", "\"beeptime\"", "\"beepemgrp\"", "\"inatx\"",
                          "equals(\"beepalarm\")", "equals(\"beeppol\")", "beepOutputApply()"};
    for (const char *n : need)
        TEST_ASSERT_TRUE_MESSAGE(src.find(n) != std::string::npos, n);
    const std::string page = repo_slurp("src/web_functions/web_functions.cpp");
    TEST_ASSERT_TRUE_MESSAGE(page.find("\"beepalarm\"") != std::string::npos && page.find("\"inatx\"") != std::string::npos,
                             "setup page rows missing");
    const std::string doc = repo_slurp("src/web_functions/Web-API_documentation.txt");
    TEST_ASSERT_TRUE_MESSAGE(doc.find("/setparam/?beeppin=") != std::string::npos && doc.find("/setparam/?inatx=") != std::string::npos,
                             "Web-API_documentation.txt lacks the new params");
}

// Replaces the first `from` after the k-th mirror call of `src` by `to` (in memory only).
static std::string mutateSite(std::string src, size_t k, const char *from, const char *to)
{
    const std::vector<size_t> sites = findAll(src, "buildAckPhoneFrame(");
    const size_t m = src.find("externAckMirror(", sites[k]);
    const size_t f = src.find(from, m);
    src.replace(f, strlen(from), to);
    return src;
}

// The checker must bite: each mutated copy of the real source has to fail.
static void test_pin_rejects_a_wrong_status_via_or_ring(void)
{
    const std::string src = repo_slurp("src/lora_functions.cpp"), hdr = repo_slurp("src/ack_attribution.h");
    const size_t n = sizeof(LORA_SITES) / sizeof(LORA_SITES[0]);
    std::string why;
    TEST_ASSERT_TRUE_MESSAGE(pinText(src, LORA_SITES, n, hdr, why, "lora"), why.c_str());   // control: the real file passes
    TEST_ASSERT_FALSE(pinText(mutateSite(src, 3, "ACK_STATUS_HELD", "0x01"), LORA_SITES, n, hdr, why, "lora"));   // A4 status swapped
    TEST_ASSERT_FALSE(pinText(mutateSite(src, 3, "\"lora\"", "\"udp\""), LORA_SITES, n, hdr, why, "lora"));       // A4 via swapped
    TEST_ASSERT_FALSE(pinText(mutateSite(src, 5, "false", "true"), LORA_SITES, n, hdr, why, "lora"));             // A6 on the radio ring
    TEST_ASSERT_FALSE(pinText(mutateSite(src, 0, "externAckMirror(", "externAckMirroR("), LORA_SITES, n, hdr, why, "lora"));   // A1 mirror gone
}

static void pinNoDirectSend(const char *fn)
{
    const std::string src = repo_slurp("src/lora_functions.cpp");
    const size_t b = src.find(fn);
    TEST_ASSERT_TRUE_MESSAGE(b != std::string::npos, fn);
    const size_t e = src.find("\n}\n", b);
    TEST_ASSERT_TRUE_MESSAGE(e != std::string::npos, fn);
    const std::string body = src.substr(b, e - b);
    const char *forbidden[] = {"queueExternAck(", "sendExternJson(", "extSendDatagram(", "sendExternNotice(", "UdpExtern"};
    for (const char *f : forbidden)
    {
        char msg[128];
        snprintf(msg, sizeof(msg), "%s must not call %s (LoRa task: use externAckMirror)", fn, f);
        TEST_ASSERT_TRUE_MESSAGE(body.find(f) == std::string::npos, msg);
    }
}

// handleACK() is the A1 site and runs inside OnRxDone() (LoRa task).
static void test_onrxdone_has_no_direct_extudp_send(void)
{
    pinNoDirectSend("void OnRxDone(");
    pinNoDirectSend("static bool handleACK(");
}

// Advisor A3b: /setparam beepalarm and beeppol refuse an unknown word (FAIL, no command) instead of
// taking it as off / high.
static void test_web_beep_word_params_refuse_unknown_values(void)
{
    const std::string src = repo_slurp("src/web_functions/web_setup.cpp");
    const char *names[] = { "beepalarm", "beeppol" };
    for(size_t i = 0; i < 2; i++)
    {
        const std::string head = std::string("if(setupData->paramName.equals(\"") + names[i] + "\")) {";
        const size_t b = src.find(head);
        TEST_ASSERT_TRUE_MESSAGE(b != std::string::npos, names[i]);
        const size_t c = src.find("commandAction(", b);
        TEST_ASSERT_TRUE(c != std::string::npos);
        const std::string pre = src.substr(b, c - b);
        TEST_ASSERT_TRUE_MESSAGE(pre.find("equals(\"off\")") != std::string::npos, names[i]);
        TEST_ASSERT_TRUE_MESSAGE(pre.find("WS_RETURNCODE_FAIL") != std::string::npos, names[i]);
    }
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_every_lora_status_site_has_an_extudp_mirror);
    RUN_TEST(test_every_udp_frame_status_site_has_an_extudp_mirror);
    RUN_TEST(test_sendmessage_status_site_has_an_extudp_mirror_outside_the_phone_gate);
    RUN_TEST(test_sendmessage_labels_a_kiss_text_kiss_msg_and_sends_it_once);
    RUN_TEST(test_position_frame_picks_its_tags_with_postagset);
    RUN_TEST(test_wx_page_says_no_sensor_without_a_sensor);
    RUN_TEST(test_web_setparam_has_the_beeper_and_inatx_rows);
    RUN_TEST(test_onrxdone_has_no_direct_extudp_send);
    RUN_TEST(test_pin_rejects_a_wrong_status_via_or_ring);
    RUN_TEST(test_web_beep_word_params_refuse_unknown_values);
    return UNITY_END();
}
