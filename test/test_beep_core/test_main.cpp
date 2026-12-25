// NOTIFY-01 W1-A: unified beeper core (src/beep_core.h), pure host tests.
// The expected step lists are derived by hand from src/nrf52/t114_beep.cpp (DH1FR, #1347):
// that file is board-guarded and drives the PWM hardware, so it cannot be included here.
#include <unity.h>
#include <stdint.h>
#include <string.h>
#include "beep_core.h"
#include "../support/repo_file.h"
#include "../support/command_source.h"
#include <string>

void setUp() {}
void tearDown() {}

static void expectSteps(const BeepSeq &s, const BeepStep *e, size_t n)
{
    TEST_ASSERT_EQUAL_UINT(n, s.n);
    for(size_t i = 0; i < n; i++)
    {
        TEST_ASSERT_EQUAL_UINT16(e[i].hz, beepSeqStep(s, i).hz);
        TEST_ASSERT_EQUAL_UINT16(e[i].ms, beepSeqStep(s, i).ms);
    }
}
#define EXPECT_STEPS(seq, ...) do { const BeepStep e_[] = { __VA_ARGS__ }; expectSteps(seq, e_, sizeof(e_) / sizeof(e_[0])); } while(0)

static void expectSameSteps(const BeepSeq &a, uint8_t ao, const BeepSeq &b, uint8_t bo, uint8_t n)
{
    for(uint8_t i = 0; i < n; i++)
    {
        TEST_ASSERT_EQUAL_UINT16(beepSeqStep(a, ao + i).hz, beepSeqStep(b, bo + i).hz);
        TEST_ASSERT_EQUAL_UINT16(beepSeqStep(a, ao + i).ms, beepSeqStep(b, bo + i).ms);
    }
}

static uint32_t totalMs(const BeepSeq &s)
{
    uint32_t t = 0;
    for(uint8_t i = 0; i < s.n; i++) t += beepSeqStep(s, i).ms;
    return t;
}

// ---- T114 equivalence --------------------------------------------------------------------

void test_pattern_msg()   { BeepSeq s = {}; beepBuildMsg(s);   EXPECT_STEPS(s, {3400, 120}); }
void test_pattern_group() { BeepSeq s = {}; beepBuildGroup(s); EXPECT_STEPS(s, {3400, 30}, {0, 50}, {3400, 30}); }
void test_pattern_pos()   { BeepSeq s = {}; beepBuildPos(s);   EXPECT_STEPS(s, {3400, 30}); }
void test_pattern_start() { BeepSeq s = {}; beepBuildStart(s); EXPECT_STEPS(s, {3000, 200}, {3400, 200}); }
void test_pattern_wake()  { BeepSeq s = {}; beepBuildWake(s);  EXPECT_STEPS(s, {2600, 150}, {0, 50}, {3400, 150}); }
void test_pattern_sleep() { BeepSeq s = {}; beepBuildSleep(s); EXPECT_STEPS(s, {3400, 200}, {3000, 200}); }

void test_builder_replaces_previous_content()
{
    BeepSeq s = {};
    beepBuildGroup(s);
    beepBuildMsg(s);
    EXPECT_STEPS(s, {3400, 120});
}

void test_seq_static_size_budget()
{
    TEST_ASSERT_TRUE(sizeof(BeepSeq) <= 160);
}

static void expectTableCodes(const BeepSeq &s)
{
    TEST_ASSERT_FALSE(s.has_custom);
    for(uint8_t i = 0; i < s.n; i++)
        TEST_ASSERT_TRUE(s.code[i] < BEEP_NSTEPS);
}

void test_every_builder_uses_table_codes_only()
{
    BeepSeq s = {};
    beepBuildMsg(s);   expectTableCodes(s);
    beepBuildPos(s);   expectTableCodes(s);
    beepBuildGroup(s); expectTableCodes(s);
    beepBuildStart(s); expectTableCodes(s);
    beepBuildWake(s);  expectTableCodes(s);
    beepBuildSleep(s); expectTableCodes(s);
    const char *all = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789/";
    for(const char *p = all; *p; p++)
    {
        char one[2] = { *p, 0 };
        beepBuildMorse(s, one); expectTableCodes(s);
    }
    beepBuildMorse(s, all);
    expectTableCodes(s);
    beepBuildAlarmCycle(s, BEEP_ALARM_DM, "DK5EN-14");  expectTableCodes(s);
    beepBuildAlarmCycle(s, BEEP_ALARM_EMC, "DK5EN-14"); expectTableCodes(s);
    beepBuildTest(s, "DK5EN-14"); expectTableCodes(s);
}

void test_custom_tone_plays_exactly_after_previous_sequence()
{
    BeepCore c = {};
    beepCoreTone(c, 1234, 77, 0);
    beepCoreTick(c, 1000);
    BeepOut o = beepCoreTone(c, 4321, 99, 2000);
    TEST_ASSERT_TRUE(o.change);
    TEST_ASSERT_EQUAL_UINT16(4321, o.hz);
    TEST_ASSERT_EQUAL_UINT32(99, c.seq.dur);
    o = beepCoreTick(c, 2099);
    TEST_ASSERT_TRUE(o.change);
    TEST_ASSERT_EQUAL_UINT16(0, o.hz);
    // a built-in sequence in between, then another custom tone
    beepBuildMorse(c.seq, "DK5EN");
    beepSeqBegin(c.seq, 3000);
    c.seq.run = false;
    o = beepCoreTone(c, 777, 13, 4000);
    TEST_ASSERT_EQUAL_UINT16(777, o.hz);
    TEST_ASSERT_EQUAL_UINT32(13, c.seq.dur);
}

void test_second_different_custom_pair_is_dropped()
{
    BeepSeq s = {};
    beepSeqAdd(s, 1111, 22);
    beepSeqAdd(s, 1111, 22);
    beepSeqAdd(s, 2222, 33);
    TEST_ASSERT_EQUAL_UINT(2, s.n);
    TEST_ASSERT_EQUAL_UINT16(1111, beepSeqStep(s, 1).hz);
    beepSeqClear(s);
    beepSeqAdd(s, 2222, 33);
    TEST_ASSERT_EQUAL_UINT(1, s.n);
    TEST_ASSERT_EQUAL_UINT16(2222, beepSeqStep(s, 0).hz);
    TEST_ASSERT_EQUAL_UINT16(33, beepSeqStep(s, 0).ms);
}

void test_morse_dk5en14()
{
    BeepSeq s = {};
    beepBuildMorse(s, "DK5EN-14");
    // D = -..  then letter gap (50 element gap + 100)
    const BeepStep d[] = { {3400, 150}, {0, 50}, {3400, 50}, {0, 50}, {3400, 50}, {0, 50}, {0, 100} };
    for(size_t i = 0; i < 7; i++)
    {
        TEST_ASSERT_EQUAL_UINT16(d[i].hz, beepSeqStep(s, i).hz);
        TEST_ASSERT_EQUAL_UINT16(d[i].ms, beepSeqStep(s, i).ms);
    }
    // 14 elements (10 dots, 4 dashes) with 2 steps each, plus 5 letter gaps
    TEST_ASSERT_EQUAL_UINT(33, s.n);
    TEST_ASSERT_EQUAL_UINT32(10 * 50 + 4 * 150 + 14 * 50 + 5 * 100, totalMs(s));
    // last letter N = -. ; the final steps are dot, element gap, letter gap
    TEST_ASSERT_EQUAL_UINT16(150, beepSeqStep(s, 28).ms);   // dash
    TEST_ASSERT_EQUAL_UINT16(3400, beepSeqStep(s, 30).hz); TEST_ASSERT_EQUAL_UINT16(50, beepSeqStep(s, 30).ms);   // dot
    TEST_ASSERT_EQUAL_UINT16(0, beepSeqStep(s, 31).hz);    TEST_ASSERT_EQUAL_UINT16(50, beepSeqStep(s, 31).ms);
    TEST_ASSERT_EQUAL_UINT16(0, beepSeqStep(s, 32).hz);    TEST_ASSERT_EQUAL_UINT16(100, beepSeqStep(s, 32).ms);
}

void test_morse_ssid_left_out()
{
    BeepSeq a = {}, b = {};
    beepBuildMorse(a, "DK5EN-14");
    beepBuildMorse(b, "DK5EN");
    TEST_ASSERT_EQUAL_UINT(b.n, a.n);
    expectSameSteps(b, 0, a, 0, a.n);
    beepBuildMorse(b, "DK5EN-");
    TEST_ASSERT_EQUAL_UINT(a.n, b.n);
}

