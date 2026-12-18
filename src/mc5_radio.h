// MeshCom 5 on the radio: state, counters, copy buffer, log lines (campaign MC5-PIGGY-01, wave 2).
// Build flag MC5_ENABLED (default 0, local bench builds: -DMC5_ENABLED=1). MC5_RADIO is 1 only on RadioLib ESP32 boards
// (the ESP32 branch of lora_setchip_new, without the T-ETH-Elite, whose channel scan hangs). Elsewhere every call below is an inline no-op, so nRF52 and
// the release images do not change. The radio part of the phase lives in esp32/esp32_main.cpp (it owns `radio`).
#pragma once

#include <stddef.h>
#include <stdint.h>

#ifndef MC5_ENABLED
#define MC5_ENABLED 0
#endif

#if MC5_ENABLED && defined(ESP32) && !defined(BOARD_T5_EPAPER) && !defined(EXTERNAL_RADIO) && !defined(BOARD_T_ETH_ELITE)
#define MC5_RADIO 1
#else
#define MC5_RADIO 0
#endif

#if MC5_RADIO

#include <Arduino.h>
#include "mc5_from_mc4.h"
#include "mc5_seq.h"

#define MC5_COPY_MAX 255
#define MC5_RX_KEEP  8

struct Mc5RxEntry
{
    uint32_t ms;
    uint32_t id;
    uint16_t len;
    int16_t  rssi;
    int8_t   snr;
    uint8_t  type;
    uint8_t  ssid;
    char     call[10];
};

struct Mc5State
{
    int      listen = 4;                     // 4 or 5: the idle profile (int: the web setup table points at it)
    bool     copies = true;                  // send a MeshCom 5 copy after every MeshCom 4 frame
    uint16_t gap = MC5_GAP_DEFAULT_MS;       // guard gap in ms, counted from the send-done interrupt
    Mc5Seq   seq = { 0, false, 0 };
    uint32_t copyId = 0;                     // message id of the waiting copy
    uint16_t len4 = 0, len5 = 0;             // lengths of the MeshCom 4 frame and of its copy
    uint32_t sent = 0, late = 0, errors = 0, deadline = 0, rxOk = 0, rxBad = 0;
    uint32_t skip[MC5_SKIP_COUNT] = {};
    uint8_t  rxHead = 0;                     // next slot to write
    uint8_t  rxCount = 0;                    // 0..MC5_RX_KEEP
    Mc5RxEntry rx[MC5_RX_KEEP] = {};
    uint8_t  copy[MC5_COPY_MAX] = {};
};

extern Mc5State g_mc5;
extern volatile uint32_t g_mc5IrqMs;   // millis() at the last send-done interrupt

static inline bool mc5Listen5(void)      { return g_mc5.listen == 5; }
static inline bool mc5PhaseActive(void)  { return g_mc5.seq.active; }
static inline void mc5StampSendIrq(void) { g_mc5IrqMs = (uint32_t)millis(); }   // ISR safe

// doTX(), normal branch, after startTransmit succeeded: convert the frame into g_mc5.copy while the radio sends.
void mc5OnMc4TxStarted(const uint8_t *mc4, size_t len);
// Log lines (Serial.printf, also on the network console). wait = ms from the send-done interrupt to the start.
void mc5LogTx(uint32_t wait);
void mc5LogSkip(const char *why);
// OnRxDone() while listening for 5: decode, count, keep, log.
void mc5OnRx(const uint8_t *payload, size_t size, int rssi, int snr);
// --mc5: state and counters.
void mc5PrintState(void);

#else

static inline bool mc5Listen5(void)      { return false; }
static inline bool mc5PhaseActive(void)  { return false; }
static inline void mc5StampSendIrq(void) {}
static inline void mc5OnMc4TxStarted(const uint8_t *, size_t) {}
static inline void mc5OnRx(const uint8_t *, size_t, int, int) {}

#endif
