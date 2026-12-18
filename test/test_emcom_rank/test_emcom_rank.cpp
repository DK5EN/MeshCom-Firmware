// EMCOM rank (src/emcom_rank.h and its use in src/txring_functions.cpp), MC5-FORMAT-01.
// Built with MC5_ENABLED=1 (env:native_emcom_rank); the "flag off" case is pinned by test_txring (env:native_aprs)
// and by the pure-header checks below.
//
//   pio test -e native_emcom_rank

#include <unity.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <Arduino.h>
#include <configuration.h>
#include <loop_functions.h>
#include <loop_functions_extern.h>
#include <txring_functions.h>
#include <txring_ttl.h>
#include <csma_timing.h>
#include <aprs_functions.h>
#include <dm_stats.h>
#include <nrf52/WisBlock-API.h>

// Link stubs (same set as test/test_txring)
s_meshcom_settings meshcom_settings;
bool bDisplayInfo = false;
bool bDisplayCont = false;
bool bLORADEBUG = false;
bool bMESH = true;
int BOARD_HARDWARE = 9;
int getMOD(void) { return 3; }
void printAsciiBuffer(unsigned char *buf, int len) { (void)buf; (void)len; }

static void resetRing(void)
{
    strcpy(meshcom_settings.node_call, "DK5EN-90");
    memset(ringBuffer, 0, sizeof(ringBuffer));
    memset(retryCount, 0, sizeof(retryCount));
    memset(ringPriority, 0, sizeof(ringPriority));
    memset(ringRank, 0, sizeof(ringRank));
    memset(ringEnqueueTime, 0, sizeof(ringEnqueueTime));
    memset(ringSource, 0, sizeof(ringSource));
    memset(ringNeed, 0, sizeof(ringNeed));
    memset(ringAlone, 0, sizeof(ringAlone));
    memset(ringKind, 0, sizeof(ringKind));
    memset(ringRxRelay, 0, sizeof(ringRxRelay));
    memset(stat_drop_count, 0, sizeof(stat_drop_count));
    stat_queue_hwm = 0;
    mc_test_set_millis(0);
    bNBRCANCEL = false;
    bNBRRELAY = false;
    iReceiveTimeOutTime = 0;
    csma_armed_prio = 0xFF;
    csma_armed_jitter = 0;
    csma_timeout = 0;
    cad_attempt = 0;
}

// The table lives in txring_functions.cpp (static); a run of more than the window clears it, so each test starts
// with a pause of a whole window. Tests that need a given time set it after this.
static void setUp_clear_table(void)
{
    mc_test_set_millis(3000000);
    uint8_t f[40];
    size_t n = 0;
    f[n++] = MSG_TYPE_TEXT; f[n++] = 1; f[n++] = 0; f[n++] = 0; f[n++] = 0; f[n++] = 0x14;
    const char *s = "ZZ9ZZ>9999:[EMCOM] x";
    memcpy(f + n, s, strlen(s)); n += strlen(s);
    f[n++] = 0;
    int slot = addTxRingEntry(f, (uint16_t)n, RING_STATUS_READY, "t");
    if(slot >= 0) ringBuffer[slot][0] = 0;
    mc_test_set_millis(0);
}
void setUp(void) { resetRing(); setUp_clear_table(); resetRing(); }
void tearDown(void) {}

static uint16_t buildText(uint8_t *out, const char *src, const char *dst, const char *text, uint32_t id)
{
    uint16_t n = 0;
    out[n++] = MSG_TYPE_TEXT;
    out[n++] = (uint8_t)id; out[n++] = (uint8_t)(id >> 8); out[n++] = (uint8_t)(id >> 16); out[n++] = (uint8_t)(id >> 24);
    out[n++] = 0x14;
    n += (uint16_t)sprintf((char *)out + n, "%s>%s:%s", src, dst, text);
    out[n++] = 0;
    return n;
}

static int enq(const char *src, const char *dst, const char *text, uint32_t id, uint8_t status = RING_STATUS_READY,
               const char *label = "t")
{
    uint8_t f[260];
    uint16_t n = buildText(f, src, dst, text, id);
    return addTxRingEntry(f, n, status, label);
}

static int enqAck(uint32_t id)
{
    uint8_t f[16] = { MSG_TYPE_ACK, (uint8_t)id, (uint8_t)(id >> 8), (uint8_t)(id >> 16), (uint8_t)(id >> 24), 0x84, 1, 2, 3, 4 };
    return addTxRingEntry(f, 10, RING_STATUS_READY, "t");
}

