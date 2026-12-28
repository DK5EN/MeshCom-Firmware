// Host test for src/mc4_from_mc5.cpp (MC5-PIGGY-01 wave 5): MeshCom 5 frame -> MeshCom 4 frame.
// Round trip MeshCom 4 -> 5 -> 4 over the golden pairs (test/golden/mc5/from_mc4.txt) and the firmware encoder vectors
// (test/test_aprs_reencode/reencode_vectors.txt), both read back by the firmware's own decodeAPRS(); the real neighbour matrix
// (src/nbr_matrix.cpp) answers the relay lookups. Hostile input: ASan/UBSan.
//
// Accepted differences between the original MeshCom 4 frame and the rebuilt one (everything else must be equal), see
// compareFrames():
//   - sender hardware, firmware, firmware letter: of the matrix row of the sender, else 0 / 41 / '#' (HEY: from the frame, equal)
//   - MOD: this node's profile; LASTHW: hardware of the last hop | 0x80 (0 when the last relay is unknown)
//   - hop count above 7 is clamped to 7 (MeshCom 5 has 3 bits)
//   - destination path "VIA,DEST" becomes "DEST" (decodeAPRS reads the part after the last comma anyway)
//   - gateway ACK: bytes 1 to 4 (its own id) are fnv1a of the acked id, not the sender's clock value (a gateway of an MC5_ENABLED
//     build uses that id itself: test_gateway_own_ack_and_rebuilt_ack_are_one_frame)
//   - position text: tag order (firmware order B A N P H T O F Q G C R V U I D Y S), altitude with six digits, no blanks
//   - the HEY and neighbour report text is equal to the byte
//
//   pio test -e native_mc4_from_mc5

#include <unity.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <string>
#include <vector>

#include "../support/repo_file.h"
// the gateway ACK builder of an MC5_ENABLED build (gw_ack_frame.h): ids from the acked id, like the rebuilt ACK. Before any include.
#define GW_ACK_ID_FNV 1
// nbr_matrix.h FIRST: the real encoder below pulls in configuration_global.h, whose board family values for NBR_EXT_SLOTS,
// NBR_HZ_ENTRIES and NBR_MAX_EDGES would give this file another struct NbrMatrix than the one src/nbr_matrix.cpp is built with.
#include <nbr_matrix.h>
#include <mc4_from_mc5.h>
#include <fnv1a.h>
#include <gw_ack_frame.h>
#include <mc5_codec.h>
#include <mc5_from_mc4.h>
#include "rm_list.h"
#include <mc5_text.h>
// the blocklist core (pure matching functions), compiled into this test: the env builds no other source of it
#include "../../src/blocked_calls.cpp"
static_assert(NBR_HZ_ENTRIES == 112 && NBR_MAX_ROWS == 24, "struct NbrMatrix of this file and of src/nbr_matrix.cpp must agree");
// The firmware's own encoder as the reference (aprs_functions.cpp, charset_filter.cpp, regex_functions.cpp, Regexp.cpp).
#include "../test_mc5_from_mc4/real_encoder.cpp"

void setUp(void) {}
void tearDown(void) {}

typedef std::vector<uint8_t> Bytes;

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

static Bytes unhex(const std::string &s)
{
    Bytes b;
    for (size_t i = 0; i + 1 < s.size(); i += 2)
        b.push_back((uint8_t)strtoul(s.substr(i, 2).c_str(), NULL, 16));
    return b;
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

static const char *OWN = "DK5EN-90";
static const uint8_t MOD = 0x83; // this node's profile: not the value any test frame carries

// ---- neighbour matrix stub: the real matrix, rows filled by hand ----------------------------------------------------------

static NbrMatrix *g_m;

static void rowAdd(NbrMatrix &m, int idx, const char *call, uint8_t hw, uint8_t fw, char sub)
{
    m.call[idx] = nbrCallEncode(call);
    TEST_ASSERT_TRUE_MESSAGE(m.call[idx] != 0, call);
    m.row[idx].flags = NBR_FLAG_USED;
    m.row[idx].hw = hw;
    m.fw[idx] = (uint16_t)(fw | (sub >= 'a' && sub <= 'z' ? (sub - 'a' + 1) << 8 : 0));
}

static void matrixReset(const std::vector<std::string> &calls = {})
{
    if (!g_m)
        g_m = new NbrMatrix;
    nbrInit(*g_m, OWN, 0);
    int at = 1;
    for (size_t i = 0; i < calls.size() && at < NBR_MAX_ROWS; i++)
        if (nbrCallEncode(calls[i].c_str()))   // the matrix stores 3 to 9 characters; others are simply not known
            rowAdd(*g_m, at++, calls[i].c_str(), 0, 0, 0);
}

static Mc4Env env(const NbrMatrix *m) { return Mc4Env{m, OWN, MOD}; }

// ---- helpers ------------------------------------------------------------------------------------------------------------------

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

// MeshCom 4 frame -> decoded fields by the firmware's own decoder; 0 when decodeAPRS() refuses it
static uint16_t dec(const uint8_t *b, size_t n, struct aprsMessage &a)
{
    uint8_t buf[UDP_TX_BUF_SIZE];
    memset(buf, 0, sizeof buf);
    memcpy(buf, b, n < sizeof buf ? n : sizeof buf);
    initAPRS(a, ':');
    return decodeAPRS(buf, (uint16_t)n, a);
}

// The MeshCom 5 neighbour report has no RSSI: "call,rssi,snr;" comes back as "call,snr;"
static std::string hnWithoutRssi(const std::string &pl)
{
    std::string out;
    for (size_t at = 0; at < pl.size();)
    {
        size_t end = pl.find(';', at);
        end = end == std::string::npos ? pl.size() : end + 1;
        const std::string item = pl.substr(at, end - at);
        const std::vector<std::string> f = splitComma(item);
        out += f.size() == 3 ? f[0] + "," + f[2] : item;
        at = end;
    }
    return out;
}

static int g_cmpDiffPayload[256]; // payload text differences by type, accepted ones, for the report
static int g_cmpCompared;

// Original (mc4) against rebuilt: every field the receive path reads. Returns "" or the first difference.
static std::string compareFrames(const Bytes &orig, const uint8_t *rb, size_t rn, bool relaysKnown, bool payloadMustMatch)
{
    struct aprsMessage a, b;
    if (dec(orig.data(), orig.size(), a) == 0)
        return "~"; // decodeAPRS() refuses the original (callsign form): nothing to compare
    if (dec(rb, rn, b) == 0)
        return "rebuilt does not decode";
    g_cmpCompared++;
    if (a.payload_type != b.payload_type)
        return "type";
    if (a.msg_id != b.msg_id)
        return "id";
    if (a.msg_server != b.msg_server || a.msg_track != b.msg_track || a.msg_mesh != b.msg_mesh || a.msg_app_offline != b.msg_app_offline)
        return "flags";
    if (b.max_hop != (a.max_hop > 7 ? 7 : a.max_hop))
        return "hop";
    if (strcmp(a.msg_destination_call, b.msg_destination_call))
        return "destination";
    if (strcmp(a.msg_source_call, b.msg_source_call))
        return "source call";
    if (relaysKnown && strcmp(a.msg_source_path, b.msg_source_path))
        return "path";
    if (relaysKnown && strcmp(a.msg_source_last, b.msg_source_last))
        return "last hop";
    if (b.msg_last_path_cnt != (relaysKnown ? a.msg_last_path_cnt : b.msg_last_path_cnt))
        return "path count";
    if (!b.msg_source_fw_on_air)
        return "firmware byte";
    if (b.msg_source_mod != MOD)
        return "mod";
    std::string pa = a.msg_payload, pb = b.msg_payload;
    if (a.payload_type == '@') // blanks in a HEY report are read and not written back
    {
        pa.erase(std::remove(pa.begin(), pa.end(), ' '), pa.end());
        pb.erase(std::remove(pb.begin(), pb.end(), ' '), pb.end());
    }
    if (a.payload_type == '@' && !strcmp(a.msg_destination_call, "HN"))
        pa = hnWithoutRssi(pa); // only the original side: the rebuilt one must not carry an RSSI
    if (pa != pb)
    {
        g_cmpDiffPayload[(uint8_t)a.payload_type]++;
        if (getenv("MC4_SHOW_DIFF"))
            printf("DIFF %c '%s' -> '%s'\n", a.payload_type, a.msg_payload, b.msg_payload);
        if (payloadMustMatch)
            return std::string("payload '") + a.msg_payload + "' / '" + b.msg_payload + "'";
    }
    return "";
}

// the matrix knows every callsign of the original path, the sender and the relays
static void knowPath(const Bytes &mc4)
{
    struct aprsMessage a;
    std::vector<std::string> calls;
    if (dec(mc4.data(), mc4.size(), a))
    {
        calls = splitComma(a.msg_source_path);
        if (a.payload_type == '@' && !strcmp(a.msg_destination_call, "HN")) // the stations an HN report lists: "R9;N2;call,[rssi,]snr;..."
        {
            std::string pl = a.msg_payload;
            size_t at = pl.find(";N");
            at = at == std::string::npos ? at : pl.find(';', at + 1);
            while (at != std::string::npos && at + 1 < pl.size())
            {
                size_t comma = pl.find(',', at + 1);
                if (comma == std::string::npos)
                    break;
                calls.push_back(pl.substr(at + 1, comma - at - 1));
                at = pl.find(';', comma);
            }
        }
    }
    matrixReset(calls);
}

static bool hnListsACallTwice(const Bytes &mc4)
{
    struct aprsMessage a;
    if (dec(mc4.data(), mc4.size(), a) == 0 || a.payload_type != '@' || strcmp(a.msg_destination_call, "HN"))
        return false;
    std::vector<std::string> seen;
    std::string pl = a.msg_payload;
    size_t at = pl.find(";N");
    at = at == std::string::npos ? at : pl.find(';', at + 1);
    while (at != std::string::npos && at + 1 < pl.size())
    {
        size_t comma = pl.find(',', at + 1);
        if (comma == std::string::npos)
            break;
        std::string c = pl.substr(at + 1, comma - at - 1);
        if (std::find(seen.begin(), seen.end(), c) != seen.end())
            return true;
        seen.push_back(c);
        at = pl.find(';', comma);
    }
    return false;
}

struct Pair
{
    int line;
    Bytes mc4;
    bool ok; // has a MeshCom 5 form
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
        p.ok = l[bar + 1] != '!';
        g_pairs.push_back(p);
    }
    TEST_ASSERT_TRUE_MESSAGE(g_pairs.size() >= 60, "fewer than 60 golden pairs");
}

// MeshCom 4 -> 5 -> 4 for one frame. Returns the rebuilt length, 0 when the converter refuses the original (no MeshCom 5 form).
static int roundTrip(const Bytes &mc4, bool compress, uint8_t *out, Mc4Info &info, int *drop = nullptr)
{
    uint8_t m5[255];
    Exact x(mc4.data(), mc4.size());
    int n5 = mc5FromMc4(x.p, x.n, compress, m5, sizeof m5);
    if (n5 <= 0)
        return 0;
    Exact y(m5, (size_t)n5);
    Mc5Frame f;
    TEST_ASSERT_EQUAL_INT(0, mc5Decode(y.p, y.n, f));
    TEST_ASSERT_EQUAL_INT(MC5_ROUTE_DELIVER, mc5RouteDecide(f));
    knowPath(mc4);
    const int r = mc4FromMc5(f, env(g_m), out, 255, info);
    if (drop)
        *drop = r;
    return r;
}

static void failAt(int line, const char *what, const std::string &why)
{
    char m[300];
    snprintf(m, sizeof m, "from_mc4.txt:%d %s: %s", line, what, why.c_str());
    TEST_FAIL_MESSAGE(m);
}

// ---- round trip --------------------------------------------------------------------------------------------------------------

static void test_golden_round_trip(void)
{
    load();
    int n = 0;
    for (int compress = 0; compress < 2; compress++)
        for (size_t i = 0; i < g_pairs.size(); i++)
        {
            const Pair &p = g_pairs[i];
            uint8_t out[255];
            Mc4Info info;
            int r = roundTrip(p.mc4, compress != 0, out, info);
            if (!p.ok)
            {
                TEST_ASSERT_EQUAL_INT(0, r);
                continue;
            }
            struct aprsMessage a;
            if (r <= 0)
            {
                // the original must be a frame decodeAPRS() refuses, or one with no MeshCom 4 form on the way back
                if (dec(p.mc4.data(), p.mc4.size(), a) != 0 && p.mc4[0] != 0x41)
                    failAt(p.line, "rebuild refused", mc4DropName(r));
                continue;
            }
            n++;
            if (p.mc4[0] == 0x41)
            {
                TEST_ASSERT_EQUAL_INT(GW_ACK_FRAME_LEN, r);
                continue;
            }
            // an HN report that lists one callsign twice is a hash collision on the air: the entries are left out
            const bool dupHn = hnListsACallTwice(p.mc4);
            std::string d = compareFrames(p.mc4, out, (size_t)r, true, p.mc4[0] != '!' && !dupHn);
            if (!d.empty() && d != "~")
                failAt(p.line, "round trip", d);
            TEST_ASSERT_EQUAL_UINT8(0, info.unknownRelays);
        }
    TEST_ASSERT_TRUE_MESSAGE(n > 100, "too few round trips");
    printf("INFO golden round trips %d, payload text differences by type: '%d' %d  '!' %d  '@' %d\n", n, ':', g_cmpDiffPayload[':'],
           g_cmpDiffPayload['!'], g_cmpDiffPayload['@']);
}