void test_morse_lowercase_and_slash()
{
    BeepSeq a = {}, b = {};
    beepBuildMorse(a, "dk5en");
    beepBuildMorse(b, "DK5EN");
    TEST_ASSERT_EQUAL_UINT(b.n, a.n);
    expectSameSteps(b, 0, a, 0, a.n);
    beepBuildMorse(a, "/");   // -..-.
    TEST_ASSERT_EQUAL_UINT(11, a.n);   // 5 elements x 2 + letter gap
    TEST_ASSERT_EQUAL_UINT16(150, beepSeqStep(a, 0).ms);
    TEST_ASSERT_EQUAL_UINT16(150, beepSeqStep(a, 6).ms);
    TEST_ASSERT_EQUAL_UINT16(50, beepSeqStep(a, 8).ms);
}

void test_morse_unknown_chars_skipped()
{
    BeepSeq a = {}, b = {};
    beepBuildMorse(a, "D!K#5.E N");
    beepBuildMorse(b, "DK5EN");
    TEST_ASSERT_EQUAL_UINT(b.n, a.n);
    expectSameSteps(b, 0, a, 0, a.n);
}

void test_morse_empty_and_null()
{
    BeepSeq s = {};
    beepBuildMorse(s, "");
    TEST_ASSERT_EQUAL_UINT(0, s.n);
    beepBuildMorse(s, "-14");
    TEST_ASSERT_EQUAL_UINT(0, s.n);
    beepBuildMorse(s, nullptr);
    TEST_ASSERT_EQUAL_UINT(0, s.n);
}

void test_morse_all_digits_and_letters_nonempty()
{
    BeepSeq s = {};
    for(char c = '0'; c <= '9'; c++) { char t[2] = { c, 0 }; beepBuildMorse(s, t); TEST_ASSERT_EQUAL_UINT(11, s.n); }
    for(char c = 'A'; c <= 'Z'; c++) { char t[2] = { c, 0 }; beepBuildMorse(s, t); TEST_ASSERT_TRUE(s.n >= 3); }
}

void test_morse_128_step_cap()
{
    BeepSeq s = {};
    beepBuildMorse(s, "00000000000000000000");   // 11 steps each: 20 zeros overflow the 128 steps
    TEST_ASSERT_EQUAL_UINT(BEEP_MAX_STEPS, s.n);
    TEST_ASSERT_EQUAL_UINT(128, BEEP_MAX_STEPS);
}

// ---- sequencer ---------------------------------------------------------------------------

void test_seq_timing()
{
    BeepSeq s = {};
    beepBuildGroup(s);
    BeepOut o = beepSeqBegin(s, 1000);
    TEST_ASSERT_TRUE(o.change); TEST_ASSERT_EQUAL_UINT16(3400, o.hz);
    o = beepSeqTick(s, 1029);
    TEST_ASSERT_FALSE(o.change);
    o = beepSeqTick(s, 1030);
    TEST_ASSERT_TRUE(o.change); TEST_ASSERT_EQUAL_UINT16(0, o.hz);
    o = beepSeqTick(s, 1079);
    TEST_ASSERT_FALSE(o.change);
    o = beepSeqTick(s, 1080);
    TEST_ASSERT_TRUE(o.change); TEST_ASSERT_EQUAL_UINT16(3400, o.hz);
    o = beepSeqTick(s, 1109);
    TEST_ASSERT_FALSE(o.change);
    TEST_ASSERT_TRUE(s.run);
    o = beepSeqTick(s, 1110);
    TEST_ASSERT_TRUE(o.change); TEST_ASSERT_EQUAL_UINT16(0, o.hz);
    TEST_ASSERT_FALSE(s.run);
    o = beepSeqTick(s, 1200);   // idle: nothing more
    TEST_ASSERT_FALSE(o.change);
}

void test_seq_late_tick_starts_next_step_at_tick_time()
{
    BeepSeq s = {};
    beepBuildGroup(s);
    beepSeqBegin(s, 0);
    beepSeqTick(s, 500);   // very late: step 1 (silence) starts at 500
    BeepOut o = beepSeqTick(s, 549);
    TEST_ASSERT_FALSE(o.change);
    o = beepSeqTick(s, 550);
    TEST_ASSERT_TRUE(o.change); TEST_ASSERT_EQUAL_UINT16(3400, o.hz);
}

void test_seq_millis_wrap()
{
    BeepSeq s = {};
    beepBuildGroup(s);
    uint32_t t0 = 0xFFFFFFF0u;
    beepSeqBegin(s, t0);
    BeepOut o = beepSeqTick(s, t0 + 29);   // 0x0000000D after the wrap
    TEST_ASSERT_FALSE(o.change);
    o = beepSeqTick(s, t0 + 30);
    TEST_ASSERT_TRUE(o.change); TEST_ASSERT_EQUAL_UINT16(0, o.hz);
    TEST_ASSERT_TRUE(t0 + 30 < t0);   // really wrapped
}

void test_seq_empty_does_not_run()
{
    BeepSeq s = {};
    BeepOut o = beepSeqBegin(s, 5);
    TEST_ASSERT_FALSE(o.change);
    TEST_ASSERT_FALSE(s.run);
}

void test_core_ignores_request_while_running()
{
    BeepCore c = {};
    BeepOut o = beepCorePlay(c, BEEP_PAT_MSG, nullptr, 0);
    TEST_ASSERT_TRUE(o.change); TEST_ASSERT_EQUAL_UINT16(3400, o.hz);
    o = beepCorePlay(c, BEEP_PAT_GROUP, nullptr, 10);
    TEST_ASSERT_FALSE(o.change);
    o = beepCoreTone(c, 1000, 50, 10);
    TEST_ASSERT_FALSE(o.change);
    TEST_ASSERT_EQUAL_UINT(1, c.seq.n);        // still the msg tone
    o = beepCoreTick(c, 120);
    TEST_ASSERT_TRUE(o.change); TEST_ASSERT_EQUAL_UINT16(0, o.hz);
    o = beepCorePlay(c, BEEP_PAT_POS, nullptr, 121);   // idle again: accepted
    TEST_ASSERT_TRUE(o.change); TEST_ASSERT_EQUAL_UINT16(3400, o.hz);
}

void test_core_tone_custom()
{
    BeepCore c = {};
    BeepOut o = beepCoreTone(c, 1234, 77, 0);
    TEST_ASSERT_TRUE(o.change); TEST_ASSERT_EQUAL_UINT16(1234, o.hz);
    o = beepCoreTick(c, 76); TEST_ASSERT_FALSE(o.change);
    o = beepCoreTick(c, 77); TEST_ASSERT_TRUE(o.change); TEST_ASSERT_EQUAL_UINT16(0, o.hz);
}

void test_core_sleep_preempts_running()
{
    BeepCore c = {};
    beepCorePlay(c, BEEP_PAT_GROUP, nullptr, 0);
    BeepOut o = beepCorePlay(c, BEEP_PAT_SLEEP, nullptr, 5);
    TEST_ASSERT_TRUE(o.change); TEST_ASSERT_EQUAL_UINT16(3400, o.hz);
    EXPECT_STEPS(c.seq, {3400, 200}, {3000, 200});
    o = beepCoreTick(c, 205);
    TEST_ASSERT_TRUE(o.change); TEST_ASSERT_EQUAL_UINT16(3000, o.hz);
}

void test_core_morse_pattern()
{
    BeepCore c = {};
    BeepOut o = beepCorePlay(c, BEEP_PAT_MORSE, "DK5EN-14", 0);
    TEST_ASSERT_TRUE(o.change); TEST_ASSERT_EQUAL_UINT16(3400, o.hz);
    TEST_ASSERT_EQUAL_UINT(33, c.seq.n);
}

// ---- classifier --------------------------------------------------------------------------

static BeepKind cls(const char *dest, const char *src, uint32_t group, uint32_t emgrp, uint32_t id, bool alarm, BeepIdRing &r)
{
    return beepClassify(dest, src, "DK5EN-14", group, emgrp, id, alarm, &r);
}

void test_classify_dm_alarm_off_on()
{
    BeepIdRing r = {};
    TEST_ASSERT_EQUAL(BEEP_K_DM, cls("DK5EN-14", "OE1ABC-1", 0, 0, 1, false, r));
    TEST_ASSERT_EQUAL(BEEP_K_DM_ALARM, cls("DK5EN-14", "OE1ABC-1", 0, 0, 2, true, r));
}

void test_classify_other_dm_is_msg()
{
    BeepIdRing r = {};
    TEST_ASSERT_EQUAL(BEEP_K_MSG, cls("DK5EN-15", "OE1ABC-1", 0, 0, 1, true, r));
    TEST_ASSERT_EQUAL(BEEP_K_MSG, cls("*", "OE1ABC-1", 0, 0, 2, true, r));
}

