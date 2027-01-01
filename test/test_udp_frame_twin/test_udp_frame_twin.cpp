// Twin test for the inbound UDP frame handler (test plan U1 / section 4.3,
// audit rows C1/U1). "the same datagram fed to both platform copies must
// produce the same (or a DELIBERATELY pinned different) observable effect."
//
// ONE binary, like the U2 drain twin (test/test_udp_send_twin), not two. Since
// the FORMAL-02 consolidation both "platforms" run the same handler,
// handleUdpFrame() (src/udp_frame.cpp); the twin's two sides differ only in the
// platform hooks (src/udp_frame_platform.h), which this file defines once and
// switches on the side the wrapper below announced. What stays a platform
// difference (the KISS tap, the LED flag, the T-Deck-free reboot hook) is
// pinned as such; everything else is an agreement test.
//
//   pio test -e native_udp_frame_twin -f test_udp_frame_twin
//
// WHAT IS STUBBED AND WHY, at a glance (see the stub headers themselves for
// the full reasoning):
//   stubs/udp_functions.h        real one gates bUDPLOG behind
//                                 #if defined(ESP32), which this native
//                                 build never sets
//   stubs/nrf_eth.h               real NrfETH drags the W5100S driver; three
//                                 members the nRF52 hooks touch are declared
//
// The shared settings shim test/support/nrf52/WisBlock-API.h carries the
// fields this env needs: node_short (both handlers write it in the CONF
// branch) and node_via (via_functions.cpp, linked here for checkVia()) were
// added there rather than shadowed, so there is exactly one native copy of
// s_meshcom_settings and not two to keep in sync. It also declares
// save_settings() -- read the drift note on it there before touching either
// handler's call site.

#include "../../src/mc_text.h"
#include "../../src/fnv1a.h"
#include "../../src/udp_frame.h"   // F4: buildExternAckJson() direkt pruefen
#include <unity.h>
#include "../support/repo_file.h"

#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>
#include <atomic>
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <climits>
#include <dirent.h>   // corpus directory listing (POSIX; native env is host-only, no Windows target)
#if defined(__APPLE__)
#endif

#include <Arduino.h>
#include <IPAddress.h>
#include <configuration.h>
#include <aprs_functions.h>

#include <loop_functions.h>
#include <loop_functions_extern.h>
#include <dedup_functions.h>
#include <ack_attribution.h>
#include <conf_frame.h>
#include <txring_functions.h>
#include <nbr_matrix.h>        // GWRX-01: NbrNeed/NbrMatrix for the nbrServerNeed() fake
#define NBR_LOG_CONVERT_ONLY
#include <nbr_log_capture.h>   // nbrOldLine()

#include <udp_functions.h>   // stub: bUDPLOG, resetMeshComUDP, handleUdpFrame_esp32
#include <nrf_eth.h>         // stub: NrfETH + handleUdpFrame_nrf52
#include "rm_rx_gate.h"      // RM-GWRELAY: the queues the server ingress feeds
#include <dm_dedup.h>        // 2.1 hookup under test: dmDedupReset()
#include <reack_limiter.h>   // 0.2 hookup under test: reackLimiterReset()
#include <dm_stats.h>        // F1 hookup under test: dmstat_peer_ack / dmstat_rtt
#include <sto_notice.h>      // wave4 group B hookup under test (faked below, see there)
#include <gw_link_status.h>  // GW-LINK hookup under test: gwLinkNoteRx() on server frames only
#include <gw_reg_runtime.h> // registration state hooks both handlers call (stubbed below)
#include "blocked_calls.h"    // BLK-01
#include <own_msg_status.h>  // web GUI tick fix: late server ACK reaches the durable status row
#include <msgstore_api.h>    // SNF-GW-04: store-node hooks both handlers call on server ingress (faked below)
#include <lora_functions.h>  // SNF-GW-04: pnRxIsRepeat() declaration (faked below)
#include "../../src/udp_frame_platform.h"   // FORMAL-02 hook seam + handleUdpFrame() (the hooks are defined below, one set switching on the side)
#include "../../src/udp_frame_parse.h"      // FORMAL-02: the pure core, tested directly (D5)
#include <kiss_functions.h>                 // stub: queueKiss() is a plain function here (the KISS tap hook calls it)

// ---------------------------------------------------------------------------
// File-scope state the two handlers extern. Types/values copied verbatim
// from the top of each carved .cpp -- an ODR mismatch here would be a
// linker-invisible bug, same discipline test_udp_send_twin.cpp uses.
// ---------------------------------------------------------------------------

// udp_functions.cpp / loop_functions.cpp / extudp_functions.cpp (ESP32 side)
bool udp_is_busy = false;
unsigned long last_upd_timer = 0;
bool hb_warn_logged = false;
bool hasExternIPaddress = false;
String strSource_call;
bool had_initial_udp_conn = false;
IPAddress node_hostip(44, 143, 8, 143);

// nrf_eth.cpp (nRF52 side); strSource_call is shared with the block above --
// each firmware image has exactly one, sharing it here is the twin's whole point.
NrfETH neth;
bool bUDPLOG = false;

// loop_functions_extern.h globals neither linked .cpp defines (no
// loop_functions.cpp/lora_functions.cpp/udp_functions.cpp/nrf_eth.cpp in
// this env's build_src_filter). One shared definition each, same reasoning.
bool bEXTUDP = false;
bool bDisplayInfo = false;
bool bDisplayLog = false;
bool bDisplayCont = false;
bool bLED_ORANGE = false;
bool bNoMSGtoALL = false;
bool bGATEWAY_NOPOS = false;
bool bGATEWAY = false;
bool bDEBUG = false;
bool bVIA = false;
bool bKISS = false;          // KISS/TCP on (loop_functions.cpp on the board)
bool bDisplayRetx = false;   // --setretx: the [RETX] log line on a server-ack ring stop
int isPhoneReady = 1;
unsigned int msg_counter = 0;
unsigned int _GW_ID = 0x99999999;
uint8_t own_msg_id[MAX_RING][5];
unsigned long rebootAuto = 0;
uint8_t RcvBuffer[UDP_TX_BUF_SIZE * 2];
std::atomic<uint32_t> stat_newid{0};

// ---------------------------------------------------------------------------
// FORMAL-02 platform hooks (src/udp_frame_platform.h). On a board there is one
// definition per platform (udp_frame_platform_esp32.cpp / _nrf52.cpp); both
// handlers share this binary, so the hooks switch on the side the wrapper
// below announced. Bodies mirror the two board files line for line.
// ---------------------------------------------------------------------------
static int g_udp_hook_side = 0;   // 0 = ESP32 handler running, 1 = nRF52

void udpPlatformNoteServerRx(unsigned long now_ms, bool initial_conn)
{
    if (g_udp_hook_side == 0)
    {
        last_upd_timer = now_ms;
        if (initial_conn) had_initial_udp_conn = true;
    }
    else
    {
        neth.last_upd_timer = now_ms;
        if (initial_conn) neth.had_initial_udp_conn = true;
    }
}

IPAddress udpPlatformServerAddr(void)
{
    return g_udp_hook_side == 0 ? node_hostip : neth.udp_dest_addr;
}

void udpPlatformNoteRelayedFrame(void)
{
    if (g_udp_hook_side == 0)
        bLED_ORANGE = true;
}

void udpPlatformScheduleConfReboot(unsigned long delay_ms)
{
    rebootAuto = millis() + delay_ms;   // the board files differ only by the T-Deck exception, no native define
}

void udpPlatformKissTap(uint8_t *buf, uint16_t len, int16_t rssi, int8_t snr)
{
    if (g_udp_hook_side == 0)
        queueKiss(buf, len, rssi, snr);   // nRF52 has no KISS server: empty hook
}

// Every call site below (about 130) goes through these two wrappers so the
// hooks see the right side: the one handler, run as the ESP32 or the nRF52 board.
static int twinFeedEsp32(unsigned char *buf, int n, IPAddress ip)
{
    g_udp_hook_side = 0;
    return handleUdpFrame(buf, n, ip);
}
static int twinFeedNrf52(unsigned char *buf, int n, IPAddress ip)
{
    g_udp_hook_side = 1;
    return handleUdpFrame(buf, n, ip);
}
#define handleUdpFrame_esp32(...) twinFeedEsp32(__VA_ARGS__)
#define handleUdpFrame_nrf52(...) twinFeedNrf52(__VA_ARGS__)

// aprs_functions.cpp's own externs -- same values test_udp_send_twin.cpp
// uses, for the same reason (int-vs-uint8_t ODR match with the real .cpp).
bool bLORADEBUG = false;
bool bMESH = true;
int BOARD_HARDWARE = 9;   // RAK4631, the bench board
int getMOD(void) { return 3; }
void printAsciiBuffer(unsigned char *buf, int len) { (void)buf; (void)len; }

// GWRX-01: gw_udp_ring.h asks the neighbour matrix for a server text frame's
// need when --nbrrelay is on. nbr_matrix.cpp is not in this env; the fake
// records the path it was asked about and answers with g_nbr_need.
NbrMatrix nbrMatrix;
bool bNBRSYM = true;
bool bNBRDEBUG = false;
static int g_nbr_need_calls = 0;
static std::string g_nbr_need_path;
static NbrNeed g_nbr_need;
static std::vector<std::string> g_nbr_lines;
// The nbr.rec lines gw_udp_ring.h wrote to Serial, as "[NBR]|KIND|...".
static void collect_nbr_lines(void)
{
    const std::string &out = Serial.captured();
    for (size_t from = 0, to; (to = out.find('\n', from)) != std::string::npos; from = to + 1)
    {
        const std::string line = out.substr(from, to - from);
        if (line.find(" nbr.rec ") != std::string::npos)
            g_nbr_lines.push_back(nbrOldLine(line));
    }
}
NbrNeed nbrServerNeed(const NbrMatrix &, const char *path, uint16_t, bool, uint32_t)
{
    g_nbr_need_calls++;
    g_nbr_need_path = path ? path : "";
    return g_nbr_need;
}
int nbrMaskHex(const NbrMask &, char *out, size_t outlen)
{
    if(outlen > 0)
        out[0] = '\0';
    return 0;
}

// via_functions.cpp's checkMesh() is compiled (checkVia()'s neighbour in the
// same TU) but never called by either handler; is_equ() (loop_functions.h)
// is its only otherwise-unresolved symbol. A faithful case-sensitive exact
// match is enough since nothing here exercises checkMesh() at runtime.
bool is_equ(const char *buf1, const char *buf2)
{
    if (buf1 == nullptr || buf2 == nullptr)
        return false;
    return strcmp(buf1, buf2) == 0;
}

s_meshcom_settings meshcom_settings;

String getTimeString() { return String("00:00:00"); }

// ---------------------------------------------------------------------------
// Recording sinks. Real signatures from loop_functions.h / loop_functions_
// extern.h / extudp_functions.h -- a mismatch here is a compile error, which
// is the point (a handler reaching for a fifth thing fails loudly).
// ---------------------------------------------------------------------------

struct PrintedAprs
{
    std::string source;
    std::string via;   // "rx:udp": direction and via word of the line
    std::string src_path;
    std::string dst_path;
    std::string dst_call;
};
static std::vector<PrintedAprs> g_printed;
static std::vector<std::string> g_dropped;            // logRxDropUnconfigured
static std::vector<std::vector<uint8_t>> g_ble;        // addBLEOutBuffer payloads
static int g_reset_udp = 0;                            // ESP32 resetMeshComUDP()
static std::vector<unsigned int> g_ack_ids;            // SendAckMessage
static std::vector<std::string> g_ack_dest;
static int g_save_settings_calls = 0;
static int g_sendDisplayText_calls = 0;
static int g_sendDisplayPosition_calls = 0;
// msg_destination_path as the display saw it (sendDisplayText()/
// sendDisplayPosition(), in call order). Kept out of the ordered sink log on
// purpose, so the U1 corpus dump does not change with it.
static std::vector<std::string> g_display_dest_path;

// queueKiss() -- declared by stubs/kiss_functions.h, which shadows the real
// header (see there). Kept out of the ordered sink log on purpose: bKISS is
// off in every other test, and the corpus dump must not change with it.
struct KissCall
{
    std::vector<uint8_t> bytes;
    int16_t rssi;
    int8_t snr;
};
static std::vector<KissCall> g_kiss;
void queueKiss(uint8_t *buffer, uint16_t buflen, int16_t rssi, int8_t snr)
{
    g_kiss.push_back(KissCall{std::vector<uint8_t>(buffer, buffer + buflen), rssi, snr});
}

// gw_reg_runtime.cpp drags Arduino/save_settings; its hooks are stubbed to "not a
// registration reply" / no-op, so the frame handlers run their normal path here.
static int g_reg_calls = 0;
bool gwRegOnDatagram(uint32_t, const uint8_t *, size_t, uint32_t)
{
    g_reg_calls++;
    return false;
}
void gwRegOnServerRename(const char *)
{
}

struct ExternCall
{
    bool bUDP;
    std::string src_type;
    std::vector<uint8_t> bytes;
    uint16_t buflen_arg;
};
static std::vector<ExternCall> g_extern;

// DR-18 part 2: queueExternAck() calls -- the EXTUDP ack status datagram,
// separate from g_extern above (that one is sendExtern()'s raw-APRS-bytes
// path; this is the JSON-ack path, see extudp_functions.cpp).
struct ExternAckCall
{
    uint32_t msg_id;
    uint8_t status;
    std::string from;
    std::string via;
};
static std::vector<ExternAckCall> g_extern_ack;

// checkOwnTx()/insertOwnTx(): model of the "own tx" cache both handlers
// share (own_msg_id[] on hardware). Empty by default, so a fresh id always
// reads as "not ours" (icheck < 0) -- the common case in this corpus.
static std::vector<uint32_t> g_own_tx_known;
static std::vector<uint32_t> g_insert_calls;

// findAndStopRingSlotNoRm1() (src/lora_functions.h/.cpp; skips RM1 command slots): a server-ack for an id
// checkOwnTx() knows also stops the waiting TX-ring slot (PN retry, see the
// call site in udp_frame.cpp). lora_functions.cpp
// is not in this env's build_src_filter, so faked here exactly like
// checkOwnTx() above: a pure recorder, kept out of g_sink_log so it cannot
// perturb the U1 corpus dump or the committed twin-diff baseline. Returns -1
// (no ring slot found) like the real function on a cold/empty ring.
static std::vector<uint32_t> g_ring_stop_calls;

int findAndStopRingSlotNoRm1(uint32_t msgId)
{
    g_ring_stop_calls.push_back(msgId);
    return -1;
}

// sto_notice.* (wave4 port map, Group B): sto_notice.cpp is not in this
// env's build_src_filter (native_udp_frame_twin lists dm_stats/dm_dedup/
// reack_limiter but not sto_notice -- test/test_sto_notice covers its own
// parse/build/rate-limit logic), so the three symbols the ingress twins now
// call are faked here. stoNoticeParse mirrors the real byte-9 tag anchor
// (src/sto_notice.cpp: "%-9.9s:sto%03u %s", `{`/`:ack`/`:rej` reject) closely
// enough to drive the wiring under test, not to re-prove sto_notice's own
// parser. stoHolderNote/stoHolderClear are pure call recorders like
// checkOwnTx() above, not sinks (kept out of g_sink_log for the same
// reason: they cannot perturb the U1 corpus dump or the twin-diff baseline).
struct StoHolderNoteCall { uint32_t msg_id; std::string holder; uint16_t nnn; };
static std::vector<StoHolderNoteCall> g_sto_holder_note_calls;
static std::vector<uint32_t> g_sto_holder_clear_calls;
static bool g_sto_holder_note_return = true;

bool stoNoticeParse(const char *payload, uint16_t *nnn, char *dst)
{
    if (nnn) *nnn = 0;
    if (dst) dst[0] = 0;
    if (!payload) return false;

    size_t len = strlen(payload);
    if (len < 9 + strlen(STO_NOTICE_TAG))
        return false;
    if (strchr(payload, '{') != NULL)
        return false;
    if (strstr(payload, ":ack") != NULL || strstr(payload, ":rej") != NULL)
        return false;

    const char *tag = payload + 9;
    if (strncmp(tag, STO_NOTICE_TAG, strlen(STO_NOTICE_TAG)) != 0)
        return false;

    const char *digits = tag + strlen(STO_NOTICE_TAG);
    if (!(digits[0] >= '0' && digits[0] <= '9') ||
        !(digits[1] >= '0' && digits[1] <= '9') ||
        !(digits[2] >= '0' && digits[2] <= '9'))
        return false;

    if (nnn)
        *nnn = (uint16_t)((digits[0] - '0') * 100 + (digits[1] - '0') * 10 + (digits[2] - '0'));
    return true;
}

bool stoHolderNote(uint32_t msg_id, const char *holder, uint16_t nnn, uint32_t now_ms)
{
    (void)now_ms;
    g_sto_holder_note_calls.push_back(StoHolderNoteCall{msg_id, holder ? holder : "", nnn});
    return g_sto_holder_note_return;
}

void stoHolderClear(uint32_t msg_id)
{
    g_sto_holder_clear_calls.push_back(msg_id);
}

// SNF-GW-04 (docs/concept-open-issues-20261004.md section 7, #1188): the
// store-node ingress hook both handlers now call before the own-call path
// append. msgstore.cpp and lora_functions.cpp are not in this env's
// build_src_filter (test/test_msgstore and test/test_msgstore_hook cover the
// store core and mboxClassify() themselves), so the four symbols the hook
// reaches are faked as pure call recorders, kept out of g_sink_log like the
// sto_notice fakes above (the U1 corpus dump must not change with them).
// msgstoreEligible() models store mode `own` (same base call as the node,
// SSID ignored) behind g_ms_mode_own, default OFF so every pre-existing case
// sees "not eligible"; pnRxIsRepeat() returns g_ms_pn_repeat. CheckGroup()
// is the real one (aprs_functions.cpp is linked).
struct MsStoreCall { std::string src; std::string dst; uint16_t nnn; std::string text; };
struct MsAckCall { std::string acker; std::string sender; uint16_t nnn; };
static std::vector<MsStoreCall> g_ms_store;
static std::vector<MsAckCall> g_ms_ack;
static bool g_ms_mode_own = false;
static bool g_ms_pn_repeat = false;

static bool ms_same_base(const char *a, const char *b)
{
    size_t la = strcspn(a, "-"), lb = strcspn(b, "-");
    return la > 0 && la == lb && memcmp(a, b, la) == 0;
}

bool msgstoreEligible(const char *dst)
{
    return g_ms_mode_own && dst && ms_same_base(dst, meshcom_settings.node_call);
}

int msgstoreStore(const char *src, const char *dst, uint16_t nnn, const char *payload, size_t len)
{
    g_ms_store.push_back(MsStoreCall{src ? src : "", dst ? dst : "", nnn,
                                     std::string(payload ? payload : "", payload ? len : 0)});
    return 0;
}

void msgstoreOnAck(const char *acker, const char *sender, uint16_t nnn)
{
    g_ms_ack.push_back(MsAckCall{acker ? acker : "", sender ? sender : "", nnn});
}

bool pnRxIsRepeat(const struct aprsMessage &aprsmsg, uint8_t msg_type)
{
    (void)aprsmsg; (void)msg_type;
    return g_ms_pn_repeat;
}

// ---------------------------------------------------------------------------
// U1 ordered sink log (test plan 4.4, section 9.1). The vectors above record
// each sink's OWN call history for the named Unity cases to assert on; this
// log additionally records EVERY sink call, from every stub below, into one
// timeline in call order -- the interleaving the separate vectors lose. Read
// by the corpus dump further down; not used by the named cases above.
//
// Deliberately NOT recorded here (see the corpus-dump section's comment for
// why): raw Serial output (the mlog() lines of the real
// handlers carry the uptime and this test has no interception point for
// Serial's mock without touching test/support, which is out of this file
// set) and checkOwnTx() (a pure read, not a sink).
// ---------------------------------------------------------------------------

struct SinkCall
{
    std::string sink;
    std::string detail;
};
static std::vector<SinkCall> g_sink_log;

// TSV is the wire format below (NNN\tSINK\tdetail); a raw '\t'/'\n' from an
// input string (call sign, tail, src_type -- none is expected to carry one
// today) would otherwise split a line silently. Cheap defensive escaping,
// not exercised by any corpus file today.
static std::string sink_sanitize(const std::string &s)
{
    std::string out;
    out.reserve(s.size());
    for (char c : s)
    {
        if (c == '\t') out += "\\t";
        else if (c == '\n') out += "\\n";
        else if (c == '\r') out += "\\r";
        else out.push_back(c);
    }
    return out;
}

static std::string sink_hex(const uint8_t *data, size_t len)
{
    static const char digits[] = "0123456789abcdef";
    std::string out;
    out.reserve(len * 3);
    for (size_t i = 0; i < len; i++)
    {
        if (i) out.push_back(' ');
        out.push_back(digits[(data[i] >> 4) & 0xF]);
        out.push_back(digits[data[i] & 0xF]);
    }
    return out;
}

static void record_sink(const char *sink, const std::string &detail)
{
    g_sink_log.push_back(SinkCall{sink, sink_sanitize(detail)});
}

void logRxDropUnconfigured(const char *call)
{
    g_dropped.push_back(call ? call : "(null)");
    record_sink("DROP", call ? call : "(null)");
}

// BLK-01: the handlers call logRxDropBlocked() + isBlockedFrame(); the env
// links the real src/blocked_calls.cpp.
static std::vector<std::string> g_blocked_drops;
void logRxDropBlocked(const char *path)
{
    g_blocked_drops.push_back(path ? path : "(null)");
}

void printBuffer_aprs(PktDir dir, const char *via, struct aprsMessage &aprsMessage, const PktRx *rx)
{
    PrintedAprs p;
    p.source = aprsMessage.msg_source_call;
    p.via = std::string(dir == PKT_RX ? "rx:" : "tx:") + via + (rx ? "+rx" : "");
    // C7: the RX-UDP debug line prints the source/destination path as they are at this point;
    // the destination path is reset to the destination call before it (MeshCom 5, Stufe 3).
    p.src_path = aprsMessage.msg_source_path;
    p.dst_path = aprsMessage.msg_destination_path;
    p.dst_call = aprsMessage.msg_destination_call;
    g_printed.push_back(p);
    record_sink("PRINT", "source=" + p.source + " src_path=" + p.src_path + " dst=" + p.dst_call +
                         " dst_path=" + p.dst_path + " via=" + p.via);
}

void addBLEOutBuffer(uint8_t *buffer, uint16_t len)
{
    g_ble.emplace_back(buffer, buffer + len);
    std::string detail = "len=" + std::to_string(len);
    if (len) detail += " " + sink_hex(buffer, len);
    record_sink("BLE", detail);
}

void resetMeshComUDP() { g_reset_udp++; record_sink("RESET", "-"); }

int checkOwnTx(unsigned int msg_id)
{
    for (size_t i = 0; i < g_own_tx_known.size(); i++)
        if (g_own_tx_known[i] == msg_id)
            return (int)i;
    return -1;
}

// setOwnMsgStatus(): the one write path of own_msg_id[idx][4] on hardware
// (loop_functions.cpp, web GUI tick fix). Modelled as the plain slot write the
// handlers did before, so the ACK/HELD assertions below keep reading own_msg_id.
void setOwnMsgStatus(int idx, uint8_t state)
{
    if (idx >= 0 && idx < MAX_RING)
        own_msg_id[idx][4] = state;
}

void insertOwnTx(unsigned int id)
{
    g_insert_calls.push_back(id);
    g_own_tx_known.push_back(id);
    char buf[32];
    snprintf(buf, sizeof(buf), "id=%x", id);
    record_sink("TXRING", buf);
}

String convertCallToShort(char callsign[10])
{
    String s(callsign);
    if (s.length() > 5)
        s = s.substring(0, 5);
    return s;
}

// bool, not void: see the drift note in test/support/nrf52/WisBlock-API.h --
// ESP32 declares this void, nRF52 bool, and the mangled name cannot tell them
// apart. Neither call site reads the result.
bool save_settings(void) { g_save_settings_calls++; record_sink("SAVESETTINGS", "-"); return true; }

void sendDisplayText(struct aprsMessage &aprsmsg, int16_t rssi, int8_t snr)
{
    (void)rssi; (void)snr;
    g_display_dest_path.push_back(aprsmsg.msg_destination_path);
    g_sendDisplayText_calls++;
    record_sink("DISPLAYTEXT", "-");
}

void sendDisplayPosition(struct aprsMessage &aprsmsg, int16_t rssi, int8_t snr)
{
    (void)rssi; (void)snr;
    g_display_dest_path.push_back(aprsmsg.msg_destination_path);
    g_sendDisplayPosition_calls++;
    record_sink("DISPLAYPOS", "-");
}

// Signature since the 2026-09-25 upstream merge (KISS #1151): returns the new
// msg_id and takes an optional foreign source call. Neither frame handler
// passes one; the stub returns 0 (no id), which neither handler reads.
unsigned int SendAckMessage(String dest_call, unsigned int iAckId, const char *src_override)
{
    (void)src_override;
    g_ack_dest.push_back(dest_call.c_str());
    g_ack_ids.push_back(iAckId);
    char buf[96];
    snprintf(buf, sizeof(buf), "dest=%s id=%x", dest_call.c_str(), iAckId);
    record_sink("ACK", buf);
    return 0;
}

void sendExtern(bool bUDP, char *src_type, uint8_t *buffer, uint16_t buflen, int16_t rssi, int8_t snr)
{
    (void)rssi; (void)snr;
    ExternCall c;
    c.bUDP = bUDP;
    c.src_type = src_type ? src_type : "";
    c.bytes.assign(buffer, buffer + buflen);
    c.buflen_arg = buflen;
    g_extern.push_back(c);
    std::string detail = std::string("bUDP=") + (bUDP ? "1" : "0") +
                          " src_type=" + c.src_type + " len=" + std::to_string(buflen);
    if (buflen) detail += " " + sink_hex(buffer, buflen);
    record_sink("EXTERN", detail);
}

// DR-18 part 2: real definition lives in extudp_functions.cpp, which this
// native env does not build (build_src_filter has neither the TU nor an
// ArduinoJson lib_dep) -- stubbed here exactly like sendExtern() above.
// N2 (EXTUDP-STATUS-01): deferred mirror of a BLE status frame; the real one is in
// extudp_functions.cpp. Recorded separately from g_extern_ack (no record_sink line, so
// the sink log, and with it the U1 corpus dumps, sees no new traffic).
struct ExternMirrorCall { bool fromRadio; uint32_t msg_id; uint8_t status; std::string from; std::string via; };
static std::vector<ExternMirrorCall> g_extern_mirror;
void externAckMirror(bool fromRadio, uint32_t msg_id, uint8_t status, const char *from, const char *via)
{
    g_extern_mirror.push_back(ExternMirrorCall{fromRadio, msg_id, status, from ? from : "", via ? via : ""});
}

void queueExternAck(uint32_t msg_id, uint8_t status, const char *from, const char *via)
{
    ExternAckCall c;
    c.msg_id = msg_id;
    c.status = status;
    c.from = from ? from : "";
    c.via = via ? via : "";
    g_extern_ack.push_back(c);
    char buf[96];
    snprintf(buf, sizeof(buf), "msg_id=%08X status=%u from=%s via=%s",
             msg_id, (unsigned)status, c.from.c_str(), c.via.c_str());
    record_sink("EXTERNACK", buf);
}

// ---------------------------------------------------------------------------
// Corpus builders
// ---------------------------------------------------------------------------

// Real UDP receive buffer is a fixed UDP_TX_BUF_SIZE/500-byte slab regardless
// of the actual datagram length -- both handlers memset/write past a short
// packetSize (ESP32 zeroes the whole UDP_TX_BUF_SIZE at the end of the GATE
// branch). Every working buffer below is sized with headroom for that, never
// just the logical frame length.
static const size_t BUF_CAP = UDP_TX_BUF_SIZE + 64;

static void copy_into(uint8_t *dst, const uint8_t *tmpl, uint16_t len)
{
    memset(dst, 0, BUF_CAP);
    memcpy(dst, tmpl, len);
}

// Builds the APRS frame only (no GATE indicator). Field set taken from
// test_udp_send_twin.cpp's build_frame(): encodeAPRS() reads msg_source_path
// / msg_destination_path, not the _call fields. Destination "9" is the bench
// group; never "*" (2026-09-11 incident). Source is always a DK5EN-* bench
// call, never a foreign or "XX0XXX" one except where the RX-01 drift test
// deliberately needs the factory default as the SOURCE of an inbound frame.
static uint16_t build_frame(uint8_t *out, const char *src, const char *dest,
                            char msgType, const char *payload, uint32_t msg_id = 0x4711)
{
    struct aprsMessage m;
    initAPRS(m, msgType);
    m.msg_id = msg_id;
    m.max_hop = 3;
    m.msg_server = true;
    mcSet(m.msg_source_path, sizeof(m.msg_source_path), src);
    mcSet(m.msg_destination_path, sizeof(m.msg_destination_path), dest);
    mcSet(m.msg_payload, sizeof(m.msg_payload), payload);
    return encodeAPRS(out, m);
}

static uint16_t build_gate_datagram(uint8_t *out, const char *src, const char *dest,
                                    char msgType, const char *payload, uint32_t msg_id = 0x4711)
{
    memcpy(out, "GATE", 4);
    uint16_t flen = build_frame(out + 4, src, dest, msgType, payload, msg_id);
    return 4 + flen;
}

// A GATE datagram with an unrecognised msg_type byte and a raw (non-APRS)
// body -- for the EXTUDP-gate drift, which fires (or doesn't) before either
// handler ever tries to decode anything.
static uint16_t build_gate_raw(uint8_t *out, uint8_t msg_type, uint8_t fill, uint16_t bodylen)
{
    memcpy(out, "GATE", 4);
    out[4] = msg_type;
    memset(out + 5, fill, bodylen);
    return 5 + bodylen;
}