// byte for byte equal to what the firmware encoder writes, for the frame types whose text does not change
static void test_rebuilt_bytes_equal_real_encoder_for_text_hey_hn(void)
{
    load();
    int same = 0, diff = 0, firstLine = 0;
    for (size_t i = 0; i < g_pairs.size(); i++)
    {
        const Pair &p = g_pairs[i];
        if (!p.ok || p.mc4[0] != ':')
            continue;
        uint8_t out[255];
        Mc4Info info;
        int r = roundTrip(p.mc4, true, out, info);
        if (r <= 0)
            continue;
        struct aprsMessage a, b;
        if (dec(p.mc4.data(), p.mc4.size(), a) == 0 || a.msg_app_offline)
            continue; // decodeAPRS() refuses the original (callsign form), or it has the offline flag the test encoder cannot set
        // the same message through the real encoder with the values the rebuilt frame carries
        RealMsg m = {':', a.msg_id, (uint8_t)(a.max_hop > 7 ? 7 : a.max_hop), a.msg_server, a.msg_track, a.msg_mesh, 0, MOD, 41,
                     (uint8_t)(0x80), '#', a.msg_source_path, a.msg_destination_call, a.msg_payload};
        uint8_t ref[REAL_FRAME_MAX];
        size_t rl = realEncode(m, ref, sizeof ref);
        if (rl == 0)
            continue; // the real encoder writes no frame with an empty text
        // the relay "last hop" bit of a relayed frame: the matrix stub knows no hardware, so 0x80 everywhere
        if (rl == (size_t)r && !memcmp(ref, out, rl))
            same++;
        else
        {
            if (!diff)
            {
                firstLine = p.line;
                printf("FIRST DIFF line %d rl %d r %d path '%s' dst '%s' pay '%s'\n real:", p.line, (int)rl, r, a.msg_source_path, a.msg_destination_call, a.msg_payload);
                for (size_t k = 0; k < rl; k++) printf("%02X", ref[k]);
                printf("\n mine:");
                for (int k = 0; k < r; k++) printf("%02X", out[k]);
                printf("\n");
            }
            diff++;
        }
        (void)b;
    }
    printf("INFO text frames byte-equal to the real encoder: %d, different: %d\n", same, diff);
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, diff, firstLine ? ("first difference at from_mc4.txt line " + std::to_string(firstLine)).c_str() : "");
    TEST_ASSERT_TRUE(same > 20);
}

static void test_real_encoder_vectors(void)
{
    const std::string text = repo_slurp("test/test_aprs_reencode/reencode_vectors.txt");
    unsigned n = 0, ok = 0, refusedMc5 = 0, notReversible = 0;
    size_t pos = 0;
    int firstFail = 0;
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
        const Bytes orig(frame, frame + len);
        uint8_t out[255];
        Mc4Info info;
        n++;
        int r = roundTrip(orig, true, out, info);
        if (r == 0)
        {
            refusedMc5++;
            continue;
        }
        if (r < 0)
        {
            struct aprsMessage a;
            if (dec(orig.data(), orig.size(), a) == 0)
                continue; // decodeAPRS() refuses the original too
            snprintf(srch, sizeof srch, "%s: rebuild refused (%s)", name, mc4DropName(r));
            TEST_FAIL_MESSAGE(srch);
        }
        // the real encoder writes text the receiver's parsers read; positions may differ in tag order and the altitude width
        std::string d = compareFrames(orig, out, (size_t)r, true, type != '!');
        if (!d.empty() && d != "~")
        {
            if (!firstFail)
                firstFail = (int)n;
            snprintf(srch, sizeof srch, "%s: %s", name, d.c_str());
            TEST_FAIL_MESSAGE(srch);
        }
        // position: the rebuilt frame converts to the same MeshCom 5 frame (nothing the converter reads is lost)
        if (type == '!')
        {
            uint8_t m5a[255], m5b[255];
            Exact xa(orig.data(), orig.size()), xb(out, (size_t)r);
            int na = mc5FromMc4(xa.p, xa.n, true, m5a, sizeof m5a), nb = mc5FromMc4(xb.p, xb.n, true, m5b, sizeof m5b);
            if (na != nb || memcmp(m5a, m5b, (size_t)na))
                notReversible++;
        }
        ok++;
    }
    printf("INFO vectors %u, round trips %u, no MeshCom 5 form %u, position frames whose MeshCom 5 form changes %u\n", n, ok, refusedMc5, notReversible);
    TEST_ASSERT_EQUAL_UINT(3000, n);
    TEST_ASSERT_TRUE(ok >= 2900);
    TEST_ASSERT_EQUAL_UINT(0, notReversible);
}

// ---- relays: unknown and colliding hashes, order, the own callsign -------------------------------------------------------

// MeshCom 4 text frame of the real encoder with the given path
static Bytes text4(const char *path, uint32_t id = 0x2A3B0045, uint8_t hop = 4)
{
    RealMsg m = {':', id, hop, false, false, true, 9, 3, 40, 0x89, 'a', path, "9999", "relay test"};
    uint8_t b[REAL_FRAME_MAX];
    size_t n = realEncode(m, b, sizeof b);
    TEST_ASSERT_TRUE(n > 0);
    return Bytes(b, b + n);
}

static int rebuild(const Bytes &mc4, uint8_t *out, Mc4Info &info, const NbrMatrix *m)
{
    uint8_t m5[255];
    Exact x(mc4.data(), mc4.size());
    int n5 = mc5FromMc4(x.p, x.n, false, m5, sizeof m5);
    TEST_ASSERT_TRUE(n5 > 0);
    Mc5Frame f;
    TEST_ASSERT_EQUAL_INT(0, mc5Decode(m5, (size_t)n5, f));
    return mc4FromMc5(f, env(m), out, 255, info);
}

static std::string pathOf(const uint8_t *b, size_t n)
{
    struct aprsMessage a;
    TEST_ASSERT_TRUE(dec(b, n, a) != 0);
    return a.msg_source_path;
}

static void test_unknown_relay_is_left_out_in_order_and_counted(void)
{
    matrixReset({"DK5EN-1", "DL0AAA-1", "DL0CCC-3"}); // DL0BBB-12 is unknown
    Bytes f = text4("DK5EN-1,DL0AAA-1,DL0BBB-12,DL0CCC-3");
    uint8_t out[255];
    Mc4Info info;
    int r = rebuild(f, out, info, g_m);
    TEST_ASSERT_TRUE(r > 0);
    TEST_ASSERT_EQUAL_STRING("DK5EN-1,DL0AAA-1,DL0CCC-3", pathOf(out, (size_t)r).c_str());
    TEST_ASSERT_EQUAL_UINT8(3, info.relays);
    TEST_ASSERT_EQUAL_UINT8(1, info.unknownRelays);
    // all unknown, the matrix is only the own row
    matrixReset();
    r = rebuild(f, out, info, g_m);
    TEST_ASSERT_EQUAL_STRING("DK5EN-1", pathOf(out, (size_t)r).c_str());
    TEST_ASSERT_EQUAL_UINT8(3, info.unknownRelays);
    // no matrix at all: still no crash, own callsign still resolves
    r = rebuild(text4("DK5EN-1,DK5EN-90,DL0BBB-12"), out, info, nullptr);
    TEST_ASSERT_EQUAL_STRING("DK5EN-1,DK5EN-90", pathOf(out, (size_t)r).c_str());
    TEST_ASSERT_EQUAL_UINT8(1, info.unknownRelays);
}

static void test_distant_list_resolves_too(void)
{
    matrixReset({"DK5EN-1"});
    g_m->hz_call[7] = nbrCallEncode("DL0HZZ-5");
    uint8_t out[255];
    Mc4Info info;
    int r = rebuild(text4("DK5EN-1,DL0HZZ-5"), out, info, g_m);
    TEST_ASSERT_EQUAL_STRING("DK5EN-1,DL0HZZ-5", pathOf(out, (size_t)r).c_str());
    TEST_ASSERT_EQUAL_UINT8(0, info.unknownRelays);
    // the same callsign in a row and in the distant list is one callsign, not a collision
    rowAdd(*g_m, 2, "DL0HZZ-5", 0, 0, 0);
    r = rebuild(text4("DK5EN-1,DL0HZZ-5"), out, info, g_m);
    TEST_ASSERT_EQUAL_STRING("DK5EN-1,DL0HZZ-5", pathOf(out, (size_t)r).c_str());
}

// two different callsigns with the same salt 0 hash
static bool findCollision(std::string &a, std::string &b)
{
    std::vector<std::string> seen;
    std::vector<uint16_t> hs;
    for (char c1 = 'A'; c1 <= 'Z'; c1++)
        for (char c2 = 'A'; c2 <= 'Z'; c2++)
            for (char d = '0'; d <= '9'; d++)
            {
                char s[8] = {'Q', 'X', d, c1, c2, 0};
                uint16_t h = mc5CallHash(s, 1, 0);   // all test callsigns get the SSID -1
                for (size_t i = 0; i < hs.size(); i++)
                    if (hs[i] == h)
                    {
                        a = seen[i];
                        b = s;
                        return true;
                    }
                seen.push_back(s);
                hs.push_back(h);
            }
    return false;
}

static void test_colliding_hash_is_unknown_not_a_guess(void)
{
    std::string a, b;
    TEST_ASSERT_TRUE(findCollision(a, b));
    a += "-1";
    b += "-1";
    char ba[10], bb[10];
    uint8_t sa, sb;
    TEST_ASSERT_TRUE(mc5CallParse(a.c_str(), ba, sa) && mc5CallParse(b.c_str(), bb, sb));
    TEST_ASSERT_EQUAL_HEX16(mc5CallHash(ba, sa, 0), mc5CallHash(bb, sb, 0));
    uint8_t out[255];
    Mc4Info info;
    // both stored: unknown
    matrixReset({"DK5EN-1", a, b});
    int r = rebuild(text4((std::string("DK5EN-1,") + a).c_str()), out, info, g_m);
    TEST_ASSERT_EQUAL_STRING("DK5EN-1", pathOf(out, (size_t)r).c_str());
    TEST_ASSERT_EQUAL_UINT8(1, info.unknownRelays);
    // one in a row, the other in the distant list: also unknown
    matrixReset({"DK5EN-1", a});
    g_m->hz_call[3] = nbrCallEncode(b.c_str());
    r = rebuild(text4((std::string("DK5EN-1,") + b).c_str()), out, info, g_m);
    TEST_ASSERT_EQUAL_STRING("DK5EN-1", pathOf(out, (size_t)r).c_str());
    // the second one stored is the own callsign: the collision counts there as well
    matrixReset({"DK5EN-1", a});
    Mc4Env e2 = {g_m, b.c_str(), MOD};
    {
        uint8_t m5[255];
        Bytes f = text4((std::string("DK5EN-1,") + a).c_str());
        Exact x(f.data(), f.size());
        int n5 = mc5FromMc4(x.p, x.n, false, m5, sizeof m5);
        Mc5Frame fr;
        TEST_ASSERT_EQUAL_INT(0, mc5Decode(m5, (size_t)n5, fr));
        r = mc4FromMc5(fr, e2, out, 255, info);
        TEST_ASSERT_EQUAL_STRING("DK5EN-1", pathOf(out, (size_t)r).c_str());
        TEST_ASSERT_EQUAL_UINT8(1, info.unknownRelays);
    }
    // only one stored: known
    matrixReset({"DK5EN-1", a});
    r = rebuild(text4((std::string("DK5EN-1,") + a).c_str()), out, info, g_m);
    TEST_ASSERT_EQUAL_STRING((std::string("DK5EN-1,") + a).c_str(), pathOf(out, (size_t)r).c_str());
}

static void test_own_callsign_is_in_the_path_so_the_relay_check_works(void)
{
    matrixReset({"DK5EN-1"});
    uint8_t out[255];
    Mc4Info info;
    int r = rebuild(text4("DK5EN-1,DK5EN-90"), out, info, g_m);
    TEST_ASSERT_EQUAL_STRING("DK5EN-1,DK5EN-90", pathOf(out, (size_t)r).c_str());
    TEST_ASSERT_EQUAL_UINT8(0, info.unknownRelays);
    // the relay check of OnRxDone, setlogPathHasCall() style: the own callsign is an element of the path
    TEST_ASSERT_TRUE(strstr(pathOf(out, (size_t)r).c_str(), OWN) != nullptr);
}

// ---- sender hardware and firmware, LASTHW, MOD -------------------------------------------------------------------------------

