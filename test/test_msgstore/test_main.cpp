// Native Testsuite fuer den Store-Node-Kern (docs/dm-stage3-wave-plan-
// 20260914.md, stage 3). Fake MsgStoreEnv: settable clock, a scripted
// heard table, bp/util knobs, deterministic random_between(lo,..)=lo and
// a deliver() that records calls and can be told to fail.
//
//   pio test -e native -f test_msgstore

#include <unity.h>

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <string>

#include <Arduino.h>

#include <msgstore_api.h>

// ------------------------------------------------------------- fake env

static uint32_t g_now = 0;
static char     g_own[MSGSTORE_CALL_MAX] = "DK5EN";

struct HeardEntry
{
    char    call[MSGSTORE_CALL_MAX];
    int32_t age_ms;
};
static HeardEntry g_heard[8];
static int        g_heard_count = 0;

static int     g_bp   = 0;
static uint8_t g_util = 0;

static int      g_deliver_calls  = 0;
static bool     g_deliver_result = true;
static char     g_deliver_last_src[MSGSTORE_CALL_MAX];
static char     g_deliver_last_dst[MSGSTORE_CALL_MAX];
static uint16_t g_deliver_last_nnn = 0;
static char     g_deliver_last_payload[MSGSTORE_PAYLOAD_MAX + 1];

// F4 re-entrancy fixture: when set, fakeDeliver() calls msgstoreOnAck() for
// the exact entry it was just handed, from inside deliver() itself -- the
// same shape as the nRF52 LORA task purging a slot while the loop task's
// deliver() is still mid-flight (docs/review/fable-dm-stage3-verdict-
// 20260914.md, Finding 4).
static bool g_deliver_reentrant_ack = false;

// Stage 4 fixture: a notify() fake with the same shape as fakeDeliver()
// above, minus the F4 re-entrancy hook (no test below needs it).
static int      g_notify_calls  = 0;
static bool     g_notify_result = true;
static char     g_notify_last_src[MSGSTORE_CALL_MAX];
static char     g_notify_last_dst[MSGSTORE_CALL_MAX];
static uint16_t g_notify_last_nnn = 0;

// Jitter-range fixture (verdict "Tests" remarks): normally the fake returns
// lo (exact timing in every other test); set true to check the hi bound too,
// so a swapped (lo, hi) or an off-by-one in the real glueRandomBetween()
// would show up here even though it never does in the lo-only tests above.
static bool g_random_return_hi = false;

static void heardClear(void) { g_heard_count = 0; }

static void heardSet(const char *call, int32_t age_ms)
{
    for(int i = 0; i < g_heard_count; i++)
    {
        if(strcmp(g_heard[i].call, call) == 0)
        {
            g_heard[i].age_ms = age_ms;
            return;
        }
    }
    strncpy(g_heard[g_heard_count].call, call, sizeof(g_heard[0].call) - 1);
    g_heard[g_heard_count].call[sizeof(g_heard[0].call) - 1] = 0;
    g_heard[g_heard_count].age_ms = age_ms;
    g_heard_count++;
}

// SNF-GW-02: every env callback records a violation when it runs while the
// msgstore critical section is held (msgstoreTestLockDepth() != 0). The
// section must stay free of env callbacks (clock, own call, random source,
// gates, deliver, notify); tearDown() asserts the flag stayed clear.
static int g_lock_violations = 0;
static void lockProbe(void)
{
    if(msgstoreTestLockDepth() != 0)
        g_lock_violations++;
}

static uint32_t fakeNowMs(void) { lockProbe(); return g_now; }
static const char *fakeOwnCall(void) { lockProbe(); return g_own; }

static int32_t fakeHeardAgeMs(const char *call)
{
    lockProbe();
    if(call == NULL)
        return -1;
    for(int i = 0; i < g_heard_count; i++)
        if(strcmp(g_heard[i].call, call) == 0)
            return g_heard[i].age_ms;
    return -1;
}

static int     fakeBpState(void) { lockProbe(); return g_bp; }
static uint8_t fakeUtilPct(void) { lockProbe(); return g_util; }

// Deterministic: the low end of the range by default, so ladder timing in
// the tests is exact instead of merely bounded; g_random_return_hi flips it
// to the high end for the one test that pins the upper edge.
static uint32_t fakeRandomBetween(uint32_t lo, uint32_t hi) { lockProbe(); return g_random_return_hi ? hi : lo; }

static bool fakeDeliver(const struct MsgStoreEntry *e)
{
    lockProbe();
    g_deliver_calls++;
    if(e != NULL)
    {
        strncpy(g_deliver_last_src, e->src, sizeof(g_deliver_last_src) - 1);
        g_deliver_last_src[sizeof(g_deliver_last_src) - 1] = 0;
        strncpy(g_deliver_last_dst, e->dst, sizeof(g_deliver_last_dst) - 1);
        g_deliver_last_dst[sizeof(g_deliver_last_dst) - 1] = 0;
        g_deliver_last_nnn = e->nnn;
        strncpy(g_deliver_last_payload, e->payload, sizeof(g_deliver_last_payload) - 1);
        g_deliver_last_payload[sizeof(g_deliver_last_payload) - 1] = 0;

        // F4 fixture: mutate the very slot deliver() was just handed, from
        // inside deliver() -- e.g. the ack for this DM arrives and is
        // processed by the LORA task while the loop task is still building
        // the delivery frame.
        if(g_deliver_reentrant_ack)
            msgstoreOnAck(e->dst, e->src, e->nnn);
    }
    return g_deliver_result;
}

static void fakeLog(const char *line) { lockProbe(); (void)line; }

// Stage 4: records the entry it was handed (same shape as fakeDeliver()) and
// answers g_notify_result -- so "notify() false retries" (verdict-precedent
// on deliver()) and the exact entry fields can both be asserted.
static bool fakeNotify(const struct MsgStoreEntry *e)
{
    lockProbe();
    g_notify_calls++;
    if(e != NULL)
    {
        strncpy(g_notify_last_src, e->src, sizeof(g_notify_last_src) - 1);
        g_notify_last_src[sizeof(g_notify_last_src) - 1] = 0;
        strncpy(g_notify_last_dst, e->dst, sizeof(g_notify_last_dst) - 1);
        g_notify_last_dst[sizeof(g_notify_last_dst) - 1] = 0;
        g_notify_last_nnn = e->nnn;
    }
    return g_notify_result;
}

static const struct MsgStoreEnv g_env = {
    fakeNowMs, fakeOwnCall, fakeHeardAgeMs, fakeBpState, fakeUtilPct,
    fakeRandomBetween, fakeDeliver, fakeLog, fakeNotify
};

void setUp(void)
{
    msgstoreReset();
    msgstoreInit(&g_env);
    msgstoreTestLockStatsReset();
    g_lock_violations = 0;

    g_now = 1000;
    strcpy(g_own, "DK5EN");
    heardClear();
    g_bp   = 0;
    g_util = 0;
    g_deliver_calls  = 0;
    g_deliver_result = true;
    g_deliver_last_src[0] = 0;
    g_deliver_last_dst[0] = 0;
    g_deliver_last_nnn    = 0;
    g_deliver_last_payload[0] = 0;
    g_deliver_reentrant_ack = false;
    g_random_return_hi     = false;

    // Stage 4: default the flag off so every pre-existing (pre-stage-4) test
    // above keeps its exact ladder/delivery timing -- msgstoreStore() would
    // otherwise arm a pending notice on every single entry those tests
    // create and let it pre-empt their first ladder step. Tests that
    // exercise the notice path turn it on explicitly.
    msgstoreSetNotice(false);
    g_notify_calls  = 0;
    g_notify_result = true;
    g_notify_last_src[0] = 0;
    g_notify_last_dst[0] = 0;
    g_notify_last_nnn    = 0;
}

// SNF-GW-02: whatever a test did, every lock was released, none nested, and
// no env callback ran inside the critical section.
void tearDown(void)
{
    uint32_t enters = 0, exits = 0, dmax = 0;
    msgstoreTestLockStats(&enters, &exits, &dmax);
    TEST_ASSERT_EQUAL_UINT32(enters, exits);
    TEST_ASSERT_EQUAL_UINT32(0, msgstoreTestLockDepth());
    TEST_ASSERT_TRUE(dmax <= 1);
    TEST_ASSERT_EQUAL_INT(0, g_lock_violations);
}

// ------------------------------------------------------------ eligibility

static void test_off_mode_never_eligible(void)
{
    msgstoreConfigure(MSGSTORE_OFF, MSGSTORE_SLOTS_DEFAULT, MSGSTORE_HOLD_DEFAULT_H);
    TEST_ASSERT_FALSE(msgstoreEligible("DK5EN-9"));
    TEST_ASSERT_FALSE(msgstoreEligible(NULL));
}

static void test_own_mode_matches_any_ssid_of_base_call(void)
{
    msgstoreConfigure(MSGSTORE_OWN, MSGSTORE_SLOTS_DEFAULT, MSGSTORE_HOLD_DEFAULT_H);
    TEST_ASSERT_TRUE(msgstoreEligible("DK5EN"));
    TEST_ASSERT_TRUE(msgstoreEligible("DK5EN-9"));
    TEST_ASSERT_FALSE(msgstoreEligible("OE1XYZ"));
    TEST_ASSERT_FALSE(msgstoreEligible("OE1XYZ-9"));
}

static void test_list_mode_with_and_without_ssid(void)
{
    msgstoreConfigure(MSGSTORE_LIST, MSGSTORE_SLOTS_DEFAULT, MSGSTORE_HOLD_DEFAULT_H);
    msgstoreSetList("OE1ABC,OE1XYZ-5");

    // Bare entry ("OE1ABC") matches any SSID of that base call.
    TEST_ASSERT_TRUE(msgstoreEligible("OE1ABC"));
    TEST_ASSERT_TRUE(msgstoreEligible("OE1ABC-9"));

    // Entry with an explicit SSID matches that SSID only.
    TEST_ASSERT_TRUE(msgstoreEligible("OE1XYZ-5"));
    TEST_ASSERT_FALSE(msgstoreEligible("OE1XYZ"));
    TEST_ASSERT_FALSE(msgstoreEligible("OE1XYZ-6"));

    TEST_ASSERT_FALSE(msgstoreEligible("OE1QQQ"));
}

static void test_heard_mode_window_edge(void)
{
    msgstoreConfigure(MSGSTORE_HEARD, MSGSTORE_SLOTS_DEFAULT, MSGSTORE_HOLD_DEFAULT_H);

    heardSet("OE1ABC", 100);
    TEST_ASSERT_TRUE(msgstoreEligible("OE1ABC"));

    heardSet("OE1EDGE", MSGSTORE_HEARD_WINDOW_MS - 1);
    TEST_ASSERT_TRUE(msgstoreEligible("OE1EDGE"));

    heardSet("OE1EDGE2", MSGSTORE_HEARD_WINDOW_MS);
    TEST_ASSERT_FALSE(msgstoreEligible("OE1EDGE2"));

    // never heard
    TEST_ASSERT_FALSE(msgstoreEligible("OE1NEVER"));
}

// -------------------------------------------------- store/refresh/replace

static void test_store_new_entry(void)
{
    int slot = msgstoreStore("OE1ABC", "DK5EN-9", 5, "hallo", 5);
    TEST_ASSERT_TRUE(slot >= 0);

    const struct MsgStoreEntry *e = msgstoreEntry(slot);
    TEST_ASSERT_NOT_NULL(e);
    TEST_ASSERT_EQUAL_STRING("OE1ABC", e->src);
    TEST_ASSERT_EQUAL_STRING("DK5EN-9", e->dst);
    TEST_ASSERT_EQUAL_UINT16(5, e->nnn);
    TEST_ASSERT_EQUAL_STRING("hallo", e->payload);
    TEST_ASSERT_EQUAL_UINT16(5, e->plen);
    TEST_ASSERT_EQUAL_UINT8(MSGSTORE_HELD, e->state);
    TEST_ASSERT_EQUAL_UINT8(0, e->attempt);
    TEST_ASSERT_EQUAL_UINT8(0, e->cycles);
    TEST_ASSERT_EQUAL_UINT32(1000, e->stored_ms);
    TEST_ASSERT_EQUAL_UINT32(1, msgstoreCounters()->stored);
}