static uint16_t build_conf_datagram(uint8_t *out, const char *call, const char *shortname = nullptr)
{
    memcpy(out, "CONF", 4);
    uint16_t n = 4;
    out[n++] = 0x00;
    uint8_t clen = (uint8_t)strlen(call);
    out[n++] = clen;
    memcpy(out + n, call, clen);
    n += clen;
    if (shortname)
    {
        out[n++] = 0x01;
        uint8_t slen = (uint8_t)strlen(shortname);
        out[n++] = slen;
        memcpy(out + n, shortname, slen);
        n += slen;
    }
    return n;
}

static uint16_t build_beat_datagram(uint8_t *out)
{
    memcpy(out, "BEAT", 4);
    // Trailing bytes are irrelevant to dispatch; sample content from the
    // TODO comment both handlers carry above their BEAT branch.
    static const uint8_t tail[] = {0x00, 0x09, 'O', 'E', '1', 'K', 'F', 'R'};
    memcpy(out + 4, tail, sizeof(tail));
    return 4 + sizeof(tail);
}

// ---------------------------------------------------------------------------
// Reset. Full state: settings, both file-scope blocks, the shared dedup
// ring (dedup_functions.cpp) and the shared TX ring (txring_functions.cpp) --
// every test starts from an identical, empty world on BOTH sides.
// ---------------------------------------------------------------------------

static void recorder_reset()
{
    g_printed.clear();
    g_dropped.clear();
    g_ble.clear();
    g_reset_udp = 0;
    g_ack_ids.clear();
    g_ack_dest.clear();
    g_save_settings_calls = 0;
    g_sendDisplayText_calls = 0;
    g_sendDisplayPosition_calls = 0;
    g_display_dest_path.clear();
    g_kiss.clear();
    g_extern.clear();
    g_extern_ack.clear();
    g_extern_mirror.clear();
    g_sink_log.clear();
    g_own_tx_known.clear();
    g_insert_calls.clear();
    g_ring_stop_calls.clear();
    g_sto_holder_note_calls.clear();
    g_sto_holder_clear_calls.clear();
    g_sto_holder_note_return = true;
    g_ms_store.clear();
    g_ms_ack.clear();
    g_ms_mode_own = false;
    g_ms_pn_repeat = false;

    udp_is_busy = false;
    last_upd_timer = 0;
    hb_warn_logged = false;
    hasExternIPaddress = false;
    strSource_call = "";
    had_initial_udp_conn = false;
    node_hostip = IPAddress(44, 143, 8, 143);

    neth = NrfETH();
    bUDPLOG = false;

    bEXTUDP = false;
    bDisplayInfo = false;
    bDisplayLog = false;
    bDisplayCont = false;
    bLED_ORANGE = false;
    bNoMSGtoALL = false;
    bGATEWAY_NOPOS = false;
    bGATEWAY = false;
    bDEBUG = false;
    bVIA = false;
    bKISS = false;
    bDisplayRetx = false;
    isPhoneReady = 1;
    msg_counter = 0;
    memset(own_msg_id, 0, sizeof(own_msg_id));
    rebootAuto = 0;
    memset(RcvBuffer, 0, sizeof(RcvBuffer));
    stat_newid = 0;

    memset(&meshcom_settings, 0, sizeof(meshcom_settings));
    snprintf(meshcom_settings.node_call, sizeof(meshcom_settings.node_call), "DK5EN-1");
    snprintf(meshcom_settings.node_short, sizeof(meshcom_settings.node_short), "DK5E1");

    // Shared dedup ring (dedup_functions.cpp) -- is_new_packet() scans every
    // slot regardless of the write pointer, so a stale id from a previous
    // test would otherwise read back as "already seen" here.
    memset(ringBufferLoraRX, 0, sizeof(ringBufferLoraRX));
    loraWrite.store(0);

    // Shared TX ring (txring_functions.cpp).
    memset(ringBuffer, 0, sizeof(ringBuffer));

    // Stage 2.1 dedup table + stage 0.2 re-ACK rate limiter -- both process-
    // global, shared by every test in this binary the moment the RX-decode
    // hookup calls them.
    dmDedupReset();
    reackLimiterReset();

    Serial.clear();
    mc_test_set_millis(1000);
}

void setUp(void) { recorder_reset(); }
void tearDown(void) {}

// ===========================================================================
// AGREEMENT: what both sides must keep doing identically
// ===========================================================================