void test_classify_group_and_emergency()
{
    BeepIdRing r = {};
    TEST_ASSERT_EQUAL(BEEP_K_GROUP, cls("262", "OE1ABC-1", 262, 0, 1, true, r));
    TEST_ASSERT_EQUAL(BEEP_K_GROUP, cls("262", "OE1ABC-1", 262, 112, 2, true, r));   // other group
    TEST_ASSERT_EQUAL(BEEP_K_EMC_ALARM, cls("112", "OE1ABC-1", 112, 112, 3, true, r));
    TEST_ASSERT_EQUAL(BEEP_K_GROUP, cls("112", "OE1ABC-1", 112, 112, 4, false, r));   // alarm off: single tone
}

void test_classify_emgrp_zero_is_off()
{
    BeepIdRing r = {};
    TEST_ASSERT_EQUAL(BEEP_K_GROUP, cls("0", "OE1ABC-1", 5, 0, 1, true, r));
    TEST_ASSERT_EQUAL(BEEP_K_MSG, cls("*", "OE1ABC-1", 0, 0, 2, true, r));   // group 0 with emgrp 0 is no emergency
}

void test_classify_own_echo_none()
{
    BeepIdRing r = {};
    TEST_ASSERT_EQUAL(BEEP_K_NONE, cls("DK5EN-14", "DK5EN-14", 0, 0, 1, true, r));
    TEST_ASSERT_EQUAL(BEEP_K_NONE, cls("112", "DK5EN-14", 112, 112, 2, true, r));
    TEST_ASSERT_EQUAL(BEEP_K_NONE, cls("262", "DK5EN-14", 262, 0, 3, false, r));
}

void test_classify_same_msg_id_alarms_once()
{
    BeepIdRing r = {};
    TEST_ASSERT_EQUAL(BEEP_K_DM_ALARM, cls("DK5EN-14", "OE1ABC-1", 0, 0, 77, true, r));
    TEST_ASSERT_EQUAL(BEEP_K_NONE, cls("DK5EN-14", "OE1ABC-1", 0, 0, 77, true, r));
    TEST_ASSERT_EQUAL(BEEP_K_EMC_ALARM, cls("112", "OE1ABC-1", 112, 112, 78, true, r));
    TEST_ASSERT_EQUAL(BEEP_K_NONE, cls("112", "OE1ABC-1", 112, 112, 78, true, r));
}

void test_classify_msg_id_ring_only_for_alarm_kinds()
{
    BeepIdRing r = {};
    TEST_ASSERT_EQUAL(BEEP_K_MSG, cls("*", "A", 0, 0, 5, true, r));
    TEST_ASSERT_EQUAL(BEEP_K_MSG, cls("*", "A", 0, 0, 5, true, r));
    TEST_ASSERT_EQUAL(BEEP_K_DM, cls("DK5EN-14", "A", 0, 0, 6, false, r));   // alarm off: plain DM, not deduped
    TEST_ASSERT_EQUAL(BEEP_K_DM, cls("DK5EN-14", "A", 0, 0, 6, false, r));
}

void test_classify_ring_holds_eight_ids()
{
    BeepIdRing r = {};
    for(uint32_t id = 1; id <= 8; id++)
        TEST_ASSERT_EQUAL(BEEP_K_DM_ALARM, cls("DK5EN-14", "A", 0, 0, id, true, r));
    TEST_ASSERT_EQUAL(BEEP_K_NONE, cls("DK5EN-14", "A", 0, 0, 1, true, r));    // oldest still known
    TEST_ASSERT_EQUAL(BEEP_K_DM_ALARM, cls("DK5EN-14", "A", 0, 0, 9, true, r));   // pushes id 1 out
    TEST_ASSERT_EQUAL(BEEP_K_DM_ALARM, cls("DK5EN-14", "A", 0, 0, 1, true, r));   // forgotten: alarms again
}

void test_classify_msg_id_zero_never_deduped()
{
    BeepIdRing r = {};
    TEST_ASSERT_EQUAL(BEEP_K_DM_ALARM, cls("DK5EN-14", "A", 0, 0, 0, true, r));
    TEST_ASSERT_EQUAL(BEEP_K_DM_ALARM, cls("DK5EN-14", "A", 0, 0, 0, true, r));
}

void test_classify_null_safe()
{
    BeepIdRing r = {};
    TEST_ASSERT_EQUAL(BEEP_K_MSG, beepClassify(nullptr, nullptr, "DK5EN-14", 0, 0, 1, true, &r));
    TEST_ASSERT_EQUAL(BEEP_K_MSG, beepClassify("*", "A", nullptr, 0, 0, 1, true, nullptr));
    TEST_ASSERT_EQUAL(BEEP_K_MSG, beepClassify("", "A", "", 0, 0, 1, true, &r));   // empty own call matches nothing
}

// The loop ticks once per pass; one tick advances at most one step.
static void advance(BeepCore &c, uint32_t from, uint32_t to)
{
    for(uint32_t t = from + 1; t <= to; t++) beepCoreTick(c, t);
}

// ---- alarm -------------------------------------------------------------------------------

void test_alarm_cycle_builders()
{
    BeepSeq s = {};
    beepBuildAlarmCycle(s, BEEP_ALARM_EMC, "");
    EXPECT_STEPS(s, {3400, 100}, {0, 100}, {3400, 100}, {0, 100}, {3400, 100}, {0, 100}, {0, 400});
    beepBuildAlarmCycle(s, BEEP_ALARM_DM, "E");
    EXPECT_STEPS(s, {3400, 50}, {0, 50}, {0, 100}, {0, 3000});
    BeepSeq m = {};
    beepBuildMorse(m, "DK5EN");
    beepBuildAlarmCycle(s, BEEP_ALARM_DM, "DK5EN-14");
    TEST_ASSERT_EQUAL_UINT(m.n + 1, s.n);
    expectSameSteps(m, 0, s, 0, m.n);
    TEST_ASSERT_EQUAL_UINT16(0, beepSeqStep(s, m.n).hz);
    TEST_ASSERT_EQUAL_UINT16(3000, beepSeqStep(s, m.n).ms);
}

void test_alarm_dm_start_and_repeat()
{
    BeepCore c = {};
    BeepOut o = beepAlarmTrigger(c, BEEP_ALARM_DM, "E", 60000, 0);
    TEST_ASSERT_TRUE(o.change); TEST_ASSERT_EQUAL_UINT16(3400, o.hz);
    TEST_ASSERT_TRUE(beepAlarmActive(c));
    // cycle length: 50+50+100+3000 = 3200 ms; the next cycle starts right at its end
    advance(c, 0, 3199);
    TEST_ASSERT_TRUE(c.seq.run);
    TEST_ASSERT_EQUAL_UINT(3, c.seq.i);   // still in the 3 s pause
    o = beepCoreTick(c, 3200);
    TEST_ASSERT_TRUE(o.change); TEST_ASSERT_EQUAL_UINT16(3400, o.hz);
    TEST_ASSERT_TRUE(beepAlarmActive(c));
    o = beepCoreTick(c, 3250);
    TEST_ASSERT_TRUE(o.change); TEST_ASSERT_EQUAL_UINT16(0, o.hz);
}

void test_alarm_emc_start_and_repeat()
{
    BeepCore c = {};
    BeepOut o = beepAlarmTrigger(c, BEEP_ALARM_EMC, "OE1ABC", 60000, 0);
    TEST_ASSERT_TRUE(o.change); TEST_ASSERT_EQUAL_UINT16(3400, o.hz);
    o = beepCoreTick(c, 100); TEST_ASSERT_TRUE(o.change); TEST_ASSERT_EQUAL_UINT16(0, o.hz);
    o = beepCoreTick(c, 200); TEST_ASSERT_TRUE(o.change); TEST_ASSERT_EQUAL_UINT16(3400, o.hz);
    o = beepCoreTick(c, 300); TEST_ASSERT_TRUE(o.change); TEST_ASSERT_EQUAL_UINT16(0, o.hz);
    o = beepCoreTick(c, 400); TEST_ASSERT_TRUE(o.change); TEST_ASSERT_EQUAL_UINT16(3400, o.hz);
    o = beepCoreTick(c, 500); TEST_ASSERT_TRUE(o.change); TEST_ASSERT_EQUAL_UINT16(0, o.hz);
    o = beepCoreTick(c, 600); TEST_ASSERT_TRUE(o.change); TEST_ASSERT_EQUAL_UINT16(0, o.hz);   // 400 ms pause
    o = beepCoreTick(c, 999); TEST_ASSERT_FALSE(o.change);
    o = beepCoreTick(c, 1000); TEST_ASSERT_TRUE(o.change); TEST_ASSERT_EQUAL_UINT16(3400, o.hz);   // cycle 2
}

