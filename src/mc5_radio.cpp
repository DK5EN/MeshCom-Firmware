// MeshCom 5 on the radio: state, copy conversion, receive bookkeeping, log lines (MC5-PIGGY-01, waves 2 and 3).
// See mc5_radio.h. The profile switch and the send phase are in lora_setchip.cpp and esp32/esp32_main.cpp (ESP32), the
// interrupt side of the RAK4631 phase is here, its radio side in nrf52/nrf52_radio.cpp.
#include "mc5_radio.h"

#if MC5_RADIO

#include "debugconf.h"      // Serial -> MSerial (also on the network console)
#include "mc5_codec.h"
#include "mc5_extra.h"          // further position values of the own copy
#include "test_inject.h"        // bench: --inject sens
#include "loop_functions_extern.h"   // bINA226ON, ina226_found, bAnalogCheck, fAnalogValue, bWINDON, wx_aprs_wind
#if defined(ENABLE_WIND)
#include "wind_counter.h"       // windActive()
#endif
#include "lora_setchip.h"      // getMOD()
#include "dedup_functions.h"   // checkOwnRx()
#include "mesh_policy.h"       // meshTxAllowed()
#include "meshcom_settings.h"   // node_call, node_country
#include "blocked_calls.h"      // blockListGet(): a blocked relay must resolve, so the receive path can drop the frame on it
#include "txring_functions.h"   // getNextTxSlot(): normal messages go first

Mc5State g_mc5;
volatile uint32_t g_mc5IrqMs = 0;

// One line of hex, not reentrant per slot. Slot 0: loop task (copy). Slot 1: the receive log in the radio task (RAK4631 only,
// there OnRxDone and the loop run in different tasks).
static const char *hexLine(const uint8_t *b, size_t n, int slot = 0)
{
    MC5_SLOW_RAM static char bufs[MC5_NRF ? 2 : 1][2 * MC5_COPY_MAX + 1];
    char *buf = bufs[MC5_NRF ? slot : 0];
    static const char d[] = "0123456789abcdef";
    if(n > MC5_COPY_MAX)
        n = MC5_COPY_MAX;
    for(size_t i = 0; i < n; i++)
    {
        buf[2 * i] = d[b[i] >> 4];
        buf[2 * i + 1] = d[b[i] & 15];
    }
    buf[2 * n] = 0;
    return buf;
}

// ---- MC5-ROUTE-01 ---------------------------------------------------------------------------------------------------------------
// RAK4631: OnRxDone runs in the radio task, the copy in the loop: every access to s_route inside RT_LOCK / RT_UNLOCK, no log in between.
MC5_SLOW_RAM static Mc5RouteState s_route;   // cleared by mc5RouteBoot()
#if MC5_NRF
#define RT_LOCK()   taskENTER_CRITICAL()
#define RT_UNLOCK() taskEXIT_CRITICAL()
#else
#define RT_LOCK()   do { } while(0)
#define RT_UNLOCK() do { } while(0)
#endif

static bool ownStation5(Mc5Station &me)
{
    memset(&me, 0, sizeof(me));
    return mc5CallParse(meshcom_settings.node_call, me.call, me.ssid);
}

static void routeDropped(uint32_t id)
{
    RT_LOCK();
    mc5RouteDropped(s_route, id);
    RT_UNLOCK();
}

void mc5RouteBoot()
{
    RT_LOCK();
    memset(&s_route, 0, sizeof(s_route));
    RT_UNLOCK();
}

void mc5RouteRxEnd(bool relayed)
{
    if(g_mc5.rxCarry && !relayed)
        routeDropped(g_mc5.rxId);
    g_mc5.rxCarry = false;
}

void mc5RouteCancelled(uint32_t id)
{
    routeDropped(id);
}

// Who transmitted this frame: the last relay passed, else the sender.
static uint16_t transmitterHash(const Mc5Frame &f)
{
    const int passed = f.targeted ? (int)f.relayCount - (int)f.hop : (int)f.relayCount;
    return passed > 0 ? f.relay[passed - 1] : mc5CallHash(f.call, f.ssid, 0);
}

