// Host test for src/mc5_from_mc4.cpp (MC5-PIGGY-01): MeshCom 4 frame bytes -> MeshCom 5 frame.
// Golden pairs: test/golden/mc5/from_mc4.txt (tools/lora_corpus/mc5_pairs.py golden). Parses radio data: ASan/UBSan.
//
// Frames of the real encoder: real_encoder.cpp, vectors of test/test_aprs_reencode, six frame types of test_wire_golden.
//
//   pio test -e native_mc5_from_mc4

#include <unity.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <string>
#include <vector>

#include "../support/repo_file.h"
#include "real_encoder.h"
#include <mc5_codec.h>
#include <mc5_from_mc4.h>
#include <mc5_rm.h>
#include <mc5_text.h>

void setUp(void) {}
void tearDown(void) {}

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

typedef std::vector<uint8_t> Bytes;

static Bytes unhex(const std::string &s)
{
    Bytes b;
    for (size_t i = 0; i + 1 < s.size(); i += 2)
        b.push_back((uint8_t)strtoul(s.substr(i, 2).c_str(), NULL, 16));
    return b;
}

struct Pair
{
    int line;
    Bytes mc4;
    Bytes mc5;       // expected frame
    std::string why; // expected refusal word, empty when mc5 is expected
};

static std::vector<Pair> g_pairs;
static void load()
{
    if (!g_pairs.empty())
        return;
    const std::string text = repo_slurp("test/golden/mc5/from_mc4.txt");
    size_t pos = 0;
    int line = 0;
    while (pos < text.size())
    {
        size_t nl = text.find('\n', pos);
        if (nl == std::string::npos)
            nl = text.size();
        std::string l = text.substr(pos, nl - pos);
        pos = nl + 1;
        line++;
        if (l.empty() || l[0] == '#')
            continue;
        size_t bar = l.find('|');
        TEST_ASSERT_TRUE_MESSAGE(bar != std::string::npos, "golden line without '|'");
        Pair p;
        p.line = line;
        p.mc4 = unhex(l.substr(0, bar));
        std::string r = l.substr(bar + 1);
        if (r[0] == '!')
            p.why = r.substr(1);
        else
            p.mc5 = unhex(r);
        g_pairs.push_back(p);
    }
    TEST_ASSERT_TRUE_MESSAGE(g_pairs.size() >= 60, "fewer than 60 golden pairs");
}

static int run(const Bytes &in, bool compress, uint8_t *out, size_t cap)
{
    Exact x(in.data(), in.size());
    return mc5FromMc4(x.p, x.n, compress, out, cap);
}

static void fail(const Pair &p, const char *what)
{
    char m[200];
    snprintf(m, sizeof m, "from_mc4.txt:%d %s", p.line, what);
    TEST_FAIL_MESSAGE(m);
}

// ---- tests ------------------------------------------------------------------

static void test_golden_pairs(void)
{
    load();
    for (size_t i = 0; i < g_pairs.size(); i++)
    {
        const Pair &p = g_pairs[i];
        uint8_t out[255];
        int r = run(p.mc4, false, out, sizeof out);
        if (p.why.empty())
        {
            if (r != (int)p.mc5.size())
                fail(p, "length differs or refused");
            if (memcmp(out, p.mc5.data(), p.mc5.size()))
                fail(p, "bytes differ");
            // exactly sized output buffer works, one byte less is a refusal
            Exact o(p.mc5.data(), p.mc5.size());
            if (run(p.mc4, false, o.p, o.n) != r)
                fail(p, "exact cap");
            if (run(p.mc4, false, o.p, o.n - 1) != -MC5_SKIP_ENCODE)
                fail(p, "cap - 1");
        }
        else
        {
            if (r >= 0)
                fail(p, "converted, a refusal is expected");
            if (p.why != mc5SkipName(r))
                fail(p, "other reason");
        }
    }
}

// MC5-ROUTE-02: what mc5_route.cpp storeDelivery() looks at in the copy of a store node delivery (glueDeliver(): max_hop 0, path
// "sender,store node", the counter of the sender in the id and as "{NNN").
static void test_store_node_delivery_keeps_hop_0_and_one_relay(void)
{
    const uint32_t id = (5000000u << 10) | 303;
    const char *body = "DK5EN-92,DK5EN-1>DK5EN-14:hello{303";
    Bytes m = {':', (uint8_t)id, (uint8_t)(id >> 8), (uint8_t)(id >> 16), (uint8_t)(id >> 24), 0};
    m.insert(m.end(), body, body + strlen(body) + 1);
    m.push_back(43), m.push_back(0x88);
    unsigned fcs = 0;
    for (uint8_t b : m)
        fcs += b;
    for (uint8_t b : {(uint8_t)(fcs >> 8), (uint8_t)fcs, (uint8_t)41, (uint8_t)43, (uint8_t)'a', (uint8_t)0x7E})
        m.push_back(b);
    uint8_t out[256];
    const int n = mc5FromMc4(m.data(), m.size(), true, out, sizeof out);
    TEST_ASSERT_TRUE_MESSAGE(n > 0, mc5SkipName(n));
    Mc5Frame f;
    TEST_ASSERT_EQUAL_INT(0, mc5Decode(out, (size_t)n, f));
    TEST_ASSERT_EQUAL_UINT8(MC5_TEXT, f.type);
    TEST_ASSERT_EQUAL_STRING("DK5EN", f.call);
    TEST_ASSERT_EQUAL_UINT8(92, f.ssid);
    TEST_ASSERT_EQUAL_UINT8(0, f.hop);
    TEST_ASSERT_EQUAL_UINT8(1, f.relayCount);
    TEST_ASSERT_FALSE(f.targeted);
    TEST_ASSERT_TRUE(f.ackRequest);
}

