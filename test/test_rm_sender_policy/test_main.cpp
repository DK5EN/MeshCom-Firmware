// RM web GUI, contract C2: src/rm_validate.h and src/rm_sender_policy.h (header-only, no Arduino).
//
//   pio test -e native_rm_sender_policy
//
// Covers the password and call validators (accept/reject tables), the per-target send policy
// (10 s spacing, 2 unanswered sends in 120 s (10 proven), boundaries, millis() wrap), the entry state
// classification, the plain-English sentences for every RM error token, and the compact status
// token (`s=<letters> p=<cur>/<min>/<max>`) incl. the worst-case reply length against RM_MAX_RESULT.

#include <unity.h>

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <rm_sender_policy.h>
#include <rm_validate.h>
// the real target check and reply signer (Arduino-free); this env builds no src/, so it is included here
#include <hmac_sha256.cpp>
#include <remote_cmd.cpp>

#define RM_MAX_RESULT_REPLY 108  // remote_cmd.h RM_MAX_RESULT; kept literal: this env builds no src/

void setUp(void) {}
void tearDown(void) {}

// ---- password validator --------------------------------------------------------------------------------

struct PwCase
{
    const char *pw;
    RmPasswdProblem want;
};

static void test_password_table(void)
{
    const PwCase t[] = {
        {"a", RM_PW_OK},
        {"secret", RM_PW_OK},
        {"p@ss w0rd!", RM_PW_OK},        // inner space is fine
        {"abcdefghijklmn", RM_PW_OK},    // 14 bytes
        {"~!@#$%^&*()_+", RM_PW_OK},
        {"None", RM_PW_OK},              // only the exact word "none" clears
        {"none1", RM_PW_OK},
        {"nonee", RM_PW_OK},
        {"", RM_PW_EMPTY},
        {"abcdefghijklmno", RM_PW_TOO_LONG},  // 15 bytes
        {" x", RM_PW_LEADING_SPACE},          // the M-1 regression: set in the status, dead in the RM hook
        {"  x", RM_PW_LEADING_SPACE},
        {" ", RM_PW_LEADING_SPACE},
        {"x ", RM_PW_TRAILING_SPACE},
        {"x  ", RM_PW_TRAILING_SPACE},
        {" x ", RM_PW_LEADING_SPACE},
        {"none", RM_PW_RESERVED},
        {"a\tb", RM_PW_BAD_CHAR},
        {"a\nb", RM_PW_BAD_CHAR},
        {"a\r", RM_PW_BAD_CHAR},
        {"a\x01" "b", RM_PW_BAD_CHAR},
        {"a\x7f" "b", RM_PW_BAD_CHAR},        // DEL
        {"gr\xc3\xbc\xc3\x9f" "e", RM_PW_BAD_CHAR},  // "grüße" in UTF-8
        {"\xe2\x82\xac", RM_PW_BAD_CHAR},     // euro sign
        {"\xff", RM_PW_BAD_CHAR},
        {"\xc3\xbc\xc3\xbc\xc3\xbc\xc3\xbc\xc3\xbc\xc3\xbc\xc3\xbc\xc3\xbc", RM_PW_TOO_LONG},  // 16 bytes UTF-8
    };
    for (size_t i = 0; i < sizeof(t) / sizeof(t[0]); i++)
    {
        char msg[64];
        snprintf(msg, sizeof(msg), "case %u", (unsigned)i);
        TEST_ASSERT_EQUAL_INT_MESSAGE(t[i].want, rmPasswordProblem(t[i].pw), msg);
        TEST_ASSERT_EQUAL_MESSAGE(t[i].want == RM_PW_OK, rmValidatePassword(t[i].pw), msg);
    }
    TEST_ASSERT_EQUAL_INT(RM_PW_EMPTY, rmPasswordProblem(nullptr));
    TEST_ASSERT_FALSE(rmValidatePassword(nullptr));
}

// Regression: a password with a leading space shows "password set" (all-spaces test only) but RM ignores it
// (the receive hook treats node_passwd[0] == ' ' as "no password"). The validator must reject it, and a
// space-padded node_passwd of a VALID password must still be accepted once trimmed by the caller.
static void test_leading_space_password_is_rejected(void)
{
    TEST_ASSERT_FALSE(rmValidatePassword(" x"));
    TEST_ASSERT_FALSE(rmValidatePassword("  hunter2"));
    TEST_ASSERT_FALSE(rmValidatePassword(" "));
    TEST_ASSERT_EQUAL_INT(RM_PW_LEADING_SPACE, rmPasswordProblem(" x"));
    TEST_ASSERT_TRUE(rmValidatePassword("x"));
    // the length-explicit variant (sender: trailing spaces already stripped by the caller)
    TEST_ASSERT_TRUE(rmValidatePasswordN("abc   ", 3));
    TEST_ASSERT_FALSE(rmValidatePasswordN(" abc", 4));
    TEST_ASSERT_FALSE(rmValidatePasswordN("abc", 0));
    TEST_ASSERT_FALSE(rmValidatePasswordN(nullptr, 0));
}

static void test_password_never_truncates(void)
{
    // 14 passes, 15 does not, whatever the 15th byte is: reject, never cut
    TEST_ASSERT_TRUE(rmValidatePassword("12345678901234"));
    TEST_ASSERT_FALSE(rmValidatePassword("123456789012345"));
    TEST_ASSERT_FALSE(rmValidatePasswordN("12345678901234 ", 15));
}

static void test_every_password_problem_has_a_sentence(void)
{
    for (int p = RM_PW_OK; p <= RM_PW_RESERVED; p++)
    {
        const char *m = rmPasswordProblemText((RmPasswdProblem)p);
        TEST_ASSERT_NOT_NULL(m);
        TEST_ASSERT_TRUE(strlen(m) > 5);
    }
}

// ---- call validator ------------------------------------------------------------------------------------

static void test_call_table(void)
{
    const char *ok[] = {"DK5EN-1", "DK5EN-12", "OE1ABC-15", "DB0ABC-99", "A1-1", "AB-0", "OE3XYZ-4",
                        "DL1ABCD-1" /* 9 */, "9A1B-2"};
    for (size_t i = 0; i < sizeof(ok) / sizeof(ok[0]); i++)
        TEST_ASSERT_TRUE_MESSAGE(rmValidateCall(ok[i]), ok[i]);

    const char *bad[] = {
        "",                    // empty
        "DK5EN",               // no SSID
        "DK5EN-",              // empty SSID
        "-1",                  // empty base
        "A-1",                 // base too short
        "DK5EN-123",           // SSID 3 digits
        "DK5EN-1A",            // SSID not numeric
        "DK5EN--1",            // double dash
        "DK-5EN-1",            // dash inside the base
        "dk5en-1",             // lower case: the caller folds first
        "Dk5en-1",
        "DL1ABCDE-1",          // 10 chars
        "DL1ABCDEFG-1",
        "DK5EN-1 ",            // trailing space
        " DK5EN-1",
        "DK5EN-1\n",
        "DK 5EN-1",
        "DK5EN/P-1",           // '/' is not routable here
        "DK5\xc3\x9c-1",       // UTF-8
        "DK5EN-\xd9\xa1",      // non-ASCII digit
        "DK5EN:1",
    };
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++)
        TEST_ASSERT_FALSE_MESSAGE(rmValidateCall(bad[i]), bad[i]);
    TEST_ASSERT_FALSE(rmValidateCall(nullptr));
}

// ---- entry state -----------------------------------------------------------------------------------------

static RmPolEntry mk(uint32_t sentMs, bool replied = false, bool verified = false, bool err = false,
                     bool expired = false)
{
    RmPolEntry e;
    e.sentMs = sentMs;
    e.replied = replied;
    e.verified = verified;
    e.replyErr = err;
    e.expired = expired;
    e.isSync = false;
    return e;
}

static void test_state_classification_and_boundaries(void)
{
    const uint32_t t0 = 1000000;
    TEST_ASSERT_EQUAL_INT(RM_ST_QUEUED, rmPolicyState(mk(t0), t0));
    TEST_ASSERT_EQUAL_INT(RM_ST_QUEUED, rmPolicyState(mk(t0), t0 + RM_QUEUED_MS - 1));
    TEST_ASSERT_EQUAL_INT(RM_ST_WAITING, rmPolicyState(mk(t0), t0 + RM_QUEUED_MS));
    TEST_ASSERT_EQUAL_INT(RM_ST_WAITING, rmPolicyState(mk(t0), t0 + RM_NOANSWER_MS - 1));
    TEST_ASSERT_EQUAL_INT(RM_ST_NOANSWER, rmPolicyState(mk(t0), t0 + RM_NOANSWER_MS));
    TEST_ASSERT_EQUAL_INT(RM_ST_NOANSWER, rmPolicyState(mk(t0), t0 + 600000));
    TEST_ASSERT_EQUAL_INT(RM_ST_OK, rmPolicyState(mk(t0, true, true, false), t0 + 5000));
    TEST_ASSERT_EQUAL_INT(RM_ST_ERR, rmPolicyState(mk(t0, true, true, true), t0 + 5000));
    // a reply that did not verify is never green, at any age
    TEST_ASSERT_EQUAL_INT(RM_ST_UNVERIFIED, rmPolicyState(mk(t0, true, false), t0 + 1000));
    TEST_ASSERT_EQUAL_INT(RM_ST_UNVERIFIED, rmPolicyState(mk(t0, true, false), t0 + 900000));
    // an answered entry stays answered after it aged out
    TEST_ASSERT_EQUAL_INT(RM_ST_OK, rmPolicyState(mk(t0, true, true, false, true), t0 + 900000));
    // expired and unanswered = no answer, even when a millis() wrap makes the age look young
    TEST_ASSERT_EQUAL_INT(RM_ST_NOANSWER, rmPolicyState(mk(t0, false, false, false, true), t0 + 10));
}

static void test_state_across_millis_wrap(void)
{
    const uint32_t sent = 0xFFFFFFF0u;           // 16 ms before the wrap
    TEST_ASSERT_EQUAL_INT(RM_ST_QUEUED, rmPolicyState(mk(sent), 5));            // age 21 ms
    TEST_ASSERT_EQUAL_INT(RM_ST_WAITING, rmPolicyState(mk(sent), 10000));       // age ~10 s
    TEST_ASSERT_EQUAL_INT(RM_ST_WAITING, rmPolicyState(mk(sent), (uint32_t)(sent + RM_NOANSWER_MS - 1)));
    TEST_ASSERT_EQUAL_INT(RM_ST_NOANSWER, rmPolicyState(mk(sent), (uint32_t)(sent + RM_NOANSWER_MS)));
}

static void test_state_names_and_messages(void)
{
    const char *names[] = {"queued", "waiting", "noanswer", "ok", "err", "unverified"};
    for (int s = RM_ST_QUEUED; s <= RM_ST_UNVERIFIED; s++)
    {
        TEST_ASSERT_EQUAL_STRING(names[s], rmStateName((RmEntryState)s));
        const char *m = rmStateMessage((RmEntryState)s);
        TEST_ASSERT_NOT_NULL(m);
        TEST_ASSERT_TRUE(strlen(m) > 10);
        TEST_ASSERT_TRUE_MESSAGE(strlen(m) < 190, names[s]); // fits rm_json_str in the sent[].msg field
    }
    // the no-answer sentence is flag-neutral: the lockout is named only as a consequence of strict security
    {
        const char *m = rmStateMessage(RM_ST_NOANSWER);
        char secs[32];
        snprintf(secs, sizeof(secs), "after %u seconds", (unsigned)(RM_NOANSWER_MS / 1000u));
        TEST_ASSERT_NOT_NULL_MESSAGE(strstr(m, secs), "no-answer text must name the real RM_NOANSWER_MS");
        TEST_ASSERT_NULL(strstr(m, "75 seconds"));
        TEST_ASSERT_NOT_NULL(strstr(m, "With strict security on"));
        TEST_ASSERT_NULL(strstr(m, ". A third failed try"));
    }
    // RM-TXT-02: the waiting sentence names the real timeout (171 s), not "a minute"
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(rmStateMessage(RM_ST_WAITING), "up to 3 minutes"), "waiting text must say 3 minutes");
    TEST_ASSERT_NULL_MESSAGE(strstr(rmStateMessage(RM_ST_WAITING), "a minute"), "waiting text still says a minute");
    // err entries carry the sentence of the reply's token
    TEST_ASSERT_EQUAL_STRING(rmErrTokenMessage("failed"), rmEntryMessage(RM_ST_ERR, "err failed"));
    TEST_ASSERT_EQUAL_STRING(rmErrTokenMessage("not output"), rmEntryMessage(RM_ST_ERR, "err not output"));
    TEST_ASSERT_EQUAL_STRING(rmStateMessage(RM_ST_OK), rmEntryMessage(RM_ST_OK, "ok gps=on"));
    TEST_ASSERT_TRUE(rmReplyIsErr("err failed"));
    TEST_ASSERT_TRUE(rmReplyIsErr("err"));
    TEST_ASSERT_FALSE(rmReplyIsErr("error"));
    TEST_ASSERT_FALSE(rmReplyIsErr("ok err"));
    TEST_ASSERT_FALSE(rmReplyIsErr(nullptr));
}