static bool ignoredStation(const Mc5Frame &f)
{
    if(g_mc5.ignoreCount == 0 || f.type == MC5_ACK)   // a gateway ACK names no sender
        return false;
    const uint16_t h = transmitterHash(f);
    for(uint8_t i = 0; i < g_mc5.ignoreCount; i++)
        if(g_mc5.ignore[i] == h)
            return true;
    return false;
}

bool mc5IgnoreSet(const char *list)
{
    uint16_t h[MC5_IGNORE_MAX];
    uint8_t n = 0;
    if(strcmp(list, "off") != 0)
        for(const char *p = list; ; p++)
        {
            char one[14], base[10];
            uint8_t ssid;
            const size_t l = strcspn(p, ",");
            if(l == 0 || l >= sizeof(one) || n >= MC5_IGNORE_MAX)
                return false;
            memcpy(one, p, l);
            one[l] = 0;
            if(!mc5CallParse(one, base, ssid))
                return false;
            h[n++] = mc5CallHash(base, ssid, 0);
            p += l;
            if(*p == 0)
                break;
        }
    g_mc5.ignoreCount = 0;      // the radio task reads count first
    memcpy(g_mc5.ignore, h, n * sizeof(h[0]));
    g_mc5.ignoreCount = n;
    return true;
}

void mc5LogSkip(const char *why)
{
    if(g_mc5.copyRouted)
        routeDropped(g_mc5.copyId);
    g_mc5.copyRouted = false;
    Serial.printf("[MC5];skip;id;%08X;why;%s\n", (unsigned)g_mc5.copyId, why);
}

void mc5LogTx(uint32_t wait)
{
    g_mc5.copyRouted = false;   // it is on air
#if MC5_NRF
    // Print::printf() of the Adafruit core formats into 256 bytes and writes the length it WANTED: a long hex tail goes out apart.
    Serial.printf("[MC5];tx;id;%08X;len4;%u;len5;%u;wait;%lu;hex;", (unsigned)g_mc5.copyId, (unsigned)g_mc5.len4, (unsigned)g_mc5.len5,
                  (unsigned long)wait);
    Serial.print(hexLine(g_mc5.copy, g_mc5.len5));
    Serial.print("\n");
#else
    Serial.printf("[MC5];tx;id;%08X;len4;%u;len5;%u;wait;%lu;hex;%s\n", (unsigned)g_mc5.copyId, (unsigned)g_mc5.len4,
                  (unsigned)g_mc5.len5, (unsigned long)wait, hexLine(g_mc5.copy, g_mc5.len5));
#endif
}

// Work space of the copy functions below. One frame, static on the RAK4631 (loop task, 4 kB stack).
#if MC5_NRF
#define MC5_LOOP_FRAME(f) static Mc5Frame f
#else
#define MC5_LOOP_FRAME(f) Mc5Frame f
#endif
MC5_SLOW_RAM static uint8_t s_tmp[MC5_COPY_MAX];

