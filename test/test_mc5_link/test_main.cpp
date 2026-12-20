// MC5-APP-01: src/mc5_link.cpp against test/golden/mc5_link/vectors.txt, every cap size of the builders, every truncation
// of the vector frames and 200,000 random inputs under ASan/UBSan.
#include <unity.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <string>
#include <vector>

#include "../support/repo_file.h"
#include "mc5_link.h"

namespace
{
uint64_t g_rng = 0x9E3779B97F4A7C15ull;
uint32_t rnd()
{
    g_rng ^= g_rng << 13;
    g_rng ^= g_rng >> 7;
    g_rng ^= g_rng << 17;
    return (uint32_t)(g_rng >> 16);
}

typedef std::vector<uint8_t> Bytes;

Bytes fromHex(const std::string &s)
{
    Bytes v;
    for (size_t i = 0; i + 1 < s.size(); i += 2)
        v.push_back((uint8_t)strtoul(s.substr(i, 2).c_str(), NULL, 16));
    return v;
}

// Exactly sized heap copy: ASan flags every byte read or written past it.
uint8_t *heapCopy(const uint8_t *p, size_t n)
{
    uint8_t *b = (uint8_t *)malloc(n ? n : 1);
    if (n)
        memcpy(b, p, n);
    return b;
}

struct Line
{
    std::string kind, name;
    Bytes frame;
    std::vector<std::pair<std::string, std::string> > f;
    std::vector<bool> used;
    int err = 0;   // bad lines: the named error

