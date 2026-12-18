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
