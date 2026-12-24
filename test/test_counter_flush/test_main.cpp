// Deferred message-counter write (src/counter_flush.h), used by
// flushDeferredCounters() in loop_functions.cpp: a frame only marks, the loop
// task writes, and no mark is lost.
#include <unity.h>
#include <counter_flush.h>

static int s_live, s_stored, s_writes;
static CounterFlush *s_f;

static bool save() { s_stored = s_live; s_writes++; return true; }
// a frame built while the flash write is running: counter advances and marks
static bool saveWithMarkDuringWrite() { save(); s_live++; s_f->mark(); return true; }

void setUp(void) { s_live = 0; s_stored = 0; s_writes = 0; }
void tearDown(void) {}

static void test_mark_alone_writes_nothing(void)
{
    CounterFlush f;
    f.mark();
    TEST_ASSERT_EQUAL(0, s_writes);
}

static void test_flush_without_mark_writes_nothing(void)
{
    CounterFlush f;
    TEST_ASSERT_FALSE(f.flush(save));
    TEST_ASSERT_EQUAL(0, s_writes);
}

static void test_value_is_read_at_write_time_and_written_once(void)
{
    CounterFlush f;
    s_live = 200; f.mark();
    s_live = 301; f.mark();
    TEST_ASSERT_TRUE(f.flush(save));
    TEST_ASSERT_EQUAL(301, s_stored);
    TEST_ASSERT_FALSE(f.flush(save));
    TEST_ASSERT_EQUAL(1, s_writes);
}

static void test_mark_during_write_is_not_lost(void)
{
    CounterFlush f;
    s_f = &f;
    s_live = 200; f.mark();
    TEST_ASSERT_TRUE(f.flush(saveWithMarkDuringWrite));
    TEST_ASSERT_TRUE(f.flush(save));
    TEST_ASSERT_EQUAL(201, s_stored);
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_mark_alone_writes_nothing);
    RUN_TEST(test_flush_without_mark_writes_nothing);
    RUN_TEST(test_value_is_read_at_write_time_and_written_once);
    RUN_TEST(test_mark_during_write_is_not_lost);
    return UNITY_END();
}