    const std::string *find(const char *k)
    {
        for (size_t i = 0; i < f.size(); i++)
            if (f[i].first == k)
            {
                used[i] = true;
                return &f[i].second;
            }
        return NULL;
    }
    uint32_t num(const char *k)
    {
        const std::string *s = find(k);
        char msg[80];
        snprintf(msg, sizeof(msg), "%s: missing field %s", name.c_str(), k);
        TEST_ASSERT_NOT_NULL_MESSAGE(s, msg);
        return (uint32_t)strtoul(s->c_str(), NULL, 10);
    }
    uint32_t numOr0(const char *k)
    {
        return find(k) ? num(k) : 0;
    }
    // Hex value "x..."; absent = empty.
    Bytes hex(const char *k)
    {
        const std::string *s = find(k);
        if (s == NULL)
            return Bytes();
        TEST_ASSERT_TRUE_MESSAGE(!s->empty() && (*s)[0] == 'x', k);
        return fromHex(s->substr(1));
    }
    std::string text(const char *k)
    {
        const Bytes b = hex(k);
        return std::string(b.begin(), b.end());
    }
    void allUsed()
    {
        for (size_t i = 0; i < f.size(); i++)
            TEST_ASSERT_TRUE_MESSAGE(used[i], (name + " " + f[i].first + " not compared").c_str());
    }
};

std::vector<Line> g_lines;
int g_kinds[3];   // in, out, bad

std::vector<std::string> split(const std::string &s, char c)
{
    std::vector<std::string> r(1);
    for (size_t i = 0; i < s.size(); i++)
    {
        if (s[i] == c)
            r.push_back(std::string());
        else
            r.back() += s[i];
    }
    return r;
}

void load()
{
    if (!g_lines.empty())
        return;
    const std::string all = repo_slurp("test/golden/mc5_link/vectors.txt");
    const std::vector<std::string> rows = split(all, '\n');
    for (size_t r = 0; r < rows.size(); r++)
    {
        if (rows[r].empty() || rows[r][0] == '#')
            continue;
        const std::vector<std::string> p = split(rows[r], ';');
        TEST_ASSERT_TRUE_MESSAGE(p.size() >= 3, rows[r].c_str());
        Line l;
        l.kind = p[0];
        l.name = p[1];
        l.frame = fromHex(p[2]);
        for (size_t i = 3; i < p.size(); i++)
        {
            const size_t eq = p[i].find('=');
            if (l.kind == "bad" && eq == std::string::npos)
            {
                l.err = p[i] == "length" ? MC5_E_LENGTH : p[i] == "range" ? MC5_E_RANGE : p[i] == "type" ? MC5_E_TYPE : 1;
                TEST_ASSERT_TRUE_MESSAGE(l.err < 0, p[i].c_str());
                continue;
            }
            TEST_ASSERT_TRUE_MESSAGE(eq != std::string::npos, rows[r].c_str());
            l.f.push_back(std::make_pair(p[i].substr(0, eq), p[i].substr(eq + 1)));
        }
        l.used.assign(l.f.size(), false);
        if (l.kind == "bad")
            TEST_ASSERT_TRUE_MESSAGE(l.err < 0, rows[r].c_str());
        g_lines.push_back(l);
    }
}

struct OpName { const char *name; uint8_t op; };
const OpName kOps[] = {
    {"QUERY", MC5_OP_QUERY}, {"SEND_TEXT", MC5_OP_SEND_TEXT}, {"TX_START", MC5_OP_TX_START}, {"TX_DATA", MC5_OP_TX_DATA},
    {"CANCEL", MC5_OP_CANCEL}, {"RX_ACK", MC5_OP_RX_ACK}, {"RX_DONE", MC5_OP_RX_DONE}, {"PROOF_TX", MC5_OP_PROOF_TX},
    {"KEY_TX", MC5_OP_KEY_TX}, {"RX_HAVE", MC5_OP_RX_HAVE}, {"STATE", MC5_OP_STATE}, {"SENT", MC5_OP_SENT},
    {"TX_NEED", MC5_OP_TX_NEED}, {"TX_STATE", MC5_OP_TX_STATE}, {"RX_OFFER", MC5_OP_RX_OFFER}, {"RX_DATA", MC5_OP_RX_DATA},
    {"RX_STATE", MC5_OP_RX_STATE}, {"PROOF_RX", MC5_OP_PROOF_RX}, {"KEY_RX", MC5_OP_KEY_RX}, {"ERROR", MC5_OP_ERROR}};

uint8_t opOf(const std::string &n)
{
    for (size_t i = 0; i < sizeof(kOps) / sizeof(kOps[0]); i++)
        if (n == kOps[i].name)
            return kOps[i].op;
    TEST_FAIL_MESSAGE(("unknown operation name " + n).c_str());
    return 0;
}

void expectBytes(const Bytes &want, const uint8_t *got, size_t n, const std::string &what)
{
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(want.size(), n, what.c_str());
    if (n)
        TEST_ASSERT_EQUAL_MEMORY_MESSAGE(want.data(), got, n, what.c_str());
}

void expectStr(const Bytes &want, const Mc5LinkStr &s, const std::string &what)
{
    expectBytes(want, (const uint8_t *)s.s, s.len, what);
}

// Parses an `in` line and compares every field; the ones the line does not list must be zero.
void checkIn(Line &l)
{
    uint8_t *b = heapCopy(l.frame.data(), l.frame.size());
    Mc5LinkIn v;
    memset(&v, 0x5A, sizeof(v));
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, mc5LinkParse(b, l.frame.size(), v), l.name.c_str());
    const std::string n = l.name;
    TEST_ASSERT_EQUAL_UINT8_MESSAGE(opOf(l.name), v.op, n.c_str());
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(l.numOr0("ref"), v.ref, (n + " ref").c_str());
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(l.numOr0("prio"), v.prio, (n + " prio").c_str());
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(l.numOr0("more"), v.more ? 1 : 0, (n + " more").c_str());
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(l.numOr0("piece"), v.piece, (n + " piece").c_str());
    expectStr(l.hex("dest"), v.dest, n + " dest");
    const bool wantStrings = l.name == "SEND_TEXT" || l.name == "TX_START";
    if (!wantStrings)
        TEST_ASSERT_NULL(v.dest.s);
    expectBytes(l.hex("data"), v.data, v.dataLen, n + " data");
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(l.numOr0("kind"), v.kind, (n + " kind").c_str());
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(l.numOr0("format"), v.format, (n + " format").c_str());
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(l.numOr0("size"), v.size, (n + " size").c_str());
    Bytes dg = l.hex("digest");
    if (dg.empty())
        dg.assign(8, 0);
    expectBytes(dg, v.digest, 8, n + " digest");
    expectStr(l.hex("name"), v.name, n + " name");
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(l.numOr0("index"), v.index, (n + " index").c_str());
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(l.numOr0("dir"), v.dir, (n + " dir").c_str());
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(l.numOr0("result"), v.result, (n + " result").c_str());
    l.allUsed();
    // pointers lie inside the input
    const uint8_t *ptrs[3] = {(const uint8_t *)v.dest.s, v.data, (const uint8_t *)v.name.s};
    const size_t lens[3] = {v.dest.len, v.dataLen, v.name.len};
    for (int i = 0; i < 3; i++)
        if (lens[i] > 0)
            TEST_ASSERT_TRUE_MESSAGE(ptrs[i] >= b && ptrs[i] + lens[i] <= b + l.frame.size(), n.c_str());
    free(b);
}

