// PWR-02: src/esp32/lowpower_relay.h -- sleep decision (every blocking condition blocks, the idle
// state sleeps), awake window, one-shot boot hold, sleep budget (nearest job, cap, millis wrap), the timed-job list;
// src/lowpower_profile.h/.cpp -- boot latch and the effective POS interval; source pins on the loops and the glue.
#define BOARD_HELTEC_V3 1   // MC_LP_SUPPORTED for the latch test below (the ESP32 glue .cpp is not compiled here)
#include <string>
#include <cstring>
#include <unity.h>
#include "esp32/lowpower_relay.h"
#include "lowpower_profile.cpp"   // boot latch (platform-neutral, no Arduino includes)
#include "../support/repo_file.h"

void setUp(void) {}
void tearDown(void) {}

// Idle relay: radio up in continuous RX, nothing pending, past the boot hold, no console activity.
static LpState idle(void)
{
    LpState s = {};
    s.nowMs = LP_BOOT_HOLD_MS + 10000u;
    s.radioUp = true;
    return s;
}

static void test_idle_sleeps(void)
{
    LpState s = idle();
    TEST_ASSERT_TRUE(lpCanSleep(s));
}

static void test_no_radio_blocks(void)        { LpState s = idle(); s.radioUp = false;        TEST_ASSERT_FALSE(lpCanSleep(s)); }
static void test_tx_active_blocks(void)       { LpState s = idle(); s.txActive = true;        TEST_ASSERT_FALSE(lpCanSleep(s)); }
static void test_tx_irq_armed_blocks(void)    { LpState s = idle(); s.txIrqArmed = true;      TEST_ASSERT_FALSE(lpCanSleep(s)); }
static void test_tx_done_pending_blocks(void) { LpState s = idle(); s.txDonePending = true;   TEST_ASSERT_FALSE(lpCanSleep(s)); }
static void test_rx_irq_disarmed_blocks(void) { LpState s = idle(); s.rxIrqDisarmed = true;   TEST_ASSERT_FALSE(lpCanSleep(s)); }
static void test_rx_flag_pending_blocks(void) { LpState s = idle(); s.rxFlagPending = true;   TEST_ASSERT_FALSE(lpCanSleep(s)); }
static void test_rx_reading_blocks(void)      { LpState s = idle(); s.rxReading = true;       TEST_ASSERT_FALSE(lpCanSleep(s)); }
static void test_rx_parked_blocks(void)       { LpState s = idle(); s.rxParked = true;        TEST_ASSERT_FALSE(lpCanSleep(s)); }
static void test_packet_mid_air_blocks(void)  { LpState s = idle(); s.packetMidAir = true;    TEST_ASSERT_FALSE(lpCanSleep(s)); }
static void test_dio1_high_blocks(void)       { LpState s = idle(); s.dio1High = true;        TEST_ASSERT_FALSE(lpCanSleep(s)); }
static void test_tx_ring_busy_blocks(void)    { LpState s = idle(); s.txRingBusy = true;      TEST_ASSERT_FALSE(lpCanSleep(s)); }
static void test_csma_gate_blocks(void)       { LpState s = idle(); s.csmaGatePending = true; TEST_ASSERT_FALSE(lpCanSleep(s)); }
static void test_serial_input_blocks(void)    { LpState s = idle(); s.serialInput = true;     TEST_ASSERT_FALSE(lpCanSleep(s)); }
static void test_phone_blocks(void)           { LpState s = idle(); s.phoneConnected = true;  TEST_ASSERT_FALSE(lpCanSleep(s)); }

static void test_boot_hold(void)
{
    LpState s = idle();
    s.nowMs = LP_BOOT_HOLD_MS - 1u;
    TEST_ASSERT_FALSE(lpCanSleep(s));
    s.nowMs = LP_BOOT_HOLD_MS;
    TEST_ASSERT_TRUE(lpCanSleep(s));
}

