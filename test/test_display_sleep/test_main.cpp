// A display that is off sleeps and wakes again: the real src/display_sleep.cpp, built three times
// (OLED, Wireless Tracker, T5 front light) into its own namespace, plus source pins for the callers
// that cannot be compiled on the host.
#include <unity.h>

#include <string>

#include <Arduino.h>
#include <configuration.h>
#include "U8g2lib.h"
#include "TFT_eSPI.h"
#include "../support/repo_file.h"
#include "../../src/display_sleep.h"

#define OUTPUT 1
#define TFT_BL 21
static void pinMode(int, int) {}
static void analogWrite(int, int duty) { g_ev.push_back(duty ? "bl_on" : "bl_off"); }

namespace oled
{
    bool bDisplayOff = false;
    bool bDisplayIsOff = false;
    unsigned long DisplayOffWait = 0;
    U8G2 panel;
    U8G2 *u8g2 = &panel;
    void oledInvalidate() { g_ev.push_back("invalidate"); }
    void displayBlankFrame() { g_ev.push_back("black"); }
#include "../../src/display_sleep.cpp"
}

#define BOARD_TRACKER 1
#define HAS_TFT 1
namespace trk
{
    bool bDisplayOff = false;
    bool bDisplayIsOff = false;
    unsigned long DisplayOffWait = 0;
    TFT_eSPI tft;
    static bool sprite = true;
    static bool noMemory = false;
    static bool jobBusy = false;
    void tftBacklight() { g_ev.push_back("bl_on"); }
    bool tftSpriteActive() { return sprite; }
    bool tftSpriteAcquire()
    {
        g_ev.push_back("acquire");
        sprite = !noMemory;
        return sprite;
    }
    void tftSpriteRelease()
    {
        g_ev.push_back("release");
        sprite = false;
    }
    enum FwNetState { FWS_IDLE, FWS_BUSY };
    struct FwNetStatus { FwNetState state; };
    void fwNetGetStatus(FwNetStatus &st) { st.state = jobBusy ? FWS_BUSY : FWS_IDLE; }
    void displayBlankFrame() {}
#include "../../src/display_sleep.cpp"
}
#undef BOARD_TRACKER
#undef HAS_TFT

#define BOARD_T5_EPAPER 1
namespace t5
{
    bool bDisplayOff = false;
    bool bDisplayIsOff = false;
    unsigned long DisplayOffWait = 0;
    void t5DisplayLight(bool on) { g_ev.push_back(on ? "light_on" : "light_off"); }
    void displayBlankFrame() {}
#include "../../src/display_sleep.cpp"
}
#undef BOARD_T5_EPAPER

static std::string events()
{
    std::string s;
    for (const std::string &e : g_ev)
        s += (s.empty() ? "" : " ") + e;
    return s;
}

void setUp()
{
    mc_test_set_millis(1000);
    oled::u8g2 = &oled::panel;
    oled::displayWake();
    trk::noMemory = false;
    trk::jobBusy = false;
    trk::displayWake();
    trk::sprite = true;
    t5::displayWake();
    g_ev.clear();
    oled::bDisplayOff = false;
    oled::bDisplayIsOff = false;
    oled::DisplayOffWait = 0;
}
void tearDown() {}

static void test_oled_sleeps_once_and_wakes_once()
{
    oled::displaySleep();
    oled::displaySleep();
    TEST_ASSERT_EQUAL_STRING("oled_sleep", events().c_str());
    g_ev.clear();
    oled::displayWake();
    oled::displayWake();
    TEST_ASSERT_EQUAL_STRING("oled_wake invalidate", events().c_str());
}

static void test_oled_without_display_object()
{
    oled::u8g2 = NULL;
    oled::displaySleep();
    oled::displayWake();
    TEST_ASSERT_EQUAL_STRING("", events().c_str());
    oled::displaySleep();   // nothing was switched, so the state must still be "awake"
    oled::u8g2 = &oled::panel;
    oled::displaySleep();
    TEST_ASSERT_EQUAL_STRING("oled_sleep", events().c_str());
}

static void test_tracker_allocates_for_the_wake_and_releases_on_sleep()
{
    trk::displaySleep();
    TEST_ASSERT_EQUAL_STRING("bl_off slpin release", events().c_str());
    g_ev.clear();
    trk::displayWake();
    TEST_ASSERT_EQUAL_STRING("slpout acquire bl_on", events().c_str());
}

static void test_tracker_without_memory_stays_dark()
{
    trk::displaySleep();
    trk::noMemory = true;
    g_ev.clear();
    trk::displayWake();
    TEST_ASSERT_EQUAL_STRING("slpout acquire", events().c_str());
}