// Builds an `out` line from its fields with the given cap into buf; returns the builder's result.
int build(Line &l, uint8_t *buf, size_t cap)
{
    for (size_t i = 0; i < l.used.size(); i++)
        l.used[i] = false;
    const std::string &n = l.name;
    int r = -99;
    if (n == "STATE")
    {
        Mc5LinkState s;
        memset(&s, 0, sizeof(s));
        s.listen = (uint8_t)l.num("listen");
        s.features = l.num("features");
        s.textMax = (uint16_t)l.num("textMax");
        s.txXid = (uint16_t)l.num("txXid");
        s.rxXid = (uint16_t)l.num("rxXid");
        const std::string call = l.text("call");
        s.call = call.c_str();
        r = mc5LinkState(s, buf, cap);
    }
    else if (n == "SENT")
    {
        r = mc5LinkSent((uint16_t)l.num("ref"), (uint8_t)l.num("result"), (uint8_t)l.num("parts"), l.num("id"), buf, cap);
    }
    else if (n == "TX_NEED")
    {
        r = mc5LinkTxNeed((uint16_t)l.num("xid"), (uint8_t)l.num("index"), (uint8_t)l.num("count"), buf, cap);
    }
    else if (n == "TX_STATE" || n == "RX_STATE")
    {
        const uint16_t x = (uint16_t)l.num("xid");
        const uint8_t st = (uint8_t)l.num("state"), re = (uint8_t)l.num("reason"), d = (uint8_t)l.num("done"), t = (uint8_t)l.num("total");
        r = n == "TX_STATE" ? mc5LinkTxState(x, st, re, d, t, buf, cap) : mc5LinkRxState(x, st, re, d, t, buf, cap);
    }
    else if (n == "RX_OFFER")
    {
        Mc5Offer o;
        memset(&o, 0, sizeof(o));
        o.xid = (uint16_t)l.num("xid");
        o.kind = (uint8_t)l.num("kind");
        o.format = (uint8_t)l.num("format");
        o.size = l.num("size");
        o.blockLen = (uint8_t)l.num("blockLen");
        const Bytes dg = l.hex("digest");
        TEST_ASSERT_EQUAL_UINT32(8, dg.size());
        memcpy(o.digest, dg.data(), 8);
        const std::string nm = l.text("name");
        TEST_ASSERT_TRUE(nm.size() <= MC5_NAME_MAX);
        memcpy(o.name, nm.c_str(), nm.size());
        const std::string from = l.text("from");
        r = mc5LinkRxOffer(from.c_str(), o, buf, cap);
    }
    else if (n == "RX_DATA")
    {
        const Bytes d = l.hex("data");
        r = mc5LinkRxData((uint16_t)l.num("xid"), (uint8_t)l.num("index"), d.data(), d.size(), buf, cap);
    }
    else if (n == "PROOF_RX" || n == "KEY_RX")
    {
        const std::string from = l.text("from");
        const Bytes d = l.hex("data");
        r = n == "PROOF_RX" ? mc5LinkProofRx(from.c_str(), d.data(), d.size(), buf, cap)
                            : mc5LinkKeyRx(from.c_str(), d.data(), d.size(), buf, cap);
    }
    else if (n == "ERROR")
    {
        r = mc5LinkError((uint8_t)l.num("op"), (uint16_t)l.num("ref"), (uint8_t)l.num("reason"), buf, cap);
    }
    else
    {
        TEST_FAIL_MESSAGE(("no builder for " + n).c_str());
    }
    l.allUsed();
    return r;
}

const size_t kCanary = 16;

