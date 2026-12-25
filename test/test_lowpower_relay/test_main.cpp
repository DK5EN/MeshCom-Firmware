// --lowpower: src/esp32/lowpower_relay.h -- sleep decision (every blocking condition blocks, the idle state sleeps),
// button wake, awake window, one-shot boot hold, sleep budget (nearest job, cap, millis wrap), the timed-job list;
// src/lowpower_profile.h/.cpp -- the runtime switch and the CPU clock cap; source pins on the loops and the glue.
#define BOARD_HELTEC_V3 1   // MC_LP_SUPPORTED and MC_LP_LIGHT_SLEEP (the ESP32 glue .cpp is not compiled here)
#include <string>
#include <cstring>
#include <unity.h>
#include "esp32/lowpower_relay.h"
#include "lowpower_profile.cpp"   // platform-neutral, no Arduino includes
#include "../support/repo_file.h"
#include "../support/command_source.h"

s_meshcom_settings meshcom_settings;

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
static void test_dio1_high_blocks(void)       { LpState s = idle(); s.rxPinHigh = true;        TEST_ASSERT_FALSE(lpCanSleep(s)); }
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

// Each of the other ways to lose data or a way in blocks the sleep, with its own name and, except for the button,
// a plain reason for the hint.
static void test_peripheral_blockers(void)
{
    struct { bool LpState::*field; LpBlocker why; const char *plain; } cases[] = {
        { &LpState::ethernetOn,   LP_B_ETHERNET, "Ethernet in use" },
        { &LpState::gpsOn,        LP_B_GPS,      "GPS on" },
        { &LpState::windOn,       LP_B_WIND,     "wind sensor" },
        { &LpState::softSerialOn, LP_B_SOFTSER,  "soft serial" },
        { &LpState::beeping,      LP_B_BEEPER,   "beeper" },
        { &LpState::buttonDown,   LP_B_BUTTON,   "" },
    };
    for (auto &c : cases)
    {
        LpState s = idle();
        s.*c.field = true;
        TEST_ASSERT_FALSE_MESSAGE(lpCanSleep(s), lpBlockerName(c.why));
        TEST_ASSERT_EQUAL(c.why, lpFirstBlocker(s));
        TEST_ASSERT_TRUE(lpBlockerName(c.why)[0] != 0);
        TEST_ASSERT_TRUE(lpBlockerMachine(c.why)[0] != 0);
        TEST_ASSERT_EQUAL_STRING(c.plain, lpPlainName(lpPlainGroup(c.why)));
    }
}

// After the button was seen low the node stays awake until the click is decoded.
static void test_button_hold(void)
{
    LpState s = idle();
    s.buttonSeen = true;
    s.lastButtonMs = s.nowMs - (LP_BUTTON_HOLD_MS - 1u);
    TEST_ASSERT_FALSE(lpCanSleep(s));
    s.lastButtonMs = s.nowMs - LP_BUTTON_HOLD_MS;
    TEST_ASSERT_TRUE(lpCanSleep(s));
    s.buttonSeen = false;
    s.lastButtonMs = s.nowMs;
    TEST_ASSERT_TRUE(lpCanSleep(s));
    TEST_ASSERT_TRUE(LP_BUTTON_HOLD_MS >= 800u);   // OneButton: 400 ms click time, 800 ms long press
}

static void test_button_wake_decision(void)
{
    TEST_ASSERT_TRUE(lpButtonWakeArm(true, true, 0, 14));
    TEST_ASSERT_FALSE(lpButtonWakeArm(false, true, 0, 14));   // --button off
    TEST_ASSERT_FALSE(lpButtonWakeArm(true, false, 99, 14));  // no usable pin
    TEST_ASSERT_FALSE(lpButtonWakeArm(true, true, 14, 14));   // never on the radio pin
    TEST_ASSERT_TRUE(lpButtonWoke(true, true, true, false));
    TEST_ASSERT_TRUE(lpButtonWoke(true, true, false, false));   // released again, the radio did not wake
    TEST_ASSERT_TRUE(lpButtonWoke(true, false, true, false));   // pressed as the timer ran out
    TEST_ASSERT_FALSE(lpButtonWoke(true, true, false, true));   // radio wake
    TEST_ASSERT_TRUE(lpButtonWoke(true, true, true, true));     // both at once
    TEST_ASSERT_FALSE(lpButtonWoke(true, false, false, false)); // timer
    TEST_ASSERT_FALSE(lpButtonWoke(false, true, true, false));  // not armed
}

static void test_no_awake_window_without_bluetooth(void)
{
    LpState s = idle();
    s.haveSlept = true;
    s.lastWakeMs = s.nowMs;
    TEST_ASSERT_FALSE(lpCanSleep(s));
    s.bleOff = true;
    TEST_ASSERT_TRUE(lpCanSleep(s));
}

// With Bluetooth stopped there is nothing to advertise: the state must say so.
static void test_bluetooth_state_is_read_from_the_stack(void)
{
    const std::string c = repo_slurp("src/esp32/lowpower_relay.cpp");
    TEST_ASSERT_TRUE_MESSAGE(c.find("s.bleOff = !bleRadioRunning();") != std::string::npos, "bleOff is not the real Bluetooth state");
}

// The stored setting decides, at once: no latch, no reboot.
static void test_switch_at_runtime(void)
{
    meshcom_settings.node_lowpower = false;
    TEST_ASSERT_FALSE(lowpowerActive());
    meshcom_settings.node_lowpower = true;
    TEST_ASSERT_TRUE(lowpowerActive());
    lowpowerSetKeptReason("why");
    TEST_ASSERT_EQUAL_STRING("why", lowpowerKeptReason());
    meshcom_settings.node_lowpower = false;
    TEST_ASSERT_FALSE(lowpowerActive());
    TEST_ASSERT_EQUAL_STRING("", lowpowerKeptReason());   // no stale hint while off
}

static void test_cpu_cap_and_restore(void)
{
    LpCpu c = {};
    TEST_ASSERT_EQUAL_UINT32(0u, lpCpuStep(c, 240u, false, false, false, false));    // off: clock untouched
    TEST_ASSERT_EQUAL_UINT32(LP_CPU_MHZ, lpCpuStep(c, 240u, true, false, false, false));
    TEST_ASSERT_EQUAL_UINT32(0u, lpCpuStep(c, 80u, true, false, false, false));      // once
    TEST_ASSERT_EQUAL_UINT32(240u, lpCpuStep(c, 80u, false, false, false, false));   // off: the clock found at boot
    TEST_ASSERT_EQUAL_UINT32(0u, lpCpuStep(c, 240u, false, false, false, false));
    TEST_ASSERT_EQUAL_UINT32(LP_CPU_MHZ, lpCpuStep(c, 240u, true, false, false, false));
    LpCpu boot = {};                                                          // already on at boot
    TEST_ASSERT_EQUAL_UINT32(LP_CPU_MHZ, lpCpuStep(boot, 160u, true, false, false, false));
    TEST_ASSERT_EQUAL_UINT32(160u, lpCpuStep(boot, 80u, false, false, false, false));
}

