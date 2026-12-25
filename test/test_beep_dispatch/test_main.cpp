// NOTIFY-01 (BULK-PR-01 review T5): src/beep.cpp compiled on the host, board output = recorder.
// beepOnText() maps message kinds to patterns and alarms; the pure logic is tested in test_beep_core,
// this suite pins the glue: kind -> pattern/alarm, the node_beep gate, the alarm time bound.
// test_build_src = no: beep.cpp comes in by #include (pattern of test_nbr_views); the seam in
// src/beep.cpp is -D BEEP_DISPATCH_HOST, which swaps the board headers for beep_dispatch_env.h.
#include <unity.h>
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <vector>

#include "beep_dispatch_env.h"

StubSettings meshcom_settings;
uint32_t g_stub_now = 0;
std::vector<int> g_out_log;

// a literal path, so the --changed selector (tools/regression_select.py) sees beep.cpp in this suite's closure
#include "../../src/beep.cpp"

typedef std::vector<int> Log;

static const uint32_t T0 = 1000;
static const uint32_t DRIVE_MS = 5000;
static const char *OWN = "DK5EN-9";

void setUp()
{
    memset(&meshcom_settings, 0, sizeof(meshcom_settings));
    strcpy(meshcom_settings.node_call, "DK5EN-9");
    meshcom_settings.node_beep = true;
    meshcom_settings.node_beep_time = 60;
    g_stub_now = T0;
    beepOutputApply();   // drops alarm and sequence left by the previous case
    g_out_log.clear();
}
void tearDown() {}

static aprsMessage msg(const char *dest, const char *src, unsigned id = 0)
{
    aprsMessage m;
    memset(&m, 0, sizeof(m));
    strcpy(m.msg_destination_call, dest);
    strcpy(m.msg_source_call, src);
    m.msg_id = id;
    return m;
}

// ticks the real glue 1 ms at a time and returns everything the output recorder saw
static Log driveReal()
{
    for(uint32_t t = T0 + 1; t <= T0 + DRIVE_MS; t++)
    {
        g_stub_now = t;
        beepTick();
    }
    return g_out_log;
}

static void refApply(Log &v, BeepOut o) { if(o.change) v.push_back(o.hz); }

static Log refPattern(BeepPattern p, const char *call)
{
    BeepCore c;
    memset(&c, 0, sizeof(c));
    Log v;
    refApply(v, beepCorePlay(c, p, call, T0));
    for(uint32_t t = T0 + 1; t <= T0 + DRIVE_MS; t++)
        refApply(v, beepCoreTick(c, t));
    return v;
}

static Log refAlarm(BeepAlarmKind k, const char *call, uint32_t timeout_ms)
{
    BeepCore c;
    memset(&c, 0, sizeof(c));
    Log v;
    refApply(v, beepAlarmTrigger(c, k, call, timeout_ms, T0));
    for(uint32_t t = T0 + 1; t <= T0 + DRIVE_MS; t++)
        refApply(v, beepCoreTick(c, t));
    return v;
}

static void expectLog(const Log &e, const Log &a)
{
    TEST_ASSERT_TRUE(e.size() > 0);
    TEST_ASSERT_EQUAL_UINT(e.size(), a.size());
    for(size_t i = 0; i < e.size(); i++)
        TEST_ASSERT_EQUAL_INT(e[i], a[i]);
}

static void expectSilent()
{
    TEST_ASSERT_EQUAL_UINT(0, driveReal().size());
    TEST_ASSERT_FALSE(beepAlarmClear());
}

static void test_patterns_are_distinct()
{
    TEST_ASSERT_TRUE(refPattern(BEEP_PAT_MSG, NULL) != refPattern(BEEP_PAT_GROUP, NULL));
    TEST_ASSERT_TRUE(refPattern(BEEP_PAT_MORSE, "DL1ABC") != refPattern(BEEP_PAT_MSG, NULL));   // a DM alarm shares the Morse log; the alarm state tells them apart
    TEST_ASSERT_TRUE(refAlarm(BEEP_ALARM_EMC, "DL1ABC", 60000) != refAlarm(BEEP_ALARM_DM, "DL1ABC", 60000));
}