void test_alarm_timeout_exactly_at_limit()
{
    BeepCore c = {};
    beepAlarmTrigger(c, BEEP_ALARM_EMC, "", 10000, 1000);   // ends at 11000
    BeepOut o = beepCoreTick(c, 10999);
    TEST_ASSERT_TRUE(beepAlarmActive(c));
    o = beepCoreTick(c, 11000);
    TEST_ASSERT_FALSE(beepAlarmActive(c));
    TEST_ASSERT_TRUE(o.change); TEST_ASSERT_EQUAL_UINT16(0, o.hz);
    TEST_ASSERT_FALSE(c.seq.run);
    o = beepCoreTick(c, 12000);   // stays silent
    TEST_ASSERT_FALSE(o.change);
    TEST_ASSERT_FALSE(c.seq.run);
}

void test_alarm_timeout_over_millis_wrap()
{
    BeepCore c = {};
    uint32_t t0 = 0xFFFFF000u;
    beepAlarmTrigger(c, BEEP_ALARM_EMC, "", 10000, t0);
    uint32_t t = t0;
    for(int i = 0; i < 9999; i++) { beepCoreTick(c, ++t); }   // crosses the wrap
    TEST_ASSERT_TRUE(t < t0);
    TEST_ASSERT_TRUE(beepAlarmActive(c));
    BeepOut o = beepCoreTick(c, t + 1);
    TEST_ASSERT_FALSE(beepAlarmActive(c));
    TEST_ASSERT_TRUE(o.change); TEST_ASSERT_EQUAL_UINT16(0, o.hz);
}

void test_alarm_clear_reports_and_stops()
{
    BeepCore c = {};
    TEST_ASSERT_FALSE(beepAlarmClear(c));   // nothing to clear: the click goes on
    beepAlarmTrigger(c, BEEP_ALARM_DM, "DK5EN", 60000, 0);
    TEST_ASSERT_TRUE(beepAlarmClear(c));
    TEST_ASSERT_FALSE(beepAlarmActive(c));
    TEST_ASSERT_FALSE(c.seq.run);
    BeepOut o = beepCoreTick(c, 5000);
    TEST_ASSERT_FALSE(o.change);
    TEST_ASSERT_FALSE(beepAlarmClear(c));
}

void test_alarm_restart_after_clear_and_timeout()
{
    BeepCore c = {};
    beepAlarmTrigger(c, BEEP_ALARM_DM, "E", 1000, 0);
    beepAlarmClear(c);
    BeepOut o = beepAlarmTrigger(c, BEEP_ALARM_DM, "E", 1000, 100);
    TEST_ASSERT_TRUE(o.change); TEST_ASSERT_EQUAL_UINT16(3400, o.hz);
    TEST_ASSERT_TRUE(beepAlarmActive(c));
    beepCoreTick(c, 1100);
    TEST_ASSERT_FALSE(beepAlarmActive(c));
    o = beepAlarmTrigger(c, BEEP_ALARM_EMC, "", 1000, 2000);
    TEST_ASSERT_TRUE(o.change);
    TEST_ASSERT_TRUE(beepAlarmActive(c));
}

void test_alarm_new_trigger_restarts_timeout()
{
    BeepCore c = {};
    beepAlarmTrigger(c, BEEP_ALARM_DM, "E", 10000, 0);
    advance(c, 0, 5999);
    BeepOut o = beepAlarmTrigger(c, BEEP_ALARM_DM, "E", 10000, 6000);
    TEST_ASSERT_FALSE(o.change);   // cycle keeps playing
    advance(c, 6000, 15999);
    TEST_ASSERT_TRUE(beepAlarmActive(c));     // old limit 10000 passed, new limit 16000
    beepCoreTick(c, 16000);
    TEST_ASSERT_FALSE(beepAlarmActive(c));
}

void test_alarm_emc_replaces_dm_immediately()
{
    BeepCore c = {};
    beepAlarmTrigger(c, BEEP_ALARM_DM, "DK5EN", 60000, 0);
    TEST_ASSERT_EQUAL(BEEP_ALARM_DM, c.alarm.kind);
    BeepOut o = beepAlarmTrigger(c, BEEP_ALARM_EMC, "", 60000, 500);
    TEST_ASSERT_TRUE(o.change); TEST_ASSERT_EQUAL_UINT16(3400, o.hz);
    TEST_ASSERT_EQUAL(BEEP_ALARM_EMC, c.alarm.kind);
    TEST_ASSERT_EQUAL_UINT(7, c.seq.n);
    o = beepCoreTick(c, 600); TEST_ASSERT_TRUE(o.change); TEST_ASSERT_EQUAL_UINT16(0, o.hz);
}

void test_alarm_dm_does_not_replace_emc_but_restarts_timeout()
{
    BeepCore c = {};
    beepAlarmTrigger(c, BEEP_ALARM_EMC, "", 10000, 0);
    advance(c, 0, 7999);
    BeepOut o = beepAlarmTrigger(c, BEEP_ALARM_DM, "DK5EN", 10000, 8000);
    TEST_ASSERT_FALSE(o.change);
    TEST_ASSERT_EQUAL(BEEP_ALARM_EMC, c.alarm.kind);
    TEST_ASSERT_EQUAL_UINT(7, c.seq.n);
    advance(c, 8000, 17999);
    TEST_ASSERT_TRUE(beepAlarmActive(c));
    beepCoreTick(c, 18000);
    TEST_ASSERT_FALSE(beepAlarmActive(c));
}

void test_alarm_new_dm_sender_replaces_call_at_next_cycle()
{
    BeepCore c = {};
    beepAlarmTrigger(c, BEEP_ALARM_DM, "E", 60000, 0);       // cycle 3200 ms
    beepAlarmTrigger(c, BEEP_ALARM_DM, "T-9", 60000, 10);    // "T" = one dash
    TEST_ASSERT_EQUAL_STRING("T-9", c.alarm.call);
    advance(c, 10, 3199);
    BeepOut o = beepCoreTick(c, 3200);
    TEST_ASSERT_TRUE(o.change); TEST_ASSERT_EQUAL_UINT16(3400, o.hz);
    TEST_ASSERT_EQUAL_UINT16(150, beepSeqStep(c.seq, 0).ms);          // dash now
}

void test_alarm_call_truncated_and_terminated()
{
    BeepCore c = {};
    beepAlarmTrigger(c, BEEP_ALARM_DM, "ABCDEFGHIJKLMNOP", 60000, 0);
    TEST_ASSERT_EQUAL_UINT(9, strlen(c.alarm.call));
    BeepSeq s = {};
    beepBuildAlarmCycle(s, BEEP_ALARM_DM, c.alarm.call);
    TEST_ASSERT_TRUE(s.n <= BEEP_MAX_STEPS);
    beepAlarmTrigger(c, BEEP_ALARM_DM, nullptr, 60000, 1);
    TEST_ASSERT_EQUAL_UINT(0, strlen(c.alarm.call));
}

void test_alarm_preempts_running_single_tone()
{
    BeepCore c = {};
    beepCorePlay(c, BEEP_PAT_MSG, nullptr, 0);
    BeepOut o = beepAlarmTrigger(c, BEEP_ALARM_EMC, "", 60000, 10);
    TEST_ASSERT_TRUE(o.change); TEST_ASSERT_EQUAL_UINT16(3400, o.hz);
    TEST_ASSERT_EQUAL_UINT(7, c.seq.n);
    o = beepCoreTick(c, 110);   // the alarm's own timing from its start at 10
    TEST_ASSERT_TRUE(o.change); TEST_ASSERT_EQUAL_UINT16(0, o.hz);
}

void test_alarm_drops_single_tones()
{
    BeepCore c = {};
    beepAlarmTrigger(c, BEEP_ALARM_EMC, "", 60000, 0);
    beepCoreTick(c, 100);   // in a silent step: still a running sequence of the alarm
    BeepOut o = beepCorePlay(c, BEEP_PAT_MSG, nullptr, 101);
    TEST_ASSERT_FALSE(o.change);
    o = beepCoreTone(c, 1000, 10, 101);
    TEST_ASSERT_FALSE(o.change);
    o = beepCorePlay(c, BEEP_PAT_GROUP, nullptr, 101);
    TEST_ASSERT_FALSE(o.change);
    TEST_ASSERT_EQUAL_UINT(7, c.seq.n);
    // after the alarm ended single tones work again
    beepAlarmClear(c);
    o = beepCorePlay(c, BEEP_PAT_MSG, nullptr, 200);
    TEST_ASSERT_TRUE(o.change);
}

void test_alarm_idle_between_cycles_still_drops_single_tone()
{
    BeepCore c = {};
    c.alarm.kind = BEEP_ALARM_EMC;   // active alarm whose sequence is not running at this instant
    c.alarm.start_ms = 0;
    c.alarm.timeout_ms = 60000;
    c.seq.run = false;
    BeepOut o = beepCorePlay(c, BEEP_PAT_MSG, nullptr, 5);
    TEST_ASSERT_FALSE(o.change);
}