static void test_cpu_cap_lifted_for_update(void)
{
    LpCpu c = {};
    TEST_ASSERT_EQUAL_UINT32(LP_CPU_MHZ, lpCpuStep(c, 240u, true, false, false, false));
    TEST_ASSERT_EQUAL_UINT32(240u, lpCpuStep(c, 80u, true, true, false, false));
    TEST_ASSERT_EQUAL_UINT32(0u, lpCpuStep(c, 240u, true, true, false, false));
    TEST_ASSERT_EQUAL_UINT32(LP_CPU_MHZ, lpCpuStep(c, 240u, true, false, false, false));
}

static void test_cpu_clock_fixed_board(void)
{
    LpCpu c = {};
    TEST_ASSERT_EQUAL_UINT32(0u, lpCpuStep(c, 160u, true, false, true, false));
    TEST_ASSERT_EQUAL_UINT32(0u, lpCpuStep(c, 160u, false, false, true, false));
}

// Item 4: the timed-job list that bounds the sleep (formerly an inline array in the glue).
// Classic ESP32: 240 MHz and 80/160 MHz come from different PLLs, a change between them must not happen under a radio.
static void test_two_plls_booted_capped(void)
{
    LpCpu c = {};
    TEST_ASSERT_EQUAL_UINT32(80u, lpCpuStep(c, 240u, true, false, false, true));     // boot call, no radio yet
    TEST_ASSERT_EQUAL_UINT32(160u, lpCpuStep(c, 80u, true, true, false, true));      // update runs
    TEST_ASSERT_EQUAL_UINT32(0u, lpCpuStep(c, 160u, true, true, false, true));
    TEST_ASSERT_EQUAL_UINT32(80u, lpCpuStep(c, 160u, true, false, false, true));
    TEST_ASSERT_EQUAL_UINT32(160u, lpCpuStep(c, 80u, false, false, false, true));    // --lowpower off
    TEST_ASSERT_EQUAL_UINT32(80u, lpCpuStep(c, 160u, true, false, false, true));     // and on again
}

static void test_two_plls_booted_full_clock(void)
{
    LpCpu c = {};
    TEST_ASSERT_EQUAL_UINT32(0u, lpCpuStep(c, 240u, false, false, false, true));     // boot, off
    TEST_ASSERT_EQUAL_UINT32(0u, lpCpuStep(c, 240u, true, false, false, true));      // on: keeps 240 until the restart
    TEST_ASSERT_EQUAL_UINT32(0u, lpCpuStep(c, 240u, true, true, false, true));
    TEST_ASSERT_EQUAL_UINT32(0u, lpCpuStep(c, 240u, false, false, false, true));
    LpCpu slow = {};                                                                 // a board that boots at 160
    TEST_ASSERT_EQUAL_UINT32(0u, lpCpuStep(slow, 160u, false, false, false, true));
    TEST_ASSERT_EQUAL_UINT32(80u, lpCpuStep(slow, 160u, true, false, false, true));
    TEST_ASSERT_EQUAL_UINT32(160u, lpCpuStep(slow, 80u, false, false, false, true));
}

// Every sequence of on/off and update states after either boot: no value crosses the PLLs.
static void test_two_plls_never_cross_after_boot(void)
{
    for (unsigned bootOn = 0; bootOn < 2; bootOn++)
        for (unsigned seq = 0; seq < 4096u; seq++)     // six passes, two bits each
        {
            LpCpu c = {};
            uint32_t cur = 240u;
            const uint32_t first = lpCpuStep(c, cur, bootOn != 0, false, false, true);
            if (first) cur = first;
            const bool fast = cur > 160u;
            for (unsigned i = 0; i < 6; i++)
            {
                const unsigned in = (seq >> (2 * i)) & 3u;
                const uint32_t mhz = lpCpuStep(c, cur, (in & 1u) != 0, (in & 2u) != 0, false, true);
                if (mhz) cur = mhz;
                TEST_ASSERT_TRUE_MESSAGE((cur > 160u) == fast, "crossed the PLLs at runtime");
            }
        }
}

static void test_cpu_answer(void)
{
    TEST_ASSERT_EQUAL_STRING("CPU capped at 80 MHz after a restart", lpCpuAnswer(true, false, true, 240u));
    TEST_ASSERT_EQUAL_STRING("CPU capped at 80 MHz", lpCpuAnswer(true, false, true, 160u));
    TEST_ASSERT_EQUAL_STRING("CPU capped at 80 MHz", lpCpuAnswer(true, false, true, 80u));
    TEST_ASSERT_EQUAL_STRING("CPU at 160 MHz, full clock after a restart", lpCpuAnswer(false, false, true, 80u));
    TEST_ASSERT_EQUAL_STRING("CPU clock restored", lpCpuAnswer(false, false, true, 240u));
    TEST_ASSERT_EQUAL_STRING("CPU capped at 80 MHz", lpCpuAnswer(true, false, false, 0u));
    TEST_ASSERT_EQUAL_STRING("CPU clock restored", lpCpuAnswer(false, false, false, 0u));
    TEST_ASSERT_EQUAL_STRING("CPU stays at 160 MHz on the T-Deck", lpCpuAnswer(true, true, false, 0u));
    TEST_ASSERT_EQUAL_STRING("on after a restart", lpStatus(true, false, true, 240u));
    TEST_ASSERT_EQUAL_STRING("on", lpStatus(true, false, true, 80u));
    TEST_ASSERT_EQUAL_STRING("on", lpStatus(true, false, false, 0u));
    TEST_ASSERT_EQUAL_STRING("off", lpStatus(false, false, true, 240u));
    const std::string c = repo_slurp("src/commands/cmd_system.cpp");
    TEST_ASSERT_TRUE(c.find("lpCpuAnswer(on, MC_LP_CPU_FIXED, MC_LP_TWO_PLLS, lowpowerCpuMhz())") != std::string::npos);
    TEST_ASSERT_TRUE(c.find("[LPR];lowpower;%d;note;%s, %s") != std::string::npos);
}