static uint32_t slotId(int slot)
{
    return (uint32_t)ringBuffer[slot][3] | ((uint32_t)ringBuffer[slot][4] << 8) | ((uint32_t)ringBuffer[slot][5] << 16) |
           ((uint32_t)ringBuffer[slot][6] << 24);
}

// take the next slot, return its message id, free it; 0 when none
static uint32_t popId(void)
{
    int s = getNextTxSlot();
    if(s < 0) return 0;
    uint32_t id = slotId(s);
    ringBuffer[s][0] = 0;
    return id;
}

void test_order_mixed_frames(void)
{
    enq("DK1AAA", "*", "hello", 10);                                         // class 2
    enq("DK1AAA", "DK2BBB-1", "dm text", 11);                                // class 1
    enq("DK1AAA", "9999", "[EMCOM] normal", 12);                             // EMCOM
    enq("DK1AAA", "9999", "[EMCOM!] urgent", 13);                            // EMCOM urgent
    enq("DK9ZZZ", "9999", "relayed", 14, RING_STATUS_DONE, "rx_relay");      // class 3
    enqAck(15);
    TEST_ASSERT_EQUAL_HEX32(15, popId());   // ACK
    TEST_ASSERT_EQUAL_HEX32(13, popId());   // urgent
    TEST_ASSERT_EQUAL_HEX32(12, popId());   // EMCOM
    TEST_ASSERT_EQUAL_HEX32(11, popId());   // class 1 DM
    TEST_ASSERT_EQUAL_HEX32(10, popId());   // class 2
    TEST_ASSERT_EQUAL_HEX32(14, popId());   // relay
    TEST_ASSERT_EQUAL_HEX32(0, popId());
}

void test_same_rank_is_fifo(void)
{
    mc_test_set_millis(100); enq("DK1AAA", "9999", "[EMCOM] a", 21);
    mc_test_set_millis(200); enq("DK1AAA", "9999", "[EMCOM] b", 22);
    TEST_ASSERT_EQUAL_HEX32(21, popId());
    TEST_ASSERT_EQUAL_HEX32(22, popId());
}

void test_own_vs_relayed_timing(void)
{
    int own_dm = enq("DK1AAA", "DK2BBB-1", "[EMCOM] dm", 31);
    int own_grp = enq("DK1AAA", "9999", "[EMCOM] grp", 32);
    int rel = enq("DK3CCC", "9999", "[EMCOM] relay", 33, RING_STATUS_DONE, "rx_relay");
    int rel_plain = enq("DK3CCC", "9999", "plain relay", 34, RING_STATUS_DONE, "rx_relay");
    TEST_ASSERT_EQUAL(MSG_PRIO_CRITICAL, txRingTimingPrio(own_dm));
    TEST_ASSERT_EQUAL(MSG_PRIO_HIGH, txRingTimingPrio(own_grp));
    TEST_ASSERT_EQUAL(MSG_PRIO_HIGH, txRingTimingPrio(rel));          // not class 1 and not class 3
    TEST_ASSERT_EQUAL(MSG_PRIO_NORMAL, ringPriority[rel]);            // class for counters and TTL unchanged
    TEST_ASSERT_EQUAL(MSG_PRIO_NORMAL, txRingTimingPrio(rel_plain));
    TEST_ASSERT_EQUAL(RING_TTL_RELAY_MS,
                      txRingTtlMs(ringPriority[rel], ringBuffer[rel][1], false, ringBuffer[rel][2]));   // not shorter
}

void test_cap_five_then_none(void)
{
    int slot[7];
    for(int i = 0; i < 6; i++)
    {
        slot[i] = enq("DK1AAA", "9999", "[EMCOM] msg", 100 + i);
        mc_test_set_millis(1000 * (i + 1));
    }
    for(int i = 0; i < 5; i++) TEST_ASSERT_EQUAL(EMCOM_RANK_EMCOM, ringRank[slot[i]]);
    TEST_ASSERT_EQUAL(EMCOM_RANK_NONE, ringRank[slot[5]]);
    TEST_ASSERT_EQUAL(MSG_PRIO_HIGH, ringPriority[slot[5]]);       // queued like any group text, not dropped
    TEST_ASSERT_EQUAL_UINT8(MSG_TYPE_TEXT, ringBuffer[slot[5]][2]);
    // the sixth is behind the five, and behind nothing else here
    for(int i = 0; i < 5; i++) TEST_ASSERT_EQUAL_HEX32(100 + i, popId());
    TEST_ASSERT_EQUAL_HEX32(105, popId());
}

