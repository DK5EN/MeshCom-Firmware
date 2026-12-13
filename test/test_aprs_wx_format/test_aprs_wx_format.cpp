// Host tests for the APRS-IS WX body formatter. Run: pio test -e native_aprswx
#include <unity.h>
#include <string.h>
#include <math.h>

#include "aprs_wx_format.h"
#include "wx_avg.h"

wx_aprs_wind_t wx_aprs_wind;   // normally defined in aprs_is_client.cpp

#include "../../src/aprs_wx_format.cpp"

void setUp() {}
void tearDown() {}

static char out[120];

static void test_reference_frame()
{
    TEST_ASSERT_TRUE(aprsWxFormatBody(out, sizeof(out), 52.2297, 'N', 21.0122, 'E', 21.5f, 45.0f, 1013.2f));
    TEST_ASSERT_EQUAL_STRING("5213.78N/02100.73E_.../...g...t071h45b10132", out);
}

// Concept B.8: 0.0 C is a reading (DS18B20 delivers exactly 0.0); only NAN means "no sensor"
static void test_zero_celsius_is_a_reading()
{
    TEST_ASSERT_TRUE(aprsWxFormatBody(out, sizeof(out), 48.0, 'N', 16.0, 'E', 0.0f, 0.0f, 0.0f));
    TEST_ASSERT_NOT_NULL(strstr(out, "t032"));
    TEST_ASSERT_TRUE(aprsWxFormatBody(out, sizeof(out), 48.0, 'N', 16.0, 'E', 0.04f, 0.0f, 0.0f));
    TEST_ASSERT_NOT_NULL(strstr(out, "t032"));
}

static void test_no_sensor_nan_is_dots()
{
    TEST_ASSERT_TRUE(aprsWxFormatBody(out, sizeof(out), 48.0, 'N', 16.0, 'E', NAN, 45.0f, 0.0f));
    TEST_ASSERT_NOT_NULL(strstr(out, "t...h45"));
    TEST_ASSERT_FALSE(aprsWxFormatBody(out, sizeof(out), 48.0, 'N', 16.0, 'E', NAN, 0.0f, 0.0f));
}

static void test_positive_temp()
{
    TEST_ASSERT_TRUE(aprsWxFormatBody(out, sizeof(out), 48.0, 'N', 16.0, 'E', 10.0f, 0.0f, 0.0f));
    TEST_ASSERT_NOT_NULL(strstr(out, "t050"));
}

static void test_negative_temp()
{
    // -20.5 C = -4.9 F -> -5 F
    TEST_ASSERT_TRUE(aprsWxFormatBody(out, sizeof(out), 48.0, 'N', 16.0, 'E', -20.5f, 0.0f, 0.0f));
    TEST_ASSERT_NOT_NULL(strstr(out, "t-05"));
}

static void test_below_zero_c_still_three_digit()
{
    TEST_ASSERT_TRUE(aprsWxFormatBody(out, sizeof(out), 48.0, 'N', 16.0, 'E', -5.0f, 0.0f, 0.0f));
    TEST_ASSERT_NOT_NULL(strstr(out, "t023"));
}

static void test_hum_100_is_h00()
{
    TEST_ASSERT_TRUE(aprsWxFormatBody(out, sizeof(out), 48.0, 'N', 16.0, 'E', 10.0f, 100.0f, 0.0f));
    TEST_ASSERT_NOT_NULL(strstr(out, "h00"));
}

static void test_hum_zero_omitted()
{
    TEST_ASSERT_TRUE(aprsWxFormatBody(out, sizeof(out), 48.0, 'N', 16.0, 'E', 10.0f, 0.0f, 1000.0f));
    TEST_ASSERT_NULL(strchr(out, 'h'));
}

static void test_baro_tenths()
{
    TEST_ASSERT_TRUE(aprsWxFormatBody(out, sizeof(out), 48.0, 'N', 16.0, 'E', 10.0f, 0.0f, 987.6f));
    TEST_ASSERT_NOT_NULL(strstr(out, "b09876"));
}

static void test_missing_temp_dots()
{
    TEST_ASSERT_TRUE(aprsWxFormatBody(out, sizeof(out), 48.0, 'N', 16.0, 'E', NAN, 42.0f, 0.0f));
    TEST_ASSERT_NOT_NULL(strstr(out, "g...t...h42"));
}

static void test_no_values_false()
{
    TEST_ASSERT_FALSE(aprsWxFormatBody(out, sizeof(out), 48.0, 'N', 16.0, 'E', NAN, 0.0f, 0.0f));
    TEST_ASSERT_EQUAL_CHAR(0, out[0]);
}

static void test_zero_position_false()
{
    TEST_ASSERT_FALSE(aprsWxFormatBody(out, sizeof(out), 0.0, 'N', 0.0, 'E', 10.0f, 50.0f, 1000.0f));
}