static void test_sender_unknown_known_and_never_this_node(void)
{
    Bytes f = text4("DK5EN-1,DL0AAA-1");
    uint8_t out[255];
    Mc4Info info;
    struct aprsMessage a;
    matrixReset({"DK5EN-1", "DL0AAA-1"});
    int r = rebuild(f, out, info, g_m);
    TEST_ASSERT_TRUE(r > 0 && dec(out, (size_t)r, a) != 0);
    TEST_ASSERT_FALSE(info.senderKnown);
    TEST_ASSERT_EQUAL_UINT8(0, a.msg_source_hw);   // hardware 0, not BOARD_HARDWARE (9)
    TEST_ASSERT_EQUAL_UINT8(41, a.msg_source_fw_version);
    TEST_ASSERT_EQUAL_CHAR('#', a.msg_source_fw_sub_version);
    TEST_ASSERT_TRUE(a.msg_source_fw_on_air);
    TEST_ASSERT_EQUAL_UINT8(MOD, a.msg_source_mod);
    TEST_ASSERT_EQUAL_UINT8(0x80, a.msg_last_hw);  // last hop DL0AAA-1: hardware unknown, but it sent this frame itself
    // known sender (hardware 9, firmware 40 'b') and known last hop (hardware 7)
    matrixReset({"DK5EN-1", "DL0AAA-1"});
    rowAdd(*g_m, 1, "DK5EN-1", 9, 40, 'b');
    rowAdd(*g_m, 2, "DL0AAA-1", 7, 41, 'a');
    r = rebuild(f, out, info, g_m);
    TEST_ASSERT_TRUE(r > 0 && dec(out, (size_t)r, a) != 0);
    TEST_ASSERT_TRUE(info.senderKnown);
    TEST_ASSERT_EQUAL_UINT8(9, a.msg_source_hw);
    TEST_ASSERT_EQUAL_UINT8(40, a.msg_source_fw_version);
    TEST_ASSERT_EQUAL_CHAR('b', a.msg_source_fw_sub_version);
    TEST_ASSERT_EQUAL_UINT8(0x87, a.msg_last_hw);
    // a row without a firmware entry: hardware known, firmware 41 '#'
    matrixReset({"DK5EN-1"});
    rowAdd(*g_m, 1, "DK5EN-1", 12, 0, 0);
    r = rebuild(text4("DK5EN-1"), out, info, g_m);
    dec(out, (size_t)r, a);
    TEST_ASSERT_EQUAL_UINT8(12, a.msg_source_hw);
    TEST_ASSERT_EQUAL_UINT8(41, a.msg_source_fw_version);
    TEST_ASSERT_EQUAL_UINT8(0x8C, a.msg_last_hw);   // no relays: the last hop is the sender
    // the sender is this node (its own frame heard back): row 0 is never used as a sender
    matrixReset({});
    g_m->row[0].hw = 9;
    r = rebuild(text4("DK5EN-90"), out, info, g_m);
    dec(out, (size_t)r, a);
    TEST_ASSERT_EQUAL_UINT8(0, a.msg_source_hw);
    // the last relay is unknown: nobody knows who sent this frame, LASTHW is 0 (no "sender of this transmission" bit)
    matrixReset({"DK5EN-1"});
    r = rebuild(text4("DK5EN-1,DL0ZZZ-9"), out, info, g_m);
    dec(out, (size_t)r, a);
    TEST_ASSERT_EQUAL_UINT8(0x00, a.msg_last_hw);
    // an unknown relay in the middle does not matter for the last hop
    matrixReset({"DK5EN-1", "DL0AAA-1"});
    r = rebuild(text4("DK5EN-1,DL0ZZZ-9,DL0AAA-1"), out, info, g_m);
    dec(out, (size_t)r, a);
    TEST_ASSERT_EQUAL_UINT8(0x80, a.msg_last_hw);
}

// hardware 0 from a rebuilt frame must not wipe a known hardware in the matrix (nbr_matrix.cpp, nbrNotePos / nbrNoteDirect)
static void test_hardware_zero_does_not_overwrite_a_known_value(void)
{
    matrixReset({"DK5EN-1"});
    rowAdd(*g_m, 1, "DK5EN-1", 9, 40, 'b');
    nbrNotePos(*g_m, "DK5EN-1", 50.1f, 11.2f, true, 0, 5);
    TEST_ASSERT_EQUAL_UINT8(9, g_m->row[1].hw);
    nbrNotePos(*g_m, "DK5EN-1", 50.1f, 11.2f, true, 7, 6);   // a real new value still replaces it
    TEST_ASSERT_EQUAL_UINT8(7, g_m->row[1].hw);
    NbrDirectInfo di;
    memset(&di, 0, sizeof di);
    di.plt = '!';
    di.hw = 0x80; // LASTHW of a rebuilt frame with unknown hardware: 0 | 0x80
    di.mod = MOD;
    di.sec = 3;
    nbrNoteDirect(*g_m, "DK5EN-1", di, 7);
    TEST_ASSERT_EQUAL_UINT8(7, g_m->row[1].hw);
    di.hw = 0x85;
    nbrNoteDirect(*g_m, "DK5EN-1", di, 8);
    TEST_ASSERT_EQUAL_UINT8(5, g_m->row[1].hw);
    // the firmware letter and version of a row stay as stored (nbrNoteFw writes the same value back)
    uint8_t hw, fw;
    char sub;
    TEST_ASSERT_TRUE(nbrSenderInfo(*g_m, "DK5EN-1", &hw, &fw, &sub));
    TEST_ASSERT_EQUAL_UINT8(40, fw);
    TEST_ASSERT_EQUAL_CHAR('b', sub);
    TEST_ASSERT_FALSE(nbrSenderInfo(*g_m, OWN, &hw, &fw, &sub));       // row 0: never a sender
    TEST_ASSERT_FALSE(nbrSenderInfo(*g_m, "DL0NIX-1", &hw, &fw, &sub)); // no row
}

// ---- gateway ACK -----------------------------------------------------------------------------------------------------------------

static void test_gateway_ack_rebuilt_and_deterministic(void)
{
    uint8_t ack4[GW_ACK_FRAME_LEN];
    gwAckFrame(ack4, 0x00112233, 0x2A3B0145, 4);
    uint8_t m5[255];
    int n5 = mc5FromMc4(ack4, sizeof ack4, true, m5, sizeof m5);
    TEST_ASSERT_EQUAL_INT(6, n5);
    Mc5Frame f;
    TEST_ASSERT_EQUAL_INT(0, mc5Decode(m5, (size_t)n5, f));
    uint8_t a[255], b[255];
    Mc4Info info;
    matrixReset();
    int ra = mc4FromMc5(f, env(g_m), a, sizeof a, info);
    matrixReset({"DK5EN-1"});
    Mc4Env e2 = {g_m, "DK5EN-14", 0x55};   // another node: another matrix, callsign and MOD
    int rb = mc4FromMc5(f, e2, b, sizeof b, info);
    TEST_ASSERT_EQUAL_INT(12, ra);
    TEST_ASSERT_EQUAL_INT(12, rb);
    TEST_ASSERT_EQUAL_MEMORY(a, b, 12); // every node builds the same frame, so the duplicate check recognises it
    TEST_ASSERT_EQUAL_HEX8(0x41, a[0]);
    TEST_ASSERT_EQUAL_HEX8(0x84, a[5]);                 // server flag and hop
    TEST_ASSERT_EQUAL_MEMORY(ack4 + 6, a + 6, 4);       // the acked id, as handleACK() reads it
    TEST_ASSERT_EQUAL_HEX8(0x01, a[10]);
    TEST_ASSERT_EQUAL_HEX8(0x00, a[11]);
    uint8_t idb[4] = {0x45, 0x01, 0x3B, 0x2A};
    const uint32_t own = fnv1aBuf(FNV1A_INIT, idb, 4);
    TEST_ASSERT_EQUAL_UINT32(own, (uint32_t)a[1] | (uint32_t)a[2] << 8 | (uint32_t)a[3] << 16 | (uint32_t)a[4] << 24);
    TEST_ASSERT_TRUE(own != 0x2A3B0145);
    // the firmware decoder takes it for an ACK
    struct aprsMessage am;
    TEST_ASSERT_EQUAL_HEX16(0x41, dec(a, 12, am));
    // another acked id gives another frame id
    f.id ^= 1;
    mc4FromMc5(f, env(g_m), b, sizeof b, info);
    TEST_ASSERT_TRUE(memcmp(a + 1, b + 1, 4) != 0);
    // output buffer too small
    TEST_ASSERT_EQUAL_INT(-MC4_DROP_LONG, mc4FromMc5(f, env(g_m), b, 11, info));
    // hop 0..7 is kept
    for (uint8_t h = 0; h < 8; h++)
    {
        f.hop = h;
        TEST_ASSERT_EQUAL_INT(12, mc4FromMc5(f, env(g_m), b, sizeof b, info));
        TEST_ASSERT_EQUAL_HEX8(0x80 | h, b[5]);
    }
}

// ---- refusals and classification -----------------------------------------------------------------------------------------------

static Mc5Frame textFrame(void)
{
    Mc5Frame f;
    memset(&f, 0, sizeof f);
    f.type = MC5_TEXT;
    strcpy(f.call, "DK5EN");
    f.ssid = 1;
    f.id = 0x2A3B0045;
    f.hop = 3;
    f.destKind = MC5_TO_ALL;
    return f;
}

// encode, then decode: the frame as the radio delivers it (text points into `buf`)
static int viaWire(const Mc5Frame &in, Bytes &buf, Mc5Frame &out)
{
    uint8_t b[300];
    int n = mc5Encode(in, b, sizeof b);
    if (n < 0)
        return n;
    buf.assign(b, b + n);
    return mc5Decode(buf.data(), buf.size(), out);
}

static void test_text_kinds_and_undecodable_text_are_dropped_not_crashed(void)
{
    uint8_t out[255];
    Mc4Info info;
    matrixReset();
    Mc5Frame f = textFrame();
    const uint8_t txt[] = {'h', 'i'};
    f.text = txt;
    f.textLen = 2;
    // kinds 2 and 3
    for (uint8_t k = 2; k < 4; k++)
    {
        f.textKind = k;
        Bytes buf;
        Mc5Frame d;
        TEST_ASSERT_EQUAL_INT(0, viaWire(f, buf, d));
        TEST_ASSERT_EQUAL_UINT8(k, d.textKind);
        TEST_ASSERT_EQUAL_INT(-MC4_DROP_TEXT_KIND, mc4FromMc5(d, env(g_m), out, sizeof out, info));
    }
    // kind 1 with bytes that are no coded text: refused by the decoder or by the converter, never a frame
    int refused = 0;
    Rng rng = {0x1234567ULL};
    for (int it = 0; it < 500; it++)
    {
        uint8_t junk[40];
        size_t n = 1 + rng.below(40);
        for (size_t i = 0; i < n; i++)
            junk[i] = (uint8_t)rng.next();
        f.textKind = 1;
        f.text = junk;
        f.textLen = (uint8_t)n;
        Bytes buf;
        Mc5Frame d;
        if (viaWire(f, buf, d) != 0)
            continue;
        int r = mc4FromMc5(d, env(g_m), out, sizeof out, info);
        if (r < 0)
        {
            TEST_ASSERT_TRUE(r == -MC4_DROP_TEXT_DATA || r == -MC4_DROP_NUL); // random bytes that decode often give text with NUL
            refused++;
        }
    }
    TEST_ASSERT_TRUE_MESSAGE(refused > 100, "undecodable coded text should be common among random bytes");
    // a NUL byte in a plain text: MeshCom 4 would cut it
    const uint8_t nul[] = {'a', 0, 'b'};
    f.textKind = 0;
    f.text = nul;
    f.textLen = 3;
    Bytes buf;
    Mc5Frame d;
    TEST_ASSERT_EQUAL_INT(0, viaWire(f, buf, d));
    TEST_ASSERT_EQUAL_INT(-MC4_DROP_NUL, mc4FromMc5(d, env(g_m), out, sizeof out, info));
    // an empty plain text is a frame
    f.textLen = 0;
    TEST_ASSERT_EQUAL_INT(0, viaWire(f, buf, d));
    TEST_ASSERT_TRUE(mc4FromMc5(d, env(g_m), out, sizeof out, info) > 0);
}

static void test_over_the_size_limit_is_dropped_and_exact_buffers_work(void)
{
    // 195 byte text, 15 relays with long names: the path alone passes (119), the frame does not
    std::vector<std::string> calls = {"DK5EN-1"};
    for (int i = 0; i < 15; i++)
        calls.push_back(std::string("QA") + (char)('A' + i) + "BCD-" + std::to_string(i + 10));
    matrixReset(calls);
    uint8_t out[255];
    Mc4Info info;
    Mc5Frame f = textFrame();
    f.destKind = MC5_TO_SERVICE;
    strcpy(f.destName, "ABCDEFGHIJ-12");
    std::string t(195, 'x');
    f.text = (const uint8_t *)t.data();
    f.textLen = 195;
    f.relayCount = 6;
    for (int i = 0; i < 6; i++)
    {
        char base[10];
        uint8_t ss;
        mc5CallParse(calls[1 + i].c_str(), base, ss);
        f.relay[i] = mc5CallHash(base, ss, 0);
    }
    Bytes buf;
    Mc5Frame d;
    TEST_ASSERT_EQUAL_INT(0, viaWire(f, buf, d));
    TEST_ASSERT_EQUAL_INT(-MC4_DROP_LONG, mc4FromMc5(d, env(g_m), out, sizeof out, info));
    // without relays the same text fits; exact size works, one byte less is a refusal
    d.relayCount = 0;
    d.targeted = false;
    int r = mc4FromMc5(d, env(g_m), out, sizeof out, info);
    TEST_ASSERT_TRUE(r > 0);
    Exact e(out, (size_t)r);
    uint8_t *ex = (uint8_t *)malloc((size_t)r);
    TEST_ASSERT_EQUAL_INT(r, mc4FromMc5(d, env(g_m), ex, (size_t)r, info));
    TEST_ASSERT_EQUAL_MEMORY(out, ex, (size_t)r);
    TEST_ASSERT_EQUAL_INT(-MC4_DROP_LONG, mc4FromMc5(d, env(g_m), ex, (size_t)r - 1, info));
    free(ex);
    // too long path: 15 relays of 9 characters + SSID
    std::vector<std::string> longs = {"DK5EN-1"};
    for (int i = 0; i < 15; i++)
        longs.push_back(std::string("ABCD") + (char)('A' + i) + "-99");
    matrixReset(longs);
    Mc5Frame g = textFrame();
    g.relayCount = 15;
    for (int i = 0; i < 15; i++)
    {
        char base[10];
        uint8_t ss;
        TEST_ASSERT_TRUE(mc5CallParse(longs[1 + i].c_str(), base, ss));
        g.relay[i] = mc5CallHash(base, ss, 0);
    }
    TEST_ASSERT_EQUAL_INT(0, viaWire(g, buf, d));
    TEST_ASSERT_EQUAL_INT(-MC4_DROP_PATH, mc4FromMc5(d, env(g_m), out, sizeof out, info));
}