void test_repeat_of_same_id_counts_once(void)
{
    for(int i = 0; i < 4; i++) enq("DK1AAA", "9999", "[EMCOM] x", 200 + i);
    int again = enq("DK1AAA", "9999", "[EMCOM] x", 203);                 // repeat of id 203
    TEST_ASSERT_EQUAL(EMCOM_RANK_EMCOM, ringRank[again]);
    int fifth = enq("DK1AAA", "9999", "[EMCOM] y", 204);                 // 5th distinct
    int sixth = enq("DK1AAA", "9999", "[EMCOM] z", 205);
    TEST_ASSERT_EQUAL(EMCOM_RANK_EMCOM, ringRank[fifth]);
    TEST_ASSERT_EQUAL(EMCOM_RANK_NONE, ringRank[sixth]);
}

void test_window_expiry(void)
{
    for(int i = 0; i < 5; i++) enq("DK1AAA", "9999", "[EMCOM] a", 300 + i);
    mc_test_set_millis(599000);
    TEST_ASSERT_EQUAL(EMCOM_RANK_NONE, ringRank[enq("DK1AAA", "9999", "[EMCOM] a", 310)]);
    mc_test_set_millis(601000);
    TEST_ASSERT_EQUAL(EMCOM_RANK_EMCOM, ringRank[enq("DK1AAA", "9999", "[EMCOM] a", 311)]);
}

void test_millis_wrap(void)
{
    mc_test_set_millis(0xFFFFFFFFUL - 5000);
    for(int i = 0; i < 5; i++) enq("DK1AAA", "9999", "[EMCOM] a", 400 + i);
    mc_test_set_millis(3000);                       // wrapped, 8 s later
    TEST_ASSERT_EQUAL(EMCOM_RANK_NONE, ringRank[enq("DK1AAA", "9999", "[EMCOM] a", 410)]);
    mc_test_set_millis(0xFFFFFFFFUL - 5000 + 601000UL);   // 10 min later, across the wrap
    TEST_ASSERT_EQUAL(EMCOM_RANK_EMCOM, ringRank[enq("DK1AAA", "9999", "[EMCOM] a", 411)]);
}

void test_long_text_counts_once(void)
{
    int a = enq("DK1AAA", "9999", "[EMCOM] (1/3) one", 500);
    int b = enq("DK1AAA", "9999", "[EMCOM] (2/3) two", 501);
    int c = enq("DK1AAA", "9999", "[EMCOM] (3/3) three", 502);
    TEST_ASSERT_EQUAL(EMCOM_RANK_EMCOM, ringRank[a]);
    TEST_ASSERT_EQUAL(EMCOM_RANK_EMCOM, ringRank[b]);
    TEST_ASSERT_EQUAL(EMCOM_RANK_EMCOM, ringRank[c]);
    for(int i = 0; i < 4; i++)                        // 1 + 4 = 5 messages: all ranked, the sixth is not
        TEST_ASSERT_EQUAL(EMCOM_RANK_EMCOM, ringRank[enq("DK1AAA", "9999", "[EMCOM] s", 600 + i)]);
    TEST_ASSERT_EQUAL(EMCOM_RANK_NONE, ringRank[enq("DK1AAA", "9999", "[EMCOM] s", 700)]);
    // a part of the group seen again (relay copy or repeat) still counts as the same message
    TEST_ASSERT_EQUAL(EMCOM_RANK_EMCOM, ringRank[enq("DK1AAA", "9999", "[EMCOM] (2/3) two", 501)]);
}

void test_two_senders_independent(void)
{
    for(int i = 0; i < 6; i++) enq("DK1AAA", "9999", "[EMCOM] a", 800 + i);
    for(int i = 0; i < 5; i++)
        TEST_ASSERT_EQUAL(EMCOM_RANK_EMCOM, ringRank[enq("DK2BBB-2", "9999", "[EMCOM] b", 900 + i)]);
}