static void test_names_and_codes(void)
{
    TEST_ASSERT_EQUAL_STRING("?", mc5SkipName(0));
    TEST_ASSERT_EQUAL_STRING("?", mc5SkipName(MC5_SKIP_COUNT));
    TEST_ASSERT_EQUAL_STRING("?", mc5SkipName(-MC5_SKIP_COUNT));
    for (int i = 1; i < MC5_SKIP_COUNT; i++)
    {
        TEST_ASSERT_TRUE(strcmp(mc5SkipName(i), "?") != 0);
        TEST_ASSERT_EQUAL_STRING(mc5SkipName(i), mc5SkipName(-i));
        for (int j = i + 1; j < MC5_SKIP_COUNT; j++)
            TEST_ASSERT_TRUE(strcmp(mc5SkipName(i), mc5SkipName(j)) != 0);
    }
    uint8_t out[255];
    TEST_ASSERT_EQUAL_INT(-MC5_SKIP_FRAME, mc5FromMc4(NULL, 0, false, out, sizeof out));
    TEST_ASSERT_EQUAL_INT(-MC5_SKIP_FRAME, mc5FromMc4(out, 0, false, out + 1, 10));
    load();
    for (size_t i = 0; i < g_pairs.size() && g_pairs[i].why.empty(); i++)
    {
        TEST_ASSERT_EQUAL_INT(-MC5_SKIP_ENCODE, run(g_pairs[i].mc4, false, NULL, 0));
        TEST_ASSERT_EQUAL_INT(-MC5_SKIP_ENCODE, run(g_pairs[i].mc4, false, out, 0));
        break;
    }
}

// any outcome must be a known reason or a frame the decoder accepts
static void check_result(const Bytes &in, bool compress, const char *what)
{
    uint8_t out[255];
    int r = run(in, compress, out, sizeof out);
    if (r < 0)
    {
        if (r <= -MC5_SKIP_COUNT)
            TEST_FAIL_MESSAGE(what);
        return;
    }
    Mc5Frame f;
    if (r == 0 || r > MC5_FRAME_MAX || mc5Decode(out, (size_t)r, f) != 0)
        TEST_FAIL_MESSAGE(what);
}

static void test_truncation_every_length(void)
{
    load();
    for (size_t i = 0; i < g_pairs.size(); i++)
        for (size_t n = 0; n <= g_pairs[i].mc4.size(); n++)
        {
            Bytes cut(g_pairs[i].mc4.begin(), g_pairs[i].mc4.begin() + n);
            check_result(cut, false, "truncated frame");
            check_result(cut, true, "truncated frame, compress");
        }
}

static void test_mutated_frames(void)
{
    load();
    Rng rng = {0x4D43355F46524D34ULL};
    for (int it = 0; it < 6000; it++)
    {
        Bytes b = g_pairs[rng.below((uint32_t)g_pairs.size())].mc4;
        uint32_t k = 1 + rng.below(3);
        for (uint32_t j = 0; j < k; j++)
        {
            size_t at = rng.below((uint32_t)b.size());
            switch (rng.below(4))
            {
            case 0: b[at] = (uint8_t)rng.next(); break;
            case 1: b[at] ^= (uint8_t)(1u << rng.below(8)); break;
            case 2: b[at] = ">:!@,;{-#/=0"[rng.below(12)]; break;
            default: b.insert(b.begin() + at, (uint8_t)rng.next()); break;
            }
        }
        if (rng.below(8) == 0)
            b.resize(rng.below((uint32_t)b.size() + 1));
        if (b.size() > 255)
            b.resize(255);
        check_result(b, (it & 1) != 0, "mutated frame");
    }
    // random bytes of every length 0..255, behind a valid type byte
    static const uint8_t types[] = {':', '!', '@', 0x41, '<'};
    for (size_t n = 0; n <= 255; n++)
        for (int rep = 0; rep < 8; rep++)
        {
            Bytes b(n);
            for (size_t i = 0; i < n; i++)
                b[i] = (uint8_t)rng.next();
            if (n)
                b[0] = types[rng.below(5)];
            check_result(b, rep & 1, "random frame");
        }
}

static int text_of(const Mc5Frame &f, uint8_t *t)
{
    if (f.textKind == MC5_TXT_PLAIN)
    {
        memcpy(t, f.text, f.textLen);
        return f.textLen;
    }
    return mc5TextUnpack(f.text, f.textLen, t, MC5_TEXT_MAX);
}

