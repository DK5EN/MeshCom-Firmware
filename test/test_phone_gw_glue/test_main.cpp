// Host suite for the glue of the gateway over the phone (src/phone_gw.cpp) with the real drain, byte ring,
// link status, server table and outage hold. Contract: docs/phone-gateway-api.md, logic: src/phone_gw_core.h.
//
// src/phone_gw.cpp is included below, not linked: the suite needs its file statics for a clean reset, and ESP32
// is defined for that one include only, so the time-server lookup retry is compiled in.

#include <unity.h>

#include <string>
#include <vector>

#include <Arduino.h>
#include <IPAddress.h>
#include <Udp.h>
#include <configuration.h>
#include <mesh_log.h>
#include <printfdeb_functions.h>
#include <loop_functions.h>
#include <loop_functions_extern.h>
#include <lora_functions.h>

#include "byte_fifo.h"
#include "gw_link_status.h"
#include "gw_reg_runtime.h"
#include "gw_servers.h"
#include "hw_random.h"
#include "ntp_async.h"
#include "phone_gw.h"
#include "udp_drain.h"
#include "udp_frame_platform.h"
#include "udp_functions.h"
#include "udp_hold.h"

void wifiDnsRetryNtp();   // udp_functions.h declares it under ESP32 only

#define ESP32 1
#include "../../src/phone_gw.cpp"   // a literal path: pio does not follow an include through a macro and would not rebuild
#undef ESP32

// ---------------------------------------------------------------- what lies behind the glue

s_meshcom_settings meshcom_settings;
bool bGATEWAY = false;
bool bWIFIAP = false;
bool bDisplayInfo = false;
int isPhoneReady = 0;
bool g_ble_uart_is_connected = false;
PhoneLinkState g_phoneLink;
static uint8_t udpOutStore[RING_BYTES_UDP];
byte_fifo_t udpOutRing = BYTE_FIFO_INIT(udpOutStore);
uint8_t err_cnt_udp_tx = 0;

static uint16_t g_mtu;
static int g_keeps, g_storTicks, g_dnsRetries, g_ntpRequests, g_ntpLoops;
static bool g_ntpPending;
typedef std::vector<uint8_t> Bytes;
struct Down
{
    Bytes bytes;
    bool viaPhone;
};
static std::vector<Down> g_down;      // handleUdpFrame()
static std::vector<Bytes> g_replayed; // the hold's sink
static uint8_t g_holdStore[2048];

uint16_t phoneBleMtu() { return g_mtu; }
bool mcRandomFill(uint8_t *out, size_t n)
{
    memset(out, 6, n);
    return true;
}
bool gwRegBlocked(void) { return false; }
void sendKEEP() { g_keeps++; }
void storTick() { g_storTicks++; }
void udpHoldEnsure(uint32_t) {}
void wifiDnsRetryNtp() { g_dnsRetries++; }
int handleUdpFrame(unsigned char *buf, int packetSize, IPAddress, bool viaPhone)
{
    g_down.push_back({Bytes(buf, buf + packetSize), viaPhone});
    return 0;
}
uint16_t decodeAPRS(uint8_t *, uint16_t, struct aprsMessage &, bool) { return 0; }
bool isUnconfiguredCall(const String &) { return false; }
void logTxLeakUnconfigured(const char *) {}
void printBuffer_aprs(PktDir, const char *, struct aprsMessage &, const PktRx *) {}

struct NoUdp : public UDP
{
    uint8_t begin(uint16_t) override { return 1; }
    int beginPacket(IPAddress, uint16_t) override { return 1; }
    size_t write(const uint8_t *, size_t n) override { return n; }
    int endPacket() override { return 1; }
};
static NoUdp g_noUdp;
NtpAsync timeClient(g_noUdp);

// The fake time client: counts the pumping and the requests asked for with requestNow().
void NtpAsync::loop()
{
    g_ntpLoops++;
    if (_nextDueMs != 0)
    {
        g_ntpRequests++;
        _nextDueMs = 0;
    }
    _pendingSince = g_ntpPending ? 1 : 0;
}

