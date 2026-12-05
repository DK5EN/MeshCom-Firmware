// LIVE-HAZ-01 W8 follow-ups: LIVE-FU-01 start date only from a real clock source (helper cases + source pins),
// LIVE-FU-02 BLE frames only after the hello (source pins; phone_commands.cpp needs the Arduino stack).
//   pio test -e native_live_fu
#include <unity.h>

#include <string>

#include "clock_valid.h"
#include "repo_file.h"

void setUp(void) {}
void tearDown(void) {}

static bool has(const std::string &w, const char *n) { return w.find(n) != std::string::npos; }

// a phone-only node (no NTP/GPS/RTC) must still get a start date: the phone time path labels its source
static void test_phone_time_labels_source(void)
{
    const std::string s = repo_slurp("src/phone_commands.cpp");
    const size_t at = s.find("CLK_SRC(\"PHONE\");");
    TEST_ASSERT_TRUE(at != std::string::npos);
    const std::string w = s.substr(at, 300);
    TEST_ASSERT_TRUE(w.find("snprintf(cTimeSource, sizeof(cTimeSource), (char*)\"PHONE\");") != std::string::npos);
}

// ESP32 relabels the source "CPU" on every pass without NTP time: that must not overwrite a real source (phone,
// mesh {CET}), or a node without NTP and GPS never gets a start date (W8 advisor)
static void test_cpu_label_keeps_real_source(void)
{
    const std::string s = repo_slurp("src/esp32/esp32_main.cpp");
    TEST_ASSERT_TRUE(s.find("if(!mcClockSourceReal(cTimeSource))\n                snprintf(cTimeSource, sizeof(cTimeSource), (char*)\"CPU\");") != std::string::npos);
    const std::string cpu = "(char*)\"CPU\")";   // the only CPU write is the guarded one
    TEST_ASSERT_EQUAL_size_t(s.find(cpu), s.rfind(cpu));
}

// LIVE-FU-02: extudp sends no position JSON for a payload decodeAPRSPOS() rejects (sendExtern is socket code,
// not built natively; the decoder's rejection itself is behaviour-tested in test_decodeaprspos)
static void test_extudp_checks_position_decode(void)
{
    const std::string s = repo_slurp("src/extudp_functions.cpp");
    TEST_ASSERT_TRUE(s.find("if(decodeAPRSPOS(aprsmsg.msg_payload, aprspos) != 0x01)") != std::string::npos);
    TEST_ASSERT_TRUE(s.find("    decodeAPRSPOS(aprsmsg.msg_payload, aprspos);") == std::string::npos);
}

// LIVE-FU-02: the battery status getters of both e-paper ports return 0 instead of an uninitialised union
static void test_battery_status_checked(void)
{
    const char *files[] = {"src/t-deck-pro/ui_deckpro_port.cpp", "src/t5-epaper/ui_port.cpp"};
    for (const char *f : files)
    {
        const std::string s = repo_slurp(f);
        TEST_ASSERT_TRUE_MESSAGE(s.find("if(!bq27220.getBatteryStatus(&batt))\n        return 0;") != std::string::npos, f);
    }    // the shared driver's charge-finish getter (both taskbars, every 10 s) checks the read too
    const std::string h = repo_slurp("src/t-deck-pro/bq27220.h");
    const size_t at = h.find("bool getCharingFinish(void)");
    TEST_ASSERT_TRUE(at != std::string::npos);
    TEST_ASSERT_TRUE(h.substr(at, 200).find("if(!getBatteryStatus(&batt))") != std::string::npos);
}

// LIVE-FU-02 nits: nRF52 AppLink builds the connection info in one helper; no unused second-slot variable
static void test_nrf52_applink_nits(void)
{
    const std::string s = repo_slurp("src/nrf52/applink_nrf52.cpp");
    size_t n = 0;
    for (size_t p = s.find("AlConnInfo info;"); p != std::string::npos; p = s.find("AlConnInfo info;", p + 1))
        n++;
    TEST_ASSERT_EQUAL_size_t(1, n);
    TEST_ASSERT_TRUE(s.find("s_rxSlot") == std::string::npos);
    // the fw/hw scratch exists once, inside AlRxInfo
    size_t m = 0;
    for (size_t p = s.find("char fw[16];"); p != std::string::npos; p = s.find("char fw[16];", p + 1))
        m++;
    TEST_ASSERT_EQUAL_size_t(1, m);
}

static void test_source_real(void)
{
    const char *real[] = {"GPS", "NTP", "RTC", "PHONE", "CMD", "HAND", "CET", "{CET}", "SER"};
    for (size_t i = 0; i < sizeof(real) / sizeof(real[0]); i++)
        TEST_ASSERT_TRUE_MESSAGE(mcClockSourceReal(real[i]), real[i]);
}

static void test_source_not_real(void)
{
    const char *no[] = {"INIT", "CPU", "", "gps", "GPSX", "GP", "NTPX", "INIT ", "none"};
    for (size_t i = 0; i < sizeof(no) / sizeof(no[0]); i++)
        TEST_ASSERT_FALSE_MESSAGE(mcClockSourceReal(no[i]), no[i]);
    TEST_ASSERT_FALSE(mcClockSourceReal(nullptr));
}

static void test_start_date_pins(void)
{
    const std::string e = repo_slurp("src/esp32/esp32_main.cpp");
    const size_t a = e.find("// Starttime setzen");
    TEST_ASSERT_TRUE(a != std::string::npos);
    const std::string ew = e.substr(a, 400);
    TEST_ASSERT_TRUE(has(ew, "node_update[0] == 0x00 && mcClockSourceReal(cTimeSource)"));
    TEST_ASSERT_FALSE(has(ew, "memcmp(cTimeSource"));

    const std::string n = repo_slurp("src/nrf52/nrf52_main.cpp");
    const size_t b = n.find("// Starttime setzen");
    TEST_ASSERT_TRUE(b != std::string::npos);
    TEST_ASSERT_TRUE(has(n.substr(b, 400), "node_update[0] == 0x00 && mcClockSourceReal(cTimeSource)"));
}

static void test_ble_gate_pin(void)
{
    const std::string p = repo_slurp("src/phone_commands.cpp");
    const size_t g = p.find("src == PL_BLE && fr.cmd != PFC_HELLO && !(isPhoneReady == 1 && phoneLinkOwnedBy(&g_phoneLink, PL_BLE))");
    TEST_ASSERT_TRUE_MESSAGE(g != std::string::npos, "gate");
    const size_t sw = p.find("switch (fr.cmd)");
    TEST_ASSERT_TRUE(sw != std::string::npos);
    TEST_ASSERT_TRUE_MESSAGE(g < sw, "gate precedes the switch");
    TEST_ASSERT_TRUE(has(p.substr(g, 500), "return;"));
    TEST_ASSERT_TRUE(has(p.substr(g, 500), "[BLE] Frame dropped: no authenticated hello yet"));
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_source_real);
    RUN_TEST(test_source_not_real);
    RUN_TEST(test_start_date_pins);
    RUN_TEST(test_ble_gate_pin);
    RUN_TEST(test_phone_time_labels_source);
    RUN_TEST(test_cpu_label_keeps_real_source);
    RUN_TEST(test_extudp_checks_position_decode);
    RUN_TEST(test_battery_status_checked);
    RUN_TEST(test_nrf52_applink_nits);
    return UNITY_END();
}