static void test_console_hold(void)
{
    LpState s = idle();
    s.consoleSeen = true;
    s.lastConsoleMs = s.nowMs - (LP_CONSOLE_HOLD_MS - 1u);
    TEST_ASSERT_FALSE(lpCanSleep(s));
    s.lastConsoleMs = s.nowMs - LP_CONSOLE_HOLD_MS;
    TEST_ASSERT_TRUE(lpCanSleep(s));
    // stamp stale but never seen: no hold
    s.consoleSeen = false;
    s.lastConsoleMs = s.nowMs;
    TEST_ASSERT_TRUE(lpCanSleep(s));
}

// The boot hold is a one-shot (lpBootHoldDone): once millis() passed LP_BOOT_HOLD_MS it never re-arms, so the 49-day
// wrap (millis() back near 0) does not hold the node awake for another LP_BOOT_HOLD_MS.
static void test_boot_hold_one_shot(void)
{
    TEST_ASSERT_FALSE(lpBootHoldDone(false, LP_BOOT_HOLD_MS - 1u));
    TEST_ASSERT_TRUE(lpBootHoldDone(false, LP_BOOT_HOLD_MS));
    TEST_ASSERT_TRUE(lpBootHoldDone(true, 0x00000100u));   // after the wrap
    LpState s = idle();
    s.nowMs = 0x00000100u;
    s.bootHoldDone = true;
    TEST_ASSERT_TRUE(lpCanSleep(s));
    s.bootHoldDone = false;   // before the hold ended: still blocked
    TEST_ASSERT_FALSE(lpCanSleep(s));
}

// Item 3: WiFi came back at runtime (--gateway on, --webserver on): no light sleep with the STA link up.
static void test_wifi_on_blocks(void)         { LpState s = idle(); s.wifiOn = true;          TEST_ASSERT_FALSE(lpCanSleep(s)); }

// Item 2: BLE duty cycle. After a light sleep the node stays awake LP_AWAKE_WINDOW_MS (advertising, host timers).
static void test_awake_window_after_sleep(void)
{
    LpState s = idle();
    s.haveSlept = true;
    s.lastWakeMs = s.nowMs - (LP_AWAKE_WINDOW_MS - 1u);
    TEST_ASSERT_FALSE(lpCanSleep(s));
    s.lastWakeMs = s.nowMs - LP_AWAKE_WINDOW_MS;
    TEST_ASSERT_TRUE(lpCanSleep(s));
    s.haveSlept = false;      // no sleep yet: the window does not apply
    s.lastWakeMs = s.nowMs;
    TEST_ASSERT_TRUE(lpCanSleep(s));
}

static void test_awake_window_millis_wrap(void)
{
    LpState s = idle();
    s.nowMs = 0x00000040u;
    s.bootHoldDone = true;
    s.haveSlept = true;
    s.lastWakeMs = 0xFFFFFFF0u;   // 0x50 = 80 ms ago across the wrap
    TEST_ASSERT_FALSE(lpCanSleep(s));
}

// Item 2: duty-cycle constants (sleep <= 1000 ms, awake >= 200 ms), switchable to "no light sleep".
static void test_duty_cycle_constants(void)
{
    TEST_ASSERT_TRUE(LP_SLEEP_CAP_MS <= 1000u);
    TEST_ASSERT_TRUE(LP_AWAKE_WINDOW_MS >= 200u);
    TEST_ASSERT_EQUAL_INT(1, LP_LIGHT_SLEEP_ENABLED);
}

static void test_budget_cap_when_nothing_due(void)
{
    TEST_ASSERT_EQUAL_UINT32(LP_SLEEP_CAP_MS, lpSleepBudgetMs(5000u, nullptr, 0, LP_SLEEP_CAP_MS));
    const LpDue d[] = { { false, 5100u } };   // unarmed job does not count
    TEST_ASSERT_EQUAL_UINT32(LP_SLEEP_CAP_MS, lpSleepBudgetMs(5000u, d, 1, LP_SLEEP_CAP_MS));
}