// MC5-FORMAT-01: the node's OWN position frame, not relayed, gets the measured values MeshCom 4 has no tag for. A value goes in
// only if its sensor is enabled and has delivered one, decided as the firmware does for its own pages:
//   wind 1, gust 2: ENABLE_WIND && bWINDON && windActive(), mean / best gust of wx_aprs_wind read without reset
//                   (aprs_is_client.cpp:314-328, the APRS weather report); gust only with 3 samples (wx_avg.h:46)
//   power 7, shunt 8: bINA226ON && ina226_found (ina226_functions.cpp:28-36, loopINA226 :69), node_vpower / node_vshunt
//                   (nrf52/loop_actions_nrf52.cpp:189-191, esp32/loop_actions_esp32.cpp:296-298)
//   NTC 9: NTC_PIN && FAN_CTRL (the 1W T-Beam: web_functions/web_page_wx.cpp:133, esp32_main.cpp:6030), node_ntctemp
//                   (esp32_main.cpp:6061); there is no "valid" flag, the boot value 0.0 counts as not delivered
//   analog 10: ANALOG_PIN && bAnalogCheck && pin 1..98 (adc_functions.cpp:73), fAnalogValue (adc_functions.cpp:114); no valid
//                   flag either, the boot value 0.0 counts as not delivered
// A relay keeps these values only if it relays MeshCom 5 natively; today relays rebuild the frame from MeshCom 4 and lose them.
// Returns the new length; on any failure the old one (copy unchanged).
static int mc5AddOwnExtra(uint8_t *copy, int n, size_t cap)
{
    Mc5ExtraIn in;
    memset(&in, 0, sizeof(in));
#if defined(ENABLE_WIND)
    if(bWINDON && windActive())
    {
        float g = 0.0f;
        in.windOk = wxMeanGet(&wx_aprs_wind.mean, &in.windKmh);
        in.gustOk = in.windOk && wxGustGet(&wx_aprs_wind.gust, &g);
        in.gustKmh = g;
    }
#endif
    if(bINA226ON && ina226_found)
    {
        in.powerOk = in.shuntOk = true;
        in.powerMw = meshcom_settings.node_vpower;
        in.shuntMv = meshcom_settings.node_vshunt;
    }
#if defined(NTC_PIN) && defined(FAN_CTRL)
    in.ntcC = meshcom_settings.node_ntctemp;
    in.ntcOk = in.ntcC != 0.0f;
#endif
#if defined(ANALOG_PIN)
    if(bAnalogCheck && meshcom_settings.node_analog_pin > 0 && meshcom_settings.node_analog_pin < 99)
    {
        in.analogV = fAnalogValue;
        in.analogOk = fAnalogValue != 0.0f;
    }
#endif
    test_inject_mc5_extra(&in);   // bench: --inject sens (INSTRUMENT only), an injected value counts as delivered
    if(!(in.windOk || in.gustOk || in.powerOk || in.shuntOk || in.ntcOk || in.analogOk))
        return n;
    MC5_LOOP_FRAME(f);
    uint8_t *const tmp = s_tmp;         // the decoded comment and name point into copy: encode elsewhere, then copy back
    if(mc5Decode(copy, (size_t)n, f) != 0 || f.type != 1 || f.relayCount != 0)
        return n;
    char base[10];
    uint8_t ssid;
    if(!mc5CallParse(meshcom_settings.node_call, base, ssid) || ssid != f.ssid || strcmp(base, f.call) != 0)
        return n;
    if(!mc5ExtraApply(f, in))
        return n;
    int m = mc5Encode(f, tmp, sizeof(s_tmp));
    if(m <= 0 || (size_t)m > cap)
        return n;
    memcpy(copy, tmp, (size_t)m);
    return m;
}

// MC5-ROUTE-01: the copy of a text or ACK gets its path: raw hashes of a relayed frame, a learned path of an own one (mc5_route.h).
// Returns the new length; on any failure the old one (copy unchanged).
static int mc5RouteCopy(uint8_t *copy, int n, size_t cap)
{
    MC5_LOOP_FRAME(f);
    static uint8_t body[MC5_TEXT_MAX];
    Mc5Station me;
    if(!ownStation5(me) || mc5Decode(copy, (size_t)n, f) != 0)
        return n;
    g_mc5.copyRouted = true;
    RT_LOCK();
    const bool changed = mc5RouteOnCopy(s_route, f, me, (uint32_t)_GW_ID, g_mc5.route, (uint32_t)millis(), body);
    RT_UNLOCK();
    if(!changed)
        return n;
    int m = mc5Encode(f, s_tmp, sizeof(s_tmp));
    if(m <= 0 || (size_t)m > cap)
    {
        Serial.printf("[MC5];route;id;%08X;tx;err;%d\n", (unsigned)f.id, m);
        routeDropped(f.id);
        return n;
    }
    memcpy(copy, s_tmp, (size_t)m);
    Serial.printf("[MC5];route;id;%08X;tx;type;%u;targeted;%d;hop;%u;relays;%u\n", (unsigned)f.id, (unsigned)f.type, f.targeted ? 1 : 0,
                  (unsigned)f.hop, (unsigned)f.relayCount);
    return m;
}