static void test_plain_text_plays_msg_pattern()
{
    aprsMessage m = msg("*", "DL1ABC");
    beepOnText(m, 0);
    expectLog(refPattern(BEEP_PAT_MSG, NULL), driveReal());
    TEST_ASSERT_FALSE(beepAlarmClear());
}

static void test_non_positive_group_is_plain_msg()
{
    aprsMessage m = msg("*", "DL1ABC");
    beepOnText(m, -1);
    expectLog(refPattern(BEEP_PAT_MSG, NULL), driveReal());
}

static void test_group_text_plays_group_pattern()
{
    aprsMessage m = msg("262", "DL1ABC");
    beepOnText(m, 262);
    expectLog(refPattern(BEEP_PAT_GROUP, NULL), driveReal());
}

static void test_group_text_in_other_group_than_emergency_stays_group_even_with_alarm_on()
{
    meshcom_settings.node_beep_alarm = 1;
    meshcom_settings.node_beep_emgrp = 112;
    aprsMessage m = msg("262", "DL1ABC");
    beepOnText(m, 262);
    expectLog(refPattern(BEEP_PAT_GROUP, NULL), driveReal());
    TEST_ASSERT_FALSE(beepAlarmClear());
}

static void test_dm_without_alarm_plays_morse_of_sender()
{
    aprsMessage m = msg(OWN, "DL1ABC");
    beepOnText(m, 0);
    expectLog(refPattern(BEEP_PAT_MORSE, "DL1ABC"), driveReal());
    TEST_ASSERT_FALSE(beepAlarmClear());
}

static void test_dm_with_alarm_starts_dm_alarm()
{
    meshcom_settings.node_beep_alarm = 1;
    aprsMessage m = msg(OWN, "DL1ABC");
    beepOnText(m, 0);
    expectLog(refAlarm(BEEP_ALARM_DM, "DL1ABC", 60000), driveReal());
    TEST_ASSERT_TRUE(beepAlarmClear());
}

static void test_emergency_group_with_alarm_starts_emc_alarm()
{
    meshcom_settings.node_beep_alarm = 1;
    meshcom_settings.node_beep_emgrp = 112;
    aprsMessage m = msg("112", "DL1ABC");
    beepOnText(m, 112);
    expectLog(refAlarm(BEEP_ALARM_EMC, "DL1ABC", 60000), driveReal());
    TEST_ASSERT_TRUE(beepAlarmClear());
}

static void test_emergency_group_with_alarm_off_is_plain_group()
{
    meshcom_settings.node_beep_alarm = 0;
    meshcom_settings.node_beep_emgrp = 112;
    aprsMessage m = msg("112", "DL1ABC");
    beepOnText(m, 112);
    expectLog(refPattern(BEEP_PAT_GROUP, NULL), driveReal());
    TEST_ASSERT_FALSE(beepAlarmClear());
}

static void test_emergency_group_configured_negative_never_alarms()
{
    meshcom_settings.node_beep_alarm = 1;
    meshcom_settings.node_beep_emgrp = -112;
    aprsMessage m = msg("112", "DL1ABC");
    beepOnText(m, 112);
    expectLog(refPattern(BEEP_PAT_GROUP, NULL), driveReal());
    TEST_ASSERT_FALSE(beepAlarmClear());
}

static void test_own_echo_is_silent()
{
    meshcom_settings.node_beep_alarm = 1;
    aprsMessage m = msg(OWN, OWN);
    beepOnText(m, 0);
    expectSilent();
    aprsMessage g = msg("262", OWN);
    beepOnText(g, 262);
    expectSilent();
}

static void test_node_beep_off_is_silent()
{
    meshcom_settings.node_beep = false;
    meshcom_settings.node_beep_alarm = 1;
    aprsMessage m = msg(OWN, "DL1ABC");
    beepOnText(m, 0);
    expectSilent();
}

static void test_alarm_repeat_with_same_msg_id_is_dropped_but_id_zero_is_not()
{
    meshcom_settings.node_beep_alarm = 1;
    aprsMessage m = msg(OWN, "DL1ABC", 4711);
    beepOnText(m, 0);
    TEST_ASSERT_TRUE(g_out_log.size() > 0);
    TEST_ASSERT_TRUE(beepAlarmClear());
    g_out_log.clear();
    beepOnText(m, 0);   // same id: relayed copy
    expectSilent();

    aprsMessage z = msg(OWN, "DL1ABC", 0);
    beepOnText(z, 0);
    beepAlarmClear();
    g_out_log.clear();
    beepOnText(z, 0);
    TEST_ASSERT_TRUE(g_out_log.size() > 0);
}

