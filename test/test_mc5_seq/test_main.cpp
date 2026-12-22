// Host test for src/mc5_seq.h (MC5-PIGGY-01 wave 2): the decisions of the MeshCom 5 send phase.
//
//   pio test -e native_mc5_seq

#include <unity.h>

#include <stdint.h>
#include <string>

#include <mc5_seq.h>
#include "../support/repo_file.h"
#include "../support/command_source.h"

void setUp(void) {}
void tearDown(void) {}

static Mc5Seq fresh(void)
{
    Mc5Seq s;
    mc5SeqInit(s);
    return s;
}

// copy ready, send done 5 ms ago, gap 30: start after 25 ms, started ok, sent
void test_normal(void)
{
    Mc5Seq s = fresh();
    uint32_t w = 99;
    mc5SeqCopyReady(s, 35);
    TEST_ASSERT_EQUAL(MC5S_START, mc5SeqTxDone(s, 1000, 5, 30, &w));
    TEST_ASSERT_EQUAL_UINT32(25, w);
    TEST_ASSERT_TRUE(s.active);
    TEST_ASSERT_EQUAL(MC5S_WAIT, mc5SeqStartResult(s, true));
    TEST_ASSERT_EQUAL_UINT16(0, s.copyLen);
    TEST_ASSERT_EQUAL(MC5S_WAIT, mc5SeqStep(s, 1100, false));
    TEST_ASSERT_EQUAL(MC5S_END_SENT, mc5SeqStep(s, 1300, true));
    TEST_ASSERT_FALSE(s.active);
    TEST_ASSERT_EQUAL(MC5S_NONE, mc5SeqStep(s, 1301, true));
}

// gap already over: no wait; gap above the limit is cut
void test_gap_edges(void)
{
    Mc5Seq s = fresh();
    uint32_t w = 99;
    mc5SeqCopyReady(s, 10);
    TEST_ASSERT_EQUAL(MC5S_START, mc5SeqTxDone(s, 0, 40, 30, &w));
    TEST_ASSERT_EQUAL_UINT32(0, w);
    mc5SeqDrop(s);
    mc5SeqCopyReady(s, 10);
    TEST_ASSERT_EQUAL(MC5S_START, mc5SeqTxDone(s, 0, 0, 5000, &w));
    TEST_ASSERT_EQUAL_UINT32(MC5_GAP_MAX_MS, w);
    mc5SeqDrop(s);
    mc5SeqCopyReady(s, 10);
    TEST_ASSERT_EQUAL(MC5S_START, mc5SeqTxDone(s, 0, MC5_LATE_MS, 0, &w));   // exactly 100 ms is not late
    TEST_ASSERT_EQUAL_UINT32(0, w);
}

void test_no_copy(void)
{
    Mc5Seq s = fresh();
    uint32_t w = 99;
    TEST_ASSERT_EQUAL(MC5S_NONE, mc5SeqTxDone(s, 0, 1, 30, &w));
    TEST_ASSERT_EQUAL_UINT32(0, w);
    TEST_ASSERT_FALSE(s.active);
}

void test_late(void)
{
    Mc5Seq s = fresh();
    uint32_t w = 99;
    mc5SeqCopyReady(s, 35);
    TEST_ASSERT_EQUAL(MC5S_LATE, mc5SeqTxDone(s, 0, MC5_LATE_MS + 1, 30, &w));
    TEST_ASSERT_EQUAL_UINT16(0, s.copyLen);
    TEST_ASSERT_FALSE(s.active);
    TEST_ASSERT_EQUAL(MC5S_NONE, mc5SeqTxDone(s, 0, 1, 30, &w));   // the copy is gone
}

void test_start_error(void)
{
    Mc5Seq s = fresh();
    uint32_t w;
    mc5SeqCopyReady(s, 35);
    TEST_ASSERT_EQUAL(MC5S_START, mc5SeqTxDone(s, 0, 0, 30, &w));
    TEST_ASSERT_EQUAL(MC5S_END_ERROR, mc5SeqStartResult(s, false));
    TEST_ASSERT_FALSE(s.active);
    TEST_ASSERT_EQUAL_UINT16(0, s.copyLen);
    TEST_ASSERT_EQUAL(MC5S_NONE, mc5SeqStep(s, 10, false));
}

// the send-done flag never comes: deadline; also across the millis() wrap
void test_deadline(void)
{
    Mc5Seq s = fresh();
    uint32_t w;
    mc5SeqCopyReady(s, 35);
    TEST_ASSERT_EQUAL(MC5S_START, mc5SeqTxDone(s, 0xFFFFFF00u, 0, 30, &w));
    mc5SeqStartResult(s, true);
    TEST_ASSERT_EQUAL(MC5S_WAIT, mc5SeqStep(s, 0xFFFFFF00u + MC5_DEADLINE_MS - 1, false));
    TEST_ASSERT_EQUAL(MC5S_END_DEADLINE, mc5SeqStep(s, 0xFFFFFF00u + MC5_DEADLINE_MS, false));
    TEST_ASSERT_FALSE(s.active);
    TEST_ASSERT_EQUAL(MC5S_NONE, mc5SeqStep(s, 0xFFFFFF00u + MC5_DEADLINE_MS + 1, true));
}

// send-done flag and deadline in the same pass: sent wins
void test_sent_beats_deadline(void)
{
    Mc5Seq s = fresh();
    uint32_t w;
    mc5SeqCopyReady(s, 35);
    mc5SeqTxDone(s, 0, 0, 30, &w);
    mc5SeqStartResult(s, true);
    TEST_ASSERT_EQUAL(MC5S_END_SENT, mc5SeqStep(s, MC5_DEADLINE_MS + 50, true));
}

// a second send directly after: the next frame gets its own copy and phase; an unused copy is replaced
void test_second_send_after(void)
{
    Mc5Seq s = fresh();
    uint32_t w;
    mc5SeqCopyReady(s, 35);
    mc5SeqTxDone(s, 0, 0, 30, &w);
    mc5SeqStartResult(s, true);
    TEST_ASSERT_EQUAL(MC5S_END_SENT, mc5SeqStep(s, 300, true));
    mc5SeqCopyReady(s, 20);
    TEST_ASSERT_EQUAL(MC5S_START, mc5SeqTxDone(s, 400, 2, 30, &w));
    TEST_ASSERT_EQUAL_UINT32(28, w);
    TEST_ASSERT_EQUAL(MC5S_WAIT, mc5SeqStartResult(s, true));
    TEST_ASSERT_EQUAL(MC5S_END_SENT, mc5SeqStep(s, 600, true));

    mc5SeqCopyReady(s, 20);
    mc5SeqCopyReady(s, 21);   // never used, replaced
    TEST_ASSERT_EQUAL_UINT16(21, s.copyLen);
}

// a send-done while the phase runs is not a normal end; watchdog drop clears everything
void test_done_while_active_and_drop(void)
{
    Mc5Seq s = fresh();
    uint32_t w;
    mc5SeqCopyReady(s, 35);
    mc5SeqTxDone(s, 0, 0, 30, &w);
    mc5SeqCopyReady(s, 12);
    TEST_ASSERT_EQUAL(MC5S_WAIT, mc5SeqTxDone(s, 5, 0, 30, &w));
    TEST_ASSERT_TRUE(s.active);
    mc5SeqDrop(s);
    TEST_ASSERT_FALSE(s.active);
    TEST_ASSERT_EQUAL_UINT16(0, s.copyLen);
    TEST_ASSERT_EQUAL(MC5S_NONE, mc5SeqTxDone(s, 6, 0, 30, &w));
}

// ---- nRF52: interrupt side (wave 3) ----