static void test_compress_decodes_to_the_same_text(void)
{
    load();
    int packed = 0, texts = 0;
    for (size_t i = 0; i < g_pairs.size(); i++)
    {
        const Pair &p = g_pairs[i];
        uint8_t plain[255], zip[255];
        int a = run(p.mc4, false, plain, sizeof plain);
        int b = run(p.mc4, true, zip, sizeof zip);
        if (a < 0)
        {
            if (a != b)
                fail(p, "refusal changes with compress");
            continue;
        }
        Mc5Frame fa, fb;
        if (mc5Decode(plain, (size_t)a, fa) || b < 0 || mc5Decode(zip, (size_t)b, fb))
            fail(p, "decode");
        if (fa.type != MC5_TEXT && fa.type != MC5_TEXT_PART && fa.type != MC5_RM)
        {
            if (a != b || memcmp(plain, zip, (size_t)a))
                fail(p, "compress changes a frame that is no text");
            continue;
        }
        texts++;
        uint8_t ta[MC5_TEXT_MAX], tb[MC5_TEXT_MAX];
        int na = text_of(fa, ta), nb = text_of(fb, tb);
        if (na < 0 || na != nb || memcmp(ta, tb, (size_t)na))
            fail(p, "compressed text decodes differently");
        if (fb.ackRequest != fa.ackRequest || fb.destKind != fa.destKind || fb.id != fa.id || fb.type != fa.type || fb.prio != fa.prio ||
            fb.part != fa.part || fb.total != fa.total || fb.rmReply != fa.rmReply || fb.rmCmd != fa.rmCmd || fb.rmResult != fa.rmResult ||
            fb.rmCtr != fa.rmCtr || memcmp(fb.rmTag, fa.rmTag, sizeof fa.rmTag))
            fail(p, "compress changes the header");
        if (fb.textKind == MC5_TXT_TABLE1)
        {
            packed++;
            if (b >= a)
                fail(p, "compressed frame is not shorter");
        }
    }
    TEST_ASSERT_TRUE_MESSAGE(texts >= 10, "too few text pairs");
    TEST_ASSERT_TRUE_MESSAGE(packed >= 1, "no pair got compressed");
}

// ---- frames made by the firmware's own encoder -------------------------------

static std::vector<std::string> splitComma(const std::string &s)
{
    std::vector<std::string> v;
    size_t at = 0;
    for (;;)
    {
        size_t c = s.find(',', at);
        v.push_back(s.substr(at, c == std::string::npos ? std::string::npos : c - at));
        if (c == std::string::npos)
            return v;
        at = c + 1;
    }
}

static bool allDigits(const std::string &s)
{
    return !s.empty() && s.find_first_not_of("0123456789") == std::string::npos;
}

// What the decoded MeshCom 5 frame must say, taken from the fields the vector names, not from the MeshCom 4 bytes.
static void expectMc5(const RealMsg &m, const Mc5Frame &f, const char *what)
{
    char msg[160];
    #define CHECK(c, why) do { if (!(c)) { snprintf(msg, sizeof msg, "%s: %s", what, why); TEST_FAIL_MESSAGE(msg); } } while (0)
    const std::vector<std::string> path = splitComma(m.src);
    const std::string dest = splitComma(m.dst).back(); // "VIA,DEST": the part after the last comma
    char base[10];
    uint8_t ssid;
    CHECK(mc5CallParse(path[0].c_str(), base, ssid), "origin has no MeshCom 5 form");
    CHECK(!strcmp(f.call, base) && f.ssid == ssid, "origin");
    CHECK(f.id == m.id, "id");
    CHECK(f.server == m.srv && f.track == m.trk && f.mesh == m.mesh && !f.offline && !f.targeted, "flags");
    CHECK(f.hop == ((m.maxHop & 15) > 7 ? 7 : (m.maxHop & 15)), "hop");
    CHECK(f.relayCount == path.size() - 1, "relay count");
    for (size_t i = 1; i < path.size(); i++)
    {
        char rb[10];
        uint8_t rs;
        CHECK(mc5CallParse(path[i].c_str(), rb, rs) && f.relay[i - 1] == mc5CallHash(rb, rs, 0), "relay hash");
    }
    if (m.type == ':')
    {
        CHECK(f.type == MC5_TEXT || f.type == MC5_TEXT_ACK, "type of a text");
        if (dest == "*")
            CHECK(f.destKind == MC5_TO_ALL, "broadcast");
        else if (allDigits(dest))
            CHECK(f.destKind == MC5_TO_GROUP && f.destGroup == (uint32_t)atol(dest.c_str()), "group");
        else if (f.destKind == MC5_TO_CALL)
        {
            char db[10];
            uint8_t ds;
            CHECK(mc5CallParse(dest.c_str(), db, ds) && !strcmp(f.destName, db) && f.destSsid == ds, "personal destination");
        }
        else
            CHECK(f.destKind == MC5_TO_SERVICE && dest == f.destName, "service destination");
    }
    else if (m.type == '!')
        CHECK(f.type == MC5_POS && dest == "*", "position");
    else if (dest == "HN")
        CHECK(f.type == MC5_HN, "neighbour report");
    else
    {
        CHECK(f.type == MC5_HEY && f.gateway == (dest == "HG"), "HEY kind");
        CHECK(f.hw == m.hw && f.fw == m.fw, "HEY hardware and firmware");
        CHECK(f.fwSub == ((m.fwSub == 0 || m.fwSub == 0x7E) ? '#' : m.fwSub), "HEY firmware letter");
    }
    #undef CHECK
}

static std::string unhexStr(const char *hex)
{
    std::string s;
    if (hex[0] == '-' && !hex[1])
        return s;
    for (size_t i = 0; hex[i] && hex[i + 1]; i += 2)
        s += (char)strtoul(std::string(hex + i, 2).c_str(), NULL, 16);
    return s;
}