static void test_tracker_does_not_allocate_during_an_update_job()
{
    trk::displaySleep();
    trk::jobBusy = true;
    g_ev.clear();
    trk::displayWake();
    TEST_ASSERT_EQUAL_STRING("slpout", events().c_str());
}

static void test_t5_front_light_follows_the_sleep_state()
{
    t5::displaySleep();
    t5::displaySleep();
    t5::displayWake();
    TEST_ASSERT_EQUAL_STRING("light_off light_on", events().c_str());
}

#ifndef OLD_CODE
static void test_black_frame_goes_out_before_sleep()
{
    oled::displayBlankAndSleep();
    TEST_ASSERT_EQUAL_STRING("black oled_sleep", events().c_str());
}

static void test_wake_for_clears_the_flag_and_arms_the_timer_before_drawing()
{
    oled::displaySleep();
    oled::bDisplayIsOff = true;
    g_ev.clear();
    oled::displayWakeFor(30000);
    TEST_ASSERT_FALSE(oled::bDisplayIsOff);
    TEST_ASSERT_EQUAL_UINT32(31000, oled::DisplayOffWait);
    TEST_ASSERT_EQUAL_STRING("oled_wake invalidate", events().c_str());
    mc_test_set_millis(0);
    oled::displayWakeFor(0);
    TEST_ASSERT_EQUAL_UINT32(1, oled::DisplayOffWait);   // 0 means "no timer"
}

static void test_button_on_a_stored_off_display()
{
    oled::displaySleep();
    oled::bDisplayIsOff = true;
    TEST_ASSERT_TRUE(oled::displayButtonWake(true));    // first click: woke it
    TEST_ASSERT_FALSE(oled::bDisplayIsOff);
    TEST_ASSERT_EQUAL_UINT32(31000, oled::DisplayOffWait);
    mc_test_set_millis(20000);
    TEST_ASSERT_FALSE(oled::displayButtonWake(true));   // lit already, but every click restarts 30 s
    TEST_ASSERT_EQUAL_UINT32(50000, oled::DisplayOffWait);
}

static void test_button_on_a_stored_on_display_arms_nothing()
{
    oled::DisplayOffWait = 0;
    oled::bDisplayIsOff = false;
    TEST_ASSERT_FALSE(oled::displayButtonWake(false));
    TEST_ASSERT_EQUAL_UINT32(0, oled::DisplayOffWait);
}

static void test_button_on_a_stored_on_but_dark_display_lights_it()
{
    oled::displaySleep();
    oled::bDisplayIsOff = true;
    g_ev.clear();
    TEST_ASSERT_TRUE(oled::displayButtonWake(false));
    TEST_ASSERT_FALSE(oled::bDisplayIsOff);
    TEST_ASSERT_EQUAL_UINT32(0, oled::DisplayOffWait);
    TEST_ASSERT_EQUAL_STRING("oled_wake invalidate", events().c_str());
}

static void test_off_timer_with_stored_off_blanks_then_sleeps()
{
    oled::bDisplayOff = true;
    oled::displayWakeFor(30000);
    g_ev.clear();
    mc_test_set_millis(31001);
    oled::displayOffTick();
    TEST_ASSERT_TRUE(oled::bDisplayIsOff);
    TEST_ASSERT_EQUAL_UINT32(0, oled::DisplayOffWait);
    TEST_ASSERT_EQUAL_STRING("black oled_sleep", events().c_str());
    g_ev.clear();
    oled::displayOffTick();   // no timer left
    TEST_ASSERT_EQUAL_STRING("", events().c_str());
}

static void test_off_timer_with_stored_on_stays_lit()
{
    oled::displayWakeFor(30000);
    g_ev.clear();
    mc_test_set_millis(31001);
    oled::displayOffTick();
    TEST_ASSERT_FALSE(oled::bDisplayIsOff);
    TEST_ASSERT_EQUAL_UINT32(0, oled::DisplayOffWait);
    TEST_ASSERT_EQUAL_STRING("", events().c_str());
}

static void test_off_timer_not_yet_expired_does_nothing()
{
    oled::bDisplayOff = true;
    oled::displayWakeFor(30000);
    g_ev.clear();
    mc_test_set_millis(31000);
    oled::displayOffTick();
    TEST_ASSERT_FALSE(oled::bDisplayIsOff);
    TEST_ASSERT_EQUAL_UINT32(31000, oled::DisplayOffWait);
    TEST_ASSERT_EQUAL_STRING("", events().c_str());
}

