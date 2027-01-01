// WIRE-FIX-01 wave 1a: frame budget on the relay path.
//
// WIRE-01: a frame of up to 254 bytes passes the relay and the HEY upload
// copy unchanged (no clamp to 253, the end marker 0x7E stays).
// WIRE-02: a relay never changes the payload. aprsFrameFits() says whether
// encodeAPRS() would have to cut; the relay and the gateway server-to-LoRa
// re-encode skip the frame instead.
//
//   pio test -e native_aprs_fuzz -f test_frame_budget

#include "../../src/mc_text.h"
#include <unity.h>

#include <stdio.h>
#include <string.h>
#include <string>

#include <Arduino.h>
#include <aprs_functions.h>
#include <maxhop.h>
#include "../../src/msg_limits.h"
#include <nrf52/WisBlock-API.h>

#include "repo_file.h"

// ---- Link stubs for aprs_functions.cpp (same set as test_wire_golden) ----
s_meshcom_settings meshcom_settings;
bool bDisplayInfo = false;
bool bDisplayCont = false;
bool bLORADEBUG = false;
bool bMESH = true;
int BOARD_HARDWARE = 9;
int getMOD(void) { return 3; }
void printAsciiBuffer(unsigned char *buf, int len) { (void)buf; (void)len; }

void setUp(void) {}
void tearDown(void) {}

static void fillMsg(struct aprsMessage &m, const char *src, const char *dst, const std::string &payload)
{
    initAPRS(m, ':');
    m.payload_type = ':';
    m.msg_id = 0x1A2B3C77;
    m.max_hop = 4;
    m.msg_source_fw_version = 40;
    m.msg_source_fw_sub_version = 'a';
    mcSet(m.msg_source_path, sizeof(m.msg_source_path), src);
    mcSet(m.msg_destination_path, sizeof(m.msg_destination_path), dst);
    mcSet(m.msg_destination_call, sizeof(m.msg_destination_call), dst);
    mcSet(m.msg_payload, sizeof(m.msg_payload), payload.c_str());
}

// Frame length before the trailer, unclamped (ASCII payload: the charset filter is the identity).
static size_t unclampedPre(const struct aprsMessage &m)
{
    return 6 + strlen(m.msg_source_path) + 1 + strlen(m.msg_destination_path) + 1 + strlen(m.msg_payload);
}

// One relay hop as lora_functions.cpp does it; returns 0 when the relay refuses (toolong).
static uint16_t relayHop(uint8_t *buf, uint16_t len, const char *relayCall, struct aprsMessage &out)
{
    initAPRS(out, ':');
    decodeAPRS(buf, len, out);
    out.max_hop = relayHopNext(out.max_hop);
    mcSet(out.msg_destination_path, sizeof(out.msg_destination_path), out.msg_destination_call);
    if (!appendCallToPath(out.msg_source_path, sizeof(out.msg_source_path), relayCall))
        return 0;
    if (!aprsFrameFits(out))
        return 0;
    memset(buf, 0, UDP_TX_BUF_SIZE);
    return encodeAPRS(buf, out);
}

// WIRE-01: what the decoder does with the 254-byte frame cut to 253 (end marker dropped).
static void test_decoder_on_253_byte_cut_frame(void)
{
    struct aprsMessage m;
    fillMsg(m, "DK5EN-1", "9999", "");
    size_t room = 245 - unclampedPre(m);
    fillMsg(m, "DK5EN-1", "9999", std::string(room, 'A'));
    uint8_t buf[UDP_TX_BUF_SIZE];
    memset(buf, 0, sizeof(buf));
    uint16_t n = encodeAPRS(buf, m);
    TEST_ASSERT_EQUAL_UINT16(254, n);
    TEST_ASSERT_EQUAL_HEX8(0x7E, buf[253]);

    struct aprsMessage d;
    initAPRS(d, ':');
    uint16_t r = decodeAPRS(buf, 254, d);
    TEST_ASSERT_EQUAL_STRING(m.msg_payload, d.msg_payload);
    char line[160];
    snprintf(line, sizeof(line), "254: rc=%u msg_len=%u payload_len=%u", (unsigned)r, (unsigned)d.msg_len,
             (unsigned)strlen(d.msg_payload));
    TEST_MESSAGE(line);

    struct aprsMessage c;
    initAPRS(c, ':');
    uint16_t rc = decodeAPRS(buf, 253, c);
    snprintf(line, sizeof(line), "253: rc=%u msg_len=%u payload_len=%u same_payload=%d", (unsigned)rc,
             (unsigned)c.msg_len, (unsigned)strlen(c.msg_payload), strcmp(c.msg_payload, m.msg_payload) == 0);
    TEST_MESSAGE(line);
    // Observed (WIRE-01): the decoder takes the 253-byte cut like the full frame: accepted (same rc), payload
    // intact, msg_len = 253. The end marker 0x7E is optional for it; the cut only loses the marker.
    TEST_ASSERT_EQUAL_UINT16(r, rc);
    TEST_ASSERT_EQUAL_UINT16(253, c.msg_len);
    TEST_ASSERT_EQUAL_UINT16(254, d.msg_len);
    TEST_ASSERT_EQUAL_STRING(m.msg_payload, c.msg_payload);
}

