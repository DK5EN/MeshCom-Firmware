// MeshCom 5 on the radio: state, counters, copy buffer, log lines (campaign MC5-PIGGY-01, waves 2 and 3).
// Build flag MC5_ENABLED (default 0, local bench builds: -DMC5_ENABLED=1). MC5_RADIO is 1 on RadioLib ESP32 boards
// (the ESP32 branch of lora_setchip_new, without the T-ETH-Elite, whose channel scan hangs) and on the RAK4631 (MC5_NRF,
// SX126x-Arduino; not T114, T-Echo, faketec). Elsewhere every call below is an inline no-op, so the release images do not change.
// The radio part of the phase lives in esp32/esp32_main.cpp (ESP32, it owns `radio`) and nrf52/nrf52_radio.cpp (RAK4631).
//
// Log lines of the MeshCom 5 profile (prefix [MC5]; fields after the tag are plain, "key;value" pairs where named):
//   [MC5];rx;more;<call>;<no>=<value>;...   MC5-FORMAT-01: the further values of a received position frame (Mc5Frame::extra), one
//                                            line, only if there are any; <no> 1..63 as in docs/architecture/13-mc5-frame-format.md,
//                                            <value> the signed integer on the air (units in that table); unknown numbers included.
//                                            Own position copies carry values 1, 2, 7, 8, 9, 10 (src/mc5_extra.h) when the sensor delivers.
#pragma once

#include <stddef.h>
#include <stdint.h>

#ifndef MC5_ENABLED
#define MC5_ENABLED 0
#endif

// BOARD_RAK4630 is inherited by the T114, T-Echo and faketec envs: the board macros exclude them.
#if MC5_ENABLED && defined(NRF52_SERIES) && defined(BOARD_RAK4630) && !defined(BOARD_HELTEC_T114) && !defined(BOARD_T_ECHO) && \
    !defined(BOARD_FAKETEC_V4)
#define MC5_NRF 1
#else
#define MC5_NRF 0
#endif

#if MC5_NRF || (MC5_ENABLED && defined(ESP32) && !defined(BOARD_T5_EPAPER) && !defined(EXTERNAL_RADIO) && !defined(BOARD_T_ETH_ELITE))
#define MC5_RADIO 1
#else
#define MC5_RADIO 0
#endif

#if MC5_RADIO

#include <Arduino.h>
#include "mc4_from_mc5.h"
#include "mc5_from_mc4.h"
#include "mc5_seq.h"

#define MC5_COPY_MAX 255
#define MC5_RX_KEEP  8
#define MC5_SYNC_DEFAULT 0x56   // both digits 0 to 7: sent identically by SX126x and SX127x (docs/syncword-onair-20261121.md)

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
    uint8_t  sync = MC5_SYNC_DEFAULT;        // sync word of the MeshCom 5 profile; --mc5sync for the bench comparison
    uint16_t gap = MC5_GAP_DEFAULT_MS;       // guard gap in ms, counted from the send-done interrupt
    Mc5Seq   seq = { 0, false, 0 };
    uint32_t copyId = 0;                     // message id of the waiting copy
    uint16_t len4 = 0, len5 = 0;             // lengths of the MeshCom 4 frame and of its copy
    uint32_t sent = 0, late = 0, errors = 0, deadline = 0, rxOk = 0, rxBad = 0;
    uint32_t skip[MC5_SKIP_COUNT] = {};
    uint32_t rx4 = 0, rxExt = 0, relayUnknown = 0, hnDropped = 0;   // wave 5: handed on, types 16..31, relays and HN entries left out
    uint32_t rxTargeted = 0;                 // targeted frames (MC5-ROUTE-01 decides them later): counted, not handed on
    uint8_t  rxGap = 0;                      // MC4_GAP_* of the frame the last mc5OnRx() handed on (0 when it handed on none)
    uint32_t drop4[MC4_DROP_COUNT] = {};     // MeshCom 5 frames with no MeshCom 4 form, per reason
    uint8_t  rxHead = 0;                     // next slot to write
    uint8_t  rxCount = 0;                    // 0..MC5_RX_KEEP
    Mc5RxEntry rx[MC5_RX_KEEP] = {};
    uint8_t  copy[MC5_COPY_MAX] = {};
};

