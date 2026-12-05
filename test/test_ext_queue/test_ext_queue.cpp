// F2-14 regression: writer of the deferred sendExtern ring must check `used`
// before touching the slot (specs/tla/extqueue.tla Fix="check").
// Define EXTQ_OLD_WRITER to run against the pre-fix writer (never reads used):
// test_full_ring_not_overwritten then fails.
#include <unity.h>
#include <atomic>
#include <string.h>
#include <stdint.h>
#include "ext_queue_core.h"
#include "extern_ack_queue.h"

struct Slot { uint8_t buf[8]; std::atomic<bool> used{false}; };
static Slot q[2];
static int wr;
static uint32_t drops;

#ifdef EXTQ_OLD_WRITER
template <typename F> static bool put(F f) {
    Slot *e = &q[wr]; f(e); e->used.store(true, std::memory_order_release);
    wr = (wr + 1) % 2; return true;
}
#else
template <typename F> static bool put(F f) { return extQueueWrite(q, 2, wr, drops, f); }
#endif

void setUp() { for (auto &s : q) { memset(s.buf, 0, 8); s.used = false; } wr = 0; drops = 0; }
void tearDown() {}

static bool putId(uint8_t id) { return put([&](Slot *s) { memset(s->buf, id, 8); }); }

void test_fill_two_then_ok() {
    TEST_ASSERT_TRUE(putId(1)); TEST_ASSERT_TRUE(putId(2));
    TEST_ASSERT_EQUAL(0, wr); TEST_ASSERT_EQUAL_UINT32(0, drops);
}
void test_full_ring_not_overwritten() {
    putId(1); putId(2);
    TEST_ASSERT_FALSE(putId(3));                 // burst frame 3: ring full
    TEST_ASSERT_EQUAL_UINT8(1, q[0].buf[0]);     // slot 0 still frame 1, untouched
    TEST_ASSERT_EQUAL_UINT8(1, q[0].buf[7]);
    TEST_ASSERT_EQUAL_UINT32(1, drops);          // counted, not silent
    TEST_ASSERT_EQUAL(0, wr);                    // wr not advanced on drop
}
void test_burst_of_five() {
    for (uint8_t i = 1; i <= 5; i++) putId(i);
    TEST_ASSERT_EQUAL_UINT32(3, drops);
}
void test_reader_frees_slot() {
    putId(1); putId(2); putId(3);
    q[0].used.store(false);                      // flush consumed slot 0
    TEST_ASSERT_TRUE(putId(4));
    TEST_ASSERT_EQUAL_UINT8(4, q[0].buf[0]);
    TEST_ASSERT_EQUAL(1, wr);
}

// ---- EXTUDP-STATUS-01 W1-A: deferred ack ring (src/extern_ack_queue.h, D7) ----
static ExternAckSlot aq[EXTERN_ACK_RING_N];
static int awr, ard;
static uint32_t adrops;

static void ackReset() {
    for (auto &s : aq) s.used = false;
    awr = 0; ard = 0; adrops = 0;
}
static bool ackPut(uint32_t id, uint8_t st, const char *from, const char *via) {
    return externAckEnqueue(aq, EXTERN_ACK_RING_N, awr, adrops, id, st, from, via);
}
struct Got { uint32_t id; uint8_t st; char from[ACK_ATTR_CALL_MAX + 1]; char via[8]; };
static Got got[8];
static int ngot;
static int ackDrain() {
    ngot = 0;
    return externAckDrain(aq, EXTERN_ACK_RING_N, ard, [](const ExternAckSlot &s) {
        Got &g = got[ngot++];
        g.id = s.msg_id; g.st = s.status;
        memcpy(g.from, s.from, sizeof(g.from)); memcpy(g.via, s.via, sizeof(g.via));
    });
}

