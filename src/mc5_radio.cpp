// MeshCom 5 on the radio: state, copy conversion, receive bookkeeping, log lines (MC5-PIGGY-01, waves 2 and 3).
// See mc5_radio.h. The profile switch and the send phase are in lora_setchip.cpp and esp32/esp32_main.cpp (ESP32), the
// interrupt side of the RAK4631 phase is here, its radio side in nrf52/nrf52_radio.cpp.
#include "mc5_radio.h"

#if MC5_RADIO

#include "debugconf.h"      // Serial -> MSerial (also on the network console)
#include "mc5_codec.h"
#include "mc5_extra.h"          // further position values of the own copy
#include "loop_functions_extern.h"   // bINA226ON, ina226_found, bAnalogCheck, fAnalogValue, bWINDON, wx_aprs_wind
#if defined(ENABLE_WIND)
#include "wind_counter.h"       // windActive()
#endif
#include "lora_setchip.h"      // getMOD()
#include "meshcom_settings.h"   // node_call, node_country
#include "blocked_calls.h"      // blockListGet(): a blocked relay must resolve, so the receive path can drop the frame on it

Mc5State g_mc5;
volatile uint32_t g_mc5IrqMs = 0;

// One line of hex, not reentrant per slot. Slot 0: loop task (copy). Slot 1: the receive log in the radio task (RAK4631 only,
// there OnRxDone and the loop run in different tasks).
static const char *hexLine(const uint8_t *b, size_t n, int slot = 0)
{
    static char bufs[MC5_NRF ? 2 : 1][2 * MC5_COPY_MAX + 1];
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

void mc5LogSkip(const char *why)
{
    Serial.printf("[MC5];skip;id;%08X;why;%s\n", (unsigned)g_mc5.copyId, why);
}

void mc5LogTx(uint32_t wait)
{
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
// One frame, static on the RAK4631 (loop task, 4 kB stack). Returns the new length; on any failure the old one (copy unchanged).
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
    if(!(in.windOk || in.powerOk || in.ntcOk || in.analogOk))
        return n;
#if MC5_NRF
    static Mc5Frame f;
#else
    Mc5Frame f;
#endif
    static uint8_t tmp[MC5_COPY_MAX];   // the decoded comment and name point into copy: encode elsewhere, then copy back
    if(mc5Decode(copy, (size_t)n, f) != 0 || f.type != 1 || f.relayCount != 0)
        return n;
    char base[10];
    uint8_t ssid;
    if(!mc5CallParse(meshcom_settings.node_call, base, ssid) || ssid != f.ssid || strcmp(base, f.call) != 0)
        return n;
    if(!mc5ExtraApply(f, in))
        return n;
    int m = mc5Encode(f, tmp, sizeof(tmp));
    if(m <= 0 || (size_t)m > cap)
        return n;
    memcpy(copy, tmp, (size_t)m);
    return m;
}

void mc5OnMc4TxStarted(const uint8_t *mc4, size_t len)
{
    g_mc5.seq.copyLen = 0;      // an old copy that was never sent is gone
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
        g_mc5.len5 = (uint16_t)n;
        mc5SeqCopyReady(g_mc5.seq, (uint16_t)n);
        return;
    }
    int r = -n;
    if(r > 0 && r < MC5_SKIP_COUNT)
        g_mc5.skip[r]++;
    mc5LogSkip(mc5SkipName(n));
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
    int err = mc5Decode(payload, size, f);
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

    // wave 5: the outcome in one short line (the rx line above stays as it was)
    if(mc5RouteDecide(f) == MC5_ROUTE_EXTENSION)
    {
        g_mc5.rxExt++;
        Serial.printf("[MC5];rx4;id;%08X;res;ext;type;%u\n", (unsigned)f.id, (unsigned)f.type);
        return false;
    }
    if(mc5RouteDecide(f) == MC5_ROUTE_TARGETED)
    {
        // the hashes of a targeted frame are the relays still ahead, not the ones behind: flooding it would be wrong (MC5-ROUTE-01)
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