#ifndef OLD_CODE
// The wait after a rejected sleep must not read as running when none was rejected, at any uptime.
static void test_reject_hold(void)
{
    const uint32_t day = 86400000u;
    bool armed = false;
    TEST_ASSERT_FALSE(lpRejectHold(armed, 0, 1u));
    TEST_ASSERT_FALSE(lpRejectHold(armed, 0, 25u * day));
    armed = true;
    TEST_ASSERT_TRUE(lpRejectHold(armed, 5000u, 5000u));
    TEST_ASSERT_TRUE(lpRejectHold(armed, 5000u, 5999u));
    TEST_ASSERT_FALSE(lpRejectHold(armed, 5000u, 6000u));
    TEST_ASSERT_FALSE(armed);                                  // cleared on expiry
    TEST_ASSERT_FALSE(lpRejectHold(armed, 5000u, 5000u + 25u * day));
    armed = true;                                              // across the millis() wrap
    TEST_ASSERT_TRUE(lpRejectHold(armed, 0xFFFFFF00u, 0x00000100u));
    TEST_ASSERT_FALSE(lpRejectHold(armed, 0xFFFFFF00u, 0x000002E8u));
    const std::string c = repo_slurp("src/esp32/lowpower_relay.cpp");
    TEST_ASSERT_TRUE(c.find("if (lpRejectHold(s_rejectHold, s_rejectedAt, now))") != std::string::npos);
    TEST_ASSERT_TRUE(c.find("s_rejectHold = true;\n        s_rejectedAt = t1;") != std::string::npos);
}
#endif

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

// --lowpower is the CPU clock and light sleep only: the glue and the loops leave the other switches and the position
// interval alone.
static void test_pin_nothing_else_is_switched(void)
{
    const char *glue[] = { "src/esp32/lowpower_relay.cpp", "src/lowpower_profile.cpp", "src/lowpower_profile.h" };
    const char *writes[] = { "WiFi.mode(", "WiFi.disconnect(", "bWEBSERVER =", "bGATEWAY =", "bEXTUDP =", "bAPPLINK =",
                             "bDisplayOff =", "bDisplayIsOff =", "displaySleep(", "OledPowerSave(", "bGPSON =",
                             "gpsDetected =", "GPS_Deactivate(", "posinfo_interval =", "save_settings(" };
    for (const char *f : glue)
    {
        const std::string c = repo_slurp(f);
        for (const char *w : writes)
            TEST_ASSERT_TRUE_MESSAGE(at(c, w) == std::string::npos, (std::string(f) + ": " + w).c_str());
    }
    const std::string b = repo_slurp("src/loop_beacons.cpp");
    TEST_ASSERT_TRUE(at(b, "lowpower") == std::string::npos);
    const std::string m = repo_slurp("src/esp32/esp32_main.cpp");
    TEST_ASSERT_TRUE(at(m, "lowpowerActive() ? 0 :") == std::string::npos);
    TEST_ASSERT_TRUE(at(m, "why=low_power") == std::string::npos);
    const std::string n = repo_slurp("src/nrf52/nrf52_main.cpp");
    TEST_ASSERT_TRUE(at(n, "lowpower") == std::string::npos);
}

// The clock is set from the loop task, before any radio starts and on every pass, lifted for an update job; the
// sleep hook runs behind it.
static void test_pin_loop_hooks(void)
{
    const std::string m = repo_slurp("src/esp32/esp32_main.cpp");
    const size_t fn = at(m, "static void lowpowerCpuReconcile(void)\n{");
    TEST_ASSERT_TRUE(fn != std::string::npos);
    const std::string body = m.substr(fn, at(m, "\n}\n", fn) - fn);
    TEST_ASSERT_TRUE(at(body, "s_auShedMask != 0 || st.state == FWS_BUSY") != std::string::npos);
    TEST_ASSERT_TRUE(at(body, "lpCpuStep(") != std::string::npos);
    TEST_ASSERT_TRUE(at(body, "setCpuFrequencyMhz(mhz);") != std::string::npos);
    const size_t boot = at(m, "lowpowerCpuReconcile();   //");
    const size_t settings = at(m, "    settingsToFlags();");
    const size_t ble = at(m, "bleStackStart(bleAdvNow);");
    const size_t net = at(m, "    if(wifiServiceWanted())\n");
    TEST_ASSERT_TRUE(boot != std::string::npos && net != std::string::npos && boot < net);
    TEST_ASSERT_TRUE(settings != std::string::npos && ble != std::string::npos);
    TEST_ASSERT_TRUE_MESSAGE(settings < boot && boot < ble, "boot clock cap after the Bluetooth start");
    TEST_ASSERT_TRUE(at(body, "MC_LP_CPU_FIXED, MC_LP_TWO_PLLS);") != std::string::npos);
    const size_t tick = at(m, "    lowpowerCpuReconcile();\n#if MC_LP_LIGHT_SLEEP\n    lowpowerRelayLoopTail();");
    TEST_ASSERT_TRUE(tick != std::string::npos);
}

// The glue reads the real state for every blocker and arms the button only through the decision above.
static void test_pin_glue_state_and_button(void)
{
    const std::string c = repo_slurp("src/esp32/lowpower_relay.cpp");
    const char *reads[] = { "s.wifiOn = WiFi.getMode() != WIFI_OFF;", "s.gpsOn = bGPSON && gpsDetected;",
                            "s.windOn = bWINDON && windActive();", "s.softSerialOn = bSOFTSERON;",
                            "s.ethernetOn = meshcom_settings.node_netmode == 1;", "s.buttonDown = btnDown;",
                            "if (!lowpowerActive())", "lpButtonWakeArm(bButtonCheck," };
    for (const char *r : reads)
        TEST_ASSERT_TRUE_MESSAGE(at(c, r) != std::string::npos, r);
    const size_t sl = at(c, "= esp_light_sleep_start();");
    const size_t arm = at(c, "gpio_wakeup_enable(btnPin, GPIO_INTR_LOW_LEVEL)");
    const size_t off = at(c, "gpio_wakeup_disable(btnPin)", sl);
    const size_t isr = at(c, "gpio_intr_enable(rxPin)", sl);
    TEST_ASSERT_TRUE(arm != std::string::npos && arm < sl);
    TEST_ASSERT_TRUE(off != std::string::npos && off < isr);
}

