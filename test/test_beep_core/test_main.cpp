// NOTIFY-01 W1-A: unified beeper core (src/beep_core.h), pure host tests.
// The expected step lists are derived by hand from src/nrf52/t114_beep.cpp (DH1FR, #1347):
// that file is board-guarded and drives the PWM hardware, so it cannot be included here.
#include <unity.h>
#include <stdint.h>
#include <string.h>
#include "beep_core.h"

void setUp() {}
void tearDown() {}

static void expectSteps(const BeepSeq &s, const BeepStep *e, size_t n)
{
    TEST_ASSERT_EQUAL_UINT(n, s.n);
    for(size_t i = 0; i < n; i++)
    {
        TEST_ASSERT_EQUAL_UINT16(e[i].hz, s.step[i].hz);
        TEST_ASSERT_EQUAL_UINT16(e[i].ms, s.step[i].ms);
    }
}
#define EXPECT_STEPS(seq, ...) do { const BeepStep e_[] = { __VA_ARGS__ }; expectSteps(seq, e_, sizeof(e_) / sizeof(e_[0])); } while(0)

static uint32_t totalMs(const BeepSeq &s)
{
    uint32_t t = 0;
    for(uint8_t i = 0; i < s.n; i++) t += s.step[i].ms;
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

void test_morse_dk5en14()
{
    BeepSeq s = {};
    beepBuildMorse(s, "DK5EN-14");
    // D = -..  then letter gap (50 element gap + 100)
    const BeepStep d[] = { {3400, 150}, {0, 50}, {3400, 50}, {0, 50}, {3400, 50}, {0, 50}, {0, 100} };
    for(size_t i = 0; i < 7; i++)
    {
        TEST_ASSERT_EQUAL_UINT16(d[i].hz, s.step[i].hz);
        TEST_ASSERT_EQUAL_UINT16(d[i].ms, s.step[i].ms);
    }
    // 14 elements (10 dots, 4 dashes) with 2 steps each, plus 5 letter gaps
    TEST_ASSERT_EQUAL_UINT(33, s.n);
    TEST_ASSERT_EQUAL_UINT32(10 * 50 + 4 * 150 + 14 * 50 + 5 * 100, totalMs(s));
    // last letter N = -. ; the final steps are dot, element gap, letter gap
    TEST_ASSERT_EQUAL_UINT16(150, s.step[28].ms);   // dash
    TEST_ASSERT_EQUAL_UINT16(3400, s.step[30].hz); TEST_ASSERT_EQUAL_UINT16(50, s.step[30].ms);   // dot
    TEST_ASSERT_EQUAL_UINT16(0, s.step[31].hz);    TEST_ASSERT_EQUAL_UINT16(50, s.step[31].ms);
    TEST_ASSERT_EQUAL_UINT16(0, s.step[32].hz);    TEST_ASSERT_EQUAL_UINT16(100, s.step[32].ms);
}

void test_morse_ssid_left_out()
{
    BeepSeq a = {}, b = {};
    beepBuildMorse(a, "DK5EN-14");
    beepBuildMorse(b, "DK5EN");
    TEST_ASSERT_EQUAL_UINT(b.n, a.n);
    TEST_ASSERT_EQUAL_MEMORY(b.step, a.step, sizeof(BeepStep) * a.n);
    beepBuildMorse(b, "DK5EN-");
    TEST_ASSERT_EQUAL_UINT(a.n, b.n);
}

void test_morse_lowercase_and_slash()
{
    BeepSeq a = {}, b = {};
    beepBuildMorse(a, "dk5en");
    beepBuildMorse(b, "DK5EN");
    TEST_ASSERT_EQUAL_UINT(b.n, a.n);
    TEST_ASSERT_EQUAL_MEMORY(b.step, a.step, sizeof(BeepStep) * a.n);
    beepBuildMorse(a, "/");   // -..-.
    TEST_ASSERT_EQUAL_UINT(11, a.n);   // 5 elements x 2 + letter gap
    TEST_ASSERT_EQUAL_UINT16(150, a.step[0].ms);
    TEST_ASSERT_EQUAL_UINT16(150, a.step[6].ms);
    TEST_ASSERT_EQUAL_UINT16(50, a.step[8].ms);
}

void test_morse_unknown_chars_skipped()
{
    BeepSeq a = {}, b = {};
    beepBuildMorse(a, "D!K#5.E N");
    beepBuildMorse(b, "DK5EN");
    TEST_ASSERT_EQUAL_UINT(b.n, a.n);
    TEST_ASSERT_EQUAL_MEMORY(b.step, a.step, sizeof(BeepStep) * a.n);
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
    TEST_ASSERT_EQUAL_MEMORY(m.step, s.step, sizeof(BeepStep) * m.n);
    TEST_ASSERT_EQUAL_UINT16(0, s.step[m.n].hz);
    TEST_ASSERT_EQUAL_UINT16(3000, s.step[m.n].ms);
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
    TEST_ASSERT_EQUAL_UINT16(150, c.seq.step[0].ms);          // dash now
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
    return UNITY_END();
}