// WIRE-02: a relay near the limit must either keep the payload or refuse.
static void test_relay_near_limit_never_cuts_payload(void)
{
    // pre-trailer 240 at origin; the relay call (DL0AAA-1, 8 chars + ',') pushes it to 249 > 245
    struct aprsMessage m;
    fillMsg(m, "DK5EN-1", "9999", "");
    size_t room = 240 - unclampedPre(m);
    fillMsg(m, "DK5EN-1", "9999", std::string(room, 'B'));
    uint8_t buf[UDP_TX_BUF_SIZE];
    memset(buf, 0, sizeof(buf));
    uint16_t n = encodeAPRS(buf, m);
    TEST_ASSERT_EQUAL_UINT16(249, n);

    struct aprsMessage r;
    uint16_t out = relayHop(buf, n, "DL0AAA-1", r);
    if (out != 0)
    {
        struct aprsMessage d;
        initAPRS(d, ':');
        decodeAPRS(buf, out, d);
        TEST_ASSERT_EQUAL_STRING_MESSAGE(m.msg_payload, d.msg_payload, "relay changed the payload");
    }
    TEST_ASSERT_EQUAL_UINT16_MESSAGE(0, out, "frame over the limit must not be relayed");
}

// WIRE-02: a relay that still fits passes the payload and the full frame, up to 254 bytes.
static void test_relay_that_fits_up_to_254_is_unchanged(void)
{
    struct aprsMessage m;
    fillMsg(m, "DK5EN-1", "9999", "");
    // origin pre-trailer 245 - 9 (call + ',') = 236, relay lands on exactly 245 -> 254 bytes
    size_t room = 236 - unclampedPre(m);
    fillMsg(m, "DK5EN-1", "9999", std::string(room, 'C'));
    uint8_t buf[UDP_TX_BUF_SIZE];
    memset(buf, 0, sizeof(buf));
    uint16_t n = encodeAPRS(buf, m);
    struct aprsMessage r;
    uint16_t out = relayHop(buf, n, "DL0AAA-1", r);
    TEST_ASSERT_EQUAL_UINT16(254, out);
    TEST_ASSERT_EQUAL_HEX8(0x7E, buf[253]);
    struct aprsMessage d;
    initAPRS(d, ':');
    decodeAPRS(buf, out, d);
    TEST_ASSERT_EQUAL_STRING(m.msg_payload, d.msg_payload);
}

// aprsFrameFits() == (unclamped length <= 245), and encodeAPRS keeps the payload exactly then.
static void test_fits_matches_encoder_over_sweep(void)
{
    // "DL0VIA-1,9999" is a VIA destination (checkVia is not linked here: set by hand), "DL1AAA,DL2BBB" a short path
    const char *dsts[] = {"9999", "*", "DK5EN-14", "DL0ABC-12,DK5EN-14", "DL0VIA-1,9999"};
    const char *srcs[] = {"DK5EN-1", "DK5EN-1,DL0AAA-1", "DK5EN-1,DL0AAA-1,DL0BBB-12,DL0CCC-3", "DL1AAA,DL2BBB"};
    const char types[] = {':', '!', '@'};
    int checked = 0;
    for (int ti = 0; ti < 3; ti++)
        for (int si = 0; si < 4; si++)
            for (int di = 0; di < 5; di++)
            {
                struct aprsMessage base;
                fillMsg(base, srcs[si], dsts[di], "");
                size_t pre0 = unclampedPre(base);
                for (int delta = -6; delta <= 6; delta++)
                {
                    int plen = 245 + delta - (int)pre0;
                    if (plen < 1)
                        continue;
                    struct aprsMessage m;
                    fillMsg(m, srcs[si], dsts[di], std::string((size_t)plen, 'x'));
                    m.payload_type = types[ti];
                    bool expect = unclampedPre(m) <= 245;
                    char line[96];
                    snprintf(line, sizeof(line), "type=%c src=%d dst=%d pre=%u", types[ti], si, di, (unsigned)unclampedPre(m));
                    TEST_ASSERT_EQUAL_MESSAGE(expect, aprsFrameFits(m), line);

                    uint8_t buf[UDP_TX_BUF_SIZE];
                    memset(buf, 0, sizeof(buf));
                    uint16_t n = encodeAPRS(buf, m);
                    struct aprsMessage d;
                    initAPRS(d, ':');
                    decodeAPRS(buf, n, d);
                    TEST_ASSERT_EQUAL_MESSAGE(types[ti], d.payload_type, line);
                    TEST_ASSERT_EQUAL_MESSAGE(expect, strcmp(d.msg_payload, m.msg_payload) == 0, line);
                    checked++;
                }
            }
    TEST_ASSERT_GREATER_THAN(150, checked);
}