void mc5OnMc4TxStarted(const uint8_t *mc4, size_t len)
{
    g_mc5.seq.copyLen = 0;      // an old copy that was never sent is gone
    if(g_mc5.copyRouted)        // its MeshCom 4 frame never ended (send timeout), so nothing was logged as skipped: no failure of the path
        routeDropped(g_mc5.copyId);
    g_mc5.copyRouted = false;
    if(!g_mc5.copies || mc4 == nullptr || len == 0)
        return;
    const uint8_t *mc4Id = mc4 + 1;
    if(mc4[0] == 0x41 && len >= 10)     // gateway ACK: the acknowledged id
        mc4Id = mc4 + 6;
    g_mc5.copyId = len >= 5 ? ((uint32_t)mc4Id[0] | (uint32_t)mc4Id[1] << 8 | (uint32_t)mc4Id[2] << 16 | (uint32_t)mc4Id[3] << 24) : 0;
    g_mc5.len4 = (uint16_t)len;
    int n = mc5FromMc4(mc4, len, true, g_mc5.copy, sizeof(g_mc5.copy));
    if(n > 0)
    {
        if(mc4[0] == '!')       // MeshCom 4 position; mc5AddOwnExtra checks the rest (own call, no relays) on the decoded copy
            n = mc5AddOwnExtra(g_mc5.copy, n, sizeof(g_mc5.copy));
        else if(mc4[0] == ':')
            n = mc5RouteCopy(g_mc5.copy, n, sizeof(g_mc5.copy));
        g_mc5.len5 = (uint16_t)n;
        mc5SeqCopyReady(g_mc5.seq, (uint16_t)n);
        return;
    }
    int r = -n;
    if(r > 0 && r < MC5_SKIP_COUNT)
        g_mc5.skip[r]++;
    mc5LogSkip(mc5SkipName(n));
}

// Route part of mc5OnRx(), see there. False: damaged, nothing to hand on.
static bool mc5RouteRx(Mc5Frame &f)
{
    char who[14];
    Mc5Station me;
    if(!ownStation5(me) || !mc5CallFormat(f.call, f.ssid, who, sizeof(who)))
        return false;
    char csv[BLOCKLIST_CSV_MAX];
    blockListGet(csv, sizeof(csv));
    // A blocked station teaches nothing, as sender or as relay: OnRxDone drops the frame.
    if(!isBlockedCall(who) && !mc4RelayBlocked(f.relay, f.relayCount, csv))
    {
        uint8_t id[4] = { (uint8_t)f.id, (uint8_t)(f.id >> 8), (uint8_t)(f.id >> 16), (uint8_t)(f.id >> 24) };
        const bool known = checkOwnRx(id) >= 0;
        const bool relayOn = g_mc5.copies && meshTxAllowed(MESH_TX_FOREIGN_RELAY, bMESH);   // without copies nobody would hear the targeted form
        const bool foreign = strcmp(who, meshcom_settings.node_call) != 0;
        RT_LOCK();
        const Mc5RouteVerdict v = mc5RouteOnRx(s_route, f, me, known, relayOn, (uint32_t)millis());
        RT_UNLOCK();
        g_mc5.rxRoute = v;
        g_mc5.rxId = f.id;
        g_mc5.rxMyTurn = relayOn && foreign && f.targeted && f.hop > 0 && f.hop <= f.relayCount &&
                         f.relay[f.relayCount - f.hop] == mc5CallHash(me.call, me.ssid, 0);
        g_mc5.rxCarry = foreign && (v == MC5_RR_FORWARD || (v == MC5_RR_NORMAL && !known));
        if(f.targeted || f.type >= MC5_EXT_FIRST)
            Serial.printf("[MC5];route;id;%08X;rx;type;%u;targeted;%d;hop;%u;relays;%u;res;%s\n", (unsigned)f.id, (unsigned)f.type,
                          f.targeted ? 1 : 0, (unsigned)f.hop, (unsigned)f.relayCount,
                          v == MC5_RR_FORWARD ? "forward" : v == MC5_RR_SILENT ? "silent" : "flood");
    }
    else if(f.targeted)
        g_mc5.rxRoute = MC5_RR_SILENT;
    if(mc5RoutePlain(f) == 0)
        return true;
    mc5RouteRxEnd(false);
    return false;
}