static void test_agreement_gate_text_message_decodes_and_relays_on_both(void)
{
    uint8_t tmpl[BUF_CAP];
    memset(tmpl, 0, sizeof(tmpl));
    uint16_t len = build_gate_datagram(tmpl, "DK5EN-2", "9", ':', "hallo welt", 0x1001);

    for (int side = 0; side < 2; side++)
    {
        const char *name = side ? "nrf52" : "esp32";
        recorder_reset();
        bDisplayInfo = true;
        bDisplayLog = true;

        uint8_t buf[BUF_CAP];
        copy_into(buf, tmpl, len);
        int depth0 = txRingDepth();

        int rc = side ? handleUdpFrame_nrf52(buf, len, IPAddress(1, 2, 3, 4))
                      : (handleUdpFrame_esp32(buf, len, IPAddress(1, 2, 3, 4)), 0);
        (void)rc;

        char msg[80];
        snprintf(msg, sizeof(msg), "%s: decode did not print", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(1, (int)g_printed.size(), msg);
        snprintf(msg, sizeof(msg), "%s: wrong source call decoded", name);
        TEST_ASSERT_EQUAL_STRING_MESSAGE("DK5EN-2", g_printed[0].source.c_str(), msg);
        TEST_ASSERT_EQUAL_STRING_MESSAGE("rx:udp", g_printed[0].via.c_str(), msg);

        snprintf(msg, sizeof(msg), "%s: sendDisplayText not called", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(1, g_sendDisplayText_calls, msg);

        // Both suppress the SECOND (dedup-block) addBLEOutBuffer via
        // bBLELoopOut=false in this branch -- exactly one BLE frame out.
        snprintf(msg, sizeof(msg), "%s: unexpected addBLEOutBuffer count", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(1, (int)g_ble.size(), msg);

        snprintf(msg, sizeof(msg), "%s: fresh id must relay to the TX ring", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(depth0 + 1, txRingDepth(), msg);

        snprintf(msg, sizeof(msg), "%s: insertOwnTx not called", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(1, (int)g_insert_calls.size(), msg);
        snprintf(msg, sizeof(msg), "%s: insertOwnTx got the wrong msg_id", name);
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(0x1001, g_insert_calls[0], msg);

        // the gateway line of the injected frame, the same on both sides
        snprintf(msg, sizeof(msg), "%s: no gw.pkt line for the frame queued to radio", name);
        TEST_ASSERT_NOT_NULL_MESSAGE(strstr(Serial.captured().c_str(), " I gw.pkt dir=down msg=00001001 type=: hop="), msg);
    }
}

// GWRX-01: with --nbrrelay on, a server text frame is queued as an NBR relay
// slot (kind RELAY, need from the matrix) so the overhear scan in OnRxDone can
// release it. The matrix must see the path AS RECEIVED, without the own call
// both handlers append; with --nbrrelay off it is never asked.
static int find_udp_rx_slot(void)
{
    for (int i = 0; i < MAX_RING; i++)
        if (ringBuffer[i][0] > 0 && ringSource[i] == 'g')
            return i;
    return -1;
}

static void test_gwrx01_server_text_queues_as_nbr_relay_on_both(void)
{
    uint8_t tmpl[BUF_CAP];
    memset(tmpl, 0, sizeof(tmpl));
    uint16_t len = build_gate_datagram(tmpl, "DK5EN-2", "9", ':', "hallo gwrx", 0x1003);

    for (int side = 0; side < 2; side++)
    {
        const char *name = side ? "nrf52" : "esp32";
        char msg[96];
        for (int pass = 0; pass < 2; pass++)
        {
            recorder_reset();
            bNBRRELAY = (pass == 1);
            g_nbr_need_calls = 0;
            g_nbr_need_path.clear();
            g_nbr_need = NbrNeed();
            g_nbr_need.need = nbrMaskNone();
            g_nbr_need.alone = nbrMaskNone();
            g_nbr_need.inferred = nbrMaskNone();
            nbrMaskSet(g_nbr_need.need, 3);
            g_nbr_need.known = true;
            g_nbr_lines.clear();
            bNBRDEBUG = (pass == 1);

            uint8_t buf[BUF_CAP];
            copy_into(buf, tmpl, len);
            if (side)
                handleUdpFrame_nrf52(buf, len, IPAddress(1, 2, 3, 4));
            else
                handleUdpFrame_esp32(buf, len, IPAddress(1, 2, 3, 4));
            collect_nbr_lines();

            int slot = find_udp_rx_slot();
            snprintf(msg, sizeof(msg), "%s pass %d: no udp_rx slot queued", name, pass);
            TEST_ASSERT_TRUE_MESSAGE(slot >= 0, msg);
            snprintf(msg, sizeof(msg), "%s pass %d: status must stay DONE", name, pass);
            TEST_ASSERT_EQUAL_HEX8_MESSAGE(RING_STATUS_DONE, ringBuffer[slot][1], msg);

            if (pass == 0)
            {
                snprintf(msg, sizeof(msg), "%s: --nbrrelay off must not ask the matrix", name);
                TEST_ASSERT_EQUAL_INT_MESSAGE(0, g_nbr_need_calls, msg);
                snprintf(msg, sizeof(msg), "%s: --nbrrelay off must keep kind OTHER", name);
                TEST_ASSERT_EQUAL_UINT8_MESSAGE(RING_KIND_OTHER, ringKind[slot] & 0x7F, msg);
            }
            else
            {
                snprintf(msg, sizeof(msg), "%s: matrix not asked once", name);
                TEST_ASSERT_EQUAL_INT_MESSAGE(1, g_nbr_need_calls, msg);
                snprintf(msg, sizeof(msg), "%s: matrix must get the path without the own call", name);
                TEST_ASSERT_EQUAL_STRING_MESSAGE("DK5EN-2", g_nbr_need_path.c_str(), msg);
                snprintf(msg, sizeof(msg), "%s: server text must queue as RELAY", name);
                TEST_ASSERT_EQUAL_UINT8_MESSAGE(RING_KIND_RELAY, ringKind[slot] & 0x7F, msg);
                snprintf(msg, sizeof(msg), "%s: need not carried into the slot", name);
                TEST_ASSERT_TRUE_MESSAGE(nbrMaskEqual(ringNeed[slot], g_nbr_need.need), msg);
                // Same NEED line as rx_relay, keyed by msg_id, slot = the queued slot.
                snprintf(msg, sizeof(msg), "%s: exactly one NEED line expected", name);
                TEST_ASSERT_EQUAL_INT_MESSAGE(1, (int)g_nbr_lines.size(), msg);
                char want[48];
                snprintf(want, sizeof(want), "|00001003|T|B|");
                snprintf(msg, sizeof(msg), "%s: NEED line lacks id/typ/case", name);
                TEST_ASSERT_TRUE_MESSAGE(g_nbr_lines[0].rfind("[NBR]|NEED|", 0) == 0 &&
                                         g_nbr_lines[0].find(want) != std::string::npos, msg);
                snprintf(want, sizeof(want), "|%d|", slot);
                snprintf(msg, sizeof(msg), "%s: NEED line slot differs from the queued slot", name);
                TEST_ASSERT_TRUE_MESSAGE(g_nbr_lines[0].find(want) != std::string::npos, msg);
            }
        }
        bNBRRELAY = false;
        bNBRDEBUG = false;
    }
}

// A gateway hears our own PN retry copy k back from the server after it has
// left the dedup ring. The copy's id has bits 10-11 XORed; own_msg_id[] only
// knows the original. The own-TX check must fold the id back, or the node
// relays its own copy once more (insertOwnTx + addTxRingEntry "udp_rx").
static void test_regression_server_echo_of_own_pn_retry_copy_not_relayed_on_both(void)
{
    uint32_t orig = ((_GW_ID & 0x3FFFFFu) << 10) | 0x07u;   // as sendMessage() builds it
    uint32_t copy = orig ^ (1u << 10);                       // retry copy k=1

    uint8_t tmpl[BUF_CAP];
    memset(tmpl, 0, sizeof(tmpl));
    uint16_t len = build_gate_datagram(tmpl, "DK5EN-1", "DK5EN-2", ':', "hallo{7", copy);

    for (int side = 0; side < 2; side++)
    {
        const char *name = side ? "nrf52" : "esp32";
        recorder_reset();
        g_own_tx_known.push_back(orig);                      // we sent the original

        uint8_t buf[BUF_CAP];
        copy_into(buf, tmpl, len);
        int depth0 = txRingDepth();

        if (side)
            handleUdpFrame_nrf52(buf, len, IPAddress(1, 2, 3, 4));
        else
            handleUdpFrame_esp32(buf, len, IPAddress(1, 2, 3, 4));

        char msg[96];
        snprintf(msg, sizeof(msg), "%s: own retry copy was relayed to the TX ring", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(depth0, txRingDepth(), msg);
        snprintf(msg, sizeof(msg), "%s: own retry copy entered as foreign own-tx", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, (int)g_insert_calls.size(), msg);
    }
}

// Finding 7: the server reflects a message with OUR source call after the
// own-tx ring wrapped (checkOwnTx() no longer knows the id). It must not be
// queued as server traffic nor entered as foreign own-tx. A foreign source
// with the same shape still relays.
static void test_regression_server_reflection_of_own_source_not_queued_on_both(void)
{
    const char *srcs[] = {"DK5EN-1", "dk5en-1"};   // case-insensitive
    for (int variant = 0; variant < 2; variant++)
    for (int side = 0; side < 2; side++)
    {
        const char *name = side ? "nrf52" : "esp32";
        uint8_t tmpl[BUF_CAP];
        memset(tmpl, 0, sizeof(tmpl));
        uint16_t len = build_gate_datagram(tmpl, srcs[variant], "9", ':', "reflected", 0x3003);

        recorder_reset();
        uint8_t buf[BUF_CAP];
        copy_into(buf, tmpl, len);
        int depth0 = txRingDepth();
        if (side)
            handleUdpFrame_nrf52(buf, len, IPAddress(1, 2, 3, 4));
        else
            handleUdpFrame_esp32(buf, len, IPAddress(1, 2, 3, 4));

        char msg[96];
        snprintf(msg, sizeof(msg), "%s: own-source reflection reached the TX ring", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(depth0, txRingDepth(), msg);
        snprintf(msg, sizeof(msg), "%s: own-source reflection called insertOwnTx", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, (int)g_insert_calls.size(), msg);
    }

    // Dedup-ring slot accounting: a reflected own-source frame keeps exactly
    // ONE ring entry for its id (and one S2 stat_newid count) on both
    // platforms -- text and position alike. The esp32 0x21 branch already
    // inserts early; the own-source branch must not insert a second slot.
    {
        const char types[2] = {':', '!'};
        const char *payloads[2] = {"reflected", "4700.00N/01300.00E-test"};
        for (int t = 0; t < 2; t++)
        for (int side = 0; side < 2; side++)
        {
            const char *name = side ? "nrf52" : "esp32";
            const uint32_t id = 0x3010 + (uint32_t)t;
            uint8_t tmpl[BUF_CAP];
            memset(tmpl, 0, sizeof(tmpl));
            uint16_t len = build_gate_datagram(tmpl, "DK5EN-1", "9", types[t], payloads[t], id);

            recorder_reset();
            uint8_t buf[BUF_CAP];
            copy_into(buf, tmpl, len);
            if (side)
                handleUdpFrame_nrf52(buf, len, IPAddress(1, 2, 3, 4));
            else
                handleUdpFrame_esp32(buf, len, IPAddress(1, 2, 3, 4));

            int entries = 0;
            for (int i = 0; i < MAX_DEDUP_RING; i++)
            {
                uint32_t rid = (uint32_t)ringBufferLoraRX[i][0] | ((uint32_t)ringBufferLoraRX[i][1] << 8) |
                               ((uint32_t)ringBufferLoraRX[i][2] << 16) | ((uint32_t)ringBufferLoraRX[i][3] << 24);
                if (rid == id) entries++;
            }
            char msg[96];
            snprintf(msg, sizeof(msg), "%s %c: own-source reflection dedup-ring entries for its id", name, types[t]);
            TEST_ASSERT_EQUAL_INT_MESSAGE(1, entries, msg);
            snprintf(msg, sizeof(msg), "%s %c: own-source reflection stat_newid", name, types[t]);
            TEST_ASSERT_EQUAL_UINT32_MESSAGE(1, stat_newid.load(), msg);
        }
    }

    for (int side = 0; side < 2; side++)
    {
        const char *name = side ? "nrf52" : "esp32";
        uint8_t tmpl[BUF_CAP];
        memset(tmpl, 0, sizeof(tmpl));
        uint16_t len = build_gate_datagram(tmpl, "DK5EN-2", "9", ':', "foreign", 0x3004);

        recorder_reset();
        uint8_t buf[BUF_CAP];
        copy_into(buf, tmpl, len);
        int depth0 = txRingDepth();
        if (side)
            handleUdpFrame_nrf52(buf, len, IPAddress(1, 2, 3, 4));
        else
            handleUdpFrame_esp32(buf, len, IPAddress(1, 2, 3, 4));

        char msg[96];
        snprintf(msg, sizeof(msg), "%s: foreign source must still relay", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(depth0 + 1, txRingDepth(), msg);
        TEST_ASSERT_EQUAL_INT_MESSAGE(1, (int)g_insert_calls.size(), msg);
    }
}

// Slots of the dedup ring that hold this message id (the ring is cleared by recorder_reset()).
static int dedup_ring_entries(uint32_t id)
{
    int entries = 0;
    for (int i = 0; i < MAX_DEDUP_RING; i++)
    {
        uint32_t rid = (uint32_t)ringBufferLoraRX[i][0] | ((uint32_t)ringBufferLoraRX[i][1] << 8) |
                       ((uint32_t)ringBufferLoraRX[i][2] << 16) | ((uint32_t)ringBufferLoraRX[i][3] << 24);
        if (rid == id) entries++;
    }
    return entries;
}

static void test_regression_udp04_duplicate_server_position_no_second_ring_slot_on_both(void)
{
    // UDP-04: a repeated server position (0x21) must not write a second dedup-ring
    // slot nor count stat_newid again (the early insert is gated on bUdpMsgIsNew).
    // D2 (2026-11-27): the same on the nRF52 side, which inserts on receipt now too.
    for (int side = 0; side < 2; side++)
    {
        const char *name = side ? "nrf52" : "esp32";
        char msg[128];
        const uint32_t id = 0x3A04 + (uint32_t)side;
        uint8_t tmpl[BUF_CAP];
        memset(tmpl, 0, sizeof(tmpl));
        uint16_t len = build_gate_datagram(tmpl, "DK5EN-2", "9", '!', "4700.00N/01300.00E-test", id);

        recorder_reset();
        uint8_t buf[BUF_CAP];
        for (int k = 0; k < 2; k++)
        {
            copy_into(buf, tmpl, len);
            if (side) handleUdpFrame_nrf52(buf, len, IPAddress(1, 2, 3, 4));
            else      handleUdpFrame_esp32(buf, len, IPAddress(1, 2, 3, 4));
        }

        snprintf(msg, sizeof(msg), "%s UDP-04: duplicate 0x21 dedup-ring entries for its id", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(1, dedup_ring_entries(id), msg);
        snprintf(msg, sizeof(msg), "%s UDP-04: duplicate 0x21 stat_newid", name);
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(1, stat_newid.load(), msg);
    }
}

// D2 (operator decision 2026-11-27, option A): a new server position (0x21) enters the dedup
// ring at once on receipt, on both platforms -- also when it is then NOT relayed (the veto
// cases), so the RF copy via another relay is a duplicate. Before, only ESP32 did; the nRF52
// inserted at the relay decision alone and left a vetoed position out. Exactly one slot and one
// stat_newid per id in every case (no second insert from the relay / reflect branches).
static void test_regression_d2_server_position_enters_dedup_ring_on_receipt_on_both(void)
{
    struct Case { const char *name; const char *src; bool nopos; bool own_tx; bool relays; };
    static const Case cases[] = {
        {"relayed",              "DK5EN-2",   false, false, true },
        {"bGATEWAY_NOPOS veto",  "DK5EN-2",   true,  false, false},
        {"unconfigured source",  "XX0XXX-00", false, false, false},
        {"own tx known",         "DK5EN-2",   false, true,  false},
        {"own call reflected",   "DK5EN-1",   false, false, false},
    };
    for (int side = 0; side < 2; side++)
        for (size_t k = 0; k < sizeof(cases) / sizeof(cases[0]); k++)
        {
            const Case &c = cases[k];
            char msg[128];
            snprintf(msg, sizeof(msg), "%s / %s", side ? "nrf52" : "esp32", c.name);
            const uint32_t id = 0x7A00 + (uint32_t)side * 16 + (uint32_t)k;

            recorder_reset();
            bGATEWAY_NOPOS = c.nopos;
            if (c.own_tx) g_own_tx_known.push_back(id);

            uint8_t buf[BUF_CAP];
            memset(buf, 0, sizeof(buf));
            uint16_t len = build_gate_datagram(buf, c.src, "9", '!', "4700.00N/01300.00E-test", id);
            const int depth0 = txRingDepth();
            if (side) handleUdpFrame_nrf52(buf, len, IPAddress(1, 2, 3, 4));
            else      handleUdpFrame_esp32(buf, len, IPAddress(1, 2, 3, 4));

            TEST_ASSERT_EQUAL_INT_MESSAGE(1, dedup_ring_entries(id), msg);
            TEST_ASSERT_EQUAL_UINT32_MESSAGE(1, stat_newid.load(), msg);
            TEST_ASSERT_EQUAL_INT_MESSAGE(depth0 + (c.relays ? 1 : 0), txRingDepth(), msg);

            // the repeat is a duplicate: no second slot, no relay
            memset(buf, 0, sizeof(buf));
            len = build_gate_datagram(buf, c.src, "9", '!', "4700.00N/01300.00E-test", id);
            if (side) handleUdpFrame_nrf52(buf, len, IPAddress(1, 2, 3, 4));
            else      handleUdpFrame_esp32(buf, len, IPAddress(1, 2, 3, 4));
            TEST_ASSERT_EQUAL_INT_MESSAGE(1, dedup_ring_entries(id), msg);
            TEST_ASSERT_EQUAL_UINT32_MESSAGE(1, stat_newid.load(), msg);
            TEST_ASSERT_EQUAL_INT_MESSAGE(depth0 + (c.relays ? 1 : 0), txRingDepth(), msg);
        }
    bGATEWAY_NOPOS = false;
}

// TXP-02: a DM to the gateway's own call received over UDP is handled locally (never relayed to
// LoRa), but its id must still enter the dedup ring exactly once, so the later LoRa copy of the
// same id is a duplicate and is not uploaded to the server again.
static void test_regression_txp02_udp_own_call_dm_enters_dedup_ring_on_both(void)
{
    for (int side = 0; side < 2; side++)
    {
        const char *name = side ? "nrf52" : "esp32";
        const uint32_t id = 0x3020 + (uint32_t)side;
        uint8_t tmpl[BUF_CAP];
        memset(tmpl, 0, sizeof(tmpl));
        uint16_t len = build_gate_datagram(tmpl, "DK5EN-2", "DK5EN-1", ':', "hello{011", id);

        recorder_reset();
        uint8_t buf[BUF_CAP];
        copy_into(buf, tmpl, len);
        int depth0 = txRingDepth();
        if (side)
            handleUdpFrame_nrf52(buf, len, IPAddress(1, 2, 3, 4));
        else
            handleUdpFrame_esp32(buf, len, IPAddress(1, 2, 3, 4));

        char msg[112];
        snprintf(msg, sizeof(msg), "%s: own-call DM must not be relayed to LoRa", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(depth0, txRingDepth(), msg);

        int entries = 0;
        for (int i = 0; i < MAX_DEDUP_RING; i++)
        {
            uint32_t rid = (uint32_t)ringBufferLoraRX[i][0] | ((uint32_t)ringBufferLoraRX[i][1] << 8) |
                           ((uint32_t)ringBufferLoraRX[i][2] << 16) | ((uint32_t)ringBufferLoraRX[i][3] << 24);
            if (rid == id) entries++;
        }
        snprintf(msg, sizeof(msg), "%s: TXP-02 own-call UDP DM dedup-ring entries for its id", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(1, entries, msg);

        // The LoRa copy of the same id must now be a duplicate.
        uint8_t mid[4] = {(uint8_t)id, (uint8_t)(id >> 8), (uint8_t)(id >> 16), (uint8_t)(id >> 24)};
        snprintf(msg, sizeof(msg), "%s: TXP-02 LoRa copy of the UDP DM id must be a duplicate", name);
        TEST_ASSERT_FALSE_MESSAGE(is_new_packet(mid), msg);
    }
}

// Server mailbox repeat of a PM: our own call first, a second call behind it
// (`BEN,MBX>ANNA`). The own gateway puts it on LoRa as a plain server frame.
static const char *MBX_PATH = "DK5EN-1,DK5EN-99";
static const char *MBX_TEXT = "[25.12. 09:00] Hallo{017";

static void feed_side(int side, const uint8_t *tmpl, uint16_t len)
{
    uint8_t buf[BUF_CAP];
    copy_into(buf, tmpl, len);
    if (side) handleUdpFrame_nrf52(buf, len, IPAddress(1, 2, 3, 4));
    else      handleUdpFrame_esp32(buf, len, IPAddress(1, 2, 3, 4));
}

static int dedup_entries(uint32_t id)
{
    int entries = 0;
    for (int i = 0; i < MAX_DEDUP_RING; i++)
    {
        uint32_t rid = (uint32_t)ringBufferLoraRX[i][0] | ((uint32_t)ringBufferLoraRX[i][1] << 8) |
                       ((uint32_t)ringBufferLoraRX[i][2] << 16) | ((uint32_t)ringBufferLoraRX[i][3] << 24);
        if (rid == id) entries++;
    }
    return entries;
}

static void test_mailbox_own_echo_queued_as_plain_server_frame_on_both(void)
{
    uint8_t tmpl[BUF_CAP];
    memset(tmpl, 0, sizeof(tmpl));
    uint16_t len = build_gate_datagram(tmpl, MBX_PATH, "DK5EN-2", ':', MBX_TEXT, 0x4001);

    for (int side = 0; side < 2; side++)
    {
        const char *name = side ? "nrf52" : "esp32";
        recorder_reset();
        bDisplayLog = true;
        int depth0 = txRingDepth();
        feed_side(side, tmpl, len);

        TEST_ASSERT_EQUAL_INT_MESSAGE(depth0 + 1, txRingDepth(), name);
        int slot = find_udp_rx_slot();
        TEST_ASSERT_TRUE_MESSAGE(slot >= 0, name);
        TEST_ASSERT_EQUAL_HEX8_MESSAGE(RING_STATUS_DONE, ringBuffer[slot][1], name);
        TEST_ASSERT_EQUAL_UINT8_MESSAGE(RING_KIND_OTHER, ringKind[slot] & 0x7F, name);

        uint8_t frame[UDP_TX_BUF_SIZE] = {0};
        memcpy(frame, ringBuffer[slot] + 2, ringBuffer[slot][0]);
        struct aprsMessage m;
        TEST_ASSERT_EQUAL_HEX16_MESSAGE(':', decodeAPRS(frame, ringBuffer[slot][0], m, false), name);
        TEST_ASSERT_EQUAL_STRING_MESSAGE("DK5EN-1,DK5EN-99,DK5EN-1", m.msg_source_path, name);
        TEST_ASSERT_EQUAL_STRING_MESSAGE("DK5EN-2", m.msg_destination_call, name);
        TEST_ASSERT_EQUAL_STRING_MESSAGE(MBX_TEXT, m.msg_payload, name);
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(0x4001, m.msg_id, name);
        TEST_ASSERT_TRUE_MESSAGE(m.msg_server, name);
        TEST_ASSERT_NOT_NULL_MESSAGE(strstr(Serial.captured().c_str(), " I gw.pkt dir=down why=mailbox msg=00004001"), name);
        TEST_ASSERT_NULL_MESSAGE(strstr(Serial.captured().c_str(), "why=own_echo"), name);
    }
}

static void test_mailbox_repeat_has_no_local_effect_and_one_dedup_entry_on_both(void)
{
    uint8_t tmpl[BUF_CAP];
    memset(tmpl, 0, sizeof(tmpl));
    uint16_t len = build_gate_datagram(tmpl, MBX_PATH, "DK5EN-2", ':', MBX_TEXT, 0x4002);

    for (int side = 0; side < 2; side++)
    {
        const char *name = side ? "nrf52" : "esp32";
        recorder_reset();
        int depth0 = txRingDepth();
        for (int pass = 0; pass < 2; pass++)
        {
            feed_side(side, tmpl, len);
            TEST_ASSERT_EQUAL_INT_MESSAGE(depth0 + 1, txRingDepth(), name);
            TEST_ASSERT_EQUAL_INT_MESSAGE(0, g_sendDisplayText_calls, name);
            TEST_ASSERT_EQUAL_INT_MESSAGE(0, (int)g_ble.size(), name);
            TEST_ASSERT_EQUAL_INT_MESSAGE(0, (int)g_insert_calls.size(), name);
            TEST_ASSERT_EQUAL_INT_MESSAGE(0, (int)g_ack_ids.size(), name);
            TEST_ASSERT_EQUAL_INT_MESSAGE(1, dedup_entries(0x4002), name);
            TEST_ASSERT_EQUAL_UINT32_MESSAGE(1, stat_newid.load(), name);
        }
    }
}

static void test_mailbox_own_echo_still_refused_otherwise_on_both(void)
{
    const uint32_t own_id = (((_GW_ID >> 2) & 0xFFFFFu) << 12) | 0x17u;
    const std::string too_long = std::string(205, 'x') + "{017";   // fits as received, not with the own call appended
    const struct { const char *what, *src, *dest; char type; const char *payload; uint32_t id; } c[] = {
        {"one call",       "DK5EN-1",                   "DK5EN-2", ':', MBX_TEXT, 0x4100},
        {"own call twice", "DK5EN-1,DK5EN-1",           "DK5EN-2", ':', MBX_TEXT, 0x4101},
        {"lowercase (decoder refuses)", "DK5EN-1,dk5en-1", "DK5EN-2", ':', MBX_TEXT, 0x410B},
        {"too long for LoRa", MBX_PATH,                 "DK5EN-2", ':', too_long.c_str(), 0x410C},
        {"three calls",    "DK5EN-1,DK5EN-98,DK5EN-99", "DK5EN-2", ':', MBX_TEXT, 0x4102},
        {"last call *",    "DK5EN-1,*",                 "DK5EN-2", ':', MBX_TEXT, 0x4103},
        {"group",          MBX_PATH,                    "9",       ':', MBX_TEXT, 0x4104},
        {"broadcast",      MBX_PATH,                    "*",       ':', MBX_TEXT, 0x4105},
        {"to own call",    MBX_PATH,                    "DK5EN-1", ':', MBX_TEXT, 0x4106},
        {"position",       MBX_PATH,                    "DK5EN-2", '!', MBX_TEXT, 0x4107},
        {"HEY",            MBX_PATH,                    "DK5EN-2", '@', MBX_TEXT, 0x4108},
        {"no {NNN",        MBX_PATH,                    "DK5EN-2", ':', "Hallo",  0x4109},
        {"own node id",    MBX_PATH,                    "DK5EN-2", ':', MBX_TEXT, own_id},
    };

    for (size_t i = 0; i < sizeof(c) / sizeof(c[0]); i++)
    for (int side = 0; side < 2; side++)
    {
        uint8_t tmpl[BUF_CAP];
        memset(tmpl, 0, sizeof(tmpl));
        uint16_t len = build_gate_datagram(tmpl, c[i].src, c[i].dest, c[i].type, c[i].payload, c[i].id);
        recorder_reset();
        int depth0 = txRingDepth();
        feed_side(side, tmpl, len);
        TEST_ASSERT_EQUAL_INT_MESSAGE(depth0, txRingDepth(), c[i].what);
    }

    // UDP-to-LoRa off: an unconfigured source. The TX ring refuses an
    // unconfigured node on its own, so the log line is the witness.
    uint8_t tmpl[BUF_CAP];
    memset(tmpl, 0, sizeof(tmpl));
    uint16_t len = build_gate_datagram(tmpl, "XX0XXX-00,DK5EN-99", "DK5EN-2", ':', MBX_TEXT, 0x410A);
    for (int side = 0; side < 2; side++)
    {
        recorder_reset();
        snprintf(meshcom_settings.node_call, sizeof(meshcom_settings.node_call), "XX0XXX-00");
        bDisplayLog = true;
        int depth0 = txRingDepth();
        feed_side(side, tmpl, len);
        TEST_ASSERT_EQUAL_INT_MESSAGE(depth0, txRingDepth(), "UDP-to-LoRa off");
        TEST_ASSERT_NULL_MESSAGE(strstr(Serial.captured().c_str(), "why=mailbox"), "UDP-to-LoRa off");
    }
}

static void test_mailbox_repeat_does_not_ask_neighbour_matrix_on_both(void)
{
    uint8_t tmpl[BUF_CAP];
    memset(tmpl, 0, sizeof(tmpl));
    uint16_t len = build_gate_datagram(tmpl, MBX_PATH, "DK5EN-2", ':', MBX_TEXT, 0x4003);

    for (int side = 0; side < 2; side++)
    {
        const char *name = side ? "nrf52" : "esp32";
        recorder_reset();
        bNBRRELAY = true;
        g_nbr_need_calls = 0;
        feed_side(side, tmpl, len);
        bNBRRELAY = false;

        int slot = find_udp_rx_slot();
        TEST_ASSERT_TRUE_MESSAGE(slot >= 0, name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, g_nbr_need_calls, name);
        TEST_ASSERT_EQUAL_UINT8_MESSAGE(RING_KIND_OTHER, ringKind[slot] & 0x7F, name);
    }
}

// A full ring pushes the queued repeat out again: it must not be reported as a
// failed message of ours (FNK-01).
static void test_mailbox_repeat_evicted_is_not_reported_as_own_on_both(void)
{
    uint8_t tmpl[BUF_CAP];
    memset(tmpl, 0, sizeof(tmpl));
    uint16_t len = build_gate_datagram(tmpl, MBX_PATH, "DK5EN-2", ':', MBX_TEXT, 0x4004);
    const uint8_t ack[12] = {MSG_TYPE_ACK, 1, 2, 3, 4, 0, 0, 0, 0, 0, 0, 0};

    for (int side = 0; side < 2; side++)
    {
        const char *name = side ? "nrf52" : "esp32";
        recorder_reset();
        TxEvictedOwn ev;
        while (txRingTakeEvictedOwn(&ev)) {}
        feed_side(side, tmpl, len);
        TEST_ASSERT_TRUE_MESSAGE(find_udp_rx_slot() >= 0, name);

        for (int i = 0; i < MAX_RING; i++)   // the last one evicts the repeat
            addTxRingEntry(ack, sizeof(ack), RING_STATUS_DONE, "test", 0);

        TEST_ASSERT_EQUAL_INT_MESSAGE(-1, find_udp_rx_slot(), name);
        TEST_ASSERT_FALSE_MESSAGE(txRingTakeEvictedOwn(&ev), name);
    }
}

static void test_agreement_dedup_blocks_repeat_relay_on_both(void)
{
    uint8_t tmpl[BUF_CAP];
    memset(tmpl, 0, sizeof(tmpl));
    uint16_t len = build_gate_datagram(tmpl, "DK5EN-2", "9", ':', "repeat me", 0x2002);

    for (int side = 0; side < 2; side++)
    {
        const char *name = side ? "nrf52" : "esp32";
        recorder_reset();

        uint8_t buf[BUF_CAP];
        int depth0 = txRingDepth();

        copy_into(buf, tmpl, len);
        if (side) handleUdpFrame_nrf52(buf, len, IPAddress(1, 2, 3, 4));
        else      handleUdpFrame_esp32(buf, len, IPAddress(1, 2, 3, 4));
        int depth1 = txRingDepth();

        char msg[96];
        snprintf(msg, sizeof(msg), "%s: first (fresh) frame must relay", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(depth0 + 1, depth1, msg);

        copy_into(buf, tmpl, len);   // same msg_id -- a genuine repeat
        if (side) handleUdpFrame_nrf52(buf, len, IPAddress(1, 2, 3, 4));
        else      handleUdpFrame_esp32(buf, len, IPAddress(1, 2, 3, 4));
        int depth2 = txRingDepth();

        snprintf(msg, sizeof(msg), "%s: repeat of the same msg_id must not relay again", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(depth1, depth2, msg);
    }
}

static void test_agreement_extudp_forward_ahead_of_dedup_gate_on_both(void)
{
    // DR-18 (drift-matrix.csv row, ordering clause): the EXTUDP forward
    // must stay AHEAD of is_new_packet() on both platforms, so a DUPLICATE
    // datagram still reaches EXTUDP even though its second relay to LoRa TX
    // is suppressed by the dedup ring -- nothing pinned this before. Same
    // repeat pattern as test_agreement_dedup_blocks_repeat_relay_on_both
    // just above, plus the EXTUDP assertion that test lacks: the TX ring
    // gains only ONE entry (the dedup gate did its job), but EXTUDP sees
    // the frame BOTH times (the forward never consults the dedup ring).
    uint8_t tmpl[BUF_CAP];
    memset(tmpl, 0, sizeof(tmpl));
    uint16_t len = build_gate_datagram(tmpl, "DK5EN-2", "9", ':', "extudp-dup", 0x2102);

    for (int side = 0; side < 2; side++)
    {
        const char *name = side ? "nrf52" : "esp32";
        recorder_reset();
        bEXTUDP = true;
        hasExternIPaddress = true;
        int depth0 = txRingDepth();

        uint8_t buf[BUF_CAP];
        copy_into(buf, tmpl, len);
        if (side) handleUdpFrame_nrf52(buf, len, IPAddress(1, 2, 3, 4));
        else      handleUdpFrame_esp32(buf, len, IPAddress(1, 2, 3, 4));

        copy_into(buf, tmpl, len);   // identical frame, same msg_id -- a genuine repeat
        if (side) handleUdpFrame_nrf52(buf, len, IPAddress(1, 2, 3, 4));
        else      handleUdpFrame_esp32(buf, len, IPAddress(1, 2, 3, 4));

        char msg[128];
        snprintf(msg, sizeof(msg), "%s: duplicate must not relay to LoRa TX a second time", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(depth0 + 1, txRingDepth(), msg);

        snprintf(msg, sizeof(msg), "%s: EXTUDP forward must still see the duplicate -- it must "
                                    "stay ahead of is_new_packet()", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(2, (int)g_extern.size(), msg);
    }
}

// Stage 2.1 (dm_dedup.h) + stage 0.2 (reack_limiter.h), server ingress hookup
// (docs/snf-port-campaign.md wave 2 / wave2-anchors.md Group B). A DM
// addressed to this node, same (source call, NNN, stripped payload) but a
// FRESH msg_id each time -- the shape a stage-1 retry-ladder resend takes
// (not built yet): the stage-0 msg_id dedup ring alone (is_new_packet(),
// already exercised by test_agreement_dedup_blocks_repeat_relay_on_both
// above) cannot catch this, since the id differs on every attempt. The
// first delivery must display, forward to the phone and ack; a repeat of
// the same (call, NNN, payload) must NOT display or forward again, but --
// once the 0.2 re-ACK limiter's 30 s window has passed -- must still be
// acked (fork-main semantics: a lost :ackNNN is repaired without a second
// copy of the message reaching the phone).
static void test_regression_dm_dedup_reacks_without_redisplay_on_both(void)
{
    uint8_t tmpl1[BUF_CAP], tmpl2[BUF_CAP];
    memset(tmpl1, 0, sizeof(tmpl1));
    memset(tmpl2, 0, sizeof(tmpl2));
    // "duptest{007": no leading '{' (iEnqPos scans from offset 1), "{007"
    // is the transport-sequence tag stripped before the dedup key is built.
    uint16_t len1 = build_gate_datagram(tmpl1, "DK5EN-2", "DK5EN-1", ':', "duptest{007", 0x8001);
    uint16_t len2 = build_gate_datagram(tmpl2, "DK5EN-2", "DK5EN-1", ':', "duptest{007", 0x8002);

    for (int side = 0; side < 2; side++)
    {
        const char *name = side ? "nrf52" : "esp32";
        recorder_reset();
        bDisplayInfo = true;
        mc_test_set_millis(1000);

        uint8_t buf[BUF_CAP];
        copy_into(buf, tmpl1, len1);
        if (side) handleUdpFrame_nrf52(buf, len1, IPAddress(1, 2, 3, 4));
        else      handleUdpFrame_esp32(buf, len1, IPAddress(1, 2, 3, 4));

        char msg[160];
        snprintf(msg, sizeof(msg), "%s: first delivery must display", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(1, g_sendDisplayText_calls, msg);
        snprintf(msg, sizeof(msg), "%s: first delivery must forward to the phone", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(1, (int)g_ble.size(), msg);
        snprintf(msg, sizeof(msg), "%s: first delivery must ack", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(1, (int)g_ack_ids.size(), msg);
        snprintf(msg, sizeof(msg), "%s: first ack has the wrong NNN", name);
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(7, g_ack_ids[0], msg);

        // Past the 0.2 re-ACK limiter's 30 s window, so the second ack below
        // exercises the dedup-duplicate re-ack path, not the rate limiter.
        mc_test_set_millis(1000 + 31000);

        copy_into(buf, tmpl2, len2);   // same (call, NNN, payload), fresh msg_id
        if (side) handleUdpFrame_nrf52(buf, len2, IPAddress(1, 2, 3, 4));
        else      handleUdpFrame_esp32(buf, len2, IPAddress(1, 2, 3, 4));

        snprintf(msg, sizeof(msg), "%s: repeat (call,NNN,payload) must not display again", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(1, g_sendDisplayText_calls, msg);
        snprintf(msg, sizeof(msg), "%s: repeat must not forward to the phone again", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(1, (int)g_ble.size(), msg);
        snprintf(msg, sizeof(msg), "%s: repeat must still be acked (fork-main semantics)", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(2, (int)g_ack_ids.size(), msg);
        snprintf(msg, sizeof(msg), "%s: second ack has the wrong NNN", name);
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(7, g_ack_ids[1], msg);
    }
}

// RM-PORT-01: the datagram came over the gateway relay of the phone (viaPhone, docs/phone-gateway-api.md section 6).
static void test_via_phone_conf_is_ignored(void)
{
    uint8_t buf[BUF_CAP];
    for (int side = 0; side < 2; side++)
    {
        recorder_reset();
        g_udp_hook_side = side;
        memset(buf, 0, sizeof(buf));
        uint16_t len = build_conf_datagram(buf, "DK5EN-7");
        gwLinkResetForTest();
        // from the server's own address, so the CONF source guard would let it through
        TEST_ASSERT_EQUAL(0, handleUdpFrame(buf, len, udpPlatformServerAddr(), true));
        TEST_ASSERT_EQUAL(0, g_save_settings_calls);
        TEST_ASSERT_EQUAL(0, gwLinkRxCount());
        TEST_ASSERT_TRUE(strcmp(meshcom_settings.node_call, "DK5EN-7") != 0);
    }
}

// A registration reply changes the node over the own way only; over the phone it is not even looked at.
static void test_via_phone_registration_reply_is_ignored(void)
{
    uint8_t buf[BUF_CAP];
    for (int side = 0; side < 2; side++)
    {
        recorder_reset();
        g_udp_hook_side = side;
        for (int phone = 0; phone < 2; phone++)
        {
            memset(buf, 0, sizeof(buf));
            memcpy(buf, "NOPE1234", 8);
            g_reg_calls = 0;
            handleUdpFrame(buf, 8, udpPlatformServerAddr(), phone == 1);
            TEST_ASSERT_EQUAL(phone ? 0 : 1, g_reg_calls);
        }
    }
}

static void test_via_phone_has_its_own_stamp(void)
{
    uint8_t buf[BUF_CAP];
    for (int side = 0; side < 2; side++)
    {
        recorder_reset();
        gwLinkResetForTest();
        g_udp_hook_side = side;
        hb_warn_logged = true;
        memset(buf, 0, sizeof(buf));
        uint16_t len = build_beat_datagram(buf);
        handleUdpFrame(buf, len, IPAddress(0, 0, 0, 0), true);
        TEST_ASSERT_EQUAL(0, gwLinkRxCount());
        TEST_ASSERT_EQUAL(1, gwLinkPhoneRxCount());
        TEST_ASSERT_TRUE(hb_warn_logged);   // the own way's warn latch is not touched
    }
}

static void test_via_phone_set_and_cet_texts_are_ignored(void)
{
    const char *texts[] = {"{SET}hop;2;2", "{CET}2026-12-25 12:00:00"};
    uint8_t buf[BUF_CAP];
    for (int side = 0; side < 2; side++)
        for (const char *text : texts)
        {
            recorder_reset();
            g_udp_hook_side = side;
            memset(buf, 0, sizeof(buf));
            uint16_t len = build_gate_datagram(buf, "DK5EN-2", "*", ':', text, 0x2002);
            const int depth = txRingDepth();
            handleUdpFrame(buf, len, IPAddress(0, 0, 0, 0), true);
            TEST_ASSERT_EQUAL(0, g_sendDisplayText_calls);
            TEST_ASSERT_EQUAL(0, (int)g_ble.size());
            TEST_ASSERT_EQUAL(depth, txRingDepth());
        }
}

static void test_agreement_max_zeros_rejected_by_both(void)
{
    // Fully-zeroed, EVEN-length datagram: both loops read exactly the same
    // set of byte pairs (no odd-length bound to disagree over --
    // see test_agreement_zero_scan_bound_matches_on_odd_length() below for
    // the odd-length case), so zerocount is identical (16) on both and both
    // exceed MAX_ZEROS (6).
    uint8_t tmpl[BUF_CAP];
    memset(tmpl, 0, sizeof(tmpl));
    const int len = 16;

    for (int side = 0; side < 2; side++)
    {
        const char *name = side ? "nrf52" : "esp32";
        recorder_reset();
        uint8_t buf[BUF_CAP];
        copy_into(buf, tmpl, len);

        if (side) handleUdpFrame_nrf52(buf, len, IPAddress(1, 2, 3, 4));
        else      handleUdpFrame_esp32(buf, len, IPAddress(1, 2, 3, 4));

        char msg[80];
        snprintf(msg, sizeof(msg), "%s: rejected frame must not decode", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, (int)g_printed.size(), msg);
        snprintf(msg, sizeof(msg), "%s: rejected frame must not relay", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, txRingDepth(), msg);
        snprintf(msg, sizeof(msg), "%s: rejected frame must not touch the dedup ring", name);
        uint8_t hdr[4] = {0x02, 0x20, 0x00, 0x00};   // named: GCC rejects the address of a temporary array
        TEST_ASSERT_TRUE_MESSAGE(is_new_packet(hdr), msg);
    }
}

static void test_agreement_indicator_dispatch_prints_matching_gw_rx_type_lines(void)
{
    // BEAT, CONF and the unrecognised-indicator ("OTHER") lines are all
    // "raw & unconditional" (TM-39) on both sides -- printed regardless of
    // --debug or bDisplayInfo, so Serial's capture buffer is a clean,
    // stub-free way to pin the classification text itself matches.
    uint8_t tmpl[BUF_CAP];

    memset(tmpl, 0, sizeof(tmpl));
    uint16_t beat_len = build_beat_datagram(tmpl);
    for (int side = 0; side < 2; side++)
    {
        recorder_reset();
        uint8_t buf[BUF_CAP];
        copy_into(buf, tmpl, beat_len);
        if (side) handleUdpFrame_nrf52(buf, beat_len, IPAddress(1, 2, 3, 4));
        else      handleUdpFrame_esp32(buf, beat_len, IPAddress(1, 2, 3, 4));
        TEST_ASSERT_NOT_NULL(strstr(Serial.captured().c_str(), "gw.rx kind=BEAT "));
    }

    memset(tmpl, 0, sizeof(tmpl));
    uint16_t conf_len = build_conf_datagram(tmpl, "DK5EN-9");
    for (int side = 0; side < 2; side++)
    {
        recorder_reset();
        uint8_t buf[BUF_CAP];
        copy_into(buf, tmpl, conf_len);
        if (side) handleUdpFrame_nrf52(buf, conf_len, IPAddress(1, 2, 3, 4));
        else      handleUdpFrame_esp32(buf, conf_len, IPAddress(1, 2, 3, 4));
        TEST_ASSERT_NOT_NULL(strstr(Serial.captured().c_str(), "gw.rx kind=CONF "));
    }

    memset(tmpl, 0, sizeof(tmpl));
    memcpy(tmpl, "ZZZZ", 4);          // not GATE/CONF/BEAT
    memset(tmpl + 4, 0xAB, 8);
    uint16_t other_len = 12;
    for (int side = 0; side < 2; side++)
    {
        recorder_reset();
        uint8_t buf[BUF_CAP];
        copy_into(buf, tmpl, other_len);
        if (side) handleUdpFrame_nrf52(buf, other_len, IPAddress(1, 2, 3, 4));
        else      handleUdpFrame_esp32(buf, other_len, IPAddress(1, 2, 3, 4));
        TEST_ASSERT_NOT_NULL(strstr(Serial.captured().c_str(), "gw.rx kind=OTHER "));
    }
}

// DR-03 / F3: die drei Latch-Loeschungen (GATE, CONF, BEAT; OTHER seit UDP-03
// nicht mehr) sind sonst durch KEINEN Test gedeckt -- man kann jede einzelne
// entfernen und 961 Faelle bleiben gruen.
//
// Der Latch hb_warn_logged macht aus der Heartbeat-Warnung einen Einmalruf pro
// Episode. Wer Serververkehr sieht, muss ihn zusammen mit der Alterung
// zuruecksetzen, sonst warnt der Knoten nach der ersten Stille nie wieder --
// ein Defekt, den man nur daran merkt, dass eine Logzeile FEHLT. Genau die
// Sorte, die jahrelang unbemerkt bleibt.
//
// Beide Plattformen, BEAT und CONF (GATE braucht einen vollstaendigen
// LoRa-Frame und ist durch die Faelle oben abgedeckt). OTHER loescht den
// Latch seit UDP-03 (#1231) bewusst NICHT mehr, siehe den Test darunter.
static void test_agreement_live_traffic_clears_the_heartbeat_warn_latch(void)
{
    uint8_t tmpl[BUF_CAP];

    memset(tmpl, 0, sizeof(tmpl));
    uint16_t beat_len = build_beat_datagram(tmpl);
    uint8_t beat_tmpl[BUF_CAP];
    memcpy(beat_tmpl, tmpl, sizeof(beat_tmpl));

    memset(tmpl, 0, sizeof(tmpl));
    uint16_t conf_len = build_conf_datagram(tmpl, "DK5EN-9");
    uint8_t conf_tmpl[BUF_CAP];
    memcpy(conf_tmpl, tmpl, sizeof(conf_tmpl));

    const uint8_t *tmpls[2] = { beat_tmpl, conf_tmpl };
    const uint16_t lens[2]  = { beat_len,  conf_len  };
    const char *names[2]    = { "BEAT",    "CONF"    };

    for (int k = 0; k < 2; k++)
    {
        for (int side = 0; side < 2; side++)
        {
            recorder_reset();
            hb_warn_logged = true;          // eine Warnung steht bereits

            uint8_t buf[BUF_CAP];
            copy_into(buf, tmpls[k], lens[k]);
            if (side) handleUdpFrame_nrf52(buf, lens[k], IPAddress(1, 2, 3, 4));
            else      handleUdpFrame_esp32(buf, lens[k], IPAddress(1, 2, 3, 4));

            char msg[160];
            snprintf(msg, sizeof(msg),
                     "DR-03: %s auf %s hat hb_warn_logged nicht geloescht -- "
                     "nach der ersten Warnung warnt dieser Knoten nie wieder, "
                     "bis die handelnde Stufe den Latch faellt",
                     names[k], side ? "nrf52" : "esp32");
            TEST_ASSERT_FALSE_MESSAGE(hb_warn_logged, msg);
        }
    }
}

// UDP-03 (#1231): a datagram without a GATE/CONF/BEAT indicator (the OTHER
// branch; no source filter, any LAN sender reaches it) is not a server answer.
// It must neither refresh the HB watchdog timer nor clear the warn latch,
// otherwise LAN noise suppresses "[UDP] Server not responding" while the
// "Server:" line (gwLinkNoteRx, test below) already says no response.
// BEAT and CONF are the control: they still refresh both.
static void test_regression_other_frame_does_not_refresh_hb_watchdog_on_both(void)
{
    uint8_t beat_tmpl[BUF_CAP];
    memset(beat_tmpl, 0, sizeof(beat_tmpl));
    uint16_t beat_len = build_beat_datagram(beat_tmpl);

    uint8_t conf_tmpl[BUF_CAP];
    memset(conf_tmpl, 0, sizeof(conf_tmpl));
    uint16_t conf_len = build_conf_datagram(conf_tmpl, "DK5EN-9");

    uint8_t other_tmpl[BUF_CAP];
    memset(other_tmpl, 0, sizeof(other_tmpl));
    memcpy(other_tmpl, "ZZZZ", 4);
    memset(other_tmpl + 4, 0xAB, 8);
    uint16_t other_len = 12;

    const uint8_t *tmpls[3] = { beat_tmpl, conf_tmpl, other_tmpl };
    const uint16_t lens[3]  = { beat_len,  conf_len,  other_len };
    const char *names[3]    = { "BEAT",    "CONF",    "OTHER"   };
    const bool refreshes[3] = { true,      true,      false     };

    const unsigned long stale = 1000;    // last server frame, 64 s ago
    const unsigned long now   = 65000;

    for (int k = 0; k < 3; k++)
    {
        for (int side = 0; side < 2; side++)
        {
            recorder_reset();
            mc_test_set_millis(now);
            last_upd_timer = stale;
            neth.last_upd_timer = stale;
            hb_warn_logged = true;          // Stage 1 has already warned

            uint8_t buf[BUF_CAP];
            copy_into(buf, tmpls[k], lens[k]);
            if (side) handleUdpFrame_nrf52(buf, lens[k], IPAddress(1, 2, 3, 4));
            else      handleUdpFrame_esp32(buf, lens[k], IPAddress(1, 2, 3, 4));

            unsigned long timer = side ? neth.last_upd_timer : last_upd_timer;
            char msg[96];
            snprintf(msg, sizeof(msg), "UDP-03: %s on %s", names[k], side ? "nrf52" : "esp32");
            TEST_ASSERT_EQUAL_UINT32_MESSAGE(refreshes[k] ? now : stale, timer, msg);
            TEST_ASSERT_EQUAL_MESSAGE(!refreshes[k], hb_warn_logged, msg);
        }
    }
}

// GW-LINK: the web/--info "Server:" line counts only real server frames as an
// answer. BEAT and CONF must stamp gwLinkNoteRx() on both platforms; the
// OTHER branch (no indicator, any LAN sender can hit it) must not.
static void test_agreement_server_frames_stamp_gw_link_other_does_not(void)
{
    uint8_t beat_tmpl[BUF_CAP];
    memset(beat_tmpl, 0, sizeof(beat_tmpl));
    uint16_t beat_len = build_beat_datagram(beat_tmpl);

    uint8_t conf_tmpl[BUF_CAP];
    memset(conf_tmpl, 0, sizeof(conf_tmpl));
    uint16_t conf_len = build_conf_datagram(conf_tmpl, "DK5EN-9");

    uint8_t other_tmpl[BUF_CAP];
    memset(other_tmpl, 0, sizeof(other_tmpl));
    memcpy(other_tmpl, "ZZZZ", 4);
    memset(other_tmpl + 4, 0xAB, 8);
    uint16_t other_len = 12;

    const uint8_t *tmpls[3] = { beat_tmpl, conf_tmpl, other_tmpl };
    const uint16_t lens[3]  = { beat_len,  conf_len,  other_len };
    const char *names[3]    = { "BEAT",    "CONF",    "OTHER"   };
    const bool stamps[3]    = { true,      true,      false     };

    for (int k = 0; k < 3; k++)
    {
        for (int side = 0; side < 2; side++)
        {
            recorder_reset();
            gwLinkSetDest("hamnet", "44.143.8.143");   // forgets any earlier rx

            uint8_t buf[BUF_CAP];
            copy_into(buf, tmpls[k], lens[k]);
            if (side) handleUdpFrame_nrf52(buf, lens[k], IPAddress(1, 2, 3, 4));
            else      handleUdpFrame_esp32(buf, lens[k], IPAddress(1, 2, 3, 4));

            char line[96];
            gwLinkFormat(line, sizeof(line), true, true, millis());
            const char *want = stamps[k] ? "Hamnet 44.143.8.143, connected (last rx 0 s)"
                                         : "Hamnet 44.143.8.143, no response yet";
            char msg[96];
            snprintf(msg, sizeof(msg), "GW-LINK: %s on %s", names[k], side ? "nrf52" : "esp32");
            TEST_ASSERT_EQUAL_STRING_MESSAGE(want, line, msg);
        }
    }
}

static void test_agreement_conf_updates_node_call_and_short_identically(void)
{
    uint8_t tmpl[BUF_CAP];
    memset(tmpl, 0, sizeof(tmpl));
    uint16_t len = build_conf_datagram(tmpl, "DK5EN-7", "DK7");

    // ESP32 side.
    recorder_reset();
    node_hostip = IPAddress(10, 0, 0, 5);
    uint8_t buf[BUF_CAP];
    copy_into(buf, tmpl, len);
    handleUdpFrame_esp32(buf, len, IPAddress(10, 0, 0, 5));   // matching source
    TEST_ASSERT_EQUAL_STRING("DK5EN-7", meshcom_settings.node_call);
    TEST_ASSERT_EQUAL_STRING("DK7", meshcom_settings.node_short);
    TEST_ASSERT_TRUE(had_initial_udp_conn);
    TEST_ASSERT_EQUAL_INT(1, g_save_settings_calls);
    TEST_ASSERT_TRUE_MESSAGE(rebootAuto > 0, "esp32: CONF must schedule an auto-reboot");

    // nRF52 side, same frame.
    recorder_reset();
    neth.udp_dest_addr = IPAddress(10, 0, 0, 5);
    copy_into(buf, tmpl, len);
    handleUdpFrame_nrf52(buf, len, IPAddress(10, 0, 0, 5));   // matching source
    TEST_ASSERT_EQUAL_STRING("DK5EN-7", meshcom_settings.node_call);
    TEST_ASSERT_EQUAL_STRING("DK7", meshcom_settings.node_short);
    TEST_ASSERT_TRUE(neth.had_initial_udp_conn);
    TEST_ASSERT_EQUAL_INT(1, g_save_settings_calls);
    TEST_ASSERT_TRUE_MESSAGE(rebootAuto > 0, "nrf52: CONF must schedule an auto-reboot");

    // Both reject a CONF datagram whose source IP does not match the
    // resolved gateway -- neither applies the callsign.
    recorder_reset();
    node_hostip = IPAddress(10, 0, 0, 5);
    copy_into(buf, tmpl, len);
    handleUdpFrame_esp32(buf, len, IPAddress(9, 9, 9, 9));    // spoofed source
    TEST_ASSERT_EQUAL_STRING_MESSAGE("DK5EN-1", meshcom_settings.node_call,
                                     "esp32 applied a CONF from an unmatched source");
    TEST_ASSERT_EQUAL_INT(0, g_save_settings_calls);

    recorder_reset();
    neth.udp_dest_addr = IPAddress(10, 0, 0, 5);
    copy_into(buf, tmpl, len);
    handleUdpFrame_nrf52(buf, len, IPAddress(9, 9, 9, 9));    // spoofed source
    TEST_ASSERT_EQUAL_STRING_MESSAGE("DK5EN-1", meshcom_settings.node_call,
                                     "nrf52 applied a CONF from an unmatched source");
    TEST_ASSERT_EQUAL_INT(0, g_save_settings_calls);
}

// LCR-NEU-04: a server callsign that does not fit node_call is refused, never shortened; the old call stays.
// A call that fits is stored in the same canonical form as --setcall.
static void test_regression_conf_callsign_refused_not_shortened_on_both(void)
{
    const char *tooLong[] = {"DL10ABC-12", "OE100ABC-1"};
    for (int side = 0; side < 2; side++)
    {
        for (const char *call : tooLong)
        {
            recorder_reset();
            node_hostip = IPAddress(10, 0, 0, 5);
            neth.udp_dest_addr = IPAddress(10, 0, 0, 5);
            uint8_t buf[BUF_CAP];
            memset(buf, 0, sizeof(buf));
            uint16_t len = build_conf_datagram(buf, call, "XXX");
            if (side) handleUdpFrame_nrf52(buf, len, IPAddress(10, 0, 0, 5));
            else      handleUdpFrame_esp32(buf, len, IPAddress(10, 0, 0, 5));
            TEST_ASSERT_EQUAL_STRING_MESSAGE("DK5EN-1", meshcom_settings.node_call, call);
            TEST_ASSERT_EQUAL_INT_MESSAGE(0, g_save_settings_calls, call);
            TEST_ASSERT_FALSE_MESSAGE(rebootAuto > 0, call);
            TEST_ASSERT_NOT_NULL_MESSAGE(strstr(Serial.captured().c_str(), "gw.fail why=bad_call"), call);
        }

        // padding behind nine characters is not part of the call; "-07" is stored as "-7"
        const char *fits[][2] = {{"DK5ABC-12 ", "DK5ABC-12"}, {"DK5EN-07", "DK5EN-7"}};
        for (const auto &f : fits)
        {
            recorder_reset();
            node_hostip = IPAddress(10, 0, 0, 5);
            neth.udp_dest_addr = IPAddress(10, 0, 0, 5);
            uint8_t buf[BUF_CAP];
            memset(buf, 0, sizeof(buf));
            uint16_t len = build_conf_datagram(buf, f[0]);
            if (side) handleUdpFrame_nrf52(buf, len, IPAddress(10, 0, 0, 5));
            else      handleUdpFrame_esp32(buf, len, IPAddress(10, 0, 0, 5));
            TEST_ASSERT_EQUAL_STRING_MESSAGE(f[1], meshcom_settings.node_call, f[0]);
            TEST_ASSERT_EQUAL_INT_MESSAGE(1, g_save_settings_calls, f[0]);
        }
    }
}

static void test_agreement_zero_scan_bound_matches_on_odd_length(void)
{
    // BUG-13 fix: nRF52's zero-scan loop used `for (i = 0; i < packetSize;
    // i += 2)`, one byte too permissive for an odd packetSize -- its last
    // iteration read a FOURTH pair (6,7) for a 7-byte datagram, where byte 7
    // is one past the logical datagram. ESP32's `for (i = 0; i + 1 <
    // packetSize; i += 2)` never had this: it stops after (4,5), the third
    // and last IN-BOUNDS pair. Fixed on ESP32 by commit cd88ae12
    // (SEC-05/SEC-06/BUG-12); the same fix now applied to nRF52
    // (udp_frame.cpp) -- this test used to live in the
    // DRIFT block, pinning the disagreement the bug caused. See
    // test_regression_zero_scan_oob_byte_flips_verdict_before_fix() below
    // for a case where the extra byte does not just change zerocount's
    // final value but flips accept/reject outright.
    //
    // A fully-zeroed buffer with headroom makes the bound itself observable
    // without touching unmapped memory: the fixed-size UDP receive buffer
    // on hardware is exactly this shape -- fixed capacity, a shorter
    // logical packetSize. Both loops now read exactly the same 3 in-bounds
    // pairs -- (0,1)(2,3)(4,5) -- never touching index 6 or 7: zerocount 6
    // on both, at the MAX_ZEROS (6) boundary, both accept.
    uint8_t tmpl[BUF_CAP];
    memset(tmpl, 0, sizeof(tmpl));   // whole buffer zero, including the tail
    const int len = 7;

    for (int side = 0; side < 2; side++)
    {
        const char *name = side ? "nrf52" : "esp32";
        recorder_reset();
        uint8_t buf[BUF_CAP];
        copy_into(buf, tmpl, len);

        char msg[96];
        if (side)
        {
            int rc = handleUdpFrame_nrf52(buf, len, IPAddress(1, 2, 3, 4));
            snprintf(msg, sizeof(msg), "%s: 3 in-bounds pairs (zerocount 6) must accept", name);
            TEST_ASSERT_EQUAL_INT_MESSAGE(0, rc, msg);
        }
        else
        {
            handleUdpFrame_esp32(buf, len, IPAddress(1, 2, 3, 4));
            snprintf(msg, sizeof(msg), "%s: 3 pairs (zerocount 6) must accept", name);
            TEST_ASSERT_EQUAL_INT_MESSAGE(0, g_reset_udp, msg);
        }
    }
}

static void test_regression_zero_scan_oob_byte_flips_verdict_before_fix(void)
{
    // Regression for the bound fixed just above: constructs a case where
    // the one-byte over-read does not merely nudge zerocount's final value
    // but flips the accept/reject VERDICT outright, so this test is a
    // meaningful fail-before/pass-after check on its own (not just a
    // restatement of the agreement test).
    //
    // packetSize 15 (odd): the correct bound (`i + 1 < packetSize`) reads 7
    // in-bounds pairs, indices (0,1)..(12,13) -- 14 bytes, all zero here --
    // so zerocount accumulates to 14, over MAX_ZEROS (6): the correct
    // verdict is REJECT (rc == 1). Index 14, the datagram's real but
    // unpaired trailing byte (odd length always leaves one), is never read
    // by either correct scan.
    //
    // The buggy bound (`i < packetSize`) adds one more iteration at i=14,
    // pairing that trailing byte with inc_udp_buffer[15] -- one byte past
    // the 15-byte datagram, poisoned non-zero below. A non-zero pair resets
    // zerocount to 0 on the spot, and since it is the LOOP'S LAST
    // iteration, that reset is never overwritten: the accumulated
    // over-threshold count is silently erased and the all-zero frame is
    // wrongly ACCEPTED (rc == 0) -- a real garbage/malformed frame let
    // through solely because of what happened to sit one byte past the
    // buffer.
    uint8_t tmpl[BUF_CAP];
    memset(tmpl, 0, sizeof(tmpl));
    const int len = 15;

    recorder_reset();
    uint8_t buf[BUF_CAP];
    copy_into(buf, tmpl, len);
    buf[len] = 0xFF;   // poison one byte past the datagram; copy_into() only
                       // clears/copies the first `len` logical bytes, so this
                       // stands in for whatever real hardware's fixed-size
                       // UDP receive buffer happens to hold there

    int rc = handleUdpFrame_nrf52(buf, len, IPAddress(1, 2, 3, 4));
    TEST_ASSERT_EQUAL_INT_MESSAGE(1, rc,
                                  "nrf52 must reject an all-zero 15-byte datagram (zerocount 14 "
                                  "from the 7 in-bounds pairs) regardless of the byte one past "
                                  "packetSize -- if this reads 0, the zero-scan bound is reading "
                                  "inc_udp_buffer[packetSize] again");
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, txRingDepth(), "a rejected frame must not relay");
}

// ===========================================================================
// AGREEMENT (formerly DRIFT, unified 2026-09-12 wave, DR-20 added 2026-09-17
// wave W6): DR-02/DR-04/DR-05/DR-06/DR-07/DR-08/DR-09/DR-18/DR-19/DR-20 all
// had a decided verdict in the drift matrix and are implemented here --
// what were separate ESP32-only/nRF52-only cases are now single cases run
// on both sides. DR-01 needed no implementation (already fixed) and lives
// in the AGREEMENT block above. No U1 row is left in DRIFT as of this wave.
// ===========================================================================

static void test_agreement_extudp_requires_hasExternIPaddress_on_both(void)
{
    // DR-07 (2026-09-12 decided esp32-correct, STYLE not a fix -- sendExtern()
    // already guards itself on hasExternIPaddress internally, see
    // extudp_functions.cpp:455-458, so there was never an observable hole;
    // this pins the call SITE now reading alike): both handlers gate the
    // EXTUDP forward on `hasExternIPaddress && bEXTUDP`. Landed together with
    // DR-18 and DR-19 (one lifted call site, udp_frame.cpp).
    uint8_t tmpl[BUF_CAP];
    memset(tmpl, 0, sizeof(tmpl));
    uint16_t len = build_gate_datagram(tmpl, "DK5EN-2", "9", ':', "extudp", 0x3003);

    for (int side = 0; side < 2; side++)
    {
        const char *name = side ? "nrf52" : "esp32";
        recorder_reset();
        bEXTUDP = true;
        hasExternIPaddress = false;
        uint8_t buf[BUF_CAP];
        copy_into(buf, tmpl, len);
        if (side) handleUdpFrame_nrf52(buf, len, IPAddress(1, 2, 3, 4));
        else      handleUdpFrame_esp32(buf, len, IPAddress(1, 2, 3, 4));
        char msg[96];
        snprintf(msg, sizeof(msg), "%s forwarded to EXTUDP without hasExternIPaddress", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, (int)g_extern.size(), msg);
    }
}

static void test_agreement_extudp_forwards_one_decodable_frame_per_type_and_rejects_unrecognised(void)
{
    // DR-18 (2026-09-12 decided, RE-DECIDED withdrawing the wider 4-type
    // set; TEST clause added 2026-09-17 wave W6): ESP32's shape wins --
    // EXTUDP is forwarded only for the recognised msg_type_b set
    // (0x3A/0x21/0x40), now as its own explicit type test on BOTH platforms
    // (udp_frame.cpp), lifted out of (nRF52) /
    // alongside (ESP32) the relay branch.
    //
    // Replaces a single 0xFF-garbage/undecodable case that used to be this
    // test's only coverage. An advisor PROVED by mutation that narrowing
    // BOTH handlers' type test to `msg_type_b == 0x3A` alone left the whole
    // suite green: 0xFF was already excluded before AND after that mutation
    // (it was never in the recognised set), so it never exercised the
    // difference, and nothing else in this file positively checked that
    // 0x21 (position) or 0x40 (hey) reach EXTUDP at all -- only
    // test_agreement_extudp_length_arg_matches_after_cast_removed did, and
    // only for 0x3A. This test drives one DECODABLE frame per recognised
    // type through both handlers and asserts each one DOES reach EXTUDP
    // (g_extern), so narrowing the check to 0x3A fails here on 0x21 and
    // 0x40 for both platforms. The negative case (an unrecognised,
    // undecodable type must NOT reach EXTUDP) is kept alongside the
    // positive ones rather than dropped, so this test still covers both
    // directions of the gate.
    struct TypeCase { char msgType; const char *payload; uint32_t msg_id; };
    static const TypeCase cases[] = {
        { ':', "extudp-text",                      0x8101 },   // 0x3A text
        { '!', "4700.00N/01300.00E-extudp",         0x8102 },   // 0x21 position
        { '@', "extudp-hey",                        0x8103 },   // 0x40 hey
    };

    for (size_t c = 0; c < sizeof(cases) / sizeof(cases[0]); c++)
    {
        uint8_t tmpl[BUF_CAP];
        memset(tmpl, 0, sizeof(tmpl));
        uint16_t len = build_gate_datagram(tmpl, "DK5EN-2", "9", cases[c].msgType,
                                           cases[c].payload, cases[c].msg_id);

        for (int side = 0; side < 2; side++)
        {
            const char *name = side ? "nrf52" : "esp32";
            recorder_reset();
            bEXTUDP = true;
            hasExternIPaddress = true;
            uint8_t buf[BUF_CAP];
            copy_into(buf, tmpl, len);
            if (side) handleUdpFrame_nrf52(buf, len, IPAddress(1, 2, 3, 4));
            else      handleUdpFrame_esp32(buf, len, IPAddress(1, 2, 3, 4));
            char msg[128];
            snprintf(msg, sizeof(msg), "%s did not forward a decodable 0x%02X frame to EXTUDP "
                                        "(0x3A-narrowing mutation would leave this undetected "
                                        "for 0x21/0x40)", name, (unsigned)cases[c].msgType);
            TEST_ASSERT_EQUAL_INT_MESSAGE(1, (int)g_extern.size(), msg);
        }
    }

    // Negative half, unchanged in spirit from the case this replaces: an
    // unrecognised, undecodable msg_type must still not reach EXTUDP on
    // either platform.
    uint8_t tmpl[BUF_CAP];
    memset(tmpl, 0, sizeof(tmpl));
    const uint16_t bodylen = 8;
    uint16_t len = build_gate_raw(tmpl, 0xFF /* unrecognised */, 0xAB, bodylen);

    for (int side = 0; side < 2; side++)
    {
        const char *name = side ? "nrf52" : "esp32";
        recorder_reset();
        bEXTUDP = true;
        hasExternIPaddress = true;
        uint8_t buf[BUF_CAP];
        copy_into(buf, tmpl, len);
        if (side) handleUdpFrame_nrf52(buf, len, IPAddress(1, 2, 3, 4));
        else      handleUdpFrame_esp32(buf, len, IPAddress(1, 2, 3, 4));
        char msg[96];
        snprintf(msg, sizeof(msg), "%s forwarded an unrecognised msg_type to EXTUDP", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, (int)g_extern.size(), msg);
    }
}

static void test_agreement_extudp_length_arg_matches_after_cast_removed(void)
{
    // DR-19 (2026-09-12 decided esp32-correct, class corrected cosmetic ->
    // bug-one-side (latent): inert and harmless are not the same thing):
    // nRF52's redundant (uint8_t) cast on the EXTUDP length argument
    // (previously udp_frame.cpp) is REMOVED, not just left as a
    // documented no-op -- MAX_APRS_FRAME_SIZE (340) vs. UDP_TX_BUF_SIZE
    // (255) is an open lead (src/aprs_functions.cpp:10,
    // configuration_global.h:169); any work that resolves it by raising
    // UDP_TX_BUF_SIZE past 255 would have made this cast start silently
    // truncating on nRF52 only. Landed together with DR-18/DR-07 (one
    // lifted call site, udp_frame.cpp).
    //
    // MEASURED LIMIT, recorded so nobody re-derives it: BOTH handlers clamp
    // lora_tx_msg_len to UDP_TX_BUF_SIZE (255) BEFORE the sendExtern() call
    // -- and 255 is exactly UINT8_MAX, so the removed cast was a no-op at
    // the one value where it could have mattered, by construction of the
    // clamp itself. Forcing a value above 255 would mean feeding
    // decodeAPRS() a body longer than the real 255-byte wire format ever
    // produces, which is a bounds-safety question of its own and out of
    // scope for a length-argument-type test; not attempted here to avoid
    // asserting on a call this test has no business making. Pinned instead:
    // the clamp itself, and that both sides forward the SAME length for a
    // representative frame.
    uint8_t tmpl[BUF_CAP];
    memset(tmpl, 0, sizeof(tmpl));
    uint16_t len = build_gate_datagram(tmpl, "DK5EN-2", "9", ':', "short", 0x3103);

    int lens[2];
    for (int side = 0; side < 2; side++)
    {
        recorder_reset();
        bEXTUDP = true;
        hasExternIPaddress = true;
        uint8_t buf[BUF_CAP];
        copy_into(buf, tmpl, len);
        if (side) handleUdpFrame_nrf52(buf, len, IPAddress(1, 2, 3, 4));
        else      handleUdpFrame_esp32(buf, len, IPAddress(1, 2, 3, 4));
        TEST_ASSERT_EQUAL_INT(1, (int)g_extern.size());
        lens[side] = g_extern[0].buflen_arg;
    }
    TEST_ASSERT_EQUAL_INT_MESSAGE(lens[0], lens[1],
                                  "the forwarded length differs between platforms for the "
                                  "same frame -- the clamp argument above may have changed, "
                                  "re-examine the DR-19 cast removal");
    TEST_ASSERT_TRUE(lens[0] <= 255);
}

static void test_agreement_dedup_gate_position_and_gateway_nopos_on_both(void)
{
    // src/udp_frame.h: "ESP32 reads the dedup gate BEFORE the position
    // branch inserts the msg_id (TM-31); the nRF52 path never had the early
    // insert to begin with." That fix means a fresh vs. repeated position
    // frame behaves THE SAME on both sides today (pinned below as the
    // first agreement half) -- the historical self-dedup bug the fix
    // addresses (a position frame deduplicating against the entry it had
    // JUST inserted, radiating 0 of 30 injected frames) does not reproduce
    // on either side any more, so it is not independently observable here.
    //
    // DR-04 (2026-09-12 decided esp32-correct): bGATEWAY_NOPOS is now also
    // honoured on nRF52 (udp_frame.cpp landing after DR-06's
    // decode gate and DR-05's sendDisplayPosition() port in the same
    // block) -- previously nRF52 never referenced the flag at all, so a
    // position frame relayed regardless of it.
    uint8_t tmpl[BUF_CAP];
    memset(tmpl, 0, sizeof(tmpl));
    uint16_t len = build_gate_datagram(tmpl, "DK5EN-2", "9", '!', "4700.00N/01300.00E-test", 0x4004);

    // Agreement half: fresh relays, repeat does not -- on both.
    for (int side = 0; side < 2; side++)
    {
        const char *name = side ? "nrf52" : "esp32";
        recorder_reset();
        uint8_t buf[BUF_CAP];
        int depth0 = txRingDepth();
        copy_into(buf, tmpl, len);
        if (side) handleUdpFrame_nrf52(buf, len, IPAddress(1, 2, 3, 4));
        else      handleUdpFrame_esp32(buf, len, IPAddress(1, 2, 3, 4));
        char msg[96];
        snprintf(msg, sizeof(msg), "%s: fresh position frame must relay", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(depth0 + 1, txRingDepth(), msg);
        snprintf(msg, sizeof(msg), "%s: fresh position frame holds exactly one dedup-ring slot", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(1, dedup_ring_entries(0x4004), msg);

        copy_into(buf, tmpl, len);
        if (side) handleUdpFrame_nrf52(buf, len, IPAddress(1, 2, 3, 4));
        else      handleUdpFrame_esp32(buf, len, IPAddress(1, 2, 3, 4));
        snprintf(msg, sizeof(msg), "%s: repeated position frame must not relay again", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(depth0 + 1, txRingDepth(), msg);
        snprintf(msg, sizeof(msg), "%s: repeated position frame writes no second ring slot", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(1, dedup_ring_entries(0x4004), msg);
    }

    // Second agreement half: bGATEWAY_NOPOS vetoes the relay on both, fresh
    // id each time (never seen before).
    for (int side = 0; side < 2; side++)
    {
        const char *name = side ? "nrf52" : "esp32";
        recorder_reset();
        bGATEWAY_NOPOS = true;
        uint16_t len2 = build_gate_datagram(tmpl, "DK5EN-2", "9", '!', "4700.00N/01300.00E-test",
                                            side ? 0x4006 : 0x4005);
        uint8_t buf[BUF_CAP];
        int depth0 = txRingDepth();
        copy_into(buf, tmpl, len2);
        if (side) handleUdpFrame_nrf52(buf, len2, IPAddress(1, 2, 3, 4));
        else      handleUdpFrame_esp32(buf, len2, IPAddress(1, 2, 3, 4));
        char msg[96];
        snprintf(msg, sizeof(msg), "%s relayed a position frame despite bGATEWAY_NOPOS", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(depth0, txRingDepth(), msg);
        // D2: the vetoed position is in the dedup ring all the same (on both platforms)
        snprintf(msg, sizeof(msg), "%s: bGATEWAY_NOPOS position frame must still enter the dedup ring", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(1, dedup_ring_entries(side ? 0x4006 : 0x4005), msg);
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(1, stat_newid.load(), msg);
    }
}

static void test_agreement_senddisplayposition_on_both(void)
{
    // DR-05 (2026-09-12 decided esp32-correct): sendDisplayPosition() is now
    // called for a position frame on both platforms
    // (udp_frame.cpp landing after DR-06's decode gate) --
    // previously nRF52 never called it at all (only sendDisplayText()).
    uint8_t tmpl[BUF_CAP];
    memset(tmpl, 0, sizeof(tmpl));
    uint16_t len = build_gate_datagram(tmpl, "DK5EN-2", "9", '!', "4700.00N/01300.00E-test", 0x5005);

    for (int side = 0; side < 2; side++)
    {
        const char *name = side ? "nrf52" : "esp32";
        recorder_reset();
        uint8_t buf[BUF_CAP];
        copy_into(buf, tmpl, len);
        if (side) handleUdpFrame_nrf52(buf, len, IPAddress(1, 2, 3, 4));
        else      handleUdpFrame_esp32(buf, len, IPAddress(1, 2, 3, 4));
        char msg[96];
        snprintf(msg, sizeof(msg), "%s did not call sendDisplayPosition() for a position frame", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(1, g_sendDisplayPosition_calls, msg);
    }
}

static void test_agreement_rx01_unconfigured_guard_on_both(void)
{
    // RX-01 (BACKLOG 3.8k), second door: a GATE frame whose APRS source is
    // still the factory callsign is counted and refused relay. DR-02
    // (2026-09-12 decided esp32-correct): now on both platforms
    // (udp_frame.cpp) -- previously nRF52 had no such check
    // and relayed the frame like any other. The factory callsign is used
    // here ONLY as the SOURCE of an inbound frame under test, never as a
    // transmitting identity (never used as an outbound sender elsewhere in
    // this suite).
    uint8_t tmpl[BUF_CAP];
    memset(tmpl, 0, sizeof(tmpl));
    uint16_t len = build_gate_datagram(tmpl, "XX0XXX-00", "9", ':', "unconfigured", 0x6006);

    for (int side = 0; side < 2; side++)
    {
        const char *name = side ? "nrf52" : "esp32";
        recorder_reset();
        uint8_t buf[BUF_CAP];
        int depth0 = txRingDepth();
        copy_into(buf, tmpl, len);
        if (side) handleUdpFrame_nrf52(buf, len, IPAddress(1, 2, 3, 4));
        else      handleUdpFrame_esp32(buf, len, IPAddress(1, 2, 3, 4));
        char msg[80];
        snprintf(msg, sizeof(msg), "%s lost the RX-01 count", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(1, (int)g_dropped.size(), msg);
        snprintf(msg, sizeof(msg), "%s relayed a frame from an unconfigured source", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(depth0, txRingDepth(), msg);
    }
}

static void test_agreement_blk01_blocked_call_not_relayed_on_both(void)
{
    // BLK-01: a server frame whose source or path holds a blocked call is
    // counted (logRxDropBlocked) and neither put on the TX ring nor displayed.
    // Case 0: blocked call is the source. Case 1: blocked call is a relay in
    // the path. Case 2 (control): same shape, nothing blocked -> relayed.
    const char *paths[3] = {"DK5EN-7", "DK5EN-2,DK5EN-7", "DK5EN-2,DK5EN-3"};
    for (int c = 0; c < 3; c++)
    {
        uint8_t tmpl[BUF_CAP];
        memset(tmpl, 0, sizeof(tmpl));
        uint16_t len = build_gate_datagram(tmpl, paths[c], "9", ':', "blocked", 0x6101 + c);
        for (int side = 0; side < 2; side++)
        {
            const char *name = side ? "nrf52" : "esp32";
            recorder_reset();
            g_blocked_drops.clear();
            blockListSet("DK5EN-7");
            uint8_t buf[BUF_CAP];
            int depth0 = txRingDepth();
            copy_into(buf, tmpl, len);
            if (side) handleUdpFrame_nrf52(buf, len, IPAddress(1, 2, 3, 4));
            else      handleUdpFrame_esp32(buf, len, IPAddress(1, 2, 3, 4));
            char msg[96];
            if (c < 2)
            {
                snprintf(msg, sizeof(msg), "%s case %d: blocked drop not counted", name, c);
                TEST_ASSERT_EQUAL_INT_MESSAGE(1, (int)g_blocked_drops.size(), msg);
                snprintf(msg, sizeof(msg), "%s case %d: blocked frame put on the TX ring", name, c);
                TEST_ASSERT_EQUAL_INT_MESSAGE(depth0, txRingDepth(), msg);
            }
            else
            {
                snprintf(msg, sizeof(msg), "%s control: unblocked frame counted as blocked", name);
                TEST_ASSERT_EQUAL_INT_MESSAGE(0, (int)g_blocked_drops.size(), msg);
                snprintf(msg, sizeof(msg), "%s control: unblocked frame not relayed", name);
                TEST_ASSERT_TRUE_MESSAGE(txRingDepth() > depth0, msg);
            }
            blockListSet("");
        }
    }
}

// BLK-01: a blocked frame (blocked source OR blocked path element) must have no
// effect on the node besides the drop counter: no display, no phone/BLE copy,
// no EXTUDP forward, no KISS, no ACK, no TX-ring entry, no dedup-ring insert,
// no sink call of any kind. Unblocked control frames keep their behaviour.
static void test_agreement_blk01_blocked_frame_has_no_effect_on_both(void)
{
    struct Shape { const char *name; char type; const char *dest; const char *payload; };
    const Shape shapes[3] = {
        {"dm-to-own", ':', "DK5EN-1", "hallo{12"},       // would be ACKed
        {"group-text", ':', "9", "gruppe{13"},            // would be ACKed / displayed
        {"position", '!', "9", "4700.00N/01300.00E-blk"}, // would enter the dedup ring
    };
    const char *paths[3] = {"DK5EN-7", "DK5EN-2,DK5EN-7", "DK5EN-2,DK5EN-3"};   // src, relay, control
    uint32_t id = 0x6200;
    for (int sh = 0; sh < 3; sh++)
    for (int c = 0; c < 3; c++)
    for (int side = 0; side < 2; side++)
    {
        id++;
        const char *name = side ? "nrf52" : "esp32";
        uint8_t tmpl[BUF_CAP];
        memset(tmpl, 0, sizeof(tmpl));
        uint16_t len = build_gate_datagram(tmpl, paths[c], shapes[sh].dest, shapes[sh].type,
                                           shapes[sh].payload, id);
        recorder_reset();
        g_blocked_drops.clear();
        blockListSet("DK5EN-7");
        bEXTUDP = true;
        hasExternIPaddress = true;
        bKISS = true;
        int depth0 = txRingDepth();
        uint8_t buf[BUF_CAP];
        copy_into(buf, tmpl, len);
        if (side) handleUdpFrame_nrf52(buf, len, IPAddress(1, 2, 3, 4));
        else      handleUdpFrame_esp32(buf, len, IPAddress(1, 2, 3, 4));
        uint8_t mid[4] = {(uint8_t)id, (uint8_t)(id >> 8), (uint8_t)(id >> 16), (uint8_t)(id >> 24)};
        char msg[160];
        if (c < 2)
        {
            snprintf(msg, sizeof(msg), "%s %s c%d: drop not counted", name, shapes[sh].name, c);
            TEST_ASSERT_EQUAL_INT_MESSAGE(1, (int)g_blocked_drops.size(), msg);
            snprintf(msg, sizeof(msg), "%s %s c%d: blocked frame reached a display", name, shapes[sh].name, c);
            TEST_ASSERT_EQUAL_INT_MESSAGE(0, g_sendDisplayText_calls + g_sendDisplayPosition_calls, msg);
            snprintf(msg, sizeof(msg), "%s %s c%d: blocked frame reached the phone/BLE", name, shapes[sh].name, c);
            TEST_ASSERT_EQUAL_INT_MESSAGE(0, (int)g_ble.size(), msg);
            snprintf(msg, sizeof(msg), "%s %s c%d: blocked frame forwarded to EXTUDP", name, shapes[sh].name, c);
            TEST_ASSERT_EQUAL_INT_MESSAGE(0, (int)g_extern.size(), msg);
            snprintf(msg, sizeof(msg), "%s %s c%d: blocked frame reached KISS", name, shapes[sh].name, c);
            TEST_ASSERT_EQUAL_INT_MESSAGE(0, (int)g_kiss.size(), msg);
            snprintf(msg, sizeof(msg), "%s %s c%d: blocked frame triggered an ACK", name, shapes[sh].name, c);
            TEST_ASSERT_EQUAL_INT_MESSAGE(0, (int)g_ack_ids.size(), msg);
            snprintf(msg, sizeof(msg), "%s %s c%d: TX ring changed", name, shapes[sh].name, c);
            TEST_ASSERT_EQUAL_INT_MESSAGE(depth0, txRingDepth(), msg);
            snprintf(msg, sizeof(msg), "%s %s c%d: msg_id entered the dedup ring", name, shapes[sh].name, c);
            TEST_ASSERT_TRUE_MESSAGE(is_new_packet(mid), msg);
            snprintf(msg, sizeof(msg), "%s %s c%d: some other sink was called (%s)", name, shapes[sh].name, c,
                     g_sink_log.empty() ? "-" : g_sink_log[0].sink.c_str());
            TEST_ASSERT_EQUAL_INT_MESSAGE(0, (int)g_sink_log.size(), msg);
        }
        else
        {
            snprintf(msg, sizeof(msg), "%s %s control: counted as blocked", name, shapes[sh].name);
            TEST_ASSERT_EQUAL_INT_MESSAGE(0, (int)g_blocked_drops.size(), msg);
            snprintf(msg, sizeof(msg), "%s %s control: not forwarded to EXTUDP", name, shapes[sh].name);
            TEST_ASSERT_EQUAL_INT_MESSAGE(1, (int)g_extern.size(), msg);
            snprintf(msg, sizeof(msg), "%s %s control: not displayed", name, shapes[sh].name);
            TEST_ASSERT_TRUE_MESSAGE(g_sendDisplayText_calls + g_sendDisplayPosition_calls > 0, msg);
            if (sh == 0)   // DM to the own call: ACKed, not relayed
            {
                snprintf(msg, sizeof(msg), "%s %s control: no ACK", name, shapes[sh].name);
                TEST_ASSERT_TRUE_MESSAGE(g_ack_ids.size() > 0 || txRingDepth() > depth0, msg);
            }
            else
            {
                snprintf(msg, sizeof(msg), "%s %s control: not relayed", name, shapes[sh].name);
                TEST_ASSERT_TRUE_MESSAGE(txRingDepth() > depth0, msg);
            }
        }
        blockListSet("");
    }
}

// HN-UPLOAD-01: a neighbour report (HN) speaks for the station that sent it and is never relayed. Out of the server it
// must not reach the air or any other sink, and its id must stay new for the copy this node may still hear itself.
// Case 0: HN from the server. Control: a normal HEY to "HG" is still relayed.
static void test_server_hn_report_has_no_effect_on_both(void)
{
    const char *dests[2] = {"HN", "HG"};
    const char *payloads[2] = {"R5;N3;OE1ABC-91,11;OE1ABC-1,0;OE1ABC-98,-4;", "R5;"};
    for (int c = 0; c < 2; c++)
    for (int side = 0; side < 2; side++)
    {
        const char *name = side ? "nrf52" : "esp32";
        const uint32_t id = 0x6300 + (uint32_t)(c * 2 + side);
        uint8_t tmpl[BUF_CAP];
        memset(tmpl, 0, sizeof(tmpl));
        uint16_t len = build_gate_datagram(tmpl, "OE1ABC-14", dests[c], '@', payloads[c], id);
        recorder_reset();
        bEXTUDP = true;
        hasExternIPaddress = true;
        bKISS = true;
        const uint32_t rx0 = gwLinkRxCount();
        int depth0 = txRingDepth();
        uint8_t buf[BUF_CAP];
        copy_into(buf, tmpl, len);
        if (side) handleUdpFrame_nrf52(buf, len, IPAddress(1, 2, 3, 4));
        else      handleUdpFrame_esp32(buf, len, IPAddress(1, 2, 3, 4));
        uint8_t mid[4] = {(uint8_t)id, (uint8_t)(id >> 8), (uint8_t)(id >> 16), (uint8_t)(id >> 24)};
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(rx0 + 1, gwLinkRxCount(), name);   // still a sign of life of the server
        if (c == 0)
        {
            TEST_ASSERT_EQUAL_INT_MESSAGE(depth0, txRingDepth(), name);
            TEST_ASSERT_EQUAL_INT_MESSAGE(0, (int)g_extern.size(), name);
            TEST_ASSERT_EQUAL_INT_MESSAGE(0, (int)g_sink_log.size(), name);
            TEST_ASSERT_TRUE_MESSAGE(is_new_packet(mid), name);
        }
        else
        {
            TEST_ASSERT_TRUE_MESSAGE(txRingDepth() > depth0, name);
            TEST_ASSERT_EQUAL_INT_MESSAGE(1, (int)g_extern.size(), name);
        }
    }
}

// BLK-01: a frame decodeAPRS() rejects is still forwarded to EXTUDP (the tap
// stays independent of the block check), even with a non-empty block list.
static void test_agreement_blk01_undecodable_frame_still_reaches_extudp_on_both(void)
{
    for (int side = 0; side < 2; side++)
    {
        const char *name = side ? "nrf52" : "esp32";
        recorder_reset();
        g_blocked_drops.clear();
        blockListSet("DK5EN-7");
        bEXTUDP = true;
        hasExternIPaddress = true;
        uint8_t buf[BUF_CAP];
        memset(buf, 0, sizeof(buf));
        uint16_t len = build_gate_raw(buf, 0x3A, 0x41, 4);   // too short for decodeAPRS
        if (side) handleUdpFrame_nrf52(buf, len, IPAddress(1, 2, 3, 4));
        else      handleUdpFrame_esp32(buf, len, IPAddress(1, 2, 3, 4));
        char msg[96];
        snprintf(msg, sizeof(msg), "%s: undecodable frame lost on the EXTUDP tap", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(1, (int)g_extern.size(), msg);
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, (int)g_blocked_drops.size(), msg);
        blockListSet("");
    }
}

static void test_agreement_decodeaprs_reject_suppresses_processing_on_both(void)
{
    // DR-06 (2026-09-12 decided nrf52-correct, fable Finding 7 on the
    // display-call/ring-insert gap): decodeAPRS() returns 0x00
    // (aprs_functions.cpp) for a GATE frame whose logical body is shorter
    // than 16 bytes. Both platforms now capture the return value and gate
    // ALL further processing on it (udp_frame.cpp
    // udp_frame.cpp) -- previously ESP32 discarded it and
    // kept dispatching on the RAW msg_type_b byte read straight off the
    // wire, so a rejected 0x21 ('!' position) frame still ran
    // sendDisplayPosition() and unconditionally inserted msg_id 0 into the
    // dedup ring, neither gated by the RX-01 bSrcUnconfigured check either.
    // The relay itself was suppressed on ESP32 even before the fix, but
    // only by accident: isUnconfiguredCall("") (the source_call a failed
    // decode leaves behind) reads true, so bUDPtoLoraSend was false
    // regardless -- pinned below too, so a future regression that removes
    // the decode gate would still be caught even if it happened to leave
    // the relay path closed.
    uint8_t tmpl[BUF_CAP];
    memset(tmpl, 0, sizeof(tmpl));
    // Body: type 0x21 + 4 non-zero fill bytes -> rsize 5, under decodeAPRS's
    // 16-byte floor (aprs_functions.cpp).
    uint16_t len = build_gate_raw(tmpl, 0x21, 0xAB, 4);

    for (int side = 0; side < 2; side++)
    {
        const char *name = side ? "nrf52" : "esp32";
        recorder_reset();
        bDisplayInfo = true;
        uint8_t buf[BUF_CAP];
        int depth0 = txRingDepth();
        copy_into(buf, tmpl, len);
        if (side) handleUdpFrame_nrf52(buf, len, IPAddress(1, 2, 3, 4));
        else      handleUdpFrame_esp32(buf, len, IPAddress(1, 2, 3, 4));

        char msg[96];
        snprintf(msg, sizeof(msg), "%s printed a frame decodeAPRS() rejected", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, (int)g_printed.size(), msg);
        snprintf(msg, sizeof(msg), "%s called sendDisplayPosition() on a frame decodeAPRS() rejected", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, g_sendDisplayPosition_calls, msg);
        snprintf(msg, sizeof(msg), "%s inserted a decode-rejected frame's msg_id into the dedup ring", name);
        TEST_ASSERT_EQUAL_UINT8_MESSAGE(0, loraWrite.load(), msg);
        snprintf(msg, sizeof(msg), "%s relayed a frame decodeAPRS() rejected", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(depth0, txRingDepth(), msg);
    }
}

static void test_agreement_conf_zero_address_guard_on_both(void)
{
    // DR-08 (2026-09-12 decided esp32-correct): both platforms now reject a
    // CONF frame when the source doesn't match the resolved gateway OR the
    // resolved gateway address is still unresolved (0.0.0.0) -- an
    // explicit, independent check (udp_frame.cpp
    // udp_frame.cpp). Previously nRF52 checked only equality, so
    // a CONF datagram whose OWN source happened to read 0.0.0.0 slipped
    // through while udp_dest_addr was itself still unresolved
    // (0.0.0.0 before DHCP/pre-resolve).
    uint8_t tmpl[BUF_CAP];
    memset(tmpl, 0, sizeof(tmpl));
    uint16_t len = build_conf_datagram(tmpl, "DK5EN-8");

    // ESP32: gateway address unresolved (node_hostip == 0) -- the frame's
    // OWN source also reads 0.0.0.0, so the plain equality check alone
    // would pass; the explicit zero-guard is what rejects it.
    recorder_reset();
    node_hostip = IPAddress(0, 0, 0, 0);
    uint8_t buf[BUF_CAP];
    copy_into(buf, tmpl, len);
    handleUdpFrame_esp32(buf, len, IPAddress(0, 0, 0, 0));
    TEST_ASSERT_EQUAL_STRING_MESSAGE("DK5EN-1", meshcom_settings.node_call,
                                     "esp32 applied a CONF while the gateway address was unresolved (0.0.0.0)");
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, g_save_settings_calls,
                                  "esp32 saved settings from a CONF received before the gateway address resolved");

    // nRF52: same scenario -- udp_dest_addr defaults to 0.0.0.0 (unresolved,
    // see recorder_reset()'s `neth = NrfETH();`) and the source also reads
    // 0.0.0.0; the explicit zero-guard now rejects this here too.
    recorder_reset();
    TEST_ASSERT_TRUE_MESSAGE((uint32_t)neth.udp_dest_addr == 0,
                             "fixture assumption broken: neth.udp_dest_addr is not 0.0.0.0 by default");
    copy_into(buf, tmpl, len);
    handleUdpFrame_nrf52(buf, len, IPAddress(0, 0, 0, 0));
    TEST_ASSERT_EQUAL_STRING_MESSAGE("DK5EN-1", meshcom_settings.node_call,
                                     "nrf52 applied a CONF while the gateway address was unresolved (0.0.0.0)");
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, g_save_settings_calls,
                                  "nrf52 saved settings from a CONF received before the gateway address resolved");
}

static void test_agreement_ack_phone_frame_attribution_on_both(void)
{
    // DR-09 (2026-09-12 decided esp32-correct, via the shared helper): the
    // BLE ack/rej phone frame built when a UDP-received text message
    // carries a ":ack"/":rej" payload. Both platforms now build it via the
    // shared buildAckPhoneFrame() (src/ack_attribution.h), which appends
    // the acknowledging callsign as a variable-length suffix and forwards
    // the real length (udp_frame.cpp
    // udp_frame.cpp). Previously nRF52 hand-rolled the same
    // 7-byte base frame inline and always called addBLEOutBuffer(print_buff,
    // 7) -- no attribution suffix was ever attached (the status byte itself
    // was already brought in line earlier by DRY-21).
    uint8_t tmpl[BUF_CAP];
    memset(tmpl, 0, sizeof(tmpl));
    // Destination == own node_call, NOT "*" (which would force iAckPos back
    // to 0 before the ack branch is even reached); payload carries ":ack"
    // at a position > 0.
    uint16_t len = build_gate_datagram(tmpl, "DK5EN-9", "DK5EN-1", ':', "DK5EN-9  :ack3", 0x7007);

    const char *attribution = "DK5EN-9";
    uint16_t expected_len = (uint16_t)(7 + strlen(attribution));

    for (int side = 0; side < 2; side++)
    {
        const char *name = side ? "nrf52" : "esp32";
        recorder_reset();
        uint8_t buf[BUF_CAP];
        copy_into(buf, tmpl, len);
        if (side) handleUdpFrame_nrf52(buf, len, IPAddress(1, 2, 3, 4));
        else      handleUdpFrame_esp32(buf, len, IPAddress(1, 2, 3, 4));

        char msg[96];
        snprintf(msg, sizeof(msg), "%s did not build an ack phone frame", name);
        TEST_ASSERT_TRUE_MESSAGE(g_ble.size() >= 1, msg);
        snprintf(msg, sizeof(msg), "%s ack frame indicator byte", name);
        TEST_ASSERT_EQUAL_UINT8_MESSAGE(0x41, g_ble[0][0], msg);
        snprintf(msg, sizeof(msg), "%s did not attribute the ack -- the frame length does not "
                                    "match base(7)+attribution", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE((int)expected_len, (int)g_ble[0].size(), msg);
        snprintf(msg, sizeof(msg), "%s ack frame attribution length byte", name);
        TEST_ASSERT_EQUAL_UINT8_MESSAGE((uint8_t)strlen(attribution), g_ble[0][6], msg);
        for (size_t i = 0; i < strlen(attribution); i++)
        {
            snprintf(msg, sizeof(msg), "%s ack frame attribution byte mismatch", name);
            TEST_ASSERT_EQUAL_UINT8_MESSAGE((uint8_t)attribution[i], g_ble[0][7 + i], msg);
        }
    }
}

// PN retry (dk5en-xor, replaces the removed stage 1 DM outbox): a DM's ack
// arriving over the SERVER/UDP ingress must stop the waiting TX-ring slot
// too, exactly when checkOwnTx() recognizes the acked id as one of our own --
// findAndStopRingSlotNoRm1(msg_counter) and stoHolderClear(msg_counter) at the
// call site in udp_frame.cpp. This replaces
// test_regression_server_ack_stops_outbox_ladder_on_both (the stage 1 outbox
// it exercised is gone); the own-DM branch of the server-ack path was
// otherwise uncovered by any twin test.
static void test_regression_server_ack_own_dm_stops_ring_on_both(void)
{
    uint8_t tmpl[BUF_CAP];
    memset(tmpl, 0, sizeof(tmpl));
    // Destination == own node_call, NOT "*"; payload carries ":ack" at a
    // position > 0, same shape as the DR-09 attribution test above.
    uint16_t len = build_gate_datagram(tmpl, "DK5EN-9", "DK5EN-1", ':', "DK5EN-9  :ack7", 0x7207);

    uint32_t expected_msg_id = ((_GW_ID & 0x3FFFFF) << 10) | (7 & 0x3FF);

    for (int side = 0; side < 2; side++)
    {
        const char *name = side ? "nrf52" : "esp32";
        char msg[128];

        // Case 1: checkOwnTx() knows this id -- own DM, the server ack must
        // stop the waiting ring slot and clear any store holder.
        recorder_reset();
        g_own_tx_known.push_back(expected_msg_id);

        uint8_t buf[BUF_CAP];
        copy_into(buf, tmpl, len);
        if (side) handleUdpFrame_nrf52(buf, len, IPAddress(1, 2, 3, 4));
        else      handleUdpFrame_esp32(buf, len, IPAddress(1, 2, 3, 4));

        snprintf(msg, sizeof(msg), "%s did not build an ack phone frame for a known own-tx id", name);
        TEST_ASSERT_TRUE_MESSAGE(g_ble.size() >= 1, msg);
        snprintf(msg, sizeof(msg), "%s ack_status must be 0x02 for a known own-tx id", name);
        TEST_ASSERT_EQUAL_UINT8_MESSAGE(0x02, g_ble[0][5], msg);
        snprintf(msg, sizeof(msg), "%s did not mark own_msg_id[][4] ACK (0x02)", name);
        TEST_ASSERT_EQUAL_UINT8_MESSAGE(0x02, own_msg_id[0][4], msg);

        snprintf(msg, sizeof(msg), "%s did not stop exactly one ring slot for the acked id", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(1, (int)g_ring_stop_calls.size(), msg);
        if (g_ring_stop_calls.size() >= 1)
        {
            snprintf(msg, sizeof(msg), "%s findAndStopRingSlotNoRm1() got the wrong msg id", name);
            TEST_ASSERT_EQUAL_UINT32_MESSAGE(expected_msg_id, g_ring_stop_calls[0], msg);
        }

        snprintf(msg, sizeof(msg), "%s did not clear the store holder for the acked id", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(1, (int)g_sto_holder_clear_calls.size(), msg);
        if (g_sto_holder_clear_calls.size() >= 1)
        {
            snprintf(msg, sizeof(msg), "%s stoHolderClear() got the wrong msg id", name);
            TEST_ASSERT_EQUAL_UINT32_MESSAGE(expected_msg_id, g_sto_holder_clear_calls[0], msg);
        }

        // Case 2: checkOwnTx() does not know this id -- a plain unattributed
        // ack (same as the DR-09 test above), no ring stop, no holder clear.
        recorder_reset();

        uint8_t buf2[BUF_CAP];
        copy_into(buf2, tmpl, len);
        if (side) handleUdpFrame_nrf52(buf2, len, IPAddress(1, 2, 3, 4));
        else      handleUdpFrame_esp32(buf2, len, IPAddress(1, 2, 3, 4));

        snprintf(msg, sizeof(msg), "%s did not build an ack phone frame for an unknown own-tx id", name);
        TEST_ASSERT_TRUE_MESSAGE(g_ble.size() >= 1, msg);
        snprintf(msg, sizeof(msg), "%s ack_status must stay 0x01 for an unknown own-tx id", name);
        TEST_ASSERT_EQUAL_UINT8_MESSAGE(0x01, g_ble[0][5], msg);
        snprintf(msg, sizeof(msg), "%s stopped a ring slot for an id it never sent", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, (int)g_ring_stop_calls.size(), msg);
        snprintf(msg, sizeof(msg), "%s cleared a store holder for an id it never sent", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, (int)g_sto_holder_clear_calls.size(), msg);
    }
}

// F1 (soak 2026-09-28 finding 1): a server-delivered ACK for an own DM must
// feed the ack=/rtt= counters -- once per DM, RTT taken at the FIRST ack. The
// gateway path used to skip dmStatNoteAck()/dmstat_peer_ack entirely, so a DM
// acked only via the server showed ack=0 and no RTT sample. Red without the
// hook in udp_frame.cpp (peer_ack stays 0).
// The LoRa path (lora_functions.cpp) is not built in this env; its half of
// "a later ack for the same NNN counts nothing" is the dmStatNoteAck() == false
// contract, pinned in test_dm_stats, which both call sites gate on.
static void test_regression_server_ack_own_dm_counts_ack_and_rtt_once_on_both(void)
{
    uint8_t tmpl[BUF_CAP];
    memset(tmpl, 0, sizeof(tmpl));
    uint16_t len = build_gate_datagram(tmpl, "DK5EN-9", "DK5EN-1", ':', "DK5EN-9  :ack7", 0x7207);

    uint32_t expected_msg_id = ((_GW_ID & 0x3FFFFF) << 10) | (7 & 0x3FF);

    for (int side = 0; side < 2; side++)
    {
        const char *name = side ? "nrf52" : "esp32";
        char msg[128];

        recorder_reset();
        g_own_tx_known.push_back(expected_msg_id);

        // Drain whatever earlier tests left in the DM counters.
        dmStatLog();

        const uint32_t t0 = 100000;
        dmStatNoteSent(7, t0);

        // First server ack, 5 s after the send -> one count, RTT bucket 0.
        mc_test_set_millis(t0 + 5000);
        uint8_t buf[BUF_CAP];
        copy_into(buf, tmpl, len);
        if (side) handleUdpFrame_nrf52(buf, len, IPAddress(1, 2, 3, 4));
        else      handleUdpFrame_esp32(buf, len, IPAddress(1, 2, 3, 4));

        snprintf(msg, sizeof(msg), "%s: server ack for an own DM did not count ack=", name);
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(1, dmstat_peer_ack.load(), msg);
        snprintf(msg, sizeof(msg), "%s: server ack for an own DM did not record an RTT sample", name);
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(1, dmstat_rtt[0].load(), msg);

        // The same datagram again (server re-delivery, or a LoRa ack racing
        // it): ring/holder handling repeats, the counters must not.
        mc_test_set_millis(t0 + 30000);
        copy_into(buf, tmpl, len);
        if (side) handleUdpFrame_nrf52(buf, len, IPAddress(1, 2, 3, 4));
        else      handleUdpFrame_esp32(buf, len, IPAddress(1, 2, 3, 4));

        snprintf(msg, sizeof(msg), "%s: a repeated server ack counted ack= a second time", name);
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(1, dmstat_peer_ack.load(), msg);
        snprintf(msg, sizeof(msg), "%s: a repeated server ack added a second RTT sample", name);
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(1, dmstat_rtt[0].load(), msg);
        snprintf(msg, sizeof(msg), "%s: the repeated ack's late RTT landed in a later bucket", name);
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, dmstat_rtt[1].load(), msg);

        // An own-tx id that was never noted in the send table (sent before
        // boot): the status handling runs, but no ack count and no sample.
        dmStatLog();
        recorder_reset();
        g_own_tx_known.push_back(expected_msg_id);
        copy_into(buf, tmpl, len);
        if (side) handleUdpFrame_nrf52(buf, len, IPAddress(1, 2, 3, 4));
        else      handleUdpFrame_esp32(buf, len, IPAddress(1, 2, 3, 4));
        snprintf(msg, sizeof(msg), "%s: an un-noted NNN counted ack=", name);
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, dmstat_peer_ack.load(), msg);

        // A foreign id (checkOwnTx() unknown): never counted.
        dmStatNoteSent(7, t0);
        recorder_reset();
        copy_into(buf, tmpl, len);
        if (side) handleUdpFrame_nrf52(buf, len, IPAddress(1, 2, 3, 4));
        else      handleUdpFrame_esp32(buf, len, IPAddress(1, 2, 3, 4));
        snprintf(msg, sizeof(msg), "%s: an ack for a foreign id counted ack=", name);
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, dmstat_peer_ack.load(), msg);

        // Leave no noted NNN 7 behind for the next side / test.
        dmStatNoteAck(7, t0);
        dmStatLog();
    }
}

// DM-17 (soak 2026-09-28 advisor item): a `:rej` reply for an own DM entered the
// ACK branch and fed dmStatNoteAck(), so it counted as ack= and took the RTT
// sample (and consumed the send-table entry, so the real :ack later counted
// nothing). Only `:ack` may count. Red without the ack.kind == ACK_TEXT_ACK gate
// in udp_frame.cpp (peer_ack 1 and rtt[0] 1 after the
// :rej). The LoRa call site (lora_functions.cpp) is not built in this env and
// carries the same gate.
// Web GUI tick fix (docs/webgui-ack-ticks-verdict-20261004.md, advisor
// must-fix): a held DM is acked hours later, long after its own_msg_id ring
// slot was recycled. checkOwnTx() then finds nothing, so before the fix the
// durable status row kept 0x04 and the web page showed "held" forever. The
// server-ingress ack must upgrade the row by msg_id on both platforms.
static void test_regression_server_late_ack_upgrades_status_row_on_both(void)
{
    uint8_t tmpl[BUF_CAP];
    memset(tmpl, 0, sizeof(tmpl));
    uint16_t len = build_gate_datagram(tmpl, "DK5EN-9", "DK5EN-1", ':', "DK5EN-9  :ack7", 0x7207);
    uint32_t expected_msg_id = ((_GW_ID & 0x3FFFFF) << 10) | (7 & 0x3FF);

    for (int side = 0; side < 2; side++)
    {
        const char *name = side ? "nrf52" : "esp32";
        char msg[128];

        recorder_reset();               // ring knows nothing: the slot was recycled
        ownMsgStatusReset();
        ownMsgStatusRegister(expected_msg_id);
        ownMsgStatusSet(expected_msg_id, 0x04);   // held by a store node

        uint8_t buf[BUF_CAP];
        copy_into(buf, tmpl, len);
        if (side) handleUdpFrame_nrf52(buf, len, IPAddress(1, 2, 3, 4));
        else      handleUdpFrame_esp32(buf, len, IPAddress(1, 2, 3, 4));

        snprintf(msg, sizeof(msg), "%s: late ack did not upgrade the durable status row to ACK", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(0x02, ownMsgStatusGet(expected_msg_id), msg);
    }
}

static void test_regression_server_rej_own_dm_counts_nothing_on_both(void)
{
    uint8_t rejTmpl[BUF_CAP];
    memset(rejTmpl, 0, sizeof(rejTmpl));
    uint16_t rejLen = build_gate_datagram(rejTmpl, "DK5EN-9", "DK5EN-1", ':', "DK5EN-9  :rej7", 0x7207);

    uint8_t ackTmpl[BUF_CAP];
    memset(ackTmpl, 0, sizeof(ackTmpl));
    uint16_t ackLen = build_gate_datagram(ackTmpl, "DK5EN-9", "DK5EN-1", ':', "DK5EN-9  :ack7", 0x7208);

    uint32_t expected_msg_id = ((_GW_ID & 0x3FFFFF) << 10) | (7 & 0x3FF);

    for (int side = 0; side < 2; side++)
    {
        const char *name = side ? "nrf52" : "esp32";
        char msg[128];

        recorder_reset();
        g_own_tx_known.push_back(expected_msg_id);

        dmStatLog();

        const uint32_t t0 = 100000;
        dmStatNoteSent(7, t0);

        // The :rej for our own DM 7, 5 s after the send.
        mc_test_set_millis(t0 + 5000);
        uint8_t buf[BUF_CAP];
        copy_into(buf, rejTmpl, rejLen);
        if (side) handleUdpFrame_nrf52(buf, rejLen, IPAddress(1, 2, 3, 4));
        else      handleUdpFrame_esp32(buf, rejLen, IPAddress(1, 2, 3, 4));

        snprintf(msg, sizeof(msg), "%s: a :rej for an own DM counted ack=", name);
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, dmstat_peer_ack.load(), msg);
        snprintf(msg, sizeof(msg), "%s: a :rej for an own DM recorded an RTT sample", name);
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, dmstat_rtt[0].load(), msg);

        // The :rej must not have consumed the send-table entry: the real
        // :ack that follows still counts once, RTT taken from the send.
        recorder_reset();
        g_own_tx_known.push_back(expected_msg_id);
        mc_test_set_millis(t0 + 8000);
        copy_into(buf, ackTmpl, ackLen);
        if (side) handleUdpFrame_nrf52(buf, ackLen, IPAddress(1, 2, 3, 4));
        else      handleUdpFrame_esp32(buf, ackLen, IPAddress(1, 2, 3, 4));

        snprintf(msg, sizeof(msg), "%s: the :ack after a :rej did not count ack=", name);
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(1, dmstat_peer_ack.load(), msg);
        snprintf(msg, sizeof(msg), "%s: the :ack after a :rej did not record its RTT sample", name);
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(1, dmstat_rtt[0].load(), msg);

        // Leave the counters clean for the next side / test.
        dmStatLog();
    }
}

// Wave 4 (docs/snf-port-campaign.md, port map Group B / 150b0a4a): a
// server-ingress `:sto` custody notice for one of our own outgoing DMs must
// be CONSUMED -- not displayed as a chat text, not relayed to the phone as
// a plain message -- and must yield the HELD status (BLE ack frame, status
// ACK_STATUS_HELD/0x04, holder attribution) instead. Red without the src
// hook: stoNoticeParse()/stoHolderNote() are never called, own_msg_id[][4]
// never reaches 0x04, and the notice is displayed like an ordinary DM text
// (g_sendDisplayText_calls > 0, no HELD ack frame built).
static void test_regression_sto_notice_consumed_yields_held_status_on_both(void)
{
    const uint16_t nnn = 42;
    const char *holder = "DK5EN-93";
    char payload[64];
    snprintf(payload, sizeof(payload), "%-9.9s:sto%03u %s", holder, (unsigned)nnn, "DK5EN-14");

    uint8_t tmpl[BUF_CAP];
    memset(tmpl, 0, sizeof(tmpl));
    // Destination == own node_call ("DK5EN-1", set by recorder_reset()), NOT
    // "*"; source is the store node that sent the notice.
    uint16_t len = build_gate_datagram(tmpl, holder, "DK5EN-1", ':', payload, 0x9101);

    uint32_t expected_msg_id = ((_GW_ID & 0x3FFFFF) << 10) | (nnn & 0x3FF);

    for (int side = 0; side < 2; side++)
    {
        const char *name = side ? "nrf52" : "esp32";
        recorder_reset();
        // own_msg_id[0] models the slot for the DM this notice is about --
        // checkOwnTx()/g_own_tx_known is index-aligned with own_msg_id[], see
        // the comment at their declaration above.
        g_own_tx_known.push_back(expected_msg_id);

        uint8_t buf[BUF_CAP];
        copy_into(buf, tmpl, len);
        if (side) handleUdpFrame_nrf52(buf, len, IPAddress(1, 2, 3, 4));
        else      handleUdpFrame_esp32(buf, len, IPAddress(1, 2, 3, 4));

        char msg[144];
        snprintf(msg, sizeof(msg), "%s did not call stoHolderNote() for the :sto notice", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(1, (int)g_sto_holder_note_calls.size(), msg);
        snprintf(msg, sizeof(msg), "%s stoHolderNote() holder-callsign mismatch", name);
        TEST_ASSERT_EQUAL_STRING_MESSAGE(holder, g_sto_holder_note_calls[0].holder.c_str(), msg);
        snprintf(msg, sizeof(msg), "%s stoHolderNote() NNN mismatch", name);
        TEST_ASSERT_EQUAL_UINT16_MESSAGE(nnn, g_sto_holder_note_calls[0].nnn, msg);
        snprintf(msg, sizeof(msg), "%s stoHolderNote() msg_id mismatch", name);
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(expected_msg_id, g_sto_holder_note_calls[0].msg_id, msg);

        snprintf(msg, sizeof(msg), "%s did not mark own_msg_id[][4] HELD (0x04)", name);
        TEST_ASSERT_EQUAL_UINT8_MESSAGE(0x04, own_msg_id[0][4], msg);

        snprintf(msg, sizeof(msg), "%s did not build exactly one BLE frame (HELD ack, nothing else)", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(1, (int)g_ble.size(), msg);
        snprintf(msg, sizeof(msg), "%s HELD ack frame indicator byte", name);
        TEST_ASSERT_EQUAL_UINT8_MESSAGE(0x41, g_ble[0][0], msg);
        snprintf(msg, sizeof(msg), "%s HELD ack frame status byte must be ACK_STATUS_HELD (0x04)", name);
        TEST_ASSERT_EQUAL_UINT8_MESSAGE(ACK_STATUS_HELD, g_ble[0][5], msg);
        snprintf(msg, sizeof(msg), "%s HELD ack frame attribution length byte", name);
        TEST_ASSERT_EQUAL_UINT8_MESSAGE((uint8_t)strlen(holder), g_ble[0][6], msg);
        for (size_t i = 0; i < strlen(holder); i++)
        {
            snprintf(msg, sizeof(msg), "%s HELD ack frame attribution byte mismatch", name);
            TEST_ASSERT_EQUAL_UINT8_MESSAGE((uint8_t)holder[i], g_ble[0][7 + i], msg);
        }

        snprintf(msg, sizeof(msg), "%s displayed a :sto notice as a chat text (must be consumed, not shown)", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, g_sendDisplayText_calls, msg);
    }
}

// N2 (EXTUDP-STATUS-01, site A8): the HELD notice also reaches the EXTUDP peer, once,
// status 4, origin "udp", loop-side ring (this runs in the main loop, not in OnRxDone).
static void test_n2_held_notice_mirrors_one_status4_ack_origin_udp_on_both(void)
{
    const uint16_t nnn = 42;
    const char *holder = "DK5EN-93";
    char payload[64];
    snprintf(payload, sizeof(payload), "%-9.9s:sto%03u %s", holder, (unsigned)nnn, "DK5EN-14");
    uint8_t tmpl[BUF_CAP];
    memset(tmpl, 0, sizeof(tmpl));
    uint16_t len = build_gate_datagram(tmpl, holder, "DK5EN-1", ':', payload, 0x9101);
    uint32_t expected_msg_id = ((_GW_ID & 0x3FFFFF) << 10) | (nnn & 0x3FF);

    for (int side = 0; side < 2; side++)
    {
        const char *name = side ? "nrf52" : "esp32";
        recorder_reset();
        g_own_tx_known.push_back(expected_msg_id);
        uint8_t buf[BUF_CAP];
        copy_into(buf, tmpl, len);
        if (side) handleUdpFrame_nrf52(buf, len, IPAddress(1, 2, 3, 4));
        else      handleUdpFrame_esp32(buf, len, IPAddress(1, 2, 3, 4));

        char msg[96];
        snprintf(msg, sizeof(msg), "%s: HELD notice must record exactly one EXTUDP mirror", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(1, (int)g_extern_mirror.size(), msg);
        TEST_ASSERT_EQUAL_UINT8(ACK_STATUS_HELD, g_extern_mirror[0].status);
        TEST_ASSERT_EQUAL_UINT32(expected_msg_id, g_extern_mirror[0].msg_id);
        TEST_ASSERT_EQUAL_STRING(holder, g_extern_mirror[0].from.c_str());
        TEST_ASSERT_EQUAL_STRING("udp", g_extern_mirror[0].via.c_str());
        TEST_ASSERT_FALSE(g_extern_mirror[0].fromRadio);
    }
}

// ---------------------------------------------------------------------------
// SNF-GW-04 (#1188): server ingress of the store node. A GATE text frame for a
// callsign that is not this node's exact call runs the same ack/store
// decision OnRxDone runs (msgstore_hook.h), BEFORE the own call is appended to
// the source path. Before the hook, neither handler ever called msgstore*, so a
// PM from the server to a sibling SSID of the node was never held.
// ---------------------------------------------------------------------------

// 0 = both sides. Set to 1 only to look at the nRF52 side on its own while the
// ESP32 copy is known to disagree (fail-before demonstration).
#ifndef MS_FIRST_SIDE
#define MS_FIRST_SIDE 0
#endif

// Feeds one GATE text datagram to one side after a full reset. Node is
// DK5EN-90 with store mode `own`; the caller adjusts g_ms_* afterwards via
// `setup`.
static void ms_feed(int side, const char *srcPath, const char *dest, const char *payload,
                    uint32_t msg_id, void (*setup)(void) = nullptr)
{
    recorder_reset();
    snprintf(meshcom_settings.node_call, sizeof(meshcom_settings.node_call), "DK5EN-90");
    g_ms_mode_own = true;
    if (setup) setup();

    uint8_t tmpl[BUF_CAP];
    memset(tmpl, 0, sizeof(tmpl));
    uint16_t len = build_gate_datagram(tmpl, srcPath, dest, ':', payload, msg_id);

    uint8_t buf[BUF_CAP];
    copy_into(buf, tmpl, len);
    if (side) handleUdpFrame_nrf52(buf, len, IPAddress(1, 2, 3, 4));
    else      handleUdpFrame_esp32(buf, len, IPAddress(1, 2, 3, 4));
}

static void test_regression_server_pm_to_sibling_ssid_is_stored_on_both(void)
{
    for (int side = MS_FIRST_SIDE; side < 2; side++)
    {
        const char *name = side ? "nrf52" : "esp32";
        char msg[120];

        ms_feed(side, "DK5EN-14", "DK5EN-92", "hallo{123", 0x5101);

        snprintf(msg, sizeof(msg), "%s: server PM to sibling SSID must be stored exactly once", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(1, (int)g_ms_store.size(), msg);
        TEST_ASSERT_EQUAL_STRING("DK5EN-14", g_ms_store[0].src.c_str());
        TEST_ASSERT_EQUAL_STRING("DK5EN-92", g_ms_store[0].dst.c_str());
        TEST_ASSERT_EQUAL_UINT16(123, g_ms_store[0].nnn);
        TEST_ASSERT_EQUAL_STRING_MESSAGE("hallo", g_ms_store[0].text.c_str(), "stored text must be stripped of {NNN");
        snprintf(msg, sizeof(msg), "%s: a store must not also record an ack", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, (int)g_ms_ack.size(), msg);
    }
}

static void test_agreement_server_pm_with_own_call_in_path_not_stored_on_both(void)
{
    // Echo guard: the path already carries this node's call (the frame went
    // out through us once) -- must be judged BEFORE the handler appends it.
    for (int side = MS_FIRST_SIDE; side < 2; side++)
    {
        const char *name = side ? "nrf52" : "esp32";
        char msg[120];

        ms_feed(side, "DK5EN-14,DK5EN-90", "DK5EN-92", "hallo{123", 0x5102);

        snprintf(msg, sizeof(msg), "%s: echo of an own-path frame was stored", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, (int)g_ms_store.size(), msg);
        snprintf(msg, sizeof(msg), "%s: echo guard frame recorded an ack", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, (int)g_ms_ack.size(), msg);
    }
}

static void test_agreement_server_ack_for_held_pm_reaches_msgstore_on_both(void)
{
    for (int side = MS_FIRST_SIDE; side < 2; side++)
    {
        const char *name = side ? "nrf52" : "esp32";
        char msg[120];

        ms_feed(side, "DK5EN-92", "DK5EN-14", "DK5EN-9  :ack123", 0x5103);

        snprintf(msg, sizeof(msg), "%s: server :ack123 must call msgstoreOnAck once", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(1, (int)g_ms_ack.size(), msg);
        TEST_ASSERT_EQUAL_STRING("DK5EN-92", g_ms_ack[0].acker.c_str());
        TEST_ASSERT_EQUAL_STRING("DK5EN-14", g_ms_ack[0].sender.c_str());
        TEST_ASSERT_EQUAL_UINT16(123, g_ms_ack[0].nnn);
        snprintf(msg, sizeof(msg), "%s: an ack must not store", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, (int)g_ms_store.size(), msg);
    }
}

// FNK-05: a DM that only quotes an ack is a text. It is stored for the held
// receiver like any other DM and acknowledges nothing.
static void test_agreement_quoted_ack_is_a_text_on_both(void)
{
    for (int side = MS_FIRST_SIDE; side < 2; side++)
    {
        const char *name = side ? "nrf52" : "esp32";

        ms_feed(side, "DK5EN-92", "DK5EN-14", "saw :ack035 twice{124", 0x5104);

        TEST_ASSERT_EQUAL_INT_MESSAGE(0, (int)g_ms_ack.size(), name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(1, (int)g_ms_store.size(), name);
    }
}

static void ms_setup_pn_repeat(void) { g_ms_pn_repeat = true; }
static void ms_setup_mode_off(void) { g_ms_mode_own = false; }

static void test_agreement_server_pm_pn_repeat_not_stored_on_both(void)
{
    for (int side = MS_FIRST_SIDE; side < 2; side++)
    {
        const char *name = side ? "nrf52" : "esp32";
        char msg[120];

        ms_feed(side, "DK5EN-14", "DK5EN-92", "hallo{123", 0x5104, ms_setup_pn_repeat);

        snprintf(msg, sizeof(msg), "%s: a repeat XOR copy of a PN was stored", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, (int)g_ms_store.size(), msg);
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, (int)g_ms_ack.size(), msg);
    }
}

static void test_agreement_server_frames_outside_the_mailbox_make_no_call_on_both(void)
{
    struct Case { const char *label; const char *dest; const char *payload; void (*setup)(void); };
    static const Case cases[] = {
        { "group",        "9",        "hallo{123",     nullptr },
        { "star",         "*",        "hallo{123",     nullptr },
        { "ping",         "DK5EN-92", "{ping}",        nullptr },
        { "rm1 command",  "DK5EN-92", "RM1 status{12", nullptr },
        { "not eligible", "DK5EN-92", "hallo{123",     ms_setup_mode_off },
        { "other base",   "DK6ABC-1", "hallo{123",     nullptr },
    };
    // Advisor SNF-GW W2 R1: a PM from an unconfigured source (XX0XXX) is
    // dropped by the RF path (RX-01) and must not be stored from the server
    // either. Fed below with that source; pinned on both sides.

    for (int side = MS_FIRST_SIDE; side < 2; side++)
    {
        const char *name = side ? "nrf52" : "esp32";
        uint32_t id = 0x5200;
        for (const Case &c : cases)
        {
            ms_feed(side, "DK5EN-14", c.dest, c.payload, ++id, c.setup);

            char msg[120];
            snprintf(msg, sizeof(msg), "%s: %s frame reached msgstoreStore", name, c.label);
            TEST_ASSERT_EQUAL_INT_MESSAGE(0, (int)g_ms_store.size(), msg);
            snprintf(msg, sizeof(msg), "%s: %s frame reached msgstoreOnAck", name, c.label);
            TEST_ASSERT_EQUAL_INT_MESSAGE(0, (int)g_ms_ack.size(), msg);
        }

        ms_feed(side, "XX0XXX", "DK5EN-92", "hallo{123", ++id);
        char msg[120];
        snprintf(msg, sizeof(msg), "%s: PM from an unconfigured source was stored", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, (int)g_ms_store.size(), msg);
    }
}

static void test_agreement_server_pm_to_exact_own_call_not_stored_on_both(void)
{
    // Delivered directly as before; the hook is for frames addressed to
    // someone else only.
    for (int side = MS_FIRST_SIDE; side < 2; side++)
    {
        const char *name = side ? "nrf52" : "esp32";
        char msg[120];

        ms_feed(side, "DK5EN-14", "DK5EN-90", "hallo{123", 0x5105);

        snprintf(msg, sizeof(msg), "%s: PM to the exact own call was stored", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, (int)g_ms_store.size(), msg);
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, (int)g_ms_ack.size(), msg);
        snprintf(msg, sizeof(msg), "%s: PM to the exact own call must still be displayed", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(1, g_sendDisplayText_calls, msg);
    }
}

static void test_agreement_extudp_ack_json_mirrors_ble_ack_on_both(void)
{
    // DR-18 part 2 (docs/ack-wer-hat-quittiert.md §6.3, implemented
    // 2026-09-17 wave W6): the same ":ack" frame as the DR-09 test just
    // above also queues an EXTUDP status datagram (queueExternAck(),
    // extudp_functions.cpp) at the same call site as the BLE ack frame --
    // same msg_id, same status byte (ack_attribution.h's 0x00/0x01/0x02
    // values ARE the doc's status values, mirrored verbatim, not
    // reinterpreted), same acknowledging callsign, via "udp" (this ack
    // arrived as a UDP GATE-relayed text frame). Deliberately NOT routed
    // through sendExtern() -- see that function's and queueExternAck()'s
    // own comments for why (the widened-type-set alternative was
    // considered and withdrawn).
    uint8_t tmpl[BUF_CAP];
    memset(tmpl, 0, sizeof(tmpl));
    uint16_t len = build_gate_datagram(tmpl, "DK5EN-9", "DK5EN-1", ':', "DK5EN-9  :ack3", 0x7107);

    const char *attribution = "DK5EN-9";
    // msg_counter = ((_GW_ID & 0x3FFFFF) << 10) | (iAckId & 0x3FF); iAckId=3
    // (the digit after ":ack" in the payload above), _GW_ID is the file-scope
    // default set at the top of this file.
    uint32_t expected_msg_id = ((_GW_ID & 0x3FFFFF) << 10) | (3 & 0x3FF);

    for (int side = 0; side < 2; side++)
    {
        const char *name = side ? "nrf52" : "esp32";
        char msg[112];

        // W6b-Nachtrag (Advisor F1): die Ack-Ausleitung haengt jetzt an
        // bEXTUDP, genau wie queueExtern() in lora_functions.cpp:983. Erst der
        // AUS-Fall, damit die Wache selbst gepinnt ist und nicht nur der
        // Normalfall.
        recorder_reset();
        bEXTUDP = false;
        uint8_t off_buf[BUF_CAP];
        copy_into(off_buf, tmpl, len);
        if (side) handleUdpFrame_nrf52(off_buf, len, IPAddress(1, 2, 3, 4));
        else      handleUdpFrame_esp32(off_buf, len, IPAddress(1, 2, 3, 4));
        snprintf(msg, sizeof(msg), "%s emitted an EXTUDP ack with --extudp off", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, (int)g_extern_ack.size(), msg);

        recorder_reset();
        bEXTUDP = true;
        uint8_t buf[BUF_CAP];
        copy_into(buf, tmpl, len);
        if (side) handleUdpFrame_nrf52(buf, len, IPAddress(1, 2, 3, 4));
        else      handleUdpFrame_esp32(buf, len, IPAddress(1, 2, 3, 4));

        snprintf(msg, sizeof(msg), "%s did not queue an EXTUDP ack datagram for a BLE ack frame", name);
        TEST_ASSERT_TRUE_MESSAGE(g_extern_ack.size() >= 1, msg);

        snprintf(msg, sizeof(msg), "%s EXTUDP ack msg_id does not match the BLE ack frame's", name);
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(expected_msg_id, g_extern_ack[0].msg_id, msg);

        snprintf(msg, sizeof(msg), "%s EXTUDP ack status does not match the BLE ack frame's status byte (g_ble[0][5])", name);
        TEST_ASSERT_EQUAL_UINT8_MESSAGE(g_ble[0][5], g_extern_ack[0].status, msg);

        snprintf(msg, sizeof(msg), "%s EXTUDP ack 'from' does not match the attributed callsign", name);
        TEST_ASSERT_EQUAL_STRING_MESSAGE(attribution, g_extern_ack[0].from.c_str(), msg);

        snprintf(msg, sizeof(msg), "%s EXTUDP ack 'via' must be \"udp\"", name);
        TEST_ASSERT_EQUAL_STRING_MESSAGE("udp", g_extern_ack[0].via.c_str(), msg);
    }
}

// ===========================================================================
// DRIFT (deliberate): KISS/TCP exists on ESP32 only
// ===========================================================================

// Upstream f070ad50 taps server-relayed TEXT/POSITION frames into queueKiss()
// inside its monolithic getMeshComUDPpacket(). That body lives in
// handleUdpFrame_esp32() here since the C1/U1 carve, so the 2026-09-25
// upstream merge resolved the udp_functions.cpp conflict to our side and
// silently dropped the tap; it was re-anchored by hand next to the dedup
// gate. This test fails without it (zero calls). nRF52 has no KISS at all,
// so its handler must never call queueKiss().
static void test_drift_kiss_server_relay_tap_is_esp32_only(void)
{
    uint8_t tmpl[BUF_CAP];
    uint8_t frame[BUF_CAP];
    uint8_t buf[BUF_CAP];
    char msg[96];

    // 1. A fresh GATE text frame with KISS on: queued once, as the exact
    //    decodeAPRS()-compatible frame (datagram minus the GATE indicator),
    //    with the "came from the server" sentinel rssi=99/snr=0.
    memset(tmpl, 0, sizeof(tmpl));
    uint16_t len = build_gate_datagram(tmpl, "DK5EN-2", "9", ':', "kiss tap", 0x7101);
    memset(frame, 0, sizeof(frame));
    uint16_t flen = build_frame(frame, "DK5EN-2", "9", ':', "kiss tap", 0x7101);

    for (int side = 0; side < 2; side++)
    {
        const char *name = side ? "nrf52" : "esp32";
        recorder_reset();
        bKISS = true;
        copy_into(buf, tmpl, len);
        if (side) handleUdpFrame_nrf52(buf, len, IPAddress(1, 2, 3, 4));
        else      handleUdpFrame_esp32(buf, len, IPAddress(1, 2, 3, 4));

        snprintf(msg, sizeof(msg), "%s: queueKiss() call count for a fresh text frame", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(side ? 0 : 1, (int)g_kiss.size(), msg);
    }
    recorder_reset();
    bKISS = true;
    copy_into(buf, tmpl, len);
    handleUdpFrame_esp32(buf, len, IPAddress(1, 2, 3, 4));
    TEST_ASSERT_EQUAL_INT_MESSAGE(1, (int)g_kiss.size(), "esp32: fresh text frame not queued");
    TEST_ASSERT_EQUAL_INT_MESSAGE(flen, (int)g_kiss[0].bytes.size(), "esp32: queued length");
    TEST_ASSERT_EQUAL_MEMORY_MESSAGE(frame, g_kiss[0].bytes.data(), flen, "esp32: queued bytes");
    TEST_ASSERT_EQUAL_INT_MESSAGE(99, g_kiss[0].rssi, "esp32: rssi sentinel");
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, g_kiss[0].snr, "esp32: snr sentinel");

    // 2. The same msg_id again: the dedup gate stops a second delivery.
    copy_into(buf, tmpl, len);
    handleUdpFrame_esp32(buf, len, IPAddress(1, 2, 3, 4));
    TEST_ASSERT_EQUAL_INT_MESSAGE(1, (int)g_kiss.size(), "esp32: repeat was queued twice");

    // 3. KISS off: nothing.
    recorder_reset();
    copy_into(buf, tmpl, len);
    handleUdpFrame_esp32(buf, len, IPAddress(1, 2, 3, 4));
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, (int)g_kiss.size(), "esp32: queued with KISS off");

    // 4. A position frame is queued too.
    recorder_reset();
    bKISS = true;
    memset(tmpl, 0, sizeof(tmpl));
    len = build_gate_datagram(tmpl, "DK5EN-2", "9", '!', "4700.00N/01300.00E-test", 0x7102);
    copy_into(buf, tmpl, len);
    handleUdpFrame_esp32(buf, len, IPAddress(1, 2, 3, 4));
    TEST_ASSERT_EQUAL_INT_MESSAGE(1, (int)g_kiss.size(), "esp32: position frame not queued");

    // 5. A factory-default source (RX-01) is not handed to the KISS client.
    //    The factory call is used ONLY as the source of an inbound frame
    //    under test, as in the RX-01 agreement test above.
    recorder_reset();
    bKISS = true;
    memset(tmpl, 0, sizeof(tmpl));
    len = build_gate_datagram(tmpl, "XX0XXX-00", "9", ':', "unconfigured", 0x7103);
    copy_into(buf, tmpl, len);
    handleUdpFrame_esp32(buf, len, IPAddress(1, 2, 3, 4));
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, (int)g_kiss.size(), "esp32: unconfigured source queued");
}

static void test_agreement_max_zeros_returns_1_without_resetting_on_both(void)
{
    // DR-20 (2026-09-12 decided nrf52-correct on WHO decides, IMPLEMENTED
    // 2026-09-17 wave W6): both handlers now return a status -- 0 handled, 1
    // too many zeros -- instead of ESP32 returning void. ESP32's handler
    // used to call resetMeshComUDP() itself on this path; that call moved to
    // its caller, getMeshComUDP() (src/udp_functions.cpp, outside this
    // handler-only harness and therefore not observable here -- see that
    // function for the reset itself). The handler-level agreement pinned
    // here is exactly that NEITHER handler resets anything on its own any
    // more; WHICH reset the respective caller performs stays
    // platform-specific (ESP32 resets the UDP socket, nRF52 resets DHCP --
    // neither call site links into this native binary, only the handlers
    // do). g_reset_udp (the resetMeshComUDP() sink) is asserted at 0 on both
    // sides as a regression pin: if a handler ever calls it again directly,
    // this fails.
    uint8_t tmpl[BUF_CAP];
    memset(tmpl, 0, sizeof(tmpl));
    const int len = 16;   // even length: both loops read identical pairs
                          // (test_agreement_zero_scan_bound_matches_on_odd_length
                          // below covers the odd-length case)

    for (int side = 0; side < 2; side++)
    {
        const char *name = side ? "nrf52" : "esp32";
        recorder_reset();
        uint8_t buf[BUF_CAP];
        copy_into(buf, tmpl, len);
        int rc;
        if (side)
            rc = handleUdpFrame_nrf52(buf, len, IPAddress(1, 2, 3, 4));
        else
            rc = handleUdpFrame_esp32(buf, len, IPAddress(1, 2, 3, 4));

        char msg[96];
        snprintf(msg, sizeof(msg), "%s must return 1 (too many zeros)", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(1, rc, msg);

        snprintf(msg, sizeof(msg), "%s must not reset anything itself any more -- DR-20 moved "
                                    "the reset to the caller", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, g_reset_udp, msg);
    }
}

// ===========================================================================
// U1 CORPUS DUMP: the ordered sink-call sequence per corpus datagram (test
// plan section 4.4, "Fixture written": native/u1-esp32.txt, native/u1-nrf52.
// txt), consumed by section 9.1's after-run diff. Additive alongside the
// named AGREEMENT/DRIFT cases above -- bulk coverage, not a replacement:
// those pin specific drift with failure messages naming DR rows and reasons,
// which a corpus dump cannot do on its own.
//
// Deliberately excluded from the dump (see the g_sink_log comment above for
// why): raw Serial output and checkOwnTx() reads.
// ===========================================================================

// Corpus format (test/golden/corpus_lint.py, test/golden/mc_frame.py): lines
// starting with '#' are comments, the remaining hex digits (whitespace
// tolerated) are one datagram.
static bool read_hex_corpus_file(const std::string &path, std::vector<uint8_t> &out)
{
    FILE *f = fopen(path.c_str(), "rb");
    if (!f)
        return false;

    std::string hex;
    char line[2048];
    while (fgets(line, sizeof(line), f))
    {
        std::string l(line);
        size_t hashpos = l.find('#');
        if (hashpos != std::string::npos)
            l.erase(hashpos);
        for (char c : l)
            if (isxdigit((unsigned char)c))
                hex.push_back(c);
    }
    fclose(f);

    if (hex.size() % 2 != 0)
        return false;

    auto hexval = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };

    out.clear();
    out.reserve(hex.size() / 2);
    for (size_t i = 0; i < hex.size(); i += 2)
    {
        int hi = hexval(hex[i]);
        int lo = hexval(hex[i + 1]);
        if (hi < 0 || lo < 0)
            return false;
        out.push_back((uint8_t)((hi << 4) | lo));
    }
    return true;
}

// Drives every corpus datagram (sorted filename order) through one platform
// handler, recorder_reset() between EACH datagram -- the dump is one
// sequence PER datagram, not a chained simulation across the corpus, so a
// file's meaning never depends on what ran before it (same discipline the
// named cases above use). Appends "=== <filename>" plus the ordered sink
// lines (or "(no sink calls)") to out_path. Returns the number of corpus
// files processed; fails the test loudly (TEST_ASSERT, not a return code) if
// the corpus directory is missing, unreadable, empty, or any file in it
// fails to parse -- a silently-empty dump is exactly the false-comfort
// artefact this exists to avoid.
static int dump_corpus_for_platform(const std::string &corpus_dir,
                                     const std::string &out_path,
                                     bool nrf52_side)
{
    DIR *d = opendir(corpus_dir.c_str());
    {
        std::string msg = "U1: corpus directory missing or unreadable: " + corpus_dir;
        TEST_ASSERT_NOT_NULL_MESSAGE(d, msg.c_str());
    }

    std::vector<std::string> names;
    struct dirent *entry;
    while ((entry = readdir(d)) != nullptr)
    {
        std::string name = entry->d_name;
        if (name == "." || name == "..")
            continue;
        names.push_back(name);
    }
    closedir(d);
    std::sort(names.begin(), names.end());

    {
        std::string msg = "U1: corpus directory yielded zero datagrams: " + corpus_dir;
        TEST_ASSERT_TRUE_MESSAGE(!names.empty(), msg.c_str());
    }

    FILE *out = fopen(out_path.c_str(), "wb");
    {
        std::string msg = "U1: cannot open output file for writing: " + out_path;
        TEST_ASSERT_NOT_NULL_MESSAGE(out, msg.c_str());
    }

    int processed = 0;
    for (const auto &name : names)
    {
        std::vector<uint8_t> datagram;
        bool ok = read_hex_corpus_file(corpus_dir + "/" + name, datagram);
        {
            std::string msg = "U1: failed to parse corpus file " + name;
            TEST_ASSERT_TRUE_MESSAGE(ok, msg.c_str());
        }
        {
            std::string msg = "U1: corpus file " + name + " exceeds the working buffer capacity";
            TEST_ASSERT_TRUE_MESSAGE(datagram.size() <= BUF_CAP, msg.c_str());
        }

        recorder_reset();
        uint8_t buf[BUF_CAP];
        memset(buf, 0, BUF_CAP);
        if (!datagram.empty())
            memcpy(buf, datagram.data(), datagram.size());

        if (nrf52_side)
            handleUdpFrame_nrf52(buf, (int)datagram.size(), IPAddress(1, 2, 3, 4));
        else
            handleUdpFrame_esp32(buf, (int)datagram.size(), IPAddress(1, 2, 3, 4));

        fprintf(out, "=== %s\n", name.c_str());
        if (g_sink_log.empty())
        {
            fprintf(out, "(no sink calls)\n");
        }
        else
        {
            for (size_t i = 0; i < g_sink_log.size(); i++)
                fprintf(out, "%03zu\t%s\t%s\n", i + 1,
                        g_sink_log[i].sink.c_str(), g_sink_log[i].detail.c_str());
        }
        processed++;
    }
    fclose(out);
    return processed;
}

static void test_u1_corpus_ordered_sink_dump_both_platforms(void)
{
    const std::string root = repo_root();
    TEST_ASSERT_TRUE_MESSAGE(!root.empty(),
        "U1: could not derive the repo root (test/support/repo_file.h)");

    std::string corpus_dir = root + "/test/golden/corpus/udp1990";
    std::string out_esp32 = root + "/test/golden/native/u1-esp32.txt";
    std::string out_nrf52 = root + "/test/golden/native/u1-nrf52.txt";

    int n_esp32 = dump_corpus_for_platform(corpus_dir, out_esp32, false);
    int n_nrf52 = dump_corpus_for_platform(corpus_dir, out_nrf52, true);

    TEST_ASSERT_EQUAL_INT_MESSAGE(n_esp32, n_nrf52,
        "U1: esp32 and nrf52 dumps processed a different number of corpus files");
}

// ===========================================================================
// Random data at every length
// ===========================================================================

// One datagram on one side: verdict plus the ordered sink calls. `tail` fills the slab behind the datagram.
static std::string feed_random(const uint8_t *data, int len, uint8_t tail, bool nrf52_side)
{
    recorder_reset();
    bGATEWAY = true;
    bEXTUDP = true;
    hasExternIPaddress = true;
    uint8_t buf[BUF_CAP];
    memset(buf, tail, sizeof(buf));
    memcpy(buf, data, (size_t)len);
    const int rc = nrf52_side ? handleUdpFrame_nrf52(buf, len, IPAddress(1, 2, 3, 4))
                              : handleUdpFrame_esp32(buf, len, IPAddress(1, 2, 3, 4));
    std::string out = "rc=" + std::to_string(rc);
    for (const SinkCall &c : g_sink_log)
        out += "\n" + c.sink + "\t" + c.detail;
    return out;
}

// Every length 0..UDP_TX_BUF_SIZE once as noise and once as a valid frame with one byte flipped. The bytes
// behind the length must not matter, and both boards must do the same (their listed differences, LED flag,
// reboot hook and KISS tap, are no sink calls). The sum pins what they do.
static void test_random_every_length_on_both(void)
{
    uint32_t x = 0x5EEDBEEFu;
    auto rnd = [&x]() { x ^= x << 13; x ^= x >> 17; x ^= x << 5; return x; };
    static const char *const IND[] = {"", "GATE", "CONF", "BEAT"};
    static const char TYPES[] = {':', '!', '@'};
    uint32_t sum = FNV1A_INIT;
    int with_effect = 0;

    uint8_t probe[BUF_CAP];
    memset(probe, 0, sizeof(probe));
    const int min_valid = build_gate_datagram(probe, "DK5EN-2", "9", ':', "", 0x2000);

    for (int len = 0; len <= UDP_TX_BUF_SIZE; len++)
    {
        for (int kind = 0; kind < 2; kind++)
        {
            uint8_t d[BUF_CAP];
            memset(d, 0, sizeof(d));
            if (kind == 0)
            {
                for (int i = 0; i < len; i++)
                    d[i] = (uint8_t)rnd();
                const char *ind = IND[len % 4];
                if (len >= 4 && *ind)
                    memcpy(d, ind, 4);
            }
            else
            {
                const std::string text(len > min_valid ? (size_t)(len - min_valid) : 0, 'a');
                build_gate_datagram(d, "DK5EN-2", "9", TYPES[len % 3], text.c_str(), 0x2000u + (uint32_t)len);
                if (len > 0)
                {
                    const int at = (int)(rnd() % (uint32_t)len);
                    d[at] ^= (uint8_t)(1u << (rnd() % 8));
                }
            }

            char what[48];
            snprintf(what, sizeof(what), "len %d %s", len, kind ? "flipped frame" : "noise");
            const std::string esp = feed_random(d, len, 0x00, false);
            TEST_ASSERT_EQUAL_STRING_MESSAGE(esp.c_str(), feed_random(d, len, 0xA5, false).c_str(), what);
            TEST_ASSERT_EQUAL_STRING_MESSAGE(esp.c_str(), feed_random(d, len, 0x00, true).c_str(), what);
            TEST_ASSERT_EQUAL_STRING_MESSAGE(esp.c_str(), feed_random(d, len, 0xA5, true).c_str(), what);
            if (esp.find('\n') != std::string::npos)
                with_effect++;
            sum = fnv1aAdd(fnv1aStr(sum, esp.c_str()), 0x100);
        }
    }
    TEST_ASSERT_GREATER_THAN_INT(100, with_effect);
    // The sum covers SOURCE_VERSION (a frame without version bytes is handled with our own version), so a version
    // bump changes it. 4.41 -> 4.42: 0xD1B61C87 -> 0x812B558F, with no other change in src/.
    TEST_ASSERT_EQUAL_HEX32(0x812B558F, sum);
}

// ADVISOR-BEFUND W6b (F4): buildExternAckJson() hatte NULL Abdeckung. Der
// einzige Aufrufer ist extudp_functions.cpp, das keine native Umgebung
// uebersetzt, und der Zwilling stubbt queueExternAck() -- jede Mutation am
// Serialisierer liess die Suite gruen. Der Bauer ist eine reine Funktion in
// einem Header, den diese Umgebung ohnehin einbindet, also wird er hier direkt
// geprueft: an seinen Raendern, nicht ueber seine Aufrufargumente.
static void test_extern_ack_json_is_valid_at_its_edges(void)
{
    char o[160];

    size_t n = buildExternAckJson(o, sizeof(o), 0x11223344u, 1, "DK5EN-90", "udp");
    TEST_ASSERT_TRUE_MESSAGE(n > 0, "Normalfall wurde verworfen");
    TEST_ASSERT_NOT_NULL(strstr(o, "\"type\":\"ack\""));
    TEST_ASSERT_NOT_NULL(strstr(o, "\"msg_id\":\"11223344\""));
    TEST_ASSERT_NOT_NULL(strstr(o, "\"from\":\"DK5EN-90\""));
    TEST_ASSERT_NOT_NULL(strstr(o, "\"via\":\"udp\""));

    // Ein Anfuehrungszeichen aus dem Mesh darf das Dokument NICHT sprengen --
    // weder ueber from noch ueber via. Beide Felder fallen dann weg.
    n = buildExternAckJson(o, sizeof(o), 1, 1, "DK\"5EN", "udp");
    TEST_ASSERT_TRUE(n > 0);
    TEST_ASSERT_NULL_MESSAGE(strstr(o, "DK\"5EN"), "Rufzeichen mit Quote eingebettet");
    n = buildExternAckJson(o, sizeof(o), 1, 1, "DK5EN-90", "u\"dp");
    TEST_ASSERT_TRUE(n > 0);
    TEST_ASSERT_NULL_MESSAGE(strstr(o, "u\"dp"), "via mit Quote eingebettet");

    // Jede Ausgabe muss ausgewogene Anfuehrungszeichen haben: ein kaputtes
    // Dokument ist schlimmer als ein fehlendes Feld.
    static const char *bad_from[] = {"", "dk5en-90", "DK5EN-90-TOO-LONG", "\\"};
    for(size_t i = 0; i < sizeof(bad_from)/sizeof(bad_from[0]); i++)
    {
        n = buildExternAckJson(o, sizeof(o), 7, 2, bad_from[i], "udp");
        if(n == 0) continue;
        int q = 0;
        for(size_t k = 0; k < n; k++) if(o[k] == '"') q++;
        TEST_ASSERT_TRUE_MESSAGE((q % 2) == 0, "ungerade Zahl von Anfuehrungszeichen");
        TEST_ASSERT_EQUAL_CHAR('{', o[0]);
        TEST_ASSERT_EQUAL_CHAR('}', o[n-1]);
    }

    // Zu kleiner Zielpuffer: lieber gar nichts als ein halbes Dokument.
    char tiny[24];
    TEST_ASSERT_EQUAL_size_t(0, buildExternAckJson(tiny, sizeof(tiny), 1, 1, "DK5EN-90", "udp"));
}


// EXTUDP-STATUS-01 W1-A: msgid reply datagram (plan 4.1, D5) and the ack
// builder for the two new states (3 given up, 4 held by a store node).
static void test_extern_msgid_json_exact_bytes(void)
{
    char o[160];
    size_t n = buildExternMsgIdJson(o, sizeof(o), 0x11223344u, "9999", "b1");
    const char *want = "{\"type\":\"msgid\",\"msg_id\":\"11223344\",\"dst\":\"9999\",\"ref\":\"b1\"}";
    TEST_ASSERT_EQUAL_size_t(strlen(want), n);
    TEST_ASSERT_EQUAL_STRING(want, o);

    // dst "*" is valid, ref and dst optional
    n = buildExternMsgIdJson(o, sizeof(o), 0x0000ABCDu, "*", nullptr);
    TEST_ASSERT_EQUAL_STRING("{\"type\":\"msgid\",\"msg_id\":\"0000ABCD\",\"dst\":\"*\"}", o);
    TEST_ASSERT_EQUAL_size_t(strlen(o), n);
    n = buildExternMsgIdJson(o, sizeof(o), 0x0000ABCDu, nullptr, "r_-9");
    TEST_ASSERT_EQUAL_STRING("{\"type\":\"msgid\",\"msg_id\":\"0000ABCD\",\"ref\":\"r_-9\"}", o);
    n = buildExternMsgIdJson(o, sizeof(o), 1u, nullptr, nullptr);
    TEST_ASSERT_EQUAL_STRING("{\"type\":\"msgid\",\"msg_id\":\"00000001\"}", o);
    TEST_ASSERT_EQUAL_size_t(strlen(o), n);
}

static void test_extern_msgid_json_gates_dst_and_ref(void)
{
    char o[160];
    const char *bad[] = {"a\"b", "a\\b", "a\nb", "a\x01" "b", "a b", "a/b", "", "ABCDEFGHIJKLMNOPQ" /* 17: too long for dst and ref */};
    for(size_t i = 0; i < sizeof(bad)/sizeof(bad[0]); i++)
    {
        size_t n = buildExternMsgIdJson(o, sizeof(o), 5, bad[i], bad[i]);
        TEST_ASSERT_TRUE(n > 0);
        TEST_ASSERT_NULL_MESSAGE(strstr(o, "\"dst\""), "bad dst embedded");
        TEST_ASSERT_NULL_MESSAGE(strstr(o, "\"ref\""), "bad ref embedded");
        TEST_ASSERT_EQUAL_STRING("{\"type\":\"msgid\",\"msg_id\":\"00000005\"}", o);
    }
    // '*' is allowed in dst but not in ref
    buildExternMsgIdJson(o, sizeof(o), 5, "*", "*");
    TEST_ASSERT_NOT_NULL(strstr(o, "\"dst\":\"*\""));
    TEST_ASSERT_NULL(strstr(o, "\"ref\""));
    // length limits: dst 9 ok / 10 out, ref 16 ok / 17 out
    buildExternMsgIdJson(o, sizeof(o), 5, "123456789", "0123456789ABCDEF");
    TEST_ASSERT_NOT_NULL(strstr(o, "\"dst\":\"123456789\""));
    TEST_ASSERT_NOT_NULL(strstr(o, "\"ref\":\"0123456789ABCDEF\""));
    buildExternMsgIdJson(o, sizeof(o), 5, "1234567890", "0123456789ABCDEFG");
    TEST_ASSERT_NULL(strstr(o, "\"dst\""));
    TEST_ASSERT_NULL(strstr(o, "\"ref\""));
}

static void test_extern_msgid_json_small_buffer_and_null(void)
{
    char tiny[30];
    TEST_ASSERT_EQUAL_size_t(0, buildExternMsgIdJson(tiny, sizeof(tiny), 1, "9999", "b1"));
    TEST_ASSERT_EQUAL_size_t(0, buildExternMsgIdJson(nullptr, 100, 1, "9999", "b1"));
    char o[8];
    TEST_ASSERT_EQUAL_size_t(0, buildExternMsgIdJson(o, 0, 1, "9999", "b1"));
    // exact fit: n bytes + NUL
    char big[160];
    size_t n = buildExternMsgIdJson(big, sizeof(big), 1, "9999", "b1");
    char fit[160];
    TEST_ASSERT_EQUAL_size_t(n, buildExternMsgIdJson(fit, n + 1, 1, "9999", "b1"));
    TEST_ASSERT_EQUAL_size_t(0, buildExternMsgIdJson(fit, n, 1, "9999", "b1"));
}

static void test_extern_msgid_and_ack_share_msg_id_format(void)
{
    char a[160], m[160];
    buildExternAckJson(a, sizeof(a), 0x0ABC1234u, 1, "DK5EN-90", "udp");
    buildExternMsgIdJson(m, sizeof(m), 0x0ABC1234u, nullptr, nullptr);
    TEST_ASSERT_NOT_NULL(strstr(a, "\"msg_id\":\"0ABC1234\""));
    TEST_ASSERT_NOT_NULL(strstr(m, "\"msg_id\":\"0ABC1234\""));
}

static void test_extern_ack_json_states_3_and_4_via_lora(void)
{
    char o[160];
    size_t n = buildExternAckJson(o, sizeof(o), 0x11223344u, 3, "DK5EN-90", "lora");
    TEST_ASSERT_EQUAL_STRING("{\"type\":\"ack\",\"msg_id\":\"11223344\",\"status\":3,\"from\":\"DK5EN-90\",\"via\":\"lora\"}", o);
    TEST_ASSERT_EQUAL_size_t(strlen(o), n);
    n = buildExternAckJson(o, sizeof(o), 0x11223344u, 4, "OE1ABC-1", "lora");
    TEST_ASSERT_EQUAL_STRING("{\"type\":\"ack\",\"msg_id\":\"11223344\",\"status\":4,\"from\":\"OE1ABC-1\",\"via\":\"lora\"}", o);
    // A1: no from, via lora, status 1 -> from omitted
    n = buildExternAckJson(o, sizeof(o), 0x11223344u, 1, "", "lora");
    TEST_ASSERT_EQUAL_STRING("{\"type\":\"ack\",\"msg_id\":\"11223344\",\"status\":1,\"via\":\"lora\"}", o);
    TEST_ASSERT_EQUAL_size_t(strlen(o), n);
    // status 0 and udp unchanged
    buildExternAckJson(o, sizeof(o), 2, 0, nullptr, "udp");
    TEST_ASSERT_EQUAL_STRING("{\"type\":\"ack\",\"msg_id\":\"00000002\",\"status\":0,\"via\":\"udp\"}", o);
}


// ===========================================================================
// MeshCom 5 (Konzept docs/meshcom5-topologie/ 4.11, Anhang E, Stufe 3):
// a frame injected from the server leaves the gateway with its destination
// path reset to the destination before checkVia() -- a via of the sender's
// region must not reach local LoRa, where nobody named in it relays. Checked
// on every copy the handler produces: the TX-ring entry (decoded back), the
// phone copies (addBLEOutBuffer) and the display (sendDisplayText()/
// sendDisplayPosition()). Both twins must also agree byte for byte.
// ===========================================================================

struct ViaResetOutcome
{
    std::vector<uint8_t> tx;          // TX-ring entry (frame bytes only)
    std::string tx_path;              // its decoded msg_destination_path
    std::vector<std::string> ble_paths;
    std::vector<std::vector<uint8_t>> ble;
    std::vector<std::string> display_paths;
};

static ViaResetOutcome run_via_reset_case(int side, char type, const char *dest_path,
                                          bool via_on, const char *node_via, uint32_t msg_id)
{
    recorder_reset();
    bVIA = via_on;
    if (node_via)
        snprintf(meshcom_settings.node_via, sizeof(meshcom_settings.node_via), "%s", node_via);

    const char *payload = (type == '!') ? "4812.34N/01123.45E#via-reset" : "via-reset";
    uint8_t buf[BUF_CAP];
    memset(buf, 0, sizeof(buf));
    uint16_t len = build_gate_datagram(buf, "DK5EN-92", dest_path, type, payload, msg_id);

    if (side)
        handleUdpFrame_nrf52(buf, len, IPAddress(1, 2, 3, 4));
    else
        handleUdpFrame_esp32(buf, len, IPAddress(1, 2, 3, 4));

    ViaResetOutcome o;
    int used = 0;
    for (int i = 0; i < MAX_RING; i++)
    {
        if (ringBuffer[i][0] == 0)
            continue;
        used++;
        o.tx.assign(ringBuffer[i] + 2, ringBuffer[i] + 2 + ringBuffer[i][0]);
    }
    char msg[96];
    snprintf(msg, sizeof(msg), "%s '%c' %s: exactly one TX-ring entry expected",
             side ? "nrf52" : "esp32", type, dest_path);
    TEST_ASSERT_EQUAL_INT_MESSAGE(1, used, msg);

    uint8_t dec[UDP_TX_BUF_SIZE + 5];
    memset(dec, 0, sizeof(dec));
    memcpy(dec, o.tx.data(), o.tx.size());
    struct aprsMessage m;
    initAPRS(m, type);
    snprintf(msg, sizeof(msg), "%s '%c' %s: TX-ring entry does not decode",
             side ? "nrf52" : "esp32", type, dest_path);
    TEST_ASSERT_TRUE_MESSAGE(decodeAPRS(dec, (uint16_t)o.tx.size(), m) != 0, msg);
    o.tx_path = m.msg_destination_path;

    for (const auto &b : g_ble)
    {
        o.ble.push_back(b);
        uint8_t bb[UDP_TX_BUF_SIZE + 5];
        memset(bb, 0, sizeof(bb));
        memcpy(bb, b.data(), std::min(b.size(), sizeof(bb)));
        struct aprsMessage bm;
        initAPRS(bm, type);
        if (decodeAPRS(bb, (uint16_t)b.size(), bm) != 0)
            o.ble_paths.push_back(bm.msg_destination_path);
    }
    o.display_paths = g_display_dest_path;
    return o;
}

static void check_via_reset(char type, const char *dest_path, bool via_on,
                            const char *node_via, const char *expect, uint32_t msg_id)
{
    ViaResetOutcome out[2];
    for (int side = 0; side < 2; side++)
    {
        const char *name = side ? "nrf52" : "esp32";
        out[side] = run_via_reset_case(side, type, dest_path, via_on, node_via, msg_id);
        char msg[128];

        snprintf(msg, sizeof(msg), "%s '%c' %s bVIA=%d: TX-ring destination path",
                 name, type, dest_path, (int)via_on);
        TEST_ASSERT_EQUAL_STRING_MESSAGE(expect, out[side].tx_path.c_str(), msg);

        snprintf(msg, sizeof(msg), "%s '%c' %s: phone copy missing", name, type, dest_path);
        TEST_ASSERT_TRUE_MESSAGE(!out[side].ble_paths.empty(), msg);
        for (const auto &p : out[side].ble_paths)
        {
            snprintf(msg, sizeof(msg), "%s '%c' %s bVIA=%d: phone copy destination path",
                     name, type, dest_path, (int)via_on);
            TEST_ASSERT_EQUAL_STRING_MESSAGE(expect, p.c_str(), msg);
        }

        // The display sees the reset path: sendDisplayPosition() runs before
        // checkVia() (bare destination), sendDisplayText() after the first
        // checkVia() (with node_via, if set). Never the sender's via.
        const char *comma = strrchr(dest_path, ',');
        std::string bare = comma ? comma + 1 : dest_path;
        snprintf(msg, sizeof(msg), "%s '%c' %s: display not called", name, type, dest_path);
        TEST_ASSERT_TRUE_MESSAGE(!out[side].display_paths.empty(), msg);
        for (const auto &p : out[side].display_paths)
        {
            snprintf(msg, sizeof(msg), "%s '%c' %s bVIA=%d: display destination path '%s'",
                     name, type, dest_path, (int)via_on, p.c_str());
            TEST_ASSERT_TRUE_MESSAGE(p == bare || p == expect, msg);
        }
    }

    char msg[96];
    snprintf(msg, sizeof(msg), "'%c' %s bVIA=%d: TX-ring bytes differ between twins",
             type, dest_path, (int)via_on);
    TEST_ASSERT_TRUE_MESSAGE(out[0].tx == out[1].tx, msg);
    snprintf(msg, sizeof(msg), "'%c' %s bVIA=%d: phone copies differ between twins",
             type, dest_path, (int)via_on);
    TEST_ASSERT_TRUE_MESSAGE(out[0].ble == out[1].ble, msg);
    // Display paths agree only without an own node_via. With one, a known
    // drift shows: the ESP32 handler calls sendDisplayPosition() before its
    // checkVia(), the nRF52 handler after it, so the ESP32 display sees "9"
    // and the nRF52 display "DK5EN-90,9". Both are free of the sender's via
    // (checked per side above); the order itself is not this fix's subject.
    if (!via_on)
    {
        snprintf(msg, sizeof(msg), "'%c' %s bVIA=%d: display paths differ between twins",
                 type, dest_path, (int)via_on);
        TEST_ASSERT_TRUE_MESSAGE(out[0].display_paths == out[1].display_paths, msg);
    }
}

static void test_regression_server_via_is_reset_before_checkvia_on_both(void)
{
    // foreign via from another region -> only the destination remains
    check_via_reset(':', "DB0XYZ-12,9", false, nullptr, "9", 0x5101);
    check_via_reset('!', "DB0XYZ-12,9", false, nullptr, "9", 0x5102);
    // own node_via still applies -- on the reset path, not appended to the foreign one
    check_via_reset(':', "DB0XYZ-12,9", true, "DK5EN-90", "DK5EN-90,9", 0x5103);
    check_via_reset('!', "DB0XYZ-12,9", true, "DK5EN-90", "DK5EN-90,9", 0x5104);
    // a frame already at its destination stays there (no "9,9")
    check_via_reset(':', "9", false, nullptr, "9", 0x5105);
    check_via_reset('!', "9", false, nullptr, "9", 0x5106);
}

// ENC-ROOM-01: the largest datagram the socket read hands over (UDP_TX_BUF_SIZE bytes) on a node with the
// longest own node_via (39 characters). The handler adds the via and encodes the frame again into buffers of
// UDP_TX_BUF_SIZE bytes. The frame no longer fits: nothing goes to LoRa, the phone gets the text cut to the
// room left. Without that cut the encoder writes past the buffer, which only the sanitizers of this env report.
static void test_regression_largest_datagram_with_longest_via_stays_in_the_buffer(void)
{
    static const char via[] = "DK5EN-90,DK5EN-91,DK5EN-92,DK5EN-93,DK5";
    TEST_ASSERT_EQUAL_UINT(sizeof(meshcom_settings.node_via) - 1, strlen(via));

    std::string text;
    uint8_t gate[BUF_CAP];
    uint16_t len = 0;
    while (len < UDP_TX_BUF_SIZE && text.size() < 240)
    {
        text += (char)('a' + text.size() % 26);
        memset(gate, 0, sizeof(gate));
        len = build_gate_datagram(gate, "DK5EN-92", "9", ':', text.c_str(), 0x5201);
    }
    TEST_ASSERT_EQUAL_UINT_MESSAGE(UDP_TX_BUF_SIZE, len, "the datagram must fill the receive buffer");

    std::vector<std::vector<uint8_t>> phone[2];
    for (int side = 0; side < 2; side++)
    {
        const char *name = side ? "nrf52" : "esp32";
        recorder_reset();
        bVIA = true;
        snprintf(meshcom_settings.node_via, sizeof(meshcom_settings.node_via), "%s", via);
        uint8_t buf[BUF_CAP];
        memcpy(buf, gate, sizeof(buf));
        if (side)
            handleUdpFrame_nrf52(buf, len, IPAddress(1, 2, 3, 4));
        else
            handleUdpFrame_esp32(buf, len, IPAddress(1, 2, 3, 4));

        for (int i = 0; i < MAX_RING; i++)
            TEST_ASSERT_EQUAL_UINT_MESSAGE(0, ringBuffer[i][0], name);

        TEST_ASSERT_EQUAL_UINT_MESSAGE(1, g_ble.size(), name);
        const std::vector<uint8_t> &b = g_ble[0];
        TEST_ASSERT_LESS_OR_EQUAL_UINT_MESSAGE(UDP_TX_BUF_SIZE, b.size(), name);
        uint8_t dec[UDP_TX_BUF_SIZE + 5] = {0};
        memcpy(dec, b.data(), b.size());
        struct aprsMessage m;
        initAPRS(m, ':');
        TEST_ASSERT_TRUE_MESSAGE(decodeAPRS(dec, (uint16_t)b.size(), m) != 0, name);
        TEST_ASSERT_EQUAL_STRING_MESSAGE((std::string(via) + ",9").c_str(), m.msg_destination_path, name);
        const std::string got = m.msg_payload;
        TEST_ASSERT_TRUE_MESSAGE(got.size() > 100 && got.size() < text.size(), name);
        TEST_ASSERT_TRUE_MESSAGE(text.compare(0, got.size(), got) == 0, name);
        phone[side].assign(g_ble.begin(), g_ble.end());
    }
    TEST_ASSERT_TRUE_MESSAGE(phone[0] == phone[1], "phone copies differ between twins");
}

// ===========================================================================
// RM-GWRELAY (2026-10-06): remote management over the server path
// ===========================================================================
// A gateway node gets a DM to its own call from the server. An "RM1 " COMMAND
// must reach the RM queue (and stay off the display and the phone), a REPLY
// must reach the reply queue while one is awaited (and still be shown), and
// with RM off the command is ordinary text. Before the fix neither handler
// had the hook: commands and replies over the server were plain chat text.
static void rm_feed(int side, const char *payload, uint32_t id)
{
    uint8_t buf[BUF_CAP];
    memset(buf, 0, sizeof(buf));
    uint16_t len = build_gate_datagram(buf, "DK5EN-2", "DK5EN-1", ':', payload, id);
    if (side) handleUdpFrame_nrf52(buf, len, IPAddress(1, 2, 3, 4));
    else      handleUdpFrame_esp32(buf, len, IPAddress(1, 2, 3, 4));
}

static void test_regression_server_delivered_rm_command_and_reply_on_both(void)
{
    static const char *CMD = "RM1 1791300000 status 0123456789abcdef";
    static const char *REPLY = "RM1 1791300000 ok v=4.40a up=1 0123456789abcdef";
    for (int side = 0; side < 2; side++)
    {
        const char *name = side ? "nrf52" : "esp32";
        char msg[96], src[RM_QUEUE_SRC_LEN], text[RM_QUEUE_TEXT_LEN];

        // 1. command, RM on with a password: queued, not shown, not handed to the phone, not relayed to LoRa
        recorder_reset();
        rmQueueReset();
        rmqReplyWanted() = false;
        meshcom_settings.node_rm = 1;
        snprintf(meshcom_settings.node_passwd, sizeof(meshcom_settings.node_passwd), "secret");
        int depth0 = txRingDepth();
        rm_feed(side, CMD, 0x2101 + (uint32_t)side * 16);
        snprintf(msg, sizeof(msg), "%s: server-delivered RM command not queued", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(1, (int)rmQueueCount(), msg);
        TEST_ASSERT_TRUE(rmQueuePop(src, sizeof(src), text, sizeof(text)));
        TEST_ASSERT_EQUAL_STRING_MESSAGE("DK5EN-2", src, name);
        TEST_ASSERT_EQUAL_STRING_MESSAGE(CMD, text, name);
        snprintf(msg, sizeof(msg), "%s: RM command must not be displayed", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, g_sendDisplayText_calls, msg);
        snprintf(msg, sizeof(msg), "%s: RM command must not reach the phone", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, (int)g_ble.size(), msg);
        snprintf(msg, sizeof(msg), "%s: a DM to the own call is not relayed to LoRa", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(depth0, txRingDepth(), msg);

        // 2. command, RM off: ordinary text (shown, phone), nothing queued
        recorder_reset();
        rmQueueReset();
        meshcom_settings.node_rm = 0;
        snprintf(meshcom_settings.node_passwd, sizeof(meshcom_settings.node_passwd), "secret");
        rm_feed(side, CMD, 0x2102 + (uint32_t)side * 16);
        snprintf(msg, sizeof(msg), "%s: RM off must not queue", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, (int)rmQueueCount(), msg);
        TEST_ASSERT_EQUAL_INT_MESSAGE(1, g_sendDisplayText_calls, name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(1, (int)g_ble.size(), name);

        // 3. command, RM on but no password: ordinary text
        recorder_reset();
        rmQueueReset();
        meshcom_settings.node_rm = 1;
        rm_feed(side, CMD, 0x2103 + (uint32_t)side * 16);
        snprintf(msg, sizeof(msg), "%s: no password must not queue", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, (int)rmQueueCount(), msg);
        TEST_ASSERT_EQUAL_INT_MESSAGE(1, g_sendDisplayText_calls, name);

        // 4. reply while one is awaited: reply queue AND shown
        recorder_reset();
        rmQueueReset();
        rmqReplyWanted() = true;
        rm_feed(side, REPLY, 0x2104 + (uint32_t)side * 16);
        snprintf(msg, sizeof(msg), "%s: server-delivered RM reply not handed to the verifier", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(1, (int)rmReplyQueueCount(), msg);
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, (int)rmQueueCount(), name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(1, g_sendDisplayText_calls, name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(1, (int)g_ble.size(), name);

        // 5. reply nobody waits for: shown only
        recorder_reset();
        rmQueueReset();
        rmqReplyWanted() = false;
        rm_feed(side, REPLY, 0x2105 + (uint32_t)side * 16);
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, (int)rmReplyQueueCount(), name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(1, g_sendDisplayText_calls, name);
    }
    rmQueueReset();
    rmqReplyWanted() = false;
}

// RM-DUP (2026-10-07): the same RM command arrives again with the same message id (the RF copy of a frame the
// server already delivered). It must be consumed and queued ONCE: a wrong tag would otherwise be counted twice
// (two strikes of the lockout for one frame). A new message id (a fresh send) is queued again.
static void test_regression_same_rm_frame_twice_is_queued_once_on_both(void)
{
    static const char *CMD = "RM1 1791300000 status 0123456789abcdef";
    for (int side = 0; side < 2; side++)
    {
        const char *name = side ? "nrf52" : "esp32";
        recorder_reset();
        rmQueueReset();
        rmqReplyWanted() = false;
        meshcom_settings.node_rm = 1;
        snprintf(meshcom_settings.node_passwd, sizeof(meshcom_settings.node_passwd), "secret");
        rm_feed(side, CMD, 0x2401 + (uint32_t)side * 16);
        rm_feed(side, CMD, 0x2401 + (uint32_t)side * 16);
        TEST_ASSERT_EQUAL_INT_MESSAGE(1, (int)rmQueueCount(), name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, g_sendDisplayText_calls, name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, (int)g_ble.size(), name);
        rm_feed(side, CMD, 0x2402 + (uint32_t)side * 16); // a new frame with the same text: its own message id
        TEST_ASSERT_EQUAL_INT_MESSAGE(2, (int)rmQueueCount(), name);
        // same id, other text (a spoofed frame ahead of the real one): both are queued, none swallowed
        {
            char ps[RM_QUEUE_SRC_LEN], pt[RM_QUEUE_TEXT_LEN];
            while (rmQueuePop(ps, sizeof(ps), pt, sizeof(pt))) {}
        }
        rm_feed(side, "RM1 1791300001 status 0123456789abcdef", 0x2402 + (uint32_t)side * 16);
        TEST_ASSERT_EQUAL_INT_MESSAGE(1, (int)rmQueueCount(), name);
    }
    rmQueueReset();
}

// A foreign sender (an older app) may still append "{NNN": the queued text is the stripped one, the DM is
// acked exactly once as before, and a second copy with the same NNN is neither queued nor acked again as new.
// A group text that merely starts with "RM1 " is untouched, and a full queue still consumes the command.
static void test_regression_server_delivered_rm_command_with_msgno_group_and_full_queue_on_both(void)
{
    static const char *CMD = "RM1 1791300000 status 0123456789abcdef";
    for (int side = 0; side < 2; side++)
    {
        const char *name = side ? "nrf52" : "esp32";
        char src[RM_QUEUE_SRC_LEN], text[RM_QUEUE_TEXT_LEN], pay[80];

        recorder_reset();
        rmQueueReset();
        rmqReplyWanted() = false;
        meshcom_settings.node_rm = 1;
        snprintf(meshcom_settings.node_passwd, sizeof(meshcom_settings.node_passwd), "secret");
        snprintf(pay, sizeof(pay), "%s{%d", CMD, 431 + side);
        rm_feed(side, pay, 0x2301 + (uint32_t)side * 16);
        TEST_ASSERT_EQUAL_INT_MESSAGE(1, (int)rmQueueCount(), name);
        TEST_ASSERT_TRUE(rmQueuePop(src, sizeof(src), text, sizeof(text)));
        TEST_ASSERT_EQUAL_STRING_MESSAGE(CMD, text, name);   // "{NNN" stripped before the hook
        TEST_ASSERT_EQUAL_INT_MESSAGE(1, (int)g_ack_ids.size(), name);
        TEST_ASSERT_EQUAL_UINT_MESSAGE(431u + (unsigned)side, g_ack_ids[0], name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, g_sendDisplayText_calls, name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, (int)g_ble.size(), name);
        // the same DM again under a new mesh id (a retry copy): DM dedup holds, nothing queued
        rm_feed(side, pay, 0x2302 + (uint32_t)side * 16);
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, (int)rmQueueCount(), name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, g_sendDisplayText_calls, name);

        // group text starting with "RM1 ": ordinary group traffic (the node listens to group 9)
        recorder_reset();
        rmQueueReset();
        meshcom_settings.node_rm = 1;
        snprintf(meshcom_settings.node_passwd, sizeof(meshcom_settings.node_passwd), "secret");
        {
            uint8_t buf[BUF_CAP];
            memset(buf, 0, sizeof(buf));
            uint16_t len = build_gate_datagram(buf, "DK5EN-2", "9", ':', CMD, 0x2303 + (uint32_t)side * 16);
            if (side) handleUdpFrame_nrf52(buf, len, IPAddress(1, 2, 3, 4));
            else      handleUdpFrame_esp32(buf, len, IPAddress(1, 2, 3, 4));
        }
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, (int)rmQueueCount(), name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(1, g_sendDisplayText_calls, name);

        // full queue (2 slots): the third command is dropped but still consumed (never shown as chat)
        recorder_reset();
        rmQueueReset();
        meshcom_settings.node_rm = 1;
        snprintf(meshcom_settings.node_passwd, sizeof(meshcom_settings.node_passwd), "secret");
        rm_feed(side, "RM1 1 status 0123456789abcdef", 0x2304 + (uint32_t)side * 16);
        rm_feed(side, "RM1 2 status 0123456789abcdef", 0x2305 + (uint32_t)side * 16);
        rm_feed(side, "RM1 3 status 0123456789abcdef", 0x2306 + (uint32_t)side * 16);
        TEST_ASSERT_EQUAL_INT_MESSAGE(2, (int)rmQueueCount(), name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, g_sendDisplayText_calls, name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, (int)g_ble.size(), name);
    }
    rmQueueReset();
}

// an RM command addressed to ANOTHER node is none of our business: relayed like any DM, never queued
static void test_agreement_rm_command_for_another_node_is_relayed_not_queued_on_both(void)
{
    for (int side = 0; side < 2; side++)
    {
        const char *name = side ? "nrf52" : "esp32";
        recorder_reset();
        rmQueueReset();
        meshcom_settings.node_rm = 1;
        snprintf(meshcom_settings.node_passwd, sizeof(meshcom_settings.node_passwd), "secret");
        uint8_t buf[BUF_CAP];
        memset(buf, 0, sizeof(buf));
        uint16_t len = build_gate_datagram(buf, "DK5EN-2", "DK5EN-3", ':', "RM1 1791300000 status 0123456789abcdef", 0x2201 + (uint32_t)side);
        int depth0 = txRingDepth();
        if (side) handleUdpFrame_nrf52(buf, len, IPAddress(1, 2, 3, 4));
        else      handleUdpFrame_esp32(buf, len, IPAddress(1, 2, 3, 4));
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, (int)rmQueueCount(), name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(depth0 + 1, txRingDepth(), name);
    }
    rmQueueReset();
}

// GW-GROUP-01 / GW-DM-01 / D2 (docs/plan-gateway-routing-20261121.md): what the
// gateway shows and hands to the phone link must follow the LoRa rule, the relay
// to LoRa and the gateway ack stay unchanged.
static void feed_gw(int side, const char *dest, char type, const char *payload, uint32_t id)
{
    uint8_t buf[BUF_CAP];
    memset(buf, 0, sizeof(buf));
    uint16_t len = build_gate_datagram(buf, "DK5EN-2", dest, type, payload, id);
    if (side) handleUdpFrame_nrf52(buf, len, IPAddress(1, 2, 3, 4));
    else      handleUdpFrame_esp32(buf, len, IPAddress(1, 2, 3, 4));
}

static void test_agreement_gw_foreign_group_not_shown_nor_phoned_on_both(void)
{
    for (int side = 0; side < 2; side++)
    {
        const char *name = side ? "nrf52" : "esp32";
        char msg[96];
        recorder_reset();
        meshcom_settings.node_gcb[0] = 262;
        int depth0 = txRingDepth();
        feed_gw(side, "9", ':', "foreign group", 0x7101 + (uint32_t)side * 2);
        snprintf(msg, sizeof(msg), "%s: foreign group must not reach the display", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, g_sendDisplayText_calls, msg);
        snprintf(msg, sizeof(msg), "%s: foreign group must not reach the phone", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, (int)g_ble.size(), msg);
        snprintf(msg, sizeof(msg), "%s: foreign group is still relayed to LoRa", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(depth0 + 1, txRingDepth(), msg);

        // control: the own group 262 is shown and phoned once
        recorder_reset();
        feed_gw(side, "262", ':', "own group", 0x7201 + (uint32_t)side * 2);
        snprintf(msg, sizeof(msg), "%s: own group display", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(1, g_sendDisplayText_calls, msg);
        snprintf(msg, sizeof(msg), "%s: own group phone", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(1, (int)g_ble.size(), msg);
    }
    memset(meshcom_settings.node_gcb, 0, sizeof(meshcom_settings.node_gcb));
}

static void test_agreement_gw_no_group_set_shows_every_group_on_both(void)
{
    for (int side = 0; side < 2; side++)
    {
        const char *name = side ? "nrf52" : "esp32";
        char msg[96];
        recorder_reset();
        memset(meshcom_settings.node_gcb, 0, sizeof(meshcom_settings.node_gcb));
        feed_gw(side, "9", ':', "any group", 0x7301 + (uint32_t)side);
        snprintf(msg, sizeof(msg), "%s: no group set, display", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(1, g_sendDisplayText_calls, msg);
        snprintf(msg, sizeof(msg), "%s: no group set, phone", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(1, (int)g_ble.size(), msg);
    }
}

static void test_agreement_gw_third_party_dm_not_handed_to_phone_on_both(void)
{
    for (int side = 0; side < 2; side++)
    {
        const char *name = side ? "nrf52" : "esp32";
        char msg[96];
        recorder_reset();
        int depth0 = txRingDepth();
        feed_gw(side, "DK5EN-3", ':', "hallo{12", 0x7401 + (uint32_t)side * 4);
        snprintf(msg, sizeof(msg), "%s: third-party DM must not reach the phone", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, (int)g_ble.size(), msg);
        snprintf(msg, sizeof(msg), "%s: third-party DM is still relayed", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(depth0 + 1, txRingDepth(), msg);

        recorder_reset();
        feed_gw(side, "DK5EN-3", ':', "DK5EN-9  :ack12", 0x7402 + (uint32_t)side * 4);
        snprintf(msg, sizeof(msg), "%s: third-party ack must not reach the phone", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, (int)g_ble.size(), msg);

        // control: DM to the own call (DK5EN-1) still reaches the phone once
        recorder_reset();
        feed_gw(side, "DK5EN-1", ':', "hallo{12", 0x7403 + (uint32_t)side * 4);
        snprintf(msg, sizeof(msg), "%s: own DM phone", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(1, (int)g_ble.size(), msg);
    }
}

static void test_agreement_gw_star_respects_nomsgall_on_both(void)
{
    for (int side = 0; side < 2; side++)
    {
        const char *name = side ? "nrf52" : "esp32";
        char msg[96];
        recorder_reset();
        bNoMSGtoALL = true;
        int depth0 = txRingDepth();
        feed_gw(side, "*", ':', "to all", 0x7501 + (uint32_t)side);
        snprintf(msg, sizeof(msg), "%s: * with --nomsgall on must not reach the phone", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, (int)g_ble.size(), msg);
        snprintf(msg, sizeof(msg), "%s: * is still relayed", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(depth0 + 1, txRingDepth(), msg);

        // control: with the flag off the phone gets it once
        recorder_reset();
        bNoMSGtoALL = false;
        feed_gw(side, "*", ':', "to all again", 0x7503 + (uint32_t)side);
        snprintf(msg, sizeof(msg), "%s: * with --nomsgall off reaches the phone", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(1, (int)g_ble.size(), msg);
    }
    bNoMSGtoALL = false;
}

static void test_agreement_gw_position_and_set_cet_still_reach_phone_on_both(void)
{
    for (int side = 0; side < 2; side++)
    {
        const char *name = side ? "nrf52" : "esp32";
        char msg[96];
        recorder_reset();
        feed_gw(side, "DK5EN-3", '!', "4700.00N/01300.00E-test", 0x7601 + (uint32_t)side * 2);
        snprintf(msg, sizeof(msg), "%s: position still reaches the phone", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(1, (int)g_ble.size(), msg);

        recorder_reset();
        feed_gw(side, "DK5EN-3", ':', "{CET}2026-11-21 12:00:00", 0x7602 + (uint32_t)side * 2);
        snprintf(msg, sizeof(msg), "%s: {CET} still reaches the phone", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(1, (int)g_ble.size(), msg);
    }
}

// F12: a server receipt reaches the phone as the status frame only (0x41), never a second time as chat
// text. As on the LoRa path this holds for :ack and :rej, for a known and an unknown own message.
static void test_regression_f12_server_receipt_reaches_phone_as_status_only_on_both(void)
{
    struct Case { const char *dest; const char *payload; bool known; uint8_t status; };
    static const Case cases[] = {
        {"DK5EN-1", "DK5EN-1  :ack7",      true,  0x02},
        {"DK5EN-1", "DK5EN-1  :ack7",      false, 0x01},
        {"DK5EN-1", ":DK5EN-1  :ack7",     true,  0x02},   // server APRS-IS bridge form
        {"DK5EN-1", "DK5EN-1  :ack7{012",  true,  0x02},
        {"DK5EN-1", "DK5EN-1  :rej7",      true,  0x02},
        {"DK5EN-1", "DK5EN-1  :rej7",      false, 0x01},
        {"262",     "DK5EN-1  :ack7",      false, 0x01},   // own group
    };
    uint32_t id = 0x7C00;

    for (const Case &c : cases)
    {
        for (int side = 0; side < 2; side++)
        {
            char msg[128];
            recorder_reset();
            meshcom_settings.node_gcb[0] = 262;
            if (c.known)
                g_own_tx_known.push_back(((_GW_ID & 0x3FFFFF) << 10) | 7);
            feed_gw(side, c.dest, ':', c.payload, id++);

            snprintf(msg, sizeof(msg), "%s '%s' to %s: phone frames", side ? "nrf52" : "esp32", c.payload, c.dest);
            TEST_ASSERT_EQUAL_INT_MESSAGE(1, (int)g_ble.size(), msg);
            TEST_ASSERT_EQUAL_HEX8_MESSAGE(0x41, g_ble[0][0], msg);
            TEST_ASSERT_EQUAL_HEX8_MESSAGE(c.status, g_ble[0][5], msg);
        }
    }
    memset(meshcom_settings.node_gcb, 0, sizeof(meshcom_settings.node_gcb));
}

// F12 counterpart: a receipt for another node gives the phone nothing; a text that only mentions a
// receipt, and a receipt-shaped text to "*", are chat texts and still arrive once.
static void test_agreement_f12_other_dm_receipt_and_normal_texts_on_both(void)
{
    struct Case { const char *dest; const char *payload; int frames; };
    static const Case cases[] = {
        {"DK5EN-3", "DK5EN-3  :ack7",   0},
        {"DK5EN-3", "DK5EN-3  :rej7",   0},
        {"DK5EN-1", "saw :ack7 twice",  1},
        {"DK5EN-1", "hello{013",        1},
        {"*",       "DK5EN-1  :ack7",   1},
    };
    uint32_t id = 0x7D00;

    for (const Case &c : cases)
    {
        for (int side = 0; side < 2; side++)
        {
            char msg[128];
            recorder_reset();
            feed_gw(side, c.dest, ':', c.payload, id++);

            snprintf(msg, sizeof(msg), "%s '%s' to %s: phone frames", side ? "nrf52" : "esp32", c.payload, c.dest);
            TEST_ASSERT_EQUAL_INT_MESSAGE(c.frames, (int)g_ble.size(), msg);
            if (c.frames)
                TEST_ASSERT_EQUAL_HEX8_MESSAGE(0x3A, g_ble[0][0], msg);
        }
    }
}

// D4: the gateway keeps acking a foreign group (and relaying it); display and phone get nothing.
static void test_agreement_gw_foreign_group_is_still_acked_and_relayed_on_both(void)
{
    for (int side = 0; side < 2; side++)
    {
        const char *name = side ? "nrf52" : "esp32";
        char msg[96];
        recorder_reset();
        meshcom_settings.node_gcb[0] = 262;
        int depth0 = txRingDepth();
        feed_gw(side, "9", ':', "foreign group{033", 0x7701 + (uint32_t)side);
        snprintf(msg, sizeof(msg), "%s: foreign group is still acked by the gateway", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(1, (int)g_ack_ids.size(), msg);
        TEST_ASSERT_EQUAL_UINT_MESSAGE(33u, g_ack_ids[0], msg);
        snprintf(msg, sizeof(msg), "%s: foreign group is still relayed", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(depth0 + 1, txRingDepth(), msg);
        snprintf(msg, sizeof(msg), "%s: foreign group not on the display", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, g_sendDisplayText_calls, msg);
        snprintf(msg, sizeof(msg), "%s: foreign group not on the phone", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, (int)g_ble.size(), msg);
    }
    memset(meshcom_settings.node_gcb, 0, sizeof(meshcom_settings.node_gcb));
}

// D1 (operator decision 2026-11-27): every GATE frame from the server is a sign of life on both
// platforms (the nRF52 rule), whatever its type byte is and also when it carries none (a 4-byte
// GATE). Before, ESP32 stamped only for 0x3A / 0x21 / 0x40. The OTHER bucket stays out (UDP-03).
static void test_regression_d1_every_gate_frame_stamps_server_liveness_on_both(void)
{
    struct Case { const char *name; uint16_t len; uint8_t type; bool stamps; };
    static const Case cases[] = {
        {"type 0x41 (unknown)",  10, 0x41, true },
        {"type 0x00",            10, 0x00, true },
        {"type 0xFF",            10, 0xFF, true },
        {"4-byte GATE, no type",  4, 0x00, true },
        {"type 0x3A (control)",  10, 0x3A, true },
        {"ZZZZ (OTHER, control)", 10, 0x00, false},
    };
    const unsigned long stale = 1000, now = 65000;
    for (int side = 0; side < 2; side++)
        for (size_t k = 0; k < sizeof(cases) / sizeof(cases[0]); k++)
        {
            const Case &c = cases[k];
            char msg[128];
            snprintf(msg, sizeof(msg), "D1: %s on %s", c.name, side ? "nrf52" : "esp32");
            recorder_reset();
            mc_test_set_millis(now);
            last_upd_timer = stale;
            neth.last_upd_timer = stale;
            hb_warn_logged = true;
            gwLinkSetDest("hamnet", "44.143.8.143");

            uint8_t buf[BUF_CAP];
            memset(buf, 0, sizeof(buf));
            uint16_t len = c.len;
            if (c.name[0] == 'Z') { memcpy(buf, "ZZZZ", 4); memset(buf + 4, 0xAB, 6); }
            else if (c.len == 4)  { memcpy(buf, "GATE", 4); }
            else                  { len = build_gate_raw(buf, c.type, 0x55, (uint16_t)(c.len - 5)); }
            if (side) handleUdpFrame_nrf52(buf, len, IPAddress(1, 2, 3, 4));
            else      handleUdpFrame_esp32(buf, len, IPAddress(1, 2, 3, 4));

            const unsigned long timer = side ? neth.last_upd_timer : last_upd_timer;
            TEST_ASSERT_EQUAL_UINT32_MESSAGE(c.stamps ? now : stale, timer, msg);
            TEST_ASSERT_EQUAL_MESSAGE(!c.stamps, hb_warn_logged, msg);
            char line[96];
            gwLinkFormat(line, sizeof(line), true, true, millis());
            TEST_ASSERT_EQUAL_STRING_MESSAGE(c.stamps ? "Hamnet 44.143.8.143, connected (last rx 0 s)"
                                                      : "Hamnet 44.143.8.143, no response yet", line, msg);
        }
}

// D3 (operator decision 2026-11-27): an nRF52 gateway shows server-delivered DM, group and `*`
// text on the display exactly like ESP32 (the `!bGATEWAY` guard is gone), which is also what
// lets {pong} and the password-checked {MCP} reach sendDisplayText(). The twin used to run with
// bGATEWAY=false only, where the guard let the text through; it runs with the gateway on here.
static void test_regression_d3_gateway_nrf_shows_server_text_like_esp32(void)
{
    struct Case { const char *name; const char *dest; const char *payload; int shown; };
    static const Case cases[] = {
        {"DM to own call",      "DK5EN-1", "hello{044",   1},
        {"DM {pong}",           "DK5EN-1", "{pong}",      1},
        {"DM {MCP}",            "DK5EN-1", "{MCP}secret", 1},
        {"own group 262",       "262",     "grp text{045", 1},
        {"star text",           "*",       "all text",    1},
        {"DM ack (control)",    "DK5EN-1", "DK5EN-9  :ack3",      0},
    };
    for (int gw = 0; gw < 2; gw++)
        for (int side = 0; side < 2; side++)
            for (size_t k = 0; k < sizeof(cases) / sizeof(cases[0]); k++)
            {
                const Case &c = cases[k];
                char msg[128];
                snprintf(msg, sizeof(msg), "D3: %s on %s, bGATEWAY=%d", c.name, side ? "nrf52" : "esp32", gw);
                recorder_reset();
                bGATEWAY = gw != 0;
                meshcom_settings.node_gcb[0] = 262;
                feed_gw(side, c.dest, ':', c.payload, 0x7C00 + (uint32_t)(gw * 64 + side * 16) + (uint32_t)k);
                TEST_ASSERT_EQUAL_INT_MESSAGE(c.shown, g_sendDisplayText_calls, msg);
            }
    memset(meshcom_settings.node_gcb, 0, sizeof(meshcom_settings.node_gcb));
}

// D5 (operator decision 2026-11-27), the pure core: the verdict depends on the first len bytes
// only. A slab that holds a complete "GATE:..." behind a short datagram changes nothing.
static void test_regression_d5_core_verdict_ignores_the_slab_behind_len(void)
{
    uint8_t slab[UDP_TX_BUF_SIZE];
    memset(slab, 0, sizeof(slab));
    memcpy(slab, "GATE", 4);
    slab[4] = 0x3A;
    memset(slab + 5, 'x', 20);

    UdpFrameInfo f;
    for (size_t len = 0; len < 4; len++)
    {
        udpFrameClassify(slab, len, &f);
        TEST_ASSERT_EQUAL_UINT8_MESSAGE(UDPF_OTHER, f.cls, "len < 4 is class OTHER");
        TEST_ASSERT_EQUAL_UINT8(UDPG_NONE, f.gate_kind);
        TEST_ASSERT_EQUAL_UINT8(0, f.msg_type);
        TEST_ASSERT_EQUAL_UINT16(0, f.gate_len);
        TEST_ASSERT_EQUAL_UINT8(0, f.conf_size_ok);
    }
    udpFrameClassify(slab, 4, &f);   // a 4-byte GATE: class GATE, no type, buf[4] not read
    TEST_ASSERT_EQUAL_UINT8(UDPF_GATE, f.cls);
    TEST_ASSERT_EQUAL_UINT8(UDPG_NONE, f.gate_kind);
    TEST_ASSERT_EQUAL_UINT8(0, f.msg_type);
    TEST_ASSERT_EQUAL_UINT16(0, f.gate_len);
    udpFrameClassify(slab, 5, &f);
    TEST_ASSERT_EQUAL_UINT8(UDPF_GATE, f.cls);
    TEST_ASSERT_EQUAL_UINT8(UDPG_TEXT, f.gate_kind);
    TEST_ASSERT_EQUAL_UINT16(1, f.gate_len);

    memcpy(slab, "CONF", 4);
    udpFrameClassify(slab, 3, &f);
    TEST_ASSERT_EQUAL_UINT8_MESSAGE(UDPF_OTHER, f.cls, "CONF under 4 bytes is OTHER");
    TEST_ASSERT_EQUAL_UINT8(0, f.conf_size_ok);
    memcpy(slab, "BEAT", 4);
    udpFrameClassify(slab, 2, &f);
    TEST_ASSERT_EQUAL_UINT8_MESSAGE(UDPF_OTHER, f.cls, "BEAT under 4 bytes is OTHER");
}

// D5, the handler: a short datagram is an OTHER frame and a 4-byte GATE carries no type, whatever
// the slab behind the datagram holds (the callers wipe it, the verdict does not rely on it).
static void test_regression_d5_short_datagram_is_other_and_4_byte_gate_has_no_type_on_both(void)
{
    const unsigned long stale = 1000, now = 65000;
    for (int side = 0; side < 2; side++)
    {
        const char *name = side ? "nrf52" : "esp32";
        char msg[128];

        // "GAT" announced as 3 bytes, the slab behind it completes it to a text GATE frame
        recorder_reset();
        mc_test_set_millis(now);
        last_upd_timer = stale;
        neth.last_upd_timer = stale;
        hb_warn_logged = true;
        bEXTUDP = true;
        hasExternIPaddress = true;
        uint8_t buf[BUF_CAP];
        memset(buf, 0, sizeof(buf));
        uint16_t full = build_gate_datagram(buf, "DK5EN-2", "9", ':', "stale tail text{012", 0x7D01);
        TEST_ASSERT_TRUE(full > 8);
        int rc = side ? handleUdpFrame_nrf52(buf, 3, IPAddress(1, 2, 3, 4)) : handleUdpFrame_esp32(buf, 3, IPAddress(1, 2, 3, 4));
        snprintf(msg, sizeof(msg), "D5: 3-byte datagram on %s", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, rc, msg);
        TEST_ASSERT_NOT_NULL_MESSAGE(strstr(Serial.captured().c_str(), "gw.rx kind=OTHER "), msg);
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, (int)g_sink_log.size(), msg);
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, (int)g_extern.size(), msg);
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(stale, side ? neth.last_upd_timer : last_upd_timer, msg);
        TEST_ASSERT_TRUE_MESSAGE(hb_warn_logged, msg);

        // 4-byte GATE with a plausible type byte behind it: sign of life, nothing decoded or relayed
        recorder_reset();
        mc_test_set_millis(now);
        last_upd_timer = stale;
        neth.last_upd_timer = stale;
        bEXTUDP = true;
        hasExternIPaddress = true;
        memset(buf, 0, sizeof(buf));
        full = build_gate_datagram(buf, "DK5EN-2", "9", ':', "stale tail text{013", 0x7D02);
        TEST_ASSERT_TRUE(full > 8);
        const int depth0 = txRingDepth();
        rc = side ? handleUdpFrame_nrf52(buf, 4, IPAddress(1, 2, 3, 4)) : handleUdpFrame_esp32(buf, 4, IPAddress(1, 2, 3, 4));
        snprintf(msg, sizeof(msg), "D5: 4-byte GATE on %s", name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, rc, msg);
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, (int)g_sink_log.size(), msg);
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, (int)g_extern.size(), msg);
        TEST_ASSERT_EQUAL_INT_MESSAGE(depth0, txRingDepth(), msg);
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(now, side ? neth.last_upd_timer : last_upd_timer, msg);
    }
}

// C7: the nRF52 RX-UDP debug line now prints after the destination path was reset to the
// destination call (ESP32's order); the twin's PRINT recorder keeps both paths to show it.
static void test_regression_c7_rx_udp_print_sees_reset_destination_path_on_both(void)
{
    for (int side = 0; side < 2; side++)
    {
        char msg[128];
        snprintf(msg, sizeof(msg), "C7 on %s", side ? "nrf52" : "esp32");
        recorder_reset();
        bDisplayInfo = true;
        uint8_t buf[BUF_CAP];
        memset(buf, 0, sizeof(buf));
        uint16_t len = build_gate_datagram(buf, "DK5EN-2", "DK5EN-3,DK5EN-7", ':', "print me{021", 0x7E01 + (uint32_t)side);
        if (side) handleUdpFrame_nrf52(buf, len, IPAddress(1, 2, 3, 4));
        else      handleUdpFrame_esp32(buf, len, IPAddress(1, 2, 3, 4));
        TEST_ASSERT_EQUAL_INT_MESSAGE(1, (int)g_printed.size(), msg);
        TEST_ASSERT_EQUAL_STRING_MESSAGE("DK5EN-7", g_printed[0].dst_call.c_str(), msg);
        TEST_ASSERT_EQUAL_STRING_MESSAGE("DK5EN-7", g_printed[0].dst_path.c_str(), msg);
        TEST_ASSERT_EQUAL_STRING_MESSAGE("DK5EN-2", g_printed[0].src_path.c_str(), msg);
    }
}

int main(int, char **)
{

    UNITY_BEGIN();

    RUN_TEST(test_agreement_gate_text_message_decodes_and_relays_on_both);
    RUN_TEST(test_gwrx01_server_text_queues_as_nbr_relay_on_both);
    RUN_TEST(test_agreement_dedup_blocks_repeat_relay_on_both);
    RUN_TEST(test_regression_txp02_udp_own_call_dm_enters_dedup_ring_on_both);
    RUN_TEST(test_mailbox_own_echo_queued_as_plain_server_frame_on_both);
    RUN_TEST(test_mailbox_repeat_has_no_local_effect_and_one_dedup_entry_on_both);
    RUN_TEST(test_mailbox_own_echo_still_refused_otherwise_on_both);
    RUN_TEST(test_mailbox_repeat_does_not_ask_neighbour_matrix_on_both);
    RUN_TEST(test_mailbox_repeat_evicted_is_not_reported_as_own_on_both);
    RUN_TEST(test_regression_udp04_duplicate_server_position_no_second_ring_slot_on_both);
    RUN_TEST(test_regression_d2_server_position_enters_dedup_ring_on_receipt_on_both);
    RUN_TEST(test_agreement_extudp_forward_ahead_of_dedup_gate_on_both);
    RUN_TEST(test_regression_dm_dedup_reacks_without_redisplay_on_both);
    RUN_TEST(test_agreement_blk01_blocked_call_not_relayed_on_both);
    RUN_TEST(test_agreement_blk01_blocked_frame_has_no_effect_on_both);
    RUN_TEST(test_server_hn_report_has_no_effect_on_both);
    RUN_TEST(test_agreement_blk01_undecodable_frame_still_reaches_extudp_on_both);
    RUN_TEST(test_agreement_max_zeros_rejected_by_both);
    RUN_TEST(test_via_phone_conf_is_ignored);
    RUN_TEST(test_via_phone_registration_reply_is_ignored);
    RUN_TEST(test_via_phone_has_its_own_stamp);
    RUN_TEST(test_via_phone_set_and_cet_texts_are_ignored);
    RUN_TEST(test_agreement_indicator_dispatch_prints_matching_gw_rx_type_lines);
    RUN_TEST(test_agreement_live_traffic_clears_the_heartbeat_warn_latch);
    RUN_TEST(test_regression_other_frame_does_not_refresh_hb_watchdog_on_both);
    RUN_TEST(test_agreement_server_frames_stamp_gw_link_other_does_not);
    RUN_TEST(test_agreement_conf_updates_node_call_and_short_identically);
    RUN_TEST(test_regression_conf_callsign_refused_not_shortened_on_both);
    RUN_TEST(test_agreement_zero_scan_bound_matches_on_odd_length);
    RUN_TEST(test_regression_zero_scan_oob_byte_flips_verdict_before_fix);
    RUN_TEST(test_regression_server_echo_of_own_pn_retry_copy_not_relayed_on_both);
    RUN_TEST(test_regression_server_reflection_of_own_source_not_queued_on_both);

    // DR-01/DR-02/DR-04/DR-05/DR-06/DR-07/DR-08/DR-09/DR-18/DR-19 (all
    // 2026-09-12 decided, implemented this wave): former DRIFT cases,
    // converted to AGREEMENT now that both platforms behave the same.
    RUN_TEST(test_agreement_extudp_requires_hasExternIPaddress_on_both);
    RUN_TEST(test_agreement_extudp_forwards_one_decodable_frame_per_type_and_rejects_unrecognised);
    RUN_TEST(test_agreement_extudp_length_arg_matches_after_cast_removed);
    RUN_TEST(test_agreement_dedup_gate_position_and_gateway_nopos_on_both);
    RUN_TEST(test_agreement_senddisplayposition_on_both);
    RUN_TEST(test_agreement_rx01_unconfigured_guard_on_both);
    RUN_TEST(test_agreement_decodeaprs_reject_suppresses_processing_on_both);
    RUN_TEST(test_agreement_conf_zero_address_guard_on_both);
    RUN_TEST(test_agreement_ack_phone_frame_attribution_on_both);
    RUN_TEST(test_regression_server_ack_own_dm_stops_ring_on_both);
    RUN_TEST(test_regression_server_ack_own_dm_counts_ack_and_rtt_once_on_both);
    RUN_TEST(test_regression_server_late_ack_upgrades_status_row_on_both);
    RUN_TEST(test_regression_server_rej_own_dm_counts_nothing_on_both);
    RUN_TEST(test_regression_sto_notice_consumed_yields_held_status_on_both);
    RUN_TEST(test_n2_held_notice_mirrors_one_status4_ack_origin_udp_on_both);
    RUN_TEST(test_regression_server_pm_to_sibling_ssid_is_stored_on_both);
    RUN_TEST(test_agreement_server_pm_with_own_call_in_path_not_stored_on_both);
    RUN_TEST(test_agreement_server_ack_for_held_pm_reaches_msgstore_on_both);
    RUN_TEST(test_agreement_quoted_ack_is_a_text_on_both);
    RUN_TEST(test_agreement_server_pm_pn_repeat_not_stored_on_both);
    RUN_TEST(test_agreement_server_frames_outside_the_mailbox_make_no_call_on_both);
    RUN_TEST(test_agreement_server_pm_to_exact_own_call_not_stored_on_both);
    RUN_TEST(test_agreement_extudp_ack_json_mirrors_ble_ack_on_both);
    RUN_TEST(test_extern_ack_json_is_valid_at_its_edges);
    RUN_TEST(test_extern_msgid_json_exact_bytes);
    RUN_TEST(test_extern_msgid_json_gates_dst_and_ref);
    RUN_TEST(test_extern_msgid_json_small_buffer_and_null);
    RUN_TEST(test_extern_msgid_and_ack_share_msg_id_format);
    RUN_TEST(test_extern_ack_json_states_3_and_4_via_lora);
    RUN_TEST(test_agreement_max_zeros_returns_1_without_resetting_on_both);

    RUN_TEST(test_drift_kiss_server_relay_tap_is_esp32_only);

    RUN_TEST(test_regression_server_via_is_reset_before_checkvia_on_both);
    RUN_TEST(test_regression_largest_datagram_with_longest_via_stays_in_the_buffer);

    RUN_TEST(test_regression_server_delivered_rm_command_and_reply_on_both);
    RUN_TEST(test_regression_server_delivered_rm_command_with_msgno_group_and_full_queue_on_both);
    RUN_TEST(test_regression_same_rm_frame_twice_is_queued_once_on_both);
    RUN_TEST(test_agreement_rm_command_for_another_node_is_relayed_not_queued_on_both);

    RUN_TEST(test_regression_f12_server_receipt_reaches_phone_as_status_only_on_both);
    RUN_TEST(test_agreement_f12_other_dm_receipt_and_normal_texts_on_both);
    RUN_TEST(test_agreement_gw_foreign_group_not_shown_nor_phoned_on_both);
    RUN_TEST(test_agreement_gw_foreign_group_is_still_acked_and_relayed_on_both);
    RUN_TEST(test_agreement_gw_no_group_set_shows_every_group_on_both);
    RUN_TEST(test_agreement_gw_third_party_dm_not_handed_to_phone_on_both);
    RUN_TEST(test_agreement_gw_star_respects_nomsgall_on_both);
    RUN_TEST(test_agreement_gw_position_and_set_cet_still_reach_phone_on_both);

    RUN_TEST(test_regression_d1_every_gate_frame_stamps_server_liveness_on_both);
    RUN_TEST(test_regression_d3_gateway_nrf_shows_server_text_like_esp32);
    RUN_TEST(test_regression_d5_core_verdict_ignores_the_slab_behind_len);
    RUN_TEST(test_regression_d5_short_datagram_is_other_and_4_byte_gate_has_no_type_on_both);
    RUN_TEST(test_regression_c7_rx_udp_print_sees_reset_destination_path_on_both);

    RUN_TEST(test_random_every_length_on_both);
    RUN_TEST(test_u1_corpus_ordered_sink_dump_both_platforms);

    return UNITY_END();
}