static void test_budget_nearest_job(void)
{
    const LpDue d[] = { { true, 5900u }, { true, 5400u }, { true, 3600000u } };
    TEST_ASSERT_EQUAL_UINT32(400u, lpSleepBudgetMs(5000u, d, 3, LP_SLEEP_CAP_MS));
}

static void test_budget_cap_wins(void)
{
    const LpDue d[] = { { true, 5000u + 3600000u } };
    TEST_ASSERT_EQUAL_UINT32(LP_SLEEP_CAP_MS, lpSleepBudgetMs(5000u, d, 1, LP_SLEEP_CAP_MS));
}

static void test_budget_overdue_job_skipped(void)
{
    const LpDue d[] = { { true, 4000u }, { true, 5000u }, { true, 5300u } };   // past, now, ahead
    TEST_ASSERT_EQUAL_UINT32(300u, lpSleepBudgetMs(5000u, d, 3, LP_SLEEP_CAP_MS));
}

static void test_budget_too_short_is_zero(void)
{
    const LpDue d[] = { { true, 5000u + LP_MIN_SLEEP_MS - 1u } };
    TEST_ASSERT_EQUAL_UINT32(0u, lpSleepBudgetMs(5000u, d, 1, LP_SLEEP_CAP_MS));
    const LpDue e[] = { { true, 5000u + LP_MIN_SLEEP_MS } };
    TEST_ASSERT_EQUAL_UINT32(LP_MIN_SLEEP_MS, lpSleepBudgetMs(5000u, e, 1, LP_SLEEP_CAP_MS));
}

static void test_budget_millis_wrap(void)
{
    // now just before the 32-bit wrap, job just after it: 0x200 = 512 ms ahead
    const LpDue d[] = { { true, 0x00000100u } };
    TEST_ASSERT_EQUAL_UINT32(512u, lpSleepBudgetMs(0xFFFFFF00u, d, 1, LP_SLEEP_CAP_MS));
    // job just before the wrap while now is past it: overdue, skipped -> cap
    const LpDue e[] = { { true, 0xFFFFFF00u } };
    TEST_ASSERT_EQUAL_UINT32(LP_SLEEP_CAP_MS, lpSleepBudgetMs(0x00000100u, e, 1, LP_SLEEP_CAP_MS));
}

static void test_pos_interval(void)
{
    TEST_ASSERT_EQUAL_UINT32(3600u, lpPosIntervalS(0u));      // 0 = default
    TEST_ASSERT_EQUAL_UINT32(3600u, lpPosIntervalS(1800u));   // 30-min default raised
    TEST_ASSERT_EQUAL_UINT32(7200u, lpPosIntervalS(7200u));   // longer user value kept
}

// Item 1: the POS interval the loops use. Every writer of posinfo_interval (GPS block every 3 s with GPS off,
// --postime, GPS commands, web setup) may set a short value; the loops pass it through this before the due test.
static void test_effective_pos_interval(void)
{
    TEST_ASSERT_EQUAL_UINT32(3600u, lpEffectivePosIntervalS(true, 1800u));    // GPS block wrote node_postime / POSINFO_INTERVAL
    TEST_ASSERT_EQUAL_UINT32(3600u, lpEffectivePosIntervalS(true, 0u));
    TEST_ASSERT_EQUAL_UINT32(3600u, lpEffectivePosIntervalS(true, 20u));      // --postime 20
    TEST_ASSERT_EQUAL_UINT32(7200u, lpEffectivePosIntervalS(true, 7200u));
    TEST_ASSERT_EQUAL_UINT32(1800u, lpEffectivePosIntervalS(false, 1800u));   // profile off: untouched
    TEST_ASSERT_EQUAL_UINT32(0u,    lpEffectivePosIntervalS(false, 0u));
}