static void test_sender_and_destination_without_a_meshcom4_form(void)
{
    matrixReset();
    uint8_t out[255];
    Mc4Info info;
    Mc5Frame f = textFrame();
    strcpy(f.call, "D");
    Bytes buf;
    Mc5Frame d;
    TEST_ASSERT_EQUAL_INT(0, viaWire(f, buf, d));
    TEST_ASSERT_EQUAL_INT(-MC4_DROP_SENDER, mc4FromMc5(d, env(g_m), out, sizeof out, info));
    f = textFrame();
    f.destKind = MC5_TO_TAG;
    strcpy(f.destName, "TESTING");
    TEST_ASSERT_EQUAL_INT(0, viaWire(f, buf, d));
    TEST_ASSERT_EQUAL_INT(-MC4_DROP_DEST, mc4FromMc5(d, env(g_m), out, sizeof out, info));
    TEST_ASSERT_EQUAL_STRING("dest", mc4DropName(-MC4_DROP_DEST));
    TEST_ASSERT_EQUAL_STRING("?", mc4DropName(0));
    TEST_ASSERT_EQUAL_STRING("?", mc4DropName(MC4_DROP_COUNT));
    for (int i = 1; i < MC4_DROP_COUNT; i++)
        for (int j = i + 1; j < MC4_DROP_COUNT; j++)
            TEST_ASSERT_TRUE(strcmp(mc4DropName(i), mc4DropName(j)) != 0);
}

static void test_types_16_to_31_are_routed_apart_and_never_rebuilt(void)
{
    matrixReset();
    uint8_t out[255];
    Mc4Info info;
    for (uint8_t t = MC5_EXT_FIRST; t < 32; t++)
    {
        if (t == MC5_RM)
            continue; // delivered, see test_remote_management_*
        Mc5Frame f = textFrame();
        f.type = t;
        uint8_t body[3] = {1, 2, 3};
        f.text = body;
        f.textLen = 3;
        Bytes buf;
        Mc5Frame d;
        TEST_ASSERT_EQUAL_INT(0, viaWire(f, buf, d));
        TEST_ASSERT_EQUAL_UINT8(t, d.type);
        TEST_ASSERT_EQUAL_INT(MC5_ROUTE_EXTENSION, mc5RouteDecide(d));
        TEST_ASSERT_EQUAL_INT(-MC4_DROP_TYPE, mc4FromMc5(d, env(g_m), out, sizeof out, info));
    }
    // types 0..5: delivered; a targeted frame has its own result (its hashes are the relays still ahead: MC5-ROUTE-01)
    Mc5Frame f = textFrame();
    f.targeted = true;
    f.relayCount = 1;
    f.hop = 1;
    f.relay[0] = 0x1234;
    TEST_ASSERT_EQUAL_INT(MC5_ROUTE_TARGETED, mc5RouteDecide(f));
    f.type = MC5_POS;
    TEST_ASSERT_EQUAL_INT(MC5_ROUTE_TARGETED, mc5RouteDecide(f));
    TEST_ASSERT_EQUAL_INT(MC5_ROUTE_DELIVER, mc5RouteDecide(textFrame()));
    // a type 16..31 frame stays an extension, targeted or not; type 24 is delivered (a targeted one still waits for MC5-ROUTE-01)
    f.type = MC5_EXT_FIRST;
    TEST_ASSERT_EQUAL_INT(MC5_ROUTE_EXTENSION, mc5RouteDecide(f));
    f.type = MC5_RM;
    TEST_ASSERT_EQUAL_INT(MC5_ROUTE_TARGETED, mc5RouteDecide(f));
    f.targeted = false;
    f.relayCount = 0;
    f.hop = 0;
    TEST_ASSERT_EQUAL_INT(MC5_ROUTE_DELIVER, mc5RouteDecide(f));
    f.type = 25;
    TEST_ASSERT_EQUAL_INT(MC5_ROUTE_EXTENSION, mc5RouteDecide(f));
}

// ---- flags, ACK request, text ACK, HEY, HN, position --------------------------------------------------------------------

static void test_flags_come_from_the_frame_not_from_this_node(void)
{
    matrixReset();
    for (int bits = 0; bits < 16; bits++)
    {
        Mc5Frame f = textFrame();
        f.server = bits & 1;
        f.track = bits & 2;
        f.offline = bits & 4;
        f.mesh = bits & 8;
        f.hop = (uint8_t)(bits & 7);
        Bytes buf;
        Mc5Frame d;
        TEST_ASSERT_EQUAL_INT(0, viaWire(f, buf, d));
        uint8_t out[255];
        Mc4Info info;
        int r = mc4FromMc5(d, env(g_m), out, sizeof out, info);
        TEST_ASSERT_TRUE(r > 0);
        struct aprsMessage a;
        TEST_ASSERT_TRUE(dec(out, (size_t)r, a) != 0);
        TEST_ASSERT_EQUAL(f.server, a.msg_server);
        TEST_ASSERT_EQUAL(f.track, a.msg_track);
        TEST_ASSERT_EQUAL(f.offline, a.msg_app_offline);
        TEST_ASSERT_EQUAL(f.mesh, a.msg_mesh);
        TEST_ASSERT_EQUAL_UINT8(f.hop, a.max_hop);
        TEST_ASSERT_EQUAL_UINT32(0x2A3B0045, a.msg_id);
    }
}

static void test_ack_request_and_text_ack(void)
{
    matrixReset();
    uint8_t out[255];
    Mc4Info info;
    struct aprsMessage a;
    Mc5Frame f = textFrame();
    f.destKind = MC5_TO_CALL;
    strcpy(f.destName, "DK5EN");
    f.destSsid = 14;
    f.ackRequest = true;
    f.id = 0x00000045 | 0x2A3B0000;
    const uint8_t txt[] = {'h', 'e', 'l', 'l', 'o', 0xC3, 0xA4};   // umlaut
    f.text = txt;
    f.textLen = sizeof txt;
    Bytes buf;
    Mc5Frame d;
    TEST_ASSERT_EQUAL_INT(0, viaWire(f, buf, d));
    int r = mc4FromMc5(d, env(g_m), out, sizeof out, info);
    TEST_ASSERT_TRUE(r > 0 && dec(out, (size_t)r, a) != 0);
    TEST_ASSERT_EQUAL_STRING("DK5EN-14", a.msg_destination_call);
    TEST_ASSERT_EQUAL_STRING("hello\xC3\xA4{069", a.msg_payload);   // "{" and the counter 0x45 = 69 with three digits
    // text ACK: "<dest padded to 9>:ack123", and rej
    for (int rej = 0; rej < 2; rej++)
    {
        Mc5Frame g = textFrame();
        g.type = MC5_TEXT_ACK;
        g.destKind = MC5_TO_CALL;
        strcpy(g.destName, "DK5EN");
        g.destSsid = 1;
        g.rej = rej;
        g.ackNo = 45;
        TEST_ASSERT_EQUAL_INT(0, viaWire(g, buf, d));
        r = mc4FromMc5(d, env(g_m), out, sizeof out, info);
        TEST_ASSERT_TRUE(r > 0 && dec(out, (size_t)r, a) != 0);
        TEST_ASSERT_EQUAL_STRING(rej ? "DK5EN-1  :rej045" : "DK5EN-1  :ack045", a.msg_payload);
        TEST_ASSERT_EQUAL_STRING("DK5EN-1", a.msg_destination_call);
    }
}

static void test_type_ack_of_every_golden_ack_matches_the_original_payload(void)
{
    load();
    int n = 0;
    for (size_t i = 0; i < g_pairs.size(); i++)
    {
        const Pair &p = g_pairs[i];
        struct aprsMessage a;
        if (!p.ok || p.mc4[0] != ':' || dec(p.mc4.data(), p.mc4.size(), a) == 0)
            continue;
        uint8_t m5[255];
        Exact x(p.mc4.data(), p.mc4.size());
        int n5 = mc5FromMc4(x.p, x.n, true, m5, sizeof m5);
        if (n5 <= 0 || m5[0] != (0x80 | MC5_TEXT_ACK))
            continue;
        n++;
        uint8_t out[255];
        Mc4Info info;
        int r = roundTrip(p.mc4, true, out, info);
        TEST_ASSERT_TRUE(r > 0);
        std::string d = compareFrames(p.mc4, out, (size_t)r, true, true);
        if (!d.empty() && d != "~")
            failAt(p.line, "text ack", d);
    }
    TEST_ASSERT_TRUE(n >= 4);
}

static void test_position_tags_and_symbols(void)
{
    matrixReset();
    uint8_t out[255];
    Mc4Info info;
    struct aprsMessage a;
    Mc5Frame f;
    memset(&f, 0, sizeof f);
    f.type = MC5_POS;
    strcpy(f.call, "DK5EN");
    f.ssid = 1;
    f.id = 0x12345678;
    f.lat = 50 * 6000 + 25 * 100 + 12;   // 5025.12N
    f.lon = -(11 * 6000 + 7 * 100 + 34); // 01107.34W
    f.symTable = '/';
    f.symbol = '#';
    const char com[] = "hi";
    const char nam[] = "Berg";
    f.comment = (const uint8_t *)com;
    f.commentLen = 2;
    f.name = (const uint8_t *)nam;
    f.nameLen = 4;
    f.present = 1u << MC5_F_BATT | 1u << MC5_F_ALT | 1u << MC5_F_NCNT | 1u << MC5_F_TEMP | 1u << MC5_F_VBUS | 1u << MC5_F_GROUPS | 1u << MC5_F_VER | 1u << MC5_F_DIN | 1u << MC5_F_UV;
    f.val[MC5_F_BATT] = 87;
    f.val[MC5_F_ALT] = 512;
    f.val[MC5_F_NCNT] = 3;
    f.val[MC5_F_TEMP] = -5;     // -0.5
    f.val[MC5_F_VBUS] = 1205;   // 12.05
    f.val[MC5_F_GROUPS] = 2;
    f.group[0] = 262;
    f.group[1] = 9999;
    f.val[MC5_F_VER] = 3;
    f.val[MC5_F_DIN] = 0xA5;
    f.val[MC5_F_UV] = 37;
    Bytes buf;
    Mc5Frame d;
    TEST_ASSERT_EQUAL_INT(0, viaWire(f, buf, d));
    int r = mc4FromMc5(d, env(g_m), out, sizeof out, info);
    TEST_ASSERT_TRUE(r > 0 && dec(out, (size_t)r, a) != 0);
    TEST_ASSERT_EQUAL_STRING("5025.12N/01107.34W#hi#Berg/B=087/A=000512/N3/T=-0.5/R=262;9999;/V=5/U=12.05/D=10100101/S=3.7", a.msg_payload);
    TEST_ASSERT_EQUAL_STRING("*", a.msg_destination_call);
    // converting the rebuilt frame back gives the frame we started with
    uint8_t m5[255];
    Exact x(out, (size_t)r);
    int n5 = mc5FromMc4(x.p, x.n, false, m5, sizeof m5);
    TEST_ASSERT_EQUAL_INT((int)buf.size(), n5);
    TEST_ASSERT_EQUAL_MEMORY(buf.data(), m5, buf.size());
    // southern latitude, negative altitude, no comment, no name, another symbol
    f.lat = -(33 * 6000 + 5 * 100 + 9);
    f.lon = 151 * 6000 + 1;
    f.symTable = 'S';
    f.symbol = '>';
    f.commentLen = 0;
    f.nameLen = 0;
    f.present = 1u << MC5_F_ALT | 1u << MC5_F_Y | 1u << MC5_F_PALT;
    f.val[MC5_F_ALT] = -12;
    f.val[MC5_F_PALT] = 640;
    TEST_ASSERT_EQUAL_INT(0, viaWire(f, buf, d));
    r = mc4FromMc5(d, env(g_m), out, sizeof out, info);
    TEST_ASSERT_TRUE(r > 0 && dec(out, (size_t)r, a) != 0);
    TEST_ASSERT_EQUAL_STRING("3305.09SS15100.01E>/A=-00012/F=640/Y=1", a.msg_payload);
    // a NUL byte in comment or name
    const char bad[] = {'a', 0, 'b'};
    f.comment = (const uint8_t *)bad;
    f.commentLen = 3;
    TEST_ASSERT_EQUAL_INT(0, viaWire(f, buf, d));
    TEST_ASSERT_EQUAL_INT(-MC4_DROP_NUL, mc4FromMc5(d, env(g_m), out, sizeof out, info));
}

