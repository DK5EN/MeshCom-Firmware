// MeshCom 5 on the radio: state, counters, copy buffer, log lines (campaign MC5-PIGGY-01, waves 2 and 3).
// Build flag MC5_ENABLED (firmware builds: 1, tools/mc_build_defines.py; host tests: per env). MC5_RADIO is 1 on RadioLib ESP32 boards
// (the ESP32 branch of lora_setchip_new, without the T-ETH-Elite, whose channel scan hangs) and on the nRF52 boards (MC5_NRF,
// SX126x-Arduino; run on the RAK4631, T114, T-Echo and faketec only built). Elsewhere every call below is an inline no-op.
// The radio part of the phase lives in esp32/esp32_main.cpp (ESP32, it owns `radio`) and nrf52/nrf52_radio.cpp (RAK4631).
//
// Log lines of the MeshCom 5 profile (prefix [MC5]; fields after the tag are plain, "key;value" pairs where named):
//   [MC5];app;tx;len;<n>;air;<ms>;hex;<frame>   MC5-APP-01: an own frame of types 16 to 31 goes out (no MeshCom 4 twin, mc5_app.h).
//   [MC5];app;end;sent|error|deadline;...        its end; [MC5];app;return;<why> a frame given back unsent (guards, busy channel).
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

// BOARD_RAK4630 is inherited by the T114, T-Echo and faketec envs: same radio driver, same code.
#if MC5_ENABLED && defined(NRF52_SERIES) && defined(BOARD_RAK4630)
#define MC5_NRF 1
#else
#define MC5_NRF 0
#endif

#if MC5_NRF || (MC5_ENABLED && defined(ESP32) && !defined(BOARD_T5_EPAPER) && !defined(EXTERNAL_RADIO) && !defined(BOARD_T_ETH_ELITE))
#define MC5_RADIO 1
#else
#define MC5_RADIO 0
#endif

#include "mc5_build.h"
#if MC5_RADIO && MC5_APP_PHONE
#define MC5_PHONE 1   // 0x4D frames of the phone app, own transfers
#else
#define MC5_PHONE 0
#endif

#if MC5_RADIO

#include <Arduino.h>
#include "mc4_from_mc5.h"
#include "mc5_from_mc4.h"
#include "mc5_route.h"
#include "mc5_seq.h"
#include "mc5_app.h"      // MC5-APP-01 wave 3: the own frames of types 16 to 31 (queue in the core, the radio sends them)