// TODO(shared-module): the same line parser is parseLine() in test/test_aprs_reencode/test_aprs_reencode.cpp.
static void test_real_encoder_vectors(void)
{
    const std::string text = repo_slurp("test/test_aprs_reencode/reencode_vectors.txt");
    unsigned n = 0, ok = 0, refused[MC5_SKIP_COUNT] = {0};
    size_t pos = 0;
    while (pos < text.size())
    {
        size_t nl = text.find('\n', pos);
        std::string l = text.substr(pos, nl == std::string::npos ? std::string::npos : nl - pos);
        pos = nl == std::string::npos ? text.size() : nl + 1;
        if (l.empty() || l[0] == '#')
            continue;
        char name[16], tag[4], srch[1024], dsth[1024], plh[1024];
        unsigned type, id, hop, srv, trk, mesh, hw, mod, fcs, fw, lasthw, fwsub, explen;
        TEST_ASSERT_EQUAL_INT_MESSAGE(18, sscanf(l.c_str(), "%15s %3s %x %x %x %u %u %x %x %x %x %x %x %x %u %1023s %1023s %1023s", name, tag, &type, &id, &hop, &srv, &trk, &mesh, &hw, &mod, &fcs, &fw, &lasthw, &fwsub, &explen, srch, dsth, plh), name);
        const std::string src = unhexStr(srch), dst = unhexStr(dsth), pay = unhexStr(plh);
        const RealMsg m = {(char)type, id, (uint8_t)hop, srv != 0, trk != 0, mesh != 0, (uint8_t)hw, (uint8_t)mod, (uint8_t)fw, (uint8_t)lasthw, (char)fwsub, src.c_str(), dst.c_str(), pay.c_str()};
        uint8_t frame[REAL_FRAME_MAX];
        const size_t len = realEncode(m, frame, sizeof frame);
        TEST_ASSERT_TRUE_MESSAGE(len > 0, name);
        uint8_t out[255];
        Exact x(frame, len);
        const int r = mc5FromMc4(x.p, x.n, false, out, sizeof out);
        n++;
        if (r < 0)
        {
            refused[-r]++;
            continue;
        }
        Mc5Frame f;
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, mc5Decode(out, (size_t)r, f), name);
        expectMc5(m, f, name);
        ok++;
    }
    TEST_ASSERT_EQUAL_UINT(3000, n);
    for (int i = 1; i < MC5_SKIP_COUNT; i++) printf("TMP %s %u\n", mc5SkipName(i), refused[i]);
    printf("TMP ok %u\n", ok);
    // exact counts for the checked-in corpus: one position tail the strict reader refuses, nothing else; a change here
    // is a change of what the converter accepts
    for (int i = 1; i < MC5_SKIP_COUNT; i++)
    {
        char msg[80];
        snprintf(msg, sizeof msg, "refusals '%s'", mc5SkipName(i));
        TEST_ASSERT_EQUAL_UINT_MESSAGE(i == MC5_SKIP_POS_FORM ? 1u : 0u, refused[i], msg);
    }
    TEST_ASSERT_EQUAL_UINT(2999, ok);
}

static void test_real_encoder_wire_golden_frames(void)
{
    // The six frame types of test_wire_golden, at the origin, after 1 and after 4 relays.
    static const struct { char type; uint32_t id; const char *src, *dst, *pay; } spec[] = {
        {':', 0x1A2B3C01, "DK5EN-1", "9999", "Hallo Gruppe, Test eins zwei drei"},
        {':', 0x1A2B3C02, "DK5EN-1", "DK5EN-14", "Kurze Testnachricht{123"},
        {'!', 0x1A2B3C03, "DK5EN-1", "*", "5025.12N/01107.34E&/A=00512/B=087"},
        {'@', 0x1A2B3C04, "DK5EN-1", "H", "R2;"},
        {'@', 0x1A2B3C05, "DK5EN-1", "HG", "R2;"},
        {':', 0x1A2B3C06, "DK5EN-14", "DK5EN-1", "DK5EN-1  :ack123"},
    };
    static const char *const relays[4] = {"DL0AAA-1", "DL0BBB-12", "DL0CCC-3", "DL0DDD-7"};
    for (size_t i = 0; i < sizeof spec / sizeof spec[0]; i++)
    {
        RealMsg m = {spec[i].type, spec[i].id, 4, false, false, true, 9, 3, 40, 0x89, 'a', spec[i].src, spec[i].dst, spec[i].pay};
        uint8_t frame[REAL_FRAME_MAX];
        size_t len = realEncode(m, frame, sizeof frame);
        std::string path = spec[i].src;
        for (int step = 0; step <= 4; step++)
        {
            if (step)
            {
                len = realRelay(frame, len, relays[step - 1]);
                path += std::string(",") + relays[step - 1];
            }
            TEST_ASSERT_TRUE(len > 0);
            uint8_t out[255];
            Exact x(frame, len);
            const int r = mc5FromMc4(x.p, x.n, false, out, sizeof out);
            TEST_ASSERT_TRUE_MESSAGE(r > 0, spec[i].pay);
            Mc5Frame f;
            TEST_ASSERT_EQUAL_INT(0, mc5Decode(out, (size_t)r, f));
            RealMsg now = m;
            now.src = path.c_str();
            now.maxHop = (uint8_t)(4 - step);
            expectMc5(now, f, spec[i].pay);
            if (f.type == MC5_HEY)
            {
                TEST_ASSERT_EQUAL_UINT8(2, f.ncnt);
                TEST_ASSERT_EQUAL_UINT8(step, f.reportCount); // one "3,95,7;" per relay
                for (int k = 0; k < step; k++)
                    TEST_ASSERT_TRUE(f.report[k].cntKnown && f.report[k].cnt == 3 && f.report[k].rssi == 95 && f.report[k].snr == 7);
            }
        }
    }
}


// ---- priority marker and text part prefix ------------------------------------