void test_nrf_sf_for_5(void)
{
    TEST_ASSERT_EQUAL_UINT8(0, mc5SfFor5(5));
    TEST_ASSERT_EQUAL_UINT8(0, mc5SfFor5(7));
    TEST_ASSERT_EQUAL_UINT8(7, mc5SfFor5(8));
    TEST_ASSERT_EQUAL_UINT8(10, mc5SfFor5(11));
    TEST_ASSERT_EQUAL_UINT8(11, mc5SfFor5(12));
    TEST_ASSERT_EQUAL_UINT8(0, mc5SfFor5(13));
    TEST_ASSERT_EQUAL_UINT8(0, mc5SfFor5(-1));
}

void test_nrf_phase_states(void)
{
    TEST_ASSERT_FALSE(mc5NrfInPhase(MC5N_IDLE));
    TEST_ASSERT_FALSE(mc5NrfInPhase(MC5N_MC4_AIR));    // the frame itself: legacy behaviour, no guard
    TEST_ASSERT_TRUE(mc5NrfInPhase(MC5N_TXDONE4));
    TEST_ASSERT_TRUE(mc5NrfInPhase(MC5N_MC5_AIR));
    TEST_ASSERT_TRUE(mc5NrfInPhase(MC5N_MC5_DONE));
    TEST_ASSERT_TRUE(mc5NrfInPhase(MC5N_MC5_FAIL));
    TEST_ASSERT_TRUE(mc5NrfInPhase(MC5N_APP_AIR));     // MC5-APP-01: an own frame owns the chip as the copy does
    TEST_ASSERT_TRUE(mc5NrfInPhase(MC5N_APP_DONE));
    TEST_ASSERT_TRUE(mc5NrfInPhase(MC5N_APP_FAIL));
}

void test_nrf_txdone_mc4_with_copy_defers(void)
{
    bool defer = false;
    TEST_ASSERT_EQUAL_UINT8(MC5N_TXDONE4, mc5NrfTxDone(MC5N_MC4_AIR, true, MC5C_READY, &defer));
    TEST_ASSERT_TRUE(defer);
    // conversion not finished yet: still deferred, the loop converts first and decides
    TEST_ASSERT_EQUAL_UINT8(MC5N_TXDONE4, mc5NrfTxDone(MC5N_MC4_AIR, true, MC5C_PENDING, &defer));
    TEST_ASSERT_TRUE(defer);
}

void test_nrf_txdone_mc4_without_copy_ends_now(void)
{
    bool defer = true;
    TEST_ASSERT_EQUAL_UINT8(MC5N_IDLE, mc5NrfTxDone(MC5N_MC4_AIR, false, MC5C_READY, &defer));
    TEST_ASSERT_FALSE(defer);
    defer = true;
    TEST_ASSERT_EQUAL_UINT8(MC5N_IDLE, mc5NrfTxDone(MC5N_MC4_AIR, true, MC5C_NONE, &defer));
    TEST_ASSERT_FALSE(defer);
    defer = true;
    TEST_ASSERT_EQUAL_UINT8(MC5N_IDLE, mc5NrfTxDone(MC5N_IDLE, true, MC5C_READY, &defer));   // track frame, APRS: normal end
    TEST_ASSERT_FALSE(defer);
}

void test_nrf_txdone_of_the_copy(void)
{
    bool defer = false;
    TEST_ASSERT_EQUAL_UINT8(MC5N_MC5_DONE, mc5NrfTxDone(MC5N_MC5_AIR, true, MC5C_READY, &defer));
    TEST_ASSERT_TRUE(defer);
    // even with the switch off meanwhile: a copy on air is finished by the loop
    defer = false;
    TEST_ASSERT_EQUAL_UINT8(MC5N_MC5_DONE, mc5NrfTxDone(MC5N_MC5_AIR, false, MC5C_NONE, &defer));
    TEST_ASSERT_TRUE(defer);
}

void test_nrf_txdone_in_other_phase_states_changes_nothing(void)
{
    const uint8_t st[] = {MC5N_TXDONE4, MC5N_MC5_DONE, MC5N_MC5_FAIL, MC5N_APP_DONE, MC5N_APP_FAIL};
    for(uint8_t s : st)
    {
        bool defer = false;
        TEST_ASSERT_EQUAL_UINT8(s, mc5NrfTxDone(s, true, MC5C_READY, &defer));
        TEST_ASSERT_TRUE(defer);        // never the normal end from the interrupt inside the phase
    }
}

void test_nrf_timeout(void)
{
    bool defer = true;
    // MeshCom 4 timeout: no copy, normal end
    TEST_ASSERT_EQUAL_UINT8(MC5N_IDLE, mc5NrfTxTimeout(MC5N_MC4_AIR, &defer));
    TEST_ASSERT_FALSE(defer);
    // copy timeout: the loop ends the phase
    defer = false;
    TEST_ASSERT_EQUAL_UINT8(MC5N_MC5_FAIL, mc5NrfTxTimeout(MC5N_MC5_AIR, &defer));
    TEST_ASSERT_TRUE(defer);
    defer = true;
    TEST_ASSERT_EQUAL_UINT8(MC5N_IDLE, mc5NrfTxTimeout(MC5N_IDLE, &defer));
    TEST_ASSERT_FALSE(defer);
    defer = false;
    TEST_ASSERT_EQUAL_UINT8(MC5N_TXDONE4, mc5NrfTxTimeout(MC5N_TXDONE4, &defer));
    TEST_ASSERT_TRUE(defer);
}

// The whole nRF52 round: interrupt, loop decision, interrupt of the copy, loop end. The same pure functions the radio code runs.
void test_nrf_round(void)
{
    Mc5Seq s = fresh();
    mc5SeqCopyReady(s, 40);
    bool defer = false;
    uint8_t st = mc5NrfTxDone(MC5N_MC4_AIR, true, MC5C_READY, &defer);
    TEST_ASSERT_EQUAL_UINT8(MC5N_TXDONE4, st);
    uint32_t wait = 99;
    TEST_ASSERT_EQUAL(MC5S_START, mc5SeqTxDone(s, 1010, 10, 30, &wait));      // loop pass 10 ms after the interrupt
    TEST_ASSERT_EQUAL_UINT32(20, wait);
    TEST_ASSERT_EQUAL(MC5S_WAIT, mc5SeqStartResult(s, true));
    st = mc5NrfTxDone(MC5N_MC5_AIR, true, MC5C_READY, &defer);
    TEST_ASSERT_EQUAL_UINT8(MC5N_MC5_DONE, st);
    TEST_ASSERT_EQUAL(MC5S_END_SENT, mc5SeqStep(s, 1300, st == MC5N_MC5_DONE));
    TEST_ASSERT_FALSE(s.active);
}

void test_nrf_late_loop(void)
{
    Mc5Seq s = fresh();
    mc5SeqCopyReady(s, 40);
    uint32_t wait = 0;
    TEST_ASSERT_EQUAL(MC5S_LATE, mc5SeqTxDone(s, 5000, MC5_LATE_MS + 1, 30, &wait));   // the loop was busy: no copy
    TEST_ASSERT_FALSE(s.active);
}

void test_nrf_copy_timeout_before_deadline(void)
{
    TEST_ASSERT_TRUE(MC5_NRF_TX_TIMEOUT_MS + MC5_GAP_MAX_MS + 100u < MC5_DEADLINE_MS);   // the chip timeout of the copy fires first
}

// ---- Listening for 5: the channel check before a send ------------------------------------------------------------------------

// every result combination of the scans: a detection is busy at once, whatever the profile; free MeshCom 4 goes on to MeshCom 5; free MeshCom 5 sends
void test_scan_decisions(void)
{
    TEST_ASSERT_EQUAL(MC5SN_SCAN_5, mc5ScanNext(MC5_SCAN_FIRST, false));
    TEST_ASSERT_EQUAL(MC5SN_BUSY, mc5ScanNext(MC5_SCAN_FIRST, true));
    TEST_ASSERT_EQUAL(MC5SN_SEND, mc5ScanNext(MC5_SCAN_LAST, false));
    TEST_ASSERT_EQUAL(MC5SN_BUSY, mc5ScanNext(MC5_SCAN_LAST, true));
    TEST_ASSERT_EQUAL_UINT8(4, MC5_SCAN_FIRST);     // the profile numbers of g_mc5NrfProfile
    TEST_ASSERT_EQUAL_UINT8(5, MC5_SCAN_LAST);
}