static void test_minutes_never_sixty()
{
    TEST_ASSERT_TRUE(aprsWxFormatBody(out, sizeof(out), 48.999999, 'N', 16.999999, 'E', 10.0f, 0.0f, 0.0f));
    TEST_ASSERT_EQUAL_STRING_LEN("4859.99N/01659.99E_", out, 19);
}

static void test_southern_western()
{
    TEST_ASSERT_TRUE(aprsWxFormatBody(out, sizeof(out), -33.5, ' ', -70.5, ' ', 10.0f, 0.0f, 0.0f));
    TEST_ASSERT_EQUAL_STRING_LEN("3330.00S/07030.00W_", out, 19);
}

static void test_small_buffer_false()
{
    char tiny[10];
    TEST_ASSERT_FALSE(aprsWxFormatBody(tiny, sizeof(tiny), 48.0, 'N', 16.0, 'E', 10.0f, 50.0f, 1000.0f));
}

static void test_wind_avg_gust()
{
    TEST_ASSERT_TRUE(aprsWxFormatBodyWind(out, sizeof(out), 52.2297, 'N', 21.0122, 'E', 21.5f, 45.0f, 1013.2f, 10, 18));
    TEST_ASSERT_EQUAL_STRING("5213.78N/02100.73E_.../010g018t071h45b10132", out);
}

static void test_wind_none_unchanged()
{
    char a[120];
    TEST_ASSERT_TRUE(aprsWxFormatBodyWind(out, sizeof(out), 52.2297, 'N', 21.0122, 'E', 21.5f, 45.0f, 1013.2f, -1, -1));
    TEST_ASSERT_TRUE(aprsWxFormatBody(a, sizeof(a), 52.2297, 'N', 21.0122, 'E', 21.5f, 45.0f, 1013.2f));
    TEST_ASSERT_EQUAL_STRING(a, out);
    TEST_ASSERT_NOT_NULL(strstr(out, "_.../...g...t071"));
}

static void test_wind_kmh_to_mph()
{
    TEST_ASSERT_EQUAL_INT(-1, aprsWxKmhToMph(-0.1f));
    TEST_ASSERT_EQUAL_INT(0, aprsWxKmhToMph(0.0f));
    TEST_ASSERT_EQUAL_INT(10, aprsWxKmhToMph(16.09f));
    TEST_ASSERT_EQUAL_INT(18, aprsWxKmhToMph(28.97f));
    TEST_ASSERT_EQUAL_INT(999, aprsWxKmhToMph(5000.0f));
    TEST_ASSERT_TRUE(aprsWxFormatBodyWind(out, sizeof(out), 48.0, 'N', 16.0, 'E', 10.0f, 0.0f, 0.0f, 1500, 0));
    TEST_ASSERT_NOT_NULL(strstr(out, "_.../999g000"));
}

static void test_wind_window_independent()
{
    wx_mean_t tlm_mean; wx_gust_t tlm_gust;
    wxMeanReset(&tlm_mean); wxGustReset(&tlm_gust);
    wxAprsWindReset(&wx_aprs_wind);
    float samples[4] = {10.0f, 20.0f, 30.0f, 20.0f};
    for(int i = 0; i < 4; i++)
    {
        wxMeanAdd(&tlm_mean, samples[i]); wxGustAdd(&tlm_gust, samples[i]);
        wxAprsWindAdd(&wx_aprs_wind, samples[i]);
    }
    wxMeanReset(&tlm_mean); wxGustReset(&tlm_gust);   // telemetry send resets only its own window
    wxAprsWindAdd(&wx_aprs_wind, 20.0f);
    float a = 0, g = 0;
    TEST_ASSERT_TRUE(wxAprsWindTake(&wx_aprs_wind, &a, &g));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 20.0f, a);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 23.333f, g);
    // take resets: empty window = no value
    TEST_ASSERT_FALSE(wxAprsWindTake(&wx_aprs_wind, &a, &g));
    // fewer than 3 samples: mean but no gust
    wxAprsWindAdd(&wx_aprs_wind, 5.0f);
    TEST_ASSERT_TRUE(wxAprsWindTake(&wx_aprs_wind, &a, &g));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, -1.0f, g);
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_reference_frame);
    RUN_TEST(test_zero_celsius_is_a_reading);
    RUN_TEST(test_no_sensor_nan_is_dots);
    RUN_TEST(test_positive_temp);
    RUN_TEST(test_negative_temp);
    RUN_TEST(test_below_zero_c_still_three_digit);
    RUN_TEST(test_hum_100_is_h00);
    RUN_TEST(test_hum_zero_omitted);
    RUN_TEST(test_baro_tenths);
    RUN_TEST(test_missing_temp_dots);
    RUN_TEST(test_no_values_false);
    RUN_TEST(test_zero_position_false);
    RUN_TEST(test_minutes_never_sixty);
    RUN_TEST(test_southern_western);
    RUN_TEST(test_small_buffer_false);
    RUN_TEST(test_wind_avg_gust);
    RUN_TEST(test_wind_none_unchanged);
    RUN_TEST(test_wind_kmh_to_mph);
    RUN_TEST(test_wind_window_independent);
    return UNITY_END();
}