// ---- error token sentences -------------------------------------------------------------------------------

static void test_every_error_token_has_a_sentence(void)
{
    // the RM error and verdict tokens of the contract, plus what the sender itself refuses with
    const char *tokens[] = {"failed", "not output", "unsupported", "storage", "blocked", "rate", "lockout",
                            "replay", "tag", "sync", "format", "disabled", "cached",
                            "limit", "busy", "passwd", "dst", "cmd", "ctr", "store", "send", "size", "short", "form",
                            // DRY-02: reply tokens of the extended commands and web request refusals
                            "range", "text", "unknown", "end", "gps", "hidden", "pw", "call", "act", "slot", "dup", "wait"};
    const char *generic = rmErrTokenMessage("no such token at all");
    for (size_t i = 0; i < sizeof(tokens) / sizeof(tokens[0]); i++)
    {
        const char *m = rmErrTokenMessage(tokens[i]);
        TEST_ASSERT_NOT_NULL_MESSAGE(m, tokens[i]);
        TEST_ASSERT_TRUE_MESSAGE(strlen(m) > 10, tokens[i]);
        TEST_ASSERT_TRUE_MESSAGE(strcmp(m, generic) != 0, tokens[i]);  // a real sentence, not the fallback
        // short plain sentences for a non-technical operator: no command-line vocabulary
        TEST_ASSERT_TRUE_MESSAGE(strlen(m) < 140, tokens[i]);
        TEST_ASSERT_NULL_MESSAGE(strstr(m, "--"), tokens[i]);
        // also reachable through the "err <token>" reply form
        char reply[40];
        snprintf(reply, sizeof(reply), "err %s", tokens[i]);
        TEST_ASSERT_EQUAL_STRING(m, rmErrTokenMessage(reply));
    }
    // the table itself: no empty entry, no duplicate token
    size_t n = 0;
    const RmTokenMsg *tab = rmTokenTable(&n);
    for (size_t i = 0; i < n; i++)
    {
        TEST_ASSERT_TRUE(strlen(tab[i].token) > 0 && strlen(tab[i].msg) > 10);
        for (size_t j = i + 1; j < n; j++)
            TEST_ASSERT_TRUE(strcmp(tab[i].token, tab[j].token) != 0);
    }
    // DRY-02: the table is the only source of the RM error sentences; pin its exact token list so a
    // token cannot appear or vanish unnoticed (the page and the JSON `msg` of every endpoint use it)
    static const char *const pinned[] = {
        "failed", "not output", "unsupported", "storage", "blocked", "rate", "lockout", "replay", "tag", "sync",
        "format", "disabled", "cached", "range", "text", "unknown", "end", "gps", "hidden", "aubusy", "nowifi", "stale", "current", "noasset", "safeboot", "notready", "wait", "limit", "busy",
        "passwd", "dst", "cmd", "ctr", "store", "send", "size", "short", "form", "pw", "call", "act", "slot",
        "dup", "nosync", "lost"};
    TEST_ASSERT_EQUAL_UINT(sizeof(pinned) / sizeof(pinned[0]), n);
    for (size_t i = 0; i < n; i++)
        TEST_ASSERT_EQUAL_STRING(pinned[i], tab[i].token);
    // every sentence fits the JSON string writer of the web handlers (rm_json_str, ~190 characters)
    for (size_t i = 0; i < n; i++)
        TEST_ASSERT_TRUE_MESSAGE(strlen(tab[i].msg) < 190, tab[i].token);
    // unknown, null and an empty token never return an empty string
    TEST_ASSERT_TRUE(strlen(rmErrTokenMessage(nullptr)) > 0);
    TEST_ASSERT_TRUE(strlen(rmErrTokenMessage("")) > 0);
    TEST_ASSERT_TRUE(strlen(rmErrTokenMessage("err ")) > 0);
    // a token must match as a whole word: "failedx" is not "failed", "tag" is not "tagged"
    TEST_ASSERT_EQUAL_STRING(generic, rmErrTokenMessage("failedx"));
    TEST_ASSERT_EQUAL_STRING(generic, rmErrTokenMessage("tagged"));
}

// ---- send policy -----------------------------------------------------------------------------------------

static void test_policy_free_target_may_send(void)
{
    const RmPolDecision d = rmPolicyMaySend(nullptr, 0, 5000);
    TEST_ASSERT_TRUE(d.allowed);
    TEST_ASSERT_EQUAL_INT(RM_POL_OK, d.reason);
    TEST_ASSERT_EQUAL_UINT32(0, d.retryS);
    TEST_ASSERT_TRUE(rmPolicyMaySend(nullptr, 0, 0).allowed);
}

static void test_policy_cooldown_boundary(void)
{
    const uint32_t t0 = 500000;
    const RmPolEntry e[1] = {mk(t0, true, true)};  // answered: only the spacing applies
    RmPolDecision d = rmPolicyMaySend(e, 1, t0);
    TEST_ASSERT_FALSE(d.allowed);
    TEST_ASSERT_EQUAL_INT(RM_POL_COOLDOWN, d.reason);
    TEST_ASSERT_EQUAL_UINT32(10, d.retryS);
    d = rmPolicyMaySend(e, 1, t0 + 9999);
    TEST_ASSERT_FALSE(d.allowed);
    TEST_ASSERT_EQUAL_UINT32(1, d.retryS);                    // 1 ms left rounds up to 1 s
    d = rmPolicyMaySend(e, 1, t0 + 9000);
    TEST_ASSERT_EQUAL_UINT32(1, d.retryS);                    // exactly 1000 ms left
    d = rmPolicyMaySend(e, 1, t0 + 8999);
    TEST_ASSERT_EQUAL_UINT32(2, d.retryS);                    // 1001 ms left
    d = rmPolicyMaySend(e, 1, t0 + 10000);                    // boundary: out of the cooldown
    TEST_ASSERT_TRUE(d.allowed);
    TEST_ASSERT_EQUAL_INT(RM_POL_OK, d.reason);
    TEST_ASSERT_EQUAL_UINT32(0, d.retryS);
}

// BF-01 (D3): the strict argument defaults to ON (today's behaviour); OFF skips budget, cooldown and
// the one-shot force completely and reports nothing to wait for.
static void test_policy_strict_off_skips_budget_cooldown_and_one_shot(void)
{
    const uint32_t now = 1000000;
    RmPolEntry two[2] = {mk(now - 1000), mk(now - 2000)};  // two unanswered, 1-2 s old: budget AND cooldown
    RmPolDecision d = rmPolicyMaySend(two, 2, now);        // default = strict ON
    TEST_ASSERT_FALSE(d.allowed);
    d = rmPolicyMaySend(two, 2, now, RM_POLICY_LIMIT_UNPROVEN, false, false, true);
    TEST_ASSERT_FALSE(d.allowed);
    TEST_ASSERT_EQUAL_INT(RM_POL_LIMIT, d.reason);

    d = rmPolicyMaySend(two, 2, now, RM_POLICY_LIMIT_UNPROVEN, false, false, false);
    TEST_ASSERT_TRUE(d.allowed);
    TEST_ASSERT_EQUAL_INT(RM_POL_OK, d.reason);
    TEST_ASSERT_EQUAL_UINT32(0, d.retryS);
    TEST_ASSERT_FALSE(d.canForce);
    TEST_ASSERT_FALSE(d.usedForce);

    // an armed one-shot is not spent while the policy is off (the caller would disarm it on usedForce)
    RmPolEntry old[2] = {mk(now - 20000), mk(now - 30000)};  // out of the cooldown, budget used up
    d = rmPolicyMaySend(old, 2, now, RM_POLICY_LIMIT_UNPROVEN, true, true, true);
    TEST_ASSERT_TRUE(d.allowed && d.usedForce);
    d = rmPolicyMaySend(old, 2, now, RM_POLICY_LIMIT_UNPROVEN, true, true, false);
    TEST_ASSERT_TRUE(d.allowed);
    TEST_ASSERT_FALSE(d.usedForce);
}

static void test_policy_two_unanswered_inside_90s_lock_the_third(void)
{
    const uint32_t now = 1000000;
    // one unanswered send, 20 s old: allowed (second try)
    RmPolEntry one[1] = {mk(now - 20000)};
    TEST_ASSERT_TRUE(rmPolicyMaySend(one, 1, now).allowed);
    TEST_ASSERT_EQUAL_UINT8(1, rmPolicyMaySend(one, 1, now).unanswered);

    // two unanswered, 30 s and 15 s old: the third is refused until the OLDER one leaves the window
    RmPolEntry two[2] = {mk(now - 15000), mk(now - 30000)};
    RmPolDecision d = rmPolicyMaySend(two, 2, now);
    TEST_ASSERT_FALSE(d.allowed);
    TEST_ASSERT_EQUAL_INT(RM_POL_LIMIT, d.reason);
    TEST_ASSERT_EQUAL_UINT8(2, d.unanswered);
    TEST_ASSERT_EQUAL_UINT32((RM_POLICY_WINDOW_MS - 30000u) / 1000u, d.retryS);  // window - 30 s

    // order of the entries must not matter
    RmPolEntry two_r[2] = {mk(now - 30000), mk(now - 15000)};
    d = rmPolicyMaySend(two_r, 2, now);
    TEST_ASSERT_EQUAL_UINT32((RM_POLICY_WINDOW_MS - 30000u) / 1000u, d.retryS);

    // boundary: the older one is exactly RM_POLICY_WINDOW_MS old -> out of the window -> one unanswered left -> allowed
    d = rmPolicyMaySend(two, 2, now + (RM_POLICY_WINDOW_MS - 30000u));
    TEST_ASSERT_TRUE(d.allowed);
    TEST_ASSERT_EQUAL_UINT8(1, d.unanswered);
    // 1 ms before: still locked, 1 s to wait
    d = rmPolicyMaySend(two, 2, now + (RM_POLICY_WINDOW_MS - 30000u) - 1u);
    TEST_ASSERT_FALSE(d.allowed);
    TEST_ASSERT_EQUAL_INT(RM_POL_LIMIT, d.reason);
    TEST_ASSERT_EQUAL_UINT32(1, d.retryS);
}

static void test_policy_three_and_more_unanswered_wait_for_enough_to_leave(void)
{
    const uint32_t now = 2000000;
    // ages 80 s, 50 s, 20 s (all unanswered, e.g. the policy was bypassed by an older firmware)
    RmPolEntry e[3] = {mk(now - 20000), mk(now - 80000), mk(now - 50000)};
    RmPolDecision d = rmPolicyMaySend(e, 3, now);
    TEST_ASSERT_FALSE(d.allowed);
    TEST_ASSERT_EQUAL_UINT8(3, d.unanswered);
    // two must leave (80 s and 50 s) before only one is left: the 50 s one leaves after 100 s
    TEST_ASSERT_EQUAL_UINT32((RM_POLICY_WINDOW_MS - 50000u) / 1000u, d.retryS);
    TEST_ASSERT_TRUE(rmPolicyMaySend(e, 3, now + (RM_POLICY_WINDOW_MS - 50000u)).allowed);
    TEST_ASSERT_FALSE(rmPolicyMaySend(e, 3, now + (RM_POLICY_WINDOW_MS - 50000u) - 1u).allowed);
}

static void test_policy_answered_and_aged_out_do_not_count(void)
{
    const uint32_t now = 3000000;
    // verified ok / verified err are answered; 150 s old and expired ones left the window
    RmPolEntry e[4] = {mk(now - 20000, true, true, false), mk(now - 25000, true, true, true),
                       mk(now - RM_POLICY_WINDOW_MS), mk(now - RM_POLICY_WINDOW_MS - 50000u, false, false, false, true)};
    RmPolDecision d = rmPolicyMaySend(e, 4, now);
    TEST_ASSERT_TRUE(d.allowed);
    TEST_ASSERT_EQUAL_UINT8(0, d.unanswered);
    // an unverified reply is NOT an answer (it could be forged): it still counts
    RmPolEntry u[2] = {mk(now - 30000, true, false), mk(now - 20000)};
    d = rmPolicyMaySend(u, 2, now);
    TEST_ASSERT_FALSE(d.allowed);
    TEST_ASSERT_EQUAL_INT(RM_POL_LIMIT, d.reason);
    // one ms inside the window still counts, exactly the window does not
    RmPolEntry b[2] = {mk(now - (RM_POLICY_WINDOW_MS - 1u)), mk(now - 5000)};
    TEST_ASSERT_FALSE(rmPolicyMaySend(b, 2, now).allowed);
    RmPolEntry c[2] = {mk(now - RM_POLICY_WINDOW_MS), mk(now - 5000)};
    d = rmPolicyMaySend(c, 2, now);
    TEST_ASSERT_EQUAL_UINT8(1, d.unanswered);               // only the 5 s one counts
    TEST_ASSERT_EQUAL_INT(RM_POL_COOLDOWN, d.reason);       // ... and it is inside the spacing, not the limit
}

