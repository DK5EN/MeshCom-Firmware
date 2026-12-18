// MeshCom 5 on the radio: state, copy conversion, receive bookkeeping, log lines (MC5-PIGGY-01, waves 2 and 3).
// See mc5_radio.h. The profile switch and the send phase are in lora_setchip.cpp and esp32/esp32_main.cpp (ESP32), the
// interrupt side of the RAK4631 phase is here, its radio side in nrf52/nrf52_radio.cpp.
#include "mc5_radio.h"

#if MC5_RADIO

#include "debugconf.h"      // Serial -> MSerial (also on the network console)
#include "mc5_codec.h"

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
        g_mc5.len5 = (uint16_t)n;
        mc5SeqCopyReady(g_mc5.seq, (uint16_t)n);
        return;
    }
    int r = -n;
    if(r > 0 && r < MC5_SKIP_COUNT)
        g_mc5.skip[r]++;
    mc5LogSkip(mc5SkipName(n));
}

void mc5OnRx(const uint8_t *payload, size_t size, int rssi, int snr)
{
#if MC5_NRF
    static Mc5Frame f;      // 328 bytes: not on the stack of the radio task; OnRxDone is the only caller
#else
    Mc5Frame f;
#endif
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
        return;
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
}

void mc5PrintState(void)
{
    Serial.printf("[MC5];state;listen;%d;copies;%s;gap;%u;sent;%lu;late;%lu;errors;%lu;deadline;%lu;rxok;%lu;rxbad;%lu\n",
                  g_mc5.listen, g_mc5.copies ? "on" : "off", (unsigned)g_mc5.gap, (unsigned long)g_mc5.sent,
                  (unsigned long)g_mc5.late, (unsigned long)g_mc5.errors, (unsigned long)g_mc5.deadline,
                  (unsigned long)g_mc5.rxOk, (unsigned long)g_mc5.rxBad);
    for(int r = 1; r < MC5_SKIP_COUNT; r++)
        if(g_mc5.skip[r])
            Serial.printf("[MC5];skipped;%s;%lu\n", mc5SkipName(r), (unsigned long)g_mc5.skip[r]);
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
