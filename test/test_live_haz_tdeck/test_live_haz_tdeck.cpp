// LIVE-HAZ-01 W2 (tdeck): source pins for LIVE-03, D6, LIVE-09, LIVE-10, LIVE-12 on the T-Deck sources.
#include <unity.h>
#include <string>
#include "repo_file.h"

static std::string ev, lv, form, view;

void setUp(void)
{
    ev = repo_slurp("src/t-deck/event_functions.cpp");
    lv = repo_slurp("src/t-deck/lv_obj_functions.cpp");
    form = repo_slurp("src/ui_common/ui_form.h");
    view = repo_slurp("src/ui_common/ui_view.cpp");
}
void tearDown(void) {}

static bool has(const std::string &h, const char *n) { return h.find(n) != std::string::npos; }

void test_d6_no_unchecked_sscanf(void)
{
    // every remaining sscanf must be compared against its field count
    size_t pos = 0;
    int seen = 0;
    while((pos = ev.find("sscanf(", pos)) != std::string::npos)
    {
        size_t eol = ev.find('\n', pos);
        std::string line = ev.substr(pos, eol - pos);
        if(line.find("//") == std::string::npos || line.find("//") > line.find("sscanf"))
        {
            seen++;
            TEST_ASSERT_TRUE_MESSAGE(line.find("!= 1") != std::string::npos, line.c_str());
        }
        pos = eol;
    }
    TEST_ASSERT_TRUE(seen <= 1);
}

void test_d6_no_sscanf_into_settings(void)
{
    TEST_ASSERT_FALSE(has(ev, "&meshcom_settings.node_"));
    TEST_ASSERT_FALSE(has(ev, "sscanf(cNew"));
}

void test_live03_txpower_range_checked(void)
{
    TEST_ASSERT_TRUE(has(ev, "uiFieldInt(cNew, TX_POWER_MIN, TX_POWER_MAX, &iNewPower)"));
    TEST_ASSERT_TRUE(has(form, "mcParseInt("));
    TEST_ASSERT_TRUE(has(form, "mcParseDec3("));
}

void test_live09_tm_zero_init(void)
{
    TEST_ASSERT_TRUE(has(lv, "struct tm tm = {};"));
    TEST_ASSERT_TRUE(has(lv, "tm.tm_isdst = 0;"));
}

void test_live10_wrap_safe(void)
{
    TEST_ASSERT_TRUE(has(lv, "(uint32_t)(millis() - lastsavePOSPersistence) < 30000"));
    TEST_ASSERT_FALSE(has(lv, "lastsavePOSPersistence + 30000"));
}

void test_live12_clock_valid(void)
{
    TEST_ASSERT_TRUE(has(view, "mcClockYearValid(meshcom_settings.node_date_year, mcBuildYear(__DATE__))"));
    TEST_ASSERT_FALSE(has(lv, "node_date_year >= 2025"));
    TEST_ASSERT_FALSE(has(view, "node_date_year >= 2025"));
}

// Unset altitude (-1) must not reach a field that drops the "-": Save would store 1 m.
void test_alt_field_shared_rules(void)
{
    TEST_ASSERT_TRUE(has(lv, "uiFormFieldRules(setup_alt, UI_F_ALT)"));
    TEST_ASSERT_TRUE(has(lv, "uiFormAltText("));
    TEST_ASSERT_TRUE(has(ev, "uiFieldAlt("));
}

// Web server and access point show as off while WiFi is off: one function for both screens.
void test_switches_show_shared_state(void)
{
    TEST_ASSERT_TRUE(has(lv, "uiSwitchState(UI_SW_WEBSERVER)"));
    TEST_ASSERT_TRUE(has(lv, "uiSwitchState(UI_SW_WIFIAP)"));
}

// Backlight lock: holds off the idle timer only; the loop must not write the key light on every pass.
void test_display_off_beats_backlight_lock(void)
{
    TEST_ASSERT_TRUE(has(lv, "if (!meshcom_settings.node_backlightlock || bDisplayOff)"));
    TEST_ASSERT_TRUE(has(lv, "if (keyboard_backlight_sent != 0)"));
}

// The wake repaints the whole screen.
void test_wake_repaints(void)
{
    TEST_ASSERT_TRUE(has(repo_slurp("src/t-deck/tdeck_helpers.cpp"), "lv_obj_invalidate(lv_scr_act());"));
}

// T5 e-paper: the front light goes off with the display, and --deepsleep can run the board's own steps.
void test_t5_front_light_and_deep_sleep(void)
{
    const std::string main_cpp = repo_slurp("src/t5-epaper/t5epaper_main.cpp");
    const std::string port = repo_slurp("src/t5-epaper/ui_port.cpp");
    TEST_ASSERT_TRUE(has(main_cpp, "void t5DisplayLight(bool on)"));
    TEST_ASSERT_TRUE(has(main_cpp, "analogWrite(BOARD_BL_EN, 0);"));
    TEST_ASSERT_TRUE(has(port, "void t5PrepareDeepSleep(void)"));
    TEST_ASSERT_TRUE(has(port, "t5PrepareDeepSleep();"));
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_d6_no_unchecked_sscanf);
    RUN_TEST(test_d6_no_sscanf_into_settings);
    RUN_TEST(test_live03_txpower_range_checked);
    RUN_TEST(test_live09_tm_zero_init);
    RUN_TEST(test_live10_wrap_safe);
    RUN_TEST(test_live12_clock_valid);
    RUN_TEST(test_alt_field_shared_rules);
    RUN_TEST(test_switches_show_shared_state);
    RUN_TEST(test_display_off_beats_backlight_lock);
    RUN_TEST(test_wake_repaints);
    RUN_TEST(test_t5_front_light_and_deep_sleep);
    return UNITY_END();
}