// walk the whole decision for every pair of results (first scan, second scan): it sends only when both are free, the second scan is
// never asked for after a detection, and there is no way back from busy
void test_scan_all_pairs(void)
{
    for(int r4 = 0; r4 < 2; r4++)
        for(int r5 = 0; r5 < 2; r5++)
        {
            const bool busy[2] = {r4 != 0, r5 != 0};
            uint8_t prof = MC5_SCAN_FIRST;
            int scans = 0;
            uint8_t last = MC5SN_SCAN_5;
            while(last == MC5SN_SCAN_5)
            {
                last = mc5ScanNext(prof, busy[scans]);
                scans++;
                prof = MC5_SCAN_LAST;
                TEST_ASSERT_TRUE(scans <= 2);
            }
            const bool sends = last == MC5SN_SEND;
            TEST_ASSERT_EQUAL(!busy[0] && !busy[1], sends);
            TEST_ASSERT_EQUAL(busy[0] ? 1 : 2, scans);     // MeshCom 4 busy: no further scan at all
        }
}

// The air: a MeshCom 4 frame [0, L4], the guard gap, the MeshCom 5 copy [L4 + gap, L4 + gap + L5]. Times in microseconds.
// A scan of a profile detects when the signal of that profile overlaps its window by two symbols (CAD needs a part of the signal).
struct Air
{
    int32_t l4, gap, l5, ts4, ts5, sw, ovh;
};

static Air airDefault(void)
{
    Air a;
    a.l4 = 300000;                  // a MeshCom 4 frame of about 35 symbols at SF11 / BW250
    a.gap = 30000;
    a.l5 = 200000;
    a.ts4 = (int32_t)mc5SymbolUs(11, 250000);
    a.ts5 = (int32_t)mc5SymbolUs(10, 250000);
    a.sw = 2000;                    // profile switch (assumed, a few SPI commands)
    a.ovh = 1000;                   // chip overhead of one scan (assumed)
    return a;
}

static int32_t overlap(int32_t s, int32_t e, int32_t s2, int32_t e2)
{
    const int32_t lo = s > s2 ? s : s2, hi = e < e2 ? e : e2;
    return hi > lo ? hi - lo : 0;
}

static bool scanDetects(const Air &a, uint8_t prof, int32_t t, int32_t *end)
{
    const int32_t ts = prof == 4 ? a.ts4 : a.ts5;
    const int32_t d = (int32_t)MC5_CAD_SYMBOLS * ts + a.ovh;
    *end = t + d;
    if(prof == 4)
        return overlap(t, t + d, 0, a.l4) >= 2 * ts;
    return overlap(t, t + d, a.l4 + a.gap, a.l4 + a.gap + a.l5) >= 2 * ts;
}

// the rule as implemented: MeshCom 4 scan, MeshCom 5 scan, one each, then MeshCom 4 and send. true = sends, *tx = start of the send
static bool ruleListen5(const Air &a, int32_t gate, int32_t *tx)
{
    int32_t t = gate + a.sw;        // idle profile 5 -> 4
    uint8_t prof = MC5_SCAN_FIRST;
    for(;;)
    {
        int32_t end;
        const uint8_t n = mc5ScanNext(prof, scanDetects(a, prof, t, &end));
        if(n == MC5SN_BUSY)
            return false;
        t = end + a.sw;             // profile switch: to 5 for the next scan, to 4 for the send
        if(n == MC5SN_SEND)
        {
            *tx = t;
            return true;
        }
        prof = MC5_SCAN_LAST;
    }
}

// the old rule on a bench node (before this change): a busy MeshCom 4 scan is checked by a second MeshCom 4 scan; free = false positive, send
static bool ruleLegacy(const Air &a, int32_t gate, int32_t *tx)
{
    int32_t t = gate + a.sw, end;
    if(scanDetects(a, 4, t, &end))
    {
        t = end;                                    // the second scan follows at once
        if(scanDetects(a, 4, t, &end))
            return false;                           // busy twice
    }
    *tx = end + a.sw;
    return true;
}

// a send that starts while the copy is on air, except in its last two symbols (CAD cannot see less), or while the MeshCom 4 frame is on air
static bool harms(const Air &a, int32_t tx)
{
    return tx < a.l4 + a.gap + a.l5 - 2 * a.ts5 && tx >= -a.sw && tx < a.l4 + a.gap + a.l5;
}

// the other order (MeshCom 5 first, as the code did before): the long MeshCom 4 scan sits between the MeshCom 5 look and the send
static bool ruleMc5First(const Air &a, int32_t gate, int32_t *tx)
{
    int32_t t = gate, end;                  // idle profile 5: no switch
    if(scanDetects(a, 5, t, &end))
        return false;
    t = end + a.sw;
    if(scanDetects(a, 4, t, &end))
        return false;
    *tx = end;
    return true;
}

// red before / green after: for a gate entered at any moment from the start of the MeshCom 4 frame to the end of its copy (step 0.1 ms).
// The new rule leaves a hole of about 1 ms of gate time (a MeshCom 4 tail of just under two symbols, then a copy start just beyond the
// MeshCom 5 window; closed with 2 ms chip overhead per scan instead of the assumed 1 ms); the old rule and the other order fail on
// one gate in two or one in ten.
void test_scan_never_sends_over_the_copy(void)
{
    const Air a = airDefault();
    int total = 0, newHarm = 0, oldHarm = 0, otherHarm = 0, newBusy = 0;
    for(int32_t g = 0; g < a.l4 + a.gap + a.l5; g += 100)
    {
        int32_t tx = 0;
        total++;
        if(ruleListen5(a, g, &tx))
        {
            if(harms(a, tx))
                newHarm++;
        }
        else
            newBusy++;
        if(ruleLegacy(a, g, &tx) && harms(a, tx))
            oldHarm++;
        if(ruleMc5First(a, g, &tx) && harms(a, tx))
            otherHarm++;
    }
    TEST_ASSERT_TRUE(newBusy > 0);
    TEST_ASSERT_TRUE(newHarm * 100 < total);            // under 1 percent of the gates (measured model: 14 of 5300)
    TEST_ASSERT_TRUE(oldHarm * 10 > total);             // the bug: the double-check turned a busy MeshCom 4 scan into a free one
    TEST_ASSERT_TRUE(otherHarm > 20 * newHarm);         // why MeshCom 5 goes last
    Air b = a;
    b.ovh = 2000;
    for(int32_t g = 0; g < b.l4 + b.gap + b.l5; g += 100)
    {
        int32_t tx = 0;
        TEST_ASSERT_FALSE(ruleListen5(b, g, &tx) && harms(b, tx));
    }
}

// the case of the bench log: MeshCom 4 busy, then the second scan free (the frame just ended): the new rule is busy at the first scan
void test_scan_false_positive_case(void)
{
    const Air a = airDefault();
    const int32_t g = a.l4 - 20000;     // the MeshCom 4 scan sees the last 20 ms of the frame
    int32_t tx = 0, end;
    TEST_ASSERT_TRUE(scanDetects(a, 4, g + a.sw, &end));
    TEST_ASSERT_TRUE(ruleLegacy(a, g, &tx));
    TEST_ASSERT_TRUE(harms(a, tx));
    TEST_ASSERT_FALSE(ruleListen5(a, g, &tx));
}