static void test_hey_and_hn(void)
{
    uint8_t out[255];
    Mc4Info info;
    struct aprsMessage a;
    // HEY: hardware and firmware from the frame, even when the matrix says something else
    matrixReset({"DK5EN-1"});
    rowAdd(*g_m, 1, "DK5EN-1", 9, 40, 'b');
    Mc5Frame f;
    memset(&f, 0, sizeof f);
    f.type = MC5_HEY;
    strcpy(f.call, "DK5EN");
    f.ssid = 1;
    f.id = 0x2A3B0001;
    f.gateway = true;
    f.hw = 43;
    f.fw = 41;
    f.fwSub = 'a';
    f.ncntKnown = true;
    f.ncnt = 5;
    f.reportCount = 2;
    f.report[0] = {true, 3, 95, 7};
    f.report[1] = {false, 0, 101, -12};
    Bytes buf;
    Mc5Frame d;
    TEST_ASSERT_EQUAL_INT(0, viaWire(f, buf, d));
    int r = mc4FromMc5(d, env(g_m), out, sizeof out, info);
    TEST_ASSERT_TRUE(r > 0 && dec(out, (size_t)r, a) != 0);
    TEST_ASSERT_EQUAL_STRING("R5;3,95,7;101,-12;", a.msg_payload);
    TEST_ASSERT_EQUAL_STRING("HG", a.msg_destination_call);
    TEST_ASSERT_EQUAL_UINT8(43, a.msg_source_hw);
    TEST_ASSERT_EQUAL_UINT8(41, a.msg_source_fw_version);
    TEST_ASSERT_EQUAL_CHAR('a', a.msg_source_fw_sub_version);
    TEST_ASSERT_EQUAL_UINT8(0xAB, a.msg_last_hw);   // the HEY's own hardware | 0x80
    // HN: heard stations by hash; unknown and colliding entries are left out and the report says it is cut
    std::string x1, x2;
    TEST_ASSERT_TRUE(findCollision(x1, x2));
    x1 += "-1";
    x2 += "-1";
    matrixReset({"DK5EN-1", "DL0AAA-1", x1, x2, "DL0BBB-4"});
    Mc5Frame h;
    memset(&h, 0, sizeof h);
    h.type = MC5_HN;
    strcpy(h.call, "DK5EN");
    h.ssid = 1;
    h.id = 0x2A3B0002;
    h.ncnt = 9;
    const char *heard[] = {"DL0AAA-1", "DL0ZZZ-1", x1.c_str(), "DL0BBB-4"};
    h.heardCount = 4;
    for (int i = 0; i < 4; i++)
    {
        char base[10];
        uint8_t ss;
        TEST_ASSERT_TRUE(mc5CallParse(heard[i], base, ss));
        h.heard[i].hash = mc5CallHash(base, ss, 0);
        h.heard[i].snr = (int8_t)(-3 * i);
        h.heard[i].collision = i == 2;
    }
    TEST_ASSERT_EQUAL_INT(0, viaWire(h, buf, d));
    r = mc4FromMc5(d, env(g_m), out, sizeof out, info);
    TEST_ASSERT_TRUE(r > 0 && dec(out, (size_t)r, a) != 0);
    TEST_ASSERT_EQUAL_STRING("R9;N2+;DL0AAA-1,0;DL0BBB-4,-9;", a.msg_payload);
    TEST_ASSERT_EQUAL_STRING("HN", a.msg_destination_call);
    TEST_ASSERT_EQUAL_UINT8(2, info.hnDropped);
    TEST_ASSERT_EQUAL_UINT8(0, info.unknownRelays);
    TEST_ASSERT_EQUAL_UINT8(0, a.max_hop);
    TEST_ASSERT_EQUAL_STRING("DK5EN-1", a.msg_source_path);
    // all entries known: no '+'; and the report converts back to the MeshCom 5 frame we started with
    h.heardCount = 2;
    h.heard[1] = h.heard[3];
    h.heard[1].collision = false;
    TEST_ASSERT_EQUAL_INT(0, viaWire(h, buf, d));
    r = mc4FromMc5(d, env(g_m), out, sizeof out, info);
    TEST_ASSERT_TRUE(r > 0 && dec(out, (size_t)r, a) != 0);
    TEST_ASSERT_EQUAL_STRING("R9;N2;DL0AAA-1,0;DL0BBB-4,-9;", a.msg_payload);
    TEST_ASSERT_EQUAL_UINT8(0, info.hnDropped);
}

// ---- hostile input -----------------------------------------------------------------------------------------------------------------

struct FuzzStat
{
    unsigned decoded = 0, rebuilt = 0, rebuiltDecodes = 0, dropped[MC4_DROP_COUNT] = {0}, ext = 0;
};

static void fuzzOne(const uint8_t *b, size_t n, FuzzStat &st)
{
    Exact x(b, n);
    Mc5Frame f;
    if (mc5Decode(x.p, x.n, f) != 0)
        return;
    st.decoded++;
    if (mc5RouteDecide(f) == MC5_ROUTE_EXTENSION)
    {
        st.ext++;
        return;
    }
    // exactly sized output buffers of random size: the writer must stop at the end
    uint8_t out[300];
    memset(out, 0xEE, sizeof out);
    Mc4Info info;
    int r = mc4FromMc5(f, env(g_m), out, 255, info);
    if (r < 0)
    {
        TEST_ASSERT_TRUE(-r < MC4_DROP_COUNT);
        st.dropped[-r]++;
        return;
    }
    TEST_ASSERT_TRUE(r > 0 && r <= MC4_FRAME_MAX);
    for (size_t i = 255; i < sizeof out; i++)
        TEST_ASSERT_EQUAL_HEX8(0xEE, out[i]);
    st.rebuilt++;
    struct aprsMessage a;
    const uint16_t dt = dec(out, (size_t)r, a);
    if (dt != 0)
    {
        st.rebuiltDecodes++;
        if (dt != 0x41)
            TEST_ASSERT_EQUAL_UINT32(f.id, a.msg_id);
    }
    // exact and one byte short
    uint8_t *ex = (uint8_t *)malloc((size_t)r);
    TEST_ASSERT_EQUAL_INT(r, mc4FromMc5(f, env(g_m), ex, (size_t)r, info));
    TEST_ASSERT_EQUAL_MEMORY(out, ex, (size_t)r);
    free(ex);
    ex = (uint8_t *)malloc((size_t)r - 1 ? (size_t)r - 1 : 1);
    TEST_ASSERT_TRUE(mc4FromMc5(f, env(g_m), ex, (size_t)r - 1, info) < 0);
    free(ex);
}

// ---- priority marker and text part prefix ------------------------------------------------------------------------------------

// The MeshCom 4 payload of a text frame rebuilt from f (as decodeAPRS() reads it), or the negative drop reason.
static int payloadOf(const Mc5Frame &f, std::string &pay, int *len = nullptr)
{
    uint8_t out[255];
    Mc4Info info;
    Bytes buf;
    Mc5Frame d;
    TEST_ASSERT_EQUAL_INT(0, viaWire(f, buf, d));
    const int r = mc4FromMc5(d, env(g_m), out, sizeof out, info);
    if (len)
        *len = r;
    if (r <= 0)
        return r;
    struct aprsMessage a;
    TEST_ASSERT_TRUE(dec(out, (size_t)r, a) != 0);
    pay = a.msg_payload;
    return r;
}

static Mc5Frame partFrame(uint8_t prio, uint8_t part, uint8_t total, const char *t)
{
    Mc5Frame f = textFrame();
    f.type = part ? MC5_TEXT_PART : MC5_TEXT;
    f.prio = prio;
    f.part = part;
    f.total = total;
    f.text = (const uint8_t *)t;
    f.textLen = (uint8_t)strlen(t);
    return f;
}

static void test_priority_and_part_prefix_come_back_in_order(void)
{
    matrixReset();
    std::string p;
    TEST_ASSERT_TRUE(payloadOf(partFrame(0, 0, 0, "hi"), p) > 0);
    TEST_ASSERT_EQUAL_STRING("hi", p.c_str());
    TEST_ASSERT_TRUE(payloadOf(partFrame(1, 0, 0, "hi"), p) > 0);
    TEST_ASSERT_EQUAL_STRING("[EMCOM] hi", p.c_str());
    TEST_ASSERT_TRUE(payloadOf(partFrame(2, 0, 0, "hi"), p) > 0);
    TEST_ASSERT_EQUAL_STRING("[EMCOM!] hi", p.c_str());
    TEST_ASSERT_TRUE(payloadOf(partFrame(3, 0, 0, "hi"), p) > 0); // reserved: no marker, relayed as received
    TEST_ASSERT_EQUAL_STRING("hi", p.c_str());
    TEST_ASSERT_TRUE(payloadOf(partFrame(0, 2, 3, "hi"), p) > 0);
    TEST_ASSERT_EQUAL_STRING("(2/3) hi", p.c_str());
    TEST_ASSERT_TRUE(payloadOf(partFrame(1, 1, 2, "hi"), p) > 0);
    TEST_ASSERT_EQUAL_STRING("[EMCOM] (1/2) hi", p.c_str());
    TEST_ASSERT_TRUE(payloadOf(partFrame(2, 16, 16, "hi"), p) > 0);
    TEST_ASSERT_EQUAL_STRING("[EMCOM!] (16/16) hi", p.c_str());
    TEST_ASSERT_TRUE(payloadOf(partFrame(3, 16, 16, "hi"), p) > 0);
    TEST_ASSERT_EQUAL_STRING("(16/16) hi", p.c_str());
    // a text that starts with a marker itself is not touched: one more marker in front
    TEST_ASSERT_TRUE(payloadOf(partFrame(1, 0, 0, "[EMCOM] hi"), p) > 0);
    TEST_ASSERT_EQUAL_STRING("[EMCOM] [EMCOM] hi", p.c_str());
    // a native type 0 frame with priority 0 and a text that starts with "(2/3) " gives the same MeshCom 4 text as the part
    std::string q;
    TEST_ASSERT_TRUE(payloadOf(partFrame(0, 0, 0, "(2/3) hi"), q) > 0);
    TEST_ASSERT_TRUE(payloadOf(partFrame(0, 2, 3, "hi"), p) > 0);
    TEST_ASSERT_EQUAL_STRING(p.c_str(), q.c_str());
    // ACK request: the tail stays behind the text, after the prefix
    Mc5Frame f = partFrame(2, 2, 3, "dm");
    f.destKind = MC5_TO_CALL;
    strcpy(f.destName, "DK5EN");
    f.destSsid = 14;
    f.ackRequest = true;
    TEST_ASSERT_TRUE(payloadOf(f, p) > 0);
    TEST_ASSERT_EQUAL_STRING("[EMCOM!] (2/3) dm{069", p.c_str());
    // compressed text kind: the prefix is not part of the compressed text
    uint8_t zip[MC5_TEXT_MAX];
    const size_t zn = mc5TextPack((const uint8_t *)"hello group", 11, zip, sizeof zip);
    TEST_ASSERT_TRUE(zn > 0);
    f = partFrame(1, 1, 2, "");
    f.text = zip;
    f.textLen = (uint8_t)zn;
    f.textKind = MC5_TXT_TABLE1;
    TEST_ASSERT_TRUE(payloadOf(f, p) > 0);
    TEST_ASSERT_EQUAL_STRING("[EMCOM] (1/2) hello group", p.c_str());
}

static void test_other_types_drop_priority_and_further_values(void)
{
    matrixReset();
    uint8_t out[255], ref[255];
    Mc4Info info;
    Mc5Frame f;
    memset(&f, 0, sizeof f);
    f.type = MC5_POS;
    strcpy(f.call, "DK5EN");
    f.ssid = 1;
    f.id = 0x2A3B0045;
    f.lat = 48 * 6000 + 2535;
    f.lon = 11 * 6000 + 4719;
    f.symTable = '/';
    f.symbol = '-';
    Bytes buf;
    Mc5Frame d, e;
    TEST_ASSERT_EQUAL_INT(0, viaWire(f, buf, d));
    const int a = mc4FromMc5(d, env(g_m), ref, sizeof ref, info);
    TEST_ASSERT_TRUE(a > 0);
    f.prio = 2;
    f.extraCount = 1;
    f.extra[0].no = MC5_X_WIND;
    f.extra[0].val = 12;
    Bytes buf2;
    TEST_ASSERT_EQUAL_INT(0, viaWire(f, buf2, e));
    TEST_ASSERT_EQUAL_INT(2, e.prio);
    TEST_ASSERT_EQUAL_INT(a, mc4FromMc5(e, env(g_m), out, sizeof out, info));
    TEST_ASSERT_EQUAL_MEMORY(ref, out, (size_t)a);
    // text ACK and HN too
    f = textFrame();
    f.type = MC5_TEXT_ACK;
    f.destKind = MC5_TO_CALL;
    strcpy(f.destName, "DK5EN");
    f.destSsid = 1;
    f.ackNo = 45;
    TEST_ASSERT_EQUAL_INT(0, viaWire(f, buf, d));
    const int b = mc4FromMc5(d, env(g_m), ref, sizeof ref, info);
    f.prio = 1;
    TEST_ASSERT_EQUAL_INT(0, viaWire(f, buf2, e));
    TEST_ASSERT_EQUAL_INT(b, mc4FromMc5(e, env(g_m), out, sizeof out, info));
    TEST_ASSERT_EQUAL_MEMORY(ref, out, (size_t)b);
}

static void test_prefix_that_does_not_fit_is_dropped_never_cut(void)
{
    matrixReset();
    std::string t(195, 'x'), p;
    int r = 0;
    // short path: 195 bytes of text and the longest prefix fit (254 bytes)
    Mc5Frame f = partFrame(2, 16, 16, t.c_str());
    f.destKind = MC5_TO_CALL;
    strcpy(f.destName, "DK5EN");
    f.destSsid = 14;
    f.ackRequest = true;
    TEST_ASSERT_TRUE(payloadOf(f, p, &r) > 0);
    TEST_ASSERT_EQUAL_STRING(("[EMCOM!] (16/16) " + t + "{069").c_str(), p.c_str());
    // a path of known relays: some length passes without the prefix and tips over with it; then the frame is dropped, not shortened
    std::vector<std::string> calls = {"DK5EN-1"};
    for (int i = 0; i < 15; i++)
        calls.push_back(std::string("QA") + (char)('A' + i) + "BCD-" + std::to_string(i + 10));
    matrixReset(calls);
    Mc4Info info;
    uint8_t out[MC4_FRAME_MAX];
    bool tipped = false;
    for (uint8_t k = 1; k <= 15 && !tipped; k++)
    {
        Mc5Frame g = partFrame(0, 0, 0, t.c_str()), h = partFrame(2, 16, 16, t.c_str());
        g.relayCount = h.relayCount = k;
        for (uint8_t i = 0; i < k; i++)
        {
            char base[10];
            uint8_t ss;
            mc5CallParse(calls[1 + i].c_str(), base, ss);
            g.relay[i] = h.relay[i] = mc5CallHash(base, ss, 0);
        }
        const int plain = mc4FromMc5(g, env(g_m), out, sizeof out, info);
        const int full = mc4FromMc5(h, env(g_m), out, sizeof out, info);
        TEST_ASSERT_TRUE(plain == -MC4_DROP_LONG || plain > 0);
        if (plain > 0 && full == -MC4_DROP_LONG)
            tipped = true;
        TEST_ASSERT_TRUE(full == -MC4_DROP_LONG || full > plain); // never shorter than the text without the prefix
    }
    TEST_ASSERT_TRUE(tipped);
    // output buffers that are too small refuse and never cut
    Mc5Frame h = partFrame(2, 16, 16, t.c_str());
    const int need = mc4FromMc5(h, env(g_m), out, sizeof out, info);
    TEST_ASSERT_TRUE(need > 200);
    for (int cap = 0; cap < need; cap++)
        TEST_ASSERT_EQUAL_INT(-MC4_DROP_LONG, mc4FromMc5(h, env(g_m), out, (size_t)cap, info));
    TEST_ASSERT_EQUAL_INT(need, mc4FromMc5(h, env(g_m), out, (size_t)need, info));
}