static void test_store_rejects_own_call_as_src_or_dst(void)
{
    TEST_ASSERT_EQUAL(-1, msgstoreStore("DK5EN", "OE1ABC", 1, "hi", 2));
    TEST_ASSERT_EQUAL(-1, msgstoreStore("OE1ABC", "DK5EN", 1, "hi", 2));
    TEST_ASSERT_EQUAL(0, msgstoreCounters()->stored);
}

static void test_store_rejects_bad_length(void)
{
    TEST_ASSERT_EQUAL(-1, msgstoreStore("OE1ABC", "DK5EN-9", 1, "hi", 0));
    char big[MSGSTORE_PAYLOAD_MAX + 2];
    memset(big, 'x', sizeof(big));
    TEST_ASSERT_EQUAL(-1, msgstoreStore("OE1ABC", "DK5EN-9", 1, big, sizeof(big)));
}

static void test_refresh_same_payload_resets_to_held(void)
{
    int slot = msgstoreStore("OE1ABC", "DK5EN-9", 5, "hallo", 5);
    TEST_ASSERT_TRUE(msgstoreDeliverNow(slot));   // HELD -> ARMED

    g_now = 2000;
    int slot2 = msgstoreStore("OE1ABC", "DK5EN-9", 5, "hallo", 5);
    TEST_ASSERT_EQUAL(slot, slot2);

    const struct MsgStoreEntry *e = msgstoreEntry(slot);
    TEST_ASSERT_EQUAL_UINT8(MSGSTORE_HELD, e->state);
    TEST_ASSERT_EQUAL_UINT32(2000, e->stored_ms);
    TEST_ASSERT_EQUAL_UINT32(1, msgstoreCounters()->refreshed);
    TEST_ASSERT_EQUAL_UINT32(1, msgstoreCounters()->stored);   // unchanged by the refresh
}

static void test_replace_different_payload_resets_cycle(void)
{
    int slot = msgstoreStore("OE1ABC", "DK5EN-9", 5, "hallo", 5);
    TEST_ASSERT_TRUE(msgstoreDeliverNow(slot));

    g_now = 3000;
    int slot2 = msgstoreStore("OE1ABC", "DK5EN-9", 5, "servus", 6);
    TEST_ASSERT_EQUAL(slot, slot2);

    const struct MsgStoreEntry *e = msgstoreEntry(slot);
    TEST_ASSERT_EQUAL_STRING("servus", e->payload);
    TEST_ASSERT_EQUAL_UINT16(6, e->plen);
    TEST_ASSERT_EQUAL_UINT8(MSGSTORE_HELD, e->state);
    TEST_ASSERT_EQUAL_UINT8(0, e->attempt);
    TEST_ASSERT_EQUAL_UINT32(2, msgstoreCounters()->stored);
    TEST_ASSERT_EQUAL_UINT32(0, msgstoreCounters()->refreshed);
}

static void test_drop_when_full_never_evicts(void)
{
    msgstoreConfigure(MSGSTORE_OWN, 1, MSGSTORE_HOLD_DEFAULT_H);

    int slot = msgstoreStore("OE1ABC", "DK5EN-9", 1, "a", 1);
    TEST_ASSERT_TRUE(slot >= 0);

    int slot2 = msgstoreStore("OE1DEF", "DK5EN-8", 2, "b", 1);
    TEST_ASSERT_EQUAL(-1, slot2);
    TEST_ASSERT_EQUAL_UINT32(1, msgstoreCounters()->dropped_slots);

    // the original entry is untouched
    const struct MsgStoreEntry *e = msgstoreEntry(slot);
    TEST_ASSERT_NOT_NULL(e);
    TEST_ASSERT_EQUAL_STRING("OE1ABC", e->src);
}

// ---------------------------------------------------------------- ack purge

static void test_ack_wrong_acker_does_not_purge(void)
{
    int slot = msgstoreStore("OE1ABC", "DK5EN-9", 5, "hallo", 5);
    msgstoreOnAck("SOMEONE-ELSE", "OE1ABC", 5);

    TEST_ASSERT_NOT_NULL(msgstoreEntry(slot));
    TEST_ASSERT_EQUAL_UINT32(0, msgstoreCounters()->purged_ack);
}

static void test_ack_correct_acker_purges(void)
{
    int slot = msgstoreStore("OE1ABC", "DK5EN-9", 5, "hallo", 5);
    msgstoreOnAck("DK5EN-9", "OE1ABC", 5);

    TEST_ASSERT_NULL(msgstoreEntry(slot));
    TEST_ASSERT_EQUAL_UINT32(1, msgstoreCounters()->purged_ack);
}

static void test_bytes_sums_used_slots_and_drops_on_purge(void)
{
    TEST_ASSERT_EQUAL_INT(0, msgstoreBytes());
    int a = msgstoreStore("OE1ABC", "DK5EN-9", 5, "hallo", 5);
    TEST_ASSERT_EQUAL_INT(5, msgstoreBytes());
    int b = msgstoreStore("OE1ABC", "DK5EN-9", 6, "hello world", 11);
    TEST_ASSERT_TRUE(a >= 0 && b >= 0);
    TEST_ASSERT_EQUAL_INT(16, msgstoreBytes());
    TEST_ASSERT_EQUAL_INT(2, msgstoreUsed());

    msgstoreOnAck("DK5EN-9", "OE1ABC", 5);          // delivery purges the first
    TEST_ASSERT_EQUAL_INT(11, msgstoreBytes());
    TEST_ASSERT_TRUE(msgstorePurge(b));
    TEST_ASSERT_EQUAL_INT(0, msgstoreBytes());
}

// ----------------------------------------------------------------- presence

static void test_presence_before_60s_ignored(void)
{
    int slot = msgstoreStore("OE1ABC", "DK5EN-9", 5, "hallo", 5);   // stored_ms = 1000
    g_now = 1000 + 60000 - 1;
    msgstorePresence("DK5EN-9");

    const struct MsgStoreEntry *e = msgstoreEntry(slot);
    TEST_ASSERT_EQUAL_UINT8(MSGSTORE_HELD, e->state);
}

static void test_presence_after_60s_arms_with_jitter(void)
{
    int slot = msgstoreStore("OE1ABC", "DK5EN-9", 5, "hallo", 5);   // stored_ms = 1000
    g_now = 1000 + 60000;
    msgstorePresence("DK5EN-9");

    const struct MsgStoreEntry *e = msgstoreEntry(slot);
    TEST_ASSERT_EQUAL_UINT8(MSGSTORE_ARMED, e->state);
    // fakeRandomBetween returns lo == MSGSTORE_JITTER_MIN_MS
    TEST_ASSERT_EQUAL_UINT32(g_now + MSGSTORE_JITTER_MIN_MS, e->next_ms);
}

// Verdict "Tests" remark: a fake random_between() that always returns lo
// (every test above) would not catch a swapped (lo, hi) or an off-by-one in
// the real glueRandomBetween(); pin the upper edge too.
static void test_presence_jitter_uses_hi_bound(void)
{
    int slot = msgstoreStore("OE1ABC", "DK5EN-9", 5, "hallo", 5);   // stored_ms = 1000

    g_random_return_hi = true;
    g_now = 1000 + 60000;
    msgstorePresence("DK5EN-9");

    const struct MsgStoreEntry *e = msgstoreEntry(slot);
    TEST_ASSERT_EQUAL_UINT8(MSGSTORE_ARMED, e->state);
    TEST_ASSERT_EQUAL_UINT32(g_now + MSGSTORE_JITTER_MAX_MS, e->next_ms);
}

// Presence only ever mutates a HELD entry (msgstore.cpp: `if(state !=
// MSGSTORE_HELD) continue;`) -- these three pin that down explicitly for
// every other live state (verdict "Tests" remark: no case existed for any
// of them).
static void test_presence_while_armed_does_not_restart_jitter(void)
{
    int slot = msgstoreStore("OE1ABC", "DK5EN-9", 5, "hallo", 5);   // stored_ms = 1000
    g_now = 1000 + 60000;
    msgstorePresence("DK5EN-9");   // HELD -> ARMED

    const struct MsgStoreEntry *e = msgstoreEntry(slot);
    TEST_ASSERT_EQUAL_UINT8(MSGSTORE_ARMED, e->state);
    uint32_t armed_next = e->next_ms;

    g_now += 1000;   // still short of the jitter
    msgstorePresence("DK5EN-9");   // a second presence trigger while ARMED

    e = msgstoreEntry(slot);
    TEST_ASSERT_EQUAL_UINT8(MSGSTORE_ARMED, e->state);
    TEST_ASSERT_EQUAL_UINT32(armed_next, e->next_ms);   // jitter not restarted
}

static void test_presence_while_ladder_is_ignored(void)
{
    int slot = msgstoreStore("OE1ABC", "DK5EN-9", 5, "hallo", 5);
    TEST_ASSERT_TRUE(msgstoreDeliverNow(slot));
    msgstoreLoop();   // ARMED -> LADDER, attempt 1

    const struct MsgStoreEntry *e0 = msgstoreEntry(slot);
    TEST_ASSERT_EQUAL_UINT8(MSGSTORE_LADDER, e0->state);
    uint32_t ladder_next    = e0->next_ms;
    uint8_t  ladder_attempt = e0->attempt;

    msgstorePresence("DK5EN-9");

    const struct MsgStoreEntry *e = msgstoreEntry(slot);
    TEST_ASSERT_EQUAL_UINT8(MSGSTORE_LADDER, e->state);
    TEST_ASSERT_EQUAL_UINT32(ladder_next, e->next_ms);
    TEST_ASSERT_EQUAL_UINT8(ladder_attempt, e->attempt);
}

static void test_presence_during_cooldown_ignored_until_next_ms(void)
{
    static const uint32_t kGaps[8] = {40000, 40000, 100000, 40000, 40000, 100000, 40000, 40000};

    int slot = msgstoreStore("OE1ABC", "DK5EN-9", 5, "hallo", 5);
    TEST_ASSERT_TRUE(msgstoreDeliverNow(slot));

    for(int attempt = 1; attempt <= 9; attempt++)
    {
        msgstoreLoop();
        if(attempt < 9)
            g_now += kGaps[attempt - 1];
    }

    const struct MsgStoreEntry *e = msgstoreEntry(slot);
    TEST_ASSERT_EQUAL_UINT8(MSGSTORE_COOLDOWN, e->state);
    uint32_t cooldown_next = e->next_ms;

    msgstorePresence("DK5EN-9");   // ignored: state is COOLDOWN, not HELD

    e = msgstoreEntry(slot);
    TEST_ASSERT_EQUAL_UINT8(MSGSTORE_COOLDOWN, e->state);
    TEST_ASSERT_EQUAL_UINT32(cooldown_next, e->next_ms);

    // Only elapsing to next_ms (via msgstoreLoop(), not presence) releases it.
    g_now = cooldown_next;
    msgstoreLoop();

    e = msgstoreEntry(slot);
    TEST_ASSERT_EQUAL_UINT8(MSGSTORE_HELD, e->state);
}

// -------------------------------------------------------------- peer cancel

static void test_peer_cancel_from_armed(void)
{
    int slot = msgstoreStore("OE1ABC", "DK5EN-9", 5, "hallo", 5);
    TEST_ASSERT_TRUE(msgstoreDeliverNow(slot));   // -> ARMED

    msgstoreOnPeerDelivery("OE1ABC", 5);

    const struct MsgStoreEntry *e = msgstoreEntry(slot);
    TEST_ASSERT_EQUAL_UINT8(MSGSTORE_HELD, e->state);
    TEST_ASSERT_EQUAL_UINT32(1, msgstoreCounters()->cancelled_peer);
}