// the MeshCom 4 scan is longer than the guard gap at the default settings, so a free MeshCom 4 scan means the copy has begun
void test_scan_covers_gap(void)
{
    TEST_ASSERT_EQUAL_UINT32(8192, mc5SymbolUs(11, 250000));
    TEST_ASSERT_EQUAL_UINT32(4096, mc5SymbolUs(10, 250000));
    TEST_ASSERT_TRUE(mc5ScanCoversGap(11, 250000, MC5_GAP_DEFAULT_MS));     // 32.8 ms
    TEST_ASSERT_TRUE(mc5ScanCoversGap(10, 125000, MC5_GAP_DEFAULT_MS));     // 32.8 ms
    TEST_ASSERT_TRUE(mc5ScanCoversGap(12, 250000, MC5_GAP_DEFAULT_MS));
    TEST_ASSERT_FALSE(mc5ScanCoversGap(10, 250000, MC5_GAP_DEFAULT_MS));    // 16.4 ms: narrow settings are not covered
    TEST_ASSERT_FALSE(mc5ScanCoversGap(11, 500000, MC5_GAP_DEFAULT_MS));
    TEST_ASSERT_EQUAL_UINT32(4u * (8192u + 4096u), mc5ScanBothUs(11, 250000));  // 49.2 ms without overhead and switches
}

// SX126x detection peak: SF + 13 (datasheet, as RadioLib), never above the configured value
void test_cad_det_peak(void)
{
    TEST_ASSERT_EQUAL_UINT8(23, mc5CadDetPeak(10, 25));     // MeshCom 5 at node SF11
    TEST_ASSERT_EQUAL_UINT8(24, mc5CadDetPeak(11, 25));
    TEST_ASSERT_EQUAL_UINT8(25, mc5CadDetPeak(12, 25));
    TEST_ASSERT_EQUAL_UINT8(22, mc5CadDetPeak(9, 25));
    TEST_ASSERT_EQUAL_UINT8(20, mc5CadDetPeak(10, 20));     // a lower configured value wins
}


// ---- Airtime in the MeshCom 5 profile and the limits that follow from it (MC5-APP-01 wave 3) ---------------------------------

// Reference: RadioLib 7.6.0, src/modules/SX126x/SX126x.cpp, SX126x::calculateTimeOnAir, LoRa branch, copied with its types (float
// bandwidth in kHz, uint8/int16/uint16 intermediates). ldrOptimize as RadioLib's setModulationParams sets it: symbol >= 16 ms.
static uint32_t radiolibToaUs(uint8_t sf, float bwKhz, uint8_t cr, uint16_t preamble, bool implicitHeader, bool crc, size_t len)
{
    const bool ldr = ((float)(uint32_t(1) << sf) / bwKhz) >= 16.0f;
    uint32_t symbolLength_us = ((uint32_t)(1000 * 10) << sf) / (bwKhz * 10);
    uint8_t sfCoeff1_x4 = 17;
    uint8_t sfCoeff2 = 8;
    if(sf == 5 || sf == 6)
    {
        sfCoeff1_x4 = 25;
        sfCoeff2 = 0;
    }
    uint8_t sfDivisor = 4 * sf;
    if(ldr)
        sfDivisor = 4 * (sf - 2);
    const int8_t bitsPerCrc = 16;
    const int8_t N_symbol_header = implicitHeader ? 0 : 20;
    int16_t bitCount = (int16_t)8 * len + crc * bitsPerCrc - 4 * sf + sfCoeff2 + N_symbol_header;
    if(bitCount < 0)
        bitCount = 0;
    uint16_t nPreCodedSymbols = (bitCount + (sfDivisor - 1)) / (sfDivisor);
    uint32_t nSymbol_x4 = (preamble + 8) * 4 + sfCoeff1_x4 + nPreCodedSymbols * cr * 4;
    return (symbolLength_us * nSymbol_x4) / 4;
}

// every spreading factor and bandwidth the profile can have, several lengths: the same microseconds as RadioLib
void test_air_matches_radiolib(void)
{
    const uint32_t bw[] = {125000, 250000, 500000};
    const size_t lens[] = {1, 2, 10, 33, 40, 100, 150, 195, 242, 254, 255};
    for(uint8_t sf = 5; sf <= 11; sf++)
        for(uint32_t b : bw)
            for(size_t l : lens)
                TEST_ASSERT_EQUAL_UINT32_MESSAGE(radiolibToaUs(sf, (float)b / 1000.0f, 5, 8, false, true, l), mc5AirUs(sf, b, l), "sf/bw/len");
    // one value by hand: 255 bytes, SF10, BW250: 4096 us per symbol, 52 payload blocks, 280.25 symbols
    TEST_ASSERT_EQUAL_UINT32(1147904u, mc5AirUs(10, 250000, 255));
    TEST_ASSERT_EQUAL_UINT32(1148u, mc5AirMsFor(10, 250000, 255));      // rounded up
    TEST_ASSERT_EQUAL_UINT32(0u, mc5AirUs(13, 250000, 10));
    TEST_ASSERT_EQUAL_UINT32(0u, mc5AirUs(10, 0, 10));
}

struct Prof { uint8_t nodeSf; uint32_t bwHz; };

// The profiles a node can have: the country table (sf 10 or 11, bw 125 or 250, src/country_profile.cpp) and the manual settings
// (node SF 8..12, bw 125, 250, 500). The MeshCom 5 profile is the node SF minus 1 (mc5SfFor5).
static const Prof kProfiles[] = {
    {10, 125000}, {11, 250000},                                                     // country table
    {8, 125000}, {9, 125000}, {10, 125000}, {11, 125000}, {12, 125000},             // manual
    {8, 250000}, {9, 250000}, {10, 250000}, {11, 250000}, {12, 250000},
    {8, 500000}, {9, 500000}, {10, 500000}, {11, 500000}, {12, 500000},
};

// A 255 byte frame in every profile: the chip timeout and the limits are the airtime plus margin. The old fixed values were not.
void test_air_limits_cover_every_profile(void)
{
    uint32_t worst = 0;
    bool oldTimeoutFailed = false, oldDeadlineFailed = false;
    for(const Prof &p : kProfiles)
    {
        const uint8_t sf5 = mc5SfFor5(p.nodeSf);
        TEST_ASSERT_NOT_EQUAL(0, sf5);
        const uint32_t air = mc5AirMsFor(sf5, p.bwHz, 255);
        if(air > worst)
            worst = air;
        // copy phase (MeshCom 4 frame, then copy): chip timeout first, deadline 500 ms behind it, never below the old values
        TEST_ASSERT_TRUE(mc5TxTimeoutMs(air) >= air + 500u);
        TEST_ASSERT_TRUE(mc5TxTimeoutMs(air) >= MC5_NRF_TX_TIMEOUT_MS);
        TEST_ASSERT_TRUE(mc5PhaseLimitMs(air) >= mc5TxTimeoutMs(air) + 500u);
        TEST_ASSERT_TRUE(mc5PhaseLimitMs(air) >= MC5_DEADLINE_MS);
        // own frames: chip timeout = airtime + margin, loop deadline behind it
        TEST_ASSERT_TRUE(mc5AppTxTimeoutMs(air) >= air + MC5_APP_MARGIN_MS);
        TEST_ASSERT_TRUE(mc5AppLimitMs(air) >= mc5AppTxTimeoutMs(air) + MC5_APP_MARGIN_MS);
        if(air + 500u > MC5_NRF_TX_TIMEOUT_MS)
            oldTimeoutFailed = true;
        if(air + 500u > MC5_DEADLINE_MS)
            oldDeadlineFailed = true;
    }
    // the finding: 255 bytes take more than the fixed limits in the slow profiles
    TEST_ASSERT_TRUE(oldTimeoutFailed);
    TEST_ASSERT_TRUE(oldDeadlineFailed);
    TEST_ASSERT_EQUAL_UINT32(5002u, worst);     // node SF12 / BW125: MeshCom 5 SF11 / BW125 (ldro): 5.0 s
    TEST_ASSERT_EQUAL_UINT32(2296u, mc5AirMsFor(10, 125000, 255));      // node SF11 / BW125
    // the default profiles stay exactly as they were
    TEST_ASSERT_EQUAL_UINT32(2000u, mc5TxTimeoutMs(1148u));
    TEST_ASSERT_EQUAL_UINT32(MC5_DEADLINE_MS, mc5PhaseLimitMs(1148u));
}