// What addUdpOutBuffer() does with a replayed frame.
static void holdSink(uint8_t *f, uint16_t len)
{
    g_replayed.push_back(Bytes(f, f + len));
    bf_push2(&udpOutRing, f, len, nullptr, 0);
}

// ---------------------------------------------------------------- helpers

#define CODE 123456
static std::vector<Bytes> g_air;   // frames the Bluetooth link took

static BlePhoneSend airSink(void *, const uint8_t *buf, uint16_t len)
{
    g_air.push_back(Bytes(buf, buf + len));
    return BLE_SEND_SENT;
}

static void pass(uint32_t ms = 10)
{
    mc_test_advance_millis(ms);
    phoneGwLoop();
}

static BlePhoneDrain window() { return phoneGwWindow(airSink, nullptr, g_mtu, false); }

static void appFrame(const Bytes &f, PhoneLinkOwner src = PL_BLE) { phoneGwFrameIn(f.data(), f.size(), src); }
static void hello() { appFrame({4, 0x47, PGW_OP_HELLO, 1}); }
static void state(uint8_t session, uint8_t st) { appFrame({9, 0x47, PGW_OP_STATE, session, st, 192, 0, 2, 1}); }
static void down(uint8_t session, const Bytes &data, PhoneLinkOwner src = PL_BLE, uint8_t number = 0)
{
    Bytes f = {(uint8_t)(6 + data.size()), 0x47, PGW_OP_DOWN, session, number, 0x01};
    f.insert(f.end(), data.begin(), data.end());
    appFrame(f, src);
}

// Session number of the only OPEN in g_air (0 if there is none).
static uint8_t openSession()
{
    for (const Bytes &f : g_air)
        if (f.size() > 3 && f[2] == PGW_OP_OPEN)
            return f[3];
    return 0;
}

// Login, HELLO, OPEN taken by the link. Returns the session number.
static uint8_t openRelay()
{
    phoneGwSessionStart(CODE);
    pass();   // phoneGwLoop() has to exist before HELLO is taken
    hello();
    pass();
    g_air.clear();
    TEST_ASSERT_EQUAL(BLE_DRAIN_SENT, window());
    const uint8_t s = openSession();
    TEST_ASSERT_NOT_EQUAL(0, s);
    g_air.clear();
    return s;
}

static uint8_t relayUp()
{
    const uint8_t s = openRelay();
    state(s, 0);
    pass();
    TEST_ASSERT_TRUE(phoneGwOpen());
    return s;
}

// A DATA datagram holding the text "DK5EN-1>DK5EN-2:<payload>".
static Bytes textFrame(const std::string &payload)
{
    Bytes f(36, 0);
    memcpy(f.data(), "DATA", 4);
    const std::string body = "DK5EN-1>DK5EN-2:" + payload;
    f.insert(f.end(), {0x3A, 1, 2, 3, 4, 0x05});
    f.insert(f.end(), body.begin(), body.end());
    f.insert(f.end(), {0x00, 0x09, 0x12, 0x34});
    return f;
}

static void queueFrame(Bytes f) { TEST_ASSERT_EQUAL(0, bf_push2(&udpOutRing, f.data(), (uint16_t)f.size(), nullptr, 0)); }

// The gateway has sent the text: copy in the hold, frame in the queue.
static void sendText(const Bytes &f)
{
    TEST_ASSERT_TRUE(udpHoldCapture(f.data(), (uint16_t)f.size(), millis(), true));
    queueFrame(f);
}

#define OWN_STAMP 1000u
// The own server answered just now (the hold is attached and not in an outage).
static void ownServerAlive()
{
    udpHoldTick(OWN_STAMP - 1, millis());
    mc_test_advance_millis(1);
    udpHoldTick(OWN_STAMP, millis());
    TEST_ASSERT_TRUE(udpHoldRt().hold.serverAlive(millis()));
}

// What gateway_service_esp32.cpp does when the own way has the server again.
static void ownServiceTick(uint32_t stamp)
{
    if (phoneGwOwnWayResumed())
        udpHoldNoteSynthetic(stamp);
    udpHoldTick(stamp, millis());
}