static void test_peer_cancel_from_ladder(void)
{
    int slot = msgstoreStore("OE1ABC", "DK5EN-9", 5, "hallo", 5);
    TEST_ASSERT_TRUE(msgstoreDeliverNow(slot));
    msgstoreLoop();   // ARMED -> LADDER, attempt 1

    const struct MsgStoreEntry *e0 = msgstoreEntry(slot);
    TEST_ASSERT_EQUAL_UINT8(MSGSTORE_LADDER, e0->state);

    msgstoreOnPeerDelivery("OE1ABC", 5);

    const struct MsgStoreEntry *e = msgstoreEntry(slot);
    TEST_ASSERT_EQUAL_UINT8(MSGSTORE_HELD, e->state);
    TEST_ASSERT_EQUAL_UINT32(1, msgstoreCounters()->cancelled_peer);
}

// F6 (docs/review/fable-dm-stage3-verdict-20260914.md): "a peer's hop-0
// delivery must not be stored" is a hook-*order* fix in
// src/lora_functions.cpp (compute the peer-delivery signature once, gate
// the store hook on it before falling through to msgstoreOnPeerDelivery()).
// msgstore.cpp's msgstoreStore() has no notion of rly_hop or a path comma at
// all -- that is exactly why the bug could exist despite msgstoreOnPeerDelivery()
// itself being correct (test_peer_cancel_from_armed/_ladder above). Not
// unit-testable at this level; covered by reading src/lora_functions.cpp's
// hook order (the peer-delivery test now runs before the store hook's
// condition, see the `!bMboxPeerDelivery` guard).

// ------------------------------------------------------------ deliver args

// Verdict "Tests" remark: g_deliver_last_src/dst/nnn were captured but never
// asserted -- nothing proved deliver() got the entry it was supposed to.
static void test_deliver_call_receives_entry_fields(void)
{
    int slot = msgstoreStore("OE1ABC", "DK5EN-9", 42, "hallo", 5);
    TEST_ASSERT_TRUE(msgstoreDeliverNow(slot));   // HELD -> ARMED, next_ms = now

    msgstoreLoop();   // the ladder's first attempt calls deliver()

    TEST_ASSERT_EQUAL(1, g_deliver_calls);
    TEST_ASSERT_EQUAL_STRING("OE1ABC", g_deliver_last_src);
    TEST_ASSERT_EQUAL_STRING("DK5EN-9", g_deliver_last_dst);
    TEST_ASSERT_EQUAL_UINT16(42, g_deliver_last_nnn);
    TEST_ASSERT_EQUAL_STRING("hallo", g_deliver_last_payload);
}

// ---------------------------------------------------------- re-entrancy (F4)

// The nRF52 LORA task can run msgstoreOnAck()/msgstoreStore()/
// msgstoreOnPeerDelivery()/msgstorePresence() on the very slot the loop
// task's deliver() is mid-flight on. Modelled here by a deliver() that calls
// back into the core for its own entry before returning -- the slot must be
// left exactly as the hook left it, never resurrected by the post-deliver
// ladder step.
static void test_reentrant_ack_during_deliver_keeps_slot_free(void)
{
    int slot = msgstoreStore("OE1ABC", "DK5EN-9", 5, "hallo", 5);
    TEST_ASSERT_TRUE(msgstoreDeliverNow(slot));   // ARMED

    // Advisor re-check: run the ladder to attempt 8 first, so the ninth
    // attempt's post-deliver step would stamp COOLDOWN onto the slot --
    // that is the resurrection the gen counter must prevent. At attempt 1
    // the old code passed this test too.
    for(int i = 0; i < 8; i++)
    {
        g_now += 200000UL;   // past any step or block gap and the 30 s node gap
        msgstoreLoop();
    }
    TEST_ASSERT_NOT_NULL(msgstoreEntry(slot));
    TEST_ASSERT_EQUAL_UINT8(8, msgstoreEntry(slot)->attempt);

    g_now += 200000UL;
    g_deliver_reentrant_ack = true;
    msgstoreLoop();   // ninth attempt: deliver() acks this exact entry from inside itself

    TEST_ASSERT_NULL(msgstoreEntry(slot));                        // stays FREE, not resurrected into COOLDOWN
    TEST_ASSERT_EQUAL_UINT32(1, msgstoreCounters()->purged_ack);
    TEST_ASSERT_EQUAL_UINT32(9, msgstoreCounters()->delivered);   // every frame was still put on the ring
}

// ------------------------------------------------------------- millis wrap

// F3 (docs/review/fable-dm-stage3-verdict-20260914.md): every next_ms
// comparison must read correctly across the 49.7-day uint32_t wrap. Each
// case below pins one of the raw comparisons the verdict named, constructed
// so that a plain (unsigned) `>`/`>=`/`<` -- which is what shipped in
// 59f21e5b -- gives the wrong answer while the signed-difference idiom
// gives the right one.

// The due check shared by msgstoreLoop()'s candidate pick (ARMED and LADDER
// alike -- both go through the same code path).
static void test_wrap_due_check_across_wrap(void)
{
    // Store right at the pre-wrap timestamp too -- storetime expiry
    // (stored_ms-based) is on a separate, already wrap-safe check, but a
    // stored_ms left at setUp()'s default 1000 would make the storetime
    // pass see ~49.7 days elapsed once "now" wraps around to 100 and free
    // the entry before the due check under test ever runs.
    g_now = 0xFFFFFFF0UL;
    int slot = msgstoreStore("OE1ABC", "DK5EN-9", 5, "hallo", 5);
    TEST_ASSERT_TRUE(msgstoreDeliverNow(slot));   // ARMED, next_ms = 0xFFFFFFF0 (pre-wrap)

    g_now = 100;   // wrapped: physically ~116 ms after next_ms, not before it
    msgstoreLoop();

    const struct MsgStoreEntry *e = msgstoreEntry(slot);
    TEST_ASSERT_NOT_NULL(e);
    TEST_ASSERT_EQUAL_UINT8(1, e->attempt);
    TEST_ASSERT_EQUAL_UINT8(MSGSTORE_LADDER, e->state);
    TEST_ASSERT_EQUAL_UINT32(1, msgstoreCounters()->delivered);
}

// The candidate-vs-candidate compare: two due entries, one scheduled just
// before the wrap (chronologically earlier) and one just after (numerically
// smaller but chronologically later) -- the earlier one must still win.
static void test_wrap_candidate_pick_across_wrap(void)
{
    int a = msgstoreStore("OE1ABC", "DK5EN-9", 1, "a", 1);
    int b = msgstoreStore("OE1DEF", "DK5EN-8", 2, "b", 1);

    g_now = 0xFFFFFFF0UL;
    TEST_ASSERT_TRUE(msgstoreDeliverNow(a));   // a.next_ms = 0xFFFFFFF0 -- chronologically earlier

    g_now = 50;   // wrapped forward 66 ms
    TEST_ASSERT_TRUE(msgstoreDeliverNow(b));   // b.next_ms = 50 -- chronologically later

    g_now = 1000;   // both due by now
    msgstoreLoop();

    TEST_ASSERT_EQUAL_STRING("DK5EN-9", g_deliver_last_dst);   // a picked, not b

    TEST_ASSERT_EQUAL_UINT8(1, msgstoreEntry(a)->attempt);
    TEST_ASSERT_EQUAL_UINT8(0, msgstoreEntry(b)->attempt);
}

// COOLDOWN release: next_ms computed shortly before the wrap, "now" read
// shortly after it -- this is the verdict's failure scenario (a), a live
// entry riding out 49 days stuck in COOLDOWN instead of releasing to HELD.
static void test_wrap_cooldown_release_across_wrap(void)
{
    static const uint32_t kGaps[8] = {40000, 40000, 100000, 40000, 40000, 100000, 40000, 40000};

    const uint32_t cooldown_next = 0xFFFFFFF0UL;
    // Back out the 8-gap ladder (440000 ms) and the cooldown addition so the
    // COOLDOWN's next_ms lands exactly on cooldown_next.
    uint32_t g_now0 = cooldown_next - MSGSTORE_COOLDOWN_MS - 440000UL;

    g_now = g_now0;
    int slot = msgstoreStore("OE1ABC", "DK5EN-9", 5, "hallo", 5);
    TEST_ASSERT_TRUE(msgstoreDeliverNow(slot));   // ARMED, next_ms = g_now0

    for(int attempt = 1; attempt <= 9; attempt++)
    {
        msgstoreLoop();
        if(attempt < 9)
            g_now += kGaps[attempt - 1];
    }

    const struct MsgStoreEntry *e = msgstoreEntry(slot);
    TEST_ASSERT_EQUAL_UINT8(MSGSTORE_COOLDOWN, e->state);
    TEST_ASSERT_EQUAL_UINT32(cooldown_next, e->next_ms);

    g_now = 100;   // wrapped: physically ~116 ms past cooldown_next
    msgstoreLoop();

    e = msgstoreEntry(slot);
    TEST_ASSERT_EQUAL_UINT8(MSGSTORE_HELD, e->state);
}

// storetime expiry was already wrap-safe in 59f21e5b (plain unsigned
// subtraction is inherently wrap-correct) -- a regression test all the same,
// exercised right across the boundary.
static void test_wrap_storetime_drop_across_wrap(void)
{
    msgstoreConfigure(MSGSTORE_OWN, MSGSTORE_SLOTS_DEFAULT, 1);   // 1 h hold

    g_now = 0xFFFFFFF0UL;
    int slot = msgstoreStore("OE1ABC", "DK5EN-9", 1, "a", 1);   // stored_ms = 0xFFFFFFF0
    TEST_ASSERT_NOT_NULL(msgstoreEntry(slot));

    g_now = (uint32_t)(0xFFFFFFF0UL + 3600000UL);   // exactly 1 h later, wrapped
    msgstoreLoop();

    TEST_ASSERT_NULL(msgstoreEntry(slot));
    TEST_ASSERT_EQUAL_UINT32(1, msgstoreCounters()->dropped_storetime);
}

static void test_wrap_next_action_in_ms_across_wrap(void)
{
    int slot = msgstoreStore("OE1ABC", "DK5EN-9", 1, "a", 1);

    g_now = 0xFFFFFFF0UL;
    TEST_ASSERT_TRUE(msgstoreDeliverNow(slot));   // next_ms = 0xFFFFFFF0

    g_now = 50;   // wrapped forward 66 ms -- next_ms is now in the past
    TEST_ASSERT_EQUAL_UINT32(0, msgstoreNextActionInMs());

    g_now = 0xFFFFFFF0UL - 1000UL;   // 1000 ms before due, no wrap yet
    TEST_ASSERT_EQUAL_UINT32(1000, msgstoreNextActionInMs());
}

// ------------------------------------------------------------- ladder timing