// the copy phase of a long copy runs to its own limit, not to 2500 ms; the default stays 2500 ms
void test_seq_set_air(void)
{
    uint32_t w;
    Mc5Seq s = fresh();
    mc5SeqCopyReady(s, 255);
    TEST_ASSERT_EQUAL(MC5S_START, mc5SeqTxDone(s, 1000, 0, 30, &w));
    mc5SeqSetAir(s, 1148);                       // default profile: the limit does not move
    TEST_ASSERT_EQUAL_UINT32(MC5_DEADLINE_MS, s.limitMs);
    mc5SeqStartResult(s, true);
    TEST_ASSERT_EQUAL(MC5S_END_DEADLINE, mc5SeqStep(s, 1000 + MC5_DEADLINE_MS, false));

    s = fresh();
    mc5SeqCopyReady(s, 255);
    TEST_ASSERT_EQUAL(MC5S_START, mc5SeqTxDone(s, 1000, 0, 30, &w));
    mc5SeqSetAir(s, 5002);                       // node SF12 / BW125
    TEST_ASSERT_EQUAL_UINT32(5002u + 500u + 500u, s.limitMs);
    mc5SeqStartResult(s, true);
    TEST_ASSERT_EQUAL(MC5S_WAIT, mc5SeqStep(s, 1000 + MC5_DEADLINE_MS, false));          // the old deadline: still on air
    TEST_ASSERT_EQUAL(MC5S_WAIT, mc5SeqStep(s, 1000 + 5002 + 400, false));
    TEST_ASSERT_EQUAL(MC5S_END_SENT, mc5SeqStep(s, 1000 + 5002 + 40, true));
    // a new phase starts with the default again
    mc5SeqCopyReady(s, 40);
    TEST_ASSERT_EQUAL(MC5S_START, mc5SeqTxDone(s, 20000, 0, 30, &w));
    TEST_ASSERT_EQUAL_UINT32(MC5_DEADLINE_MS, s.limitMs);
    // no phase: nothing changes
    Mc5Seq idle = fresh();
    mc5SeqSetAir(idle, 5002);
    TEST_ASSERT_EQUAL_UINT32(MC5_DEADLINE_MS, idle.limitMs);
}

// ---- The decision "may one of ours go now" -----------------------------------------------------------------------------------

static Mc5AppGateIn ready(void)
{
    Mc5AppGateIn in;
    in.listen5 = true;
    in.pending = true;
    in.profileOk = true;
    in.phase = false;
    in.rxBusy = false;
    in.txOk = true;
    in.ringSlot = false;
    return in;
}

void test_app_gate_go(void)
{
    Mc5AppGateIn in = ready();
    TEST_ASSERT_EQUAL(MC5AG_GO, mc5AppGate(in));
}

// every blocker alone
void test_app_gate_blockers(void)
{
    Mc5AppGateIn in = ready();
    in.listen5 = false;
    TEST_ASSERT_EQUAL(MC5AG_NOT_LISTEN5, mc5AppGate(in));
    in = ready();
    in.pending = false;
    TEST_ASSERT_EQUAL(MC5AG_NOTHING, mc5AppGate(in));
    in = ready();
    in.profileOk = false;
    TEST_ASSERT_EQUAL(MC5AG_NO_PROFILE, mc5AppGate(in));
    in = ready();
    in.phase = true;
    TEST_ASSERT_EQUAL(MC5AG_PHASE, mc5AppGate(in));
    in = ready();
    in.rxBusy = true;
    TEST_ASSERT_EQUAL(MC5AG_RX, mc5AppGate(in));
    in = ready();
    in.txOk = false;
    TEST_ASSERT_EQUAL(MC5AG_TX_OFF, mc5AppGate(in));
}

// a blocker beats a waiting normal message: with a running phase / reception / closed guards nothing goes
void test_app_gate_blockers_beat_normal(void)
{
    for(int b = 0; b < 6; b++)
    {
        Mc5AppGateIn in = ready();
        in.ringSlot = true;
        switch(b)
        {
        case 0: in.listen5 = false; break;
        case 1: in.pending = false; break;
        case 2: in.profileOk = false; break;
        case 3: in.phase = true; break;
        case 4: in.rxBusy = true; break;
        default: in.txOk = false; break;
        }
        TEST_ASSERT_NOT_EQUAL(MC5AG_GO, mc5AppGate(in));
        TEST_ASSERT_NOT_EQUAL(MC5AG_NORMAL_FIRST, mc5AppGate(in));
    }
}

// Every normal message goes first (operator decision 2026-12-19): as long as one waits, ours never goes, however long the stream is.
void test_app_gate_normal_always_first(void)
{
    Mc5AppGateIn in = ready();
    in.ringSlot = true;
    for(int pass = 0; pass < 1000; pass++)
        TEST_ASSERT_EQUAL(MC5AG_NORMAL_FIRST, mc5AppGate(in));
    in.ringSlot = false;                        // nothing normal waits: ours goes at once
    TEST_ASSERT_EQUAL(MC5AG_GO, mc5AppGate(in));
    in.ringSlot = true;                         // the one exception: a proof
    in.first = true;
    TEST_ASSERT_EQUAL(MC5AG_GO, mc5AppGate(in));
    in.txOk = false;                            // it opens no other gate
    TEST_ASSERT_EQUAL(MC5AG_TX_OFF, mc5AppGate(in));
    in.txOk = true;
    in.rxBusy = true;
    TEST_ASSERT_EQUAL(MC5AG_RX, mc5AppGate(in));
    const std::string r = repo_slurp("src/mc5_radio.cpp");
    TEST_ASSERT_TRUE(r.find("in.first = in.pending && mc5AppTxFirst();") != std::string::npos);
    TEST_ASSERT_TRUE(r.find("mc5AppWaitMs((uint32_t)csma_timeout, true, g_mc5.appHold, mc5AppTxTargeted())") != std::string::npos);
}

// The hold of ours: base plus 0..slots of 35 ms by class, from the numbers of mc5_xfer.h (the machines and the simulation use the same ones)
void test_app_hold_arithmetic(void)
{
    TEST_ASSERT_EQUAL_UINT32(300, mc5AppHoldMs(true, 0));
    TEST_ASSERT_EQUAL_UINT32(300 + 10 * 35, mc5AppHoldMs(true, 10));
    TEST_ASSERT_EQUAL_UINT32(300 + 10 * 35, mc5AppHoldMs(true, 11));        // cut to the slots of the class
    TEST_ASSERT_EQUAL_UINT32(500, mc5AppHoldMs(false, 0));
    TEST_ASSERT_EQUAL_UINT32(500 + 40 * 35, mc5AppHoldMs(false, 40));
    TEST_ASSERT_EQUAL_UINT32(500 + 40 * 35, mc5AppHoldMs(false, 1000));
    TEST_ASSERT_EQUAL_UINT32(MC5_HOLD_T_MAX_MS, mc5AppHoldMs(true, 1000));  // the machines wait for the longest hold: one set of numbers
    TEST_ASSERT_EQUAL_UINT32(MC5_HOLD_F_MAX_MS, mc5AppHoldMs(false, 1000));
    // every draw stays inside the class, however large the random number is
    uint32_t st = 12345, lo = 0xFFFFFFFFu, hi = 0;
    Mc5AppHold h;
    memset(&h, 0, sizeof h);
    for (uint32_t a = 1; a <= 2000; a++)
    {
        const uint32_t x = mc5AppRand(st), y = mc5AppRand(st);
        mc5AppHoldDraw(h, a, x, y);
        TEST_ASSERT_TRUE(h.holdT >= MC5_HOLD_T_BASE_MS && h.holdT <= MC5_HOLD_T_MAX_MS);
        TEST_ASSERT_TRUE(h.holdF >= MC5_HOLD_F_BASE_MS && h.holdF <= MC5_HOLD_F_MAX_MS);
        lo = h.holdF < lo ? h.holdF : lo;
        hi = h.holdF > hi ? h.holdF : hi;
    }
    TEST_ASSERT_TRUE(lo < 600 && hi > 1800);                                // the draw uses the whole range
    // drawn at the event: the same anchor keeps the draw, a new one draws again
    mc5AppHoldDraw(h, 5000, 3, 7);
    const uint32_t t0 = h.holdT, f0 = h.holdF;
    mc5AppHoldDraw(h, 5000, 9, 20);
    TEST_ASSERT_EQUAL_UINT32(t0, h.holdT);
    TEST_ASSERT_EQUAL_UINT32(f0, h.holdF);
    mc5AppHoldDraw(h, 5001, 9, 20);
    TEST_ASSERT_EQUAL_UINT32(300 + 9 * 35, h.holdT);
    TEST_ASSERT_EQUAL_UINT32(500 + 20 * 35, h.holdF);
    TEST_ASSERT_TRUE(mc5AppRand(st) != 0);
    uint32_t zero = 0;
    TEST_ASSERT_TRUE(mc5AppRand(zero) != 0);                                // a state of 0 does not stick
}