// The boot latch: supported board only, one-shot. (BOARD_HELTEC_V3 is defined above: MC_LP_SUPPORTED is 1.)
static void test_latch(void)
{
    TEST_ASSERT_EQUAL_INT(1, MC_LP_SUPPORTED);
    TEST_ASSERT_TRUE(lpProfileDecide(true, true));
    TEST_ASSERT_FALSE(lpProfileDecide(true, false));
    TEST_ASSERT_FALSE(lpProfileDecide(false, true));   // unsupported board: setting ignored
    TEST_ASSERT_FALSE(lowpowerActive());               // before the latch
    lowpowerLatch(true);
    TEST_ASSERT_TRUE(lowpowerActive());
    lowpowerLatch(false);                              // later calls (setting changed at runtime) do not unlatch
    TEST_ASSERT_TRUE(lowpowerActive());
}

// Item 4: the timed-job list that bounds the sleep (formerly an inline array in the glue).
static void test_build_due_jobs(void)
{
    LpJobs j = {};
    j.posTimerMs = 10000u;  j.posIntervalS = 3600u;
    j.heyTimerMs = 20000u;  j.heyIntervalMs = 1800000u;
    j.rxTimeoutStampMs = 0u; j.csmaTimeoutMs = 300u;
    LpDue d[LP_DUE_COUNT];
    TEST_ASSERT_EQUAL_UINT32(LP_DUE_COUNT, (uint32_t)lpBuildDue(j, d));
    TEST_ASSERT_TRUE(d[0].armed);
    TEST_ASSERT_EQUAL_UINT32(10000u + 3600u * 1000u, d[0].atMs);
    TEST_ASSERT_TRUE(d[1].armed);
    TEST_ASSERT_EQUAL_UINT32(20000u + 1800000u, d[1].atMs);
    TEST_ASSERT_FALSE(d[2].armed);                       // stamp 0: no CSMA / RX-restart timeout pending
    j.rxTimeoutStampMs = 50000u;
    lpBuildDue(j, d);
    TEST_ASSERT_TRUE(d[2].armed);
    TEST_ASSERT_EQUAL_UINT32(50300u, d[2].atMs);
}

static void test_build_due_wrap_and_budget(void)
{
    // POS due 2 s after "now" across the 32-bit wrap; HEY far away; CSMA timeout 400 ms ahead
    LpJobs j = {};
    j.posTimerMs = 0xFFFFFFFFu - 1000u; j.posIntervalS = 3u;   // due at timer + 3000 = 1999 (wrapped)
    j.heyTimerMs = 0xFFFFF000u;         j.heyIntervalMs = 1800000u;
    j.rxTimeoutStampMs = 0xFFFFFF00u;   j.csmaTimeoutMs = 0x200u;   // due at 0x100
    LpDue d[LP_DUE_COUNT];
    lpBuildDue(j, d);
    TEST_ASSERT_EQUAL_UINT32(1999u, d[0].atMs);
    const uint32_t now = 0xFFFFFF00u + 0x80u;   // 128 ms after the stamp, 384 ms before the CSMA job
    TEST_ASSERT_EQUAL_UINT32(0x100u + 0x100u - 0x80u, lpSleepBudgetMs(now, d, LP_DUE_COUNT, LP_SLEEP_CAP_MS));
    // only POS and HEY armed, both far away: the cap wins
    j.rxTimeoutStampMs = 0u;
    lpBuildDue(j, d);
    TEST_ASSERT_EQUAL_UINT32(LP_SLEEP_CAP_MS, lpSleepBudgetMs(now, d, LP_DUE_COUNT, LP_SLEEP_CAP_MS));
}

static size_t at(const std::string &hay, const char *needle, size_t from = 0)
{
    return hay.find(needle, from);
}

