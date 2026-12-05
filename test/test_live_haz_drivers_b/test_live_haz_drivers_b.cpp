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

void test_live18_bme_altitude_checked_before_cast()
{
  std::string s = repo_slurp("src/bme680.cpp");
  TEST_ASSERT_FALSE(has(s, "int bme_alt = bme.readAltitude("));
  TEST_ASSERT_TRUE(has(s, "isfinite(bme_alt_f)"));
  TEST_ASSERT_TRUE(has(s, "bme_alt_f >= -500.0f && bme_alt_f <= 9000.0f"));
}

int main(int, char **)
{
  UNITY_BEGIN();
  RUN_TEST(test_live16_udp_write_reports_short_write);
  RUN_TEST(test_live17_reglog_guard_is_a_real_macro);
  RUN_TEST(test_live18_bme_altitude_checked_before_cast);
  return UNITY_END();
}
