// The real retry ladder (src/retx_status.cpp) on the real TX ring
// (src/txring_functions.cpp) and the real BackPressure state machine.
//
//   FNK-02: own texts nobody hears must leave the ring after their retries,
//           also while the node refuses new user messages (QRT).
//   FNK-01: an own text evicted from a full ring is reported once: a DM as
//           "failed", a group text with the QTA notice.
//
// Built with MC5_ENABLED=1: only an EMCOM frame can evict a DM.
//
//   pio test -e native_retx_status

#include <unity.h>

#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

#include <Arduino.h>
#include <configuration.h>
#include <aprs_functions.h>
#include <backpressure.h>
#include <loop_functions.h>
#include <loop_functions_extern.h>
#include <txring_functions.h>
#include <nrf52/WisBlock-API.h>   // shim from test/support: s_meshcom_settings

#include "ack_attribution.h"
#include "retx_status.h"

// ---- link dependencies -----------------------------------------------------
// The ring, the ladder, the APRS codec and the dedup buffer are the real code.

s_meshcom_settings meshcom_settings;
bool bDisplayInfo = false;
bool bDisplayCont = false;
bool bDisplayRetx = false;
bool bLORADEBUG = false;
bool bMESH = true;
bool bGATEWAY = false;
int BOARD_HARDWARE = 9;
unsigned int _GW_ID = 0x12345;
uint8_t own_msg_id[MAX_RING][5];

int getMOD(void) { return 3; }
void printAsciiBuffer(unsigned char *buf, int len) { (void)buf; (void)len; }

static BackPressure s_bp(MAX_RING);
int bpCurrentState(void) { return (int)s_bp.state(); }

// own message table, as loop_functions.cpp keeps it
static int s_iOwn = 0;
int checkOwnTx(unsigned int msg_id)
{
    for(int i = 0; i < MAX_RING; i++)
    {
        const uint32_t id = (uint32_t)own_msg_id[i][0] | ((uint32_t)own_msg_id[i][1] << 8) |
                            ((uint32_t)own_msg_id[i][2] << 16) | ((uint32_t)own_msg_id[i][3] << 24);
        if(msg_id != 0 && id == msg_id)
            return i;
    }
    return -1;
}
void setOwnMsgStatus(int idx, uint8_t state) { if(idx >= 0 && idx < MAX_RING) own_msg_id[idx][4] = state; }
static void insertOwn(uint32_t id)
{
    for(int b = 0; b < 4; b++)
        own_msg_id[s_iOwn][b] = (uint8_t)(id >> (8 * b));
    own_msg_id[s_iOwn][4] = 0x00;
    s_iOwn = (s_iOwn + 1) % MAX_RING;
}

struct Failed { uint32_t id; std::string call; };
static std::vector<Failed> s_failed;       // "failed" status frames to the phone
static std::vector<std::string> s_qta;     // QTA notices, by destination

void addBLEOutBuffer(uint8_t *buffer, uint16_t len)
{
    if(len >= ACK_PHONE_BASE_LEN && buffer[0] == 0x41 && buffer[5] == ACK_STATUS_FAILED)
    {
        const uint32_t id = (uint32_t)buffer[1] | ((uint32_t)buffer[2] << 8) |
                            ((uint32_t)buffer[3] << 16) | ((uint32_t)buffer[4] << 24);
        s_failed.push_back({id, std::string((const char *)buffer + ACK_PHONE_BASE_LEN, buffer[6])});
    }
}
void externAckMirror(bool, uint32_t, uint8_t, const char *, const char *) {}
void bpNoticeEvictedText(const char *dst) { s_qta.push_back(dst); }

// ---- helpers ---------------------------------------------------------------

static uint32_t ownId(unsigned n) { return (uint32_t)((_GW_ID & 0x3FFFFF) << 10) | (n & 0x3FF); }

static uint16_t textFrame(uint8_t *buf, const char *src, const char *dst, const char *text, uint32_t id)
{
    struct aprsMessage msg;
    initAPRS(msg, ':');
    msg.msg_id = id;
    msg.max_hop = 2;
    snprintf(msg.msg_source_path, sizeof(msg.msg_source_path), "%s", src);
    snprintf(msg.msg_source_call, sizeof(msg.msg_source_call), "%s", src);
    snprintf(msg.msg_destination_path, sizeof(msg.msg_destination_path), "%s", dst);
    snprintf(msg.msg_destination_call, sizeof(msg.msg_destination_call), "%s", dst);
    snprintf(msg.msg_payload, sizeof(msg.msg_payload), "%s", text);
    return encodeAPRS(buf, msg);
}