// alarm ends exactly at start + timeout; a node_beep_time outside 10..3600 falls back to 60 s
static bool alarmActiveAfter(int beep_time, uint32_t ms_after_start)
{
    setUp();
    meshcom_settings.node_beep_alarm = 1;
    meshcom_settings.node_beep_time = beep_time;
    aprsMessage m = msg(OWN, "DL1ABC");
    beepOnText(m, 0);
    g_stub_now = T0 + ms_after_start;
    beepTick();
    return beepAlarmClear();
}

struct TimeCase { int beep_time; uint32_t expect_ms; };

static void test_alarm_time_bound_table()
{
    static const TimeCase cases[] = {
        { 10, 10000u },       // lower edge
        { 11, 11000u },
        { 60, 60000u },
        { 3600, 3600000u },   // upper edge
        { 9, 60000u },        // below: default
        { 1, 60000u },
        { 0, 60000u },        // zero: default
        { -1, 60000u },       // negative: default
        { -3600, 60000u },
        { 3601, 60000u },     // above: default
    };
    for(size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++)
    {
        TEST_ASSERT_TRUE_MESSAGE(alarmActiveAfter(cases[i].beep_time, cases[i].expect_ms - 1), "alarm ended early");
        TEST_ASSERT_FALSE_MESSAGE(alarmActiveAfter(cases[i].beep_time, cases[i].expect_ms), "alarm outlived its bound");
    }
}

static void test_emc_alarm_uses_same_time_bound()
{
    meshcom_settings.node_beep_alarm = 1;
    meshcom_settings.node_beep_emgrp = 112;
    meshcom_settings.node_beep_time = 20;
    aprsMessage m = msg("112", "DL1ABC");
    beepOnText(m, 112);
    g_stub_now = T0 + 19999;
    beepTick();
    TEST_ASSERT_TRUE(beepAlarmClear());
    setUp();
    meshcom_settings.node_beep_alarm = 1;
    meshcom_settings.node_beep_emgrp = 112;
    meshcom_settings.node_beep_time = 20;
    beepOnText(m, 112);
    g_stub_now = T0 + 20000;
    beepTick();
    TEST_ASSERT_FALSE(beepAlarmClear());
}

// ---- switches and melodies per kind ------------------------------------------------------

// expected output of one sequence built by hand: start at the first step, then every change
static Log refSteps(const BeepStep *e, size_t n)
{
    Log v;
    for(size_t i = 0; i < n; i++)
        v.push_back(e[i].hz);
    v.push_back(0);
    return v;
}
#define STEPS(a) refSteps(a, sizeof(a) / sizeof(a[0]))

// every kind x dm x group x alarm x master switch
static void test_kind_times_switch_table()
{
    enum { PLAIN, GROUP, DM, EMC, KINDS };
    for(int kind = 0; kind < KINDS; kind++)
        for(int bits = 0; bits < 16; bits++)
        {
            setUp();
            const bool master = bits & 1, dm = bits & 2, grp = bits & 4, alarm = bits & 8;
            meshcom_settings.node_beep = master;
            meshcom_settings.node_beep_dm_off = dm ? 0 : 1;
            meshcom_settings.node_beep_grp_off = grp ? 0 : 1;
            meshcom_settings.node_beep_alarm = alarm;
            meshcom_settings.node_beep_emgrp = 112;

            const char *dest = kind == PLAIN ? "*" : kind == GROUP ? "262" : kind == DM ? OWN : "112";
            aprsMessage m = msg(dest, "DL1ABC");
            beepOnText(m, kind == GROUP ? 262 : kind == EMC ? 112 : 0);

            Log want;
            bool want_alarm = false;
            if(master)
            {
                if(kind == PLAIN)
                    want = refPattern(BEEP_PAT_MSG, NULL);
                else if(kind == GROUP && grp)
                    want = refPattern(BEEP_PAT_GROUP, NULL);
                else if(kind == DM && dm)
                {
                    want = alarm ? refAlarm(BEEP_ALARM_DM, "DL1ABC", 60000) : refPattern(BEEP_PAT_MORSE, "DL1ABC");
                    want_alarm = alarm;
                }
                else if(kind == EMC && alarm)
                {
                    want = refAlarm(BEEP_ALARM_EMC, "DL1ABC", 60000);
                    want_alarm = true;
                }
                else if(kind == EMC && grp)
                    want = refPattern(BEEP_PAT_GROUP, NULL);
            }
            char what[64];
            snprintf(what, sizeof(what), "kind %d bits %d", kind, bits);
            TEST_ASSERT_TRUE_MESSAGE(driveReal() == want, what);
            TEST_ASSERT_EQUAL_MESSAGE(want_alarm, beepAlarmClear(), what);
        }
}