// Whose wait counts: ours only when one of ours waits and nothing normal does; else csma_timeout, unchanged, whatever our hold is
void test_app_wait_choice(void)
{
    Mc5AppHold h;
    memset(&h, 0, sizeof h);
    mc5AppHoldDraw(h, 1, 4, 30);
    const uint32_t csma = 4850;
    TEST_ASSERT_EQUAL_UINT32(300 + 4 * 35, mc5AppWaitMs(csma, true, h, true));
    TEST_ASSERT_EQUAL_UINT32(500 + 30 * 35, mc5AppWaitMs(csma, true, h, false));
    TEST_ASSERT_EQUAL_UINT32(300 + 4 * 35, mc5AppWaitMs(100, true, h, true));     // the rapid step of csma_timeout (100 ms, no jitter) must not win
    TEST_ASSERT_EQUAL_UINT32(csma, mc5AppWaitMs(csma, false, h, true));    // nothing of ours waits
    Mc5AppHold none;
    memset(&none, 0, sizeof none);
    TEST_ASSERT_EQUAL_UINT32(csma, mc5AppWaitMs(csma, true, none, true));  // no draw yet: the old wait
    // neither the idle ceiling nor a long csma_timeout delays ours
    TEST_ASSERT_EQUAL_UINT32(300 + 4 * 35, mc5AppWaitMs(60000, true, h, true));
}

void test_app_busy_giveup(void)
{
    for(uint8_t b = 0; b < MC5_APP_BUSY_GIVEUP; b++)
        TEST_ASSERT_FALSE(mc5AppBusyGiveUp(b));
    TEST_ASSERT_TRUE(mc5AppBusyGiveUp(MC5_APP_BUSY_GIVEUP));
    TEST_ASSERT_TRUE(mc5AppBusyGiveUp(255));
}

// the send of one own frame: sent, chip timeout, no interrupt at all, wrap of millis(), sent beats the deadline
void test_app_send_step(void)
{
    Mc5AppSend a = {false, 0, 0};
    TEST_ASSERT_EQUAL(MC5A_NONE, mc5AppSendStep(a, 10, true, false));
    mc5AppSendBegin(a, 1000, 1148);
    TEST_ASSERT_EQUAL_UINT32(1148u + 1000u, a.limitMs);
    TEST_ASSERT_EQUAL(MC5A_WAIT, mc5AppSendStep(a, 1500, false, false));
    TEST_ASSERT_EQUAL(MC5A_END_SENT, mc5AppSendStep(a, 2200, true, false));
    TEST_ASSERT_FALSE(a.active);
    TEST_ASSERT_EQUAL(MC5A_NONE, mc5AppSendStep(a, 2201, true, false));

    mc5AppSendBegin(a, 5000, 1148);
    TEST_ASSERT_EQUAL(MC5A_END_ERROR, mc5AppSendStep(a, 5600, false, true));    // the chip reported a timeout
    TEST_ASSERT_FALSE(a.active);

    mc5AppSendBegin(a, 0xFFFFFF00u, 1148);                                      // across the millis() wrap
    TEST_ASSERT_EQUAL(MC5A_WAIT, mc5AppSendStep(a, 0xFFFFFF00u + 2147, false, false));
    TEST_ASSERT_EQUAL(MC5A_END_DEADLINE, mc5AppSendStep(a, 0xFFFFFF00u + 2148, false, false));

    mc5AppSendBegin(a, 0, 1148);
    TEST_ASSERT_EQUAL(MC5A_END_SENT, mc5AppSendStep(a, 3000, true, false));     // flag and deadline in one pass: sent wins

    mc5AppSendBegin(a, 0, 5002);                                                // slow profile: not at 2500 ms
    TEST_ASSERT_EQUAL(MC5A_WAIT, mc5AppSendStep(a, MC5_DEADLINE_MS, false, false));
}

// RAK4631: the interrupt side of an own frame (radio task) and the loop, the same functions the radio code runs
void test_app_nrf_states(void)
{
    bool defer = false;
    // loop: IDLE -> APP_AIR; interrupt: send-done -> APP_DONE, deferred, also with the copies switched off
    TEST_ASSERT_EQUAL_UINT8(MC5N_APP_DONE, mc5NrfTxDone(MC5N_APP_AIR, true, MC5C_NONE, &defer));
    TEST_ASSERT_TRUE(defer);
    defer = false;
    TEST_ASSERT_EQUAL_UINT8(MC5N_APP_DONE, mc5NrfTxDone(MC5N_APP_AIR, false, MC5C_NONE, &defer));
    TEST_ASSERT_TRUE(defer);
    defer = false;
    TEST_ASSERT_EQUAL_UINT8(MC5N_APP_FAIL, mc5NrfTxTimeout(MC5N_APP_AIR, &defer));
    TEST_ASSERT_TRUE(defer);
    // a second interrupt in DONE / FAIL changes nothing, never the normal end from the interrupt
    const uint8_t after[] = {MC5N_APP_DONE, MC5N_APP_FAIL};
    for(uint8_t st : after)
    {
        defer = false;
        TEST_ASSERT_EQUAL_UINT8(st, mc5NrfTxTimeout(st, &defer));
        TEST_ASSERT_TRUE(defer);
    }
    // the whole round
    Mc5AppSend a = {false, 0, 0};
    mc5AppSendBegin(a, 100, 1148);
    uint8_t st = MC5N_APP_AIR;
    TEST_ASSERT_EQUAL(MC5A_WAIT, mc5AppSendStep(a, 200, st == MC5N_APP_DONE, st == MC5N_APP_FAIL));
    st = mc5NrfTxDone(st, true, MC5C_NONE, &defer);
    TEST_ASSERT_EQUAL(MC5A_END_SENT, mc5AppSendStep(a, 1300, st == MC5N_APP_DONE, st == MC5N_APP_FAIL));
    // the timeout path
    mc5AppSendBegin(a, 100, 1148);
    st = mc5NrfTxTimeout(MC5N_APP_AIR, &defer);
    TEST_ASSERT_EQUAL(MC5A_END_ERROR, mc5AppSendStep(a, 1700, st == MC5N_APP_DONE, st == MC5N_APP_FAIL));
}

// ---- Source pins of the send paths (MC5-APP-01 wave 3): the properties the pure functions above rely on ------------------------