// an own user text the way sendMessage() queues it
static int sendOwn(const char *dst, const char *text, unsigned n)
{
    uint8_t buf[UDP_TX_BUF_SIZE] = {0};
    const uint16_t len = textFrame(buf, meshcom_settings.node_call, dst, text, ownId(n));
    const int slot = addTxRingEntry(buf, len, RING_STATUS_READY, "user_msg", 0);   // 0: a reused slot starts anew
    insertOwn(ownId(n));
    return slot;
}

static void transmit(int slot)
{
    uint8_t prev = 0;
    TEST_ASSERT_TRUE(txRingBeginTx(slot, &prev));
    txRingFinishTx(slot, prev, TXRING_FIN_SENT);
}

static void transmitAll(void)
{
    for(int i = 0; i < 2 * MAX_RING; i++)
    {
        const int slot = getNextTxSlot();
        if(slot < 0)
            return;
        transmit(slot);
    }
}

// fill every free slot with ACK frames: nothing outranks them but a waiting own text
static void fillWithAcks(void)
{
    for(uint8_t i = 0; txRingDepth() < MAX_RING; i++)
    {
        uint8_t ack[12] = {0x41, i, 0x55, 0x66, 0x77, 0x84, 1, 2, 3, 4, 0, 0};
        addTxRingEntry(ack, sizeof(ack), RING_STATUS_DONE, "rx_ack_fwd");
    }
}

static void addOneAck(void)
{
    uint8_t ack[12] = {0x41, 0xEE, 0x55, 0x66, 0x77, 0x84, 1, 2, 3, 4, 0, 0};
    TEST_ASSERT_TRUE(addTxRingEntry(ack, sizeof(ack), RING_STATUS_DONE, "rx_ack_fwd") >= 0);
}

// a relayed urgent EMCOM text: the one thing that outranks a waiting DM
static void addUrgentRelay(void)
{
    uint8_t buf[UDP_TX_BUF_SIZE] = {0};
    const uint16_t len = textFrame(buf, "OE5ABC-1", "9999", "[EMCOM!] drill", 0x0BADF00D);
    TEST_ASSERT_TRUE(addTxRingEntry(buf, len, RING_STATUS_DONE, "rx_relay") >= 0);
}

void setUp(void)
{
    strcpy(meshcom_settings.node_call, "DK5EN-90");
    memset(ringBuffer, 0, sizeof(ringBuffer));
    memset(retryCount, 0, sizeof(retryCount));
    memset(ringPriority, 0, sizeof(ringPriority));
    memset(ringEnqueueTime, 0, sizeof(ringEnqueueTime));
    memset(own_msg_id, 0, sizeof(own_msg_id));
    s_iOwn = 0;
    s_bp = BackPressure(MAX_RING);
    s_failed.clear();
    s_qta.clear();
    mc_test_set_millis(0);
    updateRetransmissionStatus();   // drain what an earlier case left behind
    s_failed.clear();
    s_qta.clear();
}
void tearDown(void) {}

// ---- FNK-02 ------------------------------------------------------------------