// A frame that parses: header and the given operation body.
Bytes app(uint8_t op, const Bytes &body)
{
    Bytes f;
    f.push_back((uint8_t)(body.size() + 3));
    f.push_back(MC5_LINK_TYPE);
    f.push_back(op);
    f.insert(f.end(), body.begin(), body.end());
    return f;
}
} // namespace

void setUp() { load(); }
void tearDown() {}

void test_vector_counts()
{
    g_kinds[0] = g_kinds[1] = g_kinds[2] = 0;
    for (size_t i = 0; i < g_lines.size(); i++)
        g_kinds[g_lines[i].kind == "in" ? 0 : g_lines[i].kind == "out" ? 1 : 2]++;
    TEST_ASSERT_EQUAL_INT(16, g_kinds[0]);
    TEST_ASSERT_EQUAL_INT(10, g_kinds[1]);
    TEST_ASSERT_EQUAL_INT(23, g_kinds[2]);
    TEST_ASSERT_EQUAL_UINT32(49, g_lines.size());
    // every one of the 20 operations is covered by a vector
    for (size_t o = 0; o < sizeof(kOps) / sizeof(kOps[0]); o++)
    {
        bool seen = false;
        for (size_t i = 0; i < g_lines.size(); i++)
            if (g_lines[i].name == kOps[o].name)
                seen = true;
        TEST_ASSERT_TRUE_MESSAGE(seen, kOps[o].name);
    }
}

void test_in_lines()
{
    int handled = 0;
    for (size_t i = 0; i < g_lines.size(); i++)
        if (g_lines[i].kind == "in")
        {
            checkIn(g_lines[i]);
            handled++;
        }
    TEST_ASSERT_EQUAL_INT(16, handled);
}

void test_out_lines()
{
    int handled = 0;
    for (size_t i = 0; i < g_lines.size(); i++)
    {
        Line &l = g_lines[i];
        if (l.kind != "out")
            continue;
        uint8_t *b = (uint8_t *)malloc(l.frame.size());   // exactly sized: cap = n
        const int r = build(l, b, l.frame.size());
        TEST_ASSERT_EQUAL_INT_MESSAGE((int)l.frame.size(), r, l.name.c_str());
        expectBytes(l.frame, b, l.frame.size(), l.name);
        TEST_ASSERT_EQUAL_UINT8_MESSAGE(l.frame[1], (uint8_t)r, l.name.c_str());   // the length byte
        free(b);
        handled++;
    }
    TEST_ASSERT_EQUAL_INT(10, handled);
}

void test_bad_lines()
{
    int handled = 0;
    for (size_t i = 0; i < g_lines.size(); i++)
    {
        Line &l = g_lines[i];
        if (l.kind != "bad")
            continue;
        uint8_t *b = heapCopy(l.frame.data(), l.frame.size());
        Mc5LinkIn v;
        const int r = mc5LinkParse(b, l.frame.size(), v);
        char msg[160];
        snprintf(msg, sizeof(msg), "bad line %u (%s)", (unsigned)i, l.name.c_str());
        TEST_ASSERT_EQUAL_INT_MESSAGE(l.err, r, msg);
        free(b);
        handled++;
    }
    TEST_ASSERT_EQUAL_INT(23, handled);
}

// Behind out[cap - 1] a canary stays untouched for every cap from 0 to n + 1; cap < n gives MC5_E_LENGTH, cap >= n the frame.
void test_builders_canary_and_caps()
{
    int handled = 0;
    for (size_t i = 0; i < g_lines.size(); i++)
    {
        Line &l = g_lines[i];
        if (l.kind != "out")
            continue;
        const size_t n = l.frame.size();
        for (size_t cap = 0; cap <= n + 1; cap++)
        {
            Bytes buf(cap + kCanary, 0xC7);
            const int r = build(l, buf.data(), cap);
            if (cap < n)
                TEST_ASSERT_EQUAL_INT_MESSAGE(MC5_E_LENGTH, r, l.name.c_str());
            else
                TEST_ASSERT_EQUAL_INT_MESSAGE((int)n, r, l.name.c_str());
            for (size_t k = cap; k < cap + kCanary; k++)
                TEST_ASSERT_EQUAL_UINT8_MESSAGE(0xC7, buf[k], (l.name + " canary").c_str());
        }
        handled++;
    }
    TEST_ASSERT_EQUAL_INT(10, handled);
}

