// TBEAM1W-UVLO-01: low-battery deep sleep (src/batt_uvlo.h): cut-off decision, wake decision, source pins.
#include <unity.h>
#include "../support/repo_file.h"
#include <dirent.h>
#include <cstdint>
#include <string>

#include "batt_uvlo.h"

void setUp(void) {}
void tearDown(void) {}

static const float CUT = 6900.0f;
static const float REC = 7200.0f;

static BattUvloState fresh(bool guardWake = false)
{
    BattUvloState s;
    battUvloInit(&s, guardWake);
    return s;
}

// one sample of the filtered voltage
static bool step(BattUvloState *s, bool on, float mv, bool det, bool settled, uint32_t t)
{
    return battUvloCutDecision(s, on, mv, det, settled, t, CUT, REC);
}

// arm the latch: one settled sample at the recovery voltage
static void arm(BattUvloState *s) { step(s, true, 7600.0f, true, true, 0); }

static void test_constants(void)
{
    TEST_ASSERT_EQUAL_UINT32(60000u, BATT_UVLO_DEBOUNCE_MS);
    TEST_ASSERT_EQUAL_UINT32(600u, BATT_UVLO_WAKE_S);
    TEST_ASSERT_EQUAL_FLOAT(5000.0f, BATT_UVLO_USB_BELOW_MV);
}

static void test_above_never_cuts(void)
{
    BattUvloState s = fresh(); arm(&s);
    for (uint32_t t = 1000; t < 300000; t += 1000)
        TEST_ASSERT_FALSE(step(&s, true, 7400.0f, true, true, t));
}

static void test_below_cuts_after_debounce(void)
{
    BattUvloState s = fresh(); arm(&s);
    TEST_ASSERT_FALSE(step(&s, true, 6800.0f, true, true, 10000));
    TEST_ASSERT_FALSE(step(&s, true, 6800.0f, true, true, 69999));    // 59.999 s
    TEST_ASSERT_TRUE (step(&s, true, 6800.0f, true, true, 70000));    // 60 s
}

static void test_debounce_resets_on_recovery(void)
{
    BattUvloState s = fresh(); arm(&s);
    TEST_ASSERT_FALSE(step(&s, true, 6800.0f, true, true, 10000));
    TEST_ASSERT_FALSE(step(&s, true, 6950.0f, true, true, 50000));    // TX sag released: above the cut-off again
    TEST_ASSERT_FALSE(step(&s, true, 6800.0f, true, true, 60000));    // timer restarts here
    TEST_ASSERT_FALSE(step(&s, true, 6800.0f, true, true, 119999));
    TEST_ASSERT_TRUE (step(&s, true, 6800.0f, true, true, 120000));
}

static void test_exactly_at_cutoff_is_not_below(void)
{
    BattUvloState s = fresh(); arm(&s);
    TEST_ASSERT_FALSE(step(&s, true, 6900.0f, true, true, 1000));
    TEST_ASSERT_FALSE(step(&s, true, 6900.0f, true, true, 200000));
}

static void test_usb_zero_mv_never_cuts(void)
{
    BattUvloState s = fresh(); arm(&s);
    TEST_ASSERT_FALSE(step(&s, true, 0.0f, true, true, 1000));
    TEST_ASSERT_FALSE(step(&s, true, 0.0f, true, true, 500000));
    TEST_ASSERT_FALSE(step(&s, true, 4999.0f, true, true, 900000));
}

static void test_usb_resets_debounce(void)
{
    BattUvloState s = fresh(); arm(&s);
    TEST_ASSERT_FALSE(step(&s, true, 6800.0f, true, true, 10000));
    TEST_ASSERT_FALSE(step(&s, true, 0.0f, true, true, 40000));       // USB plugged in
    TEST_ASSERT_FALSE(step(&s, true, 6800.0f, true, true, 70000));    // restart, not 60 s since 10000
    TEST_ASSERT_TRUE (step(&s, true, 6800.0f, true, true, 130000));
}

