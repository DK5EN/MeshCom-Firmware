// Native suite for the NAT-reconnect timer and port pick (src/gw_port_rotate.h).
//
//   pio test -e native -f test_gw_port_rotate

#include <unity.h>

#include <stdint.h>

#include <gw_port_rotate.h>

#include <string>

#include "../support/repo_file.h"

static GwPortRotate s;

void setUp(void) { s = GwPortRotate(); }
void tearDown(void) {}

static void test_first_rotate_at_3_min(void)
{
    TEST_ASSERT_FALSE(gwPortRotateTick(s, true, 0, 1000));                       // arms
    TEST_ASSERT_FALSE(gwPortRotateTick(s, true, 0, 1000 + GW_ROT_FIRST_MS - 1));
    TEST_ASSERT_TRUE(gwPortRotateTick(s, true, 0, 1000 + GW_ROT_FIRST_MS));
}

static void test_backoff_3_6_12_24_30_30(void)
{
    const uint32_t min = 60000UL;
    const uint32_t expect[] = {3, 6, 12, 24, 30, 30, 30};
    uint32_t t = 0;
    gwPortRotateTick(s, true, 0, t);   // arm
    for (unsigned i = 0; i < sizeof(expect) / sizeof(expect[0]); i++)
    {
        TEST_ASSERT_FALSE(gwPortRotateTick(s, true, 0, t + expect[i] * min - 1));
        t += expect[i] * min;
        TEST_ASSERT_TRUE(gwPortRotateTick(s, true, 0, t));
    }
}

static void test_rx_rearms_to_3_min(void)
{
    gwPortRotateTick(s, true, 0, 0);
    TEST_ASSERT_TRUE(gwPortRotateTick(s, true, 0, GW_ROT_FIRST_MS));            // wait is now 6 min
    TEST_ASSERT_FALSE(gwPortRotateTick(s, true, 1, GW_ROT_FIRST_MS + 1000));    // a frame: re-arm
    TEST_ASSERT_FALSE(gwPortRotateTick(s, true, 1, GW_ROT_FIRST_MS + 1000 + GW_ROT_FIRST_MS - 1));
    TEST_ASSERT_TRUE(gwPortRotateTick(s, true, 1, GW_ROT_FIRST_MS + 1000 + GW_ROT_FIRST_MS));
}

static void test_ineligible_disarms_and_linkup_rearms(void)
{
    gwPortRotateTick(s, true, 0, 0);
    TEST_ASSERT_FALSE(gwPortRotateTick(s, false, 0, 100000));                   // link down
    TEST_ASSERT_FALSE(gwPortRotateTick(s, false, 0, 10 * GW_ROT_FIRST_MS));     // still down: never
    TEST_ASSERT_FALSE(gwPortRotateTick(s, true, 0, 10 * GW_ROT_FIRST_MS));      // link-up: arms
    TEST_ASSERT_FALSE(gwPortRotateTick(s, true, 0, 11 * GW_ROT_FIRST_MS - 1));
    TEST_ASSERT_TRUE(gwPortRotateTick(s, true, 0, 11 * GW_ROT_FIRST_MS));
}

static void test_ineligible_resets_backoff(void)
{
    gwPortRotateTick(s, true, 0, 0);
    TEST_ASSERT_TRUE(gwPortRotateTick(s, true, 0, GW_ROT_FIRST_MS));            // wait 6 min next
    gwPortRotateTick(s, false, 0, GW_ROT_FIRST_MS + 1);
    gwPortRotateTick(s, true, 0, GW_ROT_FIRST_MS + 2);
    TEST_ASSERT_TRUE(gwPortRotateTick(s, true, 0, GW_ROT_FIRST_MS + 2 + GW_ROT_FIRST_MS));
}