static void test_unheard_own_texts_leave_the_ring(void)
{
    uint32_t now = 0;
    int sent = 0, dms = 0, depthMax = 0;
    bool sawQrt = false;

    // 16 own texts, one per 4 s, nobody answers; then 15 quiet minutes. All 16
    // are in the ring before the first one has used up its retries.
    for(int tick = 0; tick < 16 * 2 + 450; tick++)
    {
        now += 2000;
        mc_test_set_millis(now);
        if(tick % 2 == 0 && sent < 16)
        {
            const bool dm = (sent % 2) == 0;
            TEST_ASSERT_FALSE_MESSAGE(s_bp.refusing(), "text refused before the 16th");
            char text[24];
            snprintf(text, sizeof(text), dm ? "dm %d{%03d" : "group %d", sent, 100 + sent);
            TEST_ASSERT_TRUE(sendOwn(dm ? "DK5EN-14" : "9999", text, 100 + sent) >= 0);
            s_bp.onSend(txRingDepth(), false, now);
            sent++;
            dms += dm ? 1 : 0;
        }
        transmitAll();
        updateRetransmissionStatus();
        s_bp.poll(txRingDepth(), now);
        sawQrt = sawQrt || s_bp.state() == BP_QRT;
        if(txRingDepth() > depthMax)
            depthMax = txRingDepth();
    }

    TEST_ASSERT_TRUE_MESSAGE(sawQrt, "the scenario must reach QRT");
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, txRingDepth(), "parked own texts never leave the ring");
    TEST_ASSERT_FALSE_MESSAGE(s_bp.refusing(), "node still refuses new messages");
    TEST_ASSERT_TRUE(sendOwn("9999", "after", 500) >= 0);

    TEST_ASSERT_EQUAL_INT(dms, (int)s_failed.size());   // every DM, once
    for(int i = 0; i < 16; i += 2)
    {
        int hits = 0;
        for(const Failed &f : s_failed)
            hits += f.id == ownId(100 + i) ? 1 : 0;
        TEST_ASSERT_EQUAL_INT(1, hits);
    }
    TEST_ASSERT_EQUAL_INT(0, (int)s_qta.size());
}

// The field case: one text per 10 s for a while. Texts are refused while the ring is at its limit, but it has to
// come down again. With the retries held back during QRT it stays at 16 for good.
static void test_steady_texts_do_not_lock_the_node(void)
{
    uint32_t now = 0;
    int offered = 0;
    for(int tick = 0; tick < 40 * 5 + 450; tick++)
    {
        now += 2000;
        mc_test_set_millis(now);
        if(tick % 5 == 0 && offered < 40)
        {
            offered++;
            if(!s_bp.refusing())
            {
                char text[24];
                snprintf(text, sizeof(text), "group %d", offered);
                TEST_ASSERT_TRUE(sendOwn("9999", text, 200 + offered) >= 0);
                s_bp.onSend(txRingDepth(), false, now);
            }
        }
        transmitAll();
        updateRetransmissionStatus();
        s_bp.poll(txRingDepth(), now);
    }
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, txRingDepth(), "parked own texts never leave the ring");
    TEST_ASSERT_FALSE_MESSAGE(s_bp.refusing(), "node still refuses new messages");
}

// ---- FNK-01 ------------------------------------------------------------------

static void test_evicted_parked_group_text_gets_one_qta(void)
{
    const int slot = sendOwn("9999", "hello", 1);
    transmit(slot);                       // parked, waiting to be heard
    fillWithAcks();
    addOneAck();                          // evicts the group text
    updateRetransmissionStatus();
    updateRetransmissionStatus();

    TEST_ASSERT_EQUAL_INT(1, (int)s_qta.size());
    TEST_ASSERT_EQUAL_STRING("9999", s_qta[0].c_str());
    TEST_ASSERT_EQUAL_INT(0, (int)s_failed.size());
}

static void test_evicted_dm_gets_one_failed(void)
{
    sendOwn("DK5EN-14", "hello{007", 7);  // still queued
    fillWithAcks();
    addUrgentRelay();
    updateRetransmissionStatus();
    updateRetransmissionStatus();

    TEST_ASSERT_EQUAL_INT(1, (int)s_failed.size());
    TEST_ASSERT_EQUAL_HEX32(ownId(7), s_failed[0].id);
    TEST_ASSERT_EQUAL_STRING("DK5EN-14", s_failed[0].call.c_str());
    TEST_ASSERT_EQUAL_HEX8(0x03, own_msg_id[checkOwnTx(ownId(7))][4]);
    TEST_ASSERT_EQUAL_INT(0, (int)s_qta.size());
}

static void test_two_evictions_before_the_loop_are_both_reported(void)
{
    sendOwn("9999", "one", 1);
    sendOwn("262", "two", 2);
    fillWithAcks();
    addOneAck();
    mc_test_set_millis(10);
    addOneAck();
    updateRetransmissionStatus();

    TEST_ASSERT_EQUAL_INT(2, (int)s_qta.size());
    TEST_ASSERT_EQUAL_STRING("9999", s_qta[0].c_str());
    TEST_ASSERT_EQUAL_STRING("262", s_qta[1].c_str());
}