void test_builder_limits()
{
    uint8_t out[400];
    Bytes body(300, 7);
    // PROOF_RX / KEY_RX: 3 + 1 + len(from) + n at most 244
    TEST_ASSERT_EQUAL_INT(244, mc5LinkProofRx("DK5EN-1", body.data(), 244 - 4 - 7, out, sizeof(out)));
    TEST_ASSERT_EQUAL_INT(MC5_E_LENGTH, mc5LinkProofRx("DK5EN-1", body.data(), 244 - 4 - 7 + 1, out, sizeof(out)));
    TEST_ASSERT_EQUAL_INT(MC5_E_LENGTH, mc5LinkKeyRx("DK5EN-1", body.data(), 300, out, sizeof(out)));
    TEST_ASSERT_EQUAL_UINT8(244, out[1]);   // (from the first call; the failing ones wrote nothing)
    // a callsign is copied up to 12 bytes
    const int n = mc5LinkKeyRx("ABCDEFGHIJKLMNOPQRST", body.data(), 1, out, sizeof(out));
    TEST_ASSERT_EQUAL_INT(3 + 1 + 12 + 1, n);
    TEST_ASSERT_EQUAL_UINT8(12, out[3]);
    TEST_ASSERT_EQUAL_MEMORY("ABCDEFGHIJKL", out + 4, 12);
    TEST_ASSERT_EQUAL_INT(3 + 1 + 0 + 1, mc5LinkKeyRx(NULL, body.data(), 1, out, sizeof(out)));
    TEST_ASSERT_EQUAL_INT(MC5_E_RANGE, mc5LinkKeyRx("A", body.data(), 0, out, sizeof(out)));
    // RX_DATA: 1..180 bytes
    TEST_ASSERT_EQUAL_INT(3 + 3 + 180, mc5LinkRxData(1, 0, body.data(), 180, out, sizeof(out)));
    TEST_ASSERT_EQUAL_INT(MC5_E_RANGE, mc5LinkRxData(1, 0, body.data(), 181, out, sizeof(out)));
    TEST_ASSERT_EQUAL_INT(MC5_E_RANGE, mc5LinkRxData(1, 0, body.data(), 0, out, sizeof(out)));
    // a name of 40 bytes, without NUL at the end of the array
    Mc5Offer o;
    memset(&o, 'n', sizeof(o));
    memset(o.digest, 1, 8);
    o.name[MC5_NAME_MAX] = '\0';
    TEST_ASSERT_EQUAL_INT(3 + 2 + 1 + 5 + 1 + 1 + 4 + 1 + 8 + 1 + 40, mc5LinkRxOffer("DK5EN", o, out, sizeof(out)));
    // a NULL callsign in STATE is an empty one
    Mc5LinkState s;
    memset(&s, 0, sizeof(s));
    TEST_ASSERT_EQUAL_INT(29, mc5LinkState(s, out, sizeof(out)));
}

// Every `in` frame cut anywhere: shorter than its own length byte is MC5_E_LENGTH, at the length byte or longer it still parses.
void test_truncation()
{
    int handled = 0;
    for (size_t i = 0; i < g_lines.size(); i++)
    {
        const Line &l = g_lines[i];
        if (l.kind != "in")
            continue;
        const size_t full = l.frame[0];
        TEST_ASSERT_TRUE(full <= l.frame.size());
        for (size_t k = 0; k <= l.frame.size(); k++)
        {
            uint8_t *b = heapCopy(l.frame.data(), k);
            Mc5LinkIn v;
            const int r = mc5LinkParse(b, k, v);
            char msg[100];
            snprintf(msg, sizeof(msg), "%s cut to %u", l.name.c_str(), (unsigned)k);
            if (k < full)
                TEST_ASSERT_EQUAL_INT_MESSAGE(MC5_E_LENGTH, r, msg);
            else
                TEST_ASSERT_EQUAL_INT_MESSAGE(0, r, msg);
            free(b);
        }
        handled++;
    }
    TEST_ASSERT_EQUAL_INT(16, handled);
}