// One text frame made by the firmware's encoder, converted and decoded. Returns the conversion result.
static int convText(const char *dst, const char *payload, uint32_t id, bool compress, Mc5Frame &f, uint8_t *out, size_t cap)
{
    const RealMsg m = {':', id, 4, false, false, true, 43, 8, 40, 0xAB, 'a', "DK5EN-1", dst, payload};
    uint8_t frame[REAL_FRAME_MAX];
    const size_t len = realEncode(m, frame, sizeof frame);
    TEST_ASSERT_TRUE(len > 0);
    Exact x(frame, len);
    const int r = mc5FromMc4(x.p, x.n, compress, out, cap);
    memset(&f, 0, sizeof f);
    if (r > 0)
        TEST_ASSERT_EQUAL_INT(0, mc5Decode(out, (size_t)r, f));
    return r;
}

// expected: type, prio, part, total, text left after the strip
static void expectText(const char *dst, const char *payload, uint32_t id, uint8_t type, uint8_t prio, uint8_t part, uint8_t total, const char *rest, bool ack = false)
{
    for (int z = 0; z < 2; z++)
    {
        Mc5Frame f;
        uint8_t out[255], t[MC5_TEXT_MAX];
        TEST_ASSERT_TRUE_MESSAGE(convText(dst, payload, id, z != 0, f, out, sizeof out) > 0, payload);
        TEST_ASSERT_EQUAL_UINT8_MESSAGE(type, f.type, payload);
        TEST_ASSERT_EQUAL_UINT8_MESSAGE(prio, f.prio, payload);
        TEST_ASSERT_EQUAL_UINT8_MESSAGE(part, f.part, payload);
        TEST_ASSERT_EQUAL_UINT8_MESSAGE(total, f.total, payload);
        TEST_ASSERT_EQUAL_UINT32(id, f.id);
        TEST_ASSERT_EQUAL_INT(ack, f.ackRequest);
        const int n = text_of(f, t);
        TEST_ASSERT_EQUAL_INT_MESSAGE((int)strlen(rest), n, payload);
        TEST_ASSERT_EQUAL_MEMORY_MESSAGE(rest, t, (size_t)n, payload);
    }
}

static void test_priority_and_part_markers(void)
{
    // both markers alone and together; group, DM with an ACK request (counter 69), service, broadcast (a hashtag has no MeshCom 4 frame: mc5FromMc4 skips it)
    expectText("9999", "[EMCOM] help", 0x2A3B0045, MC5_TEXT, 1, 0, 0, "help");
    expectText("9999", "[EMCOM!] help", 0x2A3B0045, MC5_TEXT, 2, 0, 0, "help");
    expectText("9999", "(2/3) mid", 0x2A3B0045, MC5_TEXT_PART, 0, 2, 3, "mid");
    expectText("9999", "[EMCOM] (1/2) a", 0x2A3B0045, MC5_TEXT_PART, 1, 1, 2, "a");
    expectText("9999", "[EMCOM!] (16/16) z", 0x2A3B0045, MC5_TEXT_PART, 2, 16, 16, "z");
    expectText("*", "[EMCOM] cq", 0x2A3B0045, MC5_TEXT, 1, 0, 0, "cq");
    expectText("DK5EN-14", "[EMCOM!] (2/3) dm{069", 0x2A3B0045, MC5_TEXT_PART, 2, 2, 3, "dm", true);
    expectText("DK5EN-14", "(2/3) dm{069", 0x2A3B0045, MC5_TEXT_PART, 0, 2, 3, "dm", true);
    expectText("QB2XYZ", "[EMCOM] svc{069", 0x2A3B0045, MC5_TEXT, 1, 0, 0, "svc", true);
    expectText("DK5EN-14", "(2/3) dm{070", 0x2A3B0045, MC5_TEXT_PART, 0, 2, 3, "dm{070"); // not the counter: part of the text
    // only the first marker and the first prefix are taken
    expectText("9999", "[EMCOM] [EMCOM] x", 0x2A3B0045, MC5_TEXT, 1, 0, 0, "[EMCOM] x");
    expectText("9999", "(1/3) (1/3) x", 0x2A3B0045, MC5_TEXT_PART, 0, 1, 3, "(1/3) x");
    expectText("9999", "(1/3) [EMCOM] x", 0x2A3B0045, MC5_TEXT_PART, 0, 1, 3, "[EMCOM] x");
    expectText("9999", "[EMCOM]  x", 0x2A3B0045, MC5_TEXT, 1, 0, 0, " x");
    // counter above 999: no type 6 (the marker stays text), the priority still goes
    expectText("9999", "(2/3) x", 0x2A3B03E8, MC5_TEXT, 0, 0, 0, "(2/3) x");
    expectText("9999", "[EMCOM] (2/3) x", 0x2A3B03E8, MC5_TEXT, 1, 0, 0, "(2/3) x");
    expectText("9999", "(2/3) x", 0x2A3B03E7, MC5_TEXT_PART, 0, 2, 3, "x");
}

