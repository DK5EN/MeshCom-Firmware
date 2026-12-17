// PWR-02 (docs/BACKLOG.md): low-power relay profile, ESP32 part (Heltec V3). Runtime switch: the profile runs when
// lowpowerActive() (src/lowpower_profile.h: stored setting node_lowpower, latched at boot, supported boards only).
//
// Profile: WiFi, display and GPS off, CPU at 80 MHz, POS at most hourly (HEY keeps the normal trickle ceiling
// TRICKLE_IMAX_S: an hourly HEY would break the neighbour matrix, operator 2026-12-17), ESP32 light sleep
// between loop passes, woken by the SX1262 DIO1 line (packet received) or a timer. The node stays a
// relay: the radio keeps receiving in continuous RX while the host sleeps, and every frame is
// processed, deduplicated and re-sent by the normal loop after the wake. BLE stays on (the way back out).
//
// This header is the pure decision part (host-testable, no Arduino includes): lpCanSleep() decides
// whether the loop may sleep now, lpSleepBudgetMs() how long. The ESP32 glue (lowpower_relay.cpp)
// fills LpState from the firmware globals and owns the sleep itself.

#ifndef _LOWPOWER_RELAY_H_
#define _LOWPOWER_RELAY_H_

#include <stddef.h>
#include <stdint.h>

#include "lowpower_profile.h"   // MC_LP_SUPPORTED, LP_POS_INTERVAL_S, lpPosIntervalS()

// Profile constants.
#define LP_CPU_MHZ           80u          // setCpuFrequencyMhz(); APB stays 80 MHz, SPI/UART clocks unchanged
// BLE duty cycle (advertising stays on, the phone must find the node): the controller has no modem sleep here
// (prebuilt sdkconfig CONFIG_BT_CTRL_SLEEP_MODE_EFF 0, internal RC clock, no 32 kHz crystal on the Heltec V3), so
// it advertises only while the chip is awake, and the FreeRTOS tick (NimBLE host timers) does not advance in a light
// sleep. Rule: one light sleep of at most LP_SLEEP_CAP_MS, then at least LP_AWAKE_WINDOW_MS awake. NimBLE's default
// advertising interval for a connectable undirected advertiser is 30-60 ms (ble_gap_adv_dflt_itvls, no setting
// needed), so an awake window of 250 ms holds four or more advertising events.
#define LP_SLEEP_CAP_MS      1000u        // longest single light sleep: loop jobs on a 1-s cadence slip by <= 1 s
#define LP_AWAKE_WINDOW_MS   250u         // awake after every light sleep: BLE advertising and host timers
// 1 = light sleep between loop passes; 0 = bench fallback with one edit (-D LP_LIGHT_SLEEP_ENABLED=0 also works):
// the profile then keeps only WiFi/display/GPS off and 80 MHz, the loop never sleeps.
#ifndef LP_LIGHT_SLEEP_ENABLED
#define LP_LIGHT_SLEEP_ENABLED 1
#endif
#define LP_MIN_SLEEP_MS      20u          // shorter budgets are not worth the sleep entry/exit
#define LP_BOOT_HOLD_MS      180000u      // no sleep in the first 3 min: console access, first POS/HEY window
#define LP_CONSOLE_HOLD_MS   60000u       // stay awake 60 s after console activity (typed input is not lost)

// Everything lpCanSleep() looks at. One field per blocking condition; the glue documents the
// firmware variable behind each one.
struct LpState
{
    uint32_t nowMs;            // millis()
    bool     radioUp;          // bRadio: no radio, no DIO1 wake -> stay awake
    bool     txActive;         // tx_is_active: a transmission is on air
    bool     txIrqArmed;       // bEnableInterruptTransmit: TX started, TX-done IRQ not yet seen
    bool     txDonePending;    // transmittedFlag: TX-done IRQ seen, loop has not handled it
    bool     rxIrqDisarmed;    // !bEnableInterruptReceive: RX gated off (CAD, spectrum sweep, restart)
    bool     rxFlagPending;    // receiveFlag: DIO1 fired, packet not read yet
    bool     rxReading;        // is_receiving: a read/process is in flight
    bool     rxParked;         // rxParkCount() > 0: packets parked by the web wait, not drained yet
    bool     packetMidAir;     // preamble/header IRQ with a real signal: a packet is arriving
    bool     dio1High;         // DIO1 line already high: an IRQ the loop has not seen yet
    bool     txRingBusy;       // txRingDepth() > 0: relay/ACK/beacon pending or awaiting its retry
    bool     csmaGatePending;  // iReceiveTimeOutTime == 0 and no TX armed: TX gate runs next pass
    bool     serialInput;      // Serial.available() > 0
    bool     phoneConnected;   // BLE client connected
    bool     wifiOn;           // WiFi.getMode() != WIFI_OFF: --gateway on / --webserver on brought the link back
    bool     consoleSeen;      // console activity seen at least once (lastConsoleMs valid)
    uint32_t lastConsoleMs;    // millis() of the last console activity
    bool     bootHoldDone;     // latched once millis() reached LP_BOOT_HOLD_MS (lpBootHoldDone): no re-arm after the wrap
    bool     haveSlept;        // at least one light sleep ran (lastWakeMs valid)
    uint32_t lastWakeMs;       // millis() at the end of the last light sleep (awake window)
};