void test_unknown_operation()
{
    const uint8_t ops[] = {0x00, 0x0B, 0x0C, 0x7F, 0x80, 0x81, 0x85, 0x8A, 0x8B, 0xFF};
    for (size_t i = 0; i < sizeof(ops); i++)
    {
        Bytes f = app(ops[i], Bytes());
        Mc5LinkIn v;
        uint8_t *b = heapCopy(f.data(), f.size());
        TEST_ASSERT_EQUAL_INT(MC5_E_TYPE, mc5LinkParse(b, f.size(), v));
        TEST_ASSERT_EQUAL_UINT8(ops[i], v.op);
        TEST_ASSERT_EQUAL_UINT16(0, v.ref);
        free(b);
        Bytes body;
        body.push_back(0x34);
        body.push_back(0x12);
        body.push_back(9);
        f = app(ops[i], body);
        b = heapCopy(f.data(), f.size());
        TEST_ASSERT_EQUAL_INT(MC5_E_TYPE, mc5LinkParse(b, f.size(), v));
        TEST_ASSERT_EQUAL_UINT8(ops[i], v.op);
        TEST_ASSERT_EQUAL_UINT16(0x1234, v.ref);
        free(b);
        body.resize(1);   // a single byte is no reference
        f = app(ops[i], body);
        b = heapCopy(f.data(), f.size());
        TEST_ASSERT_EQUAL_INT(MC5_E_TYPE, mc5LinkParse(b, f.size(), v));
        TEST_ASSERT_EQUAL_UINT16(0, v.ref);
        free(b);
    }
}

void test_edges()
{
    Mc5LinkIn v;
    // bytes behind the length are ignored, bytes left inside it too
    Bytes f;
    Bytes body;
    body.push_back(5);
    body.push_back(0);
    body.push_back(1);
    body.push_back(0xEE);   // left over inside the length
    f = app(MC5_OP_CANCEL, body);
    f.push_back(0x99);   // behind the length
    TEST_ASSERT_EQUAL_INT(0, mc5LinkParse(f.data(), f.size(), v));
    TEST_ASSERT_EQUAL_UINT16(5, v.ref);
    TEST_ASSERT_EQUAL_UINT8(1, v.dir);
    // longest data frames: TX_DATA 180 bytes, PROOF_TX up to the 244 of the frame, 245 refused
    Bytes d(2 + 1 + 180, 3);
    d[0] = 1;
    d[1] = 0;
    d[2] = 0;
    f = app(MC5_OP_TX_DATA, d);
    TEST_ASSERT_EQUAL_INT(0, mc5LinkParse(f.data(), f.size(), v));
    TEST_ASSERT_EQUAL_UINT8(180, v.dataLen);
    f = app(MC5_OP_PROOF_TX, Bytes(244 - 3, 1));
    TEST_ASSERT_EQUAL_INT(0, mc5LinkParse(f.data(), f.size(), v));
    TEST_ASSERT_EQUAL_UINT8(239, v.dataLen);
    f[0] = 245;
    f.push_back(1);
    TEST_ASSERT_EQUAL_INT(MC5_E_LENGTH, mc5LinkParse(f.data(), f.size(), v));
    // a null input and a wrong type byte
    TEST_ASSERT_EQUAL_INT(MC5_E_LENGTH, mc5LinkParse(NULL, 0, v));
    const uint8_t t[] = {3, 0x4C, 1};
    TEST_ASSERT_EQUAL_INT(MC5_E_TYPE, mc5LinkParse(t, 3, v));
    // transfer number 0 is refused, reference 0 of PROOF_TX / KEY_TX / SEND_TEXT is fine
    for (uint8_t op = MC5_OP_TX_DATA; op <= MC5_OP_RX_DONE; op++)
    {
        const uint8_t z[] = {6, 0x4D, op, 0, 0, 0};
        TEST_ASSERT_EQUAL_INT(MC5_E_RANGE, mc5LinkParse(z, 6, v));
    }
    const uint8_t pz[] = {6, 0x4D, MC5_OP_PROOF_TX, 0, 0, 9};
    TEST_ASSERT_EQUAL_INT(0, mc5LinkParse(pz, 6, v));
    TEST_ASSERT_EQUAL_UINT16(0, v.ref);
    // SEND_TEXT: a destination of 15 bytes is fine, 16 is not; an empty text with more = 0 is fine
    Bytes st;
    st.push_back(1);
    st.push_back(0);
    st.push_back(0);
    st.push_back(15);
    st.insert(st.end(), 15, 'a');
    st.push_back(0);
    f = app(MC5_OP_SEND_TEXT, st);
    TEST_ASSERT_EQUAL_INT(0, mc5LinkParse(f.data(), f.size(), v));
    TEST_ASSERT_EQUAL_UINT8(15, v.dest.len);
    TEST_ASSERT_EQUAL_UINT8(0, v.dataLen);
    st[3] = 16;
    st.insert(st.begin() + 4, 'a');
    f = app(MC5_OP_SEND_TEXT, st);
    TEST_ASSERT_EQUAL_INT(MC5_E_RANGE, mc5LinkParse(f.data(), f.size(), v));
}