// Full 9-attempt ladder: 40/40/(40+60)/40/40/(40+60)/40/40, then a 1 h
// cooldown, back to HELD, and a fresh presence trigger starts a second
// cycle. Exact next_ms at every step (docs/dm-stage3-wave-plan-20260914.md,
// D5; msgstore_api.h MSGSTORE_STEP_MS/MSGSTORE_BLOCK_GAP_MS).
static void test_full_ladder_timing_and_second_cycle(void)
{
    int slot = msgstoreStore("OE1ABC", "DK5EN-9", 5, "hallo", 5);   // stored_ms = 1000

    g_now = 1000 + 60000;   // 61000: presence trigger, 60 s round trip elapsed
    msgstorePresence("DK5EN-9");

    const struct MsgStoreEntry *e = msgstoreEntry(slot);
    TEST_ASSERT_EQUAL_UINT8(MSGSTORE_ARMED, e->state);
    TEST_ASSERT_EQUAL_UINT32(66000, e->next_ms);   // 61000 + jitter (lo = 5000)

    static const uint32_t kGaps[8] = {40000, 40000, 100000, 40000, 40000, 100000, 40000, 40000};

    g_now = 66000;
    for(int attempt = 1; attempt <= 9; attempt++)
    {
        msgstoreLoop();

        e = msgstoreEntry(slot);
        TEST_ASSERT_NOT_NULL(e);
        TEST_ASSERT_EQUAL_UINT8(attempt, e->attempt);
        TEST_ASSERT_EQUAL_UINT32((uint32_t)attempt, msgstoreCounters()->delivered);

        if(attempt < 9)
        {
            TEST_ASSERT_EQUAL_UINT8(MSGSTORE_LADDER, e->state);
            uint32_t expected_next = g_now + kGaps[attempt - 1];
            TEST_ASSERT_EQUAL_UINT32(expected_next, e->next_ms);
            g_now = expected_next;
        }
        else
        {
            TEST_ASSERT_EQUAL_UINT8(MSGSTORE_COOLDOWN, e->state);
            TEST_ASSERT_EQUAL_UINT8(1, e->cycles);
            TEST_ASSERT_EQUAL_UINT32(g_now + MSGSTORE_COOLDOWN_MS, e->next_ms);
            g_now = e->next_ms;
        }
    }

    // Cooldown elapses -> HELD, waiting for the next presence trigger.
    msgstoreLoop();
    e = msgstoreEntry(slot);
    TEST_ASSERT_EQUAL_UINT8(MSGSTORE_HELD, e->state);
    TEST_ASSERT_EQUAL_UINT32(9, msgstoreCounters()->delivered);   // unchanged by the sweep

    // A fresh presence trigger starts a second cycle.
    msgstorePresence("DK5EN-9");
    e = msgstoreEntry(slot);
    TEST_ASSERT_EQUAL_UINT8(MSGSTORE_ARMED, e->state);
}

// ----------------------------------------------------------------- node gate

static void test_gap_blocks_second_action_within_30s(void)
{
    int a = msgstoreStore("OE1ABC", "DK5EN-9", 1, "a", 1);
    int b = msgstoreStore("OE1DEF", "DK5EN-8", 2, "b", 1);

    TEST_ASSERT_TRUE(msgstoreDeliverNow(a));
    msgstoreLoop();   // a delivered at g_now
    TEST_ASSERT_EQUAL_UINT32(1, msgstoreCounters()->delivered);

    TEST_ASSERT_TRUE(msgstoreDeliverNow(b));
    g_now += MSGSTORE_ACTION_GAP_MS - 1;
    msgstoreLoop();   // too soon -- blocked

    TEST_ASSERT_EQUAL_UINT32(1, msgstoreCounters()->delivered);
    TEST_ASSERT_EQUAL_UINT32(1, msgstoreCounters()->blocked_bp);

    g_now += 1;   // exactly the gap now
    msgstoreLoop();
    TEST_ASSERT_EQUAL_UINT32(2, msgstoreCounters()->delivered);
}

static void test_twenty_per_hour_ceiling(void)
{
    msgstoreConfigure(MSGSTORE_OWN, MSGSTORE_SLOTS_MAX, MSGSTORE_HOLD_DEFAULT_H);

    int slots[21];
    for(int i = 0; i < 21; i++)
    {
        char src[MSGSTORE_CALL_MAX];
        char dst[MSGSTORE_CALL_MAX];
        snprintf(src, sizeof(src), "OE1A%02d", i);
        snprintf(dst, sizeof(dst), "DK5EN%d", i % 9);
        slots[i] = msgstoreStore(src, dst, (uint16_t)(100 + i), "x", 1);
        TEST_ASSERT_TRUE(slots[i] >= 0);
    }

    g_now = 1000;
    for(int i = 0; i < 20; i++)
    {
        TEST_ASSERT_TRUE(msgstoreDeliverNow(slots[i]));
        msgstoreLoop();
        TEST_ASSERT_EQUAL_UINT32((uint32_t)(i + 1), msgstoreCounters()->delivered);
        g_now += MSGSTORE_ACTION_GAP_MS;   // stays clear of the 30 s gap every time
    }

    // 21st action within the same trailing hour: waits on the ceiling.
    TEST_ASSERT_TRUE(msgstoreDeliverNow(slots[20]));
    msgstoreLoop();
    TEST_ASSERT_EQUAL_UINT32(20, msgstoreCounters()->delivered);
    TEST_ASSERT_EQUAL_UINT32(1, msgstoreCounters()->blocked_bp);

    // an hour later it goes through
    g_now += 3600000UL;
    msgstoreLoop();
    TEST_ASSERT_EQUAL_UINT32(21, msgstoreCounters()->delivered);
}

static void test_bp_state_blocks_and_counts(void)
{
    int slot = msgstoreStore("OE1ABC", "DK5EN-9", 1, "a", 1);
    TEST_ASSERT_TRUE(msgstoreDeliverNow(slot));

    g_bp = 1;   // QRS
    msgstoreLoop();
    TEST_ASSERT_EQUAL_UINT32(0, msgstoreCounters()->delivered);
    TEST_ASSERT_EQUAL_UINT32(1, msgstoreCounters()->blocked_bp);

    g_bp = 0;
    msgstoreLoop();
    TEST_ASSERT_EQUAL_UINT32(1, msgstoreCounters()->delivered);
}

static void test_util_above_max_blocks(void)
{
    int slot = msgstoreStore("OE1ABC", "DK5EN-9", 1, "a", 1);
    TEST_ASSERT_TRUE(msgstoreDeliverNow(slot));

    g_util = 26;
    msgstoreLoop();
    TEST_ASSERT_EQUAL_UINT32(0, msgstoreCounters()->delivered);
    TEST_ASSERT_EQUAL_UINT32(1, msgstoreCounters()->blocked_bp);

    g_util = 25;   // at the ceiling, still allowed
    msgstoreLoop();
    TEST_ASSERT_EQUAL_UINT32(1, msgstoreCounters()->delivered);
}

// F7 (docs/review/fable-dm-stage3-verdict-20260914.md): blocked_bp counts
// once per blocked *episode*, not once per refused tick -- five ticks held
// by the same gate is one episode; recovering and then blocking again is a
// second one.
static void test_blocked_episode_counted_once_across_five_ticks(void)
{
    int slot = msgstoreStore("OE1ABC", "DK5EN-9", 1, "a", 1);
    TEST_ASSERT_TRUE(msgstoreDeliverNow(slot));

    g_bp = 1;   // QRT: every tick refused
    for(int i = 0; i < 5; i++)
    {
        msgstoreLoop();
        g_now += 2000;   // the firmware's 2 s tick
    }

    TEST_ASSERT_EQUAL_UINT32(0, msgstoreCounters()->delivered);
    TEST_ASSERT_EQUAL_UINT32(1, msgstoreCounters()->blocked_bp);   // one episode, not five

    g_bp = 0;
    msgstoreLoop();   // the gate lets it through -- episode ends
    TEST_ASSERT_EQUAL_UINT32(1, msgstoreCounters()->delivered);

    // A fresh block once the next step is due starts a second episode.
    g_now += MSGSTORE_STEP_MS;
    g_bp = 1;
    for(int i = 0; i < 3; i++)
    {
        msgstoreLoop();
        g_now += 2000;
    }
    TEST_ASSERT_EQUAL_UINT32(2, msgstoreCounters()->blocked_bp);
}

// ------------------------------------------------------------ storetime drop

static void test_storetime_drop_after_a_completed_attempt(void)
{
    msgstoreConfigure(MSGSTORE_OWN, MSGSTORE_SLOTS_DEFAULT, 1);   // 1 h hold

    int slot = msgstoreStore("OE1ABC", "DK5EN-9", 1, "a", 1);   // stored_ms = 1000
    TEST_ASSERT_TRUE(msgstoreDeliverNow(slot));
    msgstoreLoop();   // one successful attempt -- attempt becomes 1

    g_now = 1000 + 3600000UL;
    msgstoreLoop();

    TEST_ASSERT_NULL(msgstoreEntry(slot));
    TEST_ASSERT_EQUAL_UINT32(1, msgstoreCounters()->dropped_storetime);
    TEST_ASSERT_EQUAL_UINT32(0, msgstoreCounters()->dropped_cap);
}

static void test_storetime_drop_counts_as_cap_when_never_attempted(void)
{
    msgstoreConfigure(MSGSTORE_OWN, MSGSTORE_SLOTS_DEFAULT, 1);   // 1 h hold

    int slot = msgstoreStore("OE1ABC", "DK5EN-9", 1, "a", 1);   // stored_ms = 1000
    TEST_ASSERT_TRUE(msgstoreDeliverNow(slot));

    g_bp = 1;   // node gate refuses every attempt from here on
    msgstoreLoop();   // candidate picked, blocked -- capblocked flag set, attempt stays 0
    TEST_ASSERT_EQUAL_UINT32(0, msgstoreCounters()->delivered);

    g_now = 1000 + 3600000UL;
    msgstoreLoop();

    TEST_ASSERT_NULL(msgstoreEntry(slot));
    TEST_ASSERT_EQUAL_UINT32(0, msgstoreCounters()->dropped_storetime);
    TEST_ASSERT_EQUAL_UINT32(1, msgstoreCounters()->dropped_cap);
}

// ------------------------------------------- echo copy after delivery began

// A copy of an already-delivering message (our own delivery heard and
// uploaded by another gateway, coming back) must not restart the hold clock
// or skip the cooldown.
static void test_copy_during_cooldown_changes_nothing(void)
{
    int slot = msgstoreStore("OE1ABC", "DK5EN-9", 5, "hallo", 5);
    TEST_ASSERT_TRUE(msgstoreDeliverNow(slot));

    for(int i = 0; i < 9; i++)
    {
        msgstoreLoop();
        g_now += MSGSTORE_STEP_MS + MSGSTORE_BLOCK_GAP_MS;
    }

    const struct MsgStoreEntry *e = msgstoreEntry(slot);
    TEST_ASSERT_EQUAL_UINT8(MSGSTORE_COOLDOWN, e->state);
    uint32_t next_ms   = e->next_ms;
    uint32_t stored_ms = e->stored_ms;
    uint8_t  attempt   = e->attempt;
    uint32_t refreshed = msgstoreCounters()->refreshed;

    g_now += 5000;
    TEST_ASSERT_EQUAL(slot, msgstoreStore("OE1ABC", "DK5EN-9", 5, "hallo", 5));

    e = msgstoreEntry(slot);
    TEST_ASSERT_EQUAL_UINT8(MSGSTORE_COOLDOWN, e->state);
    TEST_ASSERT_EQUAL_UINT32(next_ms, e->next_ms);
    TEST_ASSERT_EQUAL_UINT32(stored_ms, e->stored_ms);
    TEST_ASSERT_EQUAL_UINT8(attempt, e->attempt);
    TEST_ASSERT_EQUAL_UINT32(refreshed, msgstoreCounters()->refreshed);
}

static void test_copy_during_ladder_changes_nothing(void)
{
    int slot = msgstoreStore("OE1ABC", "DK5EN-9", 5, "hallo", 5);
    TEST_ASSERT_TRUE(msgstoreDeliverNow(slot));
    msgstoreLoop();   // first step sent -> LADDER, attempt 1

    const struct MsgStoreEntry *e = msgstoreEntry(slot);
    TEST_ASSERT_EQUAL_UINT8(MSGSTORE_LADDER, e->state);
    uint32_t next_ms   = e->next_ms;
    uint32_t stored_ms = e->stored_ms;
    uint32_t refreshed = msgstoreCounters()->refreshed;

    g_now += 3000;
    TEST_ASSERT_EQUAL(slot, msgstoreStore("OE1ABC", "DK5EN-9", 5, "hallo", 5));

    e = msgstoreEntry(slot);
    TEST_ASSERT_EQUAL_UINT8(MSGSTORE_LADDER, e->state);
    TEST_ASSERT_EQUAL_UINT32(next_ms, e->next_ms);
    TEST_ASSERT_EQUAL_UINT32(stored_ms, e->stored_ms);
    TEST_ASSERT_EQUAL_UINT32(refreshed, msgstoreCounters()->refreshed);
}

