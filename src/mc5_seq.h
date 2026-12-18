// MeshCom 5 send phase: the decisions of the sequence (campaign MC5-PIGGY-01, wave 2).
// Pure C++: no Arduino, no radio, no heap. The radio code asks, this file answers; host test: test/test_mc5_seq.
//
// Order: doTX() starts the MeshCom 4 frame and a copy is made (mc5SeqCopyReady). When the send-done interrupt is handled,
// mc5SeqTxDone() says: no copy, too late, or start the phase after `waitMs`. After the start, mc5SeqStartResult() takes the
// result of startTransmit, then mc5SeqStep() runs until sent, error or deadline. Every END_* action clears the phase.
#pragma once

#include <stdint.h>

#define MC5_LATE_MS         100u   // more than this after the send-done interrupt: no copy
#define MC5_DEADLINE_MS     2500u  // the phase never lasts longer than this
#define MC5_GAP_DEFAULT_MS  30u
#define MC5_GAP_MAX_MS      200u

enum Mc5SeqAct : uint8_t
{
    MC5S_NONE = 0,      // no copy: do the normal end
    MC5S_LATE,          // copy dropped, too late: count it, do the normal end
    MC5S_START,         // switch profile, wait waitMs, start the MeshCom 5 send
    MC5S_WAIT,          // phase running, nothing to do yet
    MC5S_END_SENT,      // send done: finish, idle profile, normal end
    MC5S_END_ERROR,     // start failed: same end, count an error
    MC5S_END_DEADLINE   // no send-done in time: same end, count an error
};

struct Mc5Seq
{
    uint16_t copyLen;   // 0 = no copy waiting
    bool     active;    // phase running
    uint32_t startMs;   // millis() when the phase began
};

static inline void mc5SeqInit(Mc5Seq &s) { s.copyLen = 0; s.active = false; s.startMs = 0; }

// A copy is ready (len > 0). A copy that was never used is replaced.
static inline void mc5SeqCopyReady(Mc5Seq &s, uint16_t len) { s.copyLen = len; }

// Watchdog or abort: forget copy and phase.
static inline void mc5SeqDrop(Mc5Seq &s) { s.copyLen = 0; s.active = false; }

// The send-done interrupt is handled. sinceIrqMs = now - interrupt stamp. On START *waitMs is the rest of the guard gap.
static inline Mc5SeqAct mc5SeqTxDone(Mc5Seq &s, uint32_t nowMs, uint32_t sinceIrqMs, uint32_t gapMs, uint32_t *waitMs)
{
    *waitMs = 0;
    if(s.active)                    // a phase is running: not a normal send end
        return MC5S_WAIT;
    if(s.copyLen == 0)
        return MC5S_NONE;
    if(sinceIrqMs > MC5_LATE_MS)
    {
        s.copyLen = 0;
        return MC5S_LATE;
    }
    if(gapMs > MC5_GAP_MAX_MS)
        gapMs = MC5_GAP_MAX_MS;
    *waitMs = gapMs > sinceIrqMs ? gapMs - sinceIrqMs : 0;
    s.active = true;
    s.startMs = nowMs;
    return MC5S_START;
}

// Result of startTransmit of the MeshCom 5 frame (ok = no error). The copy is used up either way.
static inline Mc5SeqAct mc5SeqStartResult(Mc5Seq &s, bool ok)
{
    s.copyLen = 0;
    if(ok)
        return MC5S_WAIT;
    s.active = false;
    return MC5S_END_ERROR;
}

// One call per loop pass while the phase is active. sentFlag: the send-done flag of the MeshCom 5 frame.
static inline Mc5SeqAct mc5SeqStep(Mc5Seq &s, uint32_t nowMs, bool sentFlag)
{
    if(!s.active)
        return MC5S_NONE;
    if(sentFlag)
    {
        s.active = false;
        return MC5S_END_SENT;
    }
    if((uint32_t)(nowMs - s.startMs) >= MC5_DEADLINE_MS)
    {
        s.active = false;
        return MC5S_END_DEADLINE;
    }
    return MC5S_WAIT;
}