static void test_policy_cooldown_and_limit_combine_to_the_longer_wait(void)
{
    const uint32_t now = 4000000;
    // two unanswered, newest 2 s old (cooldown 8 s left), oldest 145 s old (limit frees in 5 s)
    RmPolEntry e[2] = {mk(now - 2000), mk(now - (RM_POLICY_WINDOW_MS - 5000u))};
    RmPolDecision d = rmPolicyMaySend(e, 2, now);
    TEST_ASSERT_FALSE(d.allowed);
    TEST_ASSERT_EQUAL_UINT32(8, d.retryS);   // the spacing is the longer wait
    TEST_ASSERT_EQUAL_INT(RM_POL_LIMIT, d.reason);
    // answered newest send 2 s ago + one unanswered old send: spacing only
    RmPolEntry f[2] = {mk(now - 2000, true, true), mk(now - 85000)};
    d = rmPolicyMaySend(f, 2, now);
    TEST_ASSERT_EQUAL_INT(RM_POL_COOLDOWN, d.reason);
    TEST_ASSERT_EQUAL_UINT32(8, d.retryS);
}

static void test_policy_across_millis_wrap(void)
{
    // sends shortly before the 2^32 wrap, the check shortly after it: ages are unsigned differences
    const uint32_t s1 = 0xFFFFFFFFu - 20000u;   // 20 s before the wrap (ms 4294947295)
    const uint32_t s2 = 0xFFFFFFFFu - 5000u;    // 5 s before
    RmPolEntry e[2] = {mk(s2), mk(s1)};
    // now = 10 s after the wrap: ages 15001 and 30001 ms
    const uint32_t now = 10000u - 1u;           // age(s2) = 5000 + 10000 = 15000 ms
    RmPolDecision d = rmPolicyMaySend(e, 2, now);
    TEST_ASSERT_FALSE(d.allowed);
    TEST_ASSERT_EQUAL_INT(RM_POL_LIMIT, d.reason);
    // oldest = s1 at age 30000 (s1 + 30000 wraps to 9999): 120 s to go
    TEST_ASSERT_EQUAL_UINT32((RM_POLICY_WINDOW_MS - 30000u) / 1000u, d.retryS);
    // 120 s later (now + (RM_POLICY_WINDOW_MS - 30000u), wrapped past 0 again nowhere) the oldest left the window
    TEST_ASSERT_TRUE(rmPolicyMaySend(e, 2, now + (RM_POLICY_WINDOW_MS - 30000u)).allowed);

    // cooldown boundary exactly over the wrap
    RmPolEntry w[1] = {mk(0xFFFFFFFFu - 4999u, true, true)};   // sent 5000 ms before the wrap point
    TEST_ASSERT_FALSE(rmPolicyMaySend(w, 1, 4999).allowed);     // age 9999
    TEST_ASSERT_TRUE(rmPolicyMaySend(w, 1, 5000).allowed);      // age 10000

    // an expired flag guards the one case unsigned math can not: an entry 49.7 days old looks young again
    RmPolEntry old[2] = {mk(1000, false, false, false, true), mk(2000, false, false, false, true)};
    TEST_ASSERT_TRUE(rmPolicyMaySend(old, 2, 3000u).allowed);   // expired: out, whatever the age looks like
    // (the same entries without the flag would be 1 ms apart and "young": limit)
    RmPolEntry young[2] = {mk(1000), mk(2000)};
    TEST_ASSERT_FALSE(rmPolicyMaySend(young, 2, 3000).allowed);
}

static void test_policy_entry_cap_is_safe(void)
{
    RmPolEntry many[20];
    for (int i = 0; i < 20; i++)
        many[i] = mk(1000000u - (uint32_t)i * 1000u);
    const RmPolDecision d = rmPolicyMaySend(many, 20, 1000000u);  // must not overrun the internal array
    TEST_ASSERT_FALSE(d.allowed);
    TEST_ASSERT_TRUE(d.unanswered <= RM_POLICY_MAX_ENTRIES);
}

static void test_auto_sync_is_conditional(void)
{
    TEST_ASSERT_TRUE(rmPolicyNeedSync(false, false, false));   // no clock, no mark: sync first
    TEST_ASSERT_FALSE(rmPolicyNeedSync(true, false, false));   // trusted clock: ctr = time is enough
    TEST_ASSERT_FALSE(rmPolicyNeedSync(false, true, false));   // learnt mark: ctr = mark + 1
    TEST_ASSERT_FALSE(rmPolicyNeedSync(true, true, false));
    TEST_ASSERT_FALSE(rmPolicyNeedSync(false, false, true));   // the sync itself never triggers a sync
}

// ---- chain of an automatic sync ---------------------------------------------------------------------------

// rmPendingDecide(syncVerified, syncReplied, syncExpired, syncGone, ageMs, sinceVerifiedMs)
static void test_pending_decision_table(void)
{
    // no reply yet: wait until 75 s, then drop
    TEST_ASSERT_EQUAL_INT(RM_PEND_WAIT, rmPendingDecide(false, false, false, false, 0, 0));
    TEST_ASSERT_EQUAL_INT(RM_PEND_WAIT, rmPendingDecide(false, false, false, false, RM_NOANSWER_MS - 1, 0));
    TEST_ASSERT_EQUAL_INT(RM_PEND_DROP, rmPendingDecide(false, false, false, false, RM_NOANSWER_MS, 0));
    TEST_ASSERT_EQUAL_INT(RM_PEND_DROP, rmPendingDecide(false, false, false, false, 400000, 0));
    // verified: send only 10.5 s after the verified reply
    TEST_ASSERT_EQUAL_INT(RM_PEND_WAIT, rmPendingDecide(true, true, false, false, 4000, 0));
    TEST_ASSERT_EQUAL_INT(RM_PEND_WAIT, rmPendingDecide(true, true, false, false, 14000, 10499));
    TEST_ASSERT_EQUAL_INT(RM_PEND_SEND, rmPendingDecide(true, true, false, false, 14500, 10500));
    TEST_ASSERT_EQUAL_INT(RM_PEND_SEND, rmPendingDecide(true, true, false, false, 90000, 60000));
    // gone or expired: drop, whatever else is true
    TEST_ASSERT_EQUAL_INT(RM_PEND_DROP, rmPendingDecide(false, false, false, true, 1000, 0));
    TEST_ASSERT_EQUAL_INT(RM_PEND_DROP, rmPendingDecide(true, true, false, true, 20000, 20000));
    TEST_ASSERT_EQUAL_INT(RM_PEND_DROP, rmPendingDecide(false, false, true, false, 1000, 0));
    TEST_ASSERT_EQUAL_INT(RM_PEND_DROP, rmPendingDecide(true, true, true, false, 20000, 20000));
    // an unverified reply is no answer: it waits like silence and drops at 75 s
    TEST_ASSERT_EQUAL_INT(RM_PEND_WAIT, rmPendingDecide(false, true, false, false, RM_NOANSWER_MS - 1, 0));
    TEST_ASSERT_EQUAL_INT(RM_PEND_DROP, rmPendingDecide(false, true, false, false, RM_NOANSWER_MS, 0));
}

// Regression: a reply to the sync that does NOT verify (garbled or forged "RM1 0 ...") set replied=1,
// verified=0. The old logic only dropped an entry that had NOT replied, so the chain kept the target's key
// and the single pending slot forever and every later send got "busy".
static void test_unverified_sync_reply_does_not_hang_the_chain(void)
{
    const RmPendAction a = rmPendingDecide(false /*verified*/, true /*replied*/, false, false, RM_NOANSWER_MS, 0);
    TEST_ASSERT_EQUAL_INT_MESSAGE(RM_PEND_DROP, a, "unverified reply must not hold the chain past RM_NOANSWER_MS");
    // and far later (the old code would still say WAIT here)
    TEST_ASSERT_EQUAL_INT(RM_PEND_DROP, rmPendingDecide(false, true, false, false, 3600000u, 0));
}

static void test_pending_decision_across_millis_wrap(void)
{
    // sync sent 20 s before the wrap, verified 10 s before it: ages are unsigned differences
    const uint32_t syncMs = 0xFFFFFFFFu - 20000u + 1u;   // 2^32 - 20000
    const uint32_t verMs = 0xFFFFFFFFu - 10000u + 1u;    // 2^32 - 10000
    uint32_t now = 499;                                  // 500 ms after the wrap point
    TEST_ASSERT_EQUAL_INT(RM_PEND_WAIT, rmPendingDecide(true, true, false, false, now - syncMs, now - verMs));  // 10499
    now = 500;
    TEST_ASSERT_EQUAL_INT(RM_PEND_SEND, rmPendingDecide(true, true, false, false, now - syncMs, now - verMs));  // 10500
    // silence across the wrap: RM_NOANSWER_MS - 1 vs RM_NOANSWER_MS
    now = (uint32_t)(syncMs + RM_NOANSWER_MS - 1u);
    TEST_ASSERT_EQUAL_INT(RM_PEND_WAIT, rmPendingDecide(false, false, false, false, now - syncMs, 0));
    now = (uint32_t)(syncMs + RM_NOANSWER_MS);
    TEST_ASSERT_EQUAL_INT(RM_PEND_DROP, rmPendingDecide(false, false, false, false, now - syncMs, 0));
}

static void test_chain_error_sentences(void)
{
    const char *toks[] = {"nosync", "lost", "limit", "busy", "send", "store", "ctr", "dst", "cmd"};
    const char *generic = rmErrTokenMessage("no such token at all");
    for (size_t i = 0; i < sizeof(toks) / sizeof(toks[0]); i++)
    {
        TEST_ASSERT_TRUE_MESSAGE(strcmp(rmErrTokenMessage(toks[i]), generic) != 0, toks[i]);
        // a static token pointer that outlives a stack buffer
        char buf[16];
        snprintf(buf, sizeof(buf), "%s", toks[i]);
        const char *st = rmTokenStatic(buf, "send");
        TEST_ASSERT_TRUE(st != buf);
        TEST_ASSERT_EQUAL_STRING(toks[i], st);
    }
    TEST_ASSERT_EQUAL_STRING("send", rmTokenStatic("zzz", "send"));
    TEST_ASSERT_EQUAL_STRING("send", rmTokenStatic(nullptr, "send"));
    TEST_ASSERT_NOT_NULL(strstr(rmErrTokenMessage("nosync"), "no answer"));
    TEST_ASSERT_NOT_NULL(strstr(rmErrTokenMessage("nosync"), "not sent"));
}

// ---- status token -----------------------------------------------------------------------------------------

static RmSwitches sw(unsigned bits, bool ledSupported)
{
    RmSwitches s;
    s.gps = bits & 1;
    s.track = bits & 2;
    s.display = bits & 4;
    s.mesh = bits & 8;
    s.gateway = bits & 16;
    s.led = bits & 32;
    s.ledSupported = ledSupported;
    return s;
}

static void test_status_token_letters_and_order(void)
{
    char t[16];
    TEST_ASSERT_EQUAL_UINT(8, rmStatusToken(t, sizeof(t), sw(0x3F, true)));
    TEST_ASSERT_EQUAL_STRING("s=GTDMWL", t);
    TEST_ASSERT_EQUAL_UINT(8, rmStatusToken(t, sizeof(t), sw(0, true)));
    TEST_ASSERT_EQUAL_STRING("s=gtdmwl", t);
    TEST_ASSERT_EQUAL_UINT(8, rmStatusToken(t, sizeof(t), sw(1 | 8, true)));
    TEST_ASSERT_EQUAL_STRING("s=GtdMwl", t);  // gps on, mesh on
    // no LED on this board: the led letter is omitted
    TEST_ASSERT_EQUAL_UINT(7, rmStatusToken(t, sizeof(t), sw(0x3F, false)));
    TEST_ASSERT_EQUAL_STRING("s=GTDMW", t);
    TEST_ASSERT_EQUAL_UINT(7, rmStatusToken(t, sizeof(t), sw(0x20 | 4, false)));  // led bit ignored
    TEST_ASSERT_EQUAL_STRING("s=gtDmw", t);
    // buffer too small: nothing written past n, 0 returned
    char small[8];
    memset(small, 'x', sizeof(small));
    TEST_ASSERT_EQUAL_UINT(0, rmStatusToken(small, 7, sw(0x3F, true)));
    TEST_ASSERT_EQUAL_UINT(0, rmStatusToken(nullptr, 7, sw(0, true)));
}

static void test_status_token_round_trip_all_combinations(void)
{
    for (int led = 0; led < 2; led++)
        for (unsigned bits = 0; bits < 64; bits++)
        {
            if (!led && (bits & 32))
                continue;  // the led bit only exists on boards with an LED
            const int txCur = (int)(bits % 24) - 2;
            char res[96];
            rmFormatStatus(res, sizeof(res), "4.40a", 125, 87, 212, sw(bits, led), txCur, 2, 22, false);
            RmStatusInfo o;
            TEST_ASSERT_TRUE_MESSAGE(rmStatusParse(res, o), res);
            TEST_ASSERT_TRUE_MESSAGE(o.haveS, res);
            TEST_ASSERT_TRUE_MESSAGE(o.haveP, res);
            TEST_ASSERT_EQUAL_INT_MESSAGE(txCur, o.cur, res);
            TEST_ASSERT_EQUAL_INT_MESSAGE(2, o.min, res);
            TEST_ASSERT_EQUAL_INT_MESSAGE(22, o.max, res);
            TEST_ASSERT_NULL_MESSAGE(strstr(res, "pmin="), res);
            TEST_ASSERT_NULL_MESSAGE(strstr(res, "led="), res);
            TEST_ASSERT_EQUAL_MESSAGE(led != 0, o.ledSupported, res);
            for (unsigned i = 0; i < 5; i++)
                TEST_ASSERT_EQUAL_INT_MESSAGE((bits >> i) & 1, o.sw[i], res);
            if (led)
                TEST_ASSERT_EQUAL_INT_MESSAGE((bits >> 5) & 1, o.sw[5], res);
            else
                TEST_ASSERT_EQUAL_INT_MESSAGE(-1, o.sw[5], res);  // unknown, not "off"
        }
}