#define MC5_COPY_MAX 255
#define MC5_RX_KEEP  8
#define MC5_IGNORE_MAX 3
#define MC5_SYNC_DEFAULT 0x67   // operator 2026-12-19: farthest from 0x12, 0x34 and 0x2B; both digits 0 to 7: sent identically by SX126x and SX127x (docs/syncword-onair-20261121.md)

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
    Mc5Seq   seq = { 0, false, 0, MC5_DEADLINE_MS };
    uint32_t copyId = 0;                     // message id of the waiting copy
    uint16_t len4 = 0, len5 = 0;             // lengths of the MeshCom 4 frame and of its copy
    uint32_t sent = 0, late = 0, errors = 0, deadline = 0, rxOk = 0, rxBad = 0;
    uint32_t skip[MC5_SKIP_COUNT] = {};
    uint32_t rx4 = 0, rxExt = 0, relayUnknown = 0, hnDropped = 0;   // wave 5: handed on, types 16..31, relays and HN entries left out
    uint32_t rxTargeted = 0;                 // targeted frames (MC5-ROUTE-01 decides them later): counted, not handed on
    uint8_t  rxGap = 0;                      // MC4_GAP_* of the frame the last mc5OnRx() handed on (0 when it handed on none)
    // MC5-ROUTE-01 (mc5_route.h): personal messages over a learned path
    bool     route = true;                   // --mc5route: own messages and ACKs go targeted; forwarding and learning are always on
    uint8_t  rxRoute = MC5_RR_NORMAL;        // Mc5RouteVerdict of the frame the last mc5OnRx() handed on
    bool     rxMyTurn = false;               // that frame is targeted and names this node as the next relay
    bool     rxCarry = false;                // that frame left an entry or a "forwarded" mark: mc5RouteRxEnd() takes it back if nothing goes out
    uint32_t rxId = 0;                       // its message id
    bool     copyRouted = false;             // the waiting copy went through mc5RouteOnCopy(): not sent = mc5RouteDropped()
    uint16_t ignore[MC5_IGNORE_MAX] = {};    // bench: hashes of stations whose transmissions this node does not hear (--mc5ignore)
    uint8_t  ignoreCount = 0;
    uint32_t ignored = 0;
    uint32_t drop4[MC4_DROP_COUNT] = {};     // MeshCom 5 frames with no MeshCom 4 form, per reason
    uint8_t  rxHead = 0;                     // next slot to write
    uint8_t  rxCount = 0;                    // 0..MC5_RX_KEEP
    Mc5RxEntry rx[MC5_RX_KEEP] = {};
    // MC5-APP-01 wave 3: own frames of types 16 to 31 (mc5_app.h). The frame being sent lives in copy[]: a copy phase and an own
    // send never run together (the gate, mc5AppGate), so the buffer is free.
    Mc5AppSend app = { false, 0, 0 };        // own send running; ESP32: this is the state, RAK4631: g_mc5NrfState is (MC5N_APP_*)
    uint16_t appLen = 0;                     // length of the frame in copy[]
    uint8_t  appBusy = 0;                    // busy scans in a row for the waiting own frame
    Mc5AppHold appHold = { 0, 0, 0, false }; // the hold of ours, drawn at the last event (mc5AppWaitNow)
    uint32_t appRng = 0;                     // its generator (mc5AppRand)
    volatile bool listenNotify = false;      // listen went back to 4 on its own (SF too low): the loop calls mc5AppListenChanged()
    uint32_t appSent = 0, appErr = 0, appDeadline = 0, appBusyGiveUp = 0, appTxOff = 0;
    uint8_t  copy[MC5_COPY_MAX] = {};
};

extern Mc5State g_mc5;
extern volatile uint32_t g_mc5IrqMs;   // millis() at the last send-done interrupt

static inline bool mc5Listen5(void)      { return g_mc5.listen == 5; }
static inline uint8_t mc5RxGap(void)     { return g_mc5.rxGap; }
static inline uint8_t mc5RxRoute(void)   { return g_mc5.rxRoute; }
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
// MC5-APP-01 wave 3, loop task: the channel scan of an own frame came back free (the chip is in the MeshCom 5 profile): take the frame
// (mc5AppTxTake) and start it. The chip timeout is the airtime plus margin. true = on air, state MC5N_APP_AIR, tx_is_active set; the
// send-done / timeout interrupt (radio task) moves the state, mc5NrfService() ends it. false = nothing was sent, the caller restores the receive.
bool mc5NrfAppSend(void);
#else
static inline bool mc5PhaseActive(void)  { return g_mc5.seq.active || g_mc5.app.active; }   // the own send owns the chip as the phase does
#endif

// doTX(), normal branch, after startTransmit succeeded: convert the frame into g_mc5.copy while the radio sends.
void mc5OnMc4TxStarted(const uint8_t *mc4, size_t len);
// Log lines (Serial.printf, also on the network console). wait = ms from the send-done interrupt to the start.
void mc5LogTx(uint32_t wait);
void mc5LogSkip(const char *why);
// OnRxDone() while listening for 5: decode, count, keep, log, rebuild the MeshCom 4 frame (wave 5). true: *mc4 / *mc4Len hold it, the
// caller goes on with it as if it had been received in MeshCom 4. false: nothing to hand on (damaged, types 16..31, no MeshCom 4
// form), the caller ends OnRxDone(). *mc4 points to one static buffer, valid until the next call. After a true result
// mc5RxGap() says what the rebuilt path may not be used for (MC4_GAP_*: a relay hash this node could not resolve left it shorter than
// the real one): no "heard directly" or "who heard whom" from it. A MeshCom 4 frame has gap 0.
bool mc5OnRx(const uint8_t *payload, size_t size, int rssi, int snr, uint8_t **mc4, uint16_t *mc4Len);
void mc5RouteBoot();                        // once at boot: clears the paths (on the classic ESP32 they sit in memory that survives deep sleep)
// OnRxDone() after a frame mc5OnRx() handed on: relayed = it went into the send queue. If not, the route state forgets it, so that a later
// targeted copy can still be this node's turn.
void mc5RouteRxEnd(bool relayed);
// A queued relay was cancelled (neighbour rules): as above, by message id.
void mc5RouteCancelled(uint32_t id);
// Bench: do not hear these stations (up to MC5_IGNORE_MAX callsigns, comma separated; "off" = none), judged by who transmitted the frame,
// not by who wrote it. Only while listening for 5. False: not understood, nothing changed.
bool mc5IgnoreSet(const char *list);
// --mc5: state and counters.
void mc5PrintState(void);