void test_alarm_sleep_ends_alarm()
{
    BeepCore c = {};
    beepAlarmTrigger(c, BEEP_ALARM_EMC, "", 60000, 0);
    BeepOut o = beepCorePlay(c, BEEP_PAT_SLEEP, nullptr, 50);
    TEST_ASSERT_TRUE(o.change);
    TEST_ASSERT_FALSE(beepAlarmActive(c));
    EXPECT_STEPS(c.seq, {3400, 200}, {3000, 200});
}

void test_alarm_kind_none_trigger_ignored()
{
    BeepCore c = {};
    BeepOut o = beepAlarmTrigger(c, BEEP_ALARM_NONE, "A", 60000, 0);
    TEST_ASSERT_FALSE(o.change);
    TEST_ASSERT_FALSE(beepAlarmActive(c));
}

// ---- pin levels --------------------------------------------------------------------------

void test_pin_levels_polarity()
{
    TEST_ASSERT_FALSE(beepIdleLevel(false));   // active high: idle low
    TEST_ASSERT_TRUE(beepIdleLevel(true));     // active low module: idle high
    TEST_ASSERT_TRUE(beepBuzzerLevel(true, false));
    TEST_ASSERT_FALSE(beepBuzzerLevel(false, false));
    TEST_ASSERT_FALSE(beepBuzzerLevel(true, true));
    TEST_ASSERT_TRUE(beepBuzzerLevel(false, true));
    TEST_ASSERT_EQUAL(beepIdleLevel(true), beepBuzzerLevel(false, true));
    TEST_ASSERT_EQUAL(beepIdleLevel(false), beepBuzzerLevel(false, false));
}

void test_led_level_polarity()
{
    TEST_ASSERT_TRUE(beepLedLevel(true, false));
    TEST_ASSERT_FALSE(beepLedLevel(false, false));
    TEST_ASSERT_FALSE(beepLedLevel(true, true));
    TEST_ASSERT_TRUE(beepLedLevel(false, true));
}

void test_led_follows_hz()
{
    TEST_ASSERT_TRUE(beepLedOn(3400));
    TEST_ASSERT_TRUE(beepLedOn(1));
    TEST_ASSERT_FALSE(beepLedOn(0));
}

void test_led_follows_sequence_hz()
{
    BeepCore c = {};
    TEST_ASSERT_EQUAL_UINT16(0, beepCurrentHz(c));
    beepCorePlay(c, BEEP_PAT_GROUP, nullptr, 0);
    TEST_ASSERT_TRUE(beepLedOn(beepCurrentHz(c)));
    beepCoreTick(c, 30);
    TEST_ASSERT_FALSE(beepLedOn(beepCurrentHz(c)));
    beepCoreTick(c, 80);
    TEST_ASSERT_TRUE(beepLedOn(beepCurrentHz(c)));
    beepCoreTick(c, 110);
    TEST_ASSERT_FALSE(beepLedOn(beepCurrentHz(c)));
}

// ---- test sequence (--beep test) ---------------------------------------------------------

void test_build_test_is_dm_cycle_then_emc_cycle()
{
    BeepSeq t = {}, dm = {}, em = {};
    beepBuildTest(t, "DK5EN-14");
    beepBuildAlarmCycle(dm, BEEP_ALARM_DM, "DK5EN-14");
    beepBuildAlarmCycle(em, BEEP_ALARM_EMC, "DK5EN-14");
    TEST_ASSERT_EQUAL_UINT(dm.n + em.n, t.n);
    expectSameSteps(dm, 0, t, 0, dm.n);
    expectSameSteps(em, 0, t, dm.n, em.n);
}

void test_build_test_plays_once_without_alarm()
{
    BeepCore c = {};
    BeepOut o = beepCorePlay(c, BEEP_PAT_TEST, "E", 0);
    TEST_ASSERT_TRUE(o.change);
    TEST_ASSERT_EQUAL_UINT16(3400, o.hz);
    TEST_ASSERT_FALSE(beepAlarmActive(c));
    uint32_t now = 0;
    while(c.seq.run && now < 20000)
    {
        now++;
        beepCoreTick(c, now);
    }
    TEST_ASSERT_FALSE(c.seq.run);
    TEST_ASSERT_FALSE(beepAlarmActive(c));
    TEST_ASSERT_EQUAL_UINT32(50 + 50 + 100 + 3000 + 6 * 100 + 400, now);   // DM cycle of "E", then the EMC cycle, then over
}

void test_build_test_null_call_still_builds_emc()
{
    BeepSeq t = {};
    beepBuildTest(t, NULL);
    TEST_ASSERT_TRUE(t.n >= 8);
}

// ---- source pins (W2-A): the board glue stays wired the way the plan says ----------------

static std::string funcBody(const std::string &src, const char *head)
{
    size_t a = src.find(head);
    TEST_ASSERT_TRUE_MESSAGE(a != std::string::npos, head);
    size_t b = src.find("\n}\n", a);
    TEST_ASSERT_TRUE_MESSAGE(b != std::string::npos, head);
    return src.substr(a, b - a);
}

// preprocessor nesting depth at the first occurrence of `needle` in `body`
static int guardDepthAt(const std::string &body, const char *needle)
{
    size_t at = body.find(needle);
    TEST_ASSERT_TRUE_MESSAGE(at != std::string::npos, needle);
    int depth = 0;
    size_t i = 0;
    while(i < at)
    {
        size_t e = body.find('\n', i);
        if(e == std::string::npos || e > at) e = at;
        size_t k = body.find_first_not_of(" \t", i);
        if(k != std::string::npos && k < e && body[k] == '#')
        {
            if(body.compare(k, 3, "#if") == 0) depth++;
            else if(body.compare(k, 6, "#endif") == 0) depth--;
        }
        i = e + 1;
    }
    return depth;
}

void test_pin_send_display_text_trigger_after_returns_outside_guards()
{
    std::string src = repo_slurp("src/loop_functions.cpp");
    std::string body = funcBody(src, "void sendDisplayText(struct aprsMessage &aprsmsg");
    size_t t = body.find("beepOnText(aprsmsg, CheckGroup(aprsmsg.msg_destination_call));");
    TEST_ASSERT_TRUE_MESSAGE(t != std::string::npos, "beepOnText trigger missing");
    TEST_ASSERT_TRUE(body.find("beepOnText(", t + 1) == std::string::npos);   // one site
    size_t pong = body.find("{pong}");
    size_t mcp = body.find("{MCP}");
    size_t set = body.find("{SET}");
    size_t cet = body.rfind("{CET}", t);
    TEST_ASSERT_TRUE(pong != std::string::npos && mcp != std::string::npos && set != std::string::npos && cet != std::string::npos);
    TEST_ASSERT_TRUE(pong < t && mcp < t && set < t && cet < t);
    TEST_ASSERT_TRUE_MESSAGE(body.find("return;", cet) < t, "a return; must close the {CET} block before the trigger");
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, guardDepthAt(body, "beepOnText("), "trigger sits inside a board guard");
    TEST_ASSERT_TRUE(body.find("t114Beep") == std::string::npos);
    TEST_ASSERT_TRUE(src.find("#include \"beep.h\"") != std::string::npos);
}

void test_pin_send_display_position_beeps_on_every_board()
{
    std::string body = funcBody(repo_slurp("src/loop_functions.cpp"), "void sendDisplayPosition(struct aprsMessage &aprsmsg");
    TEST_ASSERT_TRUE_MESSAGE(body.find("beepPos();") != std::string::npos, "beepPos() missing");
    TEST_ASSERT_EQUAL_INT(0, guardDepthAt(body, "beepPos();"));
    TEST_ASSERT_TRUE(body.find("t114Beep") == std::string::npos);
}

void test_pin_tdeck_focus_and_alert_has_no_audio()
{
    std::string body = funcBody(repo_slurp("src/t-deck/lv_obj_functions.cpp"), "static void msg_focus_and_alert(bool bWithAudio)\n{");
    TEST_ASSERT_TRUE(body.find("audio_play_file_or_cw") == std::string::npos);
    TEST_ASSERT_TRUE(body.find("tft_on()") != std::string::npos);   // wake and focus stay
    TEST_ASSERT_TRUE(body.find("lv_tabview_set_act") != std::string::npos);
}

void test_pin_single_click_starts_with_alarm_clear()
{
    std::string src = repo_slurp("src/onebutton_functions.cpp");
    size_t a = src.find("void singleClick()\n{");
    TEST_ASSERT_TRUE(a != std::string::npos);
    size_t b = src.find_first_not_of(" \t\r\n", a + strlen("void singleClick()\n{"));
    TEST_ASSERT_TRUE(b != std::string::npos);
    TEST_ASSERT_EQUAL_INT(0, (int)src.compare(b, strlen("if(beepAlarmClear()) return;"), "if(beepAlarmClear()) return;"));
}