// UP frames in g_air put together again, one Bytes per datagram.
static std::vector<Bytes> upDatagrams(uint8_t session)
{
    std::vector<Bytes> out;
    for (const Bytes &f : g_air)
    {
        if (f[2] != PGW_OP_UP)
            continue;
        TEST_ASSERT_EQUAL_UINT8(0x47, f[0]);
        TEST_ASSERT_EQUAL_UINT8(f.size(), f[1]);
        TEST_ASSERT_EQUAL_UINT8(session, f[3]);
        if ((f[5] >> 4) == 0)
            out.push_back(Bytes());
        TEST_ASSERT_FALSE(out.empty());
        out.back().insert(out.back().end(), f.begin() + 6, f.end());
    }
    return out;
}

static void assertBytes(const Bytes &want, const Bytes &got)
{
    TEST_ASSERT_EQUAL_UINT32(want.size(), got.size());
    TEST_ASSERT_EQUAL_UINT8_ARRAY(want.data(), got.data(), want.size());
}

void setUp(void)
{
    free(s_gw);
    s_gw = nullptr;
    s_provenCode = 0;
    s_noMemLogged = false;
    mc_test_set_millis(1000000);
    meshcom_settings = s_meshcom_settings();
    meshcom_settings.node_gwphone = true;
    meshcom_settings.bt_code = CODE;
    bGATEWAY = true;
    bWIFIAP = false;
    isPhoneReady = 1;
    g_ble_uart_is_connected = true;
    phoneLinkInit(&g_phoneLink);
    phoneLinkClaim(&g_phoneLink, PL_BLE);
    bf_reset(&udpOutRing);
    udpHoldRt() = UdpHoldRt();
    udpHoldAttach(g_holdStore, sizeof(g_holdStore), holdSink, nullptr, nullptr);
    gwLinkResetForTest();
    g_mtu = 247;
    g_keeps = g_storTicks = g_dnsRetries = g_ntpRequests = g_ntpLoops = 0;
    g_ntpPending = false;
    g_down.clear();
    g_replayed.clear();
    g_air.clear();
}

void tearDown(void) {}

// Two signs of life over the relay more than 5 s apart.
static void twoRelaySigns()
{
    gwLinkPhoneNoteRx(millis());
    pass();
    mc_test_advance_millis(6000);
    gwLinkPhoneNoteRx(millis());
    pass();
    pass();
}

// ---------------------------------------------------------------- 1: the flushed queue

static void test_flushed_text_is_replayed(void)
{
    ownServerAlive();
    const Bytes text = textFrame("not lost");
    sendText(text);
    const uint8_t s = relayUp();
    TEST_ASSERT_TRUE(bf_empty(&udpOutRing));   // flushed at the first STATE 0
    TEST_ASSERT_EQUAL_UINT32(0, g_replayed.size());
    twoRelaySigns();
    TEST_ASSERT_EQUAL_UINT32(1, g_replayed.size());
    assertBytes(text, g_replayed[0]);
    window();
    const std::vector<Bytes> up = upDatagrams(s);
    TEST_ASSERT_EQUAL_UINT32(1, up.size());
    assertBytes(text, up[0]);
}

// The phone reports no internet, the own way takes over and sends a text into a dead WiFi, the phone is back at once.
// The hold saw no outage, so only the change of the way tells it that the text may be lost.
static void test_text_sent_on_a_dead_own_way_is_replayed(void)
{
    ownServerAlive();
    const uint8_t s = relayUp();
    twoRelaySigns();
    state(s, 1);
    pass();
    ownServiceTick(OWN_STAMP);
    const Bytes text = textFrame("into the dead wifi");
    sendText(text);
    bf_reset(&udpOutRing);   // the own way drained it
    g_replayed.clear();
    state(s, 0);
    pass();
    twoRelaySigns();
    TEST_ASSERT_EQUAL_UINT32(1, g_replayed.size());
    assertBytes(text, g_replayed[0]);
}

// ---------------------------------------------------------------- 2: half handed over

