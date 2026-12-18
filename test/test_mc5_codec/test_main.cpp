// Host test for src/mc5_codec.cpp (MC5-CODEC-01): MeshCom 5 frame encoder and decoder.
// Format: docs/architecture/13-mc5-frame-format.md. Golden frames: test/golden/mc5/hand.txt, reject.txt.
//
//   pio test -e native_mc5_codec

#include <unity.h>

#include <ctype.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <map>
#include <string>
#include <vector>

#include "../support/repo_file.h"
#include <mc5_codec.h>
#include <mc5_rm.h>

void setUp(void) {}
void tearDown(void) {}

// ---- helpers ------------------------------------------------------------

#define FAIL_AT(file, line, what) \
    do { \
        char m_[600]; \
        snprintf(m_, sizeof m_, "%s:%d %s", file, line, (what).c_str()); \
        TEST_FAIL_MESSAGE(m_); \
    } while (0)

static std::string sf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static std::string sf(const char *fmt, ...)
{
    char b[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    return b;
}

struct Rng
{
    uint64_t s;
    uint32_t next()
    {
        s ^= s >> 12;
        s ^= s << 25;
        s ^= s >> 27;
        return (uint32_t)((s * 0x2545F4914F6CDD1DULL) >> 32);
    }
    uint32_t below(uint32_t n) { return next() % n; }
};

// exactly sized heap buffer: ASan sees every overread and overwrite
struct Exact
{
    uint8_t *p;
    size_t n;
    Exact(const uint8_t *src, size_t len) : p((uint8_t *)malloc(len ? len : 1)), n(len)
    {
        if (len)
            memcpy(p, src, len);
    }
    ~Exact() { free(p); }
    Exact(const Exact &) = delete;
    Exact &operator=(const Exact &) = delete;
};

static std::string hx(const uint8_t *p, size_t n)
{
    if (!n)
        return "-";
    std::string s;
    for (size_t i = 0; i < n; i++)
        s += sf("%02X", p[i]);
    return s;
}

static bool unhex(const std::string &s, std::vector<uint8_t> &out)
{
    out.clear();
    if (s == "-")
        return true;
    if (s.size() % 2)
        return false;
    for (size_t i = 0; i < s.size(); i += 2)
    {
        char t[3] = {s[i], s[i + 1], 0};
        char *e;
        unsigned v = (unsigned)strtoul(t, &e, 16);
        if (*e || !isxdigit((unsigned char)t[0]) || !isxdigit((unsigned char)t[1]))
            return false;
        out.push_back((uint8_t)v);
    }
    return true;
}

// Frame with its own byte storage for text, comment and name.
struct Fr
{
    Mc5Frame f;
    uint8_t text[256], comment[32], name[32];
    Fr()
    {
        memset(&f, 0, sizeof f);
        memset(text, 0, sizeof text);
        memset(comment, 0, sizeof comment);
        memset(name, 0, sizeof name);
        f.text = text;
        f.comment = comment;
        f.name = name;
    }
    Fr(const Fr &) = delete;
    Fr &operator=(const Fr &) = delete;
};

static const char FKEYS[] = "BANPHTOFQGCRVUIDYSK";
// own copy of the sheet table: bits and transmitted offset, for the generator
static const uint8_t TB[19] = {7, 18, 7, 14, 10, 12, 12, 14, 14, 17, 16, 0, 2, 14, 19, 8, 0, 8, 0};
static const int32_t TO[19] = {0, 4000, 0, 0, 0, 550, 550, 500, 0, 0, 0, 0, 0, 0, 262144, 0, 0, 0, 0};

// ---- frame -> key string (the format of hand.txt) -----------------------

static std::string fmtHead(const Mc5Frame &f)
{
    std::string r;
    for (int i = 0; i < f.relayCount && i < MC5_RELAYS_MAX; i++)
        r += sf("%s%04X", i ? "," : "", f.relay[i]);
    if (r.empty())
        r = "-";
    return sf("type=%u call=%s ssid=%u id=%u server=%d track=%d mesh=%d offline=%d targeted=%d hop=%u prio=%u relays=%s",
              f.type, f.call, f.ssid, (unsigned)f.id, f.server, f.track, f.mesh, f.offline, f.targeted, f.hop, f.prio,
              r.c_str());
}

static std::string fmtDest(const Mc5Frame &f)
{
    switch (f.destKind)
    {
    case MC5_TO_ALL: return " to=all";
    case MC5_TO_GROUP: return sf(" to=group:%u", (unsigned)f.destGroup);
    case MC5_TO_CALL: return sf(" to=call:%s:%u", f.destName, f.destSsid);
    case MC5_TO_TAG: return sf(" to=tag:%s", f.destName);
    default: return sf(" to=service:%s", f.destName);
    }
}

static std::string fmtFields(const Mc5Frame &f)
{
    std::string r;
    for (int i = 0; i < MC5_F_COUNT; i++)
    {
        if (!((f.present >> i) & 1))
            continue;
        if (!r.empty())
            r += ",";
        r += FKEYS[i];
        if (i == MC5_F_Y)
            continue;
        if (i == MC5_F_GROUPS)
        {
            for (int j = 0; j < f.val[i] && j < MC5_GROUPS_MAX; j++)
                r += sf("%c%u", j ? '/' : ':', (unsigned)f.group[j]);
        }
        else if (i == MC5_F_MOVE)
            r += sf(":%d/%d", f.val[i] >> 10, f.val[i] & 1023);
        else
            r += sf(":%d", f.val[i]);
    }
    return r.empty() ? "-" : r;
}

static std::string fmtExtra(const Mc5Frame &f)
{
    std::string r;
    for (int i = 0; i < f.extraCount && i < MC5_EXTRA_MAX; i++)
        r += sf("%s%u:%d", i ? "," : "", f.extra[i].no, f.extra[i].val);
    return r.empty() ? "-" : r;
}

static std::string fmt(const Mc5Frame &f)
{
    switch (f.type)
    {
    case MC5_ACK: return sf("type=5 hop=%u id=%u", f.hop, (unsigned)f.id);
    case MC5_TEXT:
        return fmtHead(f) + fmtDest(f) + sf(" ackreq=%d kind=%u text=%s", f.ackRequest, f.textKind, hx(f.text, f.textLen).c_str());
    case MC5_TEXT_PART:
        return fmtHead(f) + fmtDest(f) +
               sf(" ackreq=%d kind=%u part=%u total=%u text=%s", f.ackRequest, f.textKind, f.part, f.total, hx(f.text, f.textLen).c_str());
    case MC5_TEXT_ACK: return fmtHead(f) + fmtDest(f) + sf(" rej=%d no=%u", f.rej, f.ackNo);
    case MC5_POS:
        return fmtHead(f) + sf(" lat=%d lon=%d sym=%02X%02X fields=%s extra=%s comment=%s name=%s", f.lat, f.lon,
                               (uint8_t)f.symTable, (uint8_t)f.symbol, fmtFields(f).c_str(), fmtExtra(f).c_str(), hx(f.comment, f.commentLen).c_str(),
                               hx(f.name, f.nameLen).c_str());
    case MC5_HEY:
    {
        std::string r;
        for (int i = 0; i < f.reportCount && i < MC5_REPORTS_MAX; i++)
        {
            const Mc5Report &p = f.report[i];
            r += (i ? "," : "") + (p.cntKnown ? sf("%u", p.cnt) : std::string("-")) + sf("/%u/%d", p.rssi, p.snr);
        }
        return fmtHead(f) + sf(" gw=%d hw=%u fw=%u sub=%02X salt=%u ncnt=%s reports=%s", f.gateway, f.hw, f.fw, (uint8_t)f.fwSub,
                               f.salt, f.ncntKnown ? sf("%u", f.ncnt).c_str() : "-", r.empty() ? "-" : r.c_str());
    }
    case MC5_HN:
    {
        std::string r;
        for (int i = 0; i < f.heardCount && i < MC5_HN_MAX; i++)
            r += sf("%s%04X/%d/%d", i ? "," : "", f.heard[i].hash, f.heard[i].snr, f.heard[i].collision);
        return fmtHead(f) + sf(" heard=%u trunc=%d entries=%s", f.ncnt, f.truncated, r.empty() ? "-" : r.c_str());
    }
    case MC5_RM:
        return fmtHead(f) + fmtDest(f) + sf(" reply=%d ctr=%u cmd=%u res=%u kind=%u tag=%s text=%s", f.rmReply, (unsigned)f.rmCtr, f.rmCmd,
                                            f.rmResult, f.textKind, hx(f.rmTag, 8).c_str(), hx(f.text, f.textLen).c_str());
    default: return fmtHead(f) + sf(" body=%s", hx(f.text, f.textLen).c_str());
    }
}

// ---- key string -> frame --------------------------------------------------

typedef std::map<std::string, std::string> KV;

static bool splitKv(const std::string &s, KV &kv)
{
    size_t i = 0;
    while (i < s.size())
    {
        size_t e = s.find(' ', i);
        if (e == std::string::npos)
            e = s.size();
        std::string tok = s.substr(i, e - i);
        size_t q = tok.find('=');
        if (q == std::string::npos)
            return false;
        kv[tok.substr(0, q)] = tok.substr(q + 1);
        i = e + 1;
    }
    return true;
}

static std::vector<std::string> splitStr(const std::string &s, char sep)
{
    std::vector<std::string> r;
    size_t i = 0;
    for (;;)
    {
        size_t e = s.find(sep, i);
        r.push_back(s.substr(i, e == std::string::npos ? std::string::npos : e - i));
        if (e == std::string::npos)
            break;
        i = e + 1;
    }
    return r;
}

static long num(const KV &kv, const char *k, bool &ok)
{
    KV::const_iterator it = kv.find(k);
    if (it == kv.end() || it->second.empty())
    {
        ok = false;
        return 0;
    }
    char *e;
    long v = strtol(it->second.c_str(), &e, 10);
    if (*e)
        ok = false;
    return v;
}

static const char *str(const KV &kv, const char *k, bool &ok)
{
    KV::const_iterator it = kv.find(k);
    if (it == kv.end())
    {
        ok = false;
        return "";
    }
    return it->second.c_str();
}

static bool bytesKey(const KV &kv, const char *k, uint8_t *dst, uint8_t &n, size_t max)
{
    KV::const_iterator it = kv.find(k);
    std::vector<uint8_t> v;
    if (it == kv.end() || !unhex(it->second, v) || v.size() > max)
        return false;
    n = (uint8_t)v.size();
    if (n)
        memcpy(dst, v.data(), n);
    return true;
}

static bool parseHead(const KV &kv, Mc5Frame &f)
{
    bool ok = true;
    snprintf(f.call, sizeof f.call, "%s", str(kv, "call", ok));
    f.ssid = (uint8_t)num(kv, "ssid", ok);
    f.id = (uint32_t)num(kv, "id", ok);
    f.server = num(kv, "server", ok);
    f.track = num(kv, "track", ok);
    f.mesh = num(kv, "mesh", ok);
    f.offline = num(kv, "offline", ok);
    f.targeted = num(kv, "targeted", ok);
    f.hop = (uint8_t)num(kv, "hop", ok);
    f.prio = (uint8_t)num(kv, "prio", ok);
    std::string rl = str(kv, "relays", ok);
    f.relayCount = 0;
    if (rl != "-")
        for (const std::string &h : splitStr(rl, ','))
        {
            if (f.relayCount >= MC5_RELAYS_MAX)
                return false;
            f.relay[f.relayCount++] = (uint16_t)strtoul(h.c_str(), NULL, 16);
        }
    return ok;
}

static bool parseDest(const KV &kv, Mc5Frame &f)
{
    bool ok = true;
    std::string to = str(kv, "to", ok);
    std::vector<std::string> p = splitStr(to, ':');
    if (p[0] == "all")
        f.destKind = MC5_TO_ALL;
    else if (p[0] == "group" && p.size() == 2)
    {
        f.destKind = MC5_TO_GROUP;
        f.destGroup = (uint32_t)strtoul(p[1].c_str(), NULL, 10);
    }
    else if (p[0] == "call" && p.size() == 3)
    {
        f.destKind = MC5_TO_CALL;
        snprintf(f.destName, sizeof f.destName, "%s", p[1].c_str());
        f.destSsid = (uint8_t)strtoul(p[2].c_str(), NULL, 10);
    }
    else if ((p[0] == "tag" || p[0] == "service") && p.size() == 2)
    {
        f.destKind = p[0] == "tag" ? MC5_TO_TAG : MC5_TO_SERVICE;
        snprintf(f.destName, sizeof f.destName, "%s", p[1].c_str());
    }
    else
        return false;
    return ok;
}

static bool parseFields(const std::string &s, Mc5Frame &f)
{
    if (s == "-")
        return true;
    for (const std::string &tok : splitStr(s, ','))
    {
        const char *k = tok.empty() ? NULL : strchr(FKEYS, tok[0]);
        if (!k)
            return false;
        int i = (int)(k - FKEYS);
        f.present |= 1u << i;
        if (i == MC5_F_Y)
            continue;
        if (tok.size() < 3 || tok[1] != ':')
            return false;
        std::string v = tok.substr(2);
        if (i == MC5_F_GROUPS)
        {
            std::vector<std::string> g = splitStr(v, '/');
            if (g.size() > MC5_GROUPS_MAX)
                return false;
            f.val[i] = (int32_t)g.size();
            for (size_t j = 0; j < g.size(); j++)
                f.group[j] = (uint32_t)strtoul(g[j].c_str(), NULL, 10);
        }
        else if (i == MC5_F_MOVE)
        {
            std::vector<std::string> g = splitStr(v, '/');
            if (g.size() != 2)
                return false;
            f.val[i] = (int32_t)(strtol(g[0].c_str(), NULL, 10) * 1024 + strtol(g[1].c_str(), NULL, 10));
        }
        else
            f.val[i] = (int32_t)strtol(v.c_str(), NULL, 10);
    }
    return true;
}

static bool parseExtra(const std::string &s, Mc5Frame &f)
{
    if (s == "-")
        return true;
    for (const std::string &tok : splitStr(s, ','))
    {
        std::vector<std::string> p = splitStr(tok, ':');
        if (p.size() != 2 || f.extraCount >= MC5_EXTRA_MAX)
            return false;
        f.extra[f.extraCount].no = (uint8_t)strtoul(p[0].c_str(), NULL, 10);
        f.extra[f.extraCount++].val = (int32_t)strtol(p[1].c_str(), NULL, 10);
    }
    return true;
}

static bool parseFrame(const std::string &keys, Fr &x)
{
    Mc5Frame &f = x.f;
    KV kv;
    if (!splitKv(keys, kv))
        return false;
    bool ok = true;
    f.type = (uint8_t)num(kv, "type", ok);
    if (!ok)
        return false;
    if (f.type == MC5_ACK)
    {
        f.hop = (uint8_t)num(kv, "hop", ok);
        f.id = (uint32_t)num(kv, "id", ok);
        return ok;
    }
    if (!parseHead(kv, f))
        return false;
    switch (f.type)
    {
    case MC5_TEXT:
    case MC5_TEXT_PART:
        ok = parseDest(kv, f) && ok;
        f.ackRequest = num(kv, "ackreq", ok);
        f.textKind = (uint8_t)num(kv, "kind", ok);
        if (f.type == MC5_TEXT_PART)
        {
            f.part = (uint8_t)num(kv, "part", ok);
            f.total = (uint8_t)num(kv, "total", ok);
        }
        ok = bytesKey(kv, "text", x.text, f.textLen, MC5_TEXT_MAX) && ok;
        break;
    case MC5_TEXT_ACK:
        ok = parseDest(kv, f) && ok;
        f.rej = num(kv, "rej", ok);
        f.ackNo = (uint16_t)num(kv, "no", ok);
        break;
    case MC5_POS:
    {
        f.lat = (int32_t)num(kv, "lat", ok);
        f.lon = (int32_t)num(kv, "lon", ok);
        std::string sy = str(kv, "sym", ok);
        if (sy.size() != 4)
            return false;
        f.symTable = (char)strtoul(sy.substr(0, 2).c_str(), NULL, 16);
        f.symbol = (char)strtoul(sy.substr(2, 2).c_str(), NULL, 16);
        ok = parseFields(str(kv, "fields", ok), f) && ok;
        ok = parseExtra(str(kv, "extra", ok), f) && ok;
        ok = bytesKey(kv, "comment", x.comment, f.commentLen, 31) && ok;
        ok = bytesKey(kv, "name", x.name, f.nameLen, 31) && ok;
        break;
    }
    case MC5_HEY:
    {
        f.gateway = num(kv, "gw", ok);
        f.hw = (uint8_t)num(kv, "hw", ok);
        f.fw = (uint8_t)num(kv, "fw", ok);
        f.fwSub = (char)strtoul(str(kv, "sub", ok), NULL, 16);
        f.salt = (uint8_t)num(kv, "salt", ok);
        std::string nc = str(kv, "ncnt", ok);
        f.ncntKnown = nc != "-";
        f.ncnt = f.ncntKnown ? (uint8_t)strtoul(nc.c_str(), NULL, 10) : 0;
        std::string rp = str(kv, "reports", ok);
        if (rp != "-")
            for (const std::string &r : splitStr(rp, ','))
            {
                std::vector<std::string> p = splitStr(r, '/');
                if (p.size() != 3 || f.reportCount >= MC5_REPORTS_MAX)
                    return false;
                Mc5Report &q = f.report[f.reportCount++];
                q.cntKnown = p[0] != "-";
                q.cnt = q.cntKnown ? (uint8_t)strtoul(p[0].c_str(), NULL, 10) : 0;
                q.rssi = (uint8_t)strtoul(p[1].c_str(), NULL, 10);
                q.snr = (int8_t)strtol(p[2].c_str(), NULL, 10);
            }
        break;
    }
    case MC5_HN:
    {
        f.ncnt = (uint8_t)num(kv, "heard", ok);
        f.truncated = num(kv, "trunc", ok);
        std::string en = str(kv, "entries", ok);
        if (en != "-")
            for (const std::string &r : splitStr(en, ','))
            {
                std::vector<std::string> p = splitStr(r, '/');
                if (p.size() != 3 || f.heardCount >= MC5_HN_MAX)
                    return false;
                Mc5Heard &q = f.heard[f.heardCount++];
                q.hash = (uint16_t)strtoul(p[0].c_str(), NULL, 16);
                q.snr = (int8_t)strtol(p[1].c_str(), NULL, 10);
                q.collision = p[2] == "1";
            }
        break;
    }
    case MC5_RM:
    {
        ok = parseDest(kv, f) && ok;
        f.rmReply = num(kv, "reply", ok);
        f.rmCtr = (uint32_t)num(kv, "ctr", ok);
        f.rmCmd = (uint8_t)num(kv, "cmd", ok);
        f.rmResult = (uint8_t)num(kv, "res", ok);
        f.textKind = (uint8_t)num(kv, "kind", ok);
        uint8_t tg[8];
        uint8_t tn = 0;
        ok = bytesKey(kv, "tag", tg, tn, 8) && tn == 8 && ok;
        if (tn == 8)
            memcpy(f.rmTag, tg, 8);
        ok = bytesKey(kv, "text", x.text, f.textLen, MC5_TEXT_MAX) && ok;
        break;
    }
    default:
        if (f.type < MC5_EXT_FIRST)
            return false;
        ok = bytesKey(kv, "body", x.text, f.textLen, MC5_TEXT_MAX) && ok;
    }
    return ok;
}

// ---- golden files ----------------------------------------------------------

struct Line
{
    int no;
    std::string hex, rest;
    std::vector<uint8_t> bytes;
};

static std::vector<Line> loadLines(const char *rel)
{
    std::string all = repo_slurp(rel);
    std::vector<Line> r;
    int no = 0;
    size_t i = 0;
    while (i < all.size())
    {
        size_t e = all.find('\n', i);
        if (e == std::string::npos)
            e = all.size();
        std::string l = all.substr(i, e - i);
        i = e + 1;
        no++;
        while (!l.empty() && (l.back() == '\r' || l.back() == ' '))
            l.pop_back();
        if (l.empty() || l[0] == '#')
            continue;
        size_t q = l.find('|');
        if (q == std::string::npos)
            FAIL_AT(rel, no, std::string("no | in line"));
        Line x;
        x.no = no;
        x.hex = l.substr(0, q);
        x.rest = l.substr(q + 1);
        if (!unhex(x.hex.empty() ? std::string("-") : x.hex, x.bytes))
            FAIL_AT(rel, no, std::string("bad hex"));
        r.push_back(x);
    }
    return r;
}

static const std::vector<Line> &hand()
{
    static std::vector<Line> h;
    if (h.empty())
        h = loadLines("test/golden/mc5/hand.txt");
    return h;
}

// Decoded hand frames, kept alive for the mutation bases (their pointers point into hand()).
struct HandFr
{
    const Line *line;
    Mc5Frame f;
};

static const std::vector<HandFr> &handFrames()
{
    static std::vector<HandFr> v;
    if (v.empty())
    {
        const std::vector<Line> &h = hand();
        v.resize(h.size());
        for (size_t i = 0; i < h.size(); i++)
        {
            v[i].line = &h[i];
            int r = mc5Decode(h[i].bytes.data(), h[i].bytes.size(), v[i].f);
            if (r)
                FAIL_AT("hand.txt", h[i].no, sf("decode failed %d", r));
        }
    }
    return v;
}

template <class P> static const Mc5Frame &baseOf(P pred, const char *what)
{
    for (const HandFr &h : handFrames())
        if (pred(h.f))
            return h.f;
    TEST_FAIL_MESSAGE(what);
    return handFrames()[0].f;
}

// ---- 1. hand frames ----------------------------------------------------------

// Every line of a vector file: keys -> encode gives the hex, hex -> decode gives the keys.
static void checkVectors(const char *file, const std::vector<Line> &h, size_t least)
{
    TEST_ASSERT_GREATER_OR_EQUAL_MESSAGE(least, h.size(), file);
    bool seen[32] = {false};
    for (const Line &l : h)
    {
        Fr in;
        if (!parseFrame(l.rest, in))
            FAIL_AT(file, l.no, std::string("cannot parse keys"));
        seen[in.f.type] = true;
        uint8_t out[300];
        memset(out, 0xA5, sizeof out);
        int n = mc5Encode(in.f, out, 255);
        if (n < 0)
            FAIL_AT(file, l.no, sf("encode error %d", n));
        if (hx(out, (size_t)n) != l.hex)
            FAIL_AT(file, l.no, sf("encode gives %s", hx(out, (size_t)n).c_str()));
        for (int i = 255; i < 300; i++)
            if (out[i] != 0xA5)
                FAIL_AT(file, l.no, std::string("encoder wrote past 255"));
        Exact ex(l.bytes.data(), l.bytes.size());
        Mc5Frame d;
        int r = mc5Decode(ex.p, ex.n, d);
        if (r)
            FAIL_AT(file, l.no, sf("decode error %d", r));
        if (fmt(d) != l.rest)
            FAIL_AT(file, l.no, sf("decode gives %s", fmt(d).c_str()));
    }
    for (int t = 0; t <= 5; t++)
        TEST_ASSERT_TRUE_MESSAGE(seen[t], file);
    bool ext = false;
    for (int t = 16; t < 32; t++)
        ext |= seen[t];
    TEST_ASSERT_TRUE_MESSAGE(ext, file);
}

void test_hand_frames(void)
{
    checkVectors("hand.txt", hand(), 15);
}

// Written by the independent Python codec (tools/lora_corpus/mc5_vectors.py export).
void test_python_vectors(void)
{
    checkVectors("vectors.txt", loadLines("test/golden/mc5/vectors.txt"), 700);
}

// No callsign form (empty base), so it is a valid service name.
void test_service_name_without_base(void)
{
    Mc5Frame f = {}, d;
    f.type = MC5_TEXT;
    strcpy(f.call, "DK5EN");
    f.destKind = MC5_TO_SERVICE;
    strcpy(f.destName, "-1");
    uint8_t out[255];
    int n = mc5Encode(f, out, sizeof out);
    TEST_ASSERT_GREATER_THAN(0, n);
    TEST_ASSERT_EQUAL_INT(0, mc5Decode(out, (size_t)n, d));
    TEST_ASSERT_EQUAL_STRING("-1", d.destName);
}

// ---- 2. reject frames ----------------------------------------------------------

void test_reject_frames(void)
{
    std::vector<Line> rj = loadLines("test/golden/mc5/reject.txt");
    TEST_ASSERT_GREATER_OR_EQUAL_MESSAGE(40, (int)rj.size(), "reject.txt has fewer lines than expected");
    for (const Line &l : rj)
    {
        Exact ex(l.bytes.data(), l.bytes.size());
        Mc5Frame d;
        int r = mc5Decode(ex.p, ex.n, d);
        if (r >= 0)
            FAIL_AT("reject.txt", l.no, sf("accepted: %s", l.rest.c_str()));
    }
}

// ---- random valid frames --------------------------------------------------------

static const char AN[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ";

static void genName(Rng &r, char *dst, uint32_t minN, uint32_t maxN, bool dash)
{
    uint32_t n = minN + r.below(maxN - minN + 1);
    for (uint32_t i = 0; i < n; i++)
        dst[i] = AN[r.below(36)];
    dst[n] = 0;
    if (dash)
        for (uint32_t i = 0; i < n; i++)
            if (r.below(8) == 0)
                dst[i] = '-';
}

static void genHead(Rng &r, Fr &x, bool hn)
{
    Mc5Frame &f = x.f;
    genName(r, f.call, 1, 9, false);
    f.ssid = (uint8_t)r.below(111);
    f.id = r.below(2) ? r.next() : (r.below(4) << 10) | r.below(1000);
    f.server = r.below(2);
    f.track = r.below(2);
    f.mesh = r.below(2);
    f.offline = r.below(2);
    f.prio = (uint8_t)r.below(4);
    if (!hn)
    {
        f.targeted = r.below(2);
        f.relayCount = (uint8_t)r.below(16);
        f.hop = (uint8_t)(f.targeted ? r.below(f.relayCount + 1u) : r.below(8));
        for (int i = 0; i < f.relayCount; i++)
            f.relay[i] = (uint16_t)r.next();
    }
}

static void genDest(Rng &r, Mc5Frame &f, bool callOrSvc)
{
    f.destKind = (uint8_t)(callOrSvc ? (r.below(2) ? MC5_TO_CALL : MC5_TO_SERVICE) : r.below(5));
    memset(f.destName, 0, sizeof f.destName);
    f.destGroup = 0;
    f.destSsid = 0;
    switch (f.destKind)
    {
    case MC5_TO_GROUP: f.destGroup = 1 + r.below(131071); break;
    case MC5_TO_CALL:
        genName(r, f.destName, 1, 6, false);
        f.destSsid = (uint8_t)r.below(111);
        break;
    case MC5_TO_TAG: genName(r, f.destName, 1, 15, true); break;
    case MC5_TO_SERVICE: genName(r, f.destName, 10, 15, true); break;
    }
}

static void genBytes(Rng &r, uint8_t *dst, uint8_t n)
{
    for (int i = 0; i < n; i++)
        dst[i] = (uint8_t)r.next();
}

static void genFrame(Rng &r, Fr &x, uint8_t type)
{
    Mc5Frame &f = x.f;
    f.type = type;
    if (type == MC5_ACK)
    {
        f.hop = (uint8_t)r.below(8);
        f.id = r.next();
        return;
    }
    genHead(r, x, type == MC5_HN);
    switch (type)
    {
    case MC5_TEXT:
    case MC5_TEXT_PART:
        genDest(r, f, false);
        if (type == MC5_TEXT_PART)
        {
            f.id = (f.id & ~0x3FFu) | r.below(1000);
            f.total = (uint8_t)(2 + r.below(15));
            f.part = (uint8_t)(1 + r.below(f.total));
        }
        f.ackRequest = (f.destKind == MC5_TO_CALL || f.destKind == MC5_TO_SERVICE) && (f.id & 0x3FF) <= 999 && r.below(2);
        f.textKind = (uint8_t)r.below(4);
        f.textLen = (uint8_t)(f.textKind || type == MC5_TEXT_PART ? 1 + r.below(MC5_TEXT_MAX) : r.below(MC5_TEXT_MAX + 1));
        genBytes(r, x.text, f.textLen);
        break;
    case MC5_TEXT_ACK:
        genDest(r, f, true);
        f.rej = r.below(2);
        f.ackNo = (uint16_t)r.below(1000);
        break;
    case MC5_POS:
        f.lat = (int32_t)r.below(1080001) - 540000;
        f.lon = (int32_t)r.below(2160001) - 1080000;
        f.symTable = '/';
        f.symbol = '#';
        if (r.below(2))
        {
            f.symTable = (char)(0x21 + r.below(0x5E));
            f.symbol = (char)(0x21 + r.below(0x5E));
            if (f.symTable == '/' && f.symbol == '#')
                f.symbol = '$';
        }
        f.present = r.below(1u << 19);
        for (int i = 0; i < MC5_F_COUNT; i++)
        {
            if (!((f.present >> i) & 1))
                continue;
            if (i == MC5_F_GROUPS)
            {
                f.val[i] = 1 + (int32_t)r.below(6);
                for (int j = 0; j < f.val[i]; j++)
                    f.group[j] = 1 + r.below(131071);
            }
            else if (i == MC5_F_VER)
                f.val[i] = 1 + (int32_t)r.below(3);
            else if (i == MC5_F_MOVE)
                f.val[i] = (int32_t)(r.below(360) << 10 | r.below(1024));
            else if (TB[i])
                f.val[i] = (int32_t)r.below(1u << TB[i]) - TO[i];
        }
        if (r.below(2))
        {
            // further values: ascending numbers, values over all four widths
            f.extraCount = (uint8_t)(1 + r.below(MC5_EXTRA_MAX));
            uint8_t no = 0;
            for (int i = 0; i < f.extraCount; i++)
            {
                no = (uint8_t)(no + 1 + r.below((62 - no - (f.extraCount - 1 - i)) / (f.extraCount - i) + 1)); // leaves room for the rest
                int32_t v = (int32_t)r.next();
                f.extra[i].no = no;
                f.extra[i].val = v >> (r.below(4) * 8);
            }
        }
        f.commentLen = (uint8_t)r.below(32);
        f.nameLen = (uint8_t)r.below(32);
        genBytes(r, x.comment, f.commentLen);
        genBytes(r, x.name, f.nameLen);
        break;
    case MC5_HEY:
        f.gateway = r.below(2);
        f.hw = (uint8_t)r.next();
        f.fw = (uint8_t)r.next();
        f.fwSub = (char)(0x21 + r.below(0x5E));
        f.salt = (uint8_t)r.below(16);
        f.ncntKnown = r.below(2);
        f.ncnt = f.ncntKnown ? (uint8_t)r.below(128) : 0;
        f.reportCount = (uint8_t)r.below(16);
        for (int i = 0; i < f.reportCount; i++)
        {
            f.report[i].cntKnown = r.below(2);
            f.report[i].cnt = f.report[i].cntKnown ? (uint8_t)r.below(128) : 0;
            f.report[i].rssi = (uint8_t)r.next();
            f.report[i].snr = (int8_t)((int)r.below(64) - 32);
        }
        break;
    case MC5_HN:
        f.ncnt = (uint8_t)r.below(128);
        f.truncated = r.below(2);
        f.heardCount = (uint8_t)r.below(9);
        for (int i = 0; i < f.heardCount; i++)
        {
            f.heard[i].hash = (uint16_t)r.next();
            f.heard[i].snr = (int8_t)r.next();
            f.heard[i].collision = r.below(2);
        }
        break;
    case MC5_RM:
        genDest(r, f, true);
        while (f.destKind != MC5_TO_CALL)
            genDest(r, f, true);
        f.rmReply = r.below(2);
        f.rmCtr = r.below(2) ? r.next() : r.below(3);
        f.rmCmd = (uint8_t)(f.rmReply ? r.below(40) : 1 + r.below(255));
        f.rmResult = f.rmReply ? (uint8_t)r.below(2) : 0;
        f.textKind = (uint8_t)r.below(4);
        genBytes(r, f.rmTag, 8);
        f.textLen = (uint8_t)(f.textKind || f.rmReply ? 1 + r.below(100) : r.below(101));
        genBytes(r, x.text, f.textLen);
        break;
    default:
        f.textLen = (uint8_t)r.below(MC5_TEXT_MAX + 1);
        genBytes(r, x.text, f.textLen);
    }
}

static uint8_t randType(Rng &r)
{
    uint32_t t = r.below(7 + 16);
    return (uint8_t)(t < 7 ? t : t - 7 + MC5_EXT_FIRST);
}

void test_random_valid_frames_roundtrip(void)
{
    Rng r = {0x1234567887654321ULL};
    for (int it = 0; it < 60000; it++)
    {
        Fr x;
        uint8_t type = it < 7 * 2000 ? (uint8_t)(it / 2000) : randType(r);
        genFrame(r, x, type);
        uint8_t out[255];
        int n = mc5Encode(x.f, out, sizeof out);
        if (n < 0)
            FAIL_AT("random", it, sf("encode %d of %s", n, fmt(x.f).c_str()));
        Exact ex(out, (size_t)n);
        Mc5Frame d;
        int e = mc5Decode(ex.p, ex.n, d);
        if (e)
            FAIL_AT("random", it, sf("decode %d of %s", e, hx(out, (size_t)n).c_str()));
        if (fmt(d) != fmt(x.f))
            FAIL_AT("random", it, sf("%s != %s", fmt(d).c_str(), fmt(x.f).c_str()));
        uint8_t out2[255];
        if (mc5Encode(d, out2, sizeof out2) != n || memcmp(out, out2, (size_t)n))
            FAIL_AT("random", it, std::string("re-encode differs"));
    }
}

// ---- 3. truncation, extension, random bytes -------------------------------------

static bool inside(const uint8_t *p, size_t n, const uint8_t *in, size_t len)
{
    return n == 0 || p == NULL || (p >= in && p + n <= in + len);
}

static bool pointersInside(const Mc5Frame &f, const uint8_t *in, size_t len)
{
    return inside(f.text, f.textLen, in, len) && inside(f.comment, f.commentLen, in, len) &&
           inside(f.name, f.nameLen, in, len) && (f.text == NULL || f.textLen || f.text <= in + len);
}

static void checkFixedEnd(const uint8_t *b, size_t n, const char *what, int no)
{
    for (size_t k = 0; k < n; k++)
    {
        Exact ex(b, k);
        Mc5Frame d;
        if (mc5Decode(ex.p, ex.n, d) >= 0)
            FAIL_AT(what, no, sf("truncated to %u bytes accepted", (unsigned)k));
        if (!pointersInside(d, ex.p, ex.n))
            FAIL_AT(what, no, std::string("pointer outside input"));
    }
    for (int x = 0; x < 256; x++)
    {
        uint8_t big[256];
        memcpy(big, b, n);
        big[n] = (uint8_t)x;
        Exact ex(big, n + 1);
        Mc5Frame d;
        if (mc5Decode(ex.p, ex.n, d) >= 0)
            FAIL_AT(what, no, sf("extension by %02X accepted", x));
    }
}

void test_truncation_and_extension(void)
{
    for (const Line &l : hand())
    {
        uint8_t t = l.bytes[0] & 31;
        if (t == MC5_TEXT || t == MC5_TEXT_PART || t >= MC5_EXT_FIRST)
        {
            // text may legitimately get shorter or longer; it must stay inside its buffer
            for (size_t k = 0; k <= l.bytes.size(); k++)
            {
                Exact ex(l.bytes.data(), k);
                Mc5Frame d;
                mc5Decode(ex.p, ex.n, d);
                if (!pointersInside(d, ex.p, ex.n))
                    FAIL_AT("hand.txt", l.no, std::string("pointer outside input"));
            }
            continue;
        }
        checkFixedEnd(l.bytes.data(), l.bytes.size(), "hand.txt", l.no);
    }
    Rng r = {99};
    for (int it = 0; it < 1400; it++)
    {
        Fr x;
        uint8_t type = (uint8_t)(1 + it % 5);
        genFrame(r, x, type);
        uint8_t out[255];
        int n = mc5Encode(x.f, out, sizeof out);
        if (n < 0)
            FAIL_AT("random", it, std::string("encode failed"));
        checkFixedEnd(out, (size_t)n, "random", it);
    }
}

static void fuzzOne(const uint8_t *buf, size_t len, int it)
{
    Exact ex(buf, len);
    Mc5Frame d;
    int r = mc5Decode(ex.p, ex.n, d);
    if (!pointersInside(d, ex.p, ex.n))
        FAIL_AT("fuzz", it, std::string("pointer outside input"));
    if (r < 0)
        return;
    uint8_t out[255];
    int n = mc5Encode(d, out, sizeof out);
    if (n != (int)len || memcmp(out, buf, len))
        FAIL_AT("fuzz", it, sf("decoded frame does not re-encode: %s", hx(buf, len).c_str()));
}

void test_random_bytes_one_valid_encoding(void)
{
    Rng r = {0xC0FFEE1234ULL};
    uint8_t buf[256];
    for (int it = 0; it < 1000000; it++)
    {
        size_t len = r.below(256);
        for (size_t i = 0; i < len; i++)
            buf[i] = (uint8_t)r.next();
        if (len && (it & 1))
            buf[0] = (uint8_t)(0x80 | (r.below(2) ? r.below(8) : MC5_EXT_FIRST + r.below(16)));
        fuzzOne(buf, len, it);
    }
}

void test_mutated_valid_frames(void)
{
    Rng r = {777};
    uint32_t okCount = 0;
    for (int it = 0; it < 400000; it++)
    {
        Fr x;
        genFrame(r, x, randType(r));
        uint8_t out[255];
        int n = mc5Encode(x.f, out, sizeof out);
        if (n < 0)
            FAIL_AT("mutate", it, std::string("encode failed"));
        uint32_t flips = 1 + r.below(3);
        for (uint32_t k = 0; k < flips; k++)
            out[r.below((uint32_t)n)] ^= (uint8_t)(1u << r.below(8));
        Mc5Frame d;
        if (mc5Decode(out, (size_t)n, d) == 0)
            okCount++;
        fuzzOne(out, (size_t)n, it);
    }
    TEST_ASSERT_GREATER_THAN_MESSAGE(1000, okCount, "mutation fuzz reaches too few valid frames");
}

// ---- 5. encoder: capacity and errors ---------------------------------------------

static void checkCaps(const Mc5Frame &f, const char *what, int no)
{
    uint8_t full[255];
    int len = mc5Encode(f, full, sizeof full);
    if (len < 0)
        FAIL_AT(what, no, sf("encode error %d", len));
    for (int cap = 0; cap < len; cap++)
    {
        uint8_t big[300];
        memset(big, 0xA5, sizeof big);
        if (mc5Encode(f, big, (size_t)cap) != MC5_E_LENGTH)
            FAIL_AT(what, no, sf("cap %d is not MC5_E_LENGTH", cap));
        for (int i = cap; i < 300; i++)
            if (big[i] != 0xA5)
                FAIL_AT(what, no, sf("cap %d: byte %d written", cap, i));
        Exact ex(big, (size_t)cap); // exactly sized: ASan sees a write past cap
        if (mc5Encode(f, ex.p, ex.n) != MC5_E_LENGTH)
            FAIL_AT(what, no, sf("exact cap %d is not MC5_E_LENGTH", cap));
    }
    Exact ex(full, (size_t)len);
    if (mc5Encode(f, ex.p, ex.n) != len || memcmp(ex.p, full, (size_t)len))
        FAIL_AT(what, no, std::string("exact cap differs"));
    uint8_t huge[400];
    memset(huge, 0xA5, sizeof huge);
    if (mc5Encode(f, huge, sizeof huge) != len || memcmp(huge, full, (size_t)len))
        FAIL_AT(what, no, std::string("cap 400 differs"));
    for (int i = 255; i < 400; i++)
        if (huge[i] != 0xA5)
            FAIL_AT(what, no, std::string("cap 400: wrote past the frame limit"));
}

void test_encoder_capacity(void)
{
    for (const HandFr &h : handFrames())
        checkCaps(h.f, "hand.txt", h.line->no);
    Rng r = {5};
    for (int it = 0; it < 700; it++)
    {
        Fr x;
        genFrame(r, x, randType(r));
        checkCaps(x.f, "random", it);
    }
    Fr x; // longest frame: 15 relays (targeted: 4 bit hop), name destination, 195 text bytes
    Rng q = {1};
    genFrame(q, x, MC5_TEXT);
    memset(x.f.call, 'A', 9);
    x.f.call[9] = 0;
    x.f.relayCount = 15;
    x.f.targeted = 1;
    x.f.hop = 0;
    x.f.id = 0xFFFFFFFFu;
    x.f.ackRequest = 0;
    x.f.destKind = MC5_TO_SERVICE;
    snprintf(x.f.destName, sizeof x.f.destName, "ABCDEFGHIJKLMNO");
    x.f.textKind = 1;
    x.f.textLen = MC5_TEXT_MAX;
    uint8_t out[300];
    TEST_ASSERT_EQUAL_INT_MESSAGE(255, mc5Encode(x.f, out, sizeof out), "longest frame is 255 bytes");
    // long text part: 8 bits more than type 0 (part and total), so the corner of 15 relays, a 9 character sender and a
    // 15 character name does not hold 195 text bytes: the encoder says MC5_E_LENGTH, 194 give exactly 255 bytes
    x.f.type = MC5_TEXT_PART;
    x.f.part = 16;
    x.f.total = 16;
    x.f.id = 999;
    x.f.prio = 3;
    TEST_ASSERT_EQUAL_INT_MESSAGE(MC5_E_LENGTH, mc5Encode(x.f, out, sizeof out), "type 6, 195 bytes in the worst corner");
    x.f.textLen = MC5_TEXT_MAX - 1;
    TEST_ASSERT_EQUAL_INT_MESSAGE(255, mc5Encode(x.f, out, sizeof out), "type 6, 194 bytes in the worst corner");
    snprintf(x.f.destName, sizeof x.f.destName, "ABCDEFGHIJKLMN"); // 14 characters
    x.f.textLen = MC5_TEXT_MAX;
    TEST_ASSERT_GREATER_THAN_MESSAGE(0, mc5Encode(x.f, out, sizeof out), "type 6, 195 bytes with a 14 character name");
    x.f.textLen = MC5_TEXT_MAX + 1;
    TEST_ASSERT_EQUAL_INT(MC5_E_RANGE, mc5Encode(x.f, out, sizeof out));
    // longest position: all 19 values, 15 further values of 4 bytes, 15 relays, comment and name of 31 bytes
    Fr y;
    Rng q2 = {3};
    genFrame(q2, y, MC5_POS);
    y.f.relayCount = 15;
    y.f.targeted = 1;
    y.f.hop = 15;
    y.f.present = (1u << 19) - 1;
    y.f.val[MC5_F_GROUPS] = 6;
    y.f.val[MC5_F_MOVE] = 359 << 10;
    for (int i = 0; i < MC5_F_COUNT; i++)
        if (TB[i] && i != MC5_F_VER)
            y.f.val[i] = (int32_t)((1u << TB[i]) - 1) - TO[i];
    y.f.val[MC5_F_VER] = 3;
    for (int j = 0; j < 6; j++)
        y.f.group[j] = 131071;
    y.f.extraCount = 15;
    for (int i = 0; i < 15; i++)
        y.f.extra[i].no = (uint8_t)(1 + i), y.f.extra[i].val = INT32_MAX;
    y.f.symTable = '\\';
    y.f.symbol = '>';
    y.f.commentLen = y.f.nameLen = 31;
    int pl = mc5Encode(y.f, out, sizeof out);
    TEST_ASSERT_GREATER_THAN_MESSAGE(0, pl, "longest position does not fit 255 bytes");
    printf("longest position: %d bytes\n", pl);
}

#define REJ(m, code) \
    do { \
        uint8_t o_[300]; \
        int r_ = mc5Encode(m, o_, sizeof o_); \
        if (r_ != (code)) \
            FAIL_AT("encoder", __LINE__, sf("expected %d, got %d", (int)(code), r_)); \
    } while (0)
#define REJ_R(m) REJ(m, MC5_E_RANGE)
#define REJ_OK(m) \
    do { \
        uint8_t o_[300]; \
        if (mc5Encode(m, o_, sizeof o_) < 0) \
            FAIL_AT("encoder", __LINE__, std::string("expected success")); \
    } while (0)

void test_encoder_errors(void)
{
    const Mc5Frame &text = baseOf([](const Mc5Frame &f) { return f.type == MC5_TEXT && f.destKind == MC5_TO_GROUP; }, "no group text");
    const Mc5Frame &call = baseOf([](const Mc5Frame &f) { return f.type == MC5_TEXT && f.destKind == MC5_TO_CALL; }, "no call text");
    const Mc5Frame &svc = baseOf([](const Mc5Frame &f) { return f.type == MC5_TEXT && f.destKind == MC5_TO_SERVICE; }, "no service text");
    const Mc5Frame &tag = baseOf([](const Mc5Frame &f) { return f.type == MC5_TEXT && f.destKind == MC5_TO_TAG; }, "no tag text");
    const Mc5Frame &pos = baseOf([](const Mc5Frame &f) { return f.type == MC5_POS && f.present == (1u << 19) - 1; }, "no full position");
    const Mc5Frame &hey = baseOf([](const Mc5Frame &f) { return f.type == MC5_HEY && f.reportCount > 0; }, "no HEY");
    const Mc5Frame &hn = baseOf([](const Mc5Frame &f) { return f.type == MC5_HN; }, "no HN");
    const Mc5Frame &ack4 = baseOf([](const Mc5Frame &f) { return f.type == MC5_TEXT_ACK; }, "no type 4");
    const Mc5Frame &ack5 = baseOf([](const Mc5Frame &f) { return f.type == MC5_ACK; }, "no type 5");
    const Mc5Frame &ext = baseOf([](const Mc5Frame &f) { return f.type >= MC5_EXT_FIRST; }, "no extension");
    Mc5Frame m;

    // types
    m = text; m.type = 7; REJ(m, MC5_E_TYPE);
    for (int t = 8; t < 16; t++) { m = text; m.type = (uint8_t)t; REJ(m, MC5_E_TYPE); }
    m = text; m.type = 32; REJ(m, MC5_E_TYPE);
    m = text; m.type = 255; REJ(m, MC5_E_TYPE);
    m = text; m.type = 128; REJ(m, MC5_E_TYPE); // 0x80 | 128 would go out as type 0
    m = text; m.type = 159; REJ(m, MC5_E_TYPE);

    // header
    m = text; m.call[0] = 0; REJ_R(m);
    m = text; strcpy(m.call, "dk5en"); REJ_R(m);
    m = text; strcpy(m.call, "DK5EN-1"); REJ_R(m);
    m = text; strcpy(m.call, "ABCDEFGHIJ"); REJ_R(m);
    m = text; memset(m.call, 'A', 10); REJ_R(m); // no NUL
    m = text; m.call[1] = (char)0xC4; REJ_R(m);
    m = text; m.ssid = 111; REJ_R(m);
    m = text; m.ssid = 127; REJ_R(m);
    m = text; m.ssid = 200; REJ_R(m);
    m = text; m.hop = 8; m.targeted = 0; REJ_R(m);
    m = text; m.targeted = 1; m.relayCount = 15; m.hop = 16; REJ_R(m);
    m = text; m.targeted = 1; m.relayCount = 2; m.hop = 3; REJ_R(m);
    m = text; m.relayCount = 16; REJ_R(m);

    // priority: 2 bits, all four values are valid (3 is reserved, but a relay must keep it)
    m = text; m.prio = 4; REJ_R(m);
    m = text; m.prio = 255; REJ_R(m);
    for (uint8_t p = 0; p < 4; p++)
    {
        m = text; m.prio = p; REJ_OK(m);
        m = hn; m.prio = p; REJ_OK(m);
    }

    // destination
    m = text; m.destKind = 5; REJ_R(m);
    m = text; m.destGroup = 0; REJ_R(m);
    m = text; m.destGroup = 131072; REJ_R(m);
    m = call; m.destName[0] = 0; REJ_R(m);
    m = call; strcpy(m.destName, "ABCDEFG"); REJ_R(m);
    m = call; strcpy(m.destName, "dl1abc"); REJ_R(m);
    m = call; strcpy(m.destName, "DL-1"); REJ_R(m);
    m = call; m.destSsid = 111; REJ_R(m);
    m = tag; m.destName[0] = 0; REJ_R(m);
    memset(m.destName, 'A', 16); REJ_R(m);
    m = tag; strcpy(m.destName, "#ABC"); REJ_R(m);
    m = tag; strcpy(m.destName, "abc"); REJ_R(m);
    m = svc; strcpy(m.destName, "DL1ABC"); REJ_R(m);
    m = svc; strcpy(m.destName, "DL1ABC-1"); REJ_R(m);
    m = svc; strcpy(m.destName, "DL1ABC-12"); REJ_R(m);
    m = svc; strcpy(m.destName, "A-0"); REJ_R(m);

    // text
    m = call; m.textKind = 4; REJ_R(m);
    m = call; m.textLen = 196; REJ_R(m);
    m = call; m.textKind = 1; m.textLen = 0; REJ_R(m);
    m = call; m.textKind = 3; m.textLen = 0; REJ_R(m);
    m = call; m.text = NULL; m.textLen = 3; REJ_R(m);
    m = text; m.ackRequest = true; REJ_R(m); // group
    m = text; m.destKind = MC5_TO_ALL; m.ackRequest = true; REJ_R(m);
    m = tag; m.ackRequest = true; REJ_R(m);
    m = call; m.id = 1000; m.ackRequest = true; REJ_R(m); // counter above 999
    m = ext; m.textLen = 196; REJ_R(m);

    // type 6: long text part
    Mc5Frame part = text;
    part.type = MC5_TEXT_PART;
    part.part = 1;
    part.total = 2;
    part.id = 5;
    m = part; REJ_OK(m);
    m = part; m.part = 16; m.total = 16; REJ_OK(m);
    m = part; m.part = 2; m.total = 16; REJ_OK(m);
    m = part; m.total = 1; m.part = 1; REJ_R(m);
    m = part; m.total = 0; m.part = 0; REJ_R(m);
    m = part; m.total = 17; REJ_R(m);
    m = part; m.total = 255; REJ_R(m);
    m = part; m.part = 0; REJ_R(m);
    m = part; m.part = 3; REJ_R(m);       // above total
    m = part; m.part = 17; m.total = 16; REJ_R(m);
    m = part; m.textLen = 0; REJ_R(m);    // never empty
    m = part; m.textKind = 1; m.textLen = 0; REJ_R(m);
    m = part; m.textLen = 196; REJ_R(m);
    m = part; m.id = 1000; REJ_R(m);      // counter above 999, also without ACK request
    m = part; m.id = (3u << 10) | 1023; REJ_R(m);
    m = part; m.id = (3u << 10) | 999; REJ_OK(m);
    m = part; m.ackRequest = true; REJ_R(m); // group destination
    m = part; m.destKind = MC5_TO_CALL; strcpy(m.destName, "DL1ABC"); m.ackRequest = true; REJ_OK(m);
    m = part; m.destKind = MC5_TO_CALL; strcpy(m.destName, "DL1ABC"); m.ackRequest = true; m.id = 1000; REJ_R(m);
    m = part; m.textKind = 4; REJ_R(m);
    m = part; m.prio = 3; m.targeted = 1; m.relayCount = 2; m.hop = 2; REJ_OK(m);

    // type 4
    m = ack4; m.destKind = MC5_TO_ALL; REJ_R(m);
    m = ack4; m.destKind = MC5_TO_GROUP; m.destGroup = 5; REJ_R(m);
    m = ack4; m.destKind = MC5_TO_TAG; strcpy(m.destName, "ABC"); REJ_R(m);
    m = ack4; m.ackNo = 1000; REJ_R(m);
    m = ack4; m.ackNo = 1024; REJ_R(m);

    // type 5 takes every id, only the hop is limited
    m = ack5; m.hop = 8; REJ_R(m);
    m = ack5; m.prio = 3; REJ_OK(m); // type 5 has no priority bits: ignored
    m = ack5; m.type = 6; REJ_R(m); // now long text: the hop-only fields give an empty destination and part 0

    // position
    m = pos; m.lat = 540001; REJ_R(m);
    m = pos; m.lat = -540001; REJ_R(m);
    m = pos; m.lat = INT32_MIN; REJ_R(m);
    m = pos; m.lon = 1080001; REJ_R(m);
    m = pos; m.lon = -1080001; REJ_R(m);
    m = pos; m.lon = INT32_MAX; REJ_R(m);
    m = pos; m.symTable = ' '; REJ_R(m);
    m = pos; m.symbol = 0x7F; REJ_R(m);
    m = pos; m.symTable = (char)0x80; REJ_R(m);
    m = pos; m.commentLen = 32; REJ_R(m);
    m = pos; m.nameLen = 32; REJ_R(m);
    m = pos; m.comment = NULL; m.commentLen = 2; REJ_R(m);
    m = pos; m.present = 1u << 19; REJ_R(m);
    m = pos; m.present |= 0x80000000u; REJ_R(m);
    for (int i = 0; i < MC5_F_COUNT; i++)
    {
        if (!TB[i] || i == MC5_F_VER)
            continue;
        m = pos; m.val[i] = -TO[i] - 1; REJ_R(m);
        m = pos; m.val[i] = (int32_t)((1u << TB[i]) - TO[i]); REJ_R(m);
        m = pos; m.val[i] = INT32_MIN; REJ_R(m);
        m = pos; m.val[i] = INT32_MAX; REJ_R(m);
    }
    m = pos; m.val[MC5_F_GROUPS] = 0; REJ_R(m);
    m = pos; m.val[MC5_F_GROUPS] = 7; REJ_R(m);
    m = pos; m.val[MC5_F_GROUPS] = -1; REJ_R(m);
    m = pos; m.group[0] = 0; REJ_R(m);
    m = pos; m.group[m.val[MC5_F_GROUPS] - 1] = 131072; REJ_R(m);
    m = pos; m.val[MC5_F_VER] = 0; REJ_R(m);
    m = pos; m.val[MC5_F_VER] = 4; REJ_R(m);
    m = pos; m.val[MC5_F_VER] = -1; REJ_R(m);
    m = pos; m.val[MC5_F_MOVE] = 360 << 10; REJ_R(m);
    m = pos; m.val[MC5_F_MOVE] = -1; REJ_R(m);
    m = pos; m.val[MC5_F_MOVE] = (360 << 10) | 5; REJ_R(m);

    // further position values
    {
        Mc5Frame px = pos;
        px.extraCount = 1;
        px.extra[0].no = 1;
        px.extra[0].val = 0;
        m = px; REJ_OK(m);
        m = px; m.extraCount = 16; REJ_R(m);
        m = px; m.extraCount = 255; REJ_R(m);
        m = px; m.extra[0].no = 0; REJ_R(m);
        m = px; m.extra[0].no = 64; REJ_R(m);
        m = px; m.extra[0].no = 255; REJ_R(m);
        m = px; m.extra[0].no = 63; REJ_OK(m);
        m = px; m.extraCount = 2; m.extra[1].no = 1; REJ_R(m);   // equal
        m = px; m.extraCount = 2; m.extra[0].no = 5; m.extra[1].no = 4; REJ_R(m); // descending
        m = px; m.extraCount = 2; m.extra[1].no = 2; REJ_OK(m);
        m = px; m.extraCount = 3; m.extra[1].no = 2; m.extra[2].no = 2; REJ_R(m);
        m = px; m.extraCount = 15; for (int i = 0; i < 15; i++) m.extra[i].no = (uint8_t)(49 + i); REJ_OK(m);
        m = px; m.extraCount = 15; for (int i = 0; i < 15; i++) m.extra[i].no = (uint8_t)(50 + i); REJ_R(m); // 64
        m = px; m.present = 1u << 19; REJ_R(m); // the 20th flag is extraCount, never a bit of `present`
        m = px; m.extraCount = 0; m.extra[0].no = 200; REJ_OK(m); // no flag: entries ignored
        m = ext; m.extraCount = 5; REJ_OK(m);
    }

    // HEY
    m = hey; m.fwSub = 0x20; REJ_R(m);
    m = hey; m.fwSub = 0x7F; REJ_R(m);
    m = hey; m.salt = 16; REJ_R(m);
    m = hey; m.ncntKnown = true; m.ncnt = 128; REJ_R(m);
    m = hey; m.reportCount = 16; REJ_R(m);
    m = hey; m.report[0].snr = 32; REJ_R(m);
    m = hey; m.report[0].snr = -33; REJ_R(m);
    m = hey; m.report[0].cntKnown = true; m.report[0].cnt = 128; REJ_R(m);

    // HN
    m = hn; m.targeted = true; REJ_R(m);
    m = hn; m.hop = 1; REJ_R(m);
    m = hn; m.relayCount = 1; REJ_R(m);
    m = hn; m.ncnt = 128; REJ_R(m);
    m = hn; m.heardCount = 9; REJ_R(m);
    m = hn; m.heardCount = 16; REJ_R(m);
}

void test_encoder_ignores(void)
{
    // fields of other types and values whose "known" flag is 0 are ignored
    Rng r = {31};
    for (int it = 0; it < 3000; it++)
    {
        Fr x;
        genFrame(r, x, randType(r));
        uint8_t a[255], b[255];
        int n = mc5Encode(x.f, a, sizeof a);
        TEST_ASSERT_GREATER_THAN(0, n);
        Fr y;
        memcpy(&y.f, &x.f, sizeof y.f);
        memcpy(y.text, x.text, sizeof y.text);
        memcpy(y.comment, x.comment, sizeof y.comment);
        memcpy(y.name, x.name, sizeof y.name);
        y.f.text = y.text;
        y.f.comment = y.comment;
        y.f.name = y.name;
        Mc5Frame &f = y.f;
        uint8_t t = f.type;
        if (t == MC5_ACK)
        {
            f.server = f.track = f.mesh = f.offline = true;
            f.relayCount = 9;
            f.targeted = true;
            f.ssid = 200;
            f.call[0] = 'a';
        }
        if (t != MC5_POS)
        {
            f.extraCount = 9;
            for (int i = 0; i < MC5_EXTRA_MAX; i++)
                f.extra[i].no = 0, f.extra[i].val = INT32_MIN;
        }
        if (t != MC5_TEXT_PART)
        {
            f.part = 0;
            f.total = 77;
        }
        if (t == MC5_ACK)
            f.prio = 3;
        if (t != MC5_TEXT && t != MC5_TEXT_PART && t < MC5_EXT_FIRST)
        {
            f.text = NULL;
            f.textLen = 77;
            f.textKind = 3;
            f.ackRequest = true;
        }
        if (t != MC5_TEXT && t != MC5_TEXT_ACK && t != MC5_TEXT_PART && t != MC5_RM)
        {
            f.destKind = 4;
            f.destGroup = 0xFFFFFFFFu;
            strcpy(f.destName, "dl1abc-1");
            f.destSsid = 250;
        }
        if (t != MC5_TEXT_ACK)
        {
            f.rej = true;
            f.ackNo = 5000;
        }
        if (t != MC5_POS)
        {
            f.lat = INT32_MAX;
            f.lon = INT32_MIN;
            f.present = 0xFFFFFFFFu;
            f.commentLen = f.nameLen = 200;
            f.comment = NULL;
            for (int i = 0; i < MC5_F_COUNT; i++)
                f.val[i] = INT32_MIN;
        }
        else
        {
            f.val[MC5_F_Y] = 12345;
            for (int i = 0; i < MC5_F_COUNT; i++)
                if (!((f.present >> i) & 1))
                    f.val[i] = INT32_MIN;
            if (!((f.present >> MC5_F_GROUPS) & 1))
                f.group[0] = 0;
        }
        if (t != MC5_HEY)
        {
            f.gateway = true;
            f.fwSub = 1;
            f.salt = 99;
            f.reportCount = 200;
            f.fw = f.hw = 3;
        }
        else
        {
            if (!f.ncntKnown)
                f.ncnt = 200;
            for (int i = 0; i < f.reportCount; i++)
                if (!f.report[i].cntKnown)
                    f.report[i].cnt = 250;
        }
        if (t != MC5_HN && t != MC5_HEY)
        {
            f.ncnt = 250;
            f.ncntKnown = true;
        }
        if (t != MC5_HN)
        {
            f.heardCount = 99;
            f.truncated = true;
        }
        if (t == MC5_ACK || t == MC5_TEXT_ACK || t == MC5_HN || t == MC5_HEY || t == MC5_POS)
            f.textKind = 3;
        if (t != MC5_RM)
        {
            f.rmReply = true;
            f.rmCmd = 99;
            f.rmResult = 3;
            f.rmCtr = 0xFFFFFFFFu;
            memset(f.rmTag, 0xEE, sizeof f.rmTag);
        }
        if (t == MC5_TEXT || t == MC5_TEXT_PART)
        {
            f.destSsid = f.destKind == MC5_TO_CALL ? f.destSsid : 250;
            if (f.destKind != MC5_TO_GROUP)
                f.destGroup = 0xFFFFFFFFu;
            if (f.destKind == MC5_TO_ALL || f.destKind == MC5_TO_GROUP)
                strcpy(f.destName, "zz#");
        }
        int n2 = mc5Encode(f, b, sizeof b);
        if (n2 != n || memcmp(a, b, (size_t)n))
            FAIL_AT("ignores", it, sf("type %u: %d vs %d", t, n, n2));
    }
}

// ---- 6. callsigns and hash ---------------------------------------------------------

void test_call_parse_format(void)
{
    struct { const char *s; const char *base; int code; } ok[] = {
        {"DK5EN-98", "DK5EN", 98}, {"DK5EN", "DK5EN", 0}, {"DK5EN-0", "DK5EN", 110}, {"DK5EN-00", "DK5EN", 100},
        {"DK5EN-01", "DK5EN", 101}, {"DK5EN-09", "DK5EN", 109}, {"DK5EN-1", "DK5EN", 1}, {"DK5EN-9", "DK5EN", 9},
        {"DK5EN-10", "DK5EN", 10}, {"A-99", "A", 99}, {"ABCDEFGHI-5", "ABCDEFGHI", 5}, {"9", "9", 0},
    };
    for (size_t i = 0; i < sizeof ok / sizeof ok[0]; i++)
    {
        char base[10];
        uint8_t ssid = 77;
        if (!mc5CallParse(ok[i].s, base, ssid) || strcmp(base, ok[i].base) || ssid != ok[i].code)
            FAIL_AT("call", (int)i, std::string(ok[i].s));
    }
    const char *bad[] = {"", "-1", "dk5en", "DK5EN-", "DK5EN--1", "DK5EN-100", "DK5EN-000", "DK5EN-1x", "DK5EN-x", "DK5EN-1-2",
                         "DK5EN ", "ABCDEFGHIJ", "ABCDEFGHIJ-1", "DK5EN-001", "DK-5EN", "DK5en-1", "DK5EN/P", "DK5EN-+1"};
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++)
    {
        char base[10] = "keep";
        uint8_t ssid = 77;
        if (mc5CallParse(bad[i], base, ssid))
            FAIL_AT("call", (int)i, std::string("accepted ") + bad[i]);
    }
    for (int code = 0; code < 128; code++)
    {
        char s[16], base[10];
        uint8_t back = 0;
        bool f = mc5CallFormat("DK5EN", (uint8_t)code, s, sizeof s);
        if (f != (code <= 110))
            FAIL_AT("call", code, std::string("format validity"));
        if (!f)
            continue;
        if (!mc5CallParse(s, base, back) || strcmp(base, "DK5EN") || back != code)
            FAIL_AT("call", code, std::string("round trip ") + s);
    }
    char s[16];
    TEST_ASSERT_TRUE(mc5CallFormat("DK5EN", 98, s, sizeof s));
    TEST_ASSERT_EQUAL_STRING("DK5EN-98", s);
    mc5CallFormat("DK5EN", 101, s, sizeof s);
    TEST_ASSERT_EQUAL_STRING("DK5EN-01", s);
    mc5CallFormat("DK5EN", 100, s, sizeof s);
    TEST_ASSERT_EQUAL_STRING("DK5EN-00", s);
    mc5CallFormat("DK5EN", 110, s, sizeof s);
    TEST_ASSERT_EQUAL_STRING("DK5EN-0", s);
    mc5CallFormat("DK5EN", 0, s, sizeof s);
    TEST_ASSERT_EQUAL_STRING("DK5EN", s);
    mc5CallFormat("DK5EN", 7, s, sizeof s);
    TEST_ASSERT_EQUAL_STRING("DK5EN-7", s);
    // capacity: exact fit works, one less fails and leaves the buffer alone
    char tight[9];
    memset(tight, 'x', sizeof tight);
    TEST_ASSERT_TRUE(mc5CallFormat("DK5EN", 98, tight, 9));
    TEST_ASSERT_EQUAL_STRING("DK5EN-98", tight);
    memset(tight, 'x', sizeof tight);
    TEST_ASSERT_FALSE(mc5CallFormat("DK5EN", 98, tight, 8));
    TEST_ASSERT_EQUAL_CHAR('x', tight[0]);
    TEST_ASSERT_FALSE(mc5CallFormat("DK5EN", 98, tight, 0));
    TEST_ASSERT_FALSE(mc5CallFormat("", 0, s, sizeof s));
    TEST_ASSERT_FALSE(mc5CallFormat("ABCDEFGHIJ", 0, s, sizeof s));
    TEST_ASSERT_TRUE(mc5CallFormat("ABCDEFGHI", 99, s, 14)); // 14 always fits
}

void test_call_hash(void)
{
    TEST_ASSERT_EQUAL_HEX16(0x9B5C, mc5CallHash("DK5EN", 98, 0));
    TEST_ASSERT_EQUAL_HEX16(0x9930, mc5CallHash("DK5EN", 98, 1));
    TEST_ASSERT_EQUAL_HEX16(0x85F5, mc5CallHash("DK5EN", 1, 0));
    TEST_ASSERT_EQUAL_HEX16(0x85F5, mc5CallHash("DK5EN", 101, 0)); // DK5EN-01
    TEST_ASSERT_EQUAL_HEX16(0x9B48, mc5CallHash("DK5EN", 14, 0));
    uint16_t none = mc5CallHash("DK5EN", 0, 0);
    TEST_ASSERT_EQUAL_HEX16(none, mc5CallHash("DK5EN", 110, 0)); // -0
    TEST_ASSERT_EQUAL_HEX16(none, mc5CallHash("DK5EN", 100, 0)); // -00
    for (int c = 1; c < 10; c++)
        TEST_ASSERT_EQUAL_HEX16(mc5CallHash("DK5EN", (uint8_t)c, 3), mc5CallHash("DK5EN", (uint8_t)(100 + c), 3));
    TEST_ASSERT_NOT_EQUAL(mc5CallHash("DK5EN", 98, 0), mc5CallHash("DK5EN", 97, 0));
    TEST_ASSERT_NOT_EQUAL(mc5CallHash("DK5EN", 98, 0), mc5CallHash("DK5EM", 98, 0));
}

// ---- 7. relay use --------------------------------------------------------------------

static void relayCheck(const uint8_t *in, size_t len, const char *what, int no)
{
    Exact ex(in, len);
    Mc5Frame d;
    if (mc5Decode(ex.p, ex.n, d))
        FAIL_AT(what, no, std::string("decode"));
    if (d.type != MC5_TEXT && d.type != MC5_TEXT_PART && d.type < MC5_EXT_FIRST)
        return;
    if (!d.targeted && d.relayCount < MC5_RELAYS_MAX)
        d.relay[d.relayCount++] = 0xBEEF;
    if (d.hop)
        d.hop--;
    uint8_t out[255];
    int n = mc5Encode(d, out, sizeof out);
    if (n < 0)
        FAIL_AT(what, no, sf("re-encode %d", n));
    // body bytes: the last textLen bytes of both frames
    if (n < d.textLen || memcmp(out + n - d.textLen, in + len - d.textLen, d.textLen))
        FAIL_AT(what, no, std::string("body changed"));
    Mc5Frame e;
    if (mc5Decode(out, (size_t)n, e))
        FAIL_AT(what, no, std::string("relayed frame does not decode"));
    if (e.textLen != d.textLen || (d.textLen && memcmp(e.text, d.text, d.textLen)) || e.textKind != d.textKind)
        FAIL_AT(what, no, std::string("relayed body differs"));
    if (e.prio != d.prio || e.part != d.part || e.total != d.total)
        FAIL_AT(what, no, std::string("relay changed priority or part"));
    if (e.hop != d.hop || e.relayCount != d.relayCount)
        FAIL_AT(what, no, std::string("relayed header differs"));
}

void test_relay_keeps_body(void)
{
    for (const Line &l : hand())
        relayCheck(l.bytes.data(), l.bytes.size(), "hand.txt", l.no);
    Rng r = {4242};
    int kinds[4] = {0, 0, 0, 0}, exts = 0;
    for (int it = 0; it < 6000; it++)
    {
        Fr x;
        uint8_t type = it & 1 ? (uint8_t)(MC5_EXT_FIRST + r.below(16)) : (uint8_t)(it & 2 ? MC5_TEXT : MC5_TEXT_PART);
        genFrame(r, x, type);
        if (type == MC5_TEXT || type == MC5_TEXT_PART)
            kinds[x.f.textKind]++;
        else
            exts++;
        uint8_t out[255];
        int n = mc5Encode(x.f, out, sizeof out);
        if (n < 0)
            FAIL_AT("relay", it, std::string("encode"));
        relayCheck(out, (size_t)n, "relay", it);
    }
    for (int k = 0; k < 4; k++)
        TEST_ASSERT_GREATER_THAN_MESSAGE(100, kinds[k], "relay test lacks a text kind");
    TEST_ASSERT_GREATER_THAN(100, exts);
}

// ---- 7. remote management, type 24 ------------------------------------------------

// The command numbers are permanent: this table is the pin. A new command is appended to RM_COMMAND_LIST and to this table with
// the next number; reordering or removing one fails here, because a node of an older version would run another command.
static const char *const RM_PINNED[] = {"reboot", "status", "sendpos", "sendtrack", "sync",  "gps",       "track", "display", "led",
                                        "gateway", "mesh",  "txpower",  "setout",    "chgled", "radio",   "sens",  "txq",     "mbox",
                                        "maxhop", "name",   "atxt",     "pos",       "mh",     "net",     "upd",   "blockcall", "pins",
                                        "gpio"};

void test_rm_command_numbers_are_pinned(void)
{
    const size_t n = sizeof RM_PINNED / sizeof RM_PINNED[0];
    TEST_ASSERT_EQUAL_UINT_MESSAGE(n, RM_COMMAND_COUNT, "RM_COMMAND_LIST and the pinned table differ in length");
    for (size_t i = 0; i < n; i++)
    {
        const char *c = mc5RmName((uint8_t)(i + 1));
        TEST_ASSERT_NOT_NULL(c);
        if (strcmp(c, RM_PINNED[i]))
            FAIL_AT("rm numbers", (int)i + 1, sf("number %u is '%s', pinned '%s'", (unsigned)i + 1, c, RM_PINNED[i]));
        TEST_ASSERT_EQUAL_UINT8((uint8_t)(i + 1), mc5RmNumber((const uint8_t *)RM_PINNED[i], strlen(RM_PINNED[i])));
    }
    TEST_ASSERT_NULL(mc5RmName(0));
    TEST_ASSERT_NULL(mc5RmName((uint8_t)(n + 1)));
    TEST_ASSERT_NULL(mc5RmName(254));
    TEST_ASSERT_NULL(mc5RmName(MC5_RM_KEPT));
    TEST_ASSERT_EQUAL_UINT8(0, mc5RmNumber((const uint8_t *)"dfu", 3));
    TEST_ASSERT_EQUAL_UINT8(0, mc5RmNumber((const uint8_t *)"rebo", 4));
    TEST_ASSERT_EQUAL_UINT8(0, mc5RmNumber((const uint8_t *)"rebootx", 7));
    TEST_ASSERT_EQUAL_UINT8(0, mc5RmNumber((const uint8_t *)"", 0));
    TEST_ASSERT_TRUE(mc5RmIsSync(5));
    TEST_ASSERT_FALSE(mc5RmIsSync(1));
    TEST_ASSERT_FALSE(mc5RmIsSync(0));
}

static Mc5Frame rmCommand(void)
{
    Mc5Frame f;
    memset(&f, 0, sizeof f);
    f.type = MC5_RM;
    strcpy(f.call, "DK5EN");
    f.ssid = 98;
    f.id = 7;
    f.mesh = true;
    f.hop = 4;
    f.destKind = MC5_TO_CALL;
    strcpy(f.destName, "DK5EN");
    f.destSsid = 90;
    f.rmCtr = 1;
    f.rmCmd = 1;
    for (int i = 0; i < 8; i++)
        f.rmTag[i] = (uint8_t)(i + 1);
    return f;
}

void test_rm_frame_layout_and_rejects(void)
{
    // layout of the sheet, byte for byte: the `reboot` command of the vectors is 32 bytes
    Mc5Frame f = rmCommand();
    uint8_t out[255];
    int n = mc5Encode(f, out, sizeof out);
    TEST_ASSERT_EQUAL_INT(32, n);
    TEST_ASSERT_EQUAL_STRING("98444B35454EE20000000724008F0EBE922D0000000040400102030405060708", hx(out, (size_t)n).c_str());
    Mc5Frame d;
    TEST_ASSERT_EQUAL_INT(0, mc5Decode(out, (size_t)n, d));
    TEST_ASSERT_EQUAL_STRING(fmt(f).c_str(), fmt(d).c_str());
    TEST_ASSERT_EQUAL_UINT8(0, d.textLen);

    // a relay that knows no type 24 body keeps the frame: the body after the header padding is one opaque block
    {
        Mc5Frame o = d;
        o.type = 17;
        o.text = out + 13;
        o.textLen = (uint8_t)(n - 13);
        uint8_t o2[255];
        int n2 = mc5Encode(o, o2, sizeof o2);
        TEST_ASSERT_EQUAL_INT(n, n2);
        TEST_ASSERT_EQUAL_MEMORY(out + 1, o2 + 1, (size_t)n - 1);
    }

    // encoder refusals
    struct { const char *why; void (*mut)(Mc5Frame &); } bad[] = {
        {"destination all", [](Mc5Frame &m) { m.destKind = MC5_TO_ALL; }},
        {"destination group", [](Mc5Frame &m) { m.destKind = MC5_TO_GROUP; m.destGroup = 5; }},
        {"destination tag", [](Mc5Frame &m) { m.destKind = MC5_TO_TAG; strcpy(m.destName, "TAG"); }},
        {"destination service", [](Mc5Frame &m) { m.destKind = MC5_TO_SERVICE; strcpy(m.destName, "SERVICE-1234"); }},
        {"command number 0", [](Mc5Frame &m) { m.rmCmd = 0; }},
        {"result 1 in a command", [](Mc5Frame &m) { m.rmResult = 1; }},
        {"result 2", [](Mc5Frame &m) { m.rmReply = true; m.rmResult = 2; m.text = (const uint8_t *)"x"; m.textLen = 1; }},
        {"result 3", [](Mc5Frame &m) { m.rmReply = true; m.rmResult = 3; m.text = (const uint8_t *)"x"; m.textLen = 1; }},
        {"reply without text", [](Mc5Frame &m) { m.rmReply = true; m.rmCmd = 0; }},
        {"coded text kind without text", [](Mc5Frame &m) { m.textKind = 1; }},
        {"text kind 4", [](Mc5Frame &m) { m.textKind = 4; m.text = (const uint8_t *)"x"; m.textLen = 1; }},
        {"text above 195", [](Mc5Frame &m) { static uint8_t big[196]; m.text = big; m.textLen = 196; }},
    };
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++)
    {
        Mc5Frame m = rmCommand();
        bad[i].mut(m);
        int r = mc5Encode(m, out, sizeof out);
        if (r >= 0)
            FAIL_AT("rm reject", (int)i, sf("encoder accepted: %s", bad[i].why));
    }
    // a reply with number 0 and with a number, an unknown number in a command: the codec carries them, the converters decide
    {
        Mc5Frame m = rmCommand();
        m.rmReply = true;
        m.rmCmd = 0;
        m.text = (const uint8_t *)"rebooting";
        m.textLen = 9;
        TEST_ASSERT_GREATER_THAN(0, mc5Encode(m, out, sizeof out));
        m.rmCmd = 7;
        m.rmResult = 1;
        TEST_ASSERT_GREATER_THAN(0, mc5Encode(m, out, sizeof out));
        Mc5Frame c = rmCommand();
        for (int no : {29, 100, 254, 255})
        {
            c.rmCmd = (uint8_t)no;
            c.rmCtr = 0xFFFFFFFFu;
            int r = mc5Encode(c, out, sizeof out);
            TEST_ASSERT_GREATER_THAN(0, r);
            Mc5Frame e;
            Exact ex(out, (size_t)r);
            TEST_ASSERT_EQUAL_INT(0, mc5Decode(ex.p, ex.n, e));
            TEST_ASSERT_EQUAL_UINT8((uint8_t)no, e.rmCmd);
        }
    }
    // decoder refusals: every one-bit change of the fixed part is either another valid frame or an error, never a crash;
    // the named ones are errors
    Mc5Frame g = rmCommand();
    n = mc5Encode(g, out, sizeof out);
    for (int cut = 0; cut < n; cut++)
    {
        Exact ex(out, (size_t)cut);
        if (cut && mc5Decode(ex.p, ex.n, d) == 0)
            FAIL_AT("rm truncation", cut, std::string("accepted"));
    }
    uint8_t b[64];
    memcpy(b, out, (size_t)n);
    b[12] |= 0x01; // padding bits of the header block (the 13th byte holds the last header bits and the padding)
    TEST_ASSERT_NOT_EQUAL(0, mc5Decode(b, (size_t)n, d));
    memcpy(b, out, (size_t)n);
    b[23] |= 0x02; // padding between the text kind and the tag
    TEST_ASSERT_NOT_EQUAL(0, mc5Decode(b, (size_t)n, d));
    for (int bit = 0; bit < n * 8; bit++)
    {
        memcpy(b, out, (size_t)n);
        b[bit >> 3] ^= (uint8_t)(0x80 >> (bit & 7));
        Exact ex(b, (size_t)n);
        Mc5Frame e;
        int r = mc5Decode(ex.p, ex.n, e);
        if (r == 0 && e.type == MC5_RM)
        {
            // a changed frame that still decodes must encode back to exactly the changed bytes
            uint8_t again[255];
            if (mc5Encode(e, again, sizeof again) != n || memcmp(again, b, (size_t)n))
                FAIL_AT("rm bit flip", bit, std::string("decoded but does not encode back"));
        }
    }
    // a command with destination other than a station, as bytes: kind bits 00 (all) right after the header block
    memcpy(b, out, (size_t)n);
    b[13] &= 0x3F; // the first two bits after the header padding are the destination kind: station is 10
    TEST_ASSERT_NOT_EQUAL(0, mc5Decode(b, (size_t)n, d));
}


int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_hand_frames);
    RUN_TEST(test_python_vectors);
    RUN_TEST(test_service_name_without_base);
    RUN_TEST(test_reject_frames);
    RUN_TEST(test_random_valid_frames_roundtrip);
    RUN_TEST(test_truncation_and_extension);
    RUN_TEST(test_random_bytes_one_valid_encoding);
    RUN_TEST(test_mutated_valid_frames);
    RUN_TEST(test_encoder_capacity);
    RUN_TEST(test_encoder_errors);
    RUN_TEST(test_encoder_ignores);
    RUN_TEST(test_call_parse_format);
    RUN_TEST(test_call_hash);
    RUN_TEST(test_relay_keeps_body);
    RUN_TEST(test_rm_command_numbers_are_pinned);
    RUN_TEST(test_rm_frame_layout_and_rejects);
    return UNITY_END();
}
