// Remote management (RM1) in MeshCom 5, type 24: the command numbers and the exact text grammar the two converters share.
// Format: docs/architecture/13-mc5-frame-format.md, "Remote management (type 24)". Text format: docs/rm1-hmac.md.
// Header only, pure C++11, no heap, no static RAM beyond one const table. Nothing here computes or checks a tag.
//
// A command is the direct message text "RM1 <ctr> <cmd>[ <args>] <tag>", a reply "RM1 <ctr> ok|err <result> <tag>"; <tag> is 16
// lower-case hex characters. mc5RmParse() accepts exactly that and nothing else (what it refuses stays a type 0 text, byte for
// byte); the converter back writes the same text from the fields, so MeshCom 4 -> 5 -> 4 is the identity.
#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "rm_commands.h"

#define MC5_RM_ARGS_MAX 39     // RM_MAX_ARGS of remote_cmd.h: longest argument text of a command
#define MC5_RM_RESULT_MAX 105  // RM_MAX_RESULT (108) less "ok " / "err ": longest result text of a reply
#define MC5_RM_KEPT 255        // command number kept for a later extension; 0 is "not given" (reply) or invalid (command)

// The number of a command is its place in RM_COMMAND_LIST, counted from 1 (reboot = 1 ... gpio = 28). A new command is appended to
// the list and so gets the next number; reordering or deleting breaks the pinned table of test/test_mc5_codec.
#define MC5_RM_NAME_ROW(n, k, s) #n,
static inline const char *mc5RmName(uint8_t no)
{
    static const char *const names[] = {RM_COMMAND_LIST(MC5_RM_NAME_ROW)};
    return no >= 1 && no <= sizeof names / sizeof names[0] ? names[no - 1] : nullptr;
}
#undef MC5_RM_NAME_ROW

// 1..RM_COMMAND_COUNT for the command `name` (n bytes, no NUL needed), 0 for anything else.
static inline uint8_t mc5RmNumber(const uint8_t *name, size_t n)
{
    for (unsigned no = 1; no <= RM_COMMAND_COUNT && no < MC5_RM_KEPT; no++)
    {
        const char *c = mc5RmName((uint8_t)no);
        if (strlen(c) == n && !memcmp(c, name, n))
            return (uint8_t)no;
    }
    return 0;
}

static inline bool mc5RmIsSync(uint8_t no)
{
    const char *c = mc5RmName(no);
    return c && !strcmp(c, "sync");
}

// Command or reply text of an argument or result: 1..max printable ASCII bytes, no space at either end, no double space.
static inline bool mc5RmBodyOk(const uint8_t *s, size_t n, size_t max)
{
    if (!n || n > max || s[0] == ' ' || s[n - 1] == ' ')
        return false;
    for (size_t i = 0; i < n; i++)
        if (s[i] < 0x20 || s[i] > 0x7E || (s[i] == ' ' && s[i + 1] == ' '))
            return false;
    return true;
}

// Counter in decimal without leading zeros, 0..4294967295; rest of the text after it; false for anything else.
static inline bool mc5RmCounter(const uint8_t *s, size_t n, uint32_t &ctr, size_t &used)
{
    uint64_t v = 0;
    size_t i = 0;
    while (i < n && s[i] >= '0' && s[i] <= '9')
    {
        if (++i > 10)
            return false;
        v = v * 10 + (s[i - 1] - '0');
    }
    if (!i || (i > 1 && s[0] == '0') || v > 0xFFFFFFFFull)
        return false;
    ctr = (uint32_t)v;
    used = i;
    return true;
}

static inline int mc5RmHex(uint8_t c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1; }

struct Mc5Rm
{
    bool reply;
    uint8_t cmd;       // command number; 0 in a reply
    uint8_t result;    // reply: 0 ok, 1 err; command: 0
    uint32_t ctr;
    uint8_t tag[8];
    const uint8_t *text; // arguments (may be empty) or the result text, points into the parsed text
    size_t textLen;
};

// s[0..n) is exactly an RM1 command or reply of the grammar above. Never reads outside s[0..n).
static inline bool mc5RmParse(const uint8_t *s, size_t n, Mc5Rm &r)
{
    memset(&r, 0, sizeof r);
    // "RM1 " + counter + " " + one more byte + " " + tag; the longest is 4 + 10 + 1 + "err " + 105 + 1 + 16
    if (n < 4 + 1 + 1 + 1 + 1 + 16 || n > 4 + 10 + 1 + 4 + MC5_RM_RESULT_MAX + 1 + 16 || memcmp(s, "RM1 ", 4))
        return false;
    size_t used;
    if (!mc5RmCounter(s + 4, n - 4, r.ctr, used))
        return false;
    size_t i = 4 + used;
    if (s[i] != ' ' || s[n - 17] != ' ')
        return false;
    for (int k = 0; k < 8; k++)
    {
        const int a = mc5RmHex(s[n - 16 + 2 * k]), b = mc5RmHex(s[n - 15 + 2 * k]);
        if (a < 0 || b < 0)
            return false;
        r.tag[k] = (uint8_t)(a << 4 | b);
    }
    i++;
    if (i >= n - 17)
        return false;
    const uint8_t *m = s + i;
    const size_t mn = n - 17 - i; // "<cmd>[ <args>]" or "ok|err <result>"
    if (!mc5RmBodyOk(m, mn, 4 + MC5_RM_RESULT_MAX))
        return false;
    size_t w = 0;
    while (w < mn && m[w] != ' ')
        w++;
    const bool rest = w < mn;
    if ((w == 2 && !memcmp(m, "ok", 2)) || (w == 3 && !memcmp(m, "err", 3)))
    {
        if (!rest || mn - w - 1 > MC5_RM_RESULT_MAX)
            return false;
        r.reply = true;
        r.result = w == 3;
    }
    else
    {
        r.cmd = mc5RmNumber(m, w);
        if (!r.cmd || (r.ctr == 0 && !mc5RmIsSync(r.cmd)) || (rest && mn - w - 1 > MC5_RM_ARGS_MAX))
            return false;
    }
    r.text = rest ? m + w + 1 : m + mn;
    r.textLen = rest ? mn - w - 1 : 0;
    return true;
}