static void test_single_tone_melody_is_per_kind()
{
    meshcom_settings.node_beep_mel_dm = 1;
    meshcom_settings.node_beep_mel_grp = 2;
    meshcom_settings.node_beep_mel_alm = 3;   // alarm off: must not be heard

    aprsMessage d = msg(OWN, "DL1ABC");
    beepOnText(d, 0);
    TEST_ASSERT_TRUE(driveReal() == STEPS(kBeepMelodyRise));

    setUp();
    meshcom_settings.node_beep_mel_dm = 1;
    meshcom_settings.node_beep_mel_grp = 2;
    aprsMessage g = msg("262", "DL1ABC");
    beepOnText(g, 262);
    TEST_ASSERT_TRUE(driveReal() == STEPS(kBeepMelodyKnock));

    setUp();
    meshcom_settings.node_beep_mel_dm = 1;
    meshcom_settings.node_beep_mel_grp = 2;
    aprsMessage b = msg("*", "DL1ABC");
    beepOnText(b, 0);
    TEST_ASSERT_TRUE(driveReal() == refPattern(BEEP_PAT_MSG, NULL));   // no switch for broadcasts
}

static void test_dm_and_emergency_alarm_use_the_alarm_melody()
{
    for(int emc = 0; emc < 2; emc++)
    {
        setUp();
        meshcom_settings.node_beep_alarm = 1;
        meshcom_settings.node_beep_emgrp = 112;
        meshcom_settings.node_beep_mel_dm = 1;    // the alarm is governed by the alarm melody only
        meshcom_settings.node_beep_mel_alm = 3;
        aprsMessage m = msg(emc ? "112" : OWN, "DL1ABC");
        beepOnText(m, emc ? 112 : 0);
        const Log got = driveReal();
        const Log one = STEPS(kBeepMelodySwing);
        TEST_ASSERT_TRUE(got.size() > one.size());
        for(size_t i = 0; i + 1 < one.size(); i++)
            TEST_ASSERT_EQUAL_INT(one[i], got[i]);
        TEST_ASSERT_TRUE(beepAlarmClear());
    }
}

static void test_unknown_melody_values_play_the_built_in_tones()
{
    meshcom_settings.node_beep_mel_dm = BEEP_MELODIES + 1;
    meshcom_settings.node_beep_mel_grp = 255;
    meshcom_settings.node_beep_dm_off = 7;    // unknown flag value = on
    aprsMessage d = msg(OWN, "DL1ABC");
    beepOnText(d, 0);
    TEST_ASSERT_TRUE(driveReal() == refPattern(BEEP_PAT_MORSE, "DL1ABC"));

    g_stub_now = T0;
    g_out_log.clear();
    aprsMessage g = msg("262", "DL1ABC");
    beepOnText(g, 262);
    TEST_ASSERT_TRUE(driveReal() == refPattern(BEEP_PAT_GROUP, NULL));
}

