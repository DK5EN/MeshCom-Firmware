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
    return UNITY_END();
}