static void test_not_detected_never_cuts(void)
{
    BattUvloState s = fresh(); arm(&s);
    TEST_ASSERT_FALSE(step(&s, true, 6800.0f, false, true, 1000));
    TEST_ASSERT_FALSE(step(&s, true, 6800.0f, false, true, 500000));
}

static void test_not_settled_never_cuts(void)
{
    BattUvloState s = fresh(); arm(&s);
    TEST_ASSERT_FALSE(step(&s, true, 6800.0f, true, false, 1000));
    TEST_ASSERT_FALSE(step(&s, true, 6800.0f, true, false, 500000));
}

static void test_latch_not_armed_never_cuts(void)
{
    BattUvloState s = fresh();
    TEST_ASSERT_FALSE(s.armed);
    TEST_ASSERT_FALSE(step(&s, true, 6800.0f, true, true, 1000));
    TEST_ASSERT_FALSE(step(&s, true, 6800.0f, true, true, 500000));
    TEST_ASSERT_FALSE(s.armed);
    // between cut-off and recovery is not "charged" either
    TEST_ASSERT_FALSE(step(&s, true, 7100.0f, true, true, 600000));
    TEST_ASSERT_FALSE(s.armed);
}

static void test_latch_arms_at_recover_and_stays(void)
{
    BattUvloState s = fresh();
    TEST_ASSERT_FALSE(step(&s, true, 7200.0f, true, true, 1000));
    TEST_ASSERT_TRUE(s.armed);
    TEST_ASSERT_FALSE(step(&s, true, 6800.0f, true, true, 2000));
    TEST_ASSERT_TRUE (step(&s, true, 6800.0f, true, true, 62000));
}

static void test_latch_needs_settled_detected_battery(void)
{
    BattUvloState s = fresh();
    step(&s, true, 7600.0f, true, false, 1000);    // first raw sample of a boot, not settled
    step(&s, true, 7600.0f, false, true, 2000);    // detector says no battery
    step(&s, true, 0.0f, true, true, 3000);        // USB
    TEST_ASSERT_FALSE(s.armed);
}

static void test_guard_wake_counts_as_armed(void)
{
    BattUvloState s = fresh(true);
    TEST_ASSERT_TRUE(s.armed);
    TEST_ASSERT_FALSE(step(&s, true, 6800.0f, true, true, 1000));
    TEST_ASSERT_TRUE (step(&s, true, 6800.0f, true, true, 61000));
}

static void test_setting_off_never_cuts(void)
{
    BattUvloState s = fresh(true);
    TEST_ASSERT_FALSE(step(&s, false, 6800.0f, true, true, 1000));
    TEST_ASSERT_FALSE(step(&s, false, 6800.0f, true, true, 900000));
}

static void test_setting_off_still_arms_latch(void)
{
    BattUvloState s = fresh();
    step(&s, false, 7600.0f, true, true, 1000);
    TEST_ASSERT_TRUE(s.armed);                     // switched on later: the node was seen charged
}

static void test_setting_off_resets_debounce(void)
{
    BattUvloState s = fresh(true);
    TEST_ASSERT_FALSE(step(&s, true, 6800.0f, true, true, 1000));
    TEST_ASSERT_FALSE(step(&s, false, 6800.0f, true, true, 50000));
    TEST_ASSERT_FALSE(step(&s, true, 6800.0f, true, true, 61000));   // restarted at 61000
    TEST_ASSERT_TRUE (step(&s, true, 6800.0f, true, true, 121000));
}

static void test_millis_wrap(void)
{
    BattUvloState s = fresh(true);
    const uint32_t t0 = 0xFFFFFF00u;
    TEST_ASSERT_FALSE(step(&s, true, 6800.0f, true, true, t0));
    TEST_ASSERT_FALSE(step(&s, true, 6800.0f, true, true, t0 + 30000u));
    TEST_ASSERT_TRUE (step(&s, true, 6800.0f, true, true, t0 + 60000u));
}