void test_pin_no_t114_beep_symbol_outside_t114_beep_files()
{
    const char *files[] = { "src/loop_functions.cpp", "src/beep.cpp", "src/beep.h", "src/nrf52/nrf52_main.cpp", "src/nrf52/nrf52_sleep.cpp",
                            "src/t-deck/lv_obj_functions.cpp", "src/esp32/esp32_main.cpp", "src/esp32/esp32_sleep.cpp",
                            "src/esp32/beep_esp32.cpp", "src/esp32/beep_esp32.h", "src/onebutton_functions.cpp" };
    for(size_t i = 0; i < sizeof(files) / sizeof(files[0]); i++)
        TEST_ASSERT_TRUE_MESSAGE(repo_slurp(files[i]).find("t114Beep") == std::string::npos, files[i]);
    TEST_ASSERT_TRUE_MESSAGE(command_source().find("t114Beep") == std::string::npos, "t114Beep in the command code");
    // A3b: --beeptest calls beepTone(); the t114BeepTone() compatibility wrapper is gone
    std::string h = repo_slurp("src/nrf52/t114_beep.h");
    const char *gone[] = { "t114BeepTone", "t114BeepTick", "t114BeepWake", "t114BeepStart", "t114BeepSleep", "t114BeepMsg", "t114BeepGroup", "t114BeepPos", "t114BeepMorse" };
    for(size_t i = 0; i < sizeof(gone) / sizeof(gone[0]); i++)
        TEST_ASSERT_TRUE_MESSAGE(h.find(gone[i]) == std::string::npos, gone[i]);
}

void test_pin_t114_output_keeps_dh1fr_and_drops_own_sequencer()
{
    std::string c = repo_slurp("src/nrf52/t114_beep.cpp");
    TEST_ASSERT_TRUE(c.find("DH1FR") != std::string::npos);
    TEST_ASSERT_TRUE(c.find("pwmOn(") != std::string::npos && c.find("pwmOff(") != std::string::npos);
    TEST_ASSERT_TRUE(c.find("beepOutTone(") != std::string::npos && c.find("beepOutOff(") != std::string::npos);
    TEST_ASSERT_TRUE(c.find("struct BeepStep") == std::string::npos);
    TEST_ASSERT_TRUE(c.find("g_seq") == std::string::npos);
    TEST_ASSERT_TRUE(c.find("morseOf") == std::string::npos);
    TEST_ASSERT_TRUE(c.find("MAX_STEPS") == std::string::npos);
}

// ---- hook and output pins (A3a): each checker runs on the real source and on an in-memory mutated copy ----

static bool hasStmtLine(const std::string &s, const char *stmt)
{
    // a line that starts (after blanks) with the statement: a commented-out call does not count
    const size_t n = strlen(stmt);
    size_t at = 0;
    while((at = s.find(stmt, at)) != std::string::npos)
    {
        size_t ls = s.rfind('\n', at);
        ls = (ls == std::string::npos) ? 0 : ls + 1;
        if(s.find_first_not_of(" \t", ls) == at)
            return true;
        at += n;
    }
    return false;
}

static size_t stmtLinePos(const std::string &s, const char *stmt)
{
    const size_t n = strlen(stmt);
    size_t at = 0;
    while((at = s.find(stmt, at)) != std::string::npos)
    {
        size_t ls = s.rfind('\n', at);
        ls = (ls == std::string::npos) ? 0 : ls + 1;
        if(s.find_first_not_of(" \t", ls) == at)
            return at;
        at += n;
    }
    return std::string::npos;
}

static std::string replaceFirst(std::string s, const char *from, const char *to)
{
    const size_t a = s.find(from);
    TEST_ASSERT_TRUE_MESSAGE(a != std::string::npos, from);
    s.replace(a, strlen(from), to);
    return s;
}

static bool before(size_t a, size_t b)
{
    return a != std::string::npos && b != std::string::npos && a < b;
}

// the first statement of the function body that starts at `head` (comments and blank lines skipped)
static bool firstStatementIs(const std::string &src, const char *head, const char *stmt)
{
    size_t a = src.find(head);
    if(a == std::string::npos)
        return false;
    a += strlen(head);
    for(;;)
    {
        a = src.find_first_not_of(" \t\r\n", a);
        if(a == std::string::npos)
            return false;
        if(src.compare(a, 2, "//") != 0)
            break;
        a = src.find('\n', a);
        if(a == std::string::npos)
            return false;
    }
    return src.compare(a, strlen(stmt), stmt) == 0;
}

static bool checkSleepHook(const std::string &src)
{
    return firstStatementIs(src, "void esp32EnterDeepSleep()\n{", "beepSleep();");
}

static bool checkTickInFunc(const std::string &src, const char *head)
{
    return hasStmtLine(funcBody(src, head), "beepTick();");
}

static bool checkEarlyOutputApply(const std::string &src)
{
    const std::string body = funcBody(src, "void esp32setup()\n{");
    const size_t fl = stmtLinePos(body, "init_flash();");
    const size_t ap = stmtLinePos(body, "beepOutputApply();");
    if(ap == std::string::npos || stmtLinePos(body.substr(ap + 1), "beepOutputApply();") != std::string::npos)
        return false;   // missing, or called twice
    return before(fl, ap)
        && before(ap, body.find("_GW_ID = getMacAddr();"))
        && before(ap, stmtLinePos(body, "setupPMU();"))
        && before(ap, stmtLinePos(body, "initDisplay();"));
}

static bool checkWakeToneGate(const std::string &src)
{
    const size_t w = src.find("beepWake();");
    if(w == std::string::npos)
        return false;
    const size_t c = src.rfind("if (", w);
    if(c == std::string::npos)
        return false;
    const std::string cond = src.substr(c, w - c);
    return cond.find("== ESP_SLEEP_WAKEUP_EXT0") != std::string::npos
        && cond.find("|| wc == ESP_SLEEP_WAKEUP_EXT1") != std::string::npos
        && cond.find("TIMER") == std::string::npos && cond.find("UNDEFINED") == std::string::npos;
}

static bool checkIdleBeforeOutput(const std::string &src)
{
    const std::string body = funcBody(src, "void beepOutInit()\n{");
    return before(body.find("gpio_hold_dis((gpio_num_t)g_pin);"), body.find("digitalWrite(g_pin,"))
        && before(body.find("digitalWrite(g_pin,"), body.find("pinMode(g_pin, OUTPUT);"))
        && before(body.find("gpio_hold_dis((gpio_num_t)g_led);"), body.find("digitalWrite(g_led,"))
        && before(body.find("digitalWrite(g_led,"), body.find("pinMode(g_led, OUTPUT);"));
}

static bool checkHoldPerPin(const std::string &src)
{
    // no global deep-sleep hold from the beeper (it latches every digital pad); a pin is held only when it is
    // an RTC pad or the board arms the global hold itself
    if(hasStmtLine(src, "gpio_deep_sleep_hold_en();"))
        return false;
    const std::string body = funcBody(src, "static void holdPin(int pin)\n{");
    const std::string hold = funcBody(src, "void beepOutHold()\n{");
    return before(body.find("rtc_gpio_is_valid_gpio("), body.find("gpio_hold_en("))
        && hold.find("gpio_hold_en(") == std::string::npos && hold.find("holdPin(g_pin)") != std::string::npos
        && hold.find("holdPin(g_led)") != std::string::npos;
}

static bool checkOwnGroupEmgrp(const std::string &src)
{
    const std::string body = funcBody(src, "bool CheckOwnGroup(String callsign)\n{");
    const size_t e = body.find("meshcom_settings.node_beep_emgrp > 0 && checkgroup == meshcom_settings.node_beep_emgrp");
    return before(body.find("strcmp(callsign.c_str(), \"*\") == 0"), e)
        && before(body.find("if(checkgroup == 0)"), e)
        && before(e, body.find("node_gcb[ig]"))
        && before(e, body.find("return true;"));
}

void test_pin_check_own_group_lets_the_emergency_group_pass_the_filter()
{
    const std::string src = repo_slurp("src/aprs_functions.cpp");
    TEST_ASSERT_TRUE_MESSAGE(checkOwnGroupEmgrp(src), "CheckOwnGroup must pass the --beep emgrp group (decision 21)");
    TEST_ASSERT_FALSE(checkOwnGroupEmgrp(replaceFirst(src, "meshcom_settings.node_beep_emgrp > 0 && checkgroup == meshcom_settings.node_beep_emgrp",
                                                      "false")));
    TEST_ASSERT_TRUE_MESSAGE(src.find("strcmp(callsign.c_str(), \"*\") == 0") != std::string::npos, "the \"*\" case stays false");
}