// After the relay ended: the own server answers twice, more than 5 s apart.
static void expectReplayOnOwnWay(const Bytes &text)
{
    ownServiceTick(OWN_STAMP);
    TEST_ASSERT_EQUAL_UINT32(0, g_replayed.size());
    mc_test_advance_millis(10);
    ownServiceTick(OWN_STAMP + 1);
    mc_test_advance_millis(6000);
    ownServiceTick(OWN_STAMP + 2);
    ownServiceTick(OWN_STAMP + 2);
    TEST_ASSERT_EQUAL_UINT32(1, g_replayed.size());
    assertBytes(text, g_replayed[0]);
}

static void test_splitter_busy_at_session_end_is_replayed(void)
{
    ownServerAlive();
    g_mtu = 100;
    relayUp();
    const Bytes text = textFrame(std::string(80, 'a'));   // two parts at MTU 100
    sendText(text);
    pass();
    TEST_ASSERT_EQUAL(BLE_DRAIN_SENT, window());   // part 1 gone, part 2 still in the splitter
    TEST_ASSERT_FALSE(phoneGwOutPending());
    TEST_ASSERT_TRUE(bf_empty(&udpOutRing));
    phoneGwSessionEnd();
    expectReplayOnOwnWay(text);
}

static void test_up_frame_in_slot_at_close_is_replayed(void)
{
    ownServerAlive();
    const uint8_t s = relayUp();
    const Bytes text = textFrame("in the slot");
    sendText(text);
    pass();   // one part: splitter idle again, frame in the slot
    TEST_ASSERT_TRUE(phoneGwOutPending());
    meshcom_settings.node_gwphone = false;
    pass();
    g_air.clear();
    TEST_ASSERT_EQUAL(BLE_DRAIN_SENT, window());
    assertBytes({0x47, 5, PGW_OP_CLOSE, s, PGW_CLOSE_OFF}, g_air[0]);
    expectReplayOnOwnWay(text);
}

// ---------------------------------------------------------------- 3: who has the queue

static void test_own_way_keeps_queue_until_state_0(void)
{
    const uint8_t s = openRelay();
    const Bytes a = textFrame("first"), b = textFrame(std::string(200, 'b'));
    queueFrame(a);
    pass();
    TEST_ASSERT_TRUE(phoneGwOwnWay());
    TEST_ASSERT_FALSE(phoneGwOutPending());
    state(s, 1);
    pass();
    TEST_ASSERT_TRUE(phoneGwOwnWay());
    TEST_ASSERT_FALSE(phoneGwOpen());
    TEST_ASSERT_FALSE(phoneGwOutPending());
    TEST_ASSERT_FALSE(bf_empty(&udpOutRing));
    TEST_ASSERT_EQUAL(0, g_keeps);

    state(s, 0);
    TEST_ASSERT_FALSE(phoneGwOwnWay());
    pass();   // the first STATE 0 after a login empties the queue
    TEST_ASSERT_TRUE(bf_empty(&udpOutRing));
    TEST_ASSERT_EQUAL(1, g_keeps);
    TEST_ASSERT_EQUAL(1, g_storTicks);

    g_mtu = 100;
    queueFrame(a);
    queueFrame(b);
    for (int i = 0; i < 12; i++)
    {
        pass();
        window();
    }
    TEST_ASSERT_TRUE(bf_empty(&udpOutRing));
    const std::vector<Bytes> up = upDatagrams(s);
    TEST_ASSERT_EQUAL_UINT32(2, up.size());
    assertBytes(a, up[0]);
    assertBytes(b, up[1]);
}

static void test_open_frame_bytes(void)
{
    phoneGwSessionStart(CODE);
    pass();
    hello();
    pass();
    TEST_ASSERT_EQUAL(BLE_DRAIN_SENT, window());
    GwTarget t;
    const uint8_t noIp[4] = {0, 0, 0, 0};
    TEST_ASSERT_TRUE(gwResolveNode("OE", 0, noIp, "", true, &t));
    const std::string host = t.srv_host;
    const Bytes &f = g_air[0];
    TEST_ASSERT_EQUAL_UINT32(7 + host.size(), f.size());
    TEST_ASSERT_EQUAL_UINT8(PGW_OP_OPEN, f[2]);
    TEST_ASSERT_EQUAL_UINT16(1990, f[4] | (f[5] << 8));
    TEST_ASSERT_EQUAL_STRING(host.c_str(), std::string(f.begin() + 7, f.end()).c_str());
}