bool mc5OnRx(const uint8_t *payload, size_t size, int rssi, int snr, uint8_t **mc4, uint16_t *mc4Len)
{
#if MC5_NRF
    static Mc5Frame f;      // about 450 bytes: not on the stack of the radio task; OnRxDone is the only caller
#else
    Mc5Frame f;
#endif
    static uint8_t rebuilt[MC5_COPY_MAX];   // the MeshCom 4 frame; OnRxDone is the only caller, on the RAK the radio task (16 kB stack)
    g_mc5.rxGap = 0;
    g_mc5.rxRoute = MC5_RR_NORMAL;
    g_mc5.rxMyTurn = false;
    g_mc5.rxCarry = false;
    int err = mc5Decode(payload, size, f);
    if(err == 0 && ignoredStation(f))
    {
        g_mc5.ignored++;
        return false;
    }
    if(err != 0)
    {
        g_mc5.rxBad++;
#if MC5_NRF
        Serial.printf("[MC5];rxbad;len;%u;err;%d;hex;", (unsigned)size, err);
        Serial.print(hexLine(payload, size, 1));
        Serial.print("\n");
#else
        Serial.printf("[MC5];rxbad;len;%u;err;%d;hex;%s\n", (unsigned)size, err, hexLine(payload, size));
#endif
        return false;
    }
    g_mc5.rxOk++;
    Mc5RxEntry &e = g_mc5.rx[g_mc5.rxHead];
    e.ms = (uint32_t)millis();
    e.id = f.id;
    e.len = (uint16_t)size;
    e.rssi = (int16_t)rssi;
    e.snr = (int8_t)snr;
    e.type = f.type;
    e.ssid = f.ssid;
    memcpy(e.call, f.call, sizeof(e.call));
    e.call[sizeof(e.call) - 1] = 0;
    g_mc5.rxHead = (uint8_t)((g_mc5.rxHead + 1) % MC5_RX_KEEP);
    if(g_mc5.rxCount < MC5_RX_KEEP)
        g_mc5.rxCount++;
#if MC5_NRF
    Serial.printf("[MC5];rx;id;%08X;len;%u;rssi;%d;snr;%d;hex;", (unsigned)f.id, (unsigned)size, rssi, snr);
    Serial.print(hexLine(payload, size, 1));
    Serial.print("\n");
#else
    Serial.printf("[MC5];rx;id;%08X;len;%u;rssi;%d;snr;%d;hex;%s\n", (unsigned)f.id, (unsigned)size, rssi, snr, hexLine(payload, size));
#endif

    // MC5-FORMAT-01: the further values of a received position, one line (format in mc5_radio.h); unknown numbers the same way.
    // Built in one buffer: the Adafruit Print::printf() formats into 256 bytes only.
    if(f.extraCount > 0)
    {
        char line[160], who[14];
        if(!mc5CallFormat(f.call, f.ssid, who, sizeof(who)))
            snprintf(who, sizeof(who), "%s", f.call);
        int l = snprintf(line, sizeof(line), "[MC5];rx;more;%s", who);
        for(uint8_t i = 0; i < f.extraCount && l > 0 && (size_t)l + 16 < sizeof(line); i++)
            l += snprintf(line + l, sizeof(line) - (size_t)l, ";%u=%ld", (unsigned)f.extra[i].no, (long)f.extra[i].val);
        Serial.print(line);
        Serial.print("\n");
    }

    // MC5-ROUTE-01: personal messages and their ACKs: learn, decide about the own turn, then the plain form (types 16 and 17 become 4 and 0)
    if(mc5RouteHandles(f) && !mc5RouteRx(f))
    {
        Serial.printf("[MC5];rx4;id;%08X;res;drop;why;route\n", (unsigned)f.id);
        return false;
    }

    // wave 5: the outcome in one short line (the rx line above stays as it was)
    if(mc5RouteDecide(f) == MC5_ROUTE_EXTENSION)
    {
        g_mc5.rxExt++;
        Serial.printf("[MC5];rx4;id;%08X;res;ext;type;%u\n", (unsigned)f.id, (unsigned)f.type);
        if(!test_inject_mc5_rxdrop(payload, size))   // bench: --inject rxdrop (INSTRUMENT only)
            mc5AppRadioIn(payload, size);   // MC5-APP-01: types 16 to 31 but 24, raw as received; copies only (radio task on the RAK4631)
        return false;
    }
    if(mc5RouteDecide(f) == MC5_ROUTE_TARGETED)
    {
        // not a message mc5RouteHandles() knows (position, HEY, long text part, RM1): nobody sends that; flooding it would be wrong
        g_mc5.rxTargeted++;
        Serial.printf("[MC5];rx4;id;%08X;res;targeted;relays;%u\n", (unsigned)f.id, (unsigned)f.relayCount);
        return false;
    }
    Mc4Env env;
    env.nbr = &nbrMatrix;
    env.ownCall = meshcom_settings.node_call;
    env.mod = (uint8_t)((getMOD() & 0xF) | (meshcom_settings.node_country << 4));
    char blocked[BLOCKLIST_CSV_MAX];
    blockListGet(blocked, sizeof(blocked));
    env.blocked = blocked;
    Mc4Info info;
    int n = mc4FromMc5(f, env, rebuilt, sizeof(rebuilt), info);
    if(n <= 0)
    {
        int r = -n;
        if(r > 0 && r < MC4_DROP_COUNT)
            g_mc5.drop4[r]++;
        Serial.printf("[MC5];rx4;id;%08X;res;drop;why;%s\n", (unsigned)f.id, mc4DropName(n));
        mc5RouteRxEnd(false);
        return false;
    }
    g_mc5.rx4++;
    g_mc5.relayUnknown += info.unknownRelays;
    g_mc5.hnDropped += info.hnDropped;
    g_mc5.rxGap = mc4PathGap(info);
    Serial.printf("[MC5];rx4;id;%08X;res;handed;len4;%d;relays;%u;unknown;%u;gap;%u;hn_dropped;%u;sender;%s\n", (unsigned)f.id, n,
                  (unsigned)info.relays, (unsigned)info.unknownRelays, (unsigned)g_mc5.rxGap, (unsigned)info.hnDropped,
                  info.senderKnown ? "known" : "unknown");
    *mc4 = rebuilt;
    *mc4Len = (uint16_t)n;
    return true;
}