static void test_part_frame_a_decoder_cannot_deliver_is_refused(void)
{
    matrixReset();
    uint8_t out[255];
    Mc4Info info;
    Mc5Frame f = partFrame(0, 2, 3, "x");
    TEST_ASSERT_TRUE(mc4FromMc5(f, env(g_m), out, sizeof out, info) > 0);
    f.total = 1;
    TEST_ASSERT_EQUAL_INT(-MC4_DROP_TYPE, mc4FromMc5(f, env(g_m), out, sizeof out, info));
    f.total = 17;
    TEST_ASSERT_EQUAL_INT(-MC4_DROP_TYPE, mc4FromMc5(f, env(g_m), out, sizeof out, info));
    f = partFrame(0, 4, 3, "x");
    TEST_ASSERT_EQUAL_INT(-MC4_DROP_TYPE, mc4FromMc5(f, env(g_m), out, sizeof out, info));
    f = partFrame(0, 0, 3, "x");
    f.type = MC5_TEXT_PART;
    TEST_ASSERT_EQUAL_INT(-MC4_DROP_TYPE, mc4FromMc5(f, env(g_m), out, sizeof out, info));
    f = partFrame(0, 2, 3, "");
    TEST_ASSERT_EQUAL_INT(-MC4_DROP_TYPE, mc4FromMc5(f, env(g_m), out, sizeof out, info));
    f = partFrame(0, 2, 3, "x");
    f.id = 0x2A3B03E8; // counter 1000
    TEST_ASSERT_EQUAL_INT(-MC4_DROP_TYPE, mc4FromMc5(f, env(g_m), out, sizeof out, info));
    f.type = 7;
    TEST_ASSERT_EQUAL_INT(-MC4_DROP_TYPE, mc4FromMc5(f, env(g_m), out, sizeof out, info));
}

// MeshCom 4 -> 5 -> 4 of the prefix forms, text frames only: byte for byte the same, on both paths
static void test_prefix_round_trip_is_byte_identical(void)
{
    matrixReset();
    static const char *const pays[] = {"[EMCOM] a", "[EMCOM!] a", "(2/3) a", "[EMCOM!] (16/16) a", "[EMCOM] (1/2) ", "(1/1) a", "[EMCOM] [EMCOM] a",
                                       "(1/3) (1/3) a", "(1/3) [EMCOM] a", "[EMCOM]  a", "(1/3)  a", "[EMCOM!]", "[emcom] a"};
    static const char *const dsts[] = {"9999", "*", "DK5EN-14"};
    for (const char *dst : dsts)
        for (const char *pay : pays)
            for (int ack = 0; ack < 2; ack++)
                for (int c = 0; c < 2; c++)
                {
                    std::string pl = std::string(pay) + (ack ? "{069" : "");
                    const RealMsg m = {':', 0x2A3B0045, 4, false, false, true, 43, 8, 40, 0xAB, 'a', "DK5EN-1", dst, pl.c_str()};
                    uint8_t fr[REAL_FRAME_MAX], out[255];
                    const size_t len = realEncode(m, fr, sizeof fr);
                    TEST_ASSERT_TRUE(len > 0);
                    Bytes b(fr, fr + len);
                    Mc4Info info;
                    const int r = roundTrip(b, c != 0, out, info);
                    TEST_ASSERT_TRUE_MESSAGE(r > 0, pl.c_str());
                    struct aprsMessage a;
                    TEST_ASSERT_TRUE(dec(out, (size_t)r, a) != 0);
                    // an ACK request is only taken for a personal destination; elsewhere "{069" is text and travels as such
                    TEST_ASSERT_EQUAL_STRING_MESSAGE(pl.c_str(), a.msg_payload, pl.c_str());
                    TEST_ASSERT_EQUAL_UINT32(0x2A3B0045, a.msg_id);
                }
}

// ---- remote management, type 24 -----------------------------------------------------------------------------------------

static Mc5Frame rmFrame(uint8_t cmd, uint32_t ctr, const char *args, bool reply = false, uint8_t res = 0)
{
    Mc5Frame f = textFrame();
    f.type = MC5_RM;
    f.destKind = MC5_TO_CALL;
    strcpy(f.destName, "DK5EN");
    f.destSsid = 90;
    f.rmReply = reply;
    f.rmCmd = cmd;
    f.rmResult = res;
    f.rmCtr = ctr;
    for (int i = 0; i < 8; i++)
        f.rmTag[i] = (uint8_t)(0x10 * i + 0x0F - i);
    f.text = (const uint8_t *)args;
    f.textLen = (uint8_t)strlen(args);
    return f;
}

static const char *const RM_TAG_HEX = "0f1e2d3c4b5a6978";

// payload of the rebuilt frame, "" when it is refused
static std::string rebuilt(const Mc5Frame &f, int *drop = nullptr)
{
    uint8_t out[255];
    Mc4Info info;
    int r = mc4FromMc5(f, env(g_m), out, sizeof out, info);
    if (drop)
        *drop = r;
    if (r <= 0)
        return "";
    struct aprsMessage a;
    TEST_ASSERT_TRUE(dec(out, (size_t)r, a) != 0);
    TEST_ASSERT_EQUAL_STRING("DK5EN-90", a.msg_destination_call);
    TEST_ASSERT_EQUAL_UINT32(f.id, a.msg_id);
    TEST_ASSERT_EQUAL_UINT8(':', a.payload_type);
    return a.msg_payload;
}

static void test_remote_management_is_rebuilt_as_the_text(void)
{
    matrixReset();
    // every number of the list, bare and with arguments; the same text mc5FromMc4() read
    for (unsigned no = 1; no <= rmListCount(); no++)
    {
        const std::string name = rmListName((uint8_t)no);
        const uint32_t ctr = name == "sync" ? 0 : 1000 + no;
        Bytes b;
        Mc5Frame d;
        Mc5Frame f = rmFrame((uint8_t)no, ctr, "");
        TEST_ASSERT_EQUAL_INT(0, viaWire(f, b, d));
        TEST_ASSERT_EQUAL_INT(MC5_ROUTE_DELIVER, mc5RouteDecide(d));
        TEST_ASSERT_EQUAL_STRING((("RM1 " + std::to_string(ctr) + " ") + name + " " + RM_TAG_HEX).c_str(), rebuilt(d).c_str());
        f = rmFrame((uint8_t)no, ctr, "a2 on");
        TEST_ASSERT_EQUAL_INT(0, viaWire(f, b, d));
        TEST_ASSERT_EQUAL_STRING((("RM1 " + std::to_string(ctr) + " ") + name + " a2 on " + RM_TAG_HEX).c_str(), rebuilt(d).c_str());
    }
    TEST_ASSERT_EQUAL_STRING((std::string("RM1 4294967295 status ") + RM_TAG_HEX).c_str(), rebuilt(rmFrame(2, 4294967295u, "")).c_str());
    // replies: number 0 or a known number, result ok or err
    TEST_ASSERT_EQUAL_STRING((std::string("RM1 1 ok rebooting ") + RM_TAG_HEX).c_str(), rebuilt(rmFrame(0, 1, "rebooting", true)).c_str());
    TEST_ASSERT_EQUAL_STRING((std::string("RM1 44 err range ") + RM_TAG_HEX).c_str(), rebuilt(rmFrame(0, 44, "range", true, 1)).c_str());
    TEST_ASSERT_EQUAL_STRING((std::string("RM1 0 ok ctr=42 v=4.40a ") + RM_TAG_HEX).c_str(), rebuilt(rmFrame(5, 0, "ctr=42 v=4.40a", true)).c_str());
    const std::string longest(105, 'x');
    TEST_ASSERT_EQUAL_STRING(("RM1 7 ok " + longest + " " + RM_TAG_HEX).c_str(), rebuilt(rmFrame(0, 7, longest.c_str(), true)).c_str());
    TEST_ASSERT_EQUAL_STRING(("RM1 7 err " + longest + " " + RM_TAG_HEX).c_str(), rebuilt(rmFrame(0, 7, longest.c_str(), true, 1)).c_str());
    // the header priority has no MeshCom 4 form on this type: left out, no marker
    Mc5Frame p = rmFrame(1, 9, "");
    p.prio = 2;
    TEST_ASSERT_EQUAL_STRING((std::string("RM1 9 reboot ") + RM_TAG_HEX).c_str(), rebuilt(p).c_str());
    // the sender and the flags come from the frame
    uint8_t out[255];
    Mc4Info info;
    Mc5Frame q = rmFrame(1, 9, "");
    q.server = true;
    q.hop = 5;
    int r = mc4FromMc5(q, env(g_m), out, sizeof out, info);
    TEST_ASSERT_TRUE(r > 0);
    struct aprsMessage a;
    TEST_ASSERT_TRUE(dec(out, (size_t)r, a) != 0);
    TEST_ASSERT_TRUE(a.msg_server);
    TEST_ASSERT_EQUAL_UINT8(5, a.max_hop);
    TEST_ASSERT_EQUAL_STRING("DK5EN-1", a.msg_source_path);
}

static void test_remote_management_never_guesses(void)
{
    matrixReset();
    int d = 0;
    // numbers: 0 in a command, beyond the list, the kept 255; a reply may carry 0 or a number of the list
    for (int no : {0, 29, 30, 100, 254, 255})
    {
        TEST_ASSERT_EQUAL_STRING_MESSAGE("", rebuilt(rmFrame((uint8_t)no, 5, ""), &d).c_str(), "command number");
        TEST_ASSERT_EQUAL_INT(-MC4_DROP_RM, d);
        if (no)
        {
            TEST_ASSERT_EQUAL_STRING("", rebuilt(rmFrame((uint8_t)no, 5, "x", true), &d).c_str());
            TEST_ASSERT_EQUAL_INT(-MC4_DROP_RM, d);
        }
    }
    TEST_ASSERT_NOT_EQUAL(0, rebuilt(rmFrame(28, 5, "x", true)).size());
    // counter 0 only for sync
    TEST_ASSERT_EQUAL_STRING("", rebuilt(rmFrame(1, 0, ""), &d).c_str());
    TEST_ASSERT_EQUAL_INT(-MC4_DROP_RM, d);
    TEST_ASSERT_NOT_EQUAL(0, rebuilt(rmFrame(5, 0, "")).size());
    // result 1 or beyond in a command
    TEST_ASSERT_EQUAL_STRING("", rebuilt(rmFrame(1, 5, "", false, 1), &d).c_str());
    TEST_ASSERT_EQUAL_INT(-MC4_DROP_RM, d);
    TEST_ASSERT_EQUAL_STRING("", rebuilt(rmFrame(0, 5, "x", true, 2), &d).c_str());
    TEST_ASSERT_EQUAL_INT(-MC4_DROP_RM, d);
    TEST_ASSERT_EQUAL_STRING("", rebuilt(rmFrame(0, 5, "x", true, 3), &d).c_str());
    TEST_ASSERT_EQUAL_INT(-MC4_DROP_RM, d);
    // texts off the grammar
    const std::string a40(40, 'n'), r106(106, 'z');
    const char *bad[] = {" a", "a ", "a  b", "a\tb", "a\x7f", "a\x80", "\xc3\xa4"};
    for (const char *t : bad)
    {
        TEST_ASSERT_EQUAL_STRING_MESSAGE("", rebuilt(rmFrame(20, 5, t), &d).c_str(), t);
        TEST_ASSERT_EQUAL_INT(-MC4_DROP_RM, d);
        TEST_ASSERT_EQUAL_STRING_MESSAGE("", rebuilt(rmFrame(0, 5, t, true), &d).c_str(), t);
        TEST_ASSERT_EQUAL_INT(-MC4_DROP_RM, d);
    }
    TEST_ASSERT_EQUAL_STRING("", rebuilt(rmFrame(20, 5, a40.c_str()), &d).c_str());
    TEST_ASSERT_EQUAL_INT(-MC4_DROP_RM, d);
    TEST_ASSERT_EQUAL_STRING("", rebuilt(rmFrame(0, 5, r106.c_str(), true), &d).c_str());
    TEST_ASSERT_EQUAL_INT(-MC4_DROP_RM, d);
    TEST_ASSERT_EQUAL_STRING("", rebuilt(rmFrame(0, 5, "", true), &d).c_str()); // a reply without result text
    TEST_ASSERT_EQUAL_INT(-MC4_DROP_RM, d);
    // destination that is no station
    for (uint8_t k : {(uint8_t)MC5_TO_ALL, (uint8_t)MC5_TO_GROUP, (uint8_t)MC5_TO_TAG, (uint8_t)MC5_TO_SERVICE})
    {
        Mc5Frame f = rmFrame(1, 5, "");
        f.destKind = k;
        f.destGroup = 9999;
        strcpy(f.destName, "SERVICE-AB");
        uint8_t out[255];
        Mc4Info info;
        TEST_ASSERT_TRUE(mc4FromMc5(f, env(g_m), out, sizeof out, info) < 0);
    }
    // text kinds 2 and 3, coded text that does not decode
    Mc5Frame f = rmFrame(20, 5, "x");
    f.textKind = 2;
    rebuilt(f, &d);
    TEST_ASSERT_EQUAL_INT(-MC4_DROP_TEXT_KIND, d);
    f.textKind = 3;
    rebuilt(f, &d);
    TEST_ASSERT_EQUAL_INT(-MC4_DROP_TEXT_KIND, d);
    const uint8_t junk[] = {0xFF, 0xFF, 0xFF, 0xFF};
    f.textKind = 1;
    f.text = junk;
    f.textLen = 4;
    rebuilt(f, &d);
    TEST_ASSERT_TRUE(d < 0);
    // a NUL in the text
    const uint8_t nul[] = {'a', 0, 'b'};
    f = rmFrame(20, 5, "");
    f.text = nul;
    f.textLen = 3;
    rebuilt(f, &d);
    TEST_ASSERT_EQUAL_INT(-MC4_DROP_NUL, d);
    // an exactly sized output buffer works, one byte less is a refusal
    const std::string x105(105, 'x');
    f = rmFrame(0, 7, x105.c_str(), true);
    uint8_t out[255];
    Mc4Info info;
    int n = mc4FromMc5(f, env(g_m), out, sizeof out, info);
    TEST_ASSERT_TRUE(n > 0);
    Exact ex(out, (size_t)n);
    TEST_ASSERT_EQUAL_INT(n, mc4FromMc5(f, env(g_m), ex.p, ex.n, info));
    TEST_ASSERT_EQUAL_INT(-MC4_DROP_LONG, mc4FromMc5(f, env(g_m), ex.p, ex.n - 1, info));
}