static void test_boot_resets_unknown_stored_values()
{
    meshcom_settings.node_beep_dm_off = 2;
    meshcom_settings.node_beep_grp_off = 255;
    meshcom_settings.node_beep_mel_dm = BEEP_MELODIES + 1;
    meshcom_settings.node_beep_mel_grp = 200;
    meshcom_settings.node_beep_mel_alm = BEEP_MELODIES;
    beepOutputApply();
    TEST_ASSERT_EQUAL_UINT8(0, meshcom_settings.node_beep_dm_off);
    TEST_ASSERT_EQUAL_UINT8(0, meshcom_settings.node_beep_grp_off);
    TEST_ASSERT_EQUAL_UINT8(0, meshcom_settings.node_beep_mel_dm);
    TEST_ASSERT_EQUAL_UINT8(0, meshcom_settings.node_beep_mel_grp);
    TEST_ASSERT_EQUAL_UINT8(BEEP_MELODIES, meshcom_settings.node_beep_mel_alm);
}

static void test_dm_off_ends_a_dm_alarm_but_not_an_emergency_alarm()
{
    meshcom_settings.node_beep_alarm = 1;
    aprsMessage d = msg(OWN, "DL1ABC");
    beepOnText(d, 0);
    g_out_log.clear();
    beepDmAlarmEnd();
    TEST_ASSERT_TRUE(g_out_log == Log(1, 0));
    TEST_ASSERT_FALSE(beepBusy());

    meshcom_settings.node_beep_emgrp = 112;
    aprsMessage e = msg("112", "DL1ABC");
    beepOnText(e, 112);
    beepDmAlarmEnd();
    TEST_ASSERT_TRUE(beepAlarmClear());
}

// --beep test <n> plays that melody once, -1 what is configured, 0 the built-in sequence; switches do not matter
static void test_beep_test_variants()
{
    meshcom_settings.node_beep = false;
    meshcom_settings.node_beep_dm_off = 1;
    beepAlarmTest(2);
    TEST_ASSERT_TRUE(driveReal() == STEPS(kBeepMelodyKnock));

    meshcom_settings.node_beep_mel_dm = 1;
    BeepSeq s = {};
    beepBuildTest(s, OWN);
    Log builtin;
    for(uint8_t i = 0; i < s.n; i++)
        builtin.push_back(beepSeqStep(s, i).hz);
    builtin.push_back(0);
    g_stub_now = T0;
    g_out_log.clear();
    beepAlarmTest(0);
    for(uint32_t t = T0 + 1; t <= T0 + 2 * DRIVE_MS; t++)   // the built-in test is longer than one drive
    {
        g_stub_now = t;
        beepTick();
    }
    TEST_ASSERT_TRUE(g_out_log == builtin);
    TEST_ASSERT_FALSE(beepBusy());

    g_stub_now = T0;
    g_out_log.clear();
    beepAlarmTest();
    const Log got = driveReal();
    TEST_ASSERT_TRUE(got != builtin);
    TEST_ASSERT_EQUAL_INT(2600, got[0]);   // configured DM melody comes first
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_patterns_are_distinct);
    RUN_TEST(test_plain_text_plays_msg_pattern);
    RUN_TEST(test_non_positive_group_is_plain_msg);
    RUN_TEST(test_group_text_plays_group_pattern);
    RUN_TEST(test_group_text_in_other_group_than_emergency_stays_group_even_with_alarm_on);
    RUN_TEST(test_dm_without_alarm_plays_morse_of_sender);
    RUN_TEST(test_dm_with_alarm_starts_dm_alarm);
    RUN_TEST(test_emergency_group_with_alarm_starts_emc_alarm);
    RUN_TEST(test_emergency_group_with_alarm_off_is_plain_group);
    RUN_TEST(test_emergency_group_configured_negative_never_alarms);
    RUN_TEST(test_own_echo_is_silent);
    RUN_TEST(test_node_beep_off_is_silent);
    RUN_TEST(test_alarm_repeat_with_same_msg_id_is_dropped_but_id_zero_is_not);
    RUN_TEST(test_alarm_time_bound_table);
    RUN_TEST(test_emc_alarm_uses_same_time_bound);
    RUN_TEST(test_kind_times_switch_table);
    RUN_TEST(test_single_tone_melody_is_per_kind);
    RUN_TEST(test_dm_and_emergency_alarm_use_the_alarm_melody);
    RUN_TEST(test_unknown_melody_values_play_the_built_in_tones);
    RUN_TEST(test_boot_resets_unknown_stored_values);
    RUN_TEST(test_dm_off_ends_a_dm_alarm_but_not_an_emergency_alarm);
    RUN_TEST(test_beep_test_variants);
    return UNITY_END();
}