// MC5-APP-01 wave 3 ---------------------------------------------------------------------------------------------------------
uint32_t mc5AirMs(size_t frameLen)
{
    const uint8_t sf = mc5SfFor5(getSF());      // 0: no MeshCom 5 profile for this node SF
    if(sf == 0)
        return 0;
    return mc5AirMsFor(sf, (uint32_t)(getBW() * 1000.0f + 0.5f), frameLen);   // getBW(): kHz on both platforms
}

bool mc5AppWants(void)
{
    return mc5Listen5() && mc5AppTxPending();
}

// The chip is in the MeshCom 5 profile and the node SF has one. RAK4631: also nothing owns the chip (state) and it is not in the LoRa APRS
// profile (g_mc5NrfProfile 0); ESP32: not in the LoRa APRS profile either (bSetLoRaAPRS, reset at the end of that send).
static bool mc5AppProfileOk(void)
{
    if(mc5SfFor5(getSF()) == 0)
        return false;
#if MC5_NRF
    return g_mc5NrfProfile == 5 && g_mc5NrfState == MC5N_IDLE;
#else
    return !bSetLoRaAPRS;
#endif
}

unsigned long mc5AppWaitNow(unsigned long anchor, bool rxSeen)
{
    const bool wants = mc5AppWants();
    if(!wants || rxSeen)    // rxSeen: the end of the wait restarts the receiver after a few deferrals, they are sized for csma_timeout
        return csma_timeout;
    if(!g_mc5.appHold.valid || g_mc5.appHold.anchor != (uint32_t)anchor)   // draw at the event, not at every pass
    {
        if(g_mc5.appRng == 0)
            g_mc5.appRng = (uint32_t)micros() ^ (uint32_t)_GW_ID;
        const uint32_t t = mc5AppRand(g_mc5.appRng);
        mc5AppHoldDraw(g_mc5.appHold, (uint32_t)anchor, t, mc5AppRand(g_mc5.appRng));
    }
    return mc5AppWaitMs((uint32_t)csma_timeout, true, g_mc5.appHold, mc5AppTxTargeted());
}