static void test_echo_copies_cannot_keep_slot_alive_past_storetime(void)
{
    msgstoreConfigure(MSGSTORE_OWN, MSGSTORE_SLOTS_DEFAULT, 3);   // 3 h hold: spans two cooldowns

    int slot = msgstoreStore("OE1ABC", "DK5EN-9", 5, "hallo", 5);   // stored_ms = 1000
    uint32_t stored_ms = msgstoreEntry(slot)->stored_ms;
    uint32_t hold_end  = stored_ms + 3UL * 3600000UL;
    bool     freed     = false;

    while(g_now <= hold_end + 20000UL)
    {
        msgstorePresence("DK5EN-9");
        msgstoreLoop();
        if(msgstoreEntry(slot) == NULL)
        {
            freed = true;
            break;
        }
        // the echo of whatever was just sent comes back (only once a delivery
        // exists; before that a copy is a sender re-flood and refreshes)
        if(msgstoreEntry(slot)->attempt > 0)
            msgstoreStore("OE1ABC", "DK5EN-9", 5, "hallo", 5);
        g_now += 10000;
    }

    TEST_ASSERT_TRUE(freed);
    TEST_ASSERT_TRUE(g_now >= hold_end);
    TEST_ASSERT_TRUE(g_now <= hold_end + 20000UL);
    TEST_ASSERT_EQUAL_UINT32(1, msgstoreCounters()->dropped_storetime);
    // first ladder, then exactly one frame per 1 h cooldown: echoes add none
    TEST_ASSERT_EQUAL_UINT32(9 + 2, msgstoreCounters()->delivered);
}

// The guard covers only the same payload: an NNN wrap onto another message
// after delivery began still replaces the slot and starts a fresh cycle.
static void test_replace_different_payload_after_delivery_began(void)
{
    int slot = msgstoreStore("OE1ABC", "DK5EN-9", 5, "hallo", 5);
    TEST_ASSERT_TRUE(msgstoreDeliverNow(slot));
    msgstoreLoop();
    TEST_ASSERT_EQUAL_UINT8(1, msgstoreEntry(slot)->attempt);

    g_now += 3000;
    TEST_ASSERT_EQUAL(slot, msgstoreStore("OE1ABC", "DK5EN-9", 5, "servus", 6));

    const struct MsgStoreEntry *e = msgstoreEntry(slot);
    TEST_ASSERT_EQUAL_UINT8(MSGSTORE_HELD, e->state);
    TEST_ASSERT_EQUAL_UINT8(0, e->attempt);
    TEST_ASSERT_EQUAL_STRING("servus", e->payload);
    TEST_ASSERT_EQUAL_UINT32(g_now, e->stored_ms);
}

// Peer cancel puts a started slot back to HELD: a copy must not push its clock
// out, and the next presence must still arm it.
static void test_copy_after_peer_cancel_keeps_clock_and_rearms(void)
{
    int slot = msgstoreStore("OE1ABC", "DK5EN-9", 5, "hallo", 5);
    TEST_ASSERT_TRUE(msgstoreDeliverNow(slot));
    msgstoreLoop();
    msgstoreOnPeerDelivery("OE1ABC", 5);

    const struct MsgStoreEntry *e = msgstoreEntry(slot);
    TEST_ASSERT_EQUAL_UINT8(MSGSTORE_HELD, e->state);
    uint32_t stored_ms = e->stored_ms;

    g_now += 70000;   // past the 60 s presence guard, counted from the first sighting
    TEST_ASSERT_EQUAL(slot, msgstoreStore("OE1ABC", "DK5EN-9", 5, "hallo", 5));
    TEST_ASSERT_EQUAL_UINT32(stored_ms, msgstoreEntry(slot)->stored_ms);

    msgstorePresence("DK5EN-9");
    TEST_ASSERT_EQUAL_UINT8(MSGSTORE_ARMED, msgstoreEntry(slot)->state);
}

// --------------------------------------------------------------- operator

static void test_deliver_now_from_cooldown(void)
{
    int slot = msgstoreStore("OE1ABC", "DK5EN-9", 1, "a", 1);
    TEST_ASSERT_TRUE(msgstoreDeliverNow(slot));

    for(int i = 0; i < 9; i++)
    {
        msgstoreLoop();
        g_now += MSGSTORE_STEP_MS + MSGSTORE_BLOCK_GAP_MS;   // always clear whichever gap is next
    }

    const struct MsgStoreEntry *e = msgstoreEntry(slot);
    TEST_ASSERT_EQUAL_UINT8(MSGSTORE_COOLDOWN, e->state);

    TEST_ASSERT_TRUE(msgstoreDeliverNow(slot));
    e = msgstoreEntry(slot);
    TEST_ASSERT_EQUAL_UINT8(MSGSTORE_ARMED, e->state);
    TEST_ASSERT_EQUAL_UINT32(g_now, e->next_ms);
}

static void test_deliver_false_retries_without_advancing(void)
{
    int slot = msgstoreStore("OE1ABC", "DK5EN-9", 1, "a", 1);
    TEST_ASSERT_TRUE(msgstoreDeliverNow(slot));

    g_deliver_result = false;
    msgstoreLoop();

    const struct MsgStoreEntry *e = msgstoreEntry(slot);
    TEST_ASSERT_EQUAL_UINT8(MSGSTORE_ARMED, e->state);
    TEST_ASSERT_EQUAL_UINT8(0, e->attempt);
    TEST_ASSERT_EQUAL_UINT32(0, msgstoreCounters()->delivered);
    TEST_ASSERT_EQUAL_UINT32(0, msgstoreCounters()->blocked_bp);

    g_deliver_result = true;
    msgstoreLoop();   // same g_now, retried

    e = msgstoreEntry(slot);
    TEST_ASSERT_EQUAL_UINT8(MSGSTORE_LADDER, e->state);
    TEST_ASSERT_EQUAL_UINT8(1, e->attempt);
    TEST_ASSERT_EQUAL_UINT32(1, msgstoreCounters()->delivered);
}

static void test_purge_and_purge_all(void)
{
    int a = msgstoreStore("OE1ABC", "DK5EN-9", 1, "a", 1);
    int b = msgstoreStore("OE1DEF", "DK5EN-8", 2, "b", 1);

    TEST_ASSERT_TRUE(msgstorePurge(a));
    TEST_ASSERT_NULL(msgstoreEntry(a));
    TEST_ASSERT_NOT_NULL(msgstoreEntry(b));

    // purging an already-free slot fails
    TEST_ASSERT_FALSE(msgstorePurge(a));

    msgstorePurgeAll();
    TEST_ASSERT_NULL(msgstoreEntry(b));
    TEST_ASSERT_EQUAL(0, msgstoreUsed());
}

// F8 (docs/review/fable-dm-stage3-verdict-20260914.md): shrinking
// --storeslots below the used range must not strand the entries in the
// slots that fall out of range -- they need to free and count, not sit
// invisible until a later raise resurrects them.
static void test_shrink_slots_frees_stranded_entries(void)
{
    msgstoreConfigure(MSGSTORE_OWN, 10, MSGSTORE_HOLD_DEFAULT_H);

    int slots[10];
    for(int i = 0; i < 10; i++)
    {
        char src[MSGSTORE_CALL_MAX];
        char dst[MSGSTORE_CALL_MAX];
        snprintf(src, sizeof(src), "OE1A%02d", i);
        snprintf(dst, sizeof(dst), "DK5EN%d", i);
        slots[i] = msgstoreStore(src, dst, (uint16_t)(200 + i), "x", 1);
        TEST_ASSERT_TRUE(slots[i] >= 0);
    }
    TEST_ASSERT_EQUAL(10, msgstoreUsed());

    msgstoreConfigure(MSGSTORE_OWN, 4, MSGSTORE_HOLD_DEFAULT_H);   // shrink to 4

    TEST_ASSERT_EQUAL(4, msgstoreUsed());
    for(int i = 0; i < 4; i++)
        TEST_ASSERT_NOT_NULL(msgstoreEntry(slots[i]));
    for(int i = 4; i < 10; i++)
        TEST_ASSERT_NULL(msgstoreEntry(slots[i]));

    TEST_ASSERT_EQUAL_UINT32(6, msgstoreCounters()->dropped_slots);
}

// -------------------------------------------------------------- format line

static void test_format_line_content(void)
{
    msgstoreConfigure(MSGSTORE_OWN, MSGSTORE_SLOTS_DEFAULT, MSGSTORE_HOLD_DEFAULT_H);

    char buf[160];
    int  len = msgstoreFormatLine(buf, sizeof(buf));
    TEST_ASSERT_TRUE(len > 0);
    TEST_ASSERT_EQUAL_STRING(
        "MBOX mode=own used=0/50 act=0/20 stored=0 refr=0 deliv=0 ack=0 dropt=0 dropc=0 drops=0 peer=0 blk=0 sto=0/0 tomb=0",
        buf);

    // no semicolons -- printfdeb strips them in csv mode
    TEST_ASSERT_NULL(strchr(buf, ';'));

    msgstoreStore("OE1ABC", "DK5EN-9", 1, "a", 1);
    msgstoreFormatLine(buf, sizeof(buf));
    TEST_ASSERT_NOT_NULL(strstr(buf, "used=1/50"));
    TEST_ASSERT_NOT_NULL(strstr(buf, "stored=1"));
}

// The 5 minute log line carries the same counters as the --mbox answer.
static void test_log_stats_line(void)
{
    msgstoreConfigure(MSGSTORE_OWN, MSGSTORE_SLOTS_DEFAULT, MSGSTORE_HOLD_DEFAULT_H);
    msgstoreStore("OE1ABC", "DK5EN-9", 1, "a", 1);

    Serial.clear();
    msgstoreLogStats();
    const std::string s = Serial.captured();
    TEST_ASSERT_TRUE(s.compare(0, 3, "~1 ") == 0 && s.back() == '\n');
    TEST_ASSERT_TRUE(s.find(" I msg.mbox mode=own used=1 size=50 active=0 stored=1 refr=0 deliv=0 acks=0 "
                            "dropt=0 dropc=0 drops=0 peers=0 blk=0 sto=0 sto_size=0 tomb=0\n") != std::string::npos);
}

// ------------------------------------------------------------ stage 4: notice

static void test_new_slot_sets_notice_pending_when_enabled(void)
{
    msgstoreSetNotice(true);
    int slot = msgstoreStore("OE1ABC", "DK5EN-9", 5, "hallo", 5);
    const struct MsgStoreEntry *e = msgstoreEntry(slot);
    TEST_ASSERT_NOT_NULL(e);
    TEST_ASSERT_EQUAL_UINT8(1, e->notice);
}

static void test_new_slot_no_notice_when_disabled(void)
{
    // msgstoreSetNotice(false) is setUp()'s default.
    int slot = msgstoreStore("OE1ABC", "DK5EN-9", 5, "hallo", 5);
    const struct MsgStoreEntry *e = msgstoreEntry(slot);
    TEST_ASSERT_NOT_NULL(e);
    TEST_ASSERT_EQUAL_UINT8(0, e->notice);
}

static void test_refresh_does_not_rearm_notice(void)
{
    msgstoreSetNotice(true);
    int slot = msgstoreStore("OE1ABC", "DK5EN-9", 5, "hallo", 5);
    TEST_ASSERT_EQUAL_UINT8(1, msgstoreEntry(slot)->notice);

    msgstoreLoop();   // sends the pending notice
    TEST_ASSERT_EQUAL_UINT8(2, msgstoreEntry(slot)->notice);
    TEST_ASSERT_EQUAL_INT(1, g_notify_calls);

    // A re-flood (same src/dst/nnn/payload) refreshes the entry, but must
    // not re-arm a notice that already went out -- notice stays at 2, and
    // msgstoreLoop() must not call notify() a second time for it.
    g_now += 1000;
    int slot2 = msgstoreStore("OE1ABC", "DK5EN-9", 5, "hallo", 5);
    TEST_ASSERT_EQUAL(slot, slot2);
    TEST_ASSERT_EQUAL_UINT8(2, msgstoreEntry(slot)->notice);
    TEST_ASSERT_EQUAL_UINT32(1, msgstoreCounters()->refreshed);

    msgstoreLoop();
    TEST_ASSERT_EQUAL_INT(1, g_notify_calls);   // unchanged
}

