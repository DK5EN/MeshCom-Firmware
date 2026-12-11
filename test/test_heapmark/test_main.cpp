/**
 * AU-33 heap marks (src/instrument_heapmark.h): pure frozen-head + rolling-tail log, delta, tag and line formatting.
 */
#include <unity.h>
#include <string.h>

#include "instrument_heapmark.h"

void setUp(void) {}
void tearDown(void) {}

static HmEntry mk(const char *tag, uint32_t ms, uint32_t f, bool have, uint32_t prev)
{
    HmEntry e;
    hmFill(&e, HMARK_KIND_MARK, tag, ms, f, 1000, 900, 5000, have, prev);
    return e;
}

static void test_delta_sign_and_first(void)
{
    TEST_ASSERT_EQUAL_INT32(0, mk("a", 1, 5000, false, 0).delta);
    TEST_ASSERT_EQUAL_INT32(-300, mk("a", 1, 4700, true, 5000).delta);
    TEST_ASSERT_EQUAL_INT32(300, mk("a", 1, 5300, true, 5000).delta);
    TEST_ASSERT_EQUAL_INT32(-4000000, hmDelta(0, 4000000));
}

static void test_tag_truncation(void)
{
    char t[HMARK_TAG_LEN];
    hmCopyTag(t, sizeof(t), "0123456789012345678901234567890123");
    TEST_ASSERT_EQUAL_UINT(HMARK_TAG_LEN - 1, strlen(t));
    TEST_ASSERT_EQUAL_STRING("01234567890123456789012", t);
    hmCopyTag(t, sizeof(t), NULL);
    TEST_ASSERT_EQUAL_STRING("", t);
    hmCopyTag(t, 1, "abc");
    TEST_ASSERT_EQUAL_STRING("", t);
}

static void test_format_mark(void)
{
    HmEntry e = mk("ble", 1234, 89172, true, 155212);
    char b[160];
    hmFormat(b, sizeof(b), &e);
    TEST_ASSERT_EQUAL_STRING("[HMARK];ble;ms;1234;if;89172;d;-66040;ib;1000;im;900;pf;5000\n", b);
}

static void test_format_task(void)
{
    HmEntry e;
    hmFill(&e, HMARK_KIND_TASK, "audio", 10, 70000, 1, 1, 1, true, 71000);
    e.stack = 8192;
    e.ok = 1;
    char b[160];
    hmFormat(b, sizeof(b), &e);
    TEST_ASSERT_EQUAL_STRING("[HMARK];task;audio;stack;8192;ok;1;if;70000;d;-1000\n", b);
    e.ok = 0;
    hmFormat(b, sizeof(b), &e);
    TEST_ASSERT_NOT_NULL(strstr(b, ";ok;0;"));
}

/* Frozen head (first headCap marks never overwritten) + rolling tail (newest tailCap). */
static void push_n(HmLog *l, uint32_t from, uint32_t to)
{
    for (uint32_t i = from; i < to; i++)
    {
        HmEntry e = mk("m", i, 1000 + i, false, 0);
        hmLogPush(l, &e);
    }
}

static void test_log_partial_all_in_head(void)
{
    static HmEntry store[5 + 3];
    HmLog l = hmLogInit(store, 5, 3);
    push_n(&l, 0, 4);
    TEST_ASSERT_EQUAL_UINT32(4, l.total);
    TEST_ASSERT_EQUAL_UINT32(4, hmLogCount(&l));
    TEST_ASSERT_EQUAL_UINT32(0, hmLogDropped(&l));
    TEST_ASSERT_EQUAL_UINT32(0, hmLogAt(&l, 0)->ms);
    TEST_ASSERT_EQUAL_UINT32(3, hmLogAt(&l, 3)->ms);
}

static void test_log_head_frozen_tail_rolls(void)
{
    static HmEntry store[5 + 3];
    HmLog l = hmLogInit(store, 5, 3);
    push_n(&l, 0, 20);                              /* 5 head + 15 tail pushes, tail keeps the newest 3 */
    TEST_ASSERT_EQUAL_UINT32(20, l.total);
    TEST_ASSERT_EQUAL_UINT32(8, hmLogCount(&l));
    TEST_ASSERT_EQUAL_UINT32(12, hmLogDropped(&l));
    for (uint32_t i = 0; i < 5; i++)                /* the early boot marks survive */
        TEST_ASSERT_EQUAL_UINT32(i, hmLogAt(&l, i)->ms);
    TEST_ASSERT_EQUAL_UINT32(17, hmLogAt(&l, 5)->ms);   /* tail: oldest first */
    TEST_ASSERT_EQUAL_UINT32(18, hmLogAt(&l, 6)->ms);
    TEST_ASSERT_EQUAL_UINT32(19, hmLogAt(&l, 7)->ms);
}