// The charset filter shortens the payload: aprsFrameFits must count the filtered length, like the encoder.
static void test_fits_counts_filtered_payload(void)
{
    struct aprsMessage m;
    fillMsg(m, "DK5EN-1", "9999", "");
    size_t room = 245 - unclampedPre(m);
    // room+3 bytes of which 3 are C0 controls the filter strips: filtered length == room -> fits
    std::string p(room, 'y');
    p += "\x01\x02\x03";
    mcSet(m.msg_payload, sizeof(m.msg_payload), p.c_str());
    uint8_t buf[UDP_TX_BUF_SIZE];
    memset(buf, 0, sizeof(buf));
    uint16_t n = encodeAPRS(buf, m);
    bool intact = (n == 254);
    TEST_ASSERT_TRUE(intact);
    TEST_ASSERT_TRUE(aprsFrameFits(m));

    // one filtered byte too many: does not fit, and the encoder cuts
    p = std::string(room + 1, 'y') + "\x01\x02\x03";
    mcSet(m.msg_payload, sizeof(m.msg_payload), p.c_str());
    memset(buf, 0, sizeof(buf));
    encodeAPRS(buf, m);
    TEST_ASSERT_FALSE(aprsFrameFits(m));
}

static void test_source_pins(void)
{
    std::string lora = repo_slurp("src/lora_functions.cpp");
    TEST_ASSERT_TRUE_MESSAGE(lora.find("UDP_TX_BUF_SIZE - 2") == std::string::npos, "lora_functions.cpp still clamps to UDP_TX_BUF_SIZE - 2");
    // OnRxDone has no native harness: pin the order inside the relay block by offsets.
    // appendCallToPath (path grows) < appendHeySignalReport (report grows) < fits check < toolong < goto < encode
    size_t path = lora.find("appendCallToPath(aprsmsg.msg_source_path");
    TEST_ASSERT_TRUE_MESSAGE(path != std::string::npos, "relay block: appendCallToPath not found");
    size_t hey = lora.find("appendHeySignalReport(", path);
    TEST_ASSERT_TRUE_MESSAGE(hey != std::string::npos, "relay block: appendHeySignalReport after appendCallToPath not found");
    size_t fits = lora.find("aprsFrameFits(aprsmsg)");
    TEST_ASSERT_TRUE_MESSAGE(fits != std::string::npos, "relay does not call aprsFrameFits");
    TEST_ASSERT_TRUE_MESSAGE(fits > hey, "aprsFrameFits must come after appendCallToPath and appendHeySignalReport (the check sees the final frame)");
    TEST_ASSERT_TRUE_MESSAGE(lora.find("aprsFrameFits(aprsmsg)", fits + 1) == std::string::npos, "more than one aprsFrameFits in lora_functions.cpp");
    size_t reason = lora.find("rly_reason = \"toolong\";", fits);
    TEST_ASSERT_TRUE_MESSAGE(reason != std::string::npos, "toolong reason must follow the aprsFrameFits check");
    size_t skip = lora.find("goto skip_relay;", reason);
    TEST_ASSERT_TRUE_MESSAGE(skip != std::string::npos && skip - reason < 80, "goto skip_relay must follow the toolong reason");
    size_t enc = lora.find("size = encodeAPRS(RcvBuffer, aprsmsg);", skip);
    TEST_ASSERT_TRUE_MESSAGE(enc != std::string::npos, "relay encodeAPRS must follow the skip_relay jump");
    TEST_ASSERT_TRUE_MESSAGE(lora.find("size = encodeAPRS(RcvBuffer, aprsmsg);", path) == enc, "another encodeAPRS sits between the path append and the fits check");
    // toolong is printed under --loradebug too: its reason raises rly_debug, and rly_debug prints the line
    size_t flag = lora.rfind("rly_debug = bLORADEBUG;", reason);
    TEST_ASSERT_TRUE_MESSAGE(flag != std::string::npos && flag > fits && reason - flag < 80, "toolong does not raise rly_debug from bLORADEBUG");
    size_t gate = lora.find("if((bDisplayLog || rly_debug) && rly_reason != NULL)", enc);
    TEST_ASSERT_TRUE_MESSAGE(gate != std::string::npos, "a debug reason no longer prints the relay line");
    size_t print = lora.find("logRelay(", gate);
    TEST_ASSERT_TRUE_MESSAGE(print != std::string::npos && print - gate < 200, "the gate no longer prints the relay line");

    std::string udp = repo_slurp("src/udp_frame.cpp");
    TEST_ASSERT_TRUE_MESSAGE(udp.find("aprsFrameFits(aprsmsg)") != std::string::npos, "udp_frame.cpp does not call aprsFrameFits");
    size_t ao = udp.find("aprsmsg.msg_app_offline = true;");
    TEST_ASSERT_TRUE_MESSAGE(ao != std::string::npos, "udp_frame.cpp does not set msg_app_offline");
    size_t ph = udp.rfind("if(isPhoneReady == 0)", ao);
    TEST_ASSERT_TRUE_MESSAGE(ph != std::string::npos && ao - ph < 60, "msg_app_offline must be set only under isPhoneReady == 0");
    size_t restore = udp.find("aprsmsg.msg_app_offline = prev_app_offline;", ao);
    size_t benc = udp.find("encodeAPRS(tempRcvBuffer, aprsmsg)", ao);
    TEST_ASSERT_TRUE_MESSAGE(restore != std::string::npos && benc != std::string::npos && benc < restore, "msg_app_offline must be restored after the BLE copy encode");
    TEST_ASSERT_TRUE_MESSAGE(udp.find("max_hop | 0x20") == std::string::npos, "udp_frame.cpp still ORs 0x20 into max_hop");
}