void test_near_misses_get_no_rank(void)
{
    const char *t[] = { "[emcom] low", "x [EMCOM] mid", "[EMCOM]nospace", " [EMCOM] lead", "[EMCOM!x] a" };
    for(unsigned i = 0; i < sizeof(t) / sizeof(t[0]); i++)
    {
        int s = enq("DK1AAA", "9999", t[i], 1000 + i);
        TEST_ASSERT_GREATER_OR_EQUAL(0, s);
        TEST_ASSERT_EQUAL_MESSAGE(EMCOM_RANK_NONE, ringRank[s], t[i]);
    }
    TEST_ASSERT_EQUAL(EMCOM_RANK_NONE, ringRank[enq("DK1AAA", "9999", "[EMCOM] ", 1100)]);
}

void test_kiss_frames_unchanged(void)
{
    int s = enq("DK1AAA", "9999", "[EMCOM] via kiss", 1200, RING_STATUS_READY, "kiss_msg");
    TEST_ASSERT_EQUAL(MSG_PRIO_KISS, ringPriority[s]);
    TEST_ASSERT_EQUAL(EMCOM_RANK_NONE, ringRank[s]);
}

void test_non_text_frames_get_no_rank(void)
{
    int a = enqAck(1300);
    TEST_ASSERT_EQUAL(EMCOM_RANK_NONE, ringRank[a]);
}

void test_retry_keeps_rank(void)
{
    int s = enq("DK1AAA", "DK2BBB-1", "[EMCOM!] dm{123", 1400);
    TEST_ASSERT_EQUAL(EMCOM_RANK_URGENT, ringRank[s]);
    ringBuffer[s][1] = RING_STATUS_SENT;
    uint8_t f[260];
    uint16_t n = buildText(f, "DK1AAA", "DK2BBB-1", "[EMCOM!] dm{123", 1400);
    TEST_ASSERT_TRUE(txRingRearmRetry(s, f, n, RING_STATUS_SENT));
    TEST_ASSERT_EQUAL(RING_STATUS_READY, ringBuffer[s][1]);
    TEST_ASSERT_EQUAL(EMCOM_RANK_URGENT, ringRank[s]);
}

void test_reused_slot_loses_rank(void)
{
    int s = enq("DK1AAA", "9999", "[EMCOM] a", 1500);
    TEST_ASSERT_EQUAL(EMCOM_RANK_EMCOM, ringRank[s]);
    ringBuffer[s][0] = 0;
    int t = enq("DK1AAA", "9999", "plain", 1501);
    TEST_ASSERT_EQUAL(s, t);
    TEST_ASSERT_EQUAL(EMCOM_RANK_NONE, ringRank[t]);
}

// ---- eviction with a full pool
static void fillWith(const char *text, bool emcom, uint32_t base)
{
    for(int i = 0; i < MAX_RING; i++)
    {
        char src[12];
        snprintf(src, sizeof(src), "DK%dXX", i % 10);          // spread over senders: the cap is per sender
        char src2[16];
        snprintf(src2, sizeof(src2), "%s%d", src, i / 10);
        int s = enq(src2, "9999", text, base + i);
        TEST_ASSERT_GREATER_OR_EQUAL(0, s);
        if(emcom) TEST_ASSERT_NOT_EQUAL(EMCOM_RANK_NONE, ringRank[s]);
    }
}

void test_evict_plain_group_for_emcom(void)
{
    fillWith("plain group", false, 2000);
    int s = enq("DK1AAA", "9999", "[EMCOM] help", 2100);
    TEST_ASSERT_GREATER_OR_EQUAL(0, s);
    TEST_ASSERT_EQUAL(EMCOM_RANK_EMCOM, ringRank[s]);
    TEST_ASSERT_EQUAL_HEX32(2100, popId());
}

void test_evict_class1_dm_before_emcom_and_ack_last(void)
{
    // a pool of own class 1 DMs: an EMCOM group text (class 2) takes a place, as it outranks them
    for(int i = 0; i < MAX_RING; i++) enq("DK1AAA", "DK2BBB-1", "dm", 2200 + i);
    TEST_ASSERT_EQUAL(RING_ENQUEUE_FULL, enqAck(2299));   // an ACK is sent first but never pushes a waiting DM out
    int s = enq("DK3CCC", "9999", "[EMCOM] help", 2300);
    TEST_ASSERT_GREATER_OR_EQUAL(0, s);
    TEST_ASSERT_EQUAL_HEX32(2300, popId());
}