// text of `s` from `from` up to `to` (both must exist, in this order); a missing marker fails the test, never an empty string
static std::string between(const std::string &s, const char *from, const char *to)
{
    const size_t a = s.find(from);
    TEST_ASSERT_TRUE_MESSAGE(a != std::string::npos, from);
    const size_t b = s.find(to, a + 1);
    TEST_ASSERT_TRUE_MESSAGE(b != std::string::npos, to);
    return s.substr(a, b - a);
}

static bool has(const std::string &s, const char *needle) { return s.find(needle) != std::string::npos; }

// ESP32: the own-frame gate runs before the ring is looked at (normal messages first is decided inside it), and the own send is not
// doTX(), not the MeshCom 4 scan, and no profile switch
void test_pin_esp32_app_path(void)
{
    const std::string m = repo_slurp("src/esp32/esp32_main.cpp");
    const std::string step = between(m, "static void loraTxStep(bool fromWait)", "// TDECK-LAG-01: armed only around a web call");
    const size_t gate = step.find("if(mc5AppGateStep())");
    const size_t ring = step.find("if (getNextTxSlot() >= 0)");
    TEST_ASSERT_TRUE(gate != std::string::npos && ring != std::string::npos && gate < ring);
    TEST_ASSERT_FALSE(has(step, "mc5AppNoteNormalSend"));                    // no "one of ours after 3 normal sends" rule
    TEST_ASSERT_TRUE(has(m, "mc5AppWaitNow(iReceiveTimeOutTime, rx_irq_defer_count > 0)"));   // the hold of ours, csma_timeout once a reception was seen
    TEST_ASSERT_FALSE(has(repo_slurp("src/txring_functions.cpp"), "txRingRearmForOwnFrame"));
    const std::string app = between(m, "static uint32_t s_mc5AppStartMs = 0;", "// Top of loraTxStep() while the phase is active");
    TEST_ASSERT_FALSE(has(app, "doTX("));
    TEST_ASSERT_FALSE(has(app, "mc5ScanListen5"));
    TEST_ASSERT_FALSE(has(app, "lora_setchip_mc4("));
    TEST_ASSERT_FALSE(has(app, "lora_setchip_mc5("));
    TEST_ASSERT_TRUE(has(app, "mc5AppGateNow(rxBusy)"));
    TEST_ASSERT_TRUE(has(app, "mc5AppTxTake("));
    TEST_ASSERT_TRUE(has(app, "mc5AppTxEnded(sent,"));
    TEST_ASSERT_TRUE(has(app, "loraTxNormalEnd();"));                       // back to a clean receive state, CSMA re-armed
    TEST_ASSERT_FALSE(has(app, "cad_attempt++"));                           // a busy scan of ours must not shorten the next wait of a normal message
    TEST_ASSERT_FALSE(has(app, "csma_compute_timeout_nofloor("));
    TEST_ASSERT_TRUE(has(between(repo_slurp("src/mc5_radio.cpp"), "unsigned long mc5AppWaitNow(", "g_mc5.appHold.valid"),
                         "if(!wants || rxSeen)"));
    TEST_ASSERT_TRUE(has(repo_slurp("src/mc5_radio.cpp"), "mc5AppWaitMs((uint32_t)csma_timeout, true, g_mc5.appHold, mc5AppTxTargeted())"));
    // a normal message in the turn of ours: a busy scan does not move its back-off ladder (two relays would end at 100 ms without jitter)
    TEST_ASSERT_TRUE(has(m, "if(!mc5AppWants())\n                    #endif\n                    cad_attempt++;"));
    TEST_ASSERT_TRUE(has(repo_slurp("src/nrf52/nrf52_main.cpp"), "if(!mc5AppWants())\n                        #endif\n                        cad_attempt++;"));
    // while the own frame is on air nothing else runs: the phase service, which hands over to the own send
    TEST_ASSERT_TRUE(has(between(m, "static void mc5PhaseService(void)", "// TX/CSMA half"), "mc5AppService();"));
    TEST_ASSERT_TRUE(has(repo_slurp("src/mc5_radio.h"), "g_mc5.seq.active || g_mc5.app.active"));
}

// ESP32: the end of an own send applies the radio settings always, as the end of a copy phase does. applyRadioSettings() returns while a
// send runs (mc5PhaseActive() counts app.active) and relies on that: --txfreq, --txpower, --sf during an own send would never reach the chip.
void test_pin_esp32_app_end_applies_settings(void)
{
    const std::string m = repo_slurp("src/esp32/esp32_main.cpp");
    const std::string end = between(m, "static void mc5AppEnd(Mc5AppAct a)", "static void mc5AppService(void)");
    const size_t set = end.find("lora_setchip_meshcom();");
    TEST_ASSERT_TRUE(set != std::string::npos);
    TEST_ASSERT_TRUE(end.find("loraTxNormalEnd();") > set);
    // no condition in front of it on its line or the line before
    const size_t ls = end.rfind('\n', set);
    const size_t lp = end.rfind('\n', ls > 0 ? ls - 1 : 0);
    const std::string before = end.substr(lp == std::string::npos ? 0 : lp, set - (lp == std::string::npos ? 0 : lp));
    TEST_ASSERT_TRUE_MESSAGE(before.find("if(") == std::string::npos && before.find("if (") == std::string::npos, "unconditional");
    // RAK4631: the dirty flag is applied by the end of every send that took the loop path
    const std::string r = repo_slurp("src/nrf52/nrf52_radio.cpp");
    const std::string fin = between(r, "static void mc5NrfFinish(bool chipTouched)", "// State MC4 send-done seen");
    TEST_ASSERT_TRUE(has(fin, "g_mc5NrfDirty"));
    TEST_ASSERT_TRUE(has(between(r, "static void mc5NrfAppEnd(Mc5AppAct a)", "static void mc5NrfAppService("), "mc5NrfFinish("));
}

// The hello of an app starts a session whoever held the link before: phoneLinkClaim() says PL_NONE for the same owner, so the reset
// must not hang on its result (an app that restarts on the same link sends QUERY again and must not get frames of the old session)
void test_pin_hello_resets_the_app_session(void)
{
    const std::string p = repo_slurp("src/phone_commands.cpp");
    const std::string hello = between(p, "PhoneLinkOwner prev = phoneLinkClaim(&g_phoneLink, src);", "s_bleGateLogged = false;");
    const size_t g = hello.find("mc5PhoneGone();");
    TEST_ASSERT_TRUE(g != std::string::npos);
    const std::string call = hello.substr(hello.find("#if MC5_PHONE"));
    TEST_ASSERT_TRUE_MESSAGE(call.find("if(") == std::string::npos, "no condition on the reset");
}