void test_ack_ring_has_four_slots() {
    TEST_ASSERT_EQUAL(4, EXTERN_ACK_RING_N);
}
void test_ack_ring_fifo_order() {
    ackReset();
    TEST_ASSERT_TRUE(ackPut(1, 0, "A", "lora"));
    TEST_ASSERT_TRUE(ackPut(2, 1, "B", "lora"));
    TEST_ASSERT_TRUE(ackPut(3, 3, "C", "udp"));
    TEST_ASSERT_EQUAL(3, ackDrain());
    TEST_ASSERT_EQUAL_UINT32(1, got[0].id); TEST_ASSERT_EQUAL_UINT32(2, got[1].id);
    TEST_ASSERT_EQUAL_UINT32(3, got[2].id);
    TEST_ASSERT_EQUAL_UINT8(3, got[2].st);
    TEST_ASSERT_EQUAL_STRING("C", got[2].from);
    TEST_ASSERT_EQUAL_STRING("udp", got[2].via);
}
void test_ack_ring_fifth_drops_and_counts() {
    ackReset();
    for (uint32_t i = 1; i <= 4; i++) TEST_ASSERT_TRUE(ackPut(i, 1, "X", "lora"));
    TEST_ASSERT_FALSE(ackPut(5, 1, "X", "lora"));
    TEST_ASSERT_EQUAL_UINT32(1, adrops);
    TEST_ASSERT_FALSE(ackPut(6, 1, "X", "lora"));
    TEST_ASSERT_EQUAL_UINT32(2, adrops);
    TEST_ASSERT_EQUAL(4, ackDrain());
    TEST_ASSERT_EQUAL_UINT32(1, got[0].id);          // oldest kept, newest dropped
    TEST_ASSERT_EQUAL_UINT32(4, got[3].id);
}
void test_ack_ring_from_truncated_to_call_max() {
    ackReset();
    ackPut(1, 1, "ABCDEFGHIJKLMNOP", "lora");        // 16 chars
    ackDrain();
    TEST_ASSERT_EQUAL(ACK_ATTR_CALL_MAX, (int)strlen(got[0].from));
    TEST_ASSERT_EQUAL_STRING("ABCDEFGHIJ", got[0].from);
    TEST_ASSERT_EQUAL_CHAR('\0', got[0].from[ACK_ATTR_CALL_MAX]);
    // NULL from / via become empty strings
    ackPut(2, 1, nullptr, nullptr);
    ackDrain();
    TEST_ASSERT_EQUAL_STRING("", got[0].from);
    TEST_ASSERT_EQUAL_STRING("", got[0].via);
    // via longer than its field is truncated and terminated
    ackPut(3, 1, "A", "toolonglonglong");
    ackDrain();
    TEST_ASSERT_EQUAL(7, (int)strlen(got[0].via));
}
void test_ack_ring_drain_clears_used_and_reuses_slot() {
    ackReset();
    for (uint32_t i = 1; i <= 4; i++) ackPut(i, 1, "X", "lora");
    TEST_ASSERT_EQUAL(4, ackDrain());
    for (auto &s : aq) TEST_ASSERT_FALSE(s.used.load());
    TEST_ASSERT_EQUAL(0, ackDrain());                // empty ring drains nothing
    TEST_ASSERT_TRUE(ackPut(9, 4, "Y", "lora"));     // slot reused, no drop
    TEST_ASSERT_EQUAL_UINT32(0, adrops);
    TEST_ASSERT_EQUAL(1, ackDrain());
    TEST_ASSERT_EQUAL_UINT32(9, got[0].id);
    TEST_ASSERT_EQUAL_UINT8(4, got[0].st);
}
void test_ack_ring_wraps_over_many_cycles() {
    ackReset();
    uint32_t next = 1, want = 1;
    for (int round = 0; round < 7; round++) {
        for (int k = 0; k < 3; k++) TEST_ASSERT_TRUE(ackPut(next++, 1, "X", "lora"));
        TEST_ASSERT_EQUAL(3, ackDrain());
        for (int k = 0; k < 3; k++) TEST_ASSERT_EQUAL_UINT32(want++, got[k].id);
    }
    TEST_ASSERT_EQUAL_UINT32(0, adrops);
}
int main() {
    UNITY_BEGIN();
    RUN_TEST(test_fill_two_then_ok); RUN_TEST(test_full_ring_not_overwritten);
    RUN_TEST(test_burst_of_five); RUN_TEST(test_reader_frees_slot);
    RUN_TEST(test_ack_ring_has_four_slots); RUN_TEST(test_ack_ring_fifo_order);
    RUN_TEST(test_ack_ring_fifth_drops_and_counts); RUN_TEST(test_ack_ring_from_truncated_to_call_max);
    RUN_TEST(test_ack_ring_drain_clears_used_and_reuses_slot); RUN_TEST(test_ack_ring_wraps_over_many_cycles);
    return UNITY_END();
}