static void test_status_format_shape(void)
{
    char res[96];
    const size_t n = rmFormatStatus(res, sizeof(res), "4.40a", 125, 87, 212, sw(1 | 4 | 32, true), 17, 2, 22, false);
    TEST_ASSERT_EQUAL_STRING("ok v=4.40a up=125 bat=87 heap=212 s=GtDmwL p=17/2/22 rs=0", res);
    TEST_ASSERT_EQUAL_UINT(strlen(res), n);
    // board without LED: no L letter
    rmFormatStatus(res, sizeof(res), "4.40a", 125, 87, 212, sw(1 | 4, false), 17, 2, 22, false);
    TEST_ASSERT_EQUAL_STRING("ok v=4.40a up=125 bat=87 heap=212 s=GtDmw p=17/2/22 rs=0", res);
    // only the compact form: no led=, pmin=, gw= or mesh= field, with or without an LED
    for (int led = 0; led < 2; led++)
    {
        rmFormatStatus(res, sizeof(res), "4.40a", 125, 87, 212, sw(0x1F, led != 0), 17, 2, 22, false);
        TEST_ASSERT_NULL(strstr(res, " led="));
        TEST_ASSERT_NULL(strstr(res, " pmin="));
        TEST_ASSERT_NULL(strstr(res, "gw="));
        TEST_ASSERT_NULL(strstr(res, "mesh="));
        TEST_ASSERT_NULL(strstr(res, "22/"));
    }
}

static void test_status_worst_case_length_fits_the_reply(void)
{
    // largest value of every field: millis()/60000 is at most 71582 (2^32 ms), battery 100, heap in kB
    // 4 digits, a signed TX power of 2 digits on both sides, 5 character version, LED present
    char res[160];
    size_t worst = 0;
    const int curs[] = {-99, -20, -9, 0, 9, 22, 99};
    const int mins[] = {-99, 0, 2, 99};
    const int maxs[] = {0, 9, 22, 99};
    const uint32_t ups[] = {0, 71582u, 99999u};
    for (unsigned bits = 0; bits < 64; bits += 63)  // all on, all off
        for (size_t a = 0; a < sizeof(curs) / sizeof(curs[0]); a++)
            for (size_t m = 0; m < sizeof(mins) / sizeof(mins[0]); m++)
                for (size_t b = 0; b < sizeof(maxs) / sizeof(maxs[0]); b++)
                    for (size_t c = 0; c < sizeof(ups) / sizeof(ups[0]); c++)
                    {
                        const size_t n = rmFormatStatus(res, sizeof(res), "4.40a", ups[c], 100, 9999, sw(bits, true),
                                                        curs[a], mins[m], maxs[b], false);
                        TEST_ASSERT_EQUAL_UINT(strlen(res), n);
                        if (n > worst)
                            worst = n;
                    }
    printf("status worst case: %u of %d\n", (unsigned)worst, RM_MAX_RESULT_REPLY);
    TEST_ASSERT_TRUE(worst <= RM_MAX_RESULT_REPLY);
    // the exact worst string, so a field change shows up here first
    rmFormatStatus(res, sizeof(res), "4.40a", 99999u, 100, 9999, sw(0, true), -99, -99, 99, false);
    TEST_ASSERT_EQUAL_STRING("ok v=4.40a up=99999 bat=100 heap=9999 s=gtdmwl p=-99/-99/99 rs=0", res);
    TEST_ASSERT_EQUAL_UINT(64, strlen(res));
    TEST_ASSERT_EQUAL_UINT(64, worst);
    TEST_ASSERT_TRUE(worst <= RM_MAX_RESULT_REPLY);

    // the worst a real board can report: TX power -20..22
    rmFormatStatus(res, sizeof(res), "4.40a", 71582u, 100, 9999, sw(0, true), -20, 2, 22, false);
    TEST_ASSERT_EQUAL_STRING("ok v=4.40a up=71582 bat=100 heap=9999 s=gtdmwl p=-20/2/22 rs=0", res);
    TEST_ASSERT_EQUAL_UINT(62, strlen(res));

    // out-of-range inputs are clamped, the length stays bounded
    rmFormatStatus(res, sizeof(res), "4.40a", 71582u, 100, 9999, sw(63, true), -1000, -1000, 1000, false);
    TEST_ASSERT_TRUE(strlen(res) <= RM_MAX_RESULT_REPLY);
    TEST_ASSERT_NOT_NULL(strstr(res, "p=-99/-99/99"));
}

static void test_status_rs_token(void)
{
    char res[96];
    rmFormatStatus(res, sizeof(res), "4.40a", 125, 87, 212, sw(1 | 4 | 32, true), 17, 2, 22, true);
    TEST_ASSERT_EQUAL_STRING("ok v=4.40a up=125 bat=87 heap=212 s=GtDmwL p=17/2/22 rs=1", res);
    RmStatusInfo o;
    TEST_ASSERT_TRUE(rmStatusParse(res, o));  // the parser ignores rs=, s= and p= still read
    TEST_ASSERT_EQUAL_INT(17, o.cur);
    TEST_ASSERT_EQUAL_INT(22, o.max);
    TEST_ASSERT_EQUAL_INT(1, o.sw[0]);
    // worst case with rs=1 is as long as with rs=0 and far below the cap
    rmFormatStatus(res, sizeof(res), "4.40a", 99999u, 100, 9999, sw(0, true), -99, -99, 99, true);
    TEST_ASSERT_EQUAL_STRING("ok v=4.40a up=99999 bat=100 heap=9999 s=gtdmwl p=-99/-99/99 rs=1", res);
    TEST_ASSERT_EQUAL_UINT(64, strlen(res));
    // a truncating buffer still never overruns
    memset(res, 'x', sizeof(res));
    const size_t n = rmFormatStatus(res, 60, "4.40a", 99999u, 100, 9999, sw(0, true), -99, -99, 99, true);
    TEST_ASSERT_TRUE(n <= 59);
    TEST_ASSERT_EQUAL_CHAR('x', res[60]);
}

static void test_status_format_never_overruns_a_small_buffer(void)
{
    char res[24];
    memset(res, 'x', sizeof(res));
    const size_t n = rmFormatStatus(res, 20, "4.40a", 71582u, 100, 9999, sw(63, true), -99, -99, 99, false);
    TEST_ASSERT_TRUE(n <= 19);
    TEST_ASSERT_EQUAL_UINT(strlen(res), n);
    TEST_ASSERT_EQUAL_CHAR('x', res[20]);  // nothing past n bytes
    TEST_ASSERT_EQUAL_UINT(0, rmFormatStatus(res, 0, "4.40a", 1, 1, 1, sw(0, true), 0, 0, 0, false));
    TEST_ASSERT_EQUAL_UINT(0, rmFormatStatus(nullptr, 10, "4.40a", 1, 1, 1, sw(0, true), 0, 0, 0, false));
}

static void test_status_parse_old_forms_are_rejected(void)
{
    RmStatusInfo o;
    // the retired gw=/mesh=/led= form carries no s= token: not a status result any more
    TEST_ASSERT_FALSE(rmStatusParse("ok v=4.40a up=125 bat=87 heap=212 gw=0 mesh=1", o));
    TEST_ASSERT_FALSE(rmStatusParse("ok v=4.40a up=125 bat=87 heap=212 gw=1 mesh=1 led=0", o));
    TEST_ASSERT_FALSE(rmStatusParse("ok v=4.40a up=125 bat=87 heap=212 led=1", o));
    TEST_ASSERT_FALSE(rmStatusParse("ok v=4.40a up=125 bat=87 heap=212 p=17/2/22", o));  // no s=
    // the compact form still parses; a stray old field next to s= is ignored, never read
    TEST_ASSERT_TRUE(rmStatusParse("ok v=4.40a up=125 bat=87 heap=212 s=GTDMWL p=17/2/22", o));
    TEST_ASSERT_TRUE(o.haveS);
    TEST_ASSERT_TRUE(o.haveP);
    TEST_ASSERT_EQUAL_INT(17, o.cur);
    TEST_ASSERT_EQUAL_INT(2, o.min);
    TEST_ASSERT_EQUAL_INT(22, o.max);
    TEST_ASSERT_TRUE(o.ledSupported);
    TEST_ASSERT_TRUE(rmStatusParse("ok v=4.40a s=gtdmw gw=1 mesh=1 led=1 pmin=2", o));
    TEST_ASSERT_EQUAL_INT(0, o.sw[4]);
    TEST_ASSERT_EQUAL_INT(0, o.sw[3]);
    TEST_ASSERT_EQUAL_INT(-1, o.sw[5]);
    TEST_ASSERT_FALSE(o.ledSupported);
    // not a status result / malformed tokens
    TEST_ASSERT_FALSE(rmStatusParse("ok sent", o));
    TEST_ASSERT_FALSE(rmStatusParse("err failed", o));
    TEST_ASSERT_FALSE(rmStatusParse(nullptr, o));
    TEST_ASSERT_FALSE(rmStatusParse("ok v=4.40a s=GTDM", o));        // wrong letter count
    TEST_ASSERT_FALSE(rmStatusParse("ok v=4.40a s=TGDMW", o));       // wrong order
    TEST_ASSERT_FALSE(rmStatusParse("ok v=4.40a s=GTDMWLX", o));
    TEST_ASSERT_TRUE(rmStatusParse("ok v=4.40a s=GTDMW p=x/y", o));  // bad p= ignored, not fatal
    TEST_ASSERT_FALSE(o.haveP);
    TEST_ASSERT_TRUE(rmStatusParse("ok v=4.40a s=GTDMW p=-3/0/22", o));
    TEST_ASSERT_TRUE(o.haveP);
    TEST_ASSERT_EQUAL_INT(-3, o.cur);
    TEST_ASSERT_EQUAL_INT(0, o.min);
    TEST_ASSERT_EQUAL_INT(22, o.max);
    TEST_ASSERT_FALSE(o.ledSupported);  // 5 letters: no LED on that board
    // the retired 2-part form and a 4th '/' field are rejected (still a status result)
    TEST_ASSERT_TRUE(rmStatusParse("ok v=4.40a s=GTDMW p=17/22", o));
    TEST_ASSERT_FALSE(o.haveP);
    TEST_ASSERT_TRUE(rmStatusParse("ok v=4.40a s=GTDMW p=2/22/2/1", o));
    TEST_ASSERT_FALSE(o.haveP);
}

static void test_radio_p_token_parse(void)
{
    int c = 0, mn = 0, mx = 0;
    TEST_ASSERT_TRUE(rmRadioPParse("ok f=433.175 sf=11 cr=5 bw=250 p=10/2/22", &c, &mn, &mx));
    TEST_ASSERT_EQUAL_INT(10, c);
    TEST_ASSERT_EQUAL_INT(2, mn);
    TEST_ASSERT_EQUAL_INT(22, mx);
    TEST_ASSERT_TRUE(rmRadioPParse("ok f=999.999 sf=99 cr=99 bw=999.99 p=-99/-99/-99", &c, &mn, &mx));
    TEST_ASSERT_EQUAL_INT(-99, mn);
    TEST_ASSERT_FALSE(rmRadioPParse("ok f=433.175 sf=11 cr=5 bw=250 p=10/22", &c, &mn, &mx));  // 2-part
    TEST_ASSERT_FALSE(rmRadioPParse("ok f=433.175 sf=11 cr=5 bw=250", &c, &mn, &mx));
    TEST_ASSERT_FALSE(rmRadioPParse("ok f=1 p=1/2/3/4", &c, &mn, &mx));
    TEST_ASSERT_FALSE(rmRadioPParse("err range", &c, &mn, &mx));
    TEST_ASSERT_FALSE(rmRadioPParse(nullptr, &c, &mn, &mx));
}