void test_random_inputs()
{
    // seeds: the vector frames, mutated; plus raw noise and well-formed headers with random bodies
    std::vector<Bytes> seeds;
    for (size_t i = 0; i < g_lines.size(); i++)
        if (g_lines[i].kind != "out")
            seeds.push_back(g_lines[i].frame);
    const uint8_t okOps[] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 0x0B, 0x81, 0};
    int accepted = 0, unknown = 0;
    for (int it = 0; it < 200000; it++)
    {
        Bytes f;
        const uint32_t mode = rnd() % 3;
        if (mode == 0)
        {
            f.resize(rnd() % 40);
            for (size_t i = 0; i < f.size(); i++)
                f[i] = (uint8_t)rnd();
        }
        else if (mode == 1)
        {
            f = seeds[rnd() % seeds.size()];
            const uint32_t m = 1 + rnd() % 3;
            for (uint32_t k = 0; k < m && !f.empty(); k++)
                f[rnd() % f.size()] = (uint8_t)rnd();
            if (rnd() % 4 == 0)
                f.resize(rnd() % (f.size() + 1));
        }
        else
        {
            Bytes body(rnd() % 50);
            for (size_t i = 0; i < body.size(); i++)
                body[i] = (rnd() % 3 == 0) ? (uint8_t)(rnd() % 4) : (uint8_t)rnd();
            f = app(okOps[rnd() % sizeof(okOps)], body);
            if (rnd() % 8 == 0)
                f[0] = (uint8_t)rnd();
        }
        uint8_t *b = heapCopy(f.data(), f.size());
        Mc5LinkIn v;
        const int r = mc5LinkParse(b, f.size(), v);
        TEST_ASSERT_TRUE(r == 0 || r == MC5_E_TYPE || r == MC5_E_RANGE || r == MC5_E_LENGTH);
        if (r == 0)
        {
            accepted++;
            TEST_ASSERT_TRUE(v.dest.len <= 15 && v.name.len <= MC5_NAME_MAX && v.dataLen <= MC5_LINK_MAX);
            const uint8_t *ptrs[3] = {(const uint8_t *)v.dest.s, v.data, (const uint8_t *)v.name.s};
            const size_t lens[3] = {v.dest.len, v.dataLen, v.name.len};
            const size_t used = f[0];
            for (int i = 0; i < 3; i++)
                if (lens[i] > 0)
                    TEST_ASSERT_TRUE(ptrs[i] >= b + 3 && ptrs[i] + lens[i] <= b + used);
            TEST_ASSERT_TRUE(v.op >= 1 && v.op <= 10);
            TEST_ASSERT_TRUE(v.prio <= 2 && v.kind <= 3 && v.index <= 254 && v.dir <= 1 && v.result <= 1);
        }
        else if (r == MC5_E_TYPE && f.size() >= 3 && f[1] == MC5_LINK_TYPE && f[0] >= 3 && f[0] <= f.size())
        {
            unknown++;
            TEST_ASSERT_EQUAL_UINT8(f[2], v.op);
        }
        free(b);
    }
    TEST_ASSERT_TRUE(accepted > 1000);
    TEST_ASSERT_TRUE(unknown > 100);
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_vector_counts);
    RUN_TEST(test_in_lines);
    RUN_TEST(test_out_lines);
    RUN_TEST(test_bad_lines);
    RUN_TEST(test_builders_canary_and_caps);
    RUN_TEST(test_builder_limits);
    RUN_TEST(test_truncation);
    RUN_TEST(test_unknown_operation);
    RUN_TEST(test_edges);
    RUN_TEST(test_random_inputs);
    return UNITY_END();
}