void test_pin_sleep_hook_is_first_statement_of_deep_sleep()
{
    const std::string src = repo_slurp("src/esp32/esp32_sleep.cpp");
    TEST_ASSERT_TRUE_MESSAGE(checkSleepHook(src), "beepSleep(); must be the first statement of esp32EnterDeepSleep()");
    TEST_ASSERT_FALSE(checkSleepHook(replaceFirst(src, "    beepSleep();\n", "    delay(1);\n    beepSleep();\n")));
    TEST_ASSERT_FALSE(checkSleepHook(replaceFirst(src, "    beepSleep();\n", "    // beepSleep();\n")));
}

void test_pin_beep_tick_in_esp32_and_nrf52_loops()
{
    const std::string e = repo_slurp("src/esp32/esp32_main.cpp");
    TEST_ASSERT_TRUE_MESSAGE(checkTickInFunc(e, "void esp32loop()\n{"), "beepTick(); missing in esp32loop()");
    TEST_ASSERT_FALSE(checkTickInFunc(replaceFirst(e, "        beepTick();\n", "        // beepTick();\n"), "void esp32loop()\n{"));
    const std::string n = repo_slurp("src/nrf52/nrf52_main.cpp");
    TEST_ASSERT_TRUE_MESSAGE(checkTickInFunc(n, "void nrf52loop()\n{"), "beepTick(); missing in nrf52loop()");
    TEST_ASSERT_FALSE(checkTickInFunc(replaceFirst(n, "    beepTick();   //", "    //"), "void nrf52loop()\n{"));
}

void test_pin_beep_output_apply_runs_before_radio_and_display_init()
{
    const std::string src = repo_slurp("src/esp32/esp32_main.cpp");
    TEST_ASSERT_TRUE_MESSAGE(checkEarlyOutputApply(src), "beepOutputApply(); belongs right after the settings load, before PMU, radio and display init");
    TEST_ASSERT_FALSE(checkEarlyOutputApply(replaceFirst(src, "    beepOutputApply();\n", "")));
    TEST_ASSERT_FALSE(checkEarlyOutputApply(replaceFirst(src, "    _GW_ID = getMacAddr();\n", "    _GW_ID = getMacAddr();\n    beepOutputApply();\n")));
}

void test_pin_beep_wake_tone_only_after_button_wake()
{
    const std::string src = repo_slurp("src/esp32/esp32_main.cpp");
    TEST_ASSERT_TRUE_MESSAGE(checkWakeToneGate(src), "beepWake(); must be gated on ESP_SLEEP_WAKEUP_EXT0 / EXT1 only");
    TEST_ASSERT_FALSE(checkWakeToneGate(replaceFirst(src, "|| wc == ESP_SLEEP_WAKEUP_EXT1", "|| wc == ESP_SLEEP_WAKEUP_TIMER")));
}

void test_pin_beep_output_writes_idle_level_before_it_becomes_an_output()
{
    const std::string src = repo_slurp("src/esp32/beep_esp32.cpp");
    TEST_ASSERT_TRUE_MESSAGE(checkIdleBeforeOutput(src), "beepOutInit: gpio_hold_dis, then the idle level, then pinMode OUTPUT");
    TEST_ASSERT_FALSE(checkIdleBeforeOutput(replaceFirst(replaceFirst(src, "        pinMode(g_pin, OUTPUT);\n", ""),
                                                         "        digitalWrite(g_pin, beepIdleLevel(g_low) ? HIGH : LOW);   // idle level before the pin becomes an output\n",
                                                         "        pinMode(g_pin, OUTPUT);\n        digitalWrite(g_pin, beepIdleLevel(g_low) ? HIGH : LOW);\n")));
}

void test_pin_beep_output_holds_only_rtc_pins_and_arms_no_global_hold()
{
    const std::string src = repo_slurp("src/esp32/beep_esp32.cpp");
    TEST_ASSERT_TRUE_MESSAGE(checkHoldPerPin(src), "beep_esp32.cpp: per-pin hold of RTC pads only, no global deep-sleep hold");
    TEST_ASSERT_FALSE(checkHoldPerPin(src + "\n    gpio_deep_sleep_hold_en();\n"));
    TEST_ASSERT_FALSE(checkHoldPerPin(replaceFirst(src, "rtc_gpio_is_valid_gpio((gpio_num_t)pin) || ", "")));
}

void test_pin_beep_glue_led_active_high_and_buzzer_polarity()
{
    // behaviour: the LED never inverts, the buzzer idles at its own polarity
    TEST_ASSERT_FALSE(beepLedLevel(false, false));
    TEST_ASSERT_TRUE(beepLedLevel(true, false));
    TEST_ASSERT_TRUE(beepIdleLevel(true));
    TEST_ASSERT_FALSE(beepIdleLevel(false));
    // wiring: the LED output passes polarity false, the buzzer output uses the stored polarity
    const std::string c = repo_slurp("src/esp32/beep_esp32.cpp");
    const std::string led = funcBody(c, "void beepOutLed(bool on)\n{");
    TEST_ASSERT_TRUE(led.find("beepLedLevel(on, false)") != std::string::npos);
    TEST_ASSERT_TRUE(led.find("g_low") == std::string::npos);
    TEST_ASSERT_TRUE(funcBody(c, "void beepOutOff()\n{").find("beepIdleLevel(g_low)") != std::string::npos);
    const std::string init = funcBody(c, "void beepOutInit()\n{");
    TEST_ASSERT_TRUE(init.find("digitalWrite(g_pin, beepIdleLevel(g_low)") != std::string::npos);
    TEST_ASSERT_TRUE(init.find("digitalWrite(g_led, beepLedLevel(false, false)") != std::string::npos);
}

void test_pin_build_test_keeps_no_temporary_sequence()
{
    const std::string h = repo_slurp("src/beep_core.h");
    const std::string body = funcBody(h, "inline void beepBuildTest(BeepSeq &s, const char *call)\n{");
    TEST_ASSERT_TRUE_MESSAGE(body.find("BeepSeq ", body.find('{')) == std::string::npos, "beepBuildTest must append to s, no ~524 B BeepSeq on the stack");
}

// ---- switches and melodies per kind ------------------------------------------------------

void test_melodies_are_listed_pairs_short_and_passive_piezo_pitches()
{
    for(uint8_t m = 1; m <= BEEP_MELODIES; m++)
    {
        BeepSeq s = {};
        beepBuildMelody(s, m);
        expectTableCodes(s);                        // an unlisted pair would be a custom code or dropped
        const size_t n = m == 1 ? sizeof(kBeepMelodyRise) / sizeof(BeepStep)
                       : m == 2 ? sizeof(kBeepMelodyKnock) / sizeof(BeepStep)
                                : sizeof(kBeepMelodySwing) / sizeof(BeepStep);
        TEST_ASSERT_EQUAL_UINT(n, s.n);
        TEST_ASSERT_TRUE(totalMs(s) <= 1500);
        bool gap = false;
        for(uint8_t i = 0; i < s.n; i++)
        {
            const uint16_t hz = beepSeqStep(s, i).hz;
            TEST_ASSERT_TRUE(hz == 0 || (hz >= 2000 && hz <= 4000));
            gap |= hz == 0;
        }
        TEST_ASSERT_TRUE(gap);                      // a pattern on the LED, not one long light
    }
}

void test_melody_out_of_range_builds_nothing()
{
    BeepSeq s = {};
    beepBuildMelody(s, 0);                 TEST_ASSERT_EQUAL_UINT(0, s.n);
    beepBuildMelody(s, BEEP_MELODIES + 1); TEST_ASSERT_EQUAL_UINT(0, s.n);
    beepBuildMelody(s, 255);               TEST_ASSERT_EQUAL_UINT(0, s.n);
}

void test_classify_switches()
{
    const char *own = "DK5EN-9";
    // dm off silences the DM with and without alarm, and leaves no id in the ring
    BeepIdRing ring = {};
    TEST_ASSERT_EQUAL_INT(BEEP_K_NONE, beepClassify(own, "DL1ABC", own, 0, 112, 5, false, &ring, false, true));
    TEST_ASSERT_EQUAL_INT(BEEP_K_NONE, beepClassify(own, "DL1ABC", own, 0, 112, 5, true, &ring, false, true));
    TEST_ASSERT_EQUAL_UINT8(0, ring.count);
    // group off silences groups, not the emergency alarm; with the alarm off the emergency group is a group
    TEST_ASSERT_EQUAL_INT(BEEP_K_NONE, beepClassify("262", "DL1ABC", own, 262, 112, 1, false, &ring, true, false));
    TEST_ASSERT_EQUAL_INT(BEEP_K_NONE, beepClassify("112", "DL1ABC", own, 112, 112, 2, false, &ring, true, false));
    TEST_ASSERT_EQUAL_INT(BEEP_K_EMC_ALARM, beepClassify("112", "DL1ABC", own, 112, 112, 3, true, &ring, false, false));
    TEST_ASSERT_EQUAL_INT(BEEP_K_NONE, beepClassify("112", "DL1ABC", own, 112, 112, 3, true, &ring, false, false));   // ring
    TEST_ASSERT_EQUAL_INT(BEEP_K_NONE, beepClassify("112", own, own, 112, 112, 4, true, &ring, false, false));        // own echo
    TEST_ASSERT_EQUAL_INT(BEEP_K_MSG, beepClassify("*", "DL1ABC", own, 0, 112, 6, false, &ring, false, false));
}

