// WXPAGE-01 W1: E290 BOOT-button weather page, pure gate and state machine.
#include <unity.h>
#include "wx_btn_page.h"
#include "../support/repo_file.h"
#include <set>
#include <sstream>
#include <string>
#include <vector>

void setUp(void) {}
void tearDown(void) {}

static WxBtnGateIn defaults()
{
    WxBtnGateIn g;
    g.boardHasFeature = true;
    g.displayOn = true;
    g.analogCheckOn = false;
    g.analogPin = 0;
    g.buttonPin = 21;
    g.onewirePin = 4;
    g.windPin = 5;
    return g;
}

static void test_gate_ok_defaults(void)
{
    TEST_ASSERT_EQUAL(WXB_OK, wxBtnGate(defaults()));
}
static void test_gate_no_feature(void)
{
    WxBtnGateIn g = defaults();
    g.boardHasFeature = false;
    TEST_ASSERT_EQUAL(WXB_NO_BOARD, wxBtnGate(g));
}
static void test_gate_analog_on_pin0_refused(void)
{
    WxBtnGateIn g = defaults();
    g.analogCheckOn = true;
    g.analogPin = 0;
    TEST_ASSERT_EQUAL(WXB_PIN_CLASH, wxBtnGate(g));
}
static void test_gate_analog_on_other_pin_ok(void)
{
    WxBtnGateIn g = defaults();
    g.analogCheckOn = true;
    g.analogPin = 1;
    TEST_ASSERT_EQUAL(WXB_OK, wxBtnGate(g));
}
static void test_gate_analog_off_pin0_ok(void)
{
    WxBtnGateIn g = defaults();
    g.analogPin = 0;
    TEST_ASSERT_EQUAL(WXB_OK, wxBtnGate(g));
}
static void test_gate_other_function_on_pin0(void)
{
    WxBtnGateIn g = defaults();
    g.buttonPin = 0;
    TEST_ASSERT_EQUAL(WXB_PIN_CLASH, wxBtnGate(g));
    g = defaults();
    g.onewirePin = 0;
    TEST_ASSERT_EQUAL(WXB_PIN_CLASH, wxBtnGate(g));
    g = defaults();
    g.windPin = 0;
    TEST_ASSERT_EQUAL(WXB_PIN_CLASH, wxBtnGate(g));
}
static void test_gate_display_off(void)
{
    WxBtnGateIn g = defaults();
    g.displayOn = false;
    TEST_ASSERT_EQUAL(WXB_OFF_DISPLAY, wxBtnGate(g));
}
static void test_gate_reason_text(void)
{
    TEST_ASSERT_EQUAL_STRING("ok", wxBtnGateText(WXB_OK));
    TEST_ASSERT_EQUAL_STRING("display off", wxBtnGateText(WXB_OFF_DISPLAY));
    TEST_ASSERT_EQUAL_STRING("GPIO 0 in use by another pin function", wxBtnGateText(WXB_PIN_CLASH));
    TEST_ASSERT_EQUAL_STRING("board has no BOOT weather page", wxBtnGateText(WXB_NO_BOARD));
}
// Precedence: no board beats display off beats a pin clash.
static void test_gate_precedence(void)
{
    WxBtnGateIn g = defaults();
    g.boardHasFeature = false; g.displayOn = false; g.buttonPin = 0;
    TEST_ASSERT_EQUAL(WXB_NO_BOARD, wxBtnGate(g));
    g.boardHasFeature = true;
    TEST_ASSERT_EQUAL(WXB_OFF_DISPLAY, wxBtnGate(g));
    g.displayOn = true;
    TEST_ASSERT_EQUAL(WXB_PIN_CLASH, wxBtnGate(g));
}