static void test_near_misses_stay_plain_text(void)
{
    static const char *const plain[] = {
        "(0/3) x", "(4/3) x", "(1/1) x", "(1/17) x", "(01/3) x", "(1/03) x", "(1/3)x", "(1/3) ", "(1/3)", "(1/",
        "(100/3) x", "(a/3) x", "( 1/3) x", "(1/3 ) x", "(1 /3) x", "[emcom] x", "[EMCOM]x", "[EMCOM!]x", "[EMCOM!!] x", "[EMCOM ] x", "[EMCOM]",
        "[EMCOM] ", "[EMCOM!] ", "x [EMCOM] x", " [EMCOM] x", "x (1/3) x", "{ping}", "{CET}", "RM1 x",
    };
    for (size_t i = 0; i < sizeof plain / sizeof *plain; i++)
        if (plain[i][0])
            expectText("9999", plain[i], 0x2A3B0045, MC5_TEXT, 0, 0, 0, plain[i]);
    // a DM with nothing but the prefix before the ACK request: no text behind it, no strip
    expectText("DK5EN-14", "(2/3) {069", 0x2A3B0045, MC5_TEXT, 0, 0, 0, "(2/3) ", true);
    expectText("DK5EN-14", "[EMCOM!] {069", 0x2A3B0045, MC5_TEXT, 0, 0, 0, "[EMCOM!] ", true);
    expectText("DK5EN-14", "[EMCOM] (1/2) {069", 0x2A3B0045, MC5_TEXT, 1, 0, 0, "(1/2) ", true);
}

static void test_prefix_text_limits(void)
{
    // the limit of 195 applies to the text behind the prefix; 195 bytes of text and a full prefix convert
    std::string a(195, 'x');
    expectText("9999", ("[EMCOM!] (16/16) " + a).c_str(), 0x2A3B0045, MC5_TEXT_PART, 2, 16, 16, a.c_str());
    expectText("9999", ("[EMCOM!] " + a).c_str(), 0x2A3B0045, MC5_TEXT, 2, 0, 0, a.c_str());
    Mc5Frame f;
    uint8_t out[255];
    TEST_ASSERT_EQUAL_INT(-MC5_SKIP_TEXT_LEN, convText("9999", ("[EMCOM!] (16/16) " + a + "x").c_str(), 0x2A3B0045, false, f, out, sizeof out));
}

// ---- remote management (type 24): exactly the grammar of docs/rm1-hmac.md, everything else stays text ----------------

static const char *const TAG = "0123456789abcdef";

static std::string renderRm(const Mc5Rm &r)
{
    char h[17];
    for (int i = 0; i < 8; i++)
        snprintf(h + 2 * i, 3, "%02x", r.tag[i]);
    std::string s = "RM1 " + std::to_string(r.ctr) + " " + (r.reply ? (r.result ? "err" : "ok") : mc5RmName(r.cmd));
    if (r.textLen)
        s += " " + std::string((const char *)r.text, r.textLen);
    return s + " " + h;
}

// the DM to DK5EN-90 as a type 24 frame; false when it stays something else
static bool asRm(const std::string &text, Mc5Frame &f, uint8_t *out, bool compress = false)
{
    TEST_ASSERT_TRUE_MESSAGE(convText("DK5EN-90", text.c_str(), 0x2A3B0045, compress, f, out, 255) > 0, text.c_str());
    return f.type == MC5_RM;
}

static void expectRm(const std::string &text, bool reply, uint8_t cmd, uint8_t res, uint32_t ctr, const std::string &rest)
{
    for (int z = 0; z < 2; z++)
    {
        Mc5Frame f;
        uint8_t wire[255];
        TEST_ASSERT_TRUE_MESSAGE(asRm(text, f, wire, z != 0), text.c_str());
        TEST_ASSERT_EQUAL_INT_MESSAGE(reply, f.rmReply, text.c_str());
        TEST_ASSERT_EQUAL_UINT8_MESSAGE(cmd, f.rmCmd, text.c_str());
        TEST_ASSERT_EQUAL_UINT8_MESSAGE(res, f.rmResult, text.c_str());
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(ctr, f.rmCtr, text.c_str());
        TEST_ASSERT_EQUAL_UINT8(0, f.prio);
        TEST_ASSERT_FALSE(f.ackRequest);
        TEST_ASSERT_EQUAL_UINT32(0x2A3B0045, f.id);
        TEST_ASSERT_EQUAL_UINT8(MC5_TO_CALL, f.destKind);
        TEST_ASSERT_EQUAL_STRING("DK5EN", f.destName);
        TEST_ASSERT_EQUAL_UINT8(90, f.destSsid);
        uint8_t t[MC5_TEXT_MAX];
        const int n = text_of(f, t);
        TEST_ASSERT_EQUAL_INT_MESSAGE((int)rest.size(), n, text.c_str());
        if (n)
            TEST_ASSERT_EQUAL_MEMORY_MESSAGE(rest.data(), t, (size_t)n, text.c_str());
        for (int i = 0; i < 8; i++)
            TEST_ASSERT_EQUAL_UINT8((uint8_t)(strtoul(std::string(TAG).substr(2 * i, 2).c_str(), NULL, 16)), f.rmTag[i]);
    }
}

