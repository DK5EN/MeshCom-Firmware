// Bluetooth on/off decisions: the window after a restart, a linked phone, and the guard against locking oneself out.
#include <unity.h>
#include "ble_policy.h"
#include "command_match.h"
#include "wifi_start_gate.h"
#include "repo_file.h"
#include <string>

void setUp(void) {}
void tearDown(void) {}

static const uint32_t AFTER = BLE_BOOT_WINDOW_MS + 1000u;

static void test_runs_five_minutes_after_every_restart_even_when_off(void)
{
    BleRun r = {};
    TEST_ASSERT_EQUAL_UINT32(300000u, BLE_BOOT_WINDOW_MS);
    TEST_ASSERT_TRUE(bleWanted(r, false, false, 0));
    TEST_ASSERT_TRUE(bleWanted(r, false, false, BLE_BOOT_WINDOW_MS - 1u));
    TEST_ASSERT_FALSE(bleWanted(r, false, false, BLE_BOOT_WINDOW_MS));
}

static void test_the_window_does_not_open_again_when_millis_wraps(void)
{
    BleRun r = {};
    TEST_ASSERT_FALSE(bleWanted(r, false, false, AFTER));
    TEST_ASSERT_FALSE(bleWanted(r, false, false, 10u));
    TEST_ASSERT_EQUAL_UINT32(0u, bleWindowLeftMs(r, 10u));
}

static void test_stored_on_latches_the_window_too(void)
{
    BleRun r = {};
    TEST_ASSERT_TRUE(bleWanted(r, true, false, AFTER));
    TEST_ASSERT_FALSE(bleWanted(r, false, false, 10u));
}

static void test_a_linked_phone_keeps_it_running(void)
{
    BleRun r = {};
    TEST_ASSERT_TRUE(bleWanted(r, false, true, AFTER));
    TEST_ASSERT_FALSE(bleWanted(r, false, false, AFTER));   // gone: stop, and no new one is invited
}

static void test_switch_off_waits_for_the_window(void)
{
    BleRun r = {};
    TEST_ASSERT_FALSE(bleSwitch(r, false, 60000u));
    TEST_ASSERT_EQUAL_UINT32(240000u, bleWindowLeftMs(r, 60000u));
    TEST_ASSERT_TRUE(bleWanted(r, false, false, 60000u));
    TEST_ASSERT_TRUE(bleWanted(r, false, true, AFTER));     // the phone of the window stays
}

static void test_switch_off_after_the_window_drops_the_phone(void)
{
    BleRun r = {};
    TEST_ASSERT_TRUE(bleSwitch(r, false, AFTER));
    TEST_ASSERT_FALSE(bleWanted(r, false, false, AFTER));   // nobody new at once
    TEST_ASSERT_TRUE(bleWanted(r, false, true, AFTER + BLE_OFF_DELAY_MS - 1));   // the linked phone gets its answer
    TEST_ASSERT_FALSE(bleWanted(r, false, true, AFTER + BLE_OFF_DELAY_MS));
    TEST_ASSERT_TRUE(bleSwitch(r, true, AFTER));            // on works at once
    TEST_ASSERT_TRUE(bleWanted(r, true, false, AFTER));
    TEST_ASSERT_TRUE(bleWanted(r, false, true, AFTER));     // and forgets the forced off
}

static void test_way_in_over_the_network(void)
{
    NetWays wifi = {false, false, true, true};   // WiFi mode, access data set, web page or console on
    TEST_ASSERT_TRUE(netWayLeft(true, false, wifi));    // Bluetooth
    TEST_ASSERT_TRUE(netWayLeft(false, true, wifi));    // WiFi with a page or console
    TEST_ASSERT_FALSE(netWayLeft(false, false, wifi));
    wifi.service = false;
    TEST_ASSERT_FALSE(netWayLeft(false, true, wifi));
    wifi.service = true;
    wifi.wifiSetUp = false;
    TEST_ASSERT_FALSE(netWayLeft(false, true, wifi));

    NetWays eth = {true, true, false, true};
    TEST_ASSERT_TRUE(netWayLeft(false, false, eth));    // the cable stays
    eth.ethUp = false;
    TEST_ASSERT_FALSE(netWayLeft(false, true, eth));
}