static void test_hostile_input_every_length_random_and_bit_flipped(void)
{
    load();
    std::vector<std::string> calls = {"DK5EN-1", "DK5EN-14", "DL0AAA-1", "QA1ABC-9"};
    matrixReset(calls);
    rowAdd(*g_m, 1, "DK5EN-1", 9, 40, 'b');
    FuzzStat st;
    Rng rng = {0x4D43345F46524D35ULL};
    // random bytes of every length 0..255, a valid version and type byte in front
    for (size_t n = 0; n <= 255; n++)
        for (int rep = 0; rep < 40; rep++)
        {
            Bytes b(n);
            for (size_t i = 0; i < n; i++)
                b[i] = (uint8_t)rng.next();
            if (n)
                b[0] = (uint8_t)(0x80 | (rep % 8 == 7 ? 16 + rng.below(16) : rep % 8)); // types 0 to 6, and 16 to 31
            fuzzOne(b.data(), b.size(), st);
        }
    // valid frames, truncated at every length and with flipped bits
    unsigned valid = 0;
    for (size_t i = 0; i < g_pairs.size(); i++)
        for (int c = 0; c < 2; c++)
        {
            uint8_t m5[255];
            Exact x(g_pairs[i].mc4.data(), g_pairs[i].mc4.size());
            int n5 = mc5FromMc4(x.p, x.n, c != 0, m5, sizeof m5);
            if (n5 <= 0)
                continue;
            valid++;
            for (int n = 0; n <= n5; n++)
                fuzzOne(m5, (size_t)n, st);
            for (int it = 0; it < 80; it++)
            {
                Bytes b(m5, m5 + n5);
                uint32_t k = 1 + rng.below(3);
                for (uint32_t j = 0; j < k; j++)
                    b[rng.below((uint32_t)b.size())] ^= (uint8_t)(1u << rng.below(8));
                fuzzOne(b.data(), b.size(), st);
            }
        }
    printf("INFO fuzz: decoded %u, extension %u, rebuilt %u (decodeAPRS accepts %u), dropped:", st.decoded, st.ext, st.rebuilt, st.rebuiltDecodes);
    for (int i = 1; i < MC4_DROP_COUNT; i++)
        printf(" %s %u", mc4DropName(i), st.dropped[i]);
    printf("\n");
    TEST_ASSERT_TRUE(valid > 100);
    TEST_ASSERT_TRUE(st.rebuilt > 1000);
}

static void test_no_state_and_no_heap_between_calls(void)
{
    // the converter keeps nothing: the same frame twice gives the same bytes, with another frame in between
    matrixReset({"DK5EN-1", "DL0AAA-1"});
    Bytes f1 = text4("DK5EN-1,DL0AAA-1"), f2 = text4("DK5EN-1", 0x11110001, 2);
    uint8_t a[255], b[255], c[255];
    Mc4Info info;
    int ra = rebuild(f1, a, info, g_m);
    rebuild(f2, c, info, g_m);
    int rb = rebuild(f1, b, info, g_m);
    TEST_ASSERT_EQUAL_INT(ra, rb);
    TEST_ASSERT_EQUAL_MEMORY(a, b, (size_t)ra);
}

// ---- rework after review (wave 5): path gaps, ACK id, blocklist, destination --------------------------------------------------

static uint16_t h5(const char *call)
{
    char b[10];
    uint8_t ss;
    TEST_ASSERT_TRUE(mc5CallParse(call, b, ss));
    return mc5CallHash(b, ss, 0);
}

static int rebuildEnv(const Bytes &mc4, uint8_t *out, Mc4Info &info, const Mc4Env &e)
{
    uint8_t m5[255];
    Exact x(mc4.data(), mc4.size());
    int n5 = mc5FromMc4(x.p, x.n, false, m5, sizeof m5);
    TEST_ASSERT_TRUE(n5 > 0);
    Mc5Frame f;
    TEST_ASSERT_EQUAL_INT(0, mc5Decode(m5, (size_t)n5, f));
    return mc4FromMc5(f, e, out, 255, info);
}

// 1. a path with a relay left out is shorter than the real one: the caller must know, and which part of it is still right
static void test_unknown_relay_marks_the_path_edges_and_the_last_hop(void)
{
    uint8_t out[255];
    Mc4Info info;
    matrixReset({"DK5EN-1", "DL0AAA-1", "DL0CCC-3"});
    // every relay known, and no relay at all: the path is complete
    TEST_ASSERT_TRUE(rebuild(text4("DK5EN-1,DL0AAA-1,DL0CCC-3"), out, info, g_m) > 0);
    TEST_ASSERT_EQUAL_UINT8(0, mc4PathGap(info));
    TEST_ASSERT_FALSE(info.lastUnknown);
    TEST_ASSERT_TRUE(rebuild(text4("DK5EN-1"), out, info, g_m) > 0);
    TEST_ASSERT_EQUAL_UINT8(0, mc4PathGap(info));
    // an unknown relay in the middle: no edge from the path, but the last hop is right
    TEST_ASSERT_TRUE(rebuild(text4("DK5EN-1,DL0AAA-1,DL0BBB-12,DL0CCC-3"), out, info, g_m) > 0);
    TEST_ASSERT_EQUAL_UINT8(MC4_GAP_EDGES, mc4PathGap(info));
    TEST_ASSERT_FALSE(info.lastUnknown);
    // the unknown one is the last: the last hop of the rebuilt path is the one before it
    TEST_ASSERT_TRUE(rebuild(text4("DK5EN-1,DL0AAA-1,DL0BBB-12"), out, info, g_m) > 0);
    TEST_ASSERT_EQUAL_UINT8(MC4_GAP_EDGES | MC4_GAP_LAST, mc4PathGap(info));
    TEST_ASSERT_TRUE(info.lastUnknown);
    // the only relay unknown: the rebuilt path is the sender alone, which would read as "heard directly"
    TEST_ASSERT_TRUE(rebuild(text4("DK5EN-1,DL0BBB-12"), out, info, g_m) > 0);
    TEST_ASSERT_EQUAL_UINT8(MC4_GAP_EDGES | MC4_GAP_LAST, mc4PathGap(info));
    TEST_ASSERT_EQUAL_STRING("DK5EN-1", pathOf(out, 255).c_str());
    // the flags belong to this frame: the next call starts clean
    TEST_ASSERT_TRUE(rebuild(text4("DK5EN-1,DL0AAA-1"), out, info, g_m) > 0);
    TEST_ASSERT_EQUAL_UINT8(0, mc4PathGap(info));
    TEST_ASSERT_FALSE(info.lastUnknown);
}

// 1. a HEY's signal reports belong to the relays by position: with a relay left out they would sit on the wrong stations
static Mc5Frame heyFrame(void)
{
    Mc5Frame f;
    memset(&f, 0, sizeof f);
    f.type = MC5_HEY;
    strcpy(f.call, "DK5EN");
    f.ssid = 1;
    f.id = 0x2A3B0007;
    f.hw = 43;
    f.fw = 41;
    f.fwSub = 'a';
    f.reportCount = 2;
    f.report[0] = {false, 0, 95, 7};
    f.report[1] = {false, 0, 101, -12};
    f.hop = 2;
    f.relayCount = 2;
    return f;
}

static void test_hey_with_an_unknown_relay_is_dropped_with_its_own_reason(void)
{
    uint8_t out[255];
    Mc4Info info;
    matrixReset({"DK5EN-1", "DL0AAA-1", "DL0CCC-3"});
    Mc5Frame f = heyFrame();
    f.relay[0] = h5("DL0AAA-1");
    f.relay[1] = h5("DL0CCC-3");
    int r = mc4FromMc5(f, env(g_m), out, sizeof out, info);
    TEST_ASSERT_TRUE(r > 0);
    TEST_ASSERT_EQUAL_STRING("DK5EN-1,DL0AAA-1,DL0CCC-3", pathOf(out, (size_t)r).c_str());
    for (int which = 0; which < 2; which++)
    {
        f.relay[which] = h5("DL0ZZZ-9");   // not in the matrix
        TEST_ASSERT_EQUAL_INT(-MC4_DROP_HEY_PATH, mc4FromMc5(f, env(g_m), out, sizeof out, info));
        f.relay[which] = which ? h5("DL0CCC-3") : h5("DL0AAA-1");
    }
    f.gateway = true;   // HG as well
    f.relay[1] = h5("DL0ZZZ-9");
    TEST_ASSERT_EQUAL_INT(-MC4_DROP_HEY_PATH, mc4FromMc5(f, env(g_m), out, sizeof out, info));
    TEST_ASSERT_EQUAL_STRING("hey_path", mc4DropName(-MC4_DROP_HEY_PATH));
    for (int i = 1; i < MC4_DROP_COUNT; i++)
        for (int j = i + 1; j < MC4_DROP_COUNT; j++)
            TEST_ASSERT_TRUE(strcmp(mc4DropName(i), mc4DropName(j)) != 0);
    // a text with the same unknown relay is still handed on (the path is flagged instead)
    f = heyFrame();
    f.type = MC5_TEXT;
    f.destKind = MC5_TO_ALL;
    f.relay[0] = h5("DL0AAA-1");
    f.relay[1] = h5("DL0ZZZ-9");
    TEST_ASSERT_TRUE(mc4FromMc5(f, env(g_m), out, sizeof out, info) > 0);
}

// 2. the gateway's own ACK and the ACK a MeshCom 5 listener rebuilds are one frame, not two with two ids
static void test_gateway_own_ack_and_rebuilt_ack_are_one_frame(void)
{
    static uint32_t clk;
    struct Clk
    {
        static uint32_t now(void) { return clk++; }
    };
    clk = 0x00031A2B;
    GwAckPair p;
    gwAckBuildPair(&p, Clk::now, 0x2A3B0145, 4);
    uint8_t m5[255];
    int n5 = mc5FromMc4(p.first, sizeof p.first, true, m5, sizeof m5);
    TEST_ASSERT_TRUE(n5 > 0);
    Mc5Frame f;
    TEST_ASSERT_EQUAL_INT(0, mc5Decode(m5, (size_t)n5, f));
    uint8_t out[255];
    Mc4Info info;
    matrixReset();
    TEST_ASSERT_EQUAL_INT(GW_ACK_FRAME_LEN, mc4FromMc5(f, env(g_m), out, sizeof out, info));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(p.first, out, GW_ACK_FRAME_LEN);   // same bytes, so the duplicate check of every node sees one frame
    TEST_ASSERT_EQUAL_HEX8_ARRAY(p.first, p.second, GW_ACK_FRAME_LEN);
    TEST_ASSERT_EQUAL_UINT32(p.firstId, p.secondId);
    // the id is a function of the acked id alone: no clock
    GwAckPair q;
    gwAckBuildPair(&q, Clk::now, 0x2A3B0145, 4);
    TEST_ASSERT_EQUAL_UINT32(p.firstId, q.firstId);
    gwAckBuildPair(&q, Clk::now, 0x2A3B0146, 4);
    TEST_ASSERT_TRUE(p.firstId != q.firstId);
    TEST_ASSERT_EQUAL_UINT32(gwAckIdOf(0x2A3B0145), p.firstId);
}