static void test_evicted_text_that_already_arrived_is_silent(void)
{
    const int slot = sendOwn("9999", "heard", 3);
    transmit(slot);
    setOwnMsgStatus(checkOwnTx(ownId(3)), 0x01);
    fillWithAcks();
    addOneAck();
    updateRetransmissionStatus();
    TEST_ASSERT_EQUAL_INT(0, (int)s_qta.size());

    setUp();
    sendOwn("DK5EN-14", "acked{004", 4);
    setOwnMsgStatus(checkOwnTx(ownId(4)), 0x02);
    fillWithAcks();
    addUrgentRelay();
    updateRetransmissionStatus();
    TEST_ASSERT_EQUAL_INT(0, (int)s_failed.size());
}

static void test_foreign_text_and_own_service_text_are_silent(void)
{
    uint8_t buf[UDP_TX_BUF_SIZE] = {0};
    const uint16_t len = textFrame(buf, "OE5ABC-1", "9999", "relayed", 0x01020304);
    TEST_ASSERT_TRUE(addTxRingEntry(buf, len, RING_STATUS_DONE, "rx_relay") >= 0);
    fillWithAcks();
    addOneAck();                          // evicts the relay
    updateRetransmissionStatus();
    TEST_ASSERT_EQUAL_INT(0, (int)s_qta.size());

    setUp();
    sendOwn("*", "{CET}2026-12-24 10:00:00", 5);
    fillWithAcks();
    addOneAck();
    updateRetransmissionStatus();
    TEST_ASSERT_EQUAL_INT(0, (int)s_qta.size());
    TEST_ASSERT_EQUAL_INT(0, (int)s_failed.size());
}

// an evicted retry copy carries another id: the user knows the first one
static void test_evicted_retry_copy_is_reported_with_the_first_id(void)
{
    const int slot = sendOwn("DK5EN-14", "hello{007", 7);
    transmit(slot);
    for(int tick = 0; tick < 25 && ringBuffer[slot][1] != RING_STATUS_READY; tick++)
        updateRetransmissionStatus();
    TEST_ASSERT_EQUAL_HEX8(RING_STATUS_READY, ringBuffer[slot][1]);
    TEST_ASSERT_TRUE(extractRingMsgId(slot) != ownId(7));
    fillWithAcks();
    addUrgentRelay();
    updateRetransmissionStatus();
    TEST_ASSERT_EQUAL_INT(1, (int)s_failed.size());
    TEST_ASSERT_EQUAL_HEX32(ownId(7), s_failed[0].id);
}

// nobody typed these: telemetry, a remote command and its reply
static void test_evicted_machine_texts_are_silent(void)
{
    uint8_t buf[UDP_TX_BUF_SIZE] = {0};
    uint16_t len = textFrame(buf, meshcom_settings.node_call, "100001", "T#001,1,2,3,4,5", ownId(20));
    TEST_ASSERT_TRUE(addTxRingEntry(buf, len, RING_STATUS_DONE, "telemetry") >= 0);
    fillWithAcks();
    addOneAck();
    updateRetransmissionStatus();
    TEST_ASSERT_EQUAL_INT(0, (int)s_qta.size());

    const char *const rm[] = {"RM1 42 status 0123456789abcdef", "RM1 42 ok sent 0123456789abcdef"};
    for(const char *text : rm)
    {
        setUp();
        sendOwn("DK5EN-14", text, 21);
        fillWithAcks();
        addUrgentRelay();
        updateRetransmissionStatus();
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, (int)s_failed.size(), text);
    }
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_unheard_own_texts_leave_the_ring);
    RUN_TEST(test_steady_texts_do_not_lock_the_node);
    RUN_TEST(test_evicted_parked_group_text_gets_one_qta);
    RUN_TEST(test_evicted_dm_gets_one_failed);
    RUN_TEST(test_two_evictions_before_the_loop_are_both_reported);
    RUN_TEST(test_evicted_text_that_already_arrived_is_silent);
    RUN_TEST(test_foreign_text_and_own_service_text_are_silent);
    RUN_TEST(test_evicted_retry_copy_is_reported_with_the_first_id);
    RUN_TEST(test_evicted_machine_texts_are_silent);
    return UNITY_END();
}