// true only when every blocking condition is clear, the awake window after the last sleep is over and the boot
// and console hold windows have passed.
static inline bool lpCanSleep(const LpState &s)
{
    if (!LP_LIGHT_SLEEP_ENABLED)   // bench fallback: profile without light sleep
        return false;
    if (!s.radioUp)
        return false;
    if (s.txActive || s.txIrqArmed || s.txDonePending)
        return false;
    if (s.rxIrqDisarmed || s.rxFlagPending || s.rxReading || s.rxParked)
        return false;
    if (s.packetMidAir || s.dio1High)
        return false;
    if (s.txRingBusy || s.csmaGatePending)
        return false;
    if (s.serialInput || s.phoneConnected)
        return false;
    if (s.wifiOn)   // WiFi came back at runtime (--gateway on, --webserver on): no sleep with the STA link up
        return false;
    if (!s.bootHoldDone && s.nowMs < LP_BOOT_HOLD_MS)   // one-shot: no re-arm after the 49-day millis() wrap
        return false;
    if (s.haveSlept && (uint32_t)(s.nowMs - s.lastWakeMs) < LP_AWAKE_WINDOW_MS)   // BLE: advertise between sleeps
        return false;
    if (s.consoleSeen && (uint32_t)(s.nowMs - s.lastConsoleMs) < LP_CONSOLE_HOLD_MS)
        return false;
    return true;
}

// One scheduled loop job: due at atMs (millis() clock) when armed.
struct LpDue
{
    bool     armed;
    uint32_t atMs;
};

// Sleep budget in ms: the time to the nearest armed job that is still ahead, at most capMs.
// Wrap-safe (signed distance on the 32-bit millis() clock). A job already due (distance <= 0) is
// skipped: the loop pass that just ran had its turn, and a job it held back (spacing, suppression)
// must not keep the node awake -- capMs bounds how late its next look comes. 0 = do not sleep
// (nearest job closer than LP_MIN_SLEEP_MS, or capMs below it).
static inline uint32_t lpSleepBudgetMs(uint32_t nowMs, const LpDue *due, size_t n, uint32_t capMs)
{
    uint32_t budget = capMs;
    for (size_t i = 0; i < n; i++)
    {
        if (!due[i].armed)
            continue;
        const int32_t ahead = (int32_t)(due[i].atMs - nowMs);
        if (ahead <= 0)
            continue;
        if ((uint32_t)ahead < budget)
            budget = (uint32_t)ahead;
    }
    return budget < LP_MIN_SLEEP_MS ? 0u : budget;
}

// The timed loop jobs that bound the sleep length, as the glue reads them from the firmware globals. All stamps are
// millis() values (32-bit, wrap-safe in lpSleepBudgetMs).
struct LpJobs
{
    uint32_t posTimerMs;       // posinfo_timer: last POS
    uint32_t posIntervalS;     // posinfo_interval (profile: lpEffectivePosIntervalS)
    uint32_t heyTimerMs;       // heyinfo_timer: last HEY
    uint32_t heyIntervalMs;    // trickle_interval_ms: current HEY trickle interval (extra_hey_time only delays it)
    uint32_t rxTimeoutStampMs; // iReceiveTimeOutTime: CSMA / RX restart stamp, 0 = no timeout pending
    uint32_t csmaTimeoutMs;    // csma_timeout
};

// Number of entries lpBuildDue() writes.
#define LP_DUE_COUNT 3u

// POS, HEY and the CSMA / RX-restart timeout as sleep-limiting jobs. POS and HEY are always armed; the CSMA job only
// while a timeout stamp is pending (stamp 0 = none).
static inline size_t lpBuildDue(const LpJobs &j, LpDue out[LP_DUE_COUNT])
{
    out[0] = { true, (uint32_t)(j.posTimerMs + j.posIntervalS * 1000UL) };
    out[1] = { true, (uint32_t)(j.heyTimerMs + j.heyIntervalMs) };
    out[2] = { j.rxTimeoutStampMs > 0, (uint32_t)(j.rxTimeoutStampMs + j.csmaTimeoutMs) };
    return LP_DUE_COUNT;
}

// Boot hold as a one-shot: true from the first time millis() reached LP_BOOT_HOLD_MS for the rest of the run, so the
// 49-day millis() wrap does not hold the node awake for another LP_BOOT_HOLD_MS.
static inline bool lpBootHoldDone(bool alreadyDone, uint32_t nowMs)
{
    return alreadyDone || nowMs >= LP_BOOT_HOLD_MS;
}

#if defined(BOARD_HELTEC_V3)
// Apply the profile once, after the settings are loaded and before setup() starts the network (lowpowerActive()).
void lowpowerRelaySetup(void);
// End of esp32loop(): light sleep up to the budget when lpCanSleep() allows it.
void lowpowerRelayLoopTail(void);
#endif

#endif