// ---- wake decision ----
static void test_wake_flag_timer_low_sleeps_again(void)
{
    TEST_ASSERT_EQUAL_INT(BATT_WAKE_SLEEP_AGAIN, battUvloWakeDecision(true, true, 6950.0f, REC));
    TEST_ASSERT_EQUAL_INT(BATT_WAKE_SLEEP_AGAIN, battUvloWakeDecision(true, true, 7199.0f, REC));
    TEST_ASSERT_EQUAL_INT(BATT_WAKE_SLEEP_AGAIN, battUvloWakeDecision(true, true, 5000.0f, REC));
}

static void test_wake_flag_timer_recovered_boots(void)
{
    TEST_ASSERT_EQUAL_INT(BATT_WAKE_RECOVERED, battUvloWakeDecision(true, true, 7200.0f, REC));
    TEST_ASSERT_EQUAL_INT(BATT_WAKE_RECOVERED, battUvloWakeDecision(true, true, 8100.0f, REC));
}

static void test_wake_flag_timer_usb_boots_normally(void)
{
    // below 5000 mV the board reports USB (no pack measurable): never keep a USB powered node asleep
    TEST_ASSERT_EQUAL_INT(BATT_WAKE_BOOT, battUvloWakeDecision(true, true, 0.0f, REC));
    TEST_ASSERT_EQUAL_INT(BATT_WAKE_BOOT, battUvloWakeDecision(true, true, 4999.0f, REC));
}

static void test_wake_button_boots(void)
{
    TEST_ASSERT_EQUAL_INT(BATT_WAKE_BOOT, battUvloWakeDecision(true, false, 6000.0f, REC));
    TEST_ASSERT_EQUAL_INT(BATT_WAKE_BOOT, battUvloWakeDecision(true, false, 8000.0f, REC));
}

static void test_wake_no_flag_boots(void)
{
    TEST_ASSERT_EQUAL_INT(BATT_WAKE_BOOT, battUvloWakeDecision(false, true, 6000.0f, REC));
    TEST_ASSERT_EQUAL_INT(BATT_WAKE_BOOT, battUvloWakeDecision(false, false, 6000.0f, REC));
}

// ---- source pins ----
static bool has(const std::string &s, const char *n) { return s.find(n) != std::string::npos; }

static void test_define_only_in_tbeam1w_variant(void)
{
    const std::string root = repo_path("variants");
    DIR *d = opendir(root.c_str());
    TEST_ASSERT_NOT_NULL(d);
    int withDefine = 0;
    bool tbeam = false;
    while (struct dirent *e = readdir(d))
    {
        if (e->d_name[0] == '.') continue;
        const std::string rel = std::string("variants/") + e->d_name + "/configuration.h";
        std::string txt;
        if (!repo_try_slurp(rel.c_str(), txt)) continue;
        if (has(txt, "BAT_UVLO_SUPPORT") || has(txt, "BAT_UVLO_DEFAULT_ON") || has(txt, "BAT_CUTOFF_VOLTAGE"))
        {
            withDefine++;
            if (std::string(e->d_name) == "LilyGo_T-Beam-1W") tbeam = true;
        }
    }
    closedir(d);
    TEST_ASSERT_EQUAL_INT(1, withDefine);
    TEST_ASSERT_TRUE(tbeam);
    const std::string v = repo_slurp("variants/LilyGo_T-Beam-1W/configuration.h");
    TEST_ASSERT_TRUE(has(v, "#define BAT_UVLO_SUPPORT"));
    TEST_ASSERT_TRUE(has(v, "#define BAT_UVLO_DEFAULT_ON"));
    TEST_ASSERT_TRUE(has(v, "#define BAT_CUTOFF_VOLTAGE"));
    TEST_ASSERT_TRUE(has(v, "#define BAT_RECOVER_VOLTAGE"));
    TEST_ASSERT_TRUE(has(v, "#define BAT_MIN_VOLTAGE         6.5"));   // percentage curve untouched
    // shared code does not define it
    TEST_ASSERT_FALSE(has(repo_slurp("src/configuration_global.h"), "BAT_UVLO_SUPPORT"));
}