static void test_tx_range_from_reply_selection(void)
{
    int mn = -1, mx = -1;
    TEST_ASSERT_TRUE(rmTxRangeFromReply("status", "ok v=4.40a s=GtDMwL p=17/2/22", &mn, &mx));
    TEST_ASSERT_EQUAL_INT(2, mn);
    TEST_ASSERT_EQUAL_INT(22, mx);
    mn = mx = -1;
    TEST_ASSERT_TRUE(rmTxRangeFromReply("radio", "ok f=433.175 sf=11 cr=5 bw=250 p=10/2/22", &mn, &mx));
    TEST_ASSERT_EQUAL_INT(2, mn);
    TEST_ASSERT_EQUAL_INT(22, mx);
    mn = mx = -1;
    TEST_ASSERT_TRUE(rmTxRangeFromReply("txpower 1", "err range 2..22", &mn, &mx));
    TEST_ASSERT_EQUAL_INT(2, mn);
    TEST_ASSERT_EQUAL_INT(22, mx);
    TEST_ASSERT_FALSE(rmTxRangeFromReply("txpower 5", "ok txpower=5", &mn, &mx));

    mn = mx = -1;
    TEST_ASSERT_FALSE(rmTxRangeFromReply("sens", "ok t=21.4 h=45 p=1013.2 t2=-", &mn, &mx));
    TEST_ASSERT_FALSE(rmTxRangeFromReply("maxhop", "ok t=3 p=2", &mn, &mx));
    TEST_ASSERT_FALSE(rmTxRangeFromReply("maxhop", "ok t=3 p=2/2/22", &mn, &mx));
    TEST_ASSERT_FALSE(rmTxRangeFromReply("sens", "ok p=1/2/3", &mn, &mx));
    TEST_ASSERT_FALSE(rmTxRangeFromReply("status", "ok v=4.40a s=GtDMwL p=17/22", &mn, &mx));
    TEST_ASSERT_FALSE(rmTxRangeFromReply("statusx", "ok v=4.40a s=GtDMwL p=17/2/22", &mn, &mx));
    TEST_ASSERT_FALSE(rmTxRangeFromReply("radios", "ok f=433.175 p=10/2/22", &mn, &mx));
    TEST_ASSERT_FALSE(rmTxRangeFromReply("txpower 1", "err range 5..2", &mn, &mx));
    TEST_ASSERT_FALSE(rmTxRangeFromReply(nullptr, "err range 2..22", &mn, &mx));
    TEST_ASSERT_FALSE(rmTxRangeFromReply("txpower 1", nullptr, &mn, &mx));
    TEST_ASSERT_FALSE(rmTxRangeFromReply("txpower 1", "err range 2..22", nullptr, &mx));
    TEST_ASSERT_EQUAL_INT(-1, mn); // never written on a refusal
    TEST_ASSERT_EQUAL_INT(-1, mx);
}

static void test_err_range_parse(void)
{
    int mn = 0, mx = 0;
    TEST_ASSERT_TRUE(rmErrRangeParse("err range 2..22", &mn, &mx));
    TEST_ASSERT_EQUAL_INT(2, mn);
    TEST_ASSERT_EQUAL_INT(22, mx);
    TEST_ASSERT_TRUE(rmErrRangeParse("err range 0..14", &mn, &mx));
    TEST_ASSERT_EQUAL_INT(14, mx);
    TEST_ASSERT_FALSE(rmErrRangeParse("err range", &mn, &mx));
    TEST_ASSERT_FALSE(rmErrRangeParse("err range 2-22", &mn, &mx));
    TEST_ASSERT_FALSE(rmErrRangeParse("err range 2..22x", &mn, &mx));
    TEST_ASSERT_FALSE(rmErrRangeParse("err blocked", &mn, &mx));
    TEST_ASSERT_FALSE(rmErrRangeParse(nullptr, &mn, &mx));
}

static void test_tx_range_table_learn_get_evict(void)
{
    RmTxRange t[RM_TXRANGE_MAX];
    memset(t, 0, sizeof(t));
    int mn = -1, mx = -1;
    TEST_ASSERT_FALSE(rmTxRangeGet(t, RM_TXRANGE_MAX, "DK5EN-90", &mn, &mx));
    TEST_ASSERT_TRUE(rmTxRangeLearn(t, RM_TXRANGE_MAX, "DK5EN-90", 2, 22, 100));
    TEST_ASSERT_TRUE(rmTxRangeGet(t, RM_TXRANGE_MAX, "DK5EN-90", &mn, &mx));
    TEST_ASSERT_EQUAL_INT(2, mn);
    TEST_ASSERT_EQUAL_INT(22, mx);
    // relearn overwrites in place
    TEST_ASSERT_TRUE(rmTxRangeLearn(t, RM_TXRANGE_MAX, "DK5EN-90", 0, 14, 200));
    TEST_ASSERT_TRUE(rmTxRangeGet(t, RM_TXRANGE_MAX, "DK5EN-90", &mn, &mx));
    TEST_ASSERT_EQUAL_INT(0, mn);
    TEST_ASSERT_EQUAL_INT(14, mx);
    uint8_t used = 0;
    for (uint8_t i = 0; i < RM_TXRANGE_MAX; i++)
        used += t[i].used ? 1 : 0;
    TEST_ASSERT_EQUAL_UINT8(1, used);
    // malformed values are rejected and change nothing
    TEST_ASSERT_FALSE(rmTxRangeLearn(t, RM_TXRANGE_MAX, "DK5EN-90", 22, 2, 300));
    TEST_ASSERT_FALSE(rmTxRangeLearn(t, RM_TXRANGE_MAX, "DK5EN-90", -100, 22, 300));
    TEST_ASSERT_FALSE(rmTxRangeLearn(t, RM_TXRANGE_MAX, "DK5EN-90", 0, 100, 300));
    TEST_ASSERT_FALSE(rmTxRangeLearn(t, RM_TXRANGE_MAX, "", 0, 22, 300));
    TEST_ASSERT_FALSE(rmTxRangeLearn(t, RM_TXRANGE_MAX, nullptr, 0, 22, 300));
    TEST_ASSERT_FALSE(rmTxRangeLearn(t, RM_TXRANGE_MAX, "DK5EN-1234567", 0, 22, 300));  // overlength
    TEST_ASSERT_TRUE(rmTxRangeGet(t, RM_TXRANGE_MAX, "DK5EN-90", &mn, &mx));
    TEST_ASSERT_EQUAL_INT(14, mx);
    // fill the table, then a ninth target evicts the least recently used one (DK5EN-90, lastUse 200)
    for (int i = 1; i < RM_TXRANGE_MAX; i++)
    {
        char c[12];
        snprintf(c, sizeof(c), "DL1AA-%d", i);
        TEST_ASSERT_TRUE(rmTxRangeLearn(t, RM_TXRANGE_MAX, c, 2, 22, 1000u + (uint32_t)i));
    }
    TEST_ASSERT_TRUE(rmTxRangeLearn(t, RM_TXRANGE_MAX, "DL9ZZ-1", 5, 20, 5000));
    TEST_ASSERT_FALSE(rmTxRangeGet(t, RM_TXRANGE_MAX, "DK5EN-90", &mn, &mx));
    TEST_ASSERT_TRUE(rmTxRangeGet(t, RM_TXRANGE_MAX, "DL1AA-1", &mn, &mx));
    TEST_ASSERT_TRUE(rmTxRangeGet(t, RM_TXRANGE_MAX, "DL9ZZ-1", &mn, &mx));
    TEST_ASSERT_EQUAL_INT(5, mn);
    // forget drops the row
    rmTxRangeForget(t, RM_TXRANGE_MAX, "DL9ZZ-1");
    TEST_ASSERT_FALSE(rmTxRangeGet(t, RM_TXRANGE_MAX, "DL9ZZ-1", &mn, &mx));
}

static void test_tx_power_send_clamp(void)
{
    // RAK range 2..22 learned: 1 refused as `range`, 2 allowed, 22 allowed, 23 refused
    TEST_ASSERT_EQUAL_INT(RM_TXSEND_RANGE, rmTxPowerSendAllowed(true, 2, 22, 1));
    TEST_ASSERT_EQUAL_INT(RM_TXSEND_OK, rmTxPowerSendAllowed(true, 2, 22, 2));
    TEST_ASSERT_EQUAL_INT(RM_TXSEND_OK, rmTxPowerSendAllowed(true, 2, 22, 22));
    TEST_ASSERT_EQUAL_INT(RM_TXSEND_RANGE, rmTxPowerSendAllowed(true, 2, 22, 23));
    TEST_ASSERT_EQUAL_INT(RM_TXSEND_OK, rmTxPowerSendAllowed(true, 2, 20, 17)); // SX127x target: 2..17 and 20
    TEST_ASSERT_EQUAL_INT(RM_TXSEND_RANGE, rmTxPowerSendAllowed(true, 2, 20, 18));
    TEST_ASSERT_EQUAL_INT(RM_TXSEND_RANGE, rmTxPowerSendAllowed(true, 2, 20, 19));
    TEST_ASSERT_EQUAL_INT(RM_TXSEND_OK, rmTxPowerSendAllowed(true, 2, 20, 20));
    // a learned narrower ceiling is honoured, a learned wider one too (the sender's own max is not used)
    TEST_ASSERT_EQUAL_INT(RM_TXSEND_RANGE, rmTxPowerSendAllowed(true, 0, 14, 15));
    TEST_ASSERT_EQUAL_INT(RM_TXSEND_OK, rmTxPowerSendAllowed(true, 0, 30, 30));
    // unknown range: 0..22 allowed, 23 refused
    TEST_ASSERT_EQUAL_INT(RM_TXSEND_RANGE, rmTxPowerSendAllowed(false, 0, 0, 0)); // TXP-MIN-01
    TEST_ASSERT_EQUAL_INT(RM_TXSEND_OK, rmTxPowerSendAllowed(false, 0, 0, 1));
    TEST_ASSERT_EQUAL_INT(RM_TXSEND_OK, rmTxPowerSendAllowed(false, 0, 0, 22));
    TEST_ASSERT_EQUAL_INT(RM_TXSEND_RANGE, rmTxPowerSendAllowed(false, 0, 0, 23));
    TEST_ASSERT_EQUAL_INT(RM_TXSEND_RANGE, rmTxPowerSendAllowed(false, 0, 0, -1));
    TEST_ASSERT_EQUAL_INT(22, RM_TXPOWER_UNKNOWN_MAX);
}

static void test_policy_proven_limit_10_and_11th_refused(void)
{
    const uint32_t now = 4000000;
    RmPolEntry e[RM_POLICY_MAX_ENTRIES];
    for (uint8_t i = 0; i < 9; i++)
        e[i] = mk(now - 11000u - 10000u * i);  // 9 unanswered, newest 11 s old
    RmPolDecision d = rmPolicyMaySend(e, 9, now, RM_POLICY_LIMIT_PROVEN);
    TEST_ASSERT_TRUE(d.allowed);
    e[9] = mk(now - 11000u + 10000u * 0);  // 10th, 11 s old
    d = rmPolicyMaySend(e, 10, now, RM_POLICY_LIMIT_PROVEN);
    TEST_ASSERT_FALSE(d.allowed);
    TEST_ASSERT_EQUAL_INT(RM_POL_LIMIT, d.reason);
    TEST_ASSERT_EQUAL_UINT8(10, d.unanswered);
    // the oldest is 91 s old: it leaves the window in (window - 91) s
    TEST_ASSERT_EQUAL_UINT32((RM_POLICY_WINDOW_MS - 91000u) / 1000u, d.retryS);
    TEST_ASSERT_TRUE(rmPolicyMaySend(e, 10, now + (RM_POLICY_WINDOW_MS - 91000u), RM_POLICY_LIMIT_PROVEN).allowed);
    TEST_ASSERT_FALSE(rmPolicyMaySend(e, 10, now + (RM_POLICY_WINDOW_MS - 91000u) - 1u, RM_POLICY_LIMIT_PROVEN).allowed);
}

static void test_proof_cleared_by_key_change_and_one_shot_rules(void)
{
    RmProof b[RM_PROOF_N];
    memset(b, 0, sizeof(b));
    const uint8_t a[4] = {1, 2, 3, 4}, c[4] = {5, 6, 7, 8};
    RmProof *p = rmProofSetKey(b, "DK5EN-90", a);
    TEST_ASSERT_FALSE(p->oneShot);
    rmProofVerified(b, "DK5EN-90", c);  // a reply under another key proves nothing
    TEST_ASSERT_EQUAL_UINT8(RM_POLICY_LIMIT_UNPROVEN, rmProofLimit(p));
    rmProofVerified(b, "DK5EN-90", a);
    TEST_ASSERT_EQUAL_UINT8(RM_POLICY_LIMIT_PROVEN, rmProofLimit(p));  // proven alone grants 10
    rmProofSetKey(b, "DK5EN-90", a);  // same key: proof stays, nothing armed
    TEST_ASSERT_TRUE(p->proven);
    TEST_ASSERT_FALSE(p->oneShot);
    rmProofSetKey(b, "DK5EN-90", c);  // re-key: proof gone, one-shot armed
    TEST_ASSERT_FALSE(p->proven);
    TEST_ASSERT_TRUE(p->oneShot);
    rmProofForget(b, "DK5EN-90");
    TEST_ASSERT_NULL(rmProofFind(b, "DK5EN-90"));
    TEST_ASSERT_FALSE(rmProofSetKey(b, "DK5EN-90", c)->oneShot);  // forgotten: first key arms nothing

    // spacing is not overridden by the one-shot; an allowed send does not use it
    const uint32_t now = 4000000;
    RmPolEntry e[2] = {mk(now - 5000), mk(now - 15000)};
    RmPolDecision d = rmPolicyMaySend(e, 2, now, 2, true, true);
    TEST_ASSERT_FALSE(d.allowed);
    TEST_ASSERT_TRUE(d.canForce);
    TEST_ASSERT_FALSE(d.usedForce);
    RmPolEntry f[1] = {mk(now - 15000)};
    d = rmPolicyMaySend(f, 1, now, 2, true, true);
    TEST_ASSERT_TRUE(d.allowed);
    TEST_ASSERT_FALSE(d.usedForce);
}

