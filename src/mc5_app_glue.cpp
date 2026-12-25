// MC5-APP-01 wave 3: the Mc5AppIo of src/mc5_app.h in the firmware, and the --mc5 status block. MC5_RADIO builds only.
#include "mc5_app_glue.h"
#include "mc5_radio.h"   // MC5_RADIO
#include <mesh_log.h>

#if MC5_RADIO

#include <Arduino.h>

#include "mc5_app.h"
#include "mc5_frames.h"
#include "blocked_calls.h"
#include "ble_phone_drain.h"
#include "long_text_send.h"
#include "loop_functions_extern.h"   // _GW_ID, hasMsgFromPhone, setMsgOrigin(), node settings
#include "lora_functions.h"          // lora_time_on_air_ms()
#include "backpressure.h"
#include "meshcom_settings.h"        // meshcom_settings
#include "mesh_policy.h"             // meshTxAllowed()
#include "debugconf.h"               // Serial -> MSerial
#define CET_AGE_WITH_CLOCK                // cetNowUtc()
#include "cet_restamp.h"             // cetRestampAllowed()
#include "net_time.h"                // liveUtcMs(), cetApplyReceived()
#include "time_rank.h"               // TR_NTP, TR_GPS

// phone_commands.cpp: the one-place buffer, the link's frame limit
#if MC5_PHONE
bool mc5PhoneOut(const uint8_t *frame, size_t len);
size_t mc5PhoneMax();
const BlePhoneSlot &mc5PhoneSlot();
#else
static bool mc5PhoneOut(const uint8_t *, size_t) { return false; }
static size_t mc5PhoneMax() { return 0; }
static int ioSendText(uint8_t, const char *, const char *, size_t, uint32_t &, uint8_t &) { return 1; }
#endif

static bool ioListen5()
{
    return mc5Listen5();
}

static void ioOwn(Mc5Station &me)
{
    memset(&me, 0, sizeof(me));
    if (!mc5CallParse(meshcom_settings.node_call, me.call, me.ssid))
        memset(&me, 0, sizeof(me));   // no valid callsign: the core sees an empty station and sends nothing
}

// --mesh off closes the relay of frames of others, targeted ones too, as checkMesh() does for MeshCom 4 (mesh_policy.h).
static bool ioRelayOn()
{
    return meshTxAllowed(MESH_TX_FOREIGN_RELAY, bMESH);
}

static bool ioBlocked(const char *call)
{
    return isBlockedCall(call);
}

// The airtime in the MeshCom 5 profile from its own SF, bandwidth, CR and preamble (mc5_radio.cpp), not from what the chip is set to now.
static uint32_t ioAir(size_t len)
{
    return mc5AirMs(len);
}

// MC5-TIME-01: exactly the rank logic of doTX() for the {CET} restamp (lora_functions.cpp): NTP, else GPS with a fix, and the clock was set.
// A clock that a received time frame or {CET} text set has rank {CET} and no live source behind it: both flags are false, so it never sends and
// a wrong time cannot travel on.
static bool ioLiveTime(uint64_t &utcMs, uint8_t &source)
{
    uint32_t setS = 0;
    const bool clockSet = cetNowUtc(&setS);
    const int rk = bNTPDateTimeValid ? (int)TR_NTP : (gpsFixHasTime() ? (int)TR_GPS : (int)TR_NONE);
    if (!cetRestampAllowed(rk, gpsFixHasTime(), clockSet) || !liveUtcMs(rk, &utcMs))
        return false;
    source = rk == (int)TR_NTP ? (uint8_t)MC5_TIME_NTP : (uint8_t)MC5_TIME_GPS;
    return true;
}

static void ioTimeIn(const Mc5TimeFields &t, const char *call)
{
    (void)cetApplyReceived(t.year, t.month, t.day, t.hour, t.minute, t.second, call);   // the same gate as {CET}
}

static uint32_t ioNewId()
{
    static Mc5IdState st = {0, 0, false};
    return mc5AppNewId(st, (uint32_t)_GW_ID, (uint32_t)micros());
}

#if MC5_PHONE
static int ioSendText(uint8_t prio, const char *dest, const char *text, size_t len, uint32_t &id, uint8_t &parts)
{
    // BSS, not stack: the nRF52 loop task has 4 KB (N-22) and sendLongText() -> sendMessage() run below this.
    static char buf[LT_SEND_MAX + 2];

    id = 0;
    parts = 0;
    const int n = mc5AppBuildText(prio, dest, text, len, buf, sizeof(buf));
    if (n < 0)
        return n;
    if ((size_t)n - 1 > LT_SEND_MAX)
        return MC5_E_LENGTH;   // the ':' does not count against the limit, as in the app path

    // The same as the loop does for a text typed in the app (esp32_main.cpp, nrf52_main.cpp): the origin tag sends a
    // back-pressure notice to the phone, hasMsgFromPhone makes sendMessage() echo the frame (0x40) and the status to the app.
    const MsgOrigin prevOrigin = getMsgOrigin();
    const bool prevFlag = hasMsgFromPhone;
    setMsgOrigin(ORIGIN_BLE);
    hasMsgFromPhone = true;
    unsigned int first = 0;
    uint8_t sent = 0;
    const int rc = sendLongText(buf, (size_t)n, &first, &sent);
    hasMsgFromPhone = prevFlag;
    setMsgOrigin(prevOrigin);

    if (rc != BP_SEND_OK)
    {
        mlog('W', "mc5.fail why=send rc=%d sent=%u", rc, (unsigned)sent);   // BpSendResult; the notice went to the app already
        // Mc5Err and BpSendResult share the values -1 to -3, so map: an invalid text is a bad frame (MC5_E_RANGE), a refusal or
        // drop by the back-pressure ring (QRT, QTA) is "busy, ask again": +1, which the core reads as MC5_R_BUSY.
        return rc == BP_SEND_INVALID ? MC5_E_RANGE : 1;
    }
    id = first;
    parts = sent;
    return 0;
}
#endif

void mc5AppBoot()
{
    static const Mc5AppIo io = {ioListen5, ioOwn, ioNewId, ioBlocked, ioAir, mc5PhoneOut, mc5PhoneMax, ioSendText, ioRelayOn, ioLiveTime, ioTimeIn};
    mc5RouteBoot();
    mc5AppInit(io);
    mc5AppTimeSwitch(true, (uint32_t)millis(), (uint32_t)micros() ^ (uint32_t)_GW_ID);   // sends only while listening for MeshCom 5
}

static void ioLine(const char *text)
{
    Serial.printf("[MC5];app;%s\n", text);
}

void mc5AppPrintAll()
{
#if MC5_PHONE
    const BlePhoneSlot &s = mc5PhoneSlot();
    Serial.printf("[MC5];app;phone;max;%u;waiting;%u;sent;%lu;refused;%lu;dropped;%lu;bad;%lu\n", (unsigned)mc5PhoneMax(), (unsigned)s.len,
                  (unsigned long)s.sent, (unsigned long)s.refused, (unsigned long)s.dropped, (unsigned long)s.bad);
#endif
    mc5AppPrint(ioLine);
}

#endif