static void test_millis_wrap(void)
{
    const uint32_t t0 = 0xFFFFFFFFUL - 60000UL;   // 60 s before the 49.7-day wrap
    gwPortRotateTick(s, true, 0, t0);
    TEST_ASSERT_FALSE(gwPortRotateTick(s, true, 0, (uint32_t)(t0 + GW_ROT_FIRST_MS - 1)));
    TEST_ASSERT_TRUE(gwPortRotateTick(s, true, 0, (uint32_t)(t0 + GW_ROT_FIRST_MS)));
    // next pause 6 min, also across the wrap
    TEST_ASSERT_FALSE(gwPortRotateTick(s, true, 0, (uint32_t)(t0 + 3 * GW_ROT_FIRST_MS - 1)));
    TEST_ASSERT_TRUE(gwPortRotateTick(s, true, 0, (uint32_t)(t0 + 3 * GW_ROT_FIRST_MS)));
}

static void test_port_range_and_never_current(void)
{
    for (uint32_t r = 0; r < 20000; r++)
    {
        const uint16_t p = gwPortPick(r, 0);
        TEST_ASSERT_TRUE(p >= 40000 && p <= 48999);
        const uint16_t q = gwPortPick(r, p);   // current == the natural pick
        TEST_ASSERT_TRUE(q >= 40000 && q <= 48999);
        TEST_ASSERT_TRUE(q != p);
    }
    TEST_ASSERT_EQUAL_UINT16(40000, gwPortPick(8999, 48999));   // top of the range wraps to the bottom
}

static int count_in(const std::string &hay, const char *needle)
{
    int n = 0;
    for(size_t at = hay.find(needle); at != std::string::npos; at = hay.find(needle, at + 1))
        n++;
    return n;
}

// Every re-bind must keep the rotated port, else a WiFi reconnect, the
// too-many-zeros recovery or a DHCP renew silently returns to the dead NAT
// entry. Source pins (the re-bind sites are not host-compilable).
static void test_rebind_paths_keep_rotated_port(void)
{
    const std::string esp = repo_slurp("src/udp_functions.cpp");
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, count_in(esp, "Udp.begin(LOCAL_PORT)"), "udp_functions.cpp binds LOCAL_PORT again");
    TEST_ASSERT_GREATER_OR_EQUAL_INT_MESSAGE(2, count_in(esp, "Udp.begin(s_localPort)"),
        "startMeshComUDP() and the too-many-zeros recovery must bind s_localPort");
    // the WiFi harvest binds the time client (1337) and must rebind via startMeshComUDP() right after
    const size_t tc = esp.find("timeClient.begin();");
    TEST_ASSERT_TRUE_MESSAGE(tc != std::string::npos, "WiFi harvest timeClient.begin() moved");
    const size_t st = esp.find("startMeshComUDP();", tc);
    TEST_ASSERT_TRUE_MESSAGE(st != std::string::npos && st - tc < 300,
        "startMeshComUDP() must follow timeClient.begin() closely, else the socket stays on 1337");

    const std::string nrf = repo_slurp("src/nrf52/nrf_eth.cpp");
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, count_in(nrf, "Udp.begin(LOCAL_PORT)"), "nrf_eth.cpp binds LOCAL_PORT again");
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, count_in(nrf, "timeClient.begin()"), "nrf_eth.cpp lets the time client rebind to 1337");
    TEST_ASSERT_EQUAL_INT_MESSAGE(2, count_in(nrf, "Udp.begin(local_port)"), "startUDP() and startFIXUDP() bind local_port");
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_first_rotate_at_3_min);
    RUN_TEST(test_backoff_3_6_12_24_30_30);
    RUN_TEST(test_rx_rearms_to_3_min);
    RUN_TEST(test_ineligible_disarms_and_linkup_rearms);
    RUN_TEST(test_ineligible_resets_backoff);
    RUN_TEST(test_millis_wrap);
    RUN_TEST(test_port_range_and_never_current);
    RUN_TEST(test_rebind_paths_keep_rotated_port);
    return UNITY_END();
}