// 3. a blocked relay is not in the matrix; its hash must still come back as that callsign, so the existing check sees it
static void test_blocked_relay_stays_in_the_path(void)
{
    uint8_t out[255];
    Mc4Info info;
    matrixReset({"DK5EN-1", "DL0AAA-1"});   // DL0BLK-3 is blocked and not stored
    Bytes f = text4("DK5EN-1,DL0AAA-1,DL0BLK-3");
    // without the blocklist the relay is unknown (the bypass)
    int r = rebuildEnv(f, out, info, Mc4Env{g_m, OWN, MOD});
    TEST_ASSERT_TRUE(r > 0);
    TEST_ASSERT_FALSE(blockListMatchPath("DL0BLK-3", pathOf(out, (size_t)r).c_str()));
    // with it the relay is in the path and the receive path's check drops the frame
    const char *csv = "DK5EN-9,DL0BLK-3,DL0XYZ";
    r = rebuildEnv(f, out, info, Mc4Env{g_m, OWN, MOD, csv});
    TEST_ASSERT_TRUE(r > 0);
    TEST_ASSERT_EQUAL_STRING("DK5EN-1,DL0AAA-1,DL0BLK-3", pathOf(out, (size_t)r).c_str());
    TEST_ASSERT_TRUE(blockListMatchPath(csv, pathOf(out, (size_t)r).c_str()));
    TEST_ASSERT_EQUAL_UINT8(0, info.unknownRelays);
    // an entry without SSID blocks every SSID of the call: the hash tells which one it was
    r = rebuildEnv(text4("DK5EN-1,DL0XYZ-77"), out, info, Mc4Env{g_m, OWN, MOD, csv});
    TEST_ASSERT_TRUE(r > 0);
    TEST_ASSERT_EQUAL_STRING("DK5EN-1,DL0XYZ-77", pathOf(out, (size_t)r).c_str());
    r = rebuildEnv(text4("DK5EN-1,DL0XYZ"), out, info, Mc4Env{g_m, OWN, MOD, csv});
    TEST_ASSERT_EQUAL_STRING("DK5EN-1,DL0XYZ", pathOf(out, (size_t)r).c_str());
    // another SSID of a call that is blocked with an SSID is not blocked
    r = rebuildEnv(text4("DK5EN-1,DL0BLK-4"), out, info, Mc4Env{g_m, OWN, MOD, csv});
    TEST_ASSERT_FALSE(blockListMatchPath(csv, pathOf(out, (size_t)r).c_str()));
    TEST_ASSERT_EQUAL_UINT8(1, info.unknownRelays);
    // an empty or missing list changes nothing
    r = rebuildEnv(f, out, info, Mc4Env{g_m, OWN, MOD, ""});
    TEST_ASSERT_EQUAL_UINT8(1, info.unknownRelays);
    // a blocked callsign and a stored one with the same hash: the blocked one wins (a doubtful hash must not let a frame through)
    std::string a, b;
    TEST_ASSERT_TRUE(findCollision(a, b));
    a += "-1";
    b += "-1";
    matrixReset({"DK5EN-1", b});
    r = rebuildEnv(text4((std::string("DK5EN-1,") + b).c_str()), out, info, Mc4Env{g_m, OWN, MOD, a.c_str()});
    TEST_ASSERT_TRUE(r > 0);
    TEST_ASSERT_TRUE(blockListMatchPath(a.c_str(), pathOf(out, (size_t)r).c_str()));
}

// SSID codes 100..110 ("-00".."-09" and "-0") are valid SSIDs: the blocklist covers them like the others
// MC5-ROUTE-01: the same question before a path is learned from a frame
static void test_relay_blocked_by_hash(void)
{
    const uint16_t h[3] = {mc5CallHash("DK5EN", 1, 0), mc5CallHash("DL0BLK", 3, 0), mc5CallHash("DL0AAA", 1, 0)};
    TEST_ASSERT_TRUE(mc4RelayBlocked(h, 3, "DL1AB,DL0BLK-3"));
    TEST_ASSERT_TRUE(mc4RelayBlocked(h, 3, "DL0BLK"));          // every SSID
    TEST_ASSERT_FALSE(mc4RelayBlocked(h, 3, "DL0BLK-4"));
    TEST_ASSERT_FALSE(mc4RelayBlocked(h, 1, "DL0BLK-3"));       // only the relays of the frame
    TEST_ASSERT_FALSE(mc4RelayBlocked(h, 3, ""));
    TEST_ASSERT_FALSE(mc4RelayBlocked(h, 3, nullptr));
    TEST_ASSERT_FALSE(mc4RelayBlocked(h, 0, "DL0BLK"));
}

static void test_blocked_relay_with_ssid_code_above_99(void)
{
    uint8_t out[255];
    Mc4Info info;
    matrixReset({"DK5EN-1"});
    // an entry without SSID blocks every SSID; "-0" and "-05" hash like "" and "-5", so the relay is that callsign
    const char *any = "DL0XYZ";
    int r = rebuildEnv(text4("DK5EN-1,DL0XYZ-0"), out, info, Mc4Env{g_m, OWN, MOD, any});
    TEST_ASSERT_TRUE(r > 0);
    TEST_ASSERT_TRUE(blockListMatchPath(any, pathOf(out, (size_t)r).c_str()));
    TEST_ASSERT_EQUAL_UINT8(0, info.unknownRelays);
    r = rebuildEnv(text4("DK5EN-1,DL0XYZ-05"), out, info, Mc4Env{g_m, OWN, MOD, any});
    TEST_ASSERT_TRUE(r > 0);
    TEST_ASSERT_TRUE(blockListMatchPath(any, pathOf(out, (size_t)r).c_str()));
    TEST_ASSERT_EQUAL_UINT8(0, info.unknownRelays);
    // an entry with such an SSID blocks that one only (the loop of resBlockedEntry stopped at code 99: the entry was ignored)
    const char *one = "DL0BLK-0,DL0BLK-05";
    r = rebuildEnv(text4("DK5EN-1,DL0BLK-0,DL0BLK-05"), out, info, Mc4Env{g_m, OWN, MOD, one});
    TEST_ASSERT_TRUE(r > 0);
    TEST_ASSERT_EQUAL_STRING("DK5EN-1,DL0BLK-0,DL0BLK-05", pathOf(out, (size_t)r).c_str());
    TEST_ASSERT_EQUAL_UINT8(0, info.unknownRelays);
    r = rebuildEnv(text4("DK5EN-1,DL0BLK-06"), out, info, Mc4Env{g_m, OWN, MOD, one});
    TEST_ASSERT_TRUE(r > 0);
    TEST_ASSERT_EQUAL_UINT8(1, info.unknownRelays);
}

// 5. a destination whose meaning would change: all digits reads as a group, a name over 13 characters is cut to another name
static void test_destination_that_would_change_meaning_is_refused(void)
{
    matrixReset();
    uint8_t out[255];
    Mc4Info info;
    Bytes buf;
    Mc5Frame d;
    Mc5Frame f = textFrame();
    f.destKind = MC5_TO_CALL;
    strcpy(f.destName, "12345");
    f.destSsid = 0;   // "12345": CheckGroup() takes it for a group
    TEST_ASSERT_EQUAL_INT(0, viaWire(f, buf, d));
    TEST_ASSERT_EQUAL_INT(-MC4_DROP_DEST, mc4FromMc5(d, env(g_m), out, sizeof out, info));
    f.destSsid = 1;   // "12345-1" is no group
    TEST_ASSERT_EQUAL_INT(0, viaWire(f, buf, d));
    TEST_ASSERT_TRUE(mc4FromMc5(d, env(g_m), out, sizeof out, info) > 0);
    f.destKind = MC5_TO_SERVICE;
    f.destSsid = 0;
    memset(f.destName, 0, sizeof f.destName);
    strcpy(f.destName, "1234567890");   // does not fit the call form, so it is a service name
    TEST_ASSERT_EQUAL_INT(0, viaWire(f, buf, d));
    TEST_ASSERT_EQUAL_INT(MC5_TO_SERVICE, d.destKind);
    TEST_ASSERT_EQUAL_INT(-MC4_DROP_DEST, mc4FromMc5(d, env(g_m), out, sizeof out, info));
    // 13 characters are the most MeshCom 4 holds; 14 and 15 would be cut
    const char *names[] = {"ABCDEFGHIJKLM", "ABCDEFGHIJKLMN", "ABCDEFGHIJKLMNO"};
    for (int i = 0; i < 3; i++)
    {
        memset(f.destName, 0, sizeof f.destName);
        strcpy(f.destName, names[i]);
        TEST_ASSERT_EQUAL_INT(0, viaWire(f, buf, d));
        int r = mc4FromMc5(d, env(g_m), out, sizeof out, info);
        if (i == 0)
        {
            TEST_ASSERT_TRUE_MESSAGE(r > 0, mc4DropName(r));
            // the name goes into the frame whole (decodeAPRS() itself only takes the special target names, so look at the bytes)
            TEST_ASSERT_TRUE(std::string((const char *)out, (size_t)r).find(std::string(">") + names[0] + ":") != std::string::npos);
        }
        else
            TEST_ASSERT_EQUAL_INT(-MC4_DROP_DEST, r);
    }
    // a text ACK to such a destination too
    f = textFrame();
    f.type = MC5_TEXT_ACK;
    f.destKind = MC5_TO_CALL;
    strcpy(f.destName, "99999");
    f.ackNo = 5;
    TEST_ASSERT_EQUAL_INT(0, viaWire(f, buf, d));
    TEST_ASSERT_EQUAL_INT(-MC4_DROP_DEST, mc4FromMc5(d, env(g_m), out, sizeof out, info));
}

// the resolver reads the matrix in small blocks (the lock is held for a copy of a few names, not for the hashing of all of them)
static void test_matrix_callsigns_come_out_in_blocks(void)
{
    matrixReset({"DK5EN-1", "DL0AAA-1", "DL0CCC-3", "DL0DDD-4", "DL0EEE-5", "DL0FFF-6", "DL0GGG-7"});
    g_m->hz_call[0] = nbrCallEncode("DL0HZA-1");
    g_m->hz_call[NBR_HZ_ENTRIES - 1] = nbrCallEncode("DL0HZB-2");
    std::vector<std::string> got;
    int cur = 0, calls = 0;
    char blk[3][NBR_CALL_LEN];
    while (cur < NBR_CALLS_END)
    {
        int n = nbrCallsFrom(*g_m, &cur, blk, 3);
        TEST_ASSERT_TRUE(n >= 0 && n <= 3);
        for (int i = 0; i < n; i++)
            got.push_back(blk[i]);
        TEST_ASSERT_TRUE(++calls < 200);
    }
    std::vector<std::string> want = {OWN, "DK5EN-1", "DL0AAA-1", "DL0CCC-3", "DL0DDD-4", "DL0EEE-5", "DL0FFF-6", "DL0GGG-7", "DL0HZA-1", "DL0HZB-2"};
    TEST_ASSERT_EQUAL_UINT32(want.size(), got.size());
    for (size_t i = 0; i < want.size(); i++)
        TEST_ASSERT_EQUAL_STRING(want[i].c_str(), got[i].c_str());
    TEST_ASSERT_TRUE(calls > 1);   // not one big copy
    // a finished cursor gives nothing; bad arguments and an unset matrix are safe
    TEST_ASSERT_EQUAL_INT(0, nbrCallsFrom(*g_m, &cur, blk, 3));
    TEST_ASSERT_EQUAL_INT(0, nbrCallsFrom(*g_m, nullptr, blk, 3));
    int c0 = 0;
    TEST_ASSERT_EQUAL_INT(0, nbrCallsFrom(*g_m, &c0, blk, 0));
    NbrMatrix *blank = new NbrMatrix;
    memset((void *)blank, 0, sizeof *blank);
    c0 = 0;
    TEST_ASSERT_EQUAL_INT(0, nbrCallsFrom(*blank, &c0, blk, 3));
    TEST_ASSERT_TRUE(c0 >= NBR_CALLS_END);
    delete blank;
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_golden_round_trip);
    RUN_TEST(test_rebuilt_bytes_equal_real_encoder_for_text_hey_hn);
    RUN_TEST(test_real_encoder_vectors);
    RUN_TEST(test_unknown_relay_is_left_out_in_order_and_counted);
    RUN_TEST(test_distant_list_resolves_too);
    RUN_TEST(test_colliding_hash_is_unknown_not_a_guess);
    RUN_TEST(test_own_callsign_is_in_the_path_so_the_relay_check_works);
    RUN_TEST(test_sender_unknown_known_and_never_this_node);
    RUN_TEST(test_hardware_zero_does_not_overwrite_a_known_value);
    RUN_TEST(test_gateway_ack_rebuilt_and_deterministic);
    RUN_TEST(test_text_kinds_and_undecodable_text_are_dropped_not_crashed);
    RUN_TEST(test_over_the_size_limit_is_dropped_and_exact_buffers_work);
    RUN_TEST(test_sender_and_destination_without_a_meshcom4_form);
    RUN_TEST(test_types_16_to_31_are_routed_apart_and_never_rebuilt);
    RUN_TEST(test_flags_come_from_the_frame_not_from_this_node);
    RUN_TEST(test_ack_request_and_text_ack);
    RUN_TEST(test_type_ack_of_every_golden_ack_matches_the_original_payload);
    RUN_TEST(test_position_tags_and_symbols);
    RUN_TEST(test_hey_and_hn);
    RUN_TEST(test_priority_and_part_prefix_come_back_in_order);
    RUN_TEST(test_other_types_drop_priority_and_further_values);
    RUN_TEST(test_prefix_that_does_not_fit_is_dropped_never_cut);
    RUN_TEST(test_part_frame_a_decoder_cannot_deliver_is_refused);
    RUN_TEST(test_prefix_round_trip_is_byte_identical);
    RUN_TEST(test_remote_management_is_rebuilt_as_the_text);
    RUN_TEST(test_remote_management_never_guesses);
    RUN_TEST(test_hostile_input_every_length_random_and_bit_flipped);
    RUN_TEST(test_no_state_and_no_heap_between_calls);
    RUN_TEST(test_unknown_relay_marks_the_path_edges_and_the_last_hop);
    RUN_TEST(test_hey_with_an_unknown_relay_is_dropped_with_its_own_reason);
    RUN_TEST(test_gateway_own_ack_and_rebuilt_ack_are_one_frame);
    RUN_TEST(test_blocked_relay_stays_in_the_path);
    RUN_TEST(test_blocked_relay_with_ssid_code_above_99);
    RUN_TEST(test_relay_blocked_by_hash);
    RUN_TEST(test_destination_that_would_change_meaning_is_refused);
    RUN_TEST(test_matrix_callsigns_come_out_in_blocks);
    return UNITY_END();
}