static void test_book_never_evicts_counted_entries_and_goes_busy(void)
{
    const uint32_t now = 4000000;
    RmPolEntry e[12];
    for (uint8_t i = 0; i < 12; i++)
        e[i] = mk(now - 1000u - 5000u * i);
    TEST_ASSERT_EQUAL_INT(-1, rmBookVictim(e, 12, 12, now));  // all counted: busy
    TEST_ASSERT_EQUAL_INT(-2, rmBookVictim(e, 11, 12, now));  // a free slot
    e[7] = mk(now - 30000, true, true, false);                // answered: no longer counts
    e[10] = mk(now - 200000, false, false, false, true);      // expired
    TEST_ASSERT_EQUAL_INT(10, rmBookVictim(e, 12, 12, now));  // the OLDEST non-counting one
    TEST_ASSERT_EQUAL_UINT32(12, RM_POLICY_MAX_ENTRIES);
}

void test_book_room_counts_free_and_stale_slots(void)
{
    RmPolEntry e[12];
    memset(e, 0, sizeof(e));
    for (int i = 0; i < 12; i++)
        e[i].sentMs = 100000u;  // all unanswered, young
    TEST_ASSERT_EQUAL_UINT8(0, rmBookRoom(e, 12, 12, 101000u));
    TEST_ASSERT_EQUAL_UINT8(2, rmBookRoom(e, 10, 12, 101000u));  // two free slots
    e[11].verified = true;  // answered: no longer counts
    TEST_ASSERT_EQUAL_UINT8(1, rmBookRoom(e, 12, 12, 101000u));
    e[10].expired = true;
    TEST_ASSERT_EQUAL_UINT8(2, rmBookRoom(e, 12, 12, 101000u));
    TEST_ASSERT_EQUAL_UINT8(12, rmBookRoom(e, 12, 12, 100000u + RM_POLICY_WINDOW_MS));  // all aged out
}

// The proven budget 10 needs only a proven key; an unproven key (or no entry) stays at 2.
static void test_proof_proven_key_grants_the_proven_limit(void)
{
    RmProof b[RM_PROOF_N];
    memset(b, 0, sizeof(b));
    const uint8_t a[4] = {1, 2, 3, 4}, c[4] = {5, 6, 7, 8};
    RmProof *p = rmProofSetKey(b, "DK5EN-90", a);
    TEST_ASSERT_FALSE(p->proven);
    TEST_ASSERT_EQUAL_UINT8(RM_POLICY_LIMIT_UNPROVEN, rmProofLimit(p));
    TEST_ASSERT_EQUAL_UINT8(RM_POLICY_LIMIT_UNPROVEN, rmProofLimit(nullptr));
    rmProofVerified(b, "DK5EN-90", c);  // a reply under another key proves nothing
    TEST_ASSERT_EQUAL_UINT8(RM_POLICY_LIMIT_UNPROVEN, rmProofLimit(p));
    rmProofVerified(b, "DK5EN-90", a);
    TEST_ASSERT_TRUE(p->proven);
    TEST_ASSERT_EQUAL_UINT8(RM_POLICY_LIMIT_PROVEN, rmProofLimit(p));  // no sync capability needed
    rmProofSetKey(b, "DK5EN-90", a);  // same key: stays proven
    TEST_ASSERT_EQUAL_UINT8(RM_POLICY_LIMIT_PROVEN, rmProofLimit(p));
    // a key change drops the proof
    rmProofSetKey(b, "DK5EN-90", c);
    TEST_ASSERT_FALSE(p->proven);
    TEST_ASSERT_EQUAL_UINT8(RM_POLICY_LIMIT_UNPROVEN, rmProofLimit(p));
    rmProofVerified(b, "DK5EN-90", c);
    TEST_ASSERT_EQUAL_UINT8(RM_POLICY_LIMIT_PROVEN, rmProofLimit(p));
    // forget clears it all
    rmProofForget(b, "DK5EN-90");
    p = rmProofSetKey(b, "DK5EN-90", c);
    TEST_ASSERT_FALSE(p->proven);
    TEST_ASSERT_EQUAL_UINT8(RM_POLICY_LIMIT_UNPROVEN, rmProofLimit(p));
}

// ---- CR-02: stale learnt counter mark ------------------------------------------------------------------------
static RmPolEntry mkSync(uint32_t sentMs, bool replied = false, bool verified = false)
{
    RmPolEntry e = mk(sentMs, replied, verified);
    e.isSync = true;
    return e;
}

static void test_peer_mark_stale_after_two_dead_commands(void)
{
    const uint32_t now = 4000000;
    // none, one dead, two dead (>= 75 s old, no reply at all)
    TEST_ASSERT_EQUAL_UINT8(0, rmPeerMarkMisses(nullptr, 0, now));
    RmPolEntry one[1] = {mk(now - RM_NOANSWER_MS)};
    TEST_ASSERT_EQUAL_UINT8(1, rmPeerMarkMisses(one, 1, now));
    TEST_ASSERT_FALSE_MESSAGE(rmPeerMarkStale(one, 1, now), "one lost frame is no evidence");
    RmPolEntry two[2] = {mk(now - RM_NOANSWER_MS), mk(now - (RM_NOANSWER_MS + 5000u))};
    TEST_ASSERT_TRUE(rmPeerMarkStale(two, 2, now));
    TEST_ASSERT_EQUAL_UINT32(2, RM_MARK_STALE_UNANSWERED);
    // the answer may still come: a command younger than RM_NOANSWER_MS is not dead
    RmPolEntry young[2] = {mk(now - (RM_NOANSWER_MS - 1)), mk(now - (RM_NOANSWER_MS + 5000u))};
    TEST_ASSERT_EQUAL_UINT8(1, rmPeerMarkMisses(young, 2, now));
    TEST_ASSERT_FALSE(rmPeerMarkStale(young, 2, now));
}

static void test_peer_mark_stale_ignores_syncs_and_replies(void)
{
    const uint32_t now = 4000000;
    // unanswered SYNCs are not command misses (a sync never uses the mark)
    RmPolEntry s[2] = {mkSync(now - (RM_NOANSWER_MS + 25000u)), mkSync(now - (RM_NOANSWER_MS + 15000u))};
    TEST_ASSERT_EQUAL_UINT8(0, rmPeerMarkMisses(s, 2, now));
    // RM-01: a reply that did not verify is no proof that the target lives: it counts like silence, while
    // the entry keeps its own "unverified" state for the GUI
    RmPolEntry u[2] = {mk(now - (RM_NOANSWER_MS + 25000u), true, false), mk(now - (RM_NOANSWER_MS + 15000u))};
    TEST_ASSERT_EQUAL_UINT8(2, rmPeerMarkMisses(u, 2, now));
    TEST_ASSERT_EQUAL_INT(RM_ST_UNVERIFIED, rmPolicyState(u[0], now));
    // a verified err reply is an answer too
    RmPolEntry v[3] = {mk(now - (RM_NOANSWER_MS + 25000u), true, true, true), mk(now - (RM_NOANSWER_MS + 15000u)), mk(now - (RM_NOANSWER_MS + 5000u))};
    TEST_ASSERT_EQUAL_UINT8(2, rmPeerMarkMisses(v, 3, now));  // verified one is the OLDEST: both newer ones count
}

static void test_peer_mark_stale_streak_ends_at_the_newest_verified(void)
{
    const uint32_t now = 4000000;
    // two dead commands, then a verified sync refreshed the mark: not stale any more
    RmPolEntry a[3] = {mk(now - (RM_NOANSWER_MS + 80000u)), mk(now - (RM_NOANSWER_MS + 70000u)), mkSync(now - (RM_NOANSWER_MS + 25000u), true, true)};
    TEST_ASSERT_EQUAL_UINT8(0, rmPeerMarkMisses(a, 3, now));
    // ... and dead commands AFTER it count again
    RmPolEntry b[4] = {mk(now - (RM_NOANSWER_MS + 80000u)), mk(now - (RM_NOANSWER_MS + 70000u)), mkSync(now - (RM_NOANSWER_MS + 25000u), true, true), mk(now - (RM_NOANSWER_MS + 15000u))};
    TEST_ASSERT_EQUAL_UINT8(1, rmPeerMarkMisses(b, 4, now));
    // order of the array does not matter
    RmPolEntry c[4] = {b[3], b[2], b[1], b[0]};
    TEST_ASSERT_EQUAL_UINT8(1, rmPeerMarkMisses(c, 4, now));
    // a verified command (ok or err) is the barrier just the same
    RmPolEntry d[3] = {mk(now - (RM_NOANSWER_MS + 45000u)), mk(now - (RM_NOANSWER_MS + 35000u), true, true), mk(now - (RM_NOANSWER_MS + 25000u))};
    TEST_ASSERT_EQUAL_UINT8(1, rmPeerMarkMisses(d, 3, now));
}

static void test_peer_mark_stale_expired_entries(void)
{
    const uint32_t now = 4000000;
    // nothing verified at all: expired dead commands count (the user came back an hour later)
    RmPolEntry a[2] = {mk(1, false, false, false, true), mk(2, false, false, false, true)};
    TEST_ASSERT_TRUE(rmPeerMarkStale(a, 2, now));
    // an expired verified entry: the order against expired dead ones is unknown, they count anyway
    // (a slow retry cadence must recover; a false positive costs one sync frame)
    RmPolEntry b[3] = {mk(1, false, false, false, true), mk(2, false, false, false, true), mk(3, true, true, false, true)};
    TEST_ASSERT_EQUAL_UINT8(2, rmPeerMarkMisses(b, 3, now));
    // a LIVE verified entry is surely newer than every expired dead one: they do not count
    RmPolEntry live[3] = {mk(1, false, false, false, true), mk(2, false, false, false, true), mk(now - (RM_NOANSWER_MS + 25000u), true, true)};
    TEST_ASSERT_EQUAL_UINT8(0, rmPeerMarkMisses(live, 3, now));
    // a live dead command is newer than any expired verified one
    RmPolEntry c[2] = {mk(now - (RM_NOANSWER_MS + 25000u)), mk(3, true, true, false, true)};
    TEST_ASSERT_EQUAL_UINT8(1, rmPeerMarkMisses(c, 2, now));
    // millis() wrap: the ages are unsigned differences
    const uint32_t wrapNow = 50000u;
    RmPolEntry w[2] = {mk(wrapNow - (RM_NOANSWER_MS + 15000u)), mk(wrapNow - (RM_NOANSWER_MS + 25000u))};  // sent before the wrap point
    TEST_ASSERT_TRUE(rmPeerMarkStale(w, 2, wrapNow));
    // more entries than the book holds are clamped, never read past
    RmPolEntry many[20];
    for (int i = 0; i < 20; i++)
        many[i] = mk(now - (RM_NOANSWER_MS + 25000u) - (uint32_t)i);
    TEST_ASSERT_EQUAL_UINT8(RM_POLICY_MAX_ENTRIES, rmPeerMarkMisses(many, 20, now));
}

// CR-02 slow cadence: two commands more than RM_CACHE_MS (10 min) apart, both unanswered. By the third send both
// are expired (and an old verified reply is expired too); the mark must still be dropped.
static void test_peer_mark_stale_slow_retry_cadence(void)
{
    const uint32_t t0 = 1000000;
    RmPolEntry book[3] = {mk(t0 + 1300000), mk(t0 + 600000), mk(t0 - 100000, true, true)};  // newest first
    // at the second send the first one is dead but not expired yet: one miss, not stale
    TEST_ASSERT_EQUAL_UINT8(1, rmPeerMarkMisses(&book[1], 2, t0 + 1300000));
    // by the third send everything older than RM_CACHE_MS carries the sticky expired flag (expireKeys)
    book[0].expired = book[1].expired = book[2].expired = true;
    TEST_ASSERT_EQUAL_UINT8(2, rmPeerMarkMisses(book, 3, t0 + 2000000));
    TEST_ASSERT_TRUE(rmPeerMarkStale(book, 3, t0 + 2000000));
    // a live verified reply (the sync that follows) ends the streak again
    RmPolEntry after[4] = {mkSync(t0 + 2000000, true, true), book[0], book[1], book[2]};
    TEST_ASSERT_EQUAL_UINT8(0, rmPeerMarkMisses(after, 4, t0 + 2005000));
}

// ---- CR-03: airtime guard for replayable frames (RM_CACHED, RM_SYNC) ----------------------------------------------
// ---- RM-01 / RM-02 against the real target check ---------------------------------------------------------
#define T_PW "secret"
#define T_DST "DK5EN-90"
#define T_SRC "DK5EN-1"
#define T_CLOCK 1800000000u      // the sender's clock
#define T_HIGH_HWM 2000000000u   // another manager's clock ran ahead of it

static RmVerdict targetGets(RmState &target, uint32_t ctr, const char *cmd, uint32_t nowMs, RmCmd &parsed)
{
    uint8_t key[32];
    rmDeriveKey(T_PW, key);
    char wire[96];
    TEST_ASSERT_TRUE(rmBuildCommand(T_DST, T_SRC, ctr, cmd, "", key, wire, sizeof(wire)) > 0);
    TEST_ASSERT_TRUE(rmParse(wire, parsed));
    return rmCheck(target, parsed, T_DST, T_SRC, T_PW, 0, 22, nowMs);
}

