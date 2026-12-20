// LIVE-HAZ-01 W2 drivers-b: source pins for LIVE-16, LIVE-17, LIVE-18.
#include <unity.h>
#include <string>
#include "repo_file.h"

void setUp() {}
void tearDown() {}

static bool has(const std::string &s, const char *n) { return s.find(n) != std::string::npos; }

void test_live16_udp_write_reports_short_write()
{
  std::string s = repo_slurp("src/nrf52/nrf_eth.cpp");
  TEST_ASSERT_TRUE(has(s, "written += Udp.write(buf[i]);"));
  TEST_ASSERT_TRUE(has(s, "return written == len;"));
  TEST_ASSERT_TRUE(has(s, "bool ok = udpEndRaw_nrf52() && wrote;"));
}

void test_live17_reglog_guard_is_a_real_macro()
{
  std::string s = repo_slurp("src/extudp_functions.cpp");
  TEST_ASSERT_FALSE(has(s, "#if defined(INSTRUMENT)"));
  TEST_ASSERT_TRUE(has(s, "static void regLog(const char *what)\n{\n  #if INSTRUMENT_ENABLED"));
}

// LIVE-18 was the bounds check on bme.readAltitude(); ALT-QNH wave 6b replaced that value by a barometric altitude
// against the base altitude (bme680BaseSet), so the pin now says the unchecked readAltitude() cast is gone.
void test_live18_bme_altitude_checked_before_cast()
{
  std::string s = repo_slurp("src/bme680.cpp");
  TEST_ASSERT_FALSE(has(s, "int bme_alt = bme.readAltitude("));
  TEST_ASSERT_FALSE(has(s, "readAltitude("));
  // property: the altitude comes from the pressure of the SAME good read (press680), not from the shared setting, which a
  // skipped write (APP-SENS-01 sensMayWrite) may hold from another sensor
  TEST_ASSERT_TRUE(has(s, "baroAltFromBase(press680, fBasePress680, fBaseAltidude680)"));
  TEST_ASSERT_FALSE(has(s, "baroAltFromBase(meshcom_settings.node_press"));
  TEST_ASSERT_TRUE(has(s, "isfinite(bme_altf) ? (int)lroundf(bme_altf) : 0"));   // unknown base -> 0, never a cast of NAN
}

// ALT-QNH wave 6b: QNH on every sensor is qnhFromQfe(qfe, temp, nodeAltNow()), 0.0 = unknown; no second formula.
void test_altqnh_every_sensor_uses_shared_qnh()
{
  const char *sites[] = {"src/bme680.cpp", "src/sensor_refresh.cpp", "src/nrf52/nrf52_main.cpp",   // SENS-07: BMx body of both mains
                         "src/esp32/loop_actions_esp32.cpp", "src/nrf52/loop_actions_nrf52.cpp"};
  for (const char *f : sites)
  {
    std::string s = repo_slurp(f);
    TEST_ASSERT_TRUE_MESSAGE(has(s, "qnhFromQfe("), f);
    TEST_ASSERT_TRUE_MESSAGE(has(s, "nodeAltNow()"), f);
    TEST_ASSERT_TRUE_MESSAGE(has(s, "? ") && has(s, ": 0.0f;"), f);   // NAN -> 0.0f
    TEST_ASSERT_FALSE_MESSAGE(has(s, "getPressASL"), f);
    TEST_ASSERT_FALSE_MESSAGE(has(s, "STANDARD_ALTITUDE"), f);
  }
  // the LPS22 feeds node_press on the RAK4631, so it gets the same reduction
  std::string n = repo_slurp("src/nrf52/nrf52_main.cpp");
  size_t lps = n.find("void getPRESSURE(void)\n{");
  TEST_ASSERT_TRUE(lps != std::string::npos);
  size_t q = n.find("qnhFromQfe(", lps);
  // property: the LPS22 path reduces QNH itself (the call sits inside getPRESSURE; the body grew with the APP-SENS-01 write rule)
  TEST_ASSERT_TRUE(q != std::string::npos && q - lps < 3500);
  for (const char *f : {"src/bmx280.cpp", "src/bmx280.h", "src/bmp390.cpp", "src/bmp390.h", "src/bme680.h"})
  {
    std::string s = repo_slurp(f);
    TEST_ASSERT_FALSE_MESSAGE(has(s, "getPressASL"), f);
    TEST_ASSERT_FALSE_MESSAGE(has(s, "STANDARD_ALTITUDE"), f);
  }
  // BMP390: no altitude from 1013.25 hPa may reach node_press_alt or QNH
  std::string l = repo_slurp("src/esp32/loop_actions_esp32.cpp");
  TEST_ASSERT_FALSE(has(l, "getAltitude3()"));
}

// ALT-QNH wave 6b: the base altitude comes only via bmxBaseSet/bme680BaseSet, and each resets the base pressure.
void test_altqnh_base_set_resets_base_pressure_no_self_latch()
{
  std::string b = repo_slurp("src/bmx280.cpp");
  size_t f = b.find("void bmxBaseSet(float alt_m)");
  TEST_ASSERT_TRUE(f != std::string::npos);
  std::string seg = b.substr(f, 160);
  TEST_ASSERT_TRUE(has(seg, "fBaseAltidude = alt_m;"));
  TEST_ASSERT_TRUE(has(seg, "fBasePress = 0;"));
  TEST_ASSERT_FALSE(has(b, "baroBaseLatchAllowed"));
  TEST_ASSERT_FALSE(has(b, "fBaseAltidude = (float)current_alt"));
  // the base pressure still self-anchors once a base altitude exists
  TEST_ASSERT_TRUE(has(b, "fBasePress == 0.0f && fBaseSet && fPress != 0.0f"));
  std::string m = repo_slurp("src/bme680.cpp");
  size_t g = m.find("void bme680BaseSet(float alt_m)");
  TEST_ASSERT_TRUE(g != std::string::npos);
  seg = m.substr(g, 160);
  TEST_ASSERT_TRUE(has(seg, "fBaseAltidude680 = alt_m;"));
  TEST_ASSERT_TRUE(has(seg, "fBasePress680 = 0;"));
  TEST_ASSERT_FALSE(has(m, "baroBaseLatchAllowed"));
  TEST_ASSERT_FALSE(has(m, "fBasePress = "));   // the BME680 no longer clobbers the BMx280 base pressure
}

int main(int, char **)
{
  UNITY_BEGIN();
  RUN_TEST(test_live16_udp_write_reports_short_write);
  RUN_TEST(test_live17_reglog_guard_is_a_real_macro);
  RUN_TEST(test_live18_bme_altitude_checked_before_cast);
  RUN_TEST(test_altqnh_every_sensor_uses_shared_qnh);
  RUN_TEST(test_altqnh_base_set_resets_base_pressure_no_self_latch);
  return UNITY_END();
}
