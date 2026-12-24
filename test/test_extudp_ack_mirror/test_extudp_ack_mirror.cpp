// EXTUDP-STATUS-01 (BULK-PR-01 N2) and wave A3b/A3c: source pins on the phone-status sites and the web beeper rows.
// Every place that builds a BLE ack/status frame (buildAckPhoneFrame) must hand the
// same status to the EXTUDP peer: the first externAckMirror() (deferred ring) or
// queueExternAck() (direct, loop task only) after it must carry the status, via and ring
// of plan table 3.1 / 4.2 (table per site below). And OnRxDone() (LoRa task) must never
// send on the EXTUDP socket directly. The A9 site (gateway "sent to server" 0x01, sendMessage())
// is pinned too. The loop_functions / web_setup pins below match against the source with
// comments stripped (stripComments()), so a comment cannot satisfy them.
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

// Source with // and /* */ comments blanked (string and char literals kept, newlines kept), runs of blanks squeezed
// to one space, so a pin matches code only and does not depend on the line layout.
static std::string stripComments(const std::string &s)
{
    std::string o;
    for (size_t i = 0; i < s.size(); i++)
    {
        const char c = s[i];
        if (c == '"' || c == '\'')
        {
            o += c;
            for (i++; i < s.size() && s[i] != c; i++) { o += s[i]; if (s[i] == '\\' && i + 1 < s.size()) o += s[++i]; }
            if (i < s.size()) o += c;
        }
        else if (c == '/' && i + 1 < s.size() && s[i + 1] == '/') { while (i < s.size() && s[i] != '\n') i++; o += '\n'; }
        else if (c == '/' && i + 1 < s.size() && s[i + 1] == '*')
        {
            for (i += 2; i + 1 < s.size() && !(s[i] == '*' && s[i + 1] == '/'); i++) {}
            i++;
        }
        else o += c;
    }
    std::string q;
    for (char c : o)
    {
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r') { if (!q.empty() && q.back() != ' ') q += ' '; }
        else q += c;
    }
    return q;
}