// Item 1 pin: both loops clamp posinfo_interval through lpEffectivePosIntervalS() right before posinfoDue(), so no
// writer of posinfo_interval can undo the hourly POS.
static void test_pin_pos_clamp_before_due(void)
{
    const char *files[] = { "src/esp32/esp32_main.cpp", "src/nrf52/nrf52_main.cpp" };
    for (const char *f : files)
    {
        const std::string c = repo_slurp(f);
        const size_t due = at(c, "if (posinfoDue(millis(), posinfo_timer, posinfo_interval,");
        TEST_ASSERT_TRUE_MESSAGE(due != std::string::npos, f);
        const size_t clamp = c.rfind("posinfo_interval = lpEffectivePosIntervalS(lowpowerActive(), posinfo_interval);", due);
        TEST_ASSERT_TRUE_MESSAGE(clamp != std::string::npos, f);
        TEST_ASSERT_TRUE_MESSAGE(due - clamp < 600, f);   // directly in front of the test, not somewhere earlier
    }
}

// Final advisor (must-fix): a hand-kept list of rail users missed the MCP23017. The rail decision now rests on an I2C
// scan taken while the rail is still on: any answering device keeps the rail on, and the node names what it found.
static void test_rail_cut_only_when_bus_empty(void)
{
    TEST_ASSERT_TRUE(lpRailCutAllowed(0));
    TEST_ASSERT_FALSE(lpRailCutAllowed(1));
    TEST_ASSERT_FALSE(lpRailCutAllowed(5));
}

static void test_i2c_names(void)
{
    TEST_ASSERT_NOT_NULL(strstr(lpI2cDeviceName(0x52), "RTC"));
    TEST_ASSERT_NOT_NULL(strstr(lpI2cDeviceName(0x3C), "OLED"));
    TEST_ASSERT_NOT_NULL(strstr(lpI2cDeviceName(0x20), "MCP23017"));
    TEST_ASSERT_NOT_NULL(strstr(lpI2cDeviceName(0x27), "MCP23017"));
    TEST_ASSERT_NOT_NULL(strstr(lpI2cDeviceName(0x76), "BME"));
    TEST_ASSERT_EQUAL_STRING("I2C device", lpI2cDeviceName(0x11));
}

static void test_found_list_format(void)
{
    const uint8_t a[] = { 0x52, 0x3C };
    char buf[64];
    lpFormatFound(a, 2, buf, sizeof(buf));
    TEST_ASSERT_EQUAL_STRING("RTC (0x52), OLED (0x3C)", buf);
    lpFormatFound(a, 0, buf, sizeof(buf));
    TEST_ASSERT_EQUAL_STRING("", buf);
    char small[12];
    lpFormatFound(a, 2, small, sizeof(small));   // truncates, always terminated
    TEST_ASSERT_TRUE(strlen(small) < sizeof(small));
}

static void test_pin_rail_cut_after_scan(void)
{
    const std::string c = repo_slurp("src/nrf52/lowpower_nrf52.cpp");
    const size_t scan = at(c, "Wire.endTransmission()");
    const size_t ask = at(c, "lpRailCutAllowed(");
    const size_t cut = at(c, "digitalWrite(WB_IO2, LOW);");
    TEST_ASSERT_TRUE_MESSAGE(scan != std::string::npos && ask != std::string::npos && cut != std::string::npos, "scan/gate/cut");
    TEST_ASSERT_TRUE_MESSAGE(scan < ask && ask < cut, "scan, then gate, then cut");
    TEST_ASSERT_TRUE_MESSAGE(at(c, "LpRailUsers") == std::string::npos, "hand-kept device list is gone");
    TEST_ASSERT_TRUE_MESSAGE(at(c, "lowpowerSetKeptReason(") != std::string::npos, "the reason reaches --lowpower/--info");
}