// ---- nRF52 (RAK4631): the interrupt side of the phase (wave 3) --------------------------------------------------------
// OnTxDone/OnTxTimeout run in the radio task and may not touch the SPI bus (Ethernet may own it). They only move this state;
// the loop does the profile switch and the send (mc5SeqTxDone/StartResult/Step above). Writers: IDLE and MC4_AIR..: the loop
// (doTX hook, phase end); TXDONE4, MC5_DONE, MC5_FAIL: the interrupt side. The state byte is written last.
#define MC5_SF_MIN          8u     // the MeshCom 5 profile is SF minus 1: below SF8 it would be SF6 or lower (no explicit header)
#define MC5_NRF_TX_TIMEOUT_MS (MC5_DEADLINE_MS - 500u)   // chip send timeout of the copy: fires before the phase deadline

enum Mc5NrfState : uint8_t
{
    MC5N_IDLE = 0,      // nothing running (also: a MeshCom 4 frame of a kind that gets no copy)
    MC5N_MC4_AIR,       // MeshCom 4 frame on air, send-done not yet seen
    MC5N_TXDONE4,       // MeshCom 4 send-done seen: the loop decides (no copy, late, or start the phase)
    MC5N_MC5_AIR,       // MeshCom 5 frame on air (the loop set this before the send call)
    MC5N_MC5_DONE,      // MeshCom 5 send-done seen: the loop ends the phase
    MC5N_MC5_FAIL       // MeshCom 5 send timeout seen: the loop ends the phase
};

enum Mc5NrfConv : uint8_t { MC5C_PENDING = 0, MC5C_READY, MC5C_NONE };   // conversion result of the MeshCom 4 frame

// Everything from the first loop decision on belongs to the phase: no receive restart, no TX step, no profile change by others.
static inline bool mc5NrfInPhase(uint8_t s) { return s >= MC5N_TXDONE4; }

// MeshCom 5 profile spreading factor for a node SF; 0 = refused.
static inline uint8_t mc5SfFor5(int nodeSf) { return nodeSf >= (int)MC5_SF_MIN && nodeSf <= 12 ? (uint8_t)(nodeSf - 1) : 0; }

// Send-done interrupt. *defer true = the interrupt does nothing more (the loop finishes); false = the normal end runs now.
// A MeshCom 4 frame with no copy (switch off or not convertible) ends at once, as without MeshCom 5.
static inline uint8_t mc5NrfTxDone(uint8_t s, bool copies, uint8_t conv, bool *defer)
{
    *defer = true;
    switch(s)
    {
    case MC5N_MC4_AIR:
        if(!copies || conv == MC5C_NONE)
        {
            *defer = false;
            return MC5N_IDLE;
        }
        return MC5N_TXDONE4;
    case MC5N_MC5_AIR:
        return MC5N_MC5_DONE;
    case MC5N_IDLE:
        *defer = false;
        return MC5N_IDLE;
    default:            // a send-done in a phase state it does not belong to: nothing to do
        return s;
    }
}

// Send-timeout interrupt. A MeshCom 4 timeout ends normally and drops the copy; a MeshCom 5 timeout ends the phase in the loop.
static inline uint8_t mc5NrfTxTimeout(uint8_t s, bool *defer)
{
    *defer = true;
    switch(s)
    {
    case MC5N_MC4_AIR:
        *defer = false;
        return MC5N_IDLE;
    case MC5N_MC5_AIR:
        return MC5N_MC5_FAIL;
    case MC5N_IDLE:
        *defer = false;
        return MC5N_IDLE;
    default:
        return s;
    }
}