// WIRE-02 sender half: aprsFrameFits(msg, reserve) keeps room for the path growth of every hop.
// 6 + (9 + 1) + (9 + 1) + 161 = 187 before the trailer: reserve 58 still fits (245), 59 does not.
static void test_fits_with_hop_reserve_boundary(void)
{
    struct aprsMessage m;
    fillMsg(m, "DL0ABC-12", "DK5EN-123", std::string(MSG_TEXT_TOTAL_MAX, 'x'));
    TEST_ASSERT_EQUAL_UINT32(187, unclampedPre(m));
    TEST_ASSERT_TRUE(aprsFrameFits(m));       // reserve 0 == wave 1a behaviour
    TEST_ASSERT_TRUE(aprsFrameFits(m, 0));
    TEST_ASSERT_TRUE(aprsFrameFits(m, 58));
    TEST_ASSERT_FALSE(aprsFrameFits(m, 59));
    TEST_ASSERT_TRUE(aprsFrameFits(m, 4 * MC_HOP_PATH_RESERVE));
    TEST_ASSERT_FALSE(aprsFrameFits(m, 6 * MC_HOP_PATH_RESERVE));
    // a frame that does not fit without reserve never fits with one
    fillMsg(m, "DL0ABC-12", "DK5EN-123", std::string(MSG_TEXT_TOTAL_MAX + 60, 'x'));
    TEST_ASSERT_FALSE(aprsFrameFits(m));
    TEST_ASSERT_FALSE(aprsFrameFits(m, 1));
}

// F13: extudp takes 150 bytes of text and a 9 character destination; "{DEST}" + text must pass sendMessage().
static void test_f13_full_extudp_text_to_9_char_dest_fits(void)
{
    const std::string dst = "DB0ABC-99", text(150, 'x');
    const std::string wire = "{" + dst + "}" + text;
    TEST_ASSERT_EQUAL_UINT32(161, wire.size());
    TEST_ASSERT_LESS_OR_EQUAL_UINT32_MESSAGE(MSG_TEXT_TOTAL_MAX, wire.size(), "F13: sendMessage() refuses it as too_long");

    // The DM on the air: 9 character source, the brace part in the path, "{NNN" appended, reserve as sendMessage()
    // computes it (hops * MC_HOP_PATH_RESERVE + 4, checked before the suffix): 6 hops, the --maxhop maximum, fit.
    struct aprsMessage m;
    fillMsg(m, "DL0ABC-12", dst.c_str(), text);
    TEST_ASSERT_TRUE(aprsFrameFits(m, 6 * MC_HOP_PATH_RESERVE + 4));
    fillMsg(m, "DL0ABC-12", dst.c_str(), text + "{999");
    TEST_ASSERT_EQUAL_UINT32(180, unclampedPre(m));
    uint8_t buf[UDP_TX_BUF_SIZE];
    memset(buf, 0, sizeof(buf));
    const uint16_t n = encodeAPRS(buf, m);
    struct aprsMessage d;
    initAPRS(d, ':');
    decodeAPRS(buf, n, d);
    TEST_ASSERT_EQUAL_STRING(m.msg_payload, d.msg_payload);

    // without {DEST} the whole limit is payload, path "*": 6 + 10 + 2 + 161 = 179
    fillMsg(m, "DL0ABC-12", "*", std::string(MSG_TEXT_TOTAL_MAX, 'x'));
    TEST_ASSERT_TRUE(aprsFrameFits(m, 6 * MC_HOP_PATH_RESERVE));
}