// RAK: the profile flags are set before setup() brings up Ethernet (the W5100S init is skipped by bGATEWAY/bWEBSERVER).
static void test_pin_rak_apply_before_eth_init(void)
{
    const std::string n = repo_slurp("src/nrf52/nrf52_main.cpp");
    const size_t apply = at(n, "lowpowerNrf52Apply();");
    const size_t eth = at(n, "neth.initethDHCP();");
    TEST_ASSERT_TRUE(apply != std::string::npos && eth != std::string::npos);
    TEST_ASSERT_TRUE_MESSAGE(apply < eth, "Apply must run before the Ethernet init");
}

// Build switch pins: no compile-time flag any more, the latch decides; the hooks and the WiFi boot gate use it.
static void test_pin_runtime_switch(void)
{
    const std::string h = repo_slurp("src/esp32/lowpower_relay.h");
    TEST_ASSERT_TRUE(at(h, "MC_LOWPOWER_RELAY") == std::string::npos);
    TEST_ASSERT_TRUE(at(h, "MC_LP_RELAY_ON") == std::string::npos);
    TEST_ASSERT_TRUE(at(h, "#error") == std::string::npos);
    const std::string m = repo_slurp("src/esp32/esp32_main.cpp");
    TEST_ASSERT_TRUE(at(m, "MC_LOWPOWER_RELAY") == std::string::npos);
    TEST_ASSERT_TRUE(at(m, "MC_LP_RELAY_ON") == std::string::npos);
    const size_t latch = at(m, "lowpowerLatch(meshcom_settings.node_lowpower);");
    // the original gate text stays (test_command_setters pins it); the profile branch sits in front of it
    const size_t gate = at(m, "if(wifiStartWanted(bGATEWAY, bEXTUDP, bWEBSERVER, bNETCONSOLE, meshcom_settings.node_autoupd");
    TEST_ASSERT_TRUE(latch != std::string::npos && gate != std::string::npos && latch < gate);   // latch before the WiFi boot gate
    const size_t lpGate = m.rfind("if(lowpowerActive())", gate);
    TEST_ASSERT_TRUE(lpGate != std::string::npos && lpGate > latch && gate - lpGate < 400);
    TEST_ASSERT_TRUE(at(m, "lowpowerRelaySetup();") != std::string::npos);
    TEST_ASSERT_TRUE(at(m, "lowpowerRelayLoopTail();") != std::string::npos);
    const std::string v = repo_slurp("variants/heltec_wifi_lora_32_V3/platformio.ini");
    TEST_ASSERT_TRUE(at(v, "MC_LOWPOWER_RELAY") == std::string::npos);
    TEST_ASSERT_TRUE(at(v, "_lowpower") == std::string::npos);
    const std::string n = repo_slurp("src/nrf52/nrf52_main.cpp");
    TEST_ASSERT_TRUE(at(n, "lowpowerLatch(meshcom_settings.node_lowpower);") != std::string::npos);
    TEST_ASSERT_TRUE(at(n, "lowpowerNrf52Apply();") != std::string::npos);
    TEST_ASSERT_TRUE(at(n, "lowpowerNrf52LoopTail();") != std::string::npos);
}