static void test_off_timer_across_the_millis_wrap()
{
    oled::bDisplayOff = true;
    mc_test_set_millis(0xFFFFF000UL);
    oled::displayWakeFor(30000);
    g_ev.clear();
    mc_test_set_millis(0xFFFFFFFFUL);
    oled::displayOffTick();
    TEST_ASSERT_EQUAL_STRING("", events().c_str());
    mc_test_set_millis((uint32_t)(0xFFFFF000UL + 30001UL));
    oled::displayOffTick();
    TEST_ASSERT_TRUE(oled::bDisplayIsOff);
    TEST_ASSERT_EQUAL_STRING("black oled_sleep", events().c_str());
}
#endif

// --- source pins --------------------------------------------------------------------------------

// text of `rel` from the first `from` up to the next `to`
static std::string slice(const char *rel, const char *from, const char *to)
{
    const std::string src = repo_slurp(rel);
    const size_t a = src.find(from);
    TEST_ASSERT_TRUE_MESSAGE(a != std::string::npos, from);
    const size_t b = src.find(to, a + strlen(from));
    TEST_ASSERT_TRUE_MESSAGE(b != std::string::npos, to);
    return src.substr(a, b - a);
}

static bool has(const std::string &s, const char *what) { return s.find(what) != std::string::npos; }

static bool before(const std::string &s, const char *first, const char *second)
{
    const size_t a = s.find(first), b = s.find(second);
    return a != std::string::npos && b != std::string::npos && a < b;
}

static void pin_button_uses_the_wake_rule_on_every_board()
{
    const std::string s = slice("src/onebutton_functions.cpp", "void singleClick()", "no oneclick on TRACK");
    TEST_ASSERT_TRUE(before(s, "BOARD_T5_EPAPER", "if(displayButtonWake(bDisplayOff))"));
    TEST_ASSERT_TRUE(before(s, "if(displayButtonWake(bDisplayOff))", "BOARD_HELTEC_T114"));
}

static void pin_track_sent_is_not_drawn_while_off()
{
    const std::string s = slice("src/loop_functions.cpp", "// BOARD_STICK_V3 bleibt als eigener Zweig", "POSITION SENT");
    TEST_ASSERT_TRUE(has(s, "if(u8g2 != NULL && !bDisplayIsOff)"));
}

static void pin_off_goes_through_blank_and_sleep()
{
    TEST_ASSERT_TRUE(has(slice("src/loop_functions.cpp", "static bool applyDisplayState()", "void sendDisplayHead"),
                         "displayBlankAndSleep();"));
    const std::string blank = slice("src/loop_functions.cpp", "void displayBlankFrame()", "\n}");
    TEST_ASSERT_TRUE(before(blank, "#if defined(HAS_EPAPER)", "#else"));   // e-paper: no panel access while off
    TEST_ASSERT_TRUE(before(blank, "#else", "\"#C\""));
}

static void pin_deep_sleep_uses_display_sleep()
{
    TEST_ASSERT_TRUE(has(slice("src/esp32/esp32_sleep.cpp", "void esp32EnterDeepSleep()", "\n}"),
                         "displaySleep();"));
}

static void pin_oled_transfer_wakes_the_panel()
{
    TEST_ASSERT_TRUE(has(slice("src/loop_functions.cpp", "void sendDisplay1306(bool bClear", "// Bench-Harness"),
                         "if(!bDisplayIsOff)\n            displayWake();   // safety net"));
}

static void pin_message_ping_and_oledtext_wake_before_they_draw()
{
    const char *f = "src/loop_functions.cpp";
    TEST_ASSERT_TRUE(has(slice(f, "const bool bMsgWakes", "t114GpsPageClose"), "displayWakeFor(30 * 1000);"));
    TEST_ASSERT_TRUE(before(slice(f, "PingResult sendPing", "void PongFail"), "displayWakeFor(", "DisplayPong("));
    TEST_ASSERT_TRUE(before(slice(f, "void PongFail", "void SendPong"), "displayWakeFor(", "DisplayPong("));
    TEST_ASSERT_TRUE(before(slice(f, "mlog('I', \"msg.ping kind=pong", "return;"), "displayWakeFor(", "DisplayPong("));
    TEST_ASSERT_TRUE(before(slice(f, "int oledTextTest", "\n}"), "displayWakeFor(", "u8g2->firstPage()"));
}

static void pin_display_commands()
{
    const std::string on = slice("src/commands/cmd_display.cpp", "static CmdEnd cmdDisplayOn", "return CMD_TAIL;");
    TEST_ASSERT_TRUE(before(on, "pageHold = 0;", "sendDisplayHead(false);"));
    TEST_ASSERT_TRUE(before(on, "displayWake();", "sendDisplayHead(false);"));
    const std::string off = slice("src/commands/cmd_display.cpp", "static CmdEnd cmdDisplayOff", "return CMD_TAIL;");
    TEST_ASSERT_TRUE(before(off, "sendDisplayHead(false);", "displayBlankAndSleep();"));
}