static void test_remote_commands_and_replies_become_type_24(void)
{
    // every command of RM_COMMAND_LIST, without and with arguments, counter 0 only for sync
    for (unsigned no = 1; no <= RM_COMMAND_COUNT; no++)
    {
        const std::string name = mc5RmName((uint8_t)no);
        const uint32_t ctr = name == "sync" ? 0 : 41 + no;
        expectRm("RM1 " + std::to_string(ctr) + " " + name + " " + TAG, false, (uint8_t)no, 0, ctr, "");
        expectRm("RM1 " + std::to_string(ctr) + " " + name + " a2 on " + TAG, false, (uint8_t)no, 0, ctr, "a2 on");
        expectRm("RM1 " + std::to_string(ctr) + " " + name + " " + std::string(39, 'n') + " " + TAG, false, (uint8_t)no, 0, ctr, std::string(39, 'n'));
    }
    expectRm(std::string("RM1 4294967295 status ") + TAG, false, 2, 0, 4294967295u, "");
    expectRm(std::string("RM1 1 name Martin ") + TAG, false, 20, 0, 1, "Martin");
    expectRm(std::string("RM1 43 setout a2 on ") + TAG, false, 13, 0, 43, "a2 on");
    expectRm(std::string("RM1 44 upd go v4.41a ") + TAG, false, 25, 0, 44, "go v4.41a");
    expectRm(std::string("RM1 5 pos 48.40812 11.73812 492 ") + TAG, false, 22, 0, 5, "48.40812 11.73812 492");
    // the tag as last 16 characters, whatever the arguments look like
    expectRm(std::string("RM1 5 name ") + TAG + " " + TAG, false, 20, 0, 5, TAG);
    // replies: number not given
    expectRm(std::string("RM1 1 ok rebooting ") + TAG, true, 0, 0, 1, "rebooting");
    expectRm(std::string("RM1 44 err range ") + TAG, true, 0, 1, 44, "range");
    expectRm(std::string("RM1 0 ok ctr=42 v=4.40a ") + TAG, true, 0, 0, 0, "ctr=42 v=4.40a");
    expectRm("RM1 9 ok " + std::string(105, 'x') + " " + TAG, true, 0, 0, 9, std::string(105, 'x'));
    expectRm("RM1 9 err " + std::string(105, 'y') + " " + TAG, true, 0, 1, 9, std::string(105, 'y'));
    expectRm(std::string("RM1 9 ok a b c ") + TAG, true, 0, 0, 9, "a b c");
}

static void test_remote_near_misses_stay_text_byte_for_byte(void)
{
    static const char *const miss[] = {
        "RM1 5 dfu", "RM1 5 Reboot", "RM1 05 reboot", "RM1 00 sync", "RM1 0 reboot", "RM1 0 status", "RM1 4294967296 reboot", "RM1 +5 reboot",
        "RM1 5a reboot", "RM1 -5 reboot", "RM1  5 reboot", "RM1 5  reboot", "RM1 5 setout  a2 on", "RM1 5 setout a2  on", "RM1 5 setout a2 on ",
        "RM1 5 reboot ", "RM1 5 ok", "RM1 5 err", "RM1 5 ok ", "RM1 5 ok  x", "RM1 5 ok x ", "RM1 5 OK x", "RM1 5 Err x", "RM1 5 okx", "RM1 5 ok_x",
        "RM1 5 reboot x", "RM1 5 sync x",
    };
    for (size_t i = 0; i < sizeof miss / sizeof *miss; i++)
    {
        // each with the tag after it, and again with a malformed tag
        const std::string good = std::string(miss[i]) + " " + TAG;
        const std::string tags[] = {good, std::string(miss[i]) + " 0123456789abcdeF", std::string(miss[i]) + " 0123456789abcde",
                                    std::string(miss[i]) + " 0123456789abcdef0", std::string(miss[i]) + "0123456789abcdef", std::string(miss[i]),
                                    std::string(miss[i]) + " 0123456789abcdeg"};
        for (size_t k = 0; k < sizeof tags / sizeof *tags; k++)
        {
            // "RM1 5 reboot x" with a tag is a command with arguments: a command off the shape, but inside the grammar
            if (k == 0 && (!strcmp(miss[i], "RM1 5 reboot x") || !strcmp(miss[i], "RM1 5 sync x")))
                continue;
            // the tag glued on behind a space is the one space before the tag
            if (k == 4 && miss[i][strlen(miss[i]) - 1] == ' ')
                continue;
            expectText("DK5EN-90", tags[k].c_str(), 0x2A3B0045, MC5_TEXT, 0, 0, 0, tags[k].c_str());
        }
    }
    // marker, part mark and ACK request around a good command make it text again (type 24 has none of them)
    const std::string cmd = std::string("RM1 5 reboot ") + TAG;
    expectText("DK5EN-90", ("[EMCOM] " + cmd).c_str(), 0x2A3B0045, MC5_TEXT, 1, 0, 0, cmd.c_str());
    expectText("DK5EN-90", ("[EMCOM!] " + cmd).c_str(), 0x2A3B0045, MC5_TEXT, 2, 0, 0, cmd.c_str());
    expectText("DK5EN-90", ("(1/2) " + cmd).c_str(), 0x2A3B0045, MC5_TEXT_PART, 0, 1, 2, cmd.c_str());
    expectText("DK5EN-90", (cmd + "{069").c_str(), 0x2A3B0045, MC5_TEXT, 0, 0, 0, cmd.c_str(), true);
    expectText("DK5EN-90", (" " + cmd).c_str(), 0x2A3B0045, MC5_TEXT, 0, 0, 0, (" " + cmd).c_str());
    expectText("DK5EN-90", ("x" + cmd).c_str(), 0x2A3B0045, MC5_TEXT, 0, 0, 0, ("x" + cmd).c_str());
    expectText("DK5EN-90", ("rm1" + cmd.substr(3)).c_str(), 0x2A3B0045, MC5_TEXT, 0, 0, 0, ("rm1" + cmd.substr(3)).c_str());
    // lengths: 40 characters of arguments, 106 of a result
    const std::string a40 = "RM1 5 name " + std::string(40, 'n') + " " + TAG, r106 = "RM1 5 ok " + std::string(106, 'z') + " " + TAG;
    expectText("DK5EN-90", a40.c_str(), 0x2A3B0045, MC5_TEXT, 0, 0, 0, a40.c_str());
    expectText("DK5EN-90", r106.c_str(), 0x2A3B0045, MC5_TEXT, 0, 0, 0, r106.c_str());
    // not to a station: all, group, a service name, a name with a three digit ssid
    for (const char *dst : {"*", "9999", "QB2XYZABC", "QB2XYZ-123"})
        expectText(dst, cmd.c_str(), 0x2A3B0045, MC5_TEXT, 0, 0, 0, cmd.c_str());
    // a station without ssid is a station
    {
        Mc5Frame f;
        uint8_t out[255];
        TEST_ASSERT_TRUE(convText("QB2XYZ", cmd.c_str(), 0x2A3B0045, false, f, out, sizeof out) > 0);
        TEST_ASSERT_EQUAL_UINT8(MC5_RM, f.type);
    }
    // the counter above 999 changes nothing: there is no ACK request in type 24
    {
        Mc5Frame f;
        uint8_t out[255];
        TEST_ASSERT_TRUE(convText("DK5EN-90", cmd.c_str(), 0x2A3B03E8, false, f, out, sizeof out) > 0);
        TEST_ASSERT_EQUAL_UINT8(MC5_RM, f.type);
    }
}