// the sync answer of a target whose mark is hwm, as the sender verifies it; returns the reported mark
static uint32_t syncAnswer(const RmCmd &sync, uint32_t hwm)
{
    char result[RM_MAX_RESULT + 1], wire[144], got[RM_MAX_RESULT + 1];
    snprintf(result, sizeof(result), "ok ctr=%lu v=4.40a", (unsigned long)hwm);
    TEST_ASSERT_TRUE(rmReply(sync, result, T_DST, T_SRC, T_PW, wire, sizeof(wire)) > 0);
    uint8_t key[32];
    rmDeriveKey(T_PW, key);
    TEST_ASSERT_TRUE(rmVerifyReply(wire, T_DST, T_SRC, 0, key, got, sizeof(got)));
    unsigned long v = 0;
    TEST_ASSERT_EQUAL_INT(1, sscanf(got, "ok ctr=%lu", &v));
    return (uint32_t)v;
}

// two commands with a clock counter, sent to a target whose mark is ahead: both die in silence
static uint8_t twoDeadCommands(RmState &target, RmPolEntry *book, uint32_t t0)
{
    RmCmd c;
    for (uint8_t i = 0; i < 2; i++)
    {
        TEST_ASSERT_EQUAL_INT(RM_REJ_REPLAY, targetGets(target, T_CLOCK + i, "sendpos", t0 + i * 20000u, c));
        book[i] = mk(t0 + i * 20000u);
    }
    return 2;
}

static void test_clock_sender_syncs_before_the_third_command(void)
{
    RmState target;
    rmStateInit(target, T_HIGH_HWM);
    RmPolEntry book[4];
    const uint8_t n = twoDeadCommands(target, book, 1000u);
    const uint32_t now = 1000u + 20000u + RM_NOANSWER_MS;

    const RmPolDecision d = rmPolicyMaySend(book, n, now, RM_POLICY_LIMIT_UNPROVEN, false, false, false);
    TEST_ASSERT_TRUE(d.allowed);
    TEST_ASSERT_EQUAL_INT(RM_FIRST_SYNC_THEN_COMMAND,
                          rmSendFirst(true, false, rmPeerMarkStale(book, n, now), false, d.unanswered + 2u <= d.limit, false, false));

    RmCmd c;
    TEST_ASSERT_EQUAL_INT(RM_SYNC, targetGets(target, 0, "sync", now, c));
    const uint32_t mark = syncAnswer(c, T_HIGH_HWM);
    TEST_ASSERT_FALSE(rmSyncAnswerOld(mark, false, 0));
    TEST_ASSERT_EQUAL_INT(RM_PEND_SEND, rmPendingDecide(true, true, false, false, RM_PEND_SEND_DELAY_MS, RM_PEND_SEND_DELAY_MS, true));
    TEST_ASSERT_EQUAL_INT(RM_OK, targetGets(target, mark + 1u, "sendpos", now + RM_PEND_SEND_DELAY_MS, c));
}

static void test_silent_optional_sync_still_sends_the_command(void)
{
    // the node hears but is not heard: no answer to anything, the command must still reach it
    RmState target;
    rmStateInit(target, 100);
    RmPolEntry book[4] = {mk(1000u), mk(21000u)};
    const uint32_t now = 21000u + RM_NOANSWER_MS;
    TEST_ASSERT_EQUAL_INT(RM_FIRST_SYNC_THEN_COMMAND, rmSendFirst(true, false, rmPeerMarkStale(book, 2, now), false, true, false, false));
    TEST_ASSERT_EQUAL_INT(RM_PEND_WAIT, rmPendingDecide(false, false, false, false, RM_NOANSWER_MS - 1u, 0, true));
    TEST_ASSERT_EQUAL_INT(RM_PEND_SEND, rmPendingDecide(false, false, false, false, RM_NOANSWER_MS, 0, true));
    TEST_ASSERT_EQUAL_INT(RM_PEND_SEND, rmPendingDecide(false, true, false, false, RM_NOANSWER_MS, 0, true));
    TEST_ASSERT_EQUAL_INT(RM_PEND_DROP, rmPendingDecide(false, false, false, false, RM_NOANSWER_MS, 0, false));
    RmCmd c;
    TEST_ASSERT_EQUAL_INT(RM_OK, targetGets(target, T_CLOCK, "sendpos", now + RM_NOANSWER_MS, c));
}

static void test_optional_sync_never_costs_the_command_its_budget(void)
{
    // strict security: one dead command still inside the window leaves one slot: the command takes it
    RmPolEntry book[3] = {mk(1000u), mk(200000u)};
    uint32_t now = 1000u + RM_POLICY_WINDOW_MS;
    RmPolDecision d = rmPolicyMaySend(book, 2, now, RM_POLICY_LIMIT_UNPROVEN);
    TEST_ASSERT_TRUE(d.allowed);
    TEST_ASSERT_EQUAL_INT(RM_FIRST_COMMAND,
                          rmSendFirst(true, false, rmPeerMarkStale(book, 2, now), false, d.unanswered + 2u <= d.limit, false, false));
    // both aged out of the window: sync, and after its silence the command is still within the budget
    now = 200000u + RM_POLICY_WINDOW_MS;
    d = rmPolicyMaySend(book, 2, now, RM_POLICY_LIMIT_UNPROVEN);
    TEST_ASSERT_EQUAL_INT(RM_FIRST_SYNC_THEN_COMMAND,
                          rmSendFirst(true, false, rmPeerMarkStale(book, 2, now), false, d.unanswered + 2u <= d.limit, false, false));
    book[2] = mkSync(now);
    TEST_ASSERT_TRUE(rmPolicyMaySend(book, 3, now + RM_NOANSWER_MS, RM_POLICY_LIMIT_UNPROVEN).allowed);
}

static void test_send_first_without_clock_and_for_a_sync(void)
{
    TEST_ASSERT_EQUAL_INT(RM_FIRST_SYNC, rmSendFirst(false, false, false, false, true, false, false));
    TEST_ASSERT_EQUAL_INT(RM_FIRST_SYNC, rmSendFirst(false, false, true, false, false, false, false));
    TEST_ASSERT_EQUAL_INT(RM_FIRST_COMMAND, rmSendFirst(false, true, false, false, true, false, false));
    TEST_ASSERT_EQUAL_INT(RM_FIRST_COMMAND, rmSendFirst(true, false, false, false, true, false, false));
    TEST_ASSERT_EQUAL_INT(RM_FIRST_COMMAND, rmSendFirst(true, false, true, true, true, false, false));
}

// A target that was reset answers the sync with a lower counter, which looks like an old answer. A sender without a
// clock must still reach it, with the counter it once had confirmed.
static void test_sender_without_clock_reaches_a_reset_target(void)
{
    RmState target;
    rmStateInit(target, 0);     // erased; the sender remembers 5000
    const uint32_t floorHwm = 5000, now = 21000u + RM_NOANSWER_MS;
    RmPolEntry book[2] = {mk(1000u), mk(21000u)};
    TEST_ASSERT_TRUE(rmPeerMarkStale(book, 2, now));
    const RmSendFirst first = rmSendFirst(false, false, true, false, true, true, false);
    TEST_ASSERT_EQUAL_INT(RM_FIRST_SYNC_THEN_COMMAND, first);
    RmCmd c;
    TEST_ASSERT_EQUAL_INT(RM_SYNC, targetGets(target, 0, "sync", now, c));
    TEST_ASSERT_TRUE(rmSyncAnswerOld(syncAnswer(c, 0), true, floorHwm));    // not accepted as proof
    TEST_ASSERT_EQUAL_INT(RM_PEND_SEND, rmPendingDecide(false, true, false, false, RM_NOANSWER_MS, 0, first == RM_FIRST_SYNC_THEN_COMMAND));
    const uint32_t ctr = rmNextCounter(17, false, 0, true, floorHwm);
    TEST_ASSERT_EQUAL_UINT32(5001, ctr);
    TEST_ASSERT_EQUAL_INT(RM_OK, targetGets(target, ctr, "sendpos", now + RM_NOANSWER_MS, c));
    // a target that was not reset accepts it too: the answer was old, the counter is not
    rmStateInit(target, floorHwm);
    TEST_ASSERT_EQUAL_INT(RM_OK, targetGets(target, ctr, "sendpos", now + RM_NOANSWER_MS, c));
}

static void test_next_counter(void)
{
    TEST_ASSERT_EQUAL_UINT32(18, rmNextCounter(17, false, T_CLOCK, false, 0));
    TEST_ASSERT_EQUAL_UINT32(T_CLOCK, rmNextCounter(17, true, T_CLOCK, true, 5000));
    TEST_ASSERT_EQUAL_UINT32(T_CLOCK + 2u, rmNextCounter(T_CLOCK + 1u, true, T_CLOCK, false, 0));
    TEST_ASSERT_EQUAL_UINT32(T_HIGH_HWM + 1u, rmNextCounter(17, true, T_CLOCK, true, T_HIGH_HWM));
    TEST_ASSERT_EQUAL_UINT32(0, rmNextCounter(0xFFFFFFFFu, true, T_CLOCK, false, 0));
    TEST_ASSERT_EQUAL_UINT32(0, rmNextCounter(17, false, 0, true, 0xFFFFFFFFu));
}

static void test_silent_sync_is_not_repeated_for_every_command(void)
{
    const uint32_t t0 = 0xFFFFFFFFu - 100000u;   // across the millis() wrap
    RmPolEntry book[3] = {mkSync(t0 + 200000u), mk(t0 + 20000u), mk(t0)};
    const uint32_t dead = t0 + 200000u + RM_NOANSWER_MS;
    TEST_ASSERT_FALSE(rmSyncWasSilent(book, 3, dead - 1u));      // may still be answered
    TEST_ASSERT_TRUE(rmSyncWasSilent(book, 3, dead));
    TEST_ASSERT_EQUAL_INT(RM_FIRST_COMMAND, rmSendFirst(true, false, true, false, true, true, true));
    book[0].expired = true;                                       // 10 min later: one more try
    TEST_ASSERT_FALSE(rmSyncWasSilent(book, 3, dead));
    book[0] = mkSync(t0 + 200000u, true, true);
    TEST_ASSERT_FALSE(rmSyncWasSilent(book, 3, dead));
}

static void test_replayed_sync_answer_is_recognised(void)
{
    // an authentic answer recorded when the target's mark was 100, sent again after 5000 was confirmed
    RmState target;
    rmStateInit(target, 100);
    RmCmd c;
    TEST_ASSERT_EQUAL_INT(RM_SYNC, targetGets(target, 0, "sync", 1000u, c));
    const uint32_t old = syncAnswer(c, 100);
    TEST_ASSERT_TRUE(rmSyncAnswerOld(old, true, 5000));
    TEST_ASSERT_FALSE(rmSyncAnswerOld(old, true, 100));
    TEST_ASSERT_FALSE(rmSyncAnswerOld(old, false, 5000));
}

static void test_reply_too_soon_spacing_and_wrap(void)
{
    TEST_ASSERT_FALSE_MESSAGE(rmReplyTooSoon(false, 0, 5, RM_POLICY_COOLDOWN_MS), "the first reply always goes out");
    TEST_ASSERT_TRUE(rmReplyTooSoon(true, 1000, 1000, RM_POLICY_COOLDOWN_MS));
    TEST_ASSERT_TRUE(rmReplyTooSoon(true, 1000, 1000 + RM_POLICY_COOLDOWN_MS - 1, RM_POLICY_COOLDOWN_MS));
    TEST_ASSERT_FALSE_MESSAGE(rmReplyTooSoon(true, 1000, 1000 + RM_POLICY_COOLDOWN_MS, RM_POLICY_COOLDOWN_MS),
                              "exactly one spacing later is out");
    const uint32_t last = 0xFFFFFFFFu - 4000u;  // 4 s before the wrap point
    TEST_ASSERT_TRUE(rmReplyTooSoon(true, last, last + 9999u, RM_POLICY_COOLDOWN_MS));   // wrapped, 9.999 s
    TEST_ASSERT_FALSE(rmReplyTooSoon(true, last, last + 10000u, RM_POLICY_COOLDOWN_MS)); // wrapped, 10 s
    // a burst of copies: one in RM_POLICY_COOLDOWN_MS (= RM_RATE_MS), however many arrive
    bool have = false;
    uint32_t lastMs = 0;
    uint32_t sent = 0;
    for (uint32_t now = 100000; now < 130000; now += 500)
        if (!rmReplyTooSoon(have, lastMs, now, RM_POLICY_COOLDOWN_MS))
        {
            have = true;
            lastMs = now;
            sent++;
        }
    TEST_ASSERT_EQUAL_UINT32(3, sent);  // t = 0 s, 10 s, 20 s of a 30 s burst
}

// ---- CR-04: proof book is LRU, never full for good ----------------------------------------------------------------
static void callOf(char *out, size_t n, int i)
{
    snprintf(out, n, "DK5EN-%d", i);
}