// F6: a message drawn over the weather page ends the page without a redraw.
static void test_foreign_draw_releases_page(void)
{
    WxBtnState s;
    const uint32_t hold = (uint32_t)WX_BTN_HOLD_S * 1000u;
    TEST_ASSERT_EQUAL(WXB_ACT_OPEN, wxBtnStep(s, WXB_EV_PRESS, 1000));
    TEST_ASSERT_EQUAL(WXB_ACT_RELEASE, wxBtnStep(s, WXB_EV_FOREIGN, 5000));
    TEST_ASSERT_FALSE(s.shown);
    TEST_ASSERT_EQUAL(WXB_ACT_NONE, wxBtnStep(s, WXB_EV_TICK, 1000 + hold)); // no redraw over the message
    TEST_ASSERT_EQUAL(WXB_ACT_OPEN, wxBtnStep(s, WXB_EV_PRESS, 1000 + hold + 1)); // next press opens
}
static void test_foreign_draw_idle_is_noop(void)
{
    WxBtnState s;
    TEST_ASSERT_EQUAL(WXB_ACT_NONE, wxBtnStep(s, WXB_EV_FOREIGN, 100));
    TEST_ASSERT_FALSE(s.shown);
}

static void test_press_opens_second_closes(void)
{
    WxBtnState s;
    TEST_ASSERT_EQUAL(WXB_ACT_OPEN, wxBtnStep(s, WXB_EV_PRESS, 1000));
    TEST_ASSERT_TRUE(s.shown);
    TEST_ASSERT_EQUAL(WXB_ACT_CLOSE, wxBtnStep(s, WXB_EV_PRESS, 2000));
    TEST_ASSERT_FALSE(s.shown);
}
static void test_tick_idle_none(void)
{
    WxBtnState s;
    TEST_ASSERT_EQUAL(WXB_ACT_NONE, wxBtnStep(s, WXB_EV_TICK, 5000));
    TEST_ASSERT_FALSE(s.shown);
}
static void test_timeout_exact(void)
{
    WxBtnState s;
    wxBtnStep(s, WXB_EV_PRESS, 1000);
    const uint32_t hold = (uint32_t)WX_BTN_HOLD_S * 1000u;
    TEST_ASSERT_EQUAL(WXB_ACT_NONE, wxBtnStep(s, WXB_EV_TICK, 1000 + hold - 1));
    TEST_ASSERT_TRUE(s.shown);
    TEST_ASSERT_EQUAL(WXB_ACT_CLOSE, wxBtnStep(s, WXB_EV_TICK, 1000 + hold));
    TEST_ASSERT_FALSE(s.shown);
}
static void test_millis_wrap(void)
{
    WxBtnState s;
    const uint32_t hold = (uint32_t)WX_BTN_HOLD_S * 1000u;
    uint32_t t0 = 0xFFFFFFFFu - 5000u;
    wxBtnStep(s, WXB_EV_PRESS, t0);
    TEST_ASSERT_EQUAL(WXB_ACT_NONE, wxBtnStep(s, WXB_EV_TICK, t0 + 6000u)); // wrapped
    TEST_ASSERT_EQUAL(WXB_ACT_NONE, wxBtnStep(s, WXB_EV_TICK, t0 + hold - 1u));
    TEST_ASSERT_EQUAL(WXB_ACT_CLOSE, wxBtnStep(s, WXB_EV_TICK, t0 + hold));
}
static void test_press_after_timeout_tick_reopens(void)
{
    WxBtnState s;
    const uint32_t hold = (uint32_t)WX_BTN_HOLD_S * 1000u;
    wxBtnStep(s, WXB_EV_PRESS, 1000);
    TEST_ASSERT_EQUAL(WXB_ACT_CLOSE, wxBtnStep(s, WXB_EV_TICK, 1000 + hold));
    // page is already closed: a press now opens, it does not close
    TEST_ASSERT_EQUAL(WXB_ACT_OPEN, wxBtnStep(s, WXB_EV_PRESS, 1000 + hold + 10));
    TEST_ASSERT_TRUE(s.shown);
}
static void test_press_while_shown_past_timeout_closes_once(void)
{
    // press arrives after the hold elapsed but before any tick: closes (no reopen)
    WxBtnState s;
    const uint32_t hold = (uint32_t)WX_BTN_HOLD_S * 1000u;
    wxBtnStep(s, WXB_EV_PRESS, 1000);
    TEST_ASSERT_EQUAL(WXB_ACT_CLOSE, wxBtnStep(s, WXB_EV_PRESS, 1000 + hold + 500));
    TEST_ASSERT_FALSE(s.shown);
}