// ---------------------------------------------------------------- 4: DOWN

static const Bytes DGRAM = {0x0A, 0x0B, 0x0C};

static void test_down_delivered_in_state_0(void)
{
    const uint8_t s = relayUp();
    down(s, DGRAM);
    TEST_ASSERT_EQUAL_UINT32(1, g_down.size());
    TEST_ASSERT_TRUE(g_down[0].viaPhone);
    assertBytes(DGRAM, g_down[0].bytes);
}

static void test_down_not_before_state_0_or_without_proof(void)
{
    phoneGwSessionStart(0);   // accepted login without a proven code
    pass();
    hello();
    pass();
    TEST_ASSERT_FALSE(phoneGwOutPending());
    down(1, DGRAM);
    const uint8_t s = openRelay();
    down(s, DGRAM);
    state(s, 1);
    down(s, DGRAM);
    TEST_ASSERT_EQUAL_UINT32(0, g_down.size());
}

static void test_down_not_of_an_old_session(void)
{
    const uint8_t old = relayUp();
    const uint8_t s = relayUp();   // relogin
    TEST_ASSERT_NOT_EQUAL(old, s);
    down(old, DGRAM);
    TEST_ASSERT_EQUAL_UINT32(0, g_down.size());
}

static void test_down_not_from_the_lan_owner(void)
{
    const uint8_t s = relayUp();
    down(s, DGRAM, PL_NET);   // frame of the other transport
    TEST_ASSERT_EQUAL_UINT32(0, g_down.size());
    phoneLinkClaim(&g_phoneLink, PL_NET);   // and the session taken over by it
    down(s, DGRAM);
    TEST_ASSERT_EQUAL_UINT32(0, g_down.size());
}

static void test_down_not_after_the_code_changed(void)
{
    uint8_t s = relayUp();
    meshcom_settings.bt_code = CODE + 1;   // before the next pass can close the relay
    down(s, DGRAM);
    TEST_ASSERT_EQUAL_UINT32(0, g_down.size());
    meshcom_settings.bt_code = CODE;
    s = relayUp();
    phoneGwCodeChanged();   // same number set again: the proof is gone all the same
    down(s, DGRAM);
    TEST_ASSERT_EQUAL_UINT32(0, g_down.size());
    g_air.clear();
    pass();
    window();
    assertBytes({0x47, 5, PGW_OP_CLOSE, s, PGW_CLOSE_RESET}, g_air[0]);
}

// ---------------------------------------------------------------- 5: the way change and the hold

static void test_way_change_is_no_sign_of_life(void)
{
    ownServerAlive();
    const Bytes text = textFrame("held");
    TEST_ASSERT_TRUE(udpHoldCapture(text.data(), (uint16_t)text.size(), millis(), true));
    mc_test_advance_millis(31000);   // old enough to be released by the next sign
    relayUp();
    for (int i = 0; i < 3; i++)
        pass();
    TEST_ASSERT_EQUAL_UINT16(1, udpHoldRt().hold.held());
    TEST_ASSERT_FALSE(phoneGwOwnWayResumed());   // not while the relay runs

    phoneGwSessionEnd();
    TEST_ASSERT_TRUE(phoneGwOwnWayResumed());
    TEST_ASSERT_FALSE(phoneGwOwnWayResumed());
    udpHoldNoteSynthetic(OWN_STAMP);
    udpHoldTick(OWN_STAMP, millis());
    TEST_ASSERT_EQUAL_UINT16(1, udpHoldRt().hold.held());
    TEST_ASSERT_EQUAL_UINT32(0, g_replayed.size());
}

