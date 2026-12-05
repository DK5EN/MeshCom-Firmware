// WXPAGE-01 W1: E290 BOOT-button weather page, pure gate and state machine.
#include <unity.h>
#include "wx_btn_page.h"
#include "../support/repo_file.h"
#include <string>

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
    TEST_ASSERT_NOT_NULL(wxBtnGateText(WXB_OK));
    TEST_ASSERT_NOT_NULL(wxBtnGateText(WXB_OFF_DISPLAY));
    TEST_ASSERT_NOT_NULL(wxBtnGateText(WXB_PIN_CLASH));
    TEST_ASSERT_NOT_NULL(wxBtnGateText(WXB_NO_BOARD));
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
    TEST_ASSERT_TRUE(m.rfind("#if defined(BOARD_E290)", t) > m.rfind("#endif", t));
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
    RUN_TEST(test_press_opens_second_closes);
    RUN_TEST(test_tick_idle_none);
    RUN_TEST(test_timeout_exact);
    RUN_TEST(test_millis_wrap);
    RUN_TEST(test_press_after_timeout_tick_reopens);
    RUN_TEST(test_press_while_shown_past_timeout_closes_once);
    RUN_TEST(test_analog_pin_in_use);
    RUN_TEST(test_glue_wiring_pinned);
    RUN_TEST(test_stock_e290_boot_gate_is_open);
    return UNITY_END();
}