Mc5AppGate mc5AppGateNow(bool rxBusy)
{
    Mc5AppGateIn in;
    in.listen5 = mc5Listen5();
    in.pending = in.listen5 && mc5AppTxPending();
    in.profileOk = mc5AppProfileOk();
    in.phase = mc5PhaseActive();
    in.rxBusy = rxBusy;
    in.txOk = mc5TxGuardsOpen();
    const int slot = getNextTxSlot();
    in.ringSlot = slot >= 0 && !txringInCaseBHold(slot, (uint32_t)millis());   // a relay held on purpose (--nbrrelay) keeps its 20 s, ours may go meanwhile
    in.first = in.pending && mc5AppTxFirst();
    return mc5AppGate(in);
}

void mc5AppReturn(const char *why)
{
    // the buffer is free: a copy phase and an own send never run together; the take is only the hand-over, nothing is sent
    g_mc5.appBusy = 0;   // also when nothing is left to hand back: the next frame starts with a fresh count
    if(mc5AppTxTake(g_mc5.copy, sizeof(g_mc5.copy)) == 0)
        return;
    mc5AppTxEnded(false, (uint32_t)millis());
    Serial.printf("[MC5];app;return;%s\n", why);
}

void mc5AppTxOff(void)
{
    g_mc5.appTxOff++;
    mc5AppReturn("txoff");
}

bool mc5AppScanBusy(void)
{
    if(g_mc5.appBusy < 255)
        g_mc5.appBusy++;
    if(!mc5AppBusyGiveUp(g_mc5.appBusy))
        return false;
    g_mc5.appBusyGiveUp++;
    mc5AppReturn("busy");
    return true;
}

void mc5AppScanFree(void)
{
    g_mc5.appBusy = 0;
}

void mc5AppRadioTick(void)
{
    if(g_mc5.listenNotify)
    {
        g_mc5.listenNotify = false;
        mc5AppListenChanged();      // to 4: transfers end, queues are emptied, STATE goes to the app
    }
}

void mc5LogAppTx(size_t len, uint32_t airMs)
{
#if MC5_NRF
    Serial.printf("[MC5];app;tx;len;%u;air;%lu;hex;", (unsigned)len, (unsigned long)airMs);
    Serial.print(hexLine(g_mc5.copy, len));
    Serial.print("\n");
#else
    Serial.printf("[MC5];app;tx;len;%u;air;%lu;hex;%s\n", (unsigned)len, (unsigned long)airMs, hexLine(g_mc5.copy, len));
#endif
}

static void mc5RoutePrint(void)
{
    RT_LOCK();
    const Mc5RouteStats st = s_route.st;
    RT_UNLOCK();
    Serial.printf("[MC5];route;%s;learned;%lu;targeted;%lu;pathack;%lu;withback;%lu;relayed;%lu;silent;%lu;failed;%lu;paused;%lu;ignored;%lu\n",
                  g_mc5.route ? "on" : "off", (unsigned long)st.learned, (unsigned long)st.targeted, (unsigned long)st.pathAck,
                  (unsigned long)st.withBack, (unsigned long)st.relayed, (unsigned long)st.silent, (unsigned long)st.failed,
                  (unsigned long)st.paused, (unsigned long)g_mc5.ignored);
    Mc5RouteView v;
    for(uint8_t i = 0; i < MC5_ROUTE_PEERS; i++)
    {
        RT_LOCK();
        const bool ok = mc5RouteList(s_route, i, (uint32_t)millis(), v);
        RT_UNLOCK();
        char who[14];
        if(!ok)
            break;
        if(mc5CallFormat(v.peer.call, v.peer.ssid, who, sizeof(who)))
            Serial.printf("[MC5];route;peer;%s;known;%d;relays;%u;back;%d;fails;%u;paused;%d;age;%lu\n", who, v.known ? 1 : 0,
                          (unsigned)v.relays, v.backKnown ? 1 : 0, (unsigned)v.fails, v.paused ? 1 : 0, (unsigned long)v.ageS);
    }
}