// Code text of a repo file between two markers (comments stripped); the markers are matched in the stripped text.
static std::string codeSpan(const char *rel, const char *startMark, const char *endMark)
{
    const std::string src = stripComments(repo_slurp(rel));
    const size_t b = src.find(startMark);
    TEST_ASSERT_TRUE_MESSAGE(b != std::string::npos, startMark);
    const size_t e = src.find(endMark, b + 1);
    TEST_ASSERT_TRUE_MESSAGE(e != std::string::npos, endMark);
    return src.substr(b, e - b);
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
};
static const SiteExpect RETX_SITES[] = {
    {"A6", "externAckMirror(", "false", "ACK_STATUS_FAILED", 0x03, "\"lora\""},   // reportDmFailed(), loop task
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
    pinFile("src/lora_functions.cpp", LORA_SITES, sizeof(LORA_SITES) / sizeof(LORA_SITES[0]));   // A1..A5
    pinFile("src/retx_status.cpp", RETX_SITES, sizeof(RETX_SITES) / sizeof(RETX_SITES[0]));   // A6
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

// N1: the tag family comes from posTagSet(); argument order parmSet, ina226On, ina226Tx (comments stripped)
static void test_position_frame_picks_its_tags_with_postagset(void)
{
    const std::string src = stripComments(repo_slurp("src/loop_functions.cpp"));
    TEST_ASSERT_TRUE_MESSAGE(
        src.find("const PosTagSet posTags = useBuilder ? POS_TAGS_NONE : posTagSet(strlen(meshcom_settings.node_parm) != 0 && strcmp(meshcom_settings.node_parm, \"none\") != 0, bINA226ON, meshcom_settings.node_inatx, meshcom_settings.node_posparmk);") != std::string::npos,
        "PositionToAPRS() does not call posTagSet(parmSet, bINA226ON, node_inatx) in this order");
    TEST_ASSERT_TRUE_MESSAGE(src.find("posTags == POS_TAGS_INA226") != std::string::npos, "INA226 branch not driven by posTags");
    // POSFRAME-BUILDER W2a: node_posvals set takes the builder path and skips the tag family
    TEST_ASSERT_TRUE_MESSAGE(src.find("posBuilderAssemble(strconcat, sizeof(strconcat)") != std::string::npos, "builder branch missing");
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

// N6 + S5 web: setparam rows (exact row text inside its board guard), the alarm / polarity handlers, the page, the doc
static void test_web_setparam_has_the_beeper_and_inatx_rows(void)
{
    const std::string beep = codeSpan("src/web_functions/web_setup.cpp",
        "#if defined(ESP32) && !defined(BOARD_T_DECK) && !defined(BOARD_T_DECK_PLUS) WSP_ONOFF (\"beep\"", "#endif");
    const char *rows[] = {
        "WSP_ONOFF (\"beep\", \"beep\", meshcom_settings.node_beep),",
        "WSP_INT (\"beeptime\", \"beep time\", meshcom_settings.node_beep_time),",
        "WSP_INT (\"beepemgrp\", \"beep emgrp\", meshcom_settings.node_beep_emgrp),",
        "WSP_INT (\"beeppin\", \"beep pin\", meshcom_settings.node_beep_pin),",
        "WSP_INT (\"beepled\", \"beep led\", meshcom_settings.node_beep_led),"};
    for (const char *r : rows)
        TEST_ASSERT_TRUE_MESSAGE(beep.find(r) != std::string::npos, r);
    const std::string ina = codeSpan("src/web_functions/web_setup.cpp", "#if defined(ENABLE_INA226) WSP_ONOFF (\"inatx\"", "#endif");
    TEST_ASSERT_TRUE_MESSAGE(ina.find("WSP_ONOFF (\"inatx\", \"ina226 tx\", meshcom_settings.node_inatx), #else WSP_ONOFF_RO(\"inatx\", meshcom_settings.node_inatx),") != std::string::npos,
                             "inatx rows (rw under ENABLE_INA226, read-only else)");
    const std::string src = stripComments(repo_slurp("src/web_functions/web_setup.cpp"));
    TEST_ASSERT_TRUE(src.find("paramName.equals(\"beepalarm\")") != std::string::npos);
    TEST_ASSERT_TRUE(src.find("paramName.equals(\"beeppol\")") != std::string::npos);
    const std::string page = repo_slurp("src/web_functions/web_page_setup.cpp");
    // POSFRAME-BUILDER (D10): the inatx switch left the Position card; --inatx stays a console alias and its
    // setparam row above stays, so the page only has to carry the beeper row and no longer an inatx switch
    TEST_ASSERT_TRUE_MESSAGE(page.find("\"beepalarm\"") != std::string::npos, "setup page beeper row missing");
    TEST_ASSERT_TRUE_MESSAGE(page.find("_create_setup_switch_element(\"inatx\"") == std::string::npos, "the inatx switch is gone from the Position card");
    const std::string doc = repo_slurp("src/web_functions/Web-API_documentation.txt");
    TEST_ASSERT_TRUE_MESSAGE(doc.find("/setparam/?beeppin=") != std::string::npos && doc.find("/setparam/?inatx=") != std::string::npos,
                             "Web-API_documentation.txt lacks the new params");
}

// A3c F4: the generic row path does not call beepOutputApply() (the console setter does, on success only): a refused pin
// setter must not end a running alarm. The API doc says so.
static void test_web_generic_row_does_not_apply_the_beeper_after_a_refused_setter(void)
{
    const std::string rowPath = codeSpan("src/web_functions/web_setup.cpp", "const WsParam *wsRow = wsFindParam(", "paramName.equals(\"beepalarm\")");
    TEST_ASSERT_TRUE_MESSAGE(rowPath.find("commandAction(message_text, bPhoneReady);") != std::string::npos, "row path lost its commandAction");
    TEST_ASSERT_TRUE_MESSAGE(rowPath.find("beepOutputApply") == std::string::npos, "web row path calls beepOutputApply() after a refused setter");
    const std::string doc = repo_slurp("src/web_functions/Web-API_documentation.txt");
    TEST_ASSERT_TRUE_MESSAGE(doc.find("beep, beeppin, beepled and beeppol call beepOutputApply()") == std::string::npos, "doc still says the web call applies");
    TEST_ASSERT_TRUE_MESSAGE(doc.find("on success only") != std::string::npos, "doc does not say the console setter applies on success only");
}

// A3c F3: without an EXTUDP socket (EXT_NO_SOCKET: T114, T-Echo) externAckMirror() returns before it enqueues, so a stale
// stored EXTUDP bit cannot fill the rings that nothing drains.
static void test_ack_mirror_returns_early_without_a_socket(void)
{
    const std::string fn = codeSpan("src/extudp_functions.cpp", "void externAckMirror(", "externAckEnqueue(");
    const size_t g = fn.find("#if defined(EXT_NO_SOCKET)");
    TEST_ASSERT_TRUE_MESSAGE(g != std::string::npos, "externAckMirror() has no EXT_NO_SOCKET guard");
    const size_t r = fn.find("return;", g), e = fn.find("#endif", g), b = fn.find("if(!bEXTUDP)");
    TEST_ASSERT_TRUE_MESSAGE(r != std::string::npos && r < e, "no return inside the EXT_NO_SOCKET guard");
    TEST_ASSERT_TRUE_MESSAGE(e < b, "the no-socket return must come before the bEXTUDP check");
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
    const std::string retx = repo_slurp("src/retx_status.cpp");
    TEST_ASSERT_TRUE_MESSAGE(pinText(retx, RETX_SITES, 1, hdr, why, "retx"), why.c_str());
    TEST_ASSERT_FALSE(pinText(mutateSite(retx, 0, "false", "true"), RETX_SITES, 1, hdr, why, "retx"));            // A6 on the radio ring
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
    const std::string src = stripComments(repo_slurp("src/web_functions/web_setup.cpp"));
    const char *names[] = { "beepalarm", "beeppol" };
    for(size_t i = 0; i < 2; i++)
    {
        const std::string head = std::string("if(setupData->paramName.equals(\"") + names[i] + "\")) {";
        const size_t b = src.find(head);
        TEST_ASSERT_TRUE_MESSAGE(b != std::string::npos, names[i]);
        const size_t c = src.find("commandAction(", b);
        TEST_ASSERT_TRUE(c != std::string::npos);
        const std::string pre = src.substr(b, c - b);
        const size_t f = pre.find("WS_RETURNCODE_FAIL");
        TEST_ASSERT_TRUE_MESSAGE(pre.find("equals(\"off\")") != std::string::npos, names[i]);
        TEST_ASSERT_TRUE_MESSAGE(f != std::string::npos, names[i]);
        const size_t ret = pre.find("return;", f);
        TEST_ASSERT_TRUE_MESSAGE(ret != std::string::npos, "the refusal has no return; between the FAIL reply and commandAction(");
    }
    // the page switch sends on = active low: pinned literal
    TEST_ASSERT_TRUE_MESSAGE(src.find("const bool bLow = setupData->paramValue.equals(\"low\") || setupData->paramValue.equals(\"on\");") != std::string::npos,
                             "beeppol low || on mapping changed");
    TEST_ASSERT_TRUE_MESSAGE(src.find("\"--beep pol %s\", bLow ? \"low\" : \"high\"") != std::string::npos, "beeppol command mapping changed");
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
    RUN_TEST(test_web_generic_row_does_not_apply_the_beeper_after_a_refused_setter);
    RUN_TEST(test_ack_mirror_returns_early_without_a_socket);
    return UNITY_END();
}