void test_alarm_with_melody_repeats_with_pause_until_timeout()
{
    for(int emc = 0; emc < 2; emc++)
    {
        const BeepAlarmKind kind = emc ? BEEP_ALARM_EMC : BEEP_ALARM_DM;
        const uint32_t pause = emc ? 400 : BEEP_ALARM_DM_PAUSE_MS;
        BeepSeq ref = {};
        beepBuildMelody(ref, 1);
        const uint32_t cycle = totalMs(ref) + pause;

        BeepCore c = {};
        BeepOut o = beepAlarmTrigger(c, kind, "DL1ABC", 10000, 0, 1);
        TEST_ASSERT_EQUAL_UINT16(2600, o.hz);
        TEST_ASSERT_EQUAL_UINT(ref.n + 1, c.seq.n);
        TEST_ASSERT_EQUAL_UINT16(pause, beepSeqStep(c.seq, ref.n).ms);
        uint32_t starts = 1;
        for(uint32_t t = 1; t < 10000; t++)
        {
            o = beepCoreTick(c, t);
            if(o.change && o.hz == 2600)
            {
                TEST_ASSERT_EQUAL_UINT32(starts * cycle, t);
                starts++;
            }
        }
        TEST_ASSERT_EQUAL_UINT32((10000 - 1) / cycle + 1, starts);
        o = beepCoreTick(c, 10000);
        TEST_ASSERT_TRUE(o.change);
        TEST_ASSERT_EQUAL_UINT16(0, o.hz);
        TEST_ASSERT_FALSE(beepAlarmActive(c));
    }
}

void test_configured_test_with_defaults_equals_builtin_test_byte_for_byte()
{
    const uint8_t unknown[] = { 0, BEEP_MELODIES + 1, 255 };
    for(size_t u = 0; u < sizeof(unknown); u++)
    {
        BeepSeq a = {}, b = {};
        beepBuildTest(a, "DK5EN-9");
        beepBuildTestConfigured(b, "DK5EN-9", unknown[u], unknown[u], unknown[u]);
        TEST_ASSERT_EQUAL_UINT(a.n, b.n);
        TEST_ASSERT_EQUAL_MEMORY(a.code, b.code, a.n);
    }
}

void test_configured_test_longest_case_fits()
{
    BeepSeq s = {};
    beepBuildTestConfigured(s, "000000000", 0, 2, 2);
    TEST_ASSERT_TRUE(s.n < BEEP_MAX_STEPS);
    TEST_ASSERT_EQUAL_UINT16(400, beepSeqStep(s, s.n - 1).ms);   // the last pause made it in
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_pattern_msg);
    RUN_TEST(test_pattern_group);
    RUN_TEST(test_pattern_pos);
    RUN_TEST(test_pattern_start);
    RUN_TEST(test_pattern_wake);
    RUN_TEST(test_pattern_sleep);
    RUN_TEST(test_builder_replaces_previous_content);
    RUN_TEST(test_morse_dk5en14);
    RUN_TEST(test_morse_ssid_left_out);
    RUN_TEST(test_morse_lowercase_and_slash);
    RUN_TEST(test_morse_unknown_chars_skipped);
    RUN_TEST(test_morse_empty_and_null);
    RUN_TEST(test_morse_all_digits_and_letters_nonempty);
    RUN_TEST(test_morse_128_step_cap);
    RUN_TEST(test_seq_timing);
    RUN_TEST(test_seq_late_tick_starts_next_step_at_tick_time);
    RUN_TEST(test_seq_millis_wrap);
    RUN_TEST(test_seq_empty_does_not_run);
    RUN_TEST(test_core_ignores_request_while_running);
    RUN_TEST(test_core_tone_custom);
    RUN_TEST(test_core_sleep_preempts_running);
    RUN_TEST(test_core_morse_pattern);
    RUN_TEST(test_classify_dm_alarm_off_on);
    RUN_TEST(test_classify_other_dm_is_msg);
    RUN_TEST(test_classify_group_and_emergency);
    RUN_TEST(test_classify_emgrp_zero_is_off);
    RUN_TEST(test_classify_own_echo_none);
    RUN_TEST(test_classify_same_msg_id_alarms_once);
    RUN_TEST(test_classify_msg_id_ring_only_for_alarm_kinds);
    RUN_TEST(test_classify_ring_holds_eight_ids);
    RUN_TEST(test_classify_msg_id_zero_never_deduped);
    RUN_TEST(test_classify_null_safe);
    RUN_TEST(test_alarm_cycle_builders);
    RUN_TEST(test_alarm_dm_start_and_repeat);
    RUN_TEST(test_alarm_emc_start_and_repeat);
    RUN_TEST(test_alarm_timeout_exactly_at_limit);
    RUN_TEST(test_alarm_timeout_over_millis_wrap);
    RUN_TEST(test_alarm_clear_reports_and_stops);
    RUN_TEST(test_alarm_restart_after_clear_and_timeout);
    RUN_TEST(test_alarm_new_trigger_restarts_timeout);
    RUN_TEST(test_alarm_emc_replaces_dm_immediately);
    RUN_TEST(test_alarm_dm_does_not_replace_emc_but_restarts_timeout);
    RUN_TEST(test_alarm_new_dm_sender_replaces_call_at_next_cycle);
    RUN_TEST(test_alarm_call_truncated_and_terminated);
    RUN_TEST(test_alarm_preempts_running_single_tone);
    RUN_TEST(test_alarm_drops_single_tones);
    RUN_TEST(test_alarm_idle_between_cycles_still_drops_single_tone);
    RUN_TEST(test_alarm_sleep_ends_alarm);
    RUN_TEST(test_alarm_kind_none_trigger_ignored);
    RUN_TEST(test_pin_levels_polarity);
    RUN_TEST(test_led_level_polarity);
    RUN_TEST(test_led_follows_hz);
    RUN_TEST(test_led_follows_sequence_hz);
    RUN_TEST(test_build_test_is_dm_cycle_then_emc_cycle);
    RUN_TEST(test_build_test_plays_once_without_alarm);
    RUN_TEST(test_build_test_null_call_still_builds_emc);
    RUN_TEST(test_pin_send_display_text_trigger_after_returns_outside_guards);
    RUN_TEST(test_pin_send_display_position_beeps_on_every_board);
    RUN_TEST(test_pin_tdeck_focus_and_alert_has_no_audio);
    RUN_TEST(test_pin_single_click_starts_with_alarm_clear);
    RUN_TEST(test_pin_no_t114_beep_symbol_outside_t114_beep_files);
    RUN_TEST(test_pin_t114_output_keeps_dh1fr_and_drops_own_sequencer);
    RUN_TEST(test_pin_check_own_group_lets_the_emergency_group_pass_the_filter);
    RUN_TEST(test_pin_sleep_hook_is_first_statement_of_deep_sleep);
    RUN_TEST(test_pin_beep_tick_in_esp32_and_nrf52_loops);
    RUN_TEST(test_pin_beep_output_apply_runs_before_radio_and_display_init);
    RUN_TEST(test_pin_beep_wake_tone_only_after_button_wake);
    RUN_TEST(test_pin_beep_output_writes_idle_level_before_it_becomes_an_output);
    RUN_TEST(test_pin_beep_output_holds_only_rtc_pins_and_arms_no_global_hold);
    RUN_TEST(test_pin_beep_glue_led_active_high_and_buzzer_polarity);
    RUN_TEST(test_pin_build_test_keeps_no_temporary_sequence);
    RUN_TEST(test_seq_static_size_budget);
    RUN_TEST(test_every_builder_uses_table_codes_only);
    RUN_TEST(test_custom_tone_plays_exactly_after_previous_sequence);
    RUN_TEST(test_second_different_custom_pair_is_dropped);
    RUN_TEST(test_melodies_are_listed_pairs_short_and_passive_piezo_pitches);
    RUN_TEST(test_melody_out_of_range_builds_nothing);
    RUN_TEST(test_classify_switches);
    RUN_TEST(test_alarm_with_melody_repeats_with_pause_until_timeout);
    RUN_TEST(test_configured_test_with_defaults_equals_builtin_test_byte_for_byte);
    RUN_TEST(test_configured_test_longest_case_fits);
    return UNITY_END();
}