// Item 4 pin: the DIO1 re-arm order of the sleep. Wake source on with the ISR off, then after the sleep: every
// wake source off, level wake off, edge type back, latched status cleared, ISR on, then the lost-edge recovery.
static void test_pin_dio1_rearm_order(void)
{
    const std::string c = repo_slurp("src/esp32/lowpower_relay.cpp");
    TEST_ASSERT_TRUE(at(c, "#if MC_LP_LIGHT_SLEEP") != std::string::npos);
    TEST_ASSERT_TRUE(at(c, "#if MC_LP_LIGHT_SLEEP") < at(c, "#include <Arduino.h>"));   // whole file inside the guard
    const size_t off  = at(c, "gpio_intr_disable(rxPin)");
    const size_t wake = at(c, "gpio_wakeup_enable(rxPin, GPIO_INTR_HIGH_LEVEL)");
    const size_t sl   = at(c, "= esp_light_sleep_start();");
    const size_t dis  = at(c, "esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL)", sl);
    const size_t wdis = at(c, "gpio_wakeup_disable(rxPin)", sl);
    const size_t edge = at(c, "gpio_set_intr_type(rxPin, GPIO_INTR_POSEDGE)", sl);
    const size_t clr  = at(c, "REG_WRITE(clr.high ? GPIO_STATUS1_W1TC_REG : GPIO_STATUS_W1TC_REG, clr.mask)", sl);
    const size_t en   = at(c, "gpio_intr_enable(rxPin)", sl);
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


// ---- light sleep on more boards: one sleep path, the board differences are values ------------------------------------
// lowpower_board.h names pins of variants/<env>/configuration.h; the stand-ins below carry the numbers of those files.
#define LORA_DIO0 26
#define LORA_DIO1 14
#define PIN_LORA_DIO_1 14
#define PIN_LORA_NSS 8
#define PIN_LORA_NRST 12
#define E22_DIO1 6
#define E22_NSS 10
#define E22_NRST 17
#define E22_RXEN 4
#define E22_TXEN 5
#define RF95_NSS 8
#define LORA_RESET 12
#define LORA_CS 18
#define LORA_RST 23
#define LORA_NSS 18

struct BoardPins { int rxIrq; int held[4]; };

#include "esp32/lowpower_board.h"   // Heltec V3 (BOARD_HELTEC_V3 above), Wireless Stick V3
static const BoardPins kHeltec = { LP_RADIO_RX_IRQ_PIN, { LP_RADIO_HELD_PINS } };
#define BOARD_WIRELESS_PAPER 1
#include "esp32/lowpower_board.h"
static const BoardPins kPaper = { LP_RADIO_RX_IRQ_PIN, { LP_RADIO_HELD_PINS } };
#undef BOARD_WIRELESS_PAPER
#define BOARD_E22_S3 1
#include "esp32/lowpower_board.h"
static const BoardPins kE22 = { LP_RADIO_RX_IRQ_PIN, { LP_RADIO_HELD_PINS } };
#undef BOARD_E22_S3
#define SX127X 1
#include "esp32/lowpower_board.h"   // T-LoRa V2.1, T-Beam
static const BoardPins kSx127x = { LP_RADIO_RX_IRQ_PIN, { LP_RADIO_HELD_PINS } };
#undef SX127X
#undef LORA_DIO1
#define LORA_DIO1 33
#undef LORA_RESET
#define LORA_RESET 23
#define BOARD_SX1262 1
#include "esp32/lowpower_board.h"
static const BoardPins kTbeam1262 = { LP_RADIO_RX_IRQ_PIN, { LP_RADIO_HELD_PINS } };
#undef BOARD_SX1262
#define BOARD_SX1268 1
#include "esp32/lowpower_board.h"
static const BoardPins kTbeam1268 = { LP_RADIO_RX_IRQ_PIN, { LP_RADIO_HELD_PINS } };
#undef BOARD_SX1268

static void expectPins(const BoardPins &b, int irq, int a, int c, int d, int e, const char *name)
{
    TEST_ASSERT_EQUAL_INT_MESSAGE(irq, b.rxIrq, name);
    const int held[4] = { a, c, d, e };
    TEST_ASSERT_EQUAL_INT_ARRAY_MESSAGE(held, b.held, 4, name);
}

static void test_board_pins(void)
{
    expectPins(kHeltec,    14,  8, 12, 0, 0, "Heltec V3 / Stick V3");
    expectPins(kPaper,     14,  8, 12, 0, 0, "Wireless Paper");
    expectPins(kE22,        6, 10, 17, 4, 5, "E22 S3: RXEN and TXEN keep their level");
    expectPins(kSx127x,    26, 18, 23, 0, 0, "SX127x reports receive done on DIO0");
    expectPins(kTbeam1262, 33, 18, 23, 0, 0, "T-Beam SX1262");
    expectPins(kTbeam1268, 33, 18, 23, 0, 0, "T-Beam SX1268");
}

static void test_boards_with_light_sleep(void)
{
    const std::string p = repo_slurp("src/lowpower_profile.h");
    const size_t from = p.find("#if defined(BOARD_HELTEC_V3)");
    const size_t to = p.find("#define MC_LP_LIGHT_SLEEP 1");
    TEST_ASSERT_TRUE(from != std::string::npos && to != std::string::npos && from < to);
    const std::string list = p.substr(from, to - from);
    for (const char *b : { "BOARD_STICK_V3", "BOARD_WIRELESS_PAPER", "BOARD_E22_S3", "BOARD_TLORA_OLV216", "BOARD_TBEAM",
                           "BOARD_SX1262", "BOARD_SX1268" })
        TEST_ASSERT_TRUE_MESSAGE(list.find(std::string("defined(") + b + ")") != std::string::npos, b);
    // exactly these eight: a board with its console on the chip's own USB loses it in a light sleep
    size_t n = 0;
    for (size_t at = list.find("defined("); at != std::string::npos; at = list.find("defined(", at + 1))
        n++;
    TEST_ASSERT_EQUAL_UINT32(8u, n);
}

static void test_classic_boards_ask_the_bluetooth_controller(void)
{
    const std::string c = repo_slurp("src/esp32/lowpower_relay.cpp");
    TEST_ASSERT_TRUE_MESSAGE(c.find("#if defined(CONFIG_IDF_TARGET_ESP32)\n    // the controller itself") != std::string::npos,
                             "a classic ESP32 sleeps while Bluetooth runs");
    TEST_ASSERT_TRUE(at(c, "s.btControllerOn = esp_bt_controller_get_status() == ESP_BT_CONTROLLER_STATUS_ENABLED;") !=
                     std::string::npos);
}

// GPIO33 (T-Beam SX126x) has its interrupt status in the second register.
static void test_status_register_of_the_pin(void)
{
    TEST_ASSERT_FALSE(lpIntrClear(14).high);
    TEST_ASSERT_EQUAL_HEX32(1u << 14, lpIntrClear(14).mask);
    TEST_ASSERT_FALSE(lpIntrClear(31).high);
    TEST_ASSERT_TRUE(lpIntrClear(32).high);
    TEST_ASSERT_TRUE(lpIntrClear(33).high);
    TEST_ASSERT_EQUAL_HEX32(1u << 1, lpIntrClear(33).mask);
}

// Classic ESP32: the Bluetooth controller does not survive a light sleep.
static void test_bluetooth_controller_blocks(void)
{
    LpState s = idle();
    s.btControllerOn = true;
    TEST_ASSERT_EQUAL(LP_B_BLUETOOTH, lpFirstBlocker(s));
    TEST_ASSERT_EQUAL_STRING("bluetooth_on", lpBlockerMachine(LP_B_BLUETOOTH));
    TEST_ASSERT_EQUAL_STRING("Bluetooth on (--ble off)", lpPlainName(lpPlainGroup(LP_B_BLUETOOTH)));
}

static void test_pin_glue_board_values(void)
{
    const std::string c = repo_slurp("src/esp32/lowpower_relay.cpp");
    for (const char *r : { "#include \"lowpower_board.h\"", "lpIntrClear(LP_RADIO_RX_IRQ_PIN)", "gpio_sleep_sel_dis((gpio_num_t)",
                           "s.btControllerOn = esp_bt_controller_get_status() == ESP_BT_CONTROLLER_STATUS_ENABLED;",
                           "s.rxPinHigh = digitalRead(LP_RADIO_RX_IRQ_PIN) == HIGH;" })
        TEST_ASSERT_TRUE_MESSAGE(c.find(r) != std::string::npos, r);
    TEST_ASSERT_TRUE_MESSAGE(c.find("LORA_DIO1") == std::string::npos, "a board pin is wired into the shared sleep path");
}


// ---- power hint: blocker attribution, accounting, share formatting ----
static void test_first_blocker_priority(void)
{
    LpState s = idle();
    TEST_ASSERT_EQUAL(LP_B_NONE, lpFirstBlocker(s));
    s.phoneConnected = true;
    TEST_ASSERT_EQUAL(LP_B_PHONE, lpFirstBlocker(s));
    s.txRingBusy = true;   // higher priority than the phone
    TEST_ASSERT_EQUAL(LP_B_TX_QUEUE, lpFirstBlocker(s));
    s.rxReading = true;
    TEST_ASSERT_EQUAL(LP_B_RADIO_RECEIVING, lpFirstBlocker(s));
    s.txActive = true;
    TEST_ASSERT_EQUAL(LP_B_RADIO_SENDING, lpFirstBlocker(s));
    s.radioUp = false;
    TEST_ASSERT_EQUAL(LP_B_RADIO_OFF, lpFirstBlocker(s));
}

static void test_first_blocker_matches_can_sleep(void)
{
    LpState s = idle();
    s.wifiOn = true;               TEST_ASSERT_EQUAL(LP_B_WIFI, lpFirstBlocker(s));  s = idle();
    s.rxFlagPending = true;        TEST_ASSERT_EQUAL(LP_B_PACKET_WAITING, lpFirstBlocker(s));  s = idle();
    s.csmaGatePending = true;      TEST_ASSERT_EQUAL(LP_B_CSMA_WAIT, lpFirstBlocker(s));  s = idle();
    s.nowMs = 1000;                TEST_ASSERT_EQUAL(LP_B_BOOT_HOLD, lpFirstBlocker(s));  s = idle();
    s.consoleSeen = true; s.lastConsoleMs = s.nowMs - 10;
                                   TEST_ASSERT_EQUAL(LP_B_CONSOLE_HOLD, lpFirstBlocker(s));
    // every single blocker: lpCanSleep false <=> a named reason
    bool LpState::*f[] = { &LpState::txActive, &LpState::txIrqArmed, &LpState::txDonePending, &LpState::rxIrqDisarmed,
                           &LpState::rxFlagPending, &LpState::rxReading, &LpState::rxParked, &LpState::packetMidAir,
                           &LpState::rxPinHigh, &LpState::txRingBusy, &LpState::csmaGatePending, &LpState::serialInput,
                           &LpState::phoneConnected, &LpState::wifiOn };
    for (auto m : f)
    {
        LpState t = idle();
        t.*m = true;
        TEST_ASSERT_FALSE(lpCanSleep(t));
        TEST_ASSERT_TRUE(lpFirstBlocker(t) != LP_B_NONE);
        TEST_ASSERT_TRUE(lpBlockerName(lpFirstBlocker(t))[0] != 0);
    }
    TEST_ASSERT_EQUAL_STRING("phone connected", lpBlockerName(LP_B_PHONE));
    TEST_ASSERT_EQUAL_STRING("", lpBlockerName(LP_B_NONE));
}

static void test_acct_attribution_and_wrap(void)
{
    LpAcct a;
    lpAcctInit(a, 0xFFFFFF00u);
    lpAcctNote(a, 0xFFFFFF00u, LP_B_PHONE);
    lpAcctNote(a, 0xFFFFFF80u, LP_B_TX_QUEUE);   // 128 ms to the phone
    lpAcctNote(a, 0x00000040u, LP_B_NONE);       // across the wrap: 0xC0 = 192 ms to the TX queue
    lpAcctNote(a, 0x00000240u, LP_B_PHONE);      // not blocked: nothing added
    lpAcctNote(a, 0x00000250u, LP_B_PHONE);      // 16 ms
    TEST_ASSERT_EQUAL_UINT32(144u, a.ms[LP_B_PHONE]);
    TEST_ASSERT_EQUAL_UINT32(192u, a.ms[LP_B_TX_QUEUE]);
    lpAcctSlept(a, 500);
    TEST_ASSERT_EQUAL_UINT32(500u, a.sleptMs);
}

static void test_shares_format(void)
{
    uint32_t ms[LP_B_COUNT] = {};
    char out[120];
    ms[LP_B_RADIO_RECEIVING] = 90; ms[LP_B_PHONE] = 720; ms[LP_B_WIFI] = 49;   // 49/1000 < 5 %
    TEST_ASSERT_TRUE(lpFormatShares(ms, 1000, out, sizeof(out)) > 0);
    TEST_ASSERT_EQUAL_STRING("phone connected 72 %, radio traffic 9 %", out);
    ms[LP_B_WIFI] = 50;   // exactly 5 % counts, comes last
    lpFormatShares(ms, 1000, out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("phone connected 72 %, radio traffic 9 %, WiFi on 5 %", out);
    char mc[120];
    lpFormatSharesEx(ms, 1000, mc, sizeof(mc), true);
    TEST_ASSERT_EQUAL_STRING("phone_connected;72;radio_receiving;9;wifi_on;5", mc);
    uint32_t low[LP_B_COUNT] = {};
    low[LP_B_PHONE] = 40;
    TEST_ASSERT_EQUAL_UINT32(0u, lpFormatShares(low, 1000, out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("", out);
    TEST_ASSERT_EQUAL_UINT32(0u, lpFormatShares(ms, 0, out, sizeof(out)));
    // truncation: always terminated, whole reasons only (test_truncation_whole_reasons)
    char small[24];
    lpFormatShares(ms, 1000, small, sizeof(small));
    TEST_ASSERT_EQUAL_STRING("phone connected 72 %", small);
    TEST_ASSERT_EQUAL_UINT32(0u, lpFormatShares(ms, 1000, small, 0));
}

static void test_kept_text_and_period(void)
{
    LpAcct a;
    lpAcctInit(a, 0xFFFFF000u);
    TEST_ASSERT_FALSE(lpAcctPeriodDue(a, 0xFFFFF000u + LP_KEPT_PERIOD_MS - 1u));
    const uint32_t end = 0xFFFFF000u + (uint32_t)LP_KEPT_PERIOD_MS;   // wraps
    TEST_ASSERT_TRUE(lpAcctPeriodDue(a, end));
    a.ms[LP_B_PHONE] = 648000; a.ms[LP_B_RADIO_RECEIVING] = 81000; a.sleptMs = 549000;
    char out[160];
    lpFormatKept(a, (uint32_t)LP_KEPT_PERIOD_MS, 0, out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("Light sleep held off by phone connected 72 %, radio traffic 9 % (last 15 min, asleep 61 %). "
                             "These keep the node awake and draw battery.", out);
    lpAcctReset(a, end);   // roll-over clears everything
    TEST_ASSERT_EQUAL_UINT32(0u, a.ms[LP_B_PHONE]);
    TEST_ASSERT_EQUAL_UINT32(0u, a.sleptMs);
    TEST_ASSERT_FALSE(lpAcctPeriodDue(a, end + 1u));
    lpFormatKept(a, (uint32_t)LP_KEPT_PERIOD_MS, 0, out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("", out);   // nothing qualifies: empty
}

// MC5-APP-01: a frame of types 16 to 31 waits in its own queue, not in the TX ring; without this a light sleep starts with it waiting
static void test_pin_sleep_gate_sees_the_mc5_queue(void)
{
    const std::string c = repo_slurp("src/esp32/lowpower_relay.cpp");
    const size_t f = at(c, "s.txRingBusy = txRingDepth() > 0");
    TEST_ASSERT_TRUE(f != std::string::npos);
    const size_t e = c.find(';', f);
    TEST_ASSERT_TRUE(e != std::string::npos);
    const std::string stmt = c.substr(f, e - f);
    TEST_ASSERT_TRUE(stmt.find("#if MC5_RADIO") != std::string::npos);
    TEST_ASSERT_TRUE(stmt.find("|| mc5AppWants()") != std::string::npos);
}

static void test_pin_kept_hint_glue(void)
{
    const std::string c = repo_slurp("src/esp32/lowpower_relay.cpp");
    TEST_ASSERT_TRUE(at(c, "lpComposeHint(phone, bt, wifi, s_prev,") != std::string::npos);   // full sentence, printed as is
    TEST_ASSERT_TRUE(at(c, "lowpowerSetKeptReason(s_keptText)") != std::string::npos);    // "" when nothing qualifies
    TEST_ASSERT_TRUE(at(c, "sys.low_power what=kept text=") != std::string::npos);
    TEST_ASSERT_TRUE(at(c, "Light sleep is off in this build") != std::string::npos);
    const std::string cmd = command_source();
    TEST_ASSERT_TRUE_MESSAGE(at(cmd, "\"Low power hint: the ") == std::string::npos, "hints are full sentences, no prefix");
}

// ---- power hint rework (wave 3b): plain words, normal operation is not a blocker, live actionable hints ----
static void test_plain_hint_hides_normal_operation(void)
{
    LpAcct a;
    lpAcctInit(a, 0);
    a.ms[LP_B_AWAKE_WINDOW] = 180000; a.ms[LP_B_BOOT_HOLD] = 270000; a.ms[LP_B_NEXT_JOB] = 90000; a.sleptMs = 300000;
    char out[200];
    lpFormatKept(a, (uint32_t)LP_KEPT_PERIOD_MS, 0, out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("", out);   // a fully idle node: no hint
    char mc[160];
    lpFormatSharesEx(a.ms, (uint32_t)LP_KEPT_PERIOD_MS, mc, sizeof(mc), true);
    TEST_ASSERT_TRUE(strstr(mc, "boot_hold;30") != NULL);        // the machine line keeps every reason
    TEST_ASSERT_TRUE(strstr(mc, "awake_window;20") != NULL);
    TEST_ASSERT_TRUE(strstr(mc, "next_job_due;10") != NULL);
    a.ms[LP_B_PHONE] = 450000;
    lpFormatKept(a, (uint32_t)LP_KEPT_PERIOD_MS, 0, out, sizeof(out));
    TEST_ASSERT_TRUE(strstr(out, "phone connected 50 %") != NULL);
    TEST_ASSERT_TRUE(strstr(out, "awake window") == NULL);
    TEST_ASSERT_TRUE(strstr(out, "boot hold") == NULL);
    TEST_ASSERT_TRUE(strstr(out, "next job") == NULL);
}

static void test_plain_groups(void)
{
    uint32_t ms[LP_B_COUNT] = {};
    char out[160];
    // none of the radio states reaches 5 % alone (9000 ms of 900000 = 1 %... use 4 % each), together 16 %
    ms[LP_B_RADIO_RECEIVING] = 36000; ms[LP_B_RADIO_SENDING] = 36000; ms[LP_B_PACKET_WAITING] = 36000;
    ms[LP_B_TX_QUEUE] = 36000;
    ms[LP_B_CONSOLE_INPUT] = 27000; ms[LP_B_CONSOLE_HOLD] = 27000;   // 3 % + 3 % = 6 % console activity
    lpFormatShares(ms, 900000, out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("radio traffic 16 %, console activity 6 %", out);
    uint32_t r[LP_B_COUNT] = {};
    r[LP_B_SLEEP_REFUSED] = 90000;
    lpFormatShares(r, 900000, out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("the chip refused light sleep (please report) 10 %", out);
    // the machine form keeps the detailed snake_case names
    uint32_t m[LP_B_COUNT] = {};
    m[LP_B_RADIO_SENDING] = 45000; m[LP_B_PACKET_WAITING] = 45000; m[LP_B_RADIO_RECEIVING] = 45000; m[LP_B_CONSOLE_HOLD] = 45000;
    lpFormatSharesEx(m, 900000, out, sizeof(out), true);
    TEST_ASSERT_EQUAL_STRING("radio_sending;5;packet_waiting;5;radio_receiving;5;console_activity;5", out);
}

static void test_truncation_whole_reasons(void)
{
    uint32_t ms[LP_B_COUNT] = {};
    ms[LP_B_PHONE] = 720; ms[LP_B_WIFI] = 90;
    char out[64];
    lpFormatShares(ms, 1000, out, 24);   // "phone connected 72 %" = 20 chars, ", WiFi on 9 %" does not fit
    TEST_ASSERT_EQUAL_STRING("phone connected 72 %", out);
    lpFormatShares(ms, 1000, out, 21);
    TEST_ASSERT_EQUAL_STRING("phone connected 72 %", out);
    lpFormatShares(ms, 1000, out, 20);   // not even the first one fits whole: nothing, never half a name
    TEST_ASSERT_EQUAL_STRING("", out);
    lpFormatSharesEx(ms, 1000, out, 22, true);   // "phone_connected;72" + ";wifi_on;9"
    TEST_ASSERT_EQUAL_STRING("phone_connected;72", out);
    lpFormatSharesEx(ms, 1000, out, 18, true);
    TEST_ASSERT_EQUAL_STRING("", out);
    // the "(last 15 min, asleep N %)" tail survives a small buffer: the shares are trimmed to whole reasons instead
    LpAcct a;
    lpAcctInit(a, 0);
    a.ms[LP_B_PHONE] = 450000; a.ms[LP_B_WIFI] = 100000; a.ms[LP_B_CONSOLE_HOLD] = 90000; a.sleptMs = 200000;
    char full[240], small[240];
    lpFormatKept(a, (uint32_t)LP_KEPT_PERIOD_MS, 0, full, sizeof(full));
    TEST_ASSERT_TRUE(strstr(full, "phone connected 50 %, WiFi on 11 %, console activity 10 % (last 15 min, asleep 22 %)") != NULL);
    const size_t fl = strlen(full);
    lpFormatKept(a, (uint32_t)LP_KEPT_PERIOD_MS, 0, small, fl - 5);   // 5 bytes short: the last reason drops out whole
    TEST_ASSERT_TRUE(strstr(small, "phone connected 50 %, WiFi on 11 % (last 15 min, asleep 22 %)") != NULL);
    TEST_ASSERT_TRUE(strstr(small, "console") == NULL);
}

static void test_reset_carries_segment(void)
{
    LpAcct a;
    lpAcctInit(a, 0);
    lpAcctNote(a, 0, LP_B_PHONE);
    lpAcctNote(a, 200, LP_B_PHONE);    // roll-over: the glue closes the segment, then resets
    TEST_ASSERT_EQUAL_UINT32(200u, a.ms[LP_B_PHONE]);
    lpAcctReset(a, 200);
    TEST_ASSERT_EQUAL_UINT32(0u, a.ms[LP_B_PHONE]);
    lpAcctNote(a, 300, LP_B_NONE);     // the loop pass that straddles the roll-over is not lost
    TEST_ASSERT_EQUAL_UINT32(100u, a.ms[LP_B_PHONE]);
}

// Host model of the glue order in lowpowerRelayLoopTail(): blocked pass -> note(reason); sleep pass -> note(NONE)
// BEFORE the sleep, slept ms, note(NONE) after it.
struct SimGlue
{
    LpAcct a;
    uint32_t t;
    bool mutant;   // the bug the order prevents: no note before the sleep
};
static void simBlocked(SimGlue &g, uint32_t dt, LpBlocker b) { g.t += dt; lpAcctNote(g.a, g.t, b); }
static void simSleep(SimGlue &g, uint32_t ms)
{
    if (!g.mutant)
        lpAcctNote(g.a, g.t, LP_B_NONE);
    g.t += ms;
    lpAcctSlept(g.a, ms);
    lpAcctNote(g.a, g.t, LP_B_NONE);
}
static uint32_t simSum(const SimGlue &g)
{
    uint32_t sum = g.a.sleptMs;
    for (size_t i = 0; i < (size_t)LP_B_COUNT; i++)
        sum += g.a.ms[i];
    return sum;
}
static void simRun(SimGlue &g)
{
    lpAcctInit(g.a, g.t);
    simBlocked(g, 10, LP_B_PHONE);            // phone held it off for a while
    for (int i = 0; i < 20; i++) simBlocked(g, 50, LP_B_PHONE);
    simBlocked(g, 10, LP_B_TX_QUEUE);
    for (int i = 0; i < 10; i++)
    {
        simSleep(g, 1000);
        for (int k = 0; k < 25; k++) simBlocked(g, 10, LP_B_AWAKE_WINDOW);
    }
}
static void test_sim_glue_shares_never_exceed_total(void)
{
    SimGlue g = {};
    g.t = 0xFFFFFF00u;   // across the millis() wrap
    simRun(g);
    const uint32_t total = (uint32_t)(g.t - g.a.periodStartMs);
    TEST_ASSERT_TRUE(simSum(g) <= total);
    TEST_ASSERT_EQUAL_UINT32(10000u, g.a.sleptMs);
    TEST_ASSERT_EQUAL_UINT32(1010u, g.a.ms[LP_B_PHONE]);        // 20 x 50 ms + the 10 ms into the TX queue note; no sleep time in it
    TEST_ASSERT_EQUAL_UINT32(0u, g.a.ms[LP_B_TX_QUEUE]);        // the sleep follows at once: its 1000 ms are not charged to the TX queue
    TEST_ASSERT_EQUAL_UINT32(2400u, g.a.ms[LP_B_AWAKE_WINDOW]); // 10 windows x 24 charged passes of 10 ms
    // the mutant (sleep charged to the previous blocker) busts 100 %: the check above has teeth
    SimGlue m = {};
    m.t = 0xFFFFFF00u;
    m.mutant = true;
    simRun(m);
    TEST_ASSERT_TRUE(simSum(m) > (uint32_t)(m.t - m.a.periodStartMs));
}

static void test_boundary_first_blocker_matches_can_sleep(void)
{
    LpState s = idle();
    s.nowMs = LP_BOOT_HOLD_MS - 1u;
    TEST_ASSERT_EQUAL(LP_B_BOOT_HOLD, lpFirstBlocker(s));  TEST_ASSERT_FALSE(lpCanSleep(s));
    s.nowMs = LP_BOOT_HOLD_MS;
    TEST_ASSERT_EQUAL(LP_B_NONE, lpFirstBlocker(s));       TEST_ASSERT_TRUE(lpCanSleep(s));
    s = idle();
    s.haveSlept = true; s.lastWakeMs = s.nowMs - (LP_AWAKE_WINDOW_MS - 1u);
    TEST_ASSERT_EQUAL(LP_B_AWAKE_WINDOW, lpFirstBlocker(s)); TEST_ASSERT_FALSE(lpCanSleep(s));
    s.lastWakeMs = s.nowMs - LP_AWAKE_WINDOW_MS;
    TEST_ASSERT_EQUAL(LP_B_NONE, lpFirstBlocker(s));       TEST_ASSERT_TRUE(lpCanSleep(s));
    s = idle();
    s.consoleSeen = true; s.lastConsoleMs = s.nowMs - (LP_CONSOLE_HOLD_MS - 1u);
    TEST_ASSERT_EQUAL(LP_B_CONSOLE_HOLD, lpFirstBlocker(s)); TEST_ASSERT_FALSE(lpCanSleep(s));
    s.lastConsoleMs = s.nowMs - LP_CONSOLE_HOLD_MS;
    TEST_ASSERT_EQUAL(LP_B_NONE, lpFirstBlocker(s));       TEST_ASSERT_TRUE(lpCanSleep(s));
    // after the one-shot boot hold latched, a wrapped millis() < LP_BOOT_HOLD_MS does not block
    s = idle();
    s.nowMs = 1000; s.bootHoldDone = true;
    TEST_ASSERT_EQUAL(LP_B_NONE, lpFirstBlocker(s));       TEST_ASSERT_TRUE(lpCanSleep(s));
}

static void test_live_hint(void)
{
    char out[200];
    lpFormatLive(false, false, false, out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("", out);
    lpFormatLive(true, false, false, out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("Light sleep is held off right now: phone connected. To let the node sleep: disconnect the app.", out);
    lpFormatLive(false, false, true, out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("Light sleep is held off right now: WiFi on. To let the node sleep: switch WiFi off.", out);
    lpFormatLive(true, false, true, out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("Light sleep is held off right now: phone connected, WiFi on. To let the node sleep: disconnect the app, switch WiFi off.", out);
    lpFormatLive(false, true, false, out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("Light sleep is held off right now: Bluetooth on. To let the node sleep: switch Bluetooth off (--ble off).", out);
    lpFormatLive(true, false, true, out, 30);   // always terminated, never overruns
    TEST_ASSERT_EQUAL_UINT32(29u, strlen(out));
}

static void test_compose_hint_and_age(void)
{
    LpAcct a;
    lpAcctInit(a, 0);
    a.ms[LP_B_RADIO_RECEIVING] = 108000; a.ms[LP_B_CONSOLE_HOLD] = 54000; a.sleptMs = 666000;
    char out[240];
    lpComposeHint(false, false, false, a, (uint32_t)LP_KEPT_PERIOD_MS, 0, out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("Light sleep held off by radio traffic 12 %, console activity 6 % (last 15 min, asleep 74 %). "
                             "These keep the node awake and draw battery.", out);
    lpComposeHint(false, false, false, a, (uint32_t)LP_KEPT_PERIOD_MS, 7, out, sizeof(out));
    TEST_ASSERT_TRUE(strstr(out, "(15 min up to 7 min ago, asleep 74 %)") != NULL);
    lpComposeHint(true, false, false, a, (uint32_t)LP_KEPT_PERIOD_MS, 7, out, sizeof(out));   // a live blocker wins, also with no period yet
    TEST_ASSERT_EQUAL_STRING("Light sleep is held off right now: phone connected. To let the node sleep: disconnect the app.", out);
    LpAcct none;
    lpAcctInit(none, 0);
    lpComposeHint(false, false, false, none, 0, 0, out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("", out);
    lpComposeHint(true, false, false, none, 0, 0, out, sizeof(out));   // first minutes after boot: live hint without any period
    TEST_ASSERT_TRUE(strstr(out, "right now: phone connected") != NULL);
}

static void test_pin_acct_glue_order(void)
{
    const std::string c = repo_slurp("src/esp32/lowpower_relay.cpp");
    const size_t pre   = at(c, "lpAcctNote(s_acct, now, LP_B_NONE);");
    const size_t sl    = at(c, "= esp_light_sleep_start();");
    const size_t slept = at(c, "lpAcctSlept(s_acct,", sl);
    const size_t post  = at(c, "lpAcctNote(s_acct, t1, LP_B_NONE);", slept);
    TEST_ASSERT_TRUE(pre != std::string::npos && sl != std::string::npos && slept != std::string::npos && post != std::string::npos);
    TEST_ASSERT_TRUE(pre < at(c, "esp32SleepConsoleDrain();") && pre < sl);   // the note comes before the sleep ...
    TEST_ASSERT_TRUE(sl < slept && slept < post);                             // ... slept ms, then the note after it
    // one roll-over mechanism: the acct period, no second stat timer; the segment is closed before the reset
    TEST_ASSERT_TRUE(at(c, "s_statTimer") == std::string::npos);
    const size_t due = at(c, "lpAcctPeriodDue(s_acct, now)");
    TEST_ASSERT_TRUE(due != std::string::npos && due < pre);
    TEST_ASSERT_TRUE(at(c, "lpAcctNote(s_acct, now, s_acct.lastBlocker)") != std::string::npos);
    TEST_ASSERT_TRUE(at(c, "lpAcctNote(s_acct, now, s_acct.lastBlocker)") < at(c, "lpAcctReset(s_acct, now)"));
}

static void test_putstr_clamps_position(void)
{
    char buf[8] = { 'x','x','x','x','x','x','x','x' };
    char guard = 'G';
    (void)guard;
    TEST_ASSERT_EQUAL_UINT32(7u, (uint32_t)lpPutStr(buf, sizeof(buf), 20, "abc"));   // position past cap is clamped
    TEST_ASSERT_EQUAL_CHAR(0, buf[7]);
    TEST_ASSERT_EQUAL_UINT32(0u, (uint32_t)lpPutStr(buf, 0, 0, "abc"));
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_peripheral_blockers);
    RUN_TEST(test_button_hold);
    RUN_TEST(test_button_wake_decision);
    RUN_TEST(test_no_awake_window_without_bluetooth);
    RUN_TEST(test_bluetooth_state_is_read_from_the_stack);
    RUN_TEST(test_switch_at_runtime);
    RUN_TEST(test_cpu_cap_and_restore);
    RUN_TEST(test_cpu_cap_lifted_for_update);
    RUN_TEST(test_cpu_clock_fixed_board);
    RUN_TEST(test_two_plls_booted_capped);
    RUN_TEST(test_two_plls_booted_full_clock);
    RUN_TEST(test_two_plls_never_cross_after_boot);
    RUN_TEST(test_cpu_answer);
#ifndef OLD_CODE
    RUN_TEST(test_reject_hold);
#endif
    RUN_TEST(test_pin_nothing_else_is_switched);
    RUN_TEST(test_pin_loop_hooks);
    RUN_TEST(test_pin_glue_state_and_button);
    RUN_TEST(test_putstr_clamps_position);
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
    RUN_TEST(test_build_due_jobs);
    RUN_TEST(test_build_due_wrap_and_budget);
    RUN_TEST(test_pin_dio1_rearm_order);
    RUN_TEST(test_board_pins);
    RUN_TEST(test_boards_with_light_sleep);
    RUN_TEST(test_classic_boards_ask_the_bluetooth_controller);
    RUN_TEST(test_status_register_of_the_pin);
    RUN_TEST(test_bluetooth_controller_blocks);
    RUN_TEST(test_pin_glue_board_values);
    RUN_TEST(test_pin_sleep_gate_sees_the_mc5_queue);
    RUN_TEST(test_first_blocker_priority);
    RUN_TEST(test_first_blocker_matches_can_sleep);
    RUN_TEST(test_acct_attribution_and_wrap);
    RUN_TEST(test_shares_format);
    RUN_TEST(test_kept_text_and_period);
    RUN_TEST(test_pin_kept_hint_glue);
    RUN_TEST(test_plain_hint_hides_normal_operation);
    RUN_TEST(test_plain_groups);
    RUN_TEST(test_truncation_whole_reasons);
    RUN_TEST(test_reset_carries_segment);
    RUN_TEST(test_sim_glue_shares_never_exceed_total);
    RUN_TEST(test_boundary_first_blocker_matches_can_sleep);
    RUN_TEST(test_live_hint);
    RUN_TEST(test_compose_hint_and_age);
    RUN_TEST(test_pin_acct_glue_order);
    return UNITY_END();
}