void test_full_of_emcom_plain_frame_is_dropped_urgent_evicts(void)
{
    fillWith("[EMCOM] x", true, 2400);
    TEST_ASSERT_EQUAL(RING_ENQUEUE_FULL, enq("DK9ZZ", "DK2BBB-1", "plain dm", 2500));
    TEST_ASSERT_EQUAL(RING_ENQUEUE_FULL, enq("DK9ZZ", "9999", "[EMCOM] same rank", 2501));   // same rank: no eviction
    int u = enq("DK9ZZ", "9999", "[EMCOM!] urgent", 2502);
    TEST_ASSERT_GREATER_OR_EQUAL(0, u);
    TEST_ASSERT_EQUAL_HEX32(2502, popId());
    // an ACK still outranks EMCOM
    int a = enqAck(2503);
    TEST_ASSERT_GREATER_OR_EQUAL(0, a);
    TEST_ASSERT_EQUAL_HEX32(2503, popId());
}

// ---- pure header
void test_pure_flag_off_is_old_order(void)
{
    for(uint8_t p = 1; p <= 6; p++)
    {
        TEST_ASSERT_EQUAL(p, emcomOrderKey(false, EMCOM_RANK_URGENT, p, true));
        TEST_ASSERT_EQUAL(p, emcomTimingPrio(false, EMCOM_RANK_EMCOM, p));
    }
}

void test_pure_table_full_replaces_oldest_sender(void)
{
    EmcomTable t;
    emcomTableInit(&t);
    bool hit;
    uint32_t now = 10000;
    for(int k = 0; k < 5; k++)
        TEST_ASSERT_TRUE(emcomCapAdmit(&t, "AA1AAA", 6, (uint16_t)(k + 1), now, &hit));
    TEST_ASSERT_FALSE(emcomCapAdmit(&t, "AA1AAA", 6, 99, now, &hit));
    TEST_ASSERT_TRUE(hit);
    TEST_ASSERT_FALSE(emcomCapAdmit(&t, "AA1AAA", 6, 98, now, &hit));
    TEST_ASSERT_FALSE(hit);                           // one log line per burst
    for(int i = 0; i < EMCOM_SENDERS; i++)            // eight more senders push AA1AAA out
    {
        now += 1000;
        char c[8];
        snprintf(c, sizeof(c), "BB%dBBB", i);
        TEST_ASSERT_TRUE(emcomCapAdmit(&t, c, 6, 1, now, &hit));
    }
    TEST_ASSERT_TRUE(emcomCapAdmit(&t, "AA1AAA", 6, 77, now + 1000, &hit));   // fresh budget
    TEST_ASSERT_TRUE(sizeof(EmcomTable) < 250);
}

void test_pure_idle_longer_than_window_clears(void)
{
    EmcomTable t;
    emcomTableInit(&t);
    bool hit;
    for(int k = 0; k < 5; k++) emcomCapAdmit(&t, "AA1AAA", 6, (uint16_t)(k + 1), 1000, &hit);
    // idle for 30 hours: 16 bit ticks would have wrapped
    TEST_ASSERT_TRUE(emcomCapAdmit(&t, "AA1AAA", 6, 50, 1000 + 30UL * 3600 * 1000, &hit));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_order_mixed_frames);
    RUN_TEST(test_same_rank_is_fifo);
    RUN_TEST(test_own_vs_relayed_timing);
    RUN_TEST(test_cap_five_then_none);
    RUN_TEST(test_repeat_of_same_id_counts_once);
    RUN_TEST(test_window_expiry);
    RUN_TEST(test_millis_wrap);
    RUN_TEST(test_long_text_counts_once);
    RUN_TEST(test_two_senders_independent);
    RUN_TEST(test_near_misses_get_no_rank);
    RUN_TEST(test_kiss_frames_unchanged);
    RUN_TEST(test_non_text_frames_get_no_rank);
    RUN_TEST(test_retry_keeps_rank);
    RUN_TEST(test_reused_slot_loses_rank);
    RUN_TEST(test_evict_plain_group_for_emcom);
    RUN_TEST(test_evict_class1_dm_before_emcom_and_ack_last);
    RUN_TEST(test_full_of_emcom_plain_frame_is_dropped_urgent_evicts);
    RUN_TEST(test_pure_flag_off_is_old_order);
    RUN_TEST(test_pure_table_full_replaces_oldest_sender);
    RUN_TEST(test_pure_idle_longer_than_window_clears);
    return UNITY_END();
}