static void test_service_sees_no_sign_in_the_way_back(void)
{
    ownServerAlive();
    const Bytes text = textFrame("held");
    TEST_ASSERT_TRUE(udpHoldCapture(text.data(), (uint16_t)text.size(), millis(), true));
    mc_test_advance_millis(31000);
    relayUp();
    meshcom_settings.node_gwphone = false;
    pass();
    ownServiceTick(OWN_STAMP);
    TEST_ASSERT_EQUAL_UINT16(1, udpHoldRt().hold.held());
}

static void test_no_resume_without_state_0(void)
{
    const uint8_t s = openRelay();
    state(s, 2);
    pass();
    phoneGwSessionEnd();
    pass();
    TEST_ASSERT_FALSE(phoneGwOwnWayResumed());
}

// ---------------------------------------------------------------- 6: the way back over a time server

static void test_ask_ntp_retries_lookup_and_pumps_15_s(void)
{
    meshcom_settings.node_hasIPaddress = true;
    phoneGwSessionStart(CODE);
    pass();
    hello();
    for (int i = 0; i < 182; i++)
        pass(1000);   // the own server is silent for 3 min
    TEST_ASSERT_EQUAL(BLE_DRAIN_SENT, window());
    state(openSession(), 0);
    for (int i = 0; i < 700 && g_dnsRetries == 0; i++)
    {
        if (i % 30 == 0)
            gwLinkPhoneNoteRx(millis());
        pass(1000);
        window();
    }
    TEST_ASSERT_EQUAL(1, g_dnsRetries);
    TEST_ASSERT_EQUAL(0, g_ntpLoops);

    for (int i = 1; i <= 14; i++)
    {
        pass(1000);
        TEST_ASSERT_EQUAL(i, g_ntpLoops);
    }
    TEST_ASSERT_EQUAL(1, g_ntpRequests);
    pass(2000);
    const int done = g_ntpLoops;
    pass(1000);
    pass(1000);
    TEST_ASSERT_EQUAL(done, g_ntpLoops);
}

static void test_ntp_pump_goes_on_while_a_request_is_pending(void)
{
    meshcom_settings.node_hasIPaddress = true;
    phoneGwSessionStart(CODE);
    pass();
    hello();
    for (int i = 0; i < 182; i++)
        pass(1000);
    TEST_ASSERT_EQUAL(BLE_DRAIN_SENT, window());
    state(openSession(), 0);
    g_ntpPending = true;
    for (int i = 0; i < 700 && g_dnsRetries == 0; i++)
    {
        if (i % 30 == 0)
            gwLinkPhoneNoteRx(millis());
        pass(1000);
        window();
    }
    for (int i = 0; i < 30; i++)
        pass(1000);
    TEST_ASSERT_EQUAL(30, g_ntpLoops);
    g_ntpPending = false;
    pass(1000);
    pass(1000);
    TEST_ASSERT_EQUAL(31, g_ntpLoops);
}

// ---------------------------------------------------------------- 7: switched off

static void expectNothing()
{
    queueFrame(textFrame("stays"));
    phoneGwSessionStart(CODE);
    pass();
    hello();
    state(1, 0);
    down(1, DGRAM);
    for (int i = 0; i < 100; i++)
        pass(1000);
    TEST_ASSERT_NULL(s_gw);
    TEST_ASSERT_EQUAL(BLE_DRAIN_EMPTY, window());
    TEST_ASSERT_EQUAL_UINT32(0, g_air.size());
    TEST_ASSERT_EQUAL(0, g_keeps);
    TEST_ASSERT_EQUAL(0, g_storTicks);
    TEST_ASSERT_EQUAL_UINT32(0, g_down.size());
    TEST_ASSERT_FALSE(bf_empty(&udpOutRing));
    TEST_ASSERT_TRUE(phoneGwOwnWay());
}

static void test_both_switches_off(void)
{
    bGATEWAY = false;
    meshcom_settings.node_gwphone = false;
    expectNothing();
    char text[96];
    phoneGwStatusText(text, sizeof(text));
    TEST_ASSERT_EQUAL_STRING("off, relay closed", text);
}

