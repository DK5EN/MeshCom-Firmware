// Native regression test for the temperature offsets of the AHT20, SHT21 and
// DHT11/22 drivers (src/aht20.cpp, src/sht21.cpp, src/onewire_functions.cpp).
//
// Bug (2026-10-10, field report): "Indoor Temp Offset" in the web GUI and
// "--tempoff in" had no effect on an AHT20. BMX280, BMP390 and BME680 add
// node_tempi_off when they read the sensor; aht20.cpp stored the raw value,
// and sht21.cpp likewise ignored node_tempo_off for its outdoor reading
// (node_temp2).
// TEMP-OFF-01 (2026-12-17, upstream #1418): the DHT11/22 stored the raw value too.
//
//   pio test -e native_temp_offset

#include <unity.h>

#include <configuration.h>
#include <loop_functions_extern.h>
#include <meshcom_settings.h>

#include <Adafruit_AHTX0.h>
#include <SHTSensor.h>
#include <DHT_U.h>

#include <aht20.h>
#include <sht21.h>
#include <onewire_functions.h>

#include <cmath>

s_meshcom_settings meshcom_settings;
bool bAHT20ON = false;
bool aht20_found = false;
bool bSHT21ON = false;
bool sht21_found = false;
bool bWXDEBUG = false;
bool bDisplayCont = false;
bool bONEWIRE = false;
bool one_found = false;
int one_start = 0;
bool dht_found = false;
bool node_temp_ok = false;
bool node_temp2_ok = false;

void setUp(void)
{
    meshcom_settings = s_meshcom_settings();
    bAHT20ON = true;
    bSHT21ON = true;
    bWXDEBUG = false;
    setupAHT20(true);
    setupSHT21(true);
    bONEWIRE = true;
    meshcom_settings.node_owgpio = 4;
    meshcom_settings.node_dht_type = 22;
    init_onewire_dht();
}

void tearDown(void) {}

static void test_aht20_applies_indoor_offset(void)
{
    mc_test_aht_temp = 21.8f;
    meshcom_settings.node_tempi_off = -0.8f;

    TEST_ASSERT_TRUE(loopAHT20());
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 21.0f, getAHT20Temp());
}

static void test_aht20_ignores_outdoor_offset(void)
{
    mc_test_aht_temp = 21.8f;
    meshcom_settings.node_tempo_off = 5.0f;

    TEST_ASSERT_TRUE(loopAHT20());
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 21.8f, getAHT20Temp());
}

static void test_aht20_humidity_untouched(void)
{
    mc_test_aht_hum = 55.0f;
    meshcom_settings.node_tempi_off = -0.8f;

    TEST_ASSERT_TRUE(loopAHT20());
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 55.0f, getAHT20Hum());
}

static void test_sht21_applies_outdoor_offset(void)
{
    mc_test_sht_temp = 10.0f;
    meshcom_settings.node_tempo_off = 1.5f;

    TEST_ASSERT_TRUE(loopSHT21());
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 11.5f, getSHT21Temp());
}

static void test_sht21_ignores_indoor_offset(void)
{
    mc_test_sht_temp = 10.0f;
    meshcom_settings.node_tempi_off = 5.0f;

    TEST_ASSERT_TRUE(loopSHT21());
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 10.0f, getSHT21Temp());
}

static void test_dht_applies_main_offset(void)
{
    mc_test_dht_temp = 21.8f;
    mc_test_dht_hum = 55.0f;
    meshcom_settings.node_tempi_off = -0.8f;

    TEST_ASSERT_TRUE(loop_onewire_dht());
    TEST_ASSERT_TRUE(node_temp_ok);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 21.0f, meshcom_settings.node_temp);
    // a second read must not add the offset again
    TEST_ASSERT_TRUE(loop_onewire_dht());
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 21.0f, meshcom_settings.node_temp);
}

static void test_dht_ignores_second_offset_and_leaves_humidity(void)
{
    mc_test_dht_temp = 21.8f;
    mc_test_dht_hum = 55.0f;
    meshcom_settings.node_tempo_off = 5.0f;

    TEST_ASSERT_TRUE(loop_onewire_dht());
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 21.8f, meshcom_settings.node_temp);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 55.0f, meshcom_settings.node_hum);
}

static void test_dht_failed_read_is_no_reading(void)
{
    mc_test_dht_temp = NAN;
    mc_test_dht_hum = NAN;
    meshcom_settings.node_tempi_off = -0.8f;

    loop_onewire_dht();
    TEST_ASSERT_FALSE(node_temp_ok);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, meshcom_settings.node_temp);   // the offset alone never becomes a value
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_aht20_applies_indoor_offset);
    RUN_TEST(test_aht20_ignores_outdoor_offset);
    RUN_TEST(test_aht20_humidity_untouched);
    RUN_TEST(test_sht21_applies_outdoor_offset);
    RUN_TEST(test_sht21_ignores_indoor_offset);
    RUN_TEST(test_dht_applies_main_offset);
    RUN_TEST(test_dht_ignores_second_offset_and_leaves_humidity);
    RUN_TEST(test_dht_failed_read_is_no_reading);
    return UNITY_END();
}