// Advisor A1: the analog code drives ANALOG_PIN when the stored pin is <= 0 or >= 99
// (initAnalogPin), so the gate must see GPIO 0 on the E290 even though pinBoardEffective()
// reports -1 for a board default of 0.
void test_analog_pin_in_use(void)
{
    TEST_ASSERT_EQUAL_INT(0, wxAnalogPinInUse(0, 0));     // E290 unset: board default GPIO 0
    TEST_ASSERT_EQUAL_INT(0, wxAnalogPinInUse(-1, 0));
    TEST_ASSERT_EQUAL_INT(0, wxAnalogPinInUse(99, 0));
    TEST_ASSERT_EQUAL_INT(7, wxAnalogPinInUse(7, 0));
    TEST_ASSERT_EQUAL_INT(98, wxAnalogPinInUse(98, 0));
    TEST_ASSERT_EQUAL_INT(-1, wxAnalogPinInUse(0, -1));   // board without ANALOG_PIN
    WxBtnGateIn in;
    in.boardHasFeature = true; in.analogCheckOn = true; in.buttonPin = 21;
    in.analogPin = wxAnalogPinInUse(0, 0);
    TEST_ASSERT_EQUAL_INT(WXB_PIN_CLASH, wxBtnGate(in));
}

// WXPAGE-01 W2: the glue sits behind the E290 guard; no host seam reaches it, so pin the wiring in the sources.
static bool has(const std::string &s, const char *n) { return s.find(n) != std::string::npos; }

