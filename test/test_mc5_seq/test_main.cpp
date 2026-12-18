// Host test for src/mc5_seq.h (MC5-PIGGY-01 wave 2): the decisions of the MeshCom 5 send phase.
//
//   pio test -e native_mc5_seq

#include <unity.h>

#include <stdint.h>

#include <mc5_seq.h>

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
    return UNITY_END();
}