// ---- MC5-APP-01 wave 3: own frames of types 16 to 31 that have no MeshCom 4 twin (src/mc5_app.h) ------------------------------
// Received: mc5OnRx() hands the raw frame to mc5AppRadioIn() (a copy, may run in the radio task). Sent: only while the node listens for 5,
// so the chip is already in the profile; no profile switch, no copy phase, not through the MeshCom 4 ring and not through doTX().
// The TX gate of each platform (loraTxStep, nrf52LoraTxStep) asks mc5AppGateNow() once per pass, scans in the MeshCom 5 profile,
// takes the frame (mc5AppTxTake), sends it, and ends it with mc5AppTxEnded(). Sequence per platform: see the comments there.
// Tasks, RAK4631: radio task = OnRxDone -> mc5OnRx -> mc5AppRadioIn (a copy, nothing else) and OnTxDone / OnTxTimeout -> mc5NrfOnTxDone /
// mc5NrfOnTxTimeout (they only move the state byte: the stamp g_mc5IrqMs first, the state last, no SPI). Loop task = the rest: the gate
// (mc5AppGateNow, mc5AppTxPending/Take/Ended), mc5NrfAppSend, mc5NrfService (ends the send), g_mc5.app, the counters. ESP32: all in the loop task.
// The airtime of a frame of that length in the MeshCom 5 profile (from its SF, bandwidth, CR 4/5 and preamble 8, not from the chip).
uint32_t mc5AirMs(size_t frameLen);
// Transmit guards of doTX() (airgap, registration, expiry, unconfigured call), lora_functions.cpp.
bool mc5TxGuardsOpen(void);
// listen 5 and an own frame waits: the caller then reads its reception state for mc5AppGateNow().
bool mc5AppWants(void);
// The wait of the CSMA gate counted from `anchor` (iReceiveTimeOutTime): the hold of ours (mc5_seq.h, mc5AppWaitMs) when only one of ours waits,
// else csma_timeout unchanged. Both platforms ask it where they compare the elapsed time with csma_timeout.
unsigned long mc5AppWaitNow(unsigned long anchor, bool rxSeen);   // rxSeen: a reception runs or was seen since the anchor: the wait is csma_timeout
// May an own frame go now? Reads the ring (getNextTxSlot) and the guards; rxBusy from the caller.
Mc5AppGate mc5AppGateNow(bool rxBusy);
// Take the waiting frame and give it back unsent (mc5AppTxEnded(false)): guards closed, or the channel busy too long.
void mc5AppReturn(const char *why);
// The transmit guards are closed and a frame waits: count it and give it back (it is dropped after three returns).
void mc5AppTxOff(void);
// A scan came back busy (true: given up, frame returned) or free.
bool mc5AppScanBusy(void);
void mc5AppScanFree(void);
// Loop, once per pass after mc5AppStep(): a listen mode that went back to 4 by itself (lora_setchip_meshcom) is told to the core.
void mc5AppRadioTick(void);
// Log one own frame at the send start (same style as mc5LogTx).
void mc5LogAppTx(size_t len, uint32_t airMs);

#else

static inline bool mc5Listen5(void)      { return false; }
static inline uint8_t mc5RxGap(void)     { return 0; }
static inline bool mc5PhaseActive(void)  { return false; }
static inline void mc5StampSendIrq(void) {}
static inline void mc5OnMc4TxStarted(const uint8_t *, size_t) {}
static inline bool mc5OnRx(const uint8_t *, size_t, int, int, uint8_t **, uint16_t *) { return false; }

#endif