void test_glue_wiring_pinned()
{
    const std::string ob = repo_slurp("src/onebutton_functions.cpp");
    TEST_ASSERT_TRUE(has(ob, "#include \"wx_btn_page.h\""));
    TEST_ASSERT_TRUE(has(ob, "wxBtnGate(g)"));
    TEST_ASSERT_TRUE(has(ob, "wxBtnGateText(gate)"));
    TEST_ASSERT_TRUE(has(ob, "wxBtnStep(wxBtnState, WXB_EV_PRESS"));
    TEST_ASSERT_TRUE(has(ob, "wxBtnStep(wxBtnState, WXB_EV_TICK"));
    TEST_ASSERT_TRUE(has(ob, "wxAnalogPinInUse(meshcom_settings.node_analog_pin, ANALOG_PIN)"));
    TEST_ASSERT_TRUE(has(ob, "pinBoardInUse(PIN_FN_BUTTON)"));
    TEST_ASSERT_TRUE(has(ob, "sendDisplayWX();"));
    // the E290 glue lives behind the board guard; the alarm-clearing click comes first
    const size_t g = ob.find("#if defined(BOARD_E290)\n// WXPAGE-01");
    TEST_ASSERT_TRUE(g != std::string::npos);
    TEST_ASSERT_TRUE(ob.find("wxBtnGate(g)") > g);
    const size_t c = ob.find("static void wxBtnClick()");
    TEST_ASSERT_TRUE(c != std::string::npos);
    TEST_ASSERT_TRUE(ob.find("beepAlarmClear()", c) < ob.find("wxBtnGateNow(bAnalogCheck)", c));
    TEST_ASSERT_TRUE(has(repo_slurp("src/onebutton_functions.h"), "wxBtnPageTick"));
    const std::string m = repo_slurp("src/esp32/esp32_main.cpp");
    const size_t t = m.find("wxBtnPageTick();");
    TEST_ASSERT_TRUE(t != std::string::npos);
    // the call sits inside an open BOARD_E290 block: slice from that #if to the call holds no #endif
    const size_t i = m.rfind("#if defined(BOARD_E290)", t);
    TEST_ASSERT_TRUE(i != std::string::npos);
    TEST_ASSERT_TRUE(m.substr(i, t - i).find("#endif") == std::string::npos);
    // F6 hook: sendDisplayText() tells the page, inside the E290 guard
    const std::string lf = repo_slurp("src/loop_functions.cpp");
    TEST_ASSERT_TRUE(has(repo_slurp("src/onebutton_functions.h"), "void wxBtnForeignDraw();"));
    // A3c advisor: exactly two hooks (pong and text), each inside its own E290 guard; the text hook after bSetDisplay=true
    const size_t h = lf.find("wxBtnForeignDraw();");
    TEST_ASSERT_TRUE(h != std::string::npos);
    const size_t h2 = lf.find("wxBtnForeignDraw();", h + 1);
    TEST_ASSERT_TRUE_MESSAGE(h2 != std::string::npos, "F6: the text hook in sendDisplayText() is missing");
    TEST_ASSERT_TRUE(lf.find("wxBtnForeignDraw();", h2 + 1) == std::string::npos);
    for (size_t at : {h, h2})
    {
        const size_t hi = lf.rfind("#if defined(BOARD_E290)", at);
        TEST_ASSERT_TRUE(hi != std::string::npos && lf.substr(hi, at - hi).find("#endif") == std::string::npos);
    }
    const size_t sd = lf.rfind("bSetDisplay=true;", h2);
    TEST_ASSERT_TRUE_MESSAGE(sd != std::string::npos && sd > h && h2 - sd < 80, "F6: the text hook must follow bSetDisplay=true");
    TEST_ASSERT_TRUE(has(ob, "wxBtnStep(wxBtnState, WXB_EV_FOREIGN"));
}

// Advisor A3b: the stock E290 (ANALOG_PIN 0, stored analog pin 99 = board default) with the analog
// check off must arm the BOOT page; the boot gate follows the stored --analog check, never a forced "on".
void test_stock_e290_boot_gate_is_open()
{
    WxBtnGateIn g;
    g.boardHasFeature = true;
    g.analogCheckOn = false;
    g.analogPin = wxAnalogPinInUse(99, 0);
    TEST_ASSERT_EQUAL_INT(0, g.analogPin);
    TEST_ASSERT_EQUAL_INT(WXB_OK, wxBtnGate(g));
    std::string ob = repo_slurp("src/onebutton_functions.cpp");
    size_t a = ob.find("static void wxBtnInit()");
    TEST_ASSERT_TRUE(a != std::string::npos);
    std::string init = ob.substr(a, ob.find("\n}\n", a) - a);
    TEST_ASSERT_TRUE_MESSAGE(init.find("wxBtnGateNow(bAnalogCheck)") != std::string::npos, "boot gate must read bAnalogCheck");
    TEST_ASSERT_TRUE_MESSAGE(init.find("wxBtnGateNow(true)") == std::string::npos, "boot gate must not force the analog check on");
}

// F6: PressLong() asked for a board macro no variant defines (BOARD_HELTEC_V2) and had no Stick V3 branch.
// PressLong() builds on no native env, so compare its --deepsleep branches with the setup page hint.
static void boardMacros(const std::string &line, std::set<std::string> &out)
{
    for (size_t at = line.find("defined("); at != std::string::npos; at = line.find("defined(", at + 1))
        out.insert(line.substr(at + 8, line.find(')', at) - at - 8));
}

