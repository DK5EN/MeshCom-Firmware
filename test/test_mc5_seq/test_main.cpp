// Host test for src/mc5_seq.h (MC5-PIGGY-01 wave 2): the decisions of the MeshCom 5 send phase.
//
//   pio test -e native_mc5_seq

#include <unity.h>

#include <stdint.h>

#include <mc5_seq.h>
#include <string>
#include "../support/repo_file.h"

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
    const uint8_t st[] = {MC5N_TXDONE4, MC5N_MC5_DONE, MC5N_MC5_FAIL};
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
    Mc5Seq s = {0, false, 0};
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
    Mc5Seq s = {0, false, 0};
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

// source checks: command_functions.cpp does not link on the host
static std::string between(const std::string &s, const char *from, const char *to)
{
    const size_t a = s.find(from);
    TEST_ASSERT_TRUE_MESSAGE(a != std::string::npos, from);
    const size_t b = s.find(to, a + 1);
    TEST_ASSERT_TRUE_MESSAGE(b != std::string::npos, to);
    return s.substr(a, b - a);
}

static bool has(const std::string &s, const char *needle) { return s.find(needle) != std::string::npos; }

void test_pin_listen_restarts_rx(void)
{
    const std::string c = repo_slurp("src/command_functions.cpp");
    TEST_ASSERT_TRUE(has(between(c, "(char*)\"listen \")", "[MC5];listen;%d"), "rxRestartNow();"));
    TEST_ASSERT_TRUE(has(between(c, "// listen with the new word", "return;"), "rxRestartNow();"));
    TEST_ASSERT_TRUE(has(c, "const unsigned long t = millis() - csma_timeout;\n    iReceiveTimeOutTime = t ? t : 1;"));
    // ESP32: restart at once, the RX timeout would be put off while the chip still reports the cut-off reception
    TEST_ASSERT_TRUE(has(between(c, "#if defined(ESP32)\nstatic void rxRestartNow(void)", "#elif MC5_NRF"), "if(!serialLoraTxBusy())"));
    TEST_ASSERT_TRUE(has(between(c, "#if defined(ESP32)\nstatic void rxRestartNow(void)", "#elif MC5_NRF"), "loraRxRearmAfterScan();"));
    // RXCMD-01: --txfreq, --txbw, --txsf, --txcr and --txpower too, in every ESP32 build
    TEST_ASSERT_TRUE(has(between(c, "static void applyRadioSettings(void)\n{", "\n}\n"), "lora_setchip_meshcom();\n#ifdef ESP32\n    rxRestartNow();"));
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
    RUN_TEST(test_pin_listen_restarts_rx);
    return UNITY_END();
}