static void test_gateway_off_only(void)
{
    bGATEWAY = false;
    expectNothing();
}

static void test_relay_switch_off_only(void)
{
    meshcom_settings.node_gwphone = false;
    expectNothing();
}

// ---------------------------------------------------------------- 8: relogin during a relay

// One datagram out, so that the next number is 1.
static void useOneNumber(uint8_t s)
{
    queueFrame(textFrame("one"));
    pass();
    g_air.clear();
    TEST_ASSERT_EQUAL(BLE_DRAIN_SENT, window());
    TEST_ASSERT_EQUAL_UINT8(0, g_air[0][4]);
    TEST_ASSERT_EQUAL_UINT8(s, g_air[0][3]);
    g_air.clear();
}

static void test_relogin_close_then_open_numbers_from_0(void)
{
    const uint8_t old = relayUp();
    useOneNumber(old);
    phoneGwSessionStart(CODE);
    pass();
    TEST_ASSERT_EQUAL(BLE_DRAIN_SENT, window());
    hello();
    pass();
    TEST_ASSERT_EQUAL(BLE_DRAIN_SENT, window());
    TEST_ASSERT_EQUAL_UINT32(2, g_air.size());
    assertBytes({0x47, 5, PGW_OP_CLOSE, old, PGW_CLOSE_RESET}, g_air[0]);
    TEST_ASSERT_EQUAL_UINT8(PGW_OP_OPEN, g_air[1][2]);
    const uint8_t s = g_air[1][3];
    TEST_ASSERT_EQUAL_UINT8(old + 1, s);
    state(s, 0);
    pass();
    queueFrame(textFrame("two"));
    pass();
    g_air.clear();
    TEST_ASSERT_EQUAL(BLE_DRAIN_SENT, window());
    TEST_ASSERT_EQUAL_UINT8(PGW_OP_UP, g_air[0][2]);
    TEST_ASSERT_EQUAL_UINT8(0, g_air[0][4]);
}

// The app's HELLO arrives before a Bluetooth window took the CLOSE (windows are 300 to 400 ms apart): the OPEN takes its
// place. A new OPEN ends the old session by itself, so the app misses nothing.
static void test_early_open_replaces_a_waiting_close(void)
{
    const uint8_t old = relayUp();
    phoneGwSessionStart(CODE);
    pass();
    hello();
    pass();
    g_air.clear();
    window();
    pass();
    window();
    TEST_ASSERT_EQUAL_UINT32(1, g_air.size());
    TEST_ASSERT_EQUAL_UINT8(PGW_OP_OPEN, g_air[0][2]);
    TEST_ASSERT_TRUE(g_air[0][3] != old);
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_flushed_text_is_replayed);
    RUN_TEST(test_text_sent_on_a_dead_own_way_is_replayed);
    RUN_TEST(test_splitter_busy_at_session_end_is_replayed);
    RUN_TEST(test_up_frame_in_slot_at_close_is_replayed);
    RUN_TEST(test_own_way_keeps_queue_until_state_0);
    RUN_TEST(test_open_frame_bytes);
    RUN_TEST(test_down_delivered_in_state_0);
    RUN_TEST(test_down_not_before_state_0_or_without_proof);
    RUN_TEST(test_down_not_of_an_old_session);
    RUN_TEST(test_down_not_from_the_lan_owner);
    RUN_TEST(test_down_not_after_the_code_changed);
    RUN_TEST(test_way_change_is_no_sign_of_life);
    RUN_TEST(test_service_sees_no_sign_in_the_way_back);
    RUN_TEST(test_no_resume_without_state_0);
    RUN_TEST(test_ask_ntp_retries_lookup_and_pumps_15_s);
    RUN_TEST(test_ntp_pump_goes_on_while_a_request_is_pending);
    RUN_TEST(test_both_switches_off);
    RUN_TEST(test_gateway_off_only);
    RUN_TEST(test_relay_switch_off_only);
    RUN_TEST(test_relogin_close_then_open_numbers_from_0);
    RUN_TEST(test_early_open_replaces_a_waiting_close);
    return UNITY_END();
}