// ---- Listening for 5: the channel check before a send (campaign MC5-PIGGY-01, bench finding 2026-12-18) -----------------
// A node that listens for 5 sits in the MeshCom 5 profile and does not hear the MeshCom 4 frames. Bench: 6 of 72 copies missed, always
// the same way: the node entered the send gate while a MeshCom 4 frame (or its copy) was on air, its MeshCom 4 scan said busy, the
// double-check scan fell into the gap or onto the copy and said free ("false positive"), and the node sent over the copy.
//
// Rule (only while listening for 5; listening for 4 keeps the old scan with its double-check):
//  1. Scan MeshCom 4 first, then MeshCom 5, then send in MeshCom 4. One scan per profile.
//  2. A detection in either scan is BUSY at once: back off as before (attempt count and ladder unchanged) and receive in the
//     MeshCom 5 profile. No double-check scan.
//  3. The MeshCom 5 scan is the last one before the send.
// Why no double-check: a MeshCom 4 frame on air is followed by its copy about 30 ms after its end. A second MeshCom 4 scan after a
// busy first one finds the channel free exactly when the frame has ended, which is when the copy is about to start: "free" would
// mean "the copy follows now", the worst moment to send. A real false alarm costs one back-off instead (3 s ladder, then the 100 ms
// rapid mode of CSMA_MAX_ATTEMPTS), the same as any busy channel; nothing forces a send, nothing is added to the attempt limit.
// Why MeshCom 5 last: if the MeshCom 4 scan finds the channel free and a frame ended just before it, the copy starts about 30 ms after
// that end, i.e. no later than the end of a MeshCom 4 scan of 4 symbols (>= 32.8 ms at SF11 / BW250, mc5ScanCoversGap), and the MeshCom 5
// scan that follows sees the copy's preamble (12.25 symbols = 50 ms at SF10 / BW250). With the scans the other way round the long
// MeshCom 4 scan would sit between the MeshCom 5 look and the send, blind to the copy (host model in test_mc5_seq: a send over the
// copy on 0.3 percent of the gate times with this order, 11 percent the other way, 45 percent with the old double-check).
// MeshCom 5 busy: the node goes to receive at once; the copy is on air and its preamble, or most of it, is still to come.
#define MC5_SCAN_FIRST      4u     // profile of the first scan (the numbers are the profile numbers of g_mc5NrfProfile)
#define MC5_SCAN_LAST       5u
#define MC5_CAD_SYMBOLS     4u     // both libraries: CAD over 4 symbols

enum Mc5ScanNext : uint8_t
{
    MC5SN_SCAN_5 = 0,   // MeshCom 4 scan free: switch to MeshCom 5 and scan
    MC5SN_SEND,         // MeshCom 5 scan free: the channel is free in both, switch to MeshCom 4 and send
    MC5SN_BUSY          // detection: back-off path, receive in the MeshCom 5 profile
};

// A scan in profile `prof` (4 or 5) just ended. busy: anything but "channel free" (a scan error counts as busy, as before).
static inline uint8_t mc5ScanNext(uint8_t prof, bool busy)
{
    if(busy)
        return MC5SN_BUSY;
    return prof == MC5_SCAN_FIRST ? MC5SN_SCAN_5 : MC5SN_SEND;
}

// Symbol time in microseconds (BW in Hz).
static inline uint32_t mc5SymbolUs(uint8_t sf, uint32_t bwHz)
{
    return bwHz == 0 ? 0u : (uint32_t)(((uint64_t)(1u << sf) * 1000000u) / bwHz);
}

// The MeshCom 4 scan (4 symbols at the node SF) is at least as long as the guard gap between the frame and its copy: only then a MeshCom
// 4 scan that is free means the copy has begun when the MeshCom 5 scan starts. false = narrow settings (e.g. SF9 / BW250: 8 ms): the
// MeshCom 5 scan can still fall into the gap.
static inline bool mc5ScanCoversGap(uint8_t sf4, uint32_t bwHz, uint32_t gapMs)
{
    return (uint64_t)MC5_CAD_SYMBOLS * mc5SymbolUs(sf4, bwHz) >= (uint64_t)gapMs * 1000u;
}

// Time the two scans take, microseconds, without the chip overhead and the profile switches (4 symbols each; MeshCom 5 is SF minus 1).
static inline uint32_t mc5ScanBothUs(uint8_t sf4, uint32_t bwHz)
{
    return MC5_CAD_SYMBOLS * (mc5SymbolUs(sf4, bwHz) + mc5SymbolUs((uint8_t)(sf4 - 1u), bwHz));
}

// SX126x CAD detection peak. Datasheet recommendation (DS.SX1261-2 rev 1.1, as RadioLib 7.6.0 implements it: SX126x_commands.cpp:75,
// spreading factor + 13): SF10 23, SF11 24, SF12 25. The RAK4631 sets one value for all (RADIOLIB_SX126X_DETPEAK, 25), which at the
// MeshCom 5 SF (10 for the default SF11) is two steps too deaf. The MeshCom 5 scan uses the recommendation, never above the configured
// value; the MeshCom 4 scan keeps the configured value (listening for 4 unchanged).
static inline uint8_t mc5CadDetPeak(uint8_t sf, uint8_t cfgPeak)
{
    const uint8_t rec = (uint8_t)(sf + 13u);
    return rec < cfgPeak ? rec : cfgPeak;
}

#if defined(MC5_NRF) && MC5_NRF
// RAK4631 (nrf52_radio.cpp): put the chip into the profile of the next scan (4 or 5) with its CAD parameters. Not in a phase.
void mc5NrfScanProfile(uint8_t prof);
#endif