void mc5PrintState(void)
{
    Serial.printf("[MC5];state;listen;%d;sync;%02X;copies;%s;gap;%u;sent;%lu;late;%lu;errors;%lu;deadline;%lu;rxok;%lu;rxbad;%lu\n",
                  g_mc5.listen, (unsigned)g_mc5.sync, g_mc5.copies ? "on" : "off", (unsigned)g_mc5.gap, (unsigned long)g_mc5.sent,
                  (unsigned long)g_mc5.late, (unsigned long)g_mc5.errors, (unsigned long)g_mc5.deadline,
                  (unsigned long)g_mc5.rxOk, (unsigned long)g_mc5.rxBad);
    for(int r = 1; r < MC5_SKIP_COUNT; r++)
        if(g_mc5.skip[r])
            Serial.printf("[MC5];skipped;%s;%lu\n", mc5SkipName(r), (unsigned long)g_mc5.skip[r]);
    Serial.printf("[MC5];rx4;handed;%lu;ext;%lu;targeted;%lu;relay_unknown;%lu;hn_dropped;%lu\n", (unsigned long)g_mc5.rx4,
                  (unsigned long)g_mc5.rxExt, (unsigned long)g_mc5.rxTargeted, (unsigned long)g_mc5.relayUnknown,
                  (unsigned long)g_mc5.hnDropped);
    Serial.printf("[MC5];app;sent;%lu;error;%lu;deadline;%lu;busy_giveup;%lu;tx_off;%lu\n", (unsigned long)g_mc5.appSent,
                  (unsigned long)g_mc5.appErr, (unsigned long)g_mc5.appDeadline, (unsigned long)g_mc5.appBusyGiveUp,
                  (unsigned long)g_mc5.appTxOff);
    mc5RoutePrint();
    for(int r = 1; r < MC4_DROP_COUNT; r++)
        if(g_mc5.drop4[r])
            Serial.printf("[MC5];rx4;dropped;%s;%lu\n", mc4DropName(r), (unsigned long)g_mc5.drop4[r]);
#if MC5_NRF
    Serial.printf("[MC5];loopstack;free;%lu\n", (unsigned long)(uxTaskGetStackHighWaterMark(NULL) * sizeof(StackType_t)));  // lowest so far
#endif
}


#if MC5_NRF
// ---- RAK4631: interrupt side and conversion of the phase (the radio side is in nrf52/nrf52_radio.cpp) -------------------
volatile uint8_t g_mc5NrfState = MC5N_IDLE;
volatile uint8_t g_mc5NrfConv = MC5C_NONE;
volatile uint8_t g_mc5NrfProfile = 4;
volatile bool    g_mc5NrfDirty = false;

static const uint8_t *s_mc4Frame = nullptr;     // the frame in lora_tx_buffer that is on air
static size_t s_mc4Len = 0;

void mc5NrfMc4Sending(const uint8_t *frame, size_t len)
{
    s_mc4Frame = frame;
    s_mc4Len = len;
    g_mc5NrfConv = MC5C_PENDING;
    mc5NrfEnterMc4();               // no-op unless the chip is still in the idle profile 5
    g_mc5NrfState = MC5N_MC4_AIR;   // last: from here on the send-done interrupt may come
}

void mc5NrfConvert(void)
{
    const uint8_t s = g_mc5NrfState;
    if(g_mc5NrfConv != MC5C_PENDING || (s != MC5N_MC4_AIR && s != MC5N_TXDONE4))
        return;
    mc5OnMc4TxStarted(s_mc4Frame, s_mc4Len);
    g_mc5NrfConv = g_mc5.seq.copyLen != 0 ? MC5C_READY : MC5C_NONE;
}

bool mc5NrfOnTxDone(void)
{
    bool defer = false;
    const uint8_t s = g_mc5NrfState;
    const uint8_t n = mc5NrfTxDone(s, g_mc5.copies, g_mc5NrfConv, &defer);
    if(n != s)
    {
        if(defer)
            mc5StampSendIrq();      // the stamp before the state: the loop reads it when it sees the state
        g_mc5NrfState = n;
    }
    return defer;
}

bool mc5NrfOnTxTimeout(void)
{
    bool defer = false;
    const uint8_t s = g_mc5NrfState;
    const uint8_t n = mc5NrfTxTimeout(s, &defer);
    if(n != s)
    {
        if(defer)
            mc5StampSendIrq();      // the loop waits 10 ms from here before it touches the chip
        g_mc5NrfState = n;
    }
    return defer;
}
#endif

#endif