static void test_only_the_exact_confirm_form_confirms(void)
{
    TEST_ASSERT_TRUE(commandMatches("ble off confirm", "ble off"));
    TEST_ASSERT_TRUE(commandMatchesBare("ble off confirm", "ble off confirm"));
    TEST_ASSERT_TRUE(commandMatchesBare("BLE OFF CONFIRM\r\n", "ble off confirm"));
    TEST_ASSERT_FALSE(commandMatchesBare("ble off confirmed", "ble off confirm"));
    TEST_ASSERT_FALSE(commandMatchesBare("ble off", "ble off confirm"));
    TEST_ASSERT_FALSE(commandMatches("ble offx", "ble off"));
    TEST_ASSERT_FALSE(commandMatchesBare("wifi off x", "wifi off confirm"));
}

static void test_state_text(void)
{
    TEST_ASSERT_EQUAL_STRING("on", bleStateText(true, true));
    TEST_ASSERT_EQUAL_STRING("off", bleStateText(false, false));
    TEST_ASSERT_EQUAL_STRING("off (still running: after a restart or for a linked phone)", bleStateText(false, true));
}

// The values netWayInLeft() hands to netWayLeft() on the device.
static void test_the_guard_reads_the_real_ways_in(void)
{
    const std::string src = repo_slurp("src/commands/cmd_services.cpp");
    const size_t a = src.find("bool netWayInLeft(");
    TEST_ASSERT_TRUE(a != std::string::npos);
    const std::string fn = src.substr(a, src.find("\n}\n", a) - a);
    TEST_ASSERT_TRUE_MESSAGE(fn.find("!wifiSsidMissingBlocksStart(bWIFIAP, meshcom_settings.node_ssid)") != std::string::npos,
                             "the factory network name \"none\" counts as WiFi");
    TEST_ASSERT_TRUE(wifiSsidMissingBlocksStart(false, "none"));
    TEST_ASSERT_TRUE_MESSAGE(fn.find("service = true") == std::string::npos, "a node without web server counts as reachable");
    TEST_ASSERT_TRUE_MESSAGE(src.find("meshcom_settings.node_bleon && !netWayInLeft(false, false)") != std::string::npos,
                             "\"--ble off\" is refused although it is off already");
}

static void test_the_answer_goes_out_before_the_link_drops(void)
{
    const std::string src = repo_slurp("src/esp32/esp32_main.cpp");
    const size_t a = src.find("void esp32SetBleEnabled(bool on)");
    TEST_ASSERT_TRUE(a != std::string::npos);
    const std::string fn = src.substr(a, src.find("\n}\n", a) - a);
    const size_t linked = fn.find("    if(deviceConnected)\n");
    TEST_ASSERT_TRUE_MESSAGE(linked != std::string::npos, "the answer to \"--ble off\" is lost with the link");
    TEST_ASSERT_TRUE(fn.find("return;", linked) < fn.find("}", linked));
}

static void test_wifi_off_is_not_refused_when_off_already(void)
{
    const std::string src = repo_slurp("src/commands/cmd_network.cpp");
    TEST_ASSERT_TRUE(src.find("meshcom_settings.node_wifion && !netWayInLeft(meshcom_settings.node_bleon, true)") != std::string::npos);
}

static void test_nrf52_advertising_follows_the_setting(void)
{
    const std::string src = repo_slurp("src/nrf52/nrf52_ble.cpp");
    const size_t a = src.find("static void nrf52BleApply(void)");
    TEST_ASSERT_TRUE(a != std::string::npos);
    const std::string fn = src.substr(a, src.find("\n}\n", a) - a);
    TEST_ASSERT_TRUE_MESSAGE(fn.find("restartOnDisconnect(adv)") != std::string::npos, "the stack restarts advertising by itself");
    TEST_ASSERT_TRUE_MESSAGE(src.find("nrf52BleApply();", src.find("void nrf52BleTick(void)")) != std::string::npos,
                             "nothing ends the window after the restart");
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_the_guard_reads_the_real_ways_in);
    RUN_TEST(test_the_answer_goes_out_before_the_link_drops);
    RUN_TEST(test_wifi_off_is_not_refused_when_off_already);
    RUN_TEST(test_nrf52_advertising_follows_the_setting);
    RUN_TEST(test_runs_five_minutes_after_every_restart_even_when_off);
    RUN_TEST(test_the_window_does_not_open_again_when_millis_wraps);
    RUN_TEST(test_stored_on_latches_the_window_too);
    RUN_TEST(test_a_linked_phone_keeps_it_running);
    RUN_TEST(test_switch_off_waits_for_the_window);
    RUN_TEST(test_switch_off_after_the_window_drops_the_phone);
    RUN_TEST(test_way_in_over_the_network);
    RUN_TEST(test_only_the_exact_confirm_form_confirms);
    RUN_TEST(test_state_text);
    return UNITY_END();
}