static void test_guard_path_arms_timer_wake(void)
{
    const std::string sl = repo_slurp("src/esp32/esp32_sleep.cpp");
    TEST_ASSERT_TRUE(has(sl, "esp_sleep_enable_timer_wakeup"));
    TEST_ASSERT_TRUE(has(sl, "BATT_UVLO_WAKE_S"));
    // in esp32EnterDeepSleep() the timer is armed only behind `if (guardSleep)`, before the final sleep call
    const size_t g = sl.find("if (guardSleep)");
    TEST_ASSERT_TRUE(g != std::string::npos);
    const size_t t = sl.find("esp_sleep_enable_timer_wakeup", g);
    TEST_ASSERT_TRUE(t != std::string::npos && t - g < 200);
    TEST_ASSERT_TRUE(sl.find("esp_deep_sleep_start();", t) != std::string::npos);
    TEST_ASSERT_TRUE(has(sl, "armButtonWake();"));   // the button wake stays armed on the guard path
    // no other caller sets guardSleep: only esp32EnterLowBattSleep()
    TEST_ASSERT_EQUAL_INT(sl.find("guardSleep = true;"), sl.rfind("guardSleep = true;"));
    TEST_ASSERT_TRUE(has(sl, "RTC_DATA_ATTR"));
}

// Review 2026-12-02: the T-Beam 1W fan (FAN_CTRL, digital pad latched by gpio_deep_sleep_hold_en) and the GPS
// (GPS_EN_PIN, LOW = off) must be off through every deep sleep and every guard re-sleep; boot releases the GPS hold.
static void test_sleep_turns_fan_and_gps_off(void)
{
    const std::string sl = repo_slurp("src/esp32/esp32_sleep.cpp");
    const size_t enter = sl.find("void esp32EnterDeepSleep()");
    const size_t resl  = sl.find("void esp32LowBattResleep(void)");
    TEST_ASSERT_TRUE(enter != std::string::npos && resl != std::string::npos);
    TEST_ASSERT_TRUE(sl.find("tbeam1wSleepPinsOff();", enter) != std::string::npos);
    const size_t r = sl.find("tbeam1wSleepPinsOff();", resl);
    TEST_ASSERT_TRUE(r != std::string::npos && r < sl.find("esp_deep_sleep_start();", resl));
    TEST_ASSERT_TRUE(has(sl, "digitalWrite(FAN_CTRL, LOW);"));
    TEST_ASSERT_TRUE(has(sl, "digitalWrite(GPS_EN_PIN, LOW);"));
    TEST_ASSERT_TRUE(has(sl, "gpio_hold_en((gpio_num_t) GPS_EN_PIN);"));
    const std::string m = repo_slurp("src/esp32/esp32_main.cpp");
    const size_t dis = m.find("gpio_hold_dis((gpio_num_t) GPS_EN_PIN);");
    TEST_ASSERT_TRUE(dis != std::string::npos);
    TEST_ASSERT_TRUE(m.find("battUvloBootCheck();") < dis);   // released only once we really boot
    TEST_ASSERT_TRUE(dis < m.find("init_flash();"));
}