// sendMessage() is not built natively: pin the order and the visible failure branch in the source.
static void test_send_budget_source_pins(void)
{
    std::string src = repo_slurp("src/loop_functions.cpp");
    size_t sm = src.find("int sendMessage(char *msg_text");
    TEST_ASSERT_TRUE_MESSAGE(sm != std::string::npos, "sendMessage not found");
    size_t gate = src.find("strMsg.length() > MSG_TEXT_TOTAL_MAX", sm);
    TEST_ASSERT_TRUE_MESSAGE(gate != std::string::npos, "length gate not found");
    size_t gret = src.find("return BP_SEND_INVALID;", gate);
    TEST_ASSERT_TRUE_MESSAGE(gret != std::string::npos, "length gate: no return");
    std::string gb = src.substr(gate, gret - gate);
    TEST_ASSERT_TRUE_MESSAGE(gb.find("msg.send_fail why=too_long") != std::string::npos, "length gate: no log line");
    TEST_ASSERT_TRUE_MESSAGE(gb.find("textTooLongNotice(") != std::string::npos, "length gate: no phone notice");

    size_t fits = src.find("aprsFrameFits(aprsmsg, ", sm);
    TEST_ASSERT_TRUE_MESSAGE(fits != std::string::npos, "sendMessage: no aprsFrameFits(aprsmsg, reserve)");
    size_t fin = src.find("finalizeAndSendAPRS(aprsmsg", sm);
    TEST_ASSERT_TRUE_MESSAGE(fin != std::string::npos && fits < fin, "aprsFrameFits must come before finalizeAndSendAPRS");
    size_t dmst = src.find("dmstat_sent.fetch_add", sm);
    TEST_ASSERT_TRUE_MESSAGE(dmst != std::string::npos && fits < dmst, "aprsFrameFits must come before the DM statistics");
    size_t ack = src.find("\"%s{%s\"", sm);
    TEST_ASSERT_TRUE_MESSAGE(ack != std::string::npos && fits < ack, "aprsFrameFits must come before the {NNN suffix");
    TEST_ASSERT_TRUE_MESSAGE(src.find("bpDeliver(cNotice, bp_origin, dst)") != std::string::npos, "notice goes through bpDeliver()");
    size_t res = src.find("MC_HOP_PATH_RESERVE", sm);
    TEST_ASSERT_TRUE_MESSAGE(res != std::string::npos && res < fin, "reserve must use MC_HOP_PATH_RESERVE before finalizeAndSendAPRS");
    size_t ret = src.find("return BP_SEND_INVALID;", fits);
    TEST_ASSERT_TRUE_MESSAGE(ret != std::string::npos && ret < fin, "failure branch: no return BP_SEND_INVALID before finalize");
    std::string fb = src.substr(fits, ret - fits);
    TEST_ASSERT_TRUE_MESSAGE(fb.find("msg.send_fail why=too_long") != std::string::npos, "failure branch: no log line");
    TEST_ASSERT_TRUE_MESSAGE(fb.find("textTooLongNotice(") != std::string::npos, "failure branch: no phone notice");
    size_t via = src.rfind("checkVia(aprsmsg)", fits);
    TEST_ASSERT_TRUE_MESSAGE(via != std::string::npos && via > sm, "checkVia must run before the fit check");
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_decoder_on_253_byte_cut_frame);
    RUN_TEST(test_relay_near_limit_never_cuts_payload);
    RUN_TEST(test_relay_that_fits_up_to_254_is_unchanged);
    RUN_TEST(test_fits_matches_encoder_over_sweep);
    RUN_TEST(test_fits_counts_filtered_payload);
    RUN_TEST(test_source_pins);
    RUN_TEST(test_fits_with_hop_reserve_boundary);
    RUN_TEST(test_f13_full_extudp_text_to_9_char_dest_fits);
    RUN_TEST(test_send_budget_source_pins);
    return UNITY_END();
}