// §5: a pending notice is this tick's action, ahead of a due ladder step --
// the two compete for the same one-action-per-tick node gate on purpose.
static void test_loop_sends_notice_before_ladder_step(void)
{
    msgstoreSetNotice(true);
    int slot = msgstoreStore("OE1ABC", "DK5EN-9", 5, "hallo", 5);
    TEST_ASSERT_TRUE(msgstoreDeliverNow(slot));   // HELD -> ARMED, next_ms = now (due now)

    msgstoreLoop();

    TEST_ASSERT_EQUAL_INT(1, g_notify_calls);
    TEST_ASSERT_EQUAL_INT(0, g_deliver_calls);
    TEST_ASSERT_EQUAL_UINT8(2, msgstoreEntry(slot)->notice);
    TEST_ASSERT_EQUAL_UINT8(MSGSTORE_ARMED, msgstoreEntry(slot)->state);   // untouched
    TEST_ASSERT_EQUAL_UINT8(0, msgstoreEntry(slot)->attempt);
    TEST_ASSERT_EQUAL_UINT32(0, msgstoreCounters()->delivered);
    TEST_ASSERT_EQUAL_UINT32(1, msgstoreCounters()->notified);

    // Next tick, clear of the 30 s node gap: the ladder step now goes
    // through -- the notice pre-empted exactly one tick, not the ladder.
    g_now += MSGSTORE_ACTION_GAP_MS;
    msgstoreLoop();
    TEST_ASSERT_EQUAL_INT(1, g_deliver_calls);
    TEST_ASSERT_EQUAL_UINT8(1, msgstoreEntry(slot)->attempt);
}

static void test_notify_receives_entry_fields(void)
{
    msgstoreSetNotice(true);
    int slot = msgstoreStore("OE1ABC", "DK5EN-9", 42, "hallo", 5);
    (void)slot;

    msgstoreLoop();

    TEST_ASSERT_EQUAL_INT(1, g_notify_calls);
    TEST_ASSERT_EQUAL_STRING("OE1ABC", g_notify_last_src);
    TEST_ASSERT_EQUAL_STRING("DK5EN-9", g_notify_last_dst);
    TEST_ASSERT_EQUAL_UINT16(42, g_notify_last_nnn);
}

static void test_notify_false_retries_without_advancing(void)
{
    msgstoreSetNotice(true);
    int slot = msgstoreStore("OE1ABC", "DK5EN-9", 5, "hallo", 5);

    g_notify_result = false;
    msgstoreLoop();
    TEST_ASSERT_EQUAL_INT(1, g_notify_calls);
    TEST_ASSERT_EQUAL_UINT8(1, msgstoreEntry(slot)->notice);   // still pending
    TEST_ASSERT_EQUAL_UINT32(0, msgstoreCounters()->notified);

    g_notify_result = true;
    msgstoreLoop();   // same g_now, retried
    TEST_ASSERT_EQUAL_INT(2, g_notify_calls);
    TEST_ASSERT_EQUAL_UINT8(2, msgstoreEntry(slot)->notice);
    TEST_ASSERT_EQUAL_UINT32(1, msgstoreCounters()->notified);
}

// F7-style episode counting (reused for stage 4, docs/dm-stage4-plan-
// 20260914.md): a pending notice refused by the node gate for a run of
// ticks counts into notice_blocked once, not once per tick.
static void test_notice_blocked_episode_counted_once(void)
{
    msgstoreSetNotice(true);
    int slot = msgstoreStore("OE1ABC", "DK5EN-9", 5, "hallo", 5);

    g_bp = 1;   // QRT: every tick refused
    for(int i = 0; i < 5; i++)
    {
        msgstoreLoop();
        g_now += 2000;
    }

    TEST_ASSERT_EQUAL_INT(0, g_notify_calls);
    TEST_ASSERT_EQUAL_UINT32(0, msgstoreCounters()->notified);
    TEST_ASSERT_EQUAL_UINT32(1, msgstoreCounters()->notice_blocked);   // one episode, not five
    TEST_ASSERT_EQUAL_UINT8(1, msgstoreEntry(slot)->notice);           // still pending

    g_bp = 0;
    msgstoreLoop();
    TEST_ASSERT_EQUAL_UINT32(1, msgstoreCounters()->notified);
    TEST_ASSERT_EQUAL_UINT8(2, msgstoreEntry(slot)->notice);
}

static void test_ack_purge_clears_pending_notice(void)
{
    msgstoreSetNotice(true);
    int slot = msgstoreStore("OE1ABC", "DK5EN-9", 5, "hallo", 5);
    TEST_ASSERT_EQUAL_UINT8(1, msgstoreEntry(slot)->notice);

    // The destination acks before the store node got a chance to notify.
    msgstoreOnAck("DK5EN-9", "OE1ABC", 5);
    TEST_ASSERT_NULL(msgstoreEntry(slot));

    msgstoreLoop();   // nothing pending any more -- notify() must not fire
    TEST_ASSERT_EQUAL_INT(0, g_notify_calls);
    TEST_ASSERT_EQUAL_UINT32(0, msgstoreCounters()->notified);
}

static void test_notice_ignored_when_env_has_no_notify(void)
{
    // A glue/older test env with notify == NULL (aggregate-initialised with
    // only the first 8 fields, msgstore_api.h's documented fallback) must
    // fall through to the ladder untouched -- never dereference a NULL
    // notify -- even with a pending notice and msgstoreNotice() on.
    static const struct MsgStoreEnv no_notify_env = {
        fakeNowMs, fakeOwnCall, fakeHeardAgeMs, fakeBpState, fakeUtilPct,
        fakeRandomBetween, fakeDeliver, fakeLog
    };
    msgstoreInit(&no_notify_env);

    msgstoreSetNotice(true);
    int slot = msgstoreStore("OE1ABC", "DK5EN-9", 5, "hallo", 5);
    TEST_ASSERT_EQUAL_UINT8(1, msgstoreEntry(slot)->notice);   // still armed, just never sent
    TEST_ASSERT_TRUE(msgstoreDeliverNow(slot));

    msgstoreLoop();   // no crash; the ladder runs as if notify() did not exist

    TEST_ASSERT_EQUAL_INT(1, g_deliver_calls);
    TEST_ASSERT_EQUAL_UINT8(1, msgstoreEntry(slot)->attempt);
    TEST_ASSERT_EQUAL_UINT32(0, msgstoreCounters()->notified);

    msgstoreInit(&g_env);   // restore for the tests that follow
}

static void test_format_line_shows_sto(void)
{
    msgstoreConfigure(MSGSTORE_OWN, MSGSTORE_SLOTS_DEFAULT, MSGSTORE_HOLD_DEFAULT_H);
    msgstoreSetNotice(true);

    char buf[200];
    msgstoreFormatLine(buf, sizeof(buf));
    TEST_ASSERT_NOT_NULL(strstr(buf, "sto=0/0"));

    msgstoreStore("OE1ABC", "DK5EN-9", 5, "hallo", 5);
    msgstoreLoop();   // sends the pending notice

    msgstoreFormatLine(buf, sizeof(buf));
    TEST_ASSERT_NOT_NULL(strstr(buf, "sto=1/0"));
}

// ------------------------------------------------------------------ NULL-safe

static void test_null_arguments_are_safe(void)
{
    TEST_ASSERT_EQUAL(-1, msgstoreStore(NULL, "DK5EN-9", 1, "a", 1));
    TEST_ASSERT_EQUAL(-1, msgstoreStore("OE1ABC", NULL, 1, "a", 1));
    TEST_ASSERT_EQUAL(-1, msgstoreStore("OE1ABC", "DK5EN-9", 1, NULL, 1));

    msgstoreOnAck(NULL, "OE1ABC", 1);
    msgstoreOnAck("DK5EN-9", NULL, 1);
    msgstorePresence(NULL);
    msgstorePresence("");
    msgstoreOnPeerDelivery(NULL, 1);

    TEST_ASSERT_FALSE(msgstoreEligible(NULL));
    TEST_ASSERT_FALSE(msgstoreEligible(""));

    TEST_ASSERT_NULL(msgstoreEntry(-1));
    TEST_ASSERT_NULL(msgstoreEntry(MSGSTORE_SLOTS_MAX));

    TEST_ASSERT_FALSE(msgstorePurge(-1));
    TEST_ASSERT_FALSE(msgstoreDeliverNow(-1));
    TEST_ASSERT_FALSE(msgstoreDeliverNow(MSGSTORE_SLOTS_MAX));

    TEST_ASSERT_EQUAL(0, msgstoreFormatLine(NULL, 10));
    char buf[8];
    TEST_ASSERT_EQUAL(0, msgstoreFormatLine(buf, 0));

    msgstoreSetList(NULL);
    TEST_ASSERT_EQUAL_STRING("", msgstoreListCsv());

    // no crash, nothing left pending
    msgstoreLoop();
    TEST_ASSERT_EQUAL_UINT32(0, msgstoreNextActionInMs());
}


// ------------------------------------------------- SNF-GW-02: lock pairing

// Run `call` against a clean stats window and return the section counts.
struct LockDelta { uint32_t enters, exits, dmax; };

static LockDelta lockWindowBegin(void)
{
    msgstoreTestLockStatsReset();
    LockDelta d = {0, 0, 0};
    return d;
}

static LockDelta lockWindowEnd(void)
{
    LockDelta d;
    msgstoreTestLockStats(&d.enters, &d.exits, &d.dmax);
    return d;
}

static void assertPaired(LockDelta d, bool must_lock)
{
    TEST_ASSERT_EQUAL_UINT32(d.enters, d.exits);
    TEST_ASSERT_TRUE(d.dmax <= 1);
    TEST_ASSERT_EQUAL_UINT32(0, msgstoreTestLockDepth());
    if(must_lock)
        TEST_ASSERT_TRUE(d.enters >= 1);
}

static void test_lock_store_paths_paired(void)
{
    msgstoreConfigure(MSGSTORE_OWN, 2, MSGSTORE_HOLD_DEFAULT_H);

    // new entry
    lockWindowBegin();
    TEST_ASSERT_EQUAL(0, msgstoreStore("OE1ABC", "DK5EN-9", 1, "hallo", 5));
    assertPaired(lockWindowEnd(), true);

    // refresh (same payload) -- early return path inside the section
    lockWindowBegin();
    TEST_ASSERT_EQUAL(0, msgstoreStore("OE1ABC", "DK5EN-9", 1, "hallo", 5));
    assertPaired(lockWindowEnd(), true);

    // replace (wrapped NNN, other payload) -- second early return path
    lockWindowBegin();
    TEST_ASSERT_EQUAL(0, msgstoreStore("OE1ABC", "DK5EN-9", 1, "andere", 6));
    assertPaired(lockWindowEnd(), true);

    // fill the second slot, then table full -> drop path
    TEST_ASSERT_EQUAL(1, msgstoreStore("OE1ABC", "DK5EN-9", 2, "zwei", 4));
    lockWindowBegin();
    TEST_ASSERT_EQUAL(-1, msgstoreStore("OE1ABC", "DK5EN-9", 3, "drei", 4));
    assertPaired(lockWindowEnd(), true);
    TEST_ASSERT_EQUAL_UINT32(1, msgstoreCounters()->dropped_slots);

    // rejected before the section: null, bad length, own call -- paired (0/0)
    lockWindowBegin();
    TEST_ASSERT_EQUAL(-1, msgstoreStore(NULL, "DK5EN-9", 1, "a", 1));
    TEST_ASSERT_EQUAL(-1, msgstoreStore("OE1ABC", "DK5EN-9", 1, "a", 0));
    TEST_ASSERT_EQUAL(-1, msgstoreStore("DK5EN", "DK5EN-9", 1, "a", 1));
    TEST_ASSERT_EQUAL(-1, msgstoreStore("OE1ABC", "DK5EN", 1, "a", 1));
    assertPaired(lockWindowEnd(), false);
}