// Operator 2026-12-02 (review finding 1): "seen charged" survives software, watchdog and panic resets
// (RTC_NOINIT with a magic), is cleared only on a real power-on, and a button wake from guard sleep arms it.
static void test_armed_survives_resets(void)
{
    const std::string b = repo_slurp("src/batt_functions.cpp");
    const size_t f = b.find("void battUvloBootCheck(void)");
    TEST_ASSERT_TRUE(f != std::string::npos);
    TEST_ASSERT_TRUE(has(b, "RTC_NOINIT_ATTR static uint32_t battUvloArmedMagic"));
    const size_t pon = b.find("ESP_RST_POWERON", f);
    const size_t flg = b.find("esp32LowBattWake(", f);
    TEST_ASSERT_TRUE(pon != std::string::npos && pon < flg);   // decided before the early return on "no flag"
    const size_t btn = b.find("if (!timerWake)", f);
    TEST_ASSERT_TRUE(btn != std::string::npos);
    const size_t arm = b.find("battUvloArm();", btn);
    TEST_ASSERT_TRUE(arm != std::string::npos && arm < b.find("return;", btn));
    TEST_ASSERT_TRUE(b.find("battUvloArm();", b.find("static void battUvloOnSample(void)")) != std::string::npos);
}

static void test_boot_checks_before_peripherals(void)
{
    const std::string m = repo_slurp("src/esp32/esp32_main.cpp");
    const size_t chk = m.find("battUvloBootCheck");
    TEST_ASSERT_TRUE(chk != std::string::npos);
    TEST_ASSERT_TRUE(chk < m.find("init_flash();"));
    TEST_ASSERT_TRUE(chk < m.find("Wire.begin(I2C_SDA"));
    TEST_ASSERT_TRUE(chk < m.find("while (!Serial"));
}

static void test_sample_hook_and_comments(void)
{
    const std::string b = repo_slurp("src/batt_functions.cpp");
    TEST_ASSERT_TRUE(has(b, "battUvloOnSample()"));
    TEST_ASSERT_TRUE(has(b, "tx_is_active"));
    TEST_ASSERT_FALSE(has(b, "floating pin read low"));
    TEST_ASSERT_FALSE(has(b, "floating pin, issue #1053"));
}

static void test_flash_version_unchanged(void)
{
    TEST_ASSERT_TRUE(has(repo_slurp("src/configuration_global.h"), "#define FLASH_STRUCT_VERSION 20260724"));
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_constants);
    RUN_TEST(test_above_never_cuts);
    RUN_TEST(test_below_cuts_after_debounce);
    RUN_TEST(test_debounce_resets_on_recovery);
    RUN_TEST(test_exactly_at_cutoff_is_not_below);
    RUN_TEST(test_usb_zero_mv_never_cuts);
    RUN_TEST(test_usb_resets_debounce);
    RUN_TEST(test_not_detected_never_cuts);
    RUN_TEST(test_not_settled_never_cuts);
    RUN_TEST(test_latch_not_armed_never_cuts);
    RUN_TEST(test_latch_arms_at_recover_and_stays);
    RUN_TEST(test_latch_needs_settled_detected_battery);
    RUN_TEST(test_guard_wake_counts_as_armed);
    RUN_TEST(test_setting_off_never_cuts);
    RUN_TEST(test_setting_off_still_arms_latch);
    RUN_TEST(test_setting_off_resets_debounce);
    RUN_TEST(test_millis_wrap);
    RUN_TEST(test_wake_flag_timer_low_sleeps_again);
    RUN_TEST(test_wake_flag_timer_recovered_boots);
    RUN_TEST(test_wake_flag_timer_usb_boots_normally);
    RUN_TEST(test_wake_button_boots);
    RUN_TEST(test_wake_no_flag_boots);
    RUN_TEST(test_define_only_in_tbeam1w_variant);
    RUN_TEST(test_guard_path_arms_timer_wake);
    RUN_TEST(test_sleep_turns_fan_and_gps_off);
    RUN_TEST(test_armed_survives_resets);
    RUN_TEST(test_boot_checks_before_peripherals);
    RUN_TEST(test_sample_hook_and_comments);
    RUN_TEST(test_flash_version_unchanged);
    return UNITY_END();
}