// Item 4 pin: the DIO1 re-arm order of the sleep. Wake source on with the ISR off, then after the sleep: every
// wake source off, level wake off, edge type back, latched status cleared, ISR on, then the lost-edge recovery.
static void test_pin_dio1_rearm_order(void)
{
    const std::string c = repo_slurp("src/esp32/lowpower_relay.cpp");
    TEST_ASSERT_TRUE(at(c, "#if defined(BOARD_HELTEC_V3)") != std::string::npos);
    TEST_ASSERT_TRUE(at(c, "#if defined(BOARD_HELTEC_V3)") < at(c, "#include <Arduino.h>"));   // whole file inside the guard
    const size_t off  = at(c, "gpio_intr_disable(dio1)");
    const size_t wake = at(c, "gpio_wakeup_enable(dio1, GPIO_INTR_HIGH_LEVEL)");
    const size_t sl   = at(c, "= esp_light_sleep_start();");
    const size_t dis  = at(c, "esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL)", sl);
    const size_t wdis = at(c, "gpio_wakeup_disable(dio1)", sl);
    const size_t edge = at(c, "gpio_set_intr_type(dio1, GPIO_INTR_POSEDGE)", sl);
    const size_t clr  = at(c, "GPIO.status_w1tc = (1UL << LORA_DIO1)", sl);
    const size_t en   = at(c, "gpio_intr_enable(dio1)", sl);
    const size_t rec  = at(c, "setFlagReceive();", sl);
    TEST_ASSERT_TRUE(off != std::string::npos && wake != std::string::npos && sl != std::string::npos);
    TEST_ASSERT_TRUE(dis != std::string::npos && wdis != std::string::npos && edge != std::string::npos);
    TEST_ASSERT_TRUE(clr != std::string::npos && en != std::string::npos && rec != std::string::npos);
    TEST_ASSERT_TRUE(off < wake && wake < sl);
    TEST_ASSERT_TRUE(sl < dis && dis < wdis && wdis < edge && edge < clr && clr < en && en < rec);
    // the sleep only runs behind both gates, the second one with the SPI read
    TEST_ASSERT_TRUE(at(c, "s.packetMidAir = lowpowerPacketMidAir();") < sl);
    // item 5: no wdt feed in the sleep path (esp32loop() feeds the task WDT at the top of every pass)
    TEST_ASSERT_TRUE(at(c, "esp_task_wdt_reset") == std::string::npos);
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_idle_sleeps);
    RUN_TEST(test_no_radio_blocks);
    RUN_TEST(test_tx_active_blocks);
    RUN_TEST(test_tx_irq_armed_blocks);
    RUN_TEST(test_tx_done_pending_blocks);
    RUN_TEST(test_rx_irq_disarmed_blocks);
    RUN_TEST(test_rx_flag_pending_blocks);
    RUN_TEST(test_rx_reading_blocks);
    RUN_TEST(test_rx_parked_blocks);
    RUN_TEST(test_packet_mid_air_blocks);
    RUN_TEST(test_dio1_high_blocks);
    RUN_TEST(test_tx_ring_busy_blocks);
    RUN_TEST(test_csma_gate_blocks);
    RUN_TEST(test_serial_input_blocks);
    RUN_TEST(test_phone_blocks);
    RUN_TEST(test_boot_hold);
    RUN_TEST(test_console_hold);
    RUN_TEST(test_boot_hold_one_shot);
    RUN_TEST(test_wifi_on_blocks);
    RUN_TEST(test_awake_window_after_sleep);
    RUN_TEST(test_awake_window_millis_wrap);
    RUN_TEST(test_duty_cycle_constants);
    RUN_TEST(test_budget_cap_when_nothing_due);
    RUN_TEST(test_budget_nearest_job);
    RUN_TEST(test_budget_cap_wins);
    RUN_TEST(test_budget_overdue_job_skipped);
    RUN_TEST(test_budget_too_short_is_zero);
    RUN_TEST(test_budget_millis_wrap);
    RUN_TEST(test_pos_interval);
    RUN_TEST(test_effective_pos_interval);
    RUN_TEST(test_latch);
    RUN_TEST(test_build_due_jobs);
    RUN_TEST(test_build_due_wrap_and_budget);
    RUN_TEST(test_pin_pos_clamp_before_due);
    RUN_TEST(test_pin_runtime_switch);
    RUN_TEST(test_pin_dio1_rearm_order);
    RUN_TEST(test_rail_cut_only_when_bus_empty);
    RUN_TEST(test_i2c_names);
    RUN_TEST(test_found_list_format);
    RUN_TEST(test_pin_rail_cut_after_scan);
    RUN_TEST(test_pin_rak_apply_before_eth_init);
    return UNITY_END();
}