// RAK4631: the own-frame cycle is decided before the ring is looked at, scans in the MeshCom 5 profile only, sends through
// mc5NrfAppSend() and never switches to the MeshCom 4 profile
void test_pin_nrf_app_path(void)
{
    const std::string m = repo_slurp("src/nrf52/nrf52_main.cpp");
    const std::string step = between(m, "static void nrf52LoraTxStep(void)", "#if HAS_NRF_ETH\n// TDECK-LAG-01");
    const size_t cycle = step.find("mc5NrfAppCycle()");
    const size_t ring = step.find("if (mc5AppGo || getNextTxSlot() >= 0");
    TEST_ASSERT_TRUE(cycle != std::string::npos && ring != std::string::npos && cycle < ring);
    TEST_ASSERT_TRUE(has(step, "s_cadProf = s_appCycle ? MC5_SCAN_LAST : MC5_SCAN_FIRST;"));
    {
        const size_t g = step.find("if(!s_appCycle)");      // the switch to the MeshCom 4 profile is for normal frames only
        const size_t e = step.find("mc5NrfEnterMc4();   // MC5-PIGGY-01: listening for 5, the MeshCom 5 scan was the last");
        TEST_ASSERT_TRUE(g != std::string::npos && e != std::string::npos && g < e && e - g < 160);
    }
    TEST_ASSERT_TRUE(has(step, "_tx_ok = mc5NrfAppSend();"));
    TEST_ASSERT_FALSE(has(step, "mc5AppNoteNormalSend"));
    TEST_ASSERT_TRUE(has(m, "mc5AppWaitNow(iReceiveTimeOutTime, is_receiving)"));
    {   // the counters of a busy scan are for normal messages only
        const std::string busy = between(step, "// Double-check confirmed busy", "cad_attempt++;");
        TEST_ASSERT_TRUE(has(busy, "if(s_appCycle)") && has(busy, "else"));
    }
    TEST_ASSERT_TRUE(has(step, "mc5AppScanBusy();"));
    const std::string r = repo_slurp("src/nrf52/nrf52_radio.cpp");
    const std::string send = between(r, "bool mc5NrfAppSend(void)", "static void mc5NrfAppEnd(");
    TEST_ASSERT_FALSE(has(send, "mc5NrfApply("));
    TEST_ASSERT_FALSE(has(send, "mc5NrfEnterMc4"));
    TEST_ASSERT_TRUE(has(send, "g_mc5NrfState = MC5N_APP_AIR;"));
    TEST_ASSERT_TRUE(send.find("g_mc5NrfState = MC5N_APP_AIR;") < send.find("Radio.Send("));   // the state before the send call
    TEST_ASSERT_TRUE(has(send, "ch_util_tx_start = millis();"));            // airtime booked by OnTxDone
    TEST_ASSERT_TRUE(has(r, "if(st >= MC5N_APP_AIR)\n        mc5NrfAppService(st);"));
}

// the own frames obey the guards of doTX(): one function for both, plus the unconfigured-node backstop
void test_pin_guards_shared(void)
{
    const std::string l = repo_slurp("src/lora_functions.cpp");
    TEST_ASSERT_TRUE(has(l, "if (LORA_TX_GUARDS_OPEN)"));
    TEST_ASSERT_TRUE(has(l, "return LORA_TX_GUARDS_OPEN && !isUnconfiguredCall(meshcom_settings.node_call);"));
    TEST_ASSERT_TRUE(has(l, "#define LORA_TX_GUARDS_OPEN (TX_ENABLE == 1 && !bAirgap && !gwRegBlocked() && !fwExpiryActive())"));
    const std::string rc = repo_slurp("src/mc5_radio.cpp");
    TEST_ASSERT_TRUE(has(rc, "in.txOk = mc5TxGuardsOpen();"));
    TEST_ASSERT_TRUE(has(rc, "in.ringSlot = slot >= 0 && !txringInCaseBHold(slot, (uint32_t)millis());"));
}

// a profile change leaves the chip in standby: both commands restart the receiver at once (bench 2026-12-19: deaf for 30 s after --listen 5)
void test_pin_listen_restarts_rx(void)
{
    const std::string c = command_source();
    TEST_ASSERT_TRUE(has(between(command_handler("listen "), "{", "mc5AppListenChanged();"), "rxRestartNow();"));
    TEST_ASSERT_TRUE(has(between(command_handler("mc5sync "), "// listen with the new word", "return CMD_DONE;"), "rxRestartNow();"));
    TEST_ASSERT_TRUE(has(c, "const unsigned long t = millis() - csma_timeout;\n    iReceiveTimeOutTime = t ? t : 1;"));
    // ESP32: restart at once, the RX timeout would be put off while the chip still reports the cut-off reception
    const std::string esp = between(c, "\nvoid rxRestartNow(void)\n{", "\n}\n");     // the first definition is the ESP32 one
    TEST_ASSERT_TRUE(has(esp, "if(!serialLoraTxBusy())"));
    TEST_ASSERT_TRUE(has(esp, "loraRxRearmAfterScan();"));
    const size_t def = c.find("\nvoid rxRestartNow(void)\n{");
    TEST_ASSERT_TRUE_MESSAGE(c.rfind("\n#if ", def) == c.rfind("\n#if defined(ESP32)\n", def), "the re-arm variant is the ESP32 one");
    // RXCMD-01: --txfreq, --txbw, --txsf, --txcr and --txpower too, in every ESP32 build
    TEST_ASSERT_TRUE(has(between(c, "static void applyRadioSettings(void)\n{", "\n}\n"), "lora_setchip_meshcom();\n#ifdef ESP32\n    rxRestartNow();"));
}

// receive: types 16 to 31 but 24 go to the core as received, after the logs, and nowhere else
void test_pin_rx_hands_raw(void)
{
    const std::string rc = repo_slurp("src/mc5_radio.cpp");
    const std::string ext = between(rc, "if(mc5RouteDecide(f) == MC5_ROUTE_EXTENSION)", "if(mc5RouteDecide(f) == MC5_ROUTE_TARGETED)");
    TEST_ASSERT_TRUE(has(ext, "res;ext;type;"));
    TEST_ASSERT_TRUE(ext.find("mc5AppRadioIn(payload, size);") > ext.find("res;ext;type;"));
    TEST_ASSERT_TRUE(has(ext, "return false;"));                            // no MeshCom 4 processing
    size_t n = 0;
    for(size_t p = rc.find("mc5AppRadioIn("); p != std::string::npos; p = rc.find("mc5AppRadioIn(", p + 1))
        n++;
    TEST_ASSERT_EQUAL_UINT32(1, (uint32_t)n);
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_normal);
    RUN_TEST(test_gap_edges);
    RUN_TEST(test_no_copy);
    RUN_TEST(test_late);
    RUN_TEST(test_start_error);
    RUN_TEST(test_deadline);
    RUN_TEST(test_sent_beats_deadline);
    RUN_TEST(test_second_send_after);
    RUN_TEST(test_done_while_active_and_drop);
    RUN_TEST(test_nrf_sf_for_5);
    RUN_TEST(test_nrf_phase_states);
    RUN_TEST(test_nrf_txdone_mc4_with_copy_defers);
    RUN_TEST(test_nrf_txdone_mc4_without_copy_ends_now);
    RUN_TEST(test_nrf_txdone_of_the_copy);
    RUN_TEST(test_nrf_txdone_in_other_phase_states_changes_nothing);
    RUN_TEST(test_nrf_timeout);
    RUN_TEST(test_nrf_round);
    RUN_TEST(test_nrf_late_loop);
    RUN_TEST(test_nrf_copy_timeout_before_deadline);
    RUN_TEST(test_scan_decisions);
    RUN_TEST(test_scan_all_pairs);
    RUN_TEST(test_scan_never_sends_over_the_copy);
    RUN_TEST(test_scan_false_positive_case);
    RUN_TEST(test_scan_covers_gap);
    RUN_TEST(test_cad_det_peak);
    RUN_TEST(test_air_matches_radiolib);
    RUN_TEST(test_air_limits_cover_every_profile);
    RUN_TEST(test_seq_set_air);
    RUN_TEST(test_app_gate_go);
    RUN_TEST(test_app_gate_blockers);
    RUN_TEST(test_app_gate_blockers_beat_normal);
    RUN_TEST(test_app_gate_normal_always_first);
    RUN_TEST(test_app_hold_arithmetic);
    RUN_TEST(test_app_wait_choice);
    RUN_TEST(test_app_busy_giveup);
    RUN_TEST(test_app_send_step);
    RUN_TEST(test_app_nrf_states);
    RUN_TEST(test_pin_esp32_app_path);
    RUN_TEST(test_pin_nrf_app_path);
    RUN_TEST(test_pin_esp32_app_end_applies_settings);
    RUN_TEST(test_pin_hello_resets_the_app_session);
    RUN_TEST(test_pin_guards_shared);
    RUN_TEST(test_pin_listen_restarts_rx);
    RUN_TEST(test_pin_rx_hands_raw);
    return UNITY_END();
}