static std::set<std::string> pressLongSleepBoards()
{
    const std::string ob = repo_slurp("src/onebutton_functions.cpp");
    const size_t a = ob.find("void PressLong()\n{");
    TEST_ASSERT_TRUE(a != std::string::npos);
    std::istringstream body(ob.substr(a, ob.find("\n}\n", a) - a));
    std::vector<std::set<std::string>> open;   // one entry per open #if: the macros of its current branch
    std::set<std::string> boards;
    for (std::string line; std::getline(body, line);)
    {
        const std::string t = line.substr(std::min(line.find_first_not_of(" \t"), line.size()));
        if (t.rfind("#if", 0) == 0) { open.push_back({}); boardMacros(t, open.back()); }
        else if (t.rfind("#el", 0) == 0) { open.back().clear(); boardMacros(t, open.back()); }
        else if (t.rfind("#endif", 0) == 0) open.pop_back();
        else if (t.rfind("//", 0) != 0 && has(t, "\"--deepsleep\""))
        {
            TEST_ASSERT_FALSE(open.empty());
            boards.insert(open.back().begin(), open.back().end());
        }
    }
    return boards;
}

void test_long_press_sleep_boards_match_hint()
{
    const std::string web = repo_slurp("src/web_functions/web_page_setup.cpp");
    const size_t h = web.find("const char *btnLong = \"deep sleep");
    TEST_ASSERT_TRUE(h != std::string::npos);
    const size_t i = web.rfind("#if ", h);
    std::set<std::string> hint;
    boardMacros(web.substr(i, web.find('\n', i) - i), hint);

    std::set<std::string> code = pressLongSleepBoards();
    // the golden file lists the effective build macros of every variant env ("<env> NAME=value")
    const std::string variants = repo_slurp("test/golden/native/variant-macros-effective.txt");
    for (const auto *set : {&code, &hint})
        for (const std::string &m : *set)
            TEST_ASSERT_TRUE_MESSAGE(has(variants, (" " + m + "=").c_str()) || has(variants, (" " + m + "\n").c_str()),
                                     (m + " is defined by no variant").c_str());
    for (const std::string &m : code)
        TEST_ASSERT_TRUE_MESSAGE(hint.count(m), (m + " sleeps on long press, setup hint says otherwise").c_str());
    for (const std::string &m : hint)
        TEST_ASSERT_TRUE_MESSAGE(code.count(m), (m + " hint says deep sleep, PressLong() does not").c_str());
    TEST_ASSERT_TRUE_MESSAGE(code.count("BOARD_HELTEC"), "Heltec V2 must deep sleep on long press");
    TEST_ASSERT_TRUE_MESSAGE(code.count("BOARD_STICK_V3"), "Wireless Stick V3 must deep sleep on long press");
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_gate_ok_defaults);
    RUN_TEST(test_gate_no_feature);
    RUN_TEST(test_gate_analog_on_pin0_refused);
    RUN_TEST(test_gate_analog_on_other_pin_ok);
    RUN_TEST(test_gate_analog_off_pin0_ok);
    RUN_TEST(test_gate_other_function_on_pin0);
    RUN_TEST(test_gate_display_off);
    RUN_TEST(test_gate_reason_text);
    RUN_TEST(test_gate_precedence);
    RUN_TEST(test_foreign_draw_releases_page);
    RUN_TEST(test_foreign_draw_idle_is_noop);
    RUN_TEST(test_press_opens_second_closes);
    RUN_TEST(test_tick_idle_none);
    RUN_TEST(test_timeout_exact);
    RUN_TEST(test_millis_wrap);
    RUN_TEST(test_press_after_timeout_tick_reopens);
    RUN_TEST(test_press_while_shown_past_timeout_closes_once);
    RUN_TEST(test_analog_pin_in_use);
    RUN_TEST(test_glue_wiring_pinned);
    RUN_TEST(test_stock_e290_boot_gate_is_open);
    RUN_TEST(test_long_press_sleep_boards_match_hint);
    return UNITY_END();
}