// the grammar function on its own, over every byte value and every length, with exactly sized buffers (ASan)
static void test_remote_parser_is_total_and_reversible(void)
{
    Rng rng = {0x524D312D4752414DULL};
    std::vector<std::string> seeds;
    for (unsigned no = 1; no <= RM_COMMAND_COUNT; no++)
    {
        seeds.push_back("RM1 " + std::to_string(no) + " " + mc5RmName((uint8_t)no) + " " + TAG);
        seeds.push_back("RM1 " + std::to_string(no * 100003u) + " " + mc5RmName((uint8_t)no) + " a2 on " + TAG);
    }
    seeds.push_back(std::string("RM1 0 sync ") + TAG);
    seeds.push_back(std::string("RM1 7 ok rebooting ") + TAG);
    seeds.push_back(std::string("RM1 7 err range 0..22 ") + TAG);
    int accepted = 0;
    for (const std::string &sd : seeds)
    {
        for (size_t cut = 0; cut <= sd.size(); cut++)
        {
            Exact x((const uint8_t *)sd.data(), cut);
            Mc5Rm r;
            if (mc5RmParse(x.p, x.n, r))
                TEST_ASSERT_EQUAL_STRING_MESSAGE(sd.c_str(), renderRm(r).c_str(), "a prefix parsed");
        }
        for (int it = 0; it < 4000; it++)
        {
            std::string m = sd;
            const uint32_t k = 1 + rng.below(3);
            for (uint32_t j = 0; j < k; j++)
            {
                const uint32_t at = rng.below((uint32_t)m.size());
                const uint32_t how = rng.below(4);
                if (how == 0)
                    m[at] = (char)rng.next();
                else if (how == 1)
                    m[at] = (char)(0x20 + rng.below(0x5F));
                else if (how == 2)
                    m.insert(at, 1, rng.below(2) ? ' ' : (char)(0x20 + rng.below(0x5F)));
                else
                    m.erase(at, 1);
                if (m.empty())
                    m = "R";
            }
            Exact x((const uint8_t *)m.data(), m.size());
            Mc5Rm r;
            if (!mc5RmParse(x.p, x.n, r))
                continue;
            accepted++;
            // anything accepted writes back as exactly the same text, the arguments point inside the input
            TEST_ASSERT_EQUAL_STRING_MESSAGE(m.c_str(), renderRm(r).c_str(), "parse is not reversible");
            TEST_ASSERT_TRUE(r.text >= x.p && r.text + r.textLen <= x.p + x.n);
            TEST_ASSERT_TRUE(r.reply ? r.cmd == 0 : r.cmd >= 1 && r.cmd <= RM_COMMAND_COUNT);
            TEST_ASSERT_TRUE(r.reply || r.ctr || mc5RmIsSync(r.cmd));
            TEST_ASSERT_TRUE(r.textLen <= (r.reply ? MC5_RM_RESULT_MAX : MC5_RM_ARGS_MAX));
        }
    }
    TEST_ASSERT_TRUE_MESSAGE(accepted > 1000, "the mutations never hit the grammar");
    // control, high and NUL bytes anywhere in a good text are refused
    const std::string good = std::string("RM1 5 name Martin ") + TAG;
    for (size_t at = 0; at < good.size(); at++)
        for (int c : {0, 1, 9, 10, 0x1F, 0x7F, 0x80, 0xC3, 0xFF})
        {
            std::string m = good;
            m[at] = (char)c;
            Mc5Rm r;
            Exact x((const uint8_t *)m.data(), m.size());
            TEST_ASSERT_FALSE_MESSAGE(mc5RmParse(x.p, x.n, r), m.c_str());
        }
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_golden_pairs);
    RUN_TEST(test_store_node_delivery_keeps_hop_0_and_one_relay);
    RUN_TEST(test_names_and_codes);
    RUN_TEST(test_truncation_every_length);
    RUN_TEST(test_mutated_frames);
    RUN_TEST(test_compress_decodes_to_the_same_text);
    RUN_TEST(test_priority_and_part_markers);
    RUN_TEST(test_near_misses_stay_plain_text);
    RUN_TEST(test_prefix_text_limits);
    RUN_TEST(test_remote_commands_and_replies_become_type_24);
    RUN_TEST(test_remote_near_misses_stay_text_byte_for_byte);
    RUN_TEST(test_remote_parser_is_total_and_reversible);
    RUN_TEST(test_real_encoder_vectors);
    RUN_TEST(test_real_encoder_wire_golden_frames);
    return UNITY_END();
}