static void test_lock_ack_paths_paired(void)
{
    msgstoreConfigure(MSGSTORE_OWN, MSGSTORE_SLOTS_DEFAULT, MSGSTORE_HOLD_DEFAULT_H);
    TEST_ASSERT_EQUAL(0, msgstoreStore("OE1ABC", "DK5EN-9", 5, "hallo", 5));

    // no match -- full scan, falls out of the loop
    lockWindowBegin();
    msgstoreOnAck("DK5EN-8", "OE1ABC", 5);
    assertPaired(lockWindowEnd(), true);
    TEST_ASSERT_NOT_NULL(msgstoreEntry(0));

    // match -- leaves the loop early
    lockWindowBegin();
    msgstoreOnAck("DK5EN-9", "OE1ABC", 5);
    assertPaired(lockWindowEnd(), true);
    TEST_ASSERT_NULL(msgstoreEntry(0));

    // null arguments return before the section
    lockWindowBegin();
    msgstoreOnAck(NULL, "OE1ABC", 5);
    msgstoreOnAck("DK5EN-9", NULL, 5);
    assertPaired(lockWindowEnd(), false);
}

static void test_lock_presence_paths_paired(void)
{
    msgstoreConfigure(MSGSTORE_OWN, MSGSTORE_SLOTS_DEFAULT, MSGSTORE_HOLD_DEFAULT_H);

    // nothing held for that call
    lockWindowBegin();
    msgstorePresence("DK5EN-9");
    assertPaired(lockWindowEnd(), true);

    TEST_ASSERT_EQUAL(0, msgstoreStore("OE1ABC", "DK5EN-9", 5, "hallo", 5));
    TEST_ASSERT_EQUAL(1, msgstoreStore("OE1ABC", "DK5EN-9", 6, "welt", 4));

    // inside the 60 s settle window: scanned, nothing armed
    g_now += 30000;
    lockWindowBegin();
    msgstorePresence("DK5EN-9");
    assertPaired(lockWindowEnd(), true);
    TEST_ASSERT_EQUAL_UINT8(MSGSTORE_HELD, msgstoreEntry(0)->state);

    // two matches: the random draw sits between the locked phases, both slots arm
    g_now += 40000;
    lockWindowBegin();
    msgstorePresence("DK5EN-9");
    LockDelta d = lockWindowEnd();
    assertPaired(d, true);
    TEST_ASSERT_EQUAL_UINT8(MSGSTORE_ARMED, msgstoreEntry(0)->state);
    TEST_ASSERT_EQUAL_UINT8(MSGSTORE_ARMED, msgstoreEntry(1)->state);
    TEST_ASSERT_EQUAL_UINT32(g_now + MSGSTORE_JITTER_MIN_MS, msgstoreEntry(0)->next_ms);
    TEST_ASSERT_EQUAL_UINT32(g_now + MSGSTORE_JITTER_MIN_MS, msgstoreEntry(1)->next_ms);

    // null / empty return before the section
    lockWindowBegin();
    msgstorePresence(NULL);
    msgstorePresence("");
    assertPaired(lockWindowEnd(), false);
}

static void test_lock_peer_delivery_paths_paired(void)
{
    msgstoreConfigure(MSGSTORE_OWN, MSGSTORE_SLOTS_DEFAULT, MSGSTORE_HOLD_DEFAULT_H);
    TEST_ASSERT_EQUAL(0, msgstoreStore("OE1ABC", "DK5EN-9", 5, "hallo", 5));
    TEST_ASSERT_TRUE(msgstoreDeliverNow(0));   // ARMED

    lockWindowBegin();
    msgstoreOnPeerDelivery("OE1XYZ", 5);   // no match
    assertPaired(lockWindowEnd(), true);
    TEST_ASSERT_EQUAL_UINT8(MSGSTORE_ARMED, msgstoreEntry(0)->state);

    lockWindowBegin();
    msgstoreOnPeerDelivery("OE1ABC", 5);   // match
    assertPaired(lockWindowEnd(), true);
    TEST_ASSERT_EQUAL_UINT8(MSGSTORE_HELD, msgstoreEntry(0)->state);

    lockWindowBegin();
    msgstoreOnPeerDelivery(NULL, 5);
    assertPaired(lockWindowEnd(), false);
}

static void test_lock_loop_paths_paired(void)
{
    msgstoreConfigure(MSGSTORE_OWN, MSGSTORE_SLOTS_DEFAULT, MSGSTORE_HOLD_DEFAULT_H);

    // empty table: expiry/choose section only
    lockWindowBegin();
    msgstoreLoop();
    assertPaired(lockWindowEnd(), true);

    // due delivery: choose + snapshot + stamp
    TEST_ASSERT_EQUAL(0, msgstoreStore("OE1ABC", "DK5EN-9", 5, "hallo", 5));
    TEST_ASSERT_TRUE(msgstoreDeliverNow(0));
    lockWindowBegin();
    msgstoreLoop();
    LockDelta d = lockWindowEnd();
    assertPaired(d, true);
    TEST_ASSERT_TRUE(d.enters >= 3);
    TEST_ASSERT_EQUAL_INT(1, g_deliver_calls);
    TEST_ASSERT_EQUAL_UINT8(1, msgstoreEntry(0)->attempt);

    // deliver() refuses: return after the snapshot section
    g_now += MSGSTORE_STEP_MS;
    g_deliver_result = false;
    lockWindowBegin();
    msgstoreLoop();
    assertPaired(lockWindowEnd(), true);
    TEST_ASSERT_EQUAL_UINT8(1, msgstoreEntry(0)->attempt);
    g_deliver_result = true;

    // gate blocks (back-pressure): capblocked stamp section
    g_now += MSGSTORE_ACTION_GAP_MS;
    g_bp = 1;
    lockWindowBegin();
    msgstoreLoop();
    assertPaired(lockWindowEnd(), true);
    g_bp = 0;

    // notice path: choose + snapshot + stamp
    msgstoreSetNotice(true);
    TEST_ASSERT_EQUAL(1, msgstoreStore("OE1ABC", "DK5EN-9", 6, "welt", 4));
    g_now += MSGSTORE_ACTION_GAP_MS;
    lockWindowBegin();
    msgstoreLoop();
    d = lockWindowEnd();
    assertPaired(d, true);
    TEST_ASSERT_EQUAL_INT(1, g_notify_calls);
    TEST_ASSERT_EQUAL_UINT8(2, msgstoreEntry(1)->notice);

    // notify() refuses: early return after the snapshot section
    TEST_ASSERT_EQUAL(2, msgstoreStore("OE1ABC", "DK5EN-9", 7, "drei", 4));
    g_now += MSGSTORE_ACTION_GAP_MS;
    g_notify_result = false;
    lockWindowBegin();
    msgstoreLoop();
    assertPaired(lockWindowEnd(), true);
    TEST_ASSERT_EQUAL_UINT8(1, msgstoreEntry(2)->notice);
    g_notify_result = true;

    // expiry pass: storetime elapsed
    g_now += 25UL * 3600UL * 1000UL;
    lockWindowBegin();
    msgstoreLoop();
    assertPaired(lockWindowEnd(), true);
    TEST_ASSERT_EQUAL_INT(0, msgstoreUsed());
}

static void test_lock_operator_actions_paired(void)
{
    msgstoreConfigure(MSGSTORE_OWN, MSGSTORE_SLOTS_DEFAULT, MSGSTORE_HOLD_DEFAULT_H);
    TEST_ASSERT_EQUAL(0, msgstoreStore("OE1ABC", "DK5EN-9", 5, "hallo", 5));

    lockWindowBegin();
    TEST_ASSERT_TRUE(msgstoreDeliverNow(0));
    TEST_ASSERT_FALSE(msgstoreDeliverNow(0));    // ARMED already: refused inside the section
    TEST_ASSERT_FALSE(msgstoreDeliverNow(-1));
    TEST_ASSERT_FALSE(msgstoreDeliverNow(MSGSTORE_SLOTS_MAX));
    assertPaired(lockWindowEnd(), true);

    lockWindowBegin();
    TEST_ASSERT_TRUE(msgstorePurge(0));
    TEST_ASSERT_FALSE(msgstorePurge(0));         // already FREE
    TEST_ASSERT_FALSE(msgstorePurge(-1));
    TEST_ASSERT_FALSE(msgstorePurge(MSGSTORE_SLOTS_MAX));
    assertPaired(lockWindowEnd(), true);

    lockWindowBegin();
    msgstorePurgeAll();
    assertPaired(lockWindowEnd(), true);

    // configure: shrink path
    TEST_ASSERT_EQUAL(0, msgstoreStore("OE1ABC", "DK5EN-9", 5, "hallo", 5));
    lockWindowBegin();
    msgstoreConfigure(MSGSTORE_OWN, 1, MSGSTORE_HOLD_DEFAULT_H);
    assertPaired(lockWindowEnd(), true);
}

static void test_lock_not_held_in_env_callbacks_across_flow(void)
{
    // fakeNowMs/OwnCall/Random/Deliver/Notify/gates all call lockProbe();
    // run a flow that exercises every one of them, tearDown() asserts the
    // violation counter is zero.
    msgstoreConfigure(MSGSTORE_OWN, MSGSTORE_SLOTS_DEFAULT, MSGSTORE_HOLD_DEFAULT_H);
    msgstoreSetNotice(true);
    TEST_ASSERT_TRUE(msgstoreEligible("DK5EN-9"));
    TEST_ASSERT_EQUAL(0, msgstoreStore("OE1ABC", "DK5EN-9", 5, "hallo", 5));
    g_now += 70000;
    msgstorePresence("DK5EN-9");
    g_now += MSGSTORE_JITTER_MAX_MS;
    msgstoreLoop();                       // notice (notify)
    g_now += MSGSTORE_ACTION_GAP_MS;
    msgstoreLoop();                       // delivery (deliver)
    TEST_ASSERT_TRUE(g_notify_calls >= 1);
    TEST_ASSERT_TRUE(g_deliver_calls >= 1);
    TEST_ASSERT_EQUAL_INT(0, g_lock_violations);
}

static void test_lock_hook_during_deliver_still_guarded(void)
{
    // The re-entrant ack runs from inside deliver() (outside the lock) and
    // takes the lock itself: a depth-1 section, then the loop's stamp section.
    msgstoreConfigure(MSGSTORE_OWN, MSGSTORE_SLOTS_DEFAULT, MSGSTORE_HOLD_DEFAULT_H);
    TEST_ASSERT_EQUAL(0, msgstoreStore("OE1ABC", "DK5EN-9", 5, "hallo", 5));
    TEST_ASSERT_TRUE(msgstoreDeliverNow(0));
    g_deliver_reentrant_ack = true;
    lockWindowBegin();
    msgstoreLoop();
    assertPaired(lockWindowEnd(), true);
    TEST_ASSERT_NULL(msgstoreEntry(0));   // ack purged, loop did not resurrect it
    TEST_ASSERT_EQUAL_UINT32(1, msgstoreCounters()->purged_ack);
}

// ----------------------------------------------- SNF-GW-02: sameBaseCall