static void test_log_tail_partial_and_exact_boundaries(void)
{
    static HmEntry store[5 + 3];
    HmLog l = hmLogInit(store, 5, 3);
    push_n(&l, 0, 5);                               /* exactly full head, empty tail */
    TEST_ASSERT_EQUAL_UINT32(5, hmLogCount(&l));
    TEST_ASSERT_EQUAL_UINT32(0, hmLogDropped(&l));
    push_n(&l, 5, 7);                               /* tail half full */
    TEST_ASSERT_EQUAL_UINT32(7, hmLogCount(&l));
    TEST_ASSERT_EQUAL_UINT32(5, hmLogAt(&l, 5)->ms);
    TEST_ASSERT_EQUAL_UINT32(6, hmLogAt(&l, 6)->ms);
    push_n(&l, 7, 8);                               /* tail exactly full, nothing dropped yet */
    TEST_ASSERT_EQUAL_UINT32(8, hmLogCount(&l));
    TEST_ASSERT_EQUAL_UINT32(0, hmLogDropped(&l));
    TEST_ASSERT_EQUAL_UINT32(7, hmLogAt(&l, 7)->ms);
    push_n(&l, 8, 9);                               /* first overwrite of the tail */
    TEST_ASSERT_EQUAL_UINT32(1, hmLogDropped(&l));
    TEST_ASSERT_EQUAL_UINT32(6, hmLogAt(&l, 5)->ms);
    TEST_ASSERT_EQUAL_UINT32(8, hmLogAt(&l, 7)->ms);
}

static void test_log_boot_sized_default(void)
{
    /* a T-Deck boot makes ~60 marks before boot:ready, ~5 per sound after it: boot marks must stay */
    static HmEntry store[HMARK_HEAD_LEN + HMARK_TAIL_LEN];
    HmLog l = hmLogInit(store, HMARK_HEAD_LEN, HMARK_TAIL_LEN);
    push_n(&l, 0, 60 + 40 * 5);
    TEST_ASSERT_EQUAL_UINT32(HMARK_HEAD_LEN + HMARK_TAIL_LEN, hmLogCount(&l));
    for (uint32_t i = 0; i < 60; i++)
        TEST_ASSERT_EQUAL_UINT32(i, hmLogAt(&l, i)->ms);
    TEST_ASSERT_EQUAL_UINT32(60 + 40 * 5 - 1, hmLogAt(&l, hmLogCount(&l) - 1)->ms);
}

static void test_log_fallback_size_and_unset(void)
{
    TEST_ASSERT_TRUE(HMARK_FALLBACK_HEAD_LEN + HMARK_FALLBACK_TAIL_LEN <= 32);
    TEST_ASSERT_TRUE(HMARK_HEAD_LEN >= 80);
    HmLog none = hmLogInit(NULL, 4, 4);             /* no storage: pushes are counted, nothing stored */
    push_n(&none, 0, 3);
    TEST_ASSERT_EQUAL_UINT32(0, hmLogCount(&none));
}

static void test_noop_off_target(void)
{
    /* native: INSTRUMENT_ENABLED is forced to 0, the calls must exist and do nothing */
    TEST_ASSERT_EQUAL_INT(0, HEAPMARK_ENABLED);
    instrument_heapmark("x");
    instrument_heapmark_task("t", 1, true);
    instrument_heapmark_dump();
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_delta_sign_and_first);
    RUN_TEST(test_tag_truncation);
    RUN_TEST(test_format_mark);
    RUN_TEST(test_format_task);
    RUN_TEST(test_log_partial_all_in_head);
    RUN_TEST(test_log_head_frozen_tail_rolls);
    RUN_TEST(test_log_tail_partial_and_exact_boundaries);
    RUN_TEST(test_log_boot_sized_default);
    RUN_TEST(test_log_fallback_size_and_unset);
    RUN_TEST(test_noop_off_target);
    return UNITY_END();
}