// --display off: a message or ping wakes every board, so every board needs the off timer.
static void pin_every_board_runs_the_off_timer()
{
    const std::string s = slice("src/esp32/esp32_main.cpp", "mainStartTimeLoop();", "// rebootAuto");
    TEST_ASSERT_TRUE(has(s, "displayOffTick();"));
    TEST_ASSERT_FALSE(has(s, "#if"));
}

static void pin_deckpro_touch_wakes_an_off_display()
{
    const std::string s = slice("src/t-deck-pro/tdeck_pro.cpp", "static void touchpad_read", "\n}");
    TEST_ASSERT_TRUE(before(s, "node_keyboardlock", "deckproTouchSwallowed("));
    TEST_ASSERT_TRUE(before(s, "deckproTouchSwallowed(", "LV_INDEV_STATE_PR"));
}

// Wireless Paper / E213: DisplayPong draws no frame, a ping that wakes the cleared panel draws the info page; a message
// or click wake (timer running) is not redrawn by the loop.
static void pin_epaper_ping_wake_draws_a_page()
{
    const char *f = "src/loop_functions.cpp";
    const std::string pong = slice(f, "void DisplayPong(char line1", "#elif defined(BOARD_T_ECHO)");
    TEST_ASSERT_TRUE(before(pong, "if(wpLastOff == 1)", "sendDisplayHead(true);"));
    const std::string loop = slice(f, "if(wpLastOff != (int)bDisplayIsOff)", "wpLastOff = (int)bDisplayIsOff;");
    TEST_ASSERT_TRUE(before(loop, "else if(DisplayOffWait == 0)", "sendDisplayHead(true);"));
}

// Same boards: the clear on a Track switch must not wait for the off timer to redraw the track page.
static void pin_epaper_track_page_survives_the_clear()
{
    const std::string s = slice("src/loop_functions.cpp", "if(wpLastTrack != (int)bDisplayTrack)",
                                "wpLastTrack = (int)bDisplayTrack;");
    TEST_ASSERT_TRUE(before(s, "epaper_display.clear();", "bDisplayDirty = true;"));
    TEST_ASSERT_TRUE(before(s, "bDisplayDirty = true;", "if(DisplayOffWait != 0)"));   // without the flag the page is not built
    TEST_ASSERT_TRUE(before(s, "if(DisplayOffWait != 0)", "sendDisplayTrack();"));
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_oled_sleeps_once_and_wakes_once);
    RUN_TEST(test_oled_without_display_object);
    RUN_TEST(test_tracker_allocates_for_the_wake_and_releases_on_sleep);
    RUN_TEST(test_tracker_without_memory_stays_dark);
    RUN_TEST(test_tracker_does_not_allocate_during_an_update_job);
    RUN_TEST(test_t5_front_light_follows_the_sleep_state);
#ifndef OLD_CODE
    RUN_TEST(test_black_frame_goes_out_before_sleep);
    RUN_TEST(test_wake_for_clears_the_flag_and_arms_the_timer_before_drawing);
    RUN_TEST(test_button_on_a_stored_off_display);
    RUN_TEST(test_button_on_a_stored_on_display_arms_nothing);
    RUN_TEST(test_button_on_a_stored_on_but_dark_display_lights_it);
    RUN_TEST(test_off_timer_with_stored_off_blanks_then_sleeps);
    RUN_TEST(test_off_timer_with_stored_on_stays_lit);
    RUN_TEST(test_off_timer_not_yet_expired_does_nothing);
    RUN_TEST(test_off_timer_across_the_millis_wrap);
#endif
    RUN_TEST(pin_every_board_runs_the_off_timer);
    RUN_TEST(pin_deckpro_touch_wakes_an_off_display);
    RUN_TEST(pin_epaper_ping_wake_draws_a_page);
    RUN_TEST(pin_epaper_track_page_survives_the_clear);
    RUN_TEST(pin_button_uses_the_wake_rule_on_every_board);
    RUN_TEST(pin_track_sent_is_not_drawn_while_off);
    RUN_TEST(pin_off_goes_through_blank_and_sleep);
    RUN_TEST(pin_deep_sleep_uses_display_sleep);
    RUN_TEST(pin_oled_transfer_wakes_the_panel);
    RUN_TEST(pin_message_ping_and_oledtext_wake_before_they_draw);
    RUN_TEST(pin_display_commands);
    return UNITY_END();
}