extern Mc5State g_mc5;
extern volatile uint32_t g_mc5IrqMs;   // millis() at the last send-done interrupt

static inline bool mc5Listen5(void)      { return g_mc5.listen == 5; }
static inline uint8_t mc5RxGap(void)     { return g_mc5.rxGap; }
static inline void mc5StampSendIrq(void) { g_mc5IrqMs = (uint32_t)millis(); }   // ISR safe

#if MC5_NRF
// RAK4631 (wave 3). Shared between the radio task (OnTxDone, OnTxTimeout, OnRxDone) and the loop: single bytes, written in the
// order data first, state last.
extern volatile uint8_t g_mc5NrfState;     // Mc5NrfState (mc5_seq.h)
extern volatile uint8_t g_mc5NrfConv;      // Mc5NrfConv: conversion result of the MeshCom 4 frame on air
extern volatile uint8_t g_mc5NrfProfile;   // what the chip is set to: 4, 5, or 0 = not ours (LoRa APRS profile): never switch from 0
extern volatile bool    g_mc5NrfDirty;     // a radio command came during a send: the loop applies the settings when it is over

static inline bool mc5PhaseActive(void)  { return mc5NrfInPhase(g_mc5NrfState); }

// doTX(), RAK branch, before Radio.Send of a normal frame: arms the phase state and makes sure the chip is in the MeshCom 4 profile.
void mc5NrfMc4Sending(const uint8_t *frame, size_t len);
// Radio task: send-done / send-timeout. true = the interrupt did all (the loop ends the send); false = run the normal end now.
bool mc5NrfOnTxDone(void);
bool mc5NrfOnTxTimeout(void);
// Loop, right after doTX() started a frame: convert it into the copy buffer while it is on air.
void mc5NrfConvert(void);
// Loop, top of nrf52LoraTxStep(): runs the phase. true = the phase owns this pass, the caller returns.
bool mc5NrfService(void);
// Before a channel scan: the scan and the send that may follow are MeshCom 4, also when the node listens for 5.
void mc5NrfEnterMc4(void);
// startRadioReceive(): a radio command waiting, an idle profile to restore. true = do not start the receive now (phase running).
bool mc5NrfReceiveGuard(void);
#else
static inline bool mc5PhaseActive(void)  { return g_mc5.seq.active; }
#endif

// doTX(), normal branch, after startTransmit succeeded: convert the frame into g_mc5.copy while the radio sends.
void mc5OnMc4TxStarted(const uint8_t *mc4, size_t len);
// Log lines (Serial.printf, also on the network console). wait = ms from the send-done interrupt to the start.
void mc5LogTx(uint32_t wait);
void mc5LogSkip(const char *why);
// OnRxDone() while listening for 5: decode, count, keep, log, rebuild the MeshCom 4 frame (wave 5). true: *mc4 / *mc4Len hold it, the
// caller goes on with it as if it had been received in MeshCom 4. false: nothing to hand on (damaged, types 16..31, no MeshCom 4
// form, targeted), the caller ends OnRxDone(). *mc4 points to one static buffer, valid until the next call. After a true result
// mc5RxGap() says what the rebuilt path may not be used for (MC4_GAP_*: a relay hash this node could not resolve left it shorter than
// the real one): no "heard directly" or "who heard whom" from it. A MeshCom 4 frame has gap 0.
bool mc5OnRx(const uint8_t *payload, size_t size, int rssi, int snr, uint8_t **mc4, uint16_t *mc4Len);
// --mc5: state and counters.
void mc5PrintState(void);

#else

static inline bool mc5Listen5(void)      { return false; }
static inline uint8_t mc5RxGap(void)     { return 0; }
static inline bool mc5PhaseActive(void)  { return false; }
static inline void mc5StampSendIrq(void) {}
static inline void mc5OnMc4TxStarted(const uint8_t *, size_t) {}
static inline bool mc5OnRx(const uint8_t *, size_t, int, int, uint8_t **, uint16_t *) { return false; }

#endif