static void test_proof_book_evicts_least_recently_used(void)
{
    RmProof b[RM_PROOF_N];
    memset(b, 0, sizeof(b));
    const uint8_t fp[4] = {1, 2, 3, 4};
    char call[10];
    // nine targets: the 1st is the managed node (used first), then eight one-off calls
    for (int i = 1; i <= 9; i++)
    {
        callOf(call, sizeof(call), i);
        TEST_ASSERT_NOT_NULL_MESSAGE(rmProofSetKey(b, call, fp), "the book never refuses a target");
    }
    TEST_ASSERT_NULL_MESSAGE(rmProofFind(b, "DK5EN-1"), "the least recently used target was evicted");
    for (int i = 2; i <= 9; i++)
    {
        callOf(call, sizeof(call), i);
        TEST_ASSERT_NOT_NULL(rmProofFind(b, call));
    }
    // the 9th target (it took the slot) gets the proven budget once a reply verified
    RmProof *p = rmProofFind(b, "DK5EN-9");
    TEST_ASSERT_EQUAL_UINT8(RM_POLICY_LIMIT_UNPROVEN, rmProofLimit(p));
    rmProofVerified(b, "DK5EN-9", fp);
    TEST_ASSERT_EQUAL_UINT8(RM_POLICY_LIMIT_PROVEN, rmProofLimit(rmProofFind(b, "DK5EN-9")));
}

static void test_proof_book_use_keeps_a_target_alive(void)
{
    RmProof b[RM_PROOF_N];
    memset(b, 0, sizeof(b));
    const uint8_t fp[4] = {1, 2, 3, 4};
    char call[10];
    for (int i = 1; i <= RM_PROOF_N; i++)
    {
        callOf(call, sizeof(call), i);
        rmProofSetKey(b, call, fp);
    }
    // the managed node DK5EN-1 is the oldest, but it is used again (a send) ...
    rmProofVerified(b, "DK5EN-1", fp);
    rmProofSetKey(b, "DK5EN-1", fp);
    // ... so a ninth target pushes out DK5EN-2 instead, and DK5EN-1 keeps its proof
    rmProofSetKey(b, "DK5EN-90", fp);
    TEST_ASSERT_NULL(rmProofFind(b, "DK5EN-2"));
    TEST_ASSERT_NOT_NULL(rmProofFind(b, "DK5EN-90"));
    TEST_ASSERT_EQUAL_UINT8(RM_POLICY_LIMIT_PROVEN, rmProofLimit(rmProofFind(b, "DK5EN-1")));
    // verification is a use too: DK5EN-3 is now the oldest; touching it by a verified reply saves it
    rmProofVerified(b, "DK5EN-3", fp);
    rmProofSetKey(b, "DK5EN-91", fp);
    TEST_ASSERT_NOT_NULL(rmProofFind(b, "DK5EN-3"));
    TEST_ASSERT_NULL(rmProofFind(b, "DK5EN-4"));
    // an evicted target comes back as a first key: nothing armed, nothing proven
    RmProof *back = rmProofSetKey(b, "DK5EN-2", fp);
    TEST_ASSERT_NOT_NULL(back);
    TEST_ASSERT_FALSE(back->oneShot);
    TEST_ASSERT_FALSE(back->proven);
    // a re-key of a surviving target still arms the one-shot
    const uint8_t fp2[4] = {9, 9, 9, 9};
    TEST_ASSERT_TRUE(rmProofSetKey(b, "DK5EN-1", fp2)->oneShot);
    // forget frees the slot: the next new target does not evict anybody. DK5EN-6 is still present here
    // (DK5EN-2 re-added above took the slot of DK5EN-5, DK5EN-4 was evicted before that).
    TEST_ASSERT_NOT_NULL(rmProofFind(b, "DK5EN-6"));
    rmProofForget(b, "DK5EN-6");
    TEST_ASSERT_NULL(rmProofFind(b, "DK5EN-6"));
    TEST_ASSERT_NOT_NULL(rmProofSetKey(b, "DK5EN-92", fp));
    const char *survivors[] = {"DK5EN-1", "DK5EN-2", "DK5EN-3", "DK5EN-7", "DK5EN-8", "DK5EN-90", "DK5EN-91", "DK5EN-92"};
    for (size_t i = 0; i < sizeof(survivors) / sizeof(survivors[0]); i++)
        TEST_ASSERT_NOT_NULL_MESSAGE(rmProofFind(b, survivors[i]), survivors[i]);
}

// ---- CR-05: one call folding for the send, probe and forget paths -----------------------------------------------
static void test_fold_call_folds_and_never_truncates(void)
{
    char out[RM_CALL_MAX + 1];
    TEST_ASSERT_TRUE(rmFoldCall("dk5en-1", out));
    TEST_ASSERT_EQUAL_STRING("DK5EN-1", out);
    TEST_ASSERT_TRUE(rmFoldCall("Dk5En-12", out));
    TEST_ASSERT_EQUAL_STRING("DK5EN-12", out);
    TEST_ASSERT_TRUE(rmFoldCall("OE1ABC-15", out));  // exactly RM_CALL_MAX
    TEST_ASSERT_EQUAL_STRING("OE1ABC-15", out);
    TEST_ASSERT_TRUE_MESSAGE(rmFoldCall("", out), "folding an empty string is fine, rmValidateCall refuses it");
    TEST_ASSERT_EQUAL_STRING("", out);
    TEST_ASSERT_TRUE_MESSAGE(rmFoldCall("a-b/{[`@", out), "only a-z change; the validator judges the rest");
    TEST_ASSERT_EQUAL_STRING("A-B/{[`@", out);
    // overlength: fails, out is empty, and the result is NOT the truncated call
    TEST_ASSERT_FALSE(rmFoldCall("DK5EN-1234", out));  // 10 characters
    TEST_ASSERT_EQUAL_STRING("", out);
    TEST_ASSERT_FALSE(rmFoldCall("DK5EN-1234X", out));
    TEST_ASSERT_EQUAL_STRING("", out);
    TEST_ASSERT_FALSE(rmFoldCall("dk5en-123456789012345678901234567890", out));
    TEST_ASSERT_FALSE(rmFoldCall(nullptr, out));
    TEST_ASSERT_EQUAL_STRING("", out);
    // the truncating copies the runtime used to have would have turned "OE1ABC-155" into the valid, other call OE1ABC-15
    TEST_ASSERT_TRUE(rmValidateCall("OE1ABC-15"));
    TEST_ASSERT_FALSE(rmFoldCall("OE1ABC-155", out));
    TEST_ASSERT_FALSE(rmValidateCall(out));  // out is "": nothing valid to act on
}

// ---- RM1 repeats (wave 3): timing, verified-once, copy cancel -------------------------------------------

static void test_noanswer_covers_the_whole_ladder(void)
{
    TEST_ASSERT_EQUAL_UINT32(126000u, RM_REPEAT_LAST_MS);   // copies at 0 / 42 / 84 / 126 s
    TEST_ASSERT_TRUE(RM_NOANSWER_MS >= RM_REPEAT_LAST_MS + RM_REPLY_ALLOWANCE_MS);
    TEST_ASSERT_EQUAL_UINT32(171000u, RM_NOANSWER_MS);
    TEST_ASSERT_TRUE(RM_POLICY_WINDOW_MS >= RM_NOANSWER_MS + 60000u);
    // a send is still "waiting" when the last copy leaves, and only then times out
    RmPolEntry e = {};
    e.sentMs = 1000;
    TEST_ASSERT_EQUAL_INT(RM_ST_WAITING, rmPolicyState(e, 1000 + RM_REPEAT_LAST_MS));
    TEST_ASSERT_EQUAL_INT(RM_ST_WAITING, rmPolicyState(e, 1000 + RM_NOANSWER_MS - 1));
    TEST_ASSERT_EQUAL_INT(RM_ST_NOANSWER, rmPolicyState(e, 1000 + RM_NOANSWER_MS));
}

static void test_second_reply_matches_nothing(void)
{
    // first reply: key live, not verified -> matches
    TEST_ASSERT_TRUE(rmReplyMatchesEntry(true, false, true, true));
    // after it verified the key is wiped and verified is set: a duplicate (RF + server, or cached reply
    // to a later copy) matches no entry, so it can not verify, count or create a second row
    TEST_ASSERT_FALSE(rmReplyMatchesEntry(false, true, true, true));
    TEST_ASSERT_FALSE(rmReplyMatchesEntry(true, true, true, true));
    TEST_ASSERT_FALSE(rmReplyMatchesEntry(true, false, false, true));
    TEST_ASSERT_FALSE(rmReplyMatchesEntry(true, false, true, false));
}

static void test_copy_cancel_hands_out_the_original_id_once(void)
{
    RmCopyCancel c = {};
    uint32_t id = 0;
    TEST_ASSERT_FALSE(rmCopyCancelTake(c, &id));   // never armed (e.g. zeroed slot): nothing to stop
    rmCopyCancelArm(c, 0x1234u);
    TEST_ASSERT_TRUE(rmCopyCancelTake(c, &id));
    TEST_ASSERT_EQUAL_UINT32(0x1234u, id);
    TEST_ASSERT_FALSE(rmCopyCancelTake(c, &id));   // verify, then forget/expire: one stop only
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_password_table);
    RUN_TEST(test_leading_space_password_is_rejected);
    RUN_TEST(test_password_never_truncates);
    RUN_TEST(test_every_password_problem_has_a_sentence);
    RUN_TEST(test_call_table);
    RUN_TEST(test_state_classification_and_boundaries);
    RUN_TEST(test_state_across_millis_wrap);
    RUN_TEST(test_state_names_and_messages);
    RUN_TEST(test_every_error_token_has_a_sentence);
    RUN_TEST(test_policy_free_target_may_send);
    RUN_TEST(test_policy_cooldown_boundary);
    RUN_TEST(test_policy_strict_off_skips_budget_cooldown_and_one_shot);
    RUN_TEST(test_policy_two_unanswered_inside_90s_lock_the_third);
    RUN_TEST(test_policy_three_and_more_unanswered_wait_for_enough_to_leave);
    RUN_TEST(test_policy_answered_and_aged_out_do_not_count);
    RUN_TEST(test_policy_cooldown_and_limit_combine_to_the_longer_wait);
    RUN_TEST(test_policy_across_millis_wrap);
    RUN_TEST(test_policy_entry_cap_is_safe);
    RUN_TEST(test_policy_proven_limit_10_and_11th_refused);
    RUN_TEST(test_proof_proven_key_grants_the_proven_limit);
    RUN_TEST(test_proof_cleared_by_key_change_and_one_shot_rules);
    RUN_TEST(test_book_never_evicts_counted_entries_and_goes_busy);
    RUN_TEST(test_auto_sync_is_conditional);
    RUN_TEST(test_pending_decision_table);
    RUN_TEST(test_unverified_sync_reply_does_not_hang_the_chain);
    RUN_TEST(test_pending_decision_across_millis_wrap);
    RUN_TEST(test_chain_error_sentences);
    RUN_TEST(test_status_token_letters_and_order);
    RUN_TEST(test_status_token_round_trip_all_combinations);
    RUN_TEST(test_status_format_shape);
    RUN_TEST(test_status_worst_case_length_fits_the_reply);
    RUN_TEST(test_status_rs_token);
    RUN_TEST(test_status_format_never_overruns_a_small_buffer);
    RUN_TEST(test_status_parse_old_forms_are_rejected);
    RUN_TEST(test_book_room_counts_free_and_stale_slots);
    RUN_TEST(test_peer_mark_stale_after_two_dead_commands);
    RUN_TEST(test_peer_mark_stale_ignores_syncs_and_replies);
    RUN_TEST(test_peer_mark_stale_streak_ends_at_the_newest_verified);
    RUN_TEST(test_peer_mark_stale_expired_entries);
    RUN_TEST(test_peer_mark_stale_slow_retry_cadence);
    RUN_TEST(test_reply_too_soon_spacing_and_wrap);
    RUN_TEST(test_clock_sender_syncs_before_the_third_command);
    RUN_TEST(test_silent_optional_sync_still_sends_the_command);
    RUN_TEST(test_optional_sync_never_costs_the_command_its_budget);
    RUN_TEST(test_send_first_without_clock_and_for_a_sync);
    RUN_TEST(test_replayed_sync_answer_is_recognised);
    RUN_TEST(test_sender_without_clock_reaches_a_reset_target);
    RUN_TEST(test_next_counter);
    RUN_TEST(test_silent_sync_is_not_repeated_for_every_command);
    RUN_TEST(test_radio_p_token_parse);
    RUN_TEST(test_err_range_parse);
    RUN_TEST(test_tx_range_from_reply_selection);
    RUN_TEST(test_tx_range_table_learn_get_evict);
    RUN_TEST(test_tx_power_send_clamp);
    RUN_TEST(test_proof_book_evicts_least_recently_used);
    RUN_TEST(test_proof_book_use_keeps_a_target_alive);
    RUN_TEST(test_fold_call_folds_and_never_truncates);
    RUN_TEST(test_noanswer_covers_the_whole_ladder);
    RUN_TEST(test_second_reply_matches_nothing);
    RUN_TEST(test_copy_cancel_hands_out_the_original_id_once);
    return UNITY_END();
}