static void test_same_base_call_exported(void)
{
    TEST_ASSERT_TRUE(msgstoreSameBaseCall("DK5EN-1", "DK5EN-92"));
    TEST_ASSERT_TRUE(msgstoreSameBaseCall("DK5EN-1", "DK5EN-1"));
    TEST_ASSERT_TRUE(msgstoreSameBaseCall("DK5EN", "DK5EN-0"));   // SNF-GW-D4: bare == -0
    TEST_ASSERT_TRUE(msgstoreSameBaseCall("DK5EN-0", "DK5EN"));
    TEST_ASSERT_TRUE(msgstoreSameBaseCall("DK5EN", "DK5EN"));
    TEST_ASSERT_FALSE(msgstoreSameBaseCall("DK5EN-1", "DK5EM-1"));
    TEST_ASSERT_FALSE(msgstoreSameBaseCall("DK5EN", "DK5EM"));
    TEST_ASSERT_FALSE(msgstoreSameBaseCall("DK5EN-1", "DK5E-1"));    // prefix is not the same base
    TEST_ASSERT_FALSE(msgstoreSameBaseCall("DK5EN-1", "DK5ENX-1"));
    // empty / NULL / SSID-only never match, not even each other
    TEST_ASSERT_FALSE(msgstoreSameBaseCall("", ""));
    TEST_ASSERT_FALSE(msgstoreSameBaseCall("-1", "-1"));
    TEST_ASSERT_FALSE(msgstoreSameBaseCall(NULL, "DK5EN"));
    TEST_ASSERT_FALSE(msgstoreSameBaseCall("DK5EN", NULL));
    TEST_ASSERT_FALSE(msgstoreSameBaseCall(NULL, NULL));
}

// ---- SNF-ACK-01: acked tombstone ----------------------------------------

#define TOMB_CNT() (msgstoreCounters()->dropped_acked)
#define TOMB_SLOTS_N MSGSTORE_TOMB_SLOTS
#define TOMB_TTL_N MSGSTORE_TOMB_TTL_MS

static void tombSetup(void)
{
    msgstoreConfigure(MSGSTORE_LIST, MSGSTORE_SLOTS_DEFAULT, MSGSTORE_HOLD_DEFAULT_H);
    msgstoreSetList("OE1ABC");
    msgstoreSetNotice(true);
}

static void test_tomb_ack_before_store_blocks(void)
{
    tombSetup();
    msgstoreOnAck("OE1ABC", "DL1AAA", 450);
    TEST_ASSERT_EQUAL_INT(-1, msgstoreStore("DL1AAA", "OE1ABC", 450, "hi", 2));
    TEST_ASSERT_EQUAL_UINT8(0, msgstoreUsed());
    msgstoreLoop();
    TEST_ASSERT_EQUAL_INT(0, g_notify_calls);
    TEST_ASSERT_EQUAL_UINT32(1, TOMB_CNT());
}

static void test_tomb_store_after_purge_blocks(void)
{
    tombSetup();
    TEST_ASSERT_TRUE(msgstoreStore("DL1AAA", "OE1ABC", 450, "hi", 2) >= 0);
    msgstoreOnAck("OE1ABC", "DL1AAA", 450);
    TEST_ASSERT_EQUAL_UINT8(0, msgstoreUsed());
    TEST_ASSERT_EQUAL_INT(-1, msgstoreStore("DL1AAA", "OE1ABC", 450, "hi", 2));
    TEST_ASSERT_EQUAL_UINT8(0, msgstoreUsed());
    TEST_ASSERT_EQUAL_UINT32(1, TOMB_CNT());
}

static void test_tomb_other_nnn_stored(void)
{
    tombSetup();
    msgstoreOnAck("OE1ABC", "DL1AAA", 450);
    TEST_ASSERT_TRUE(msgstoreStore("DL1AAA", "OE1ABC", 451, "hi", 2) >= 0);
    TEST_ASSERT_EQUAL_UINT32(0, TOMB_CNT());
}

static void test_tomb_ttl_expires(void)
{
    tombSetup();
    msgstoreOnAck("OE1ABC", "DL1AAA", 450);
    g_now += TOMB_TTL_N + 1;
    TEST_ASSERT_TRUE(msgstoreStore("DL1AAA", "OE1ABC", 450, "hi", 2) >= 0);
    TEST_ASSERT_EQUAL_UINT32(0, TOMB_CNT());
}

static void test_tomb_ring_full_overwrites_oldest(void)
{
    tombSetup();
    for(unsigned k = 0; k < TOMB_SLOTS_N + 1; k++)
    {
        msgstoreOnAck("OE1ABC", "DL1AAA", (uint16_t)(100 + k));
        g_now += 10;
    }
    TEST_ASSERT_TRUE(msgstoreStore("DL1AAA", "OE1ABC", 100, "hi", 2) >= 0);   // first evicted
    TEST_ASSERT_EQUAL_INT(-1, msgstoreStore("DL1AAA", "OE1ABC", 101, "hi", 2));   // 2nd still blocks
    TEST_ASSERT_EQUAL_INT(-1, msgstoreStore("DL1AAA", "OE1ABC", (uint16_t)(100 + TOMB_SLOTS_N), "hi", 2));   // 33rd
}

static void test_tomb_not_eligible_no_tombstone(void)
{
    tombSetup();
    msgstoreOnAck("OE1XYZ", "DL1AAA", 450);   // acker not in the store set
    msgstoreSetList("OE1ABC,OE1XYZ");
    TEST_ASSERT_TRUE(msgstoreStore("DL1AAA", "OE1XYZ", 450, "hi", 2) >= 0);
    TEST_ASSERT_EQUAL_UINT32(0, TOMB_CNT());
}

static void test_tomb_reack_refreshes_stamp(void)
{
    tombSetup();
    msgstoreOnAck("OE1ABC", "DL1AAA", 450);
    g_now += 50UL * 60UL * 1000UL;   // 50 min: re-ack refreshes the stamp
    msgstoreOnAck("OE1ABC", "DL1AAA", 450);
    g_now += 20UL * 60UL * 1000UL;   // 70 min after the first ack, 20 after the second
    TEST_ASSERT_EQUAL_INT(-1, msgstoreStore("DL1AAA", "OE1ABC", 450, "hi", 2));
}

static void test_tomb_reack_takes_no_second_slot(void)
{
    tombSetup();
    msgstoreOnAck("OE1ABC", "DL1AAA", 100);              // slot 0
    for(unsigned k = 1; k < TOMB_SLOTS_N; k++)           // slots 1..31: ring full
        msgstoreOnAck("OE1ABC", "DL1AAA", (uint16_t)(100 + k));
    msgstoreOnAck("OE1ABC", "DL1AAA", 100);              // same key: refresh only, no write
    msgstoreOnAck("OE1ABC", "DL1AAA", (uint16_t)(100 + TOMB_SLOTS_N));   // evicts slot 0, not slot 1
    TEST_ASSERT_EQUAL_INT(-1, msgstoreStore("DL1AAA", "OE1ABC", 101, "hi", 2));
}

static void test_tomb_survives_purge_all(void)
{
    tombSetup();
    TEST_ASSERT_TRUE(msgstoreStore("DL1AAA", "OE1ABC", 450, "hi", 2) >= 0);
    msgstoreOnAck("OE1ABC", "DL1AAA", 450);
    msgstorePurgeAll();
    TEST_ASSERT_EQUAL_INT(-1, msgstoreStore("DL1AAA", "OE1ABC", 450, "hi", 2));
}

int main(int, char **)
{
    UNITY_BEGIN();

    RUN_TEST(test_off_mode_never_eligible);
    RUN_TEST(test_own_mode_matches_any_ssid_of_base_call);
    RUN_TEST(test_list_mode_with_and_without_ssid);
    RUN_TEST(test_heard_mode_window_edge);

    RUN_TEST(test_store_new_entry);
    RUN_TEST(test_store_rejects_own_call_as_src_or_dst);
    RUN_TEST(test_store_rejects_bad_length);
    RUN_TEST(test_refresh_same_payload_resets_to_held);
    RUN_TEST(test_replace_different_payload_resets_cycle);
    RUN_TEST(test_drop_when_full_never_evicts);

    RUN_TEST(test_ack_wrong_acker_does_not_purge);
    RUN_TEST(test_ack_correct_acker_purges);
    RUN_TEST(test_bytes_sums_used_slots_and_drops_on_purge);

    RUN_TEST(test_presence_before_60s_ignored);
    RUN_TEST(test_presence_after_60s_arms_with_jitter);
    RUN_TEST(test_presence_jitter_uses_hi_bound);
    RUN_TEST(test_presence_while_armed_does_not_restart_jitter);
    RUN_TEST(test_presence_while_ladder_is_ignored);
    RUN_TEST(test_presence_during_cooldown_ignored_until_next_ms);

    RUN_TEST(test_peer_cancel_from_armed);
    RUN_TEST(test_peer_cancel_from_ladder);

    RUN_TEST(test_deliver_call_receives_entry_fields);
    RUN_TEST(test_reentrant_ack_during_deliver_keeps_slot_free);

    RUN_TEST(test_wrap_due_check_across_wrap);
    RUN_TEST(test_wrap_candidate_pick_across_wrap);
    RUN_TEST(test_wrap_cooldown_release_across_wrap);
    RUN_TEST(test_wrap_storetime_drop_across_wrap);
    RUN_TEST(test_wrap_next_action_in_ms_across_wrap);

    RUN_TEST(test_full_ladder_timing_and_second_cycle);

    RUN_TEST(test_gap_blocks_second_action_within_30s);
    RUN_TEST(test_twenty_per_hour_ceiling);
    RUN_TEST(test_bp_state_blocks_and_counts);
    RUN_TEST(test_util_above_max_blocks);
    RUN_TEST(test_blocked_episode_counted_once_across_five_ticks);

    RUN_TEST(test_storetime_drop_after_a_completed_attempt);
    RUN_TEST(test_storetime_drop_counts_as_cap_when_never_attempted);

    RUN_TEST(test_copy_during_cooldown_changes_nothing);
    RUN_TEST(test_copy_during_ladder_changes_nothing);
    RUN_TEST(test_echo_copies_cannot_keep_slot_alive_past_storetime);
    RUN_TEST(test_replace_different_payload_after_delivery_began);
    RUN_TEST(test_copy_after_peer_cancel_keeps_clock_and_rearms);

    RUN_TEST(test_deliver_now_from_cooldown);
    RUN_TEST(test_deliver_false_retries_without_advancing);
    RUN_TEST(test_purge_and_purge_all);
    RUN_TEST(test_shrink_slots_frees_stranded_entries);

    RUN_TEST(test_format_line_content);
    RUN_TEST(test_log_stats_line);

    RUN_TEST(test_new_slot_sets_notice_pending_when_enabled);
    RUN_TEST(test_new_slot_no_notice_when_disabled);
    RUN_TEST(test_refresh_does_not_rearm_notice);
    RUN_TEST(test_loop_sends_notice_before_ladder_step);
    RUN_TEST(test_notify_receives_entry_fields);
    RUN_TEST(test_notify_false_retries_without_advancing);
    RUN_TEST(test_notice_blocked_episode_counted_once);
    RUN_TEST(test_ack_purge_clears_pending_notice);
    RUN_TEST(test_notice_ignored_when_env_has_no_notify);
    RUN_TEST(test_format_line_shows_sto);

    RUN_TEST(test_null_arguments_are_safe);

    RUN_TEST(test_lock_store_paths_paired);
    RUN_TEST(test_lock_ack_paths_paired);
    RUN_TEST(test_lock_presence_paths_paired);
    RUN_TEST(test_lock_peer_delivery_paths_paired);
    RUN_TEST(test_lock_loop_paths_paired);
    RUN_TEST(test_lock_operator_actions_paired);
    RUN_TEST(test_lock_not_held_in_env_callbacks_across_flow);
    RUN_TEST(test_lock_hook_during_deliver_still_guarded);
    RUN_TEST(test_same_base_call_exported);
    RUN_TEST(test_tomb_ack_before_store_blocks);
    RUN_TEST(test_tomb_store_after_purge_blocks);
    RUN_TEST(test_tomb_other_nnn_stored);
    RUN_TEST(test_tomb_ttl_expires);
    RUN_TEST(test_tomb_ring_full_overwrites_oldest);
    RUN_TEST(test_tomb_not_eligible_no_tombstone);
    RUN_TEST(test_tomb_reack_refreshes_stamp);
    RUN_TEST(test_tomb_reack_takes_no_second_slot);
    RUN_TEST(test_tomb_survives_purge_all);

    return UNITY_END();
}
