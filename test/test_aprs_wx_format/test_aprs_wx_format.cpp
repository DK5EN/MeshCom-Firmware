// Host tests for the APRS-IS WX body formatter. Run: pio test -e native_aprswx
#include <unity.h>
#include <string.h>
#include <stdio.h>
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

// ---------------------------------------------------------------------------
// WEBUI-EXT-APRSWX B.5/B.6: the field list. The default list must give today's report byte for byte.
// ---------------------------------------------------------------------------
static AprsWxInputs mkIn(uint8_t mask, float tm, float t2, float h, float qnh, float ps, int a, int g)
{
    AprsWxInputs in;
    in.lat = 48.407833; in.lat_c = 'N';
    in.lon = 11.738; in.lon_c = 'E';
    in.mask = mask;
    in.temp_main = tm; in.temp_second = t2;
    in.hum = h; in.qnh = qnh; in.press_station = ps;
    in.mph_avg = a; in.mph_gust = g;
    return in;
}

#define DEF_MASK ((uint8_t)(APRSWX_F_WIND | APRSWX_F_GUST | APRSWX_F_TMAIN | APRSWX_F_HUM | APRSWX_F_QNH))

static void test_default_list_is_todays_report_fixed_line()
{
    // the concept B.6 example: -0.5 C, 96 %, 994.0 hPa, no wind sensor
    AprsWxInputs in = mkIn(DEF_MASK, -0.5f, (float)NAN, 96.0f, 994.0f, 990.0f, -1, -1);
    TEST_ASSERT_EQUAL(AWX_OK, aprsWxBuildBody(out, sizeof(out), in));
    TEST_ASSERT_EQUAL_STRING("4824.47N/01144.28E_.../...g...t031h96b09940", out);
}

// old path = aprsWxFormatBodyWind() fed as aprs_is_client.cpp did before (temp, hum, QNH or station value, wind);
// new path = aprsWxBuildBody() with the default mask. Same inputs, every combination, byte for byte.
static void test_default_list_byte_identical_to_old_path()
{
    const float temps[] = {(float)NAN, 0.0f, -0.5f, 21.5f, -40.0f, 60.0f};
    const float hums[] = {0.0f, 45.0f, 99.6f, 100.0f};
    const float qnhs[] = {0.0f, 994.0f, 1013.25f};
    const float stas[] = {0.0f, 950.4f};
    const int winds[][2] = {{-1, -1}, {0, 0}, {12, -1}, {12, 31}, {999, 999}};
    int cases = 0;
    for(float t : temps)
        for(float h : hums)
            for(float q : qnhs)
                for(float st : stas)
                    for(const auto &w : winds)
                    {
                        char old_b[120], new_b[120];
                        // ALT-QNH wave 6: no fall back to the station value any more. Byte identity with the old
                        // path holds only while the QNH is known; unknown QNH (0) = b omitted.
                        const float qq = q;
                        bool old_ok = aprsWxFormatBodyWind(old_b, sizeof(old_b), 48.407833, 'N', 11.738, 'E', t, h, qq, w[0], w[1]);
                        AprsWxInputs in = mkIn(DEF_MASK, t, 5.0f, h, q, st, w[0], w[1]);
                        AprsWxBuild b = aprsWxBuildBody(new_b, sizeof(new_b), in);
                        TEST_ASSERT_EQUAL(old_ok, b == AWX_OK);
                        TEST_ASSERT_EQUAL_STRING(old_b, new_b);
                        cases++;
                    }
    TEST_ASSERT_EQUAL(6 * 4 * 3 * 2 * 5, cases);
}

static void test_unknown_qnh_omits_b_no_station_fallback()
{
    // QNH selected, unknown (0), station pressure present: b omitted, not the station value
    AprsWxInputs in = mkIn(APRSWX_F_TMAIN | APRSWX_F_QNH, 10.0f, 21.5f, 50.0f, 0.0f, 950.0f, -1, -1);
    TEST_ASSERT_EQUAL(AWX_OK, aprsWxBuildBody(out, sizeof(out), in));
    TEST_ASSERT_NULL(strstr(out, "b0"));
    TEST_ASSERT_NULL(strstr(out, "b09500"));
    aprsWxPlainText(out, sizeof(out), in);
    TEST_ASSERT_NOT_NULL(strstr(out, "pressure: no QNH (altitude not set)"));
    TEST_ASSERT_NULL(strstr(out, "station"));
    // known QNH still goes out, b:station unchanged
    in.qnh = 994.0f;
    TEST_ASSERT_EQUAL(AWX_OK, aprsWxBuildBody(out, sizeof(out), in));
    TEST_ASSERT_NOT_NULL(strstr(out, "b09940"));
    in = mkIn(APRSWX_F_TMAIN | APRSWX_F_BSTA, 10.0f, 21.5f, 50.0f, 0.0f, 950.0f, -1, -1);
    TEST_ASSERT_EQUAL(AWX_OK, aprsWxBuildBody(out, sizeof(out), in));
    TEST_ASSERT_NOT_NULL(strstr(out, "b09500"));
}

static void test_mask_selects_second_temp_and_station_pressure()
{
    AprsWxInputs in = mkIn(APRSWX_F_TSEC | APRSWX_F_BSTA, 10.0f, 21.5f, 50.0f, 1013.2f, 950.0f, 5, 9);
    TEST_ASSERT_EQUAL(AWX_OK, aprsWxBuildBody(out, sizeof(out), in));
    TEST_ASSERT_EQUAL_STRING("4824.47N/01144.28E_.../...g...t071b09500", out);   // no hum, no wind, t from temp2, b from the station
}

static void test_mask_without_wind_and_gust_without_wind_or_gust()
{
    AprsWxInputs in = mkIn(APRSWX_F_TMAIN | APRSWX_F_WIND, 21.5f, 0.0f, 0.0f, 0.0f, 0.0f, 5, 9);
    TEST_ASSERT_EQUAL(AWX_OK, aprsWxBuildBody(out, sizeof(out), in));
    TEST_ASSERT_NOT_NULL(strstr(out, "_.../005g...t071"));     // wind without gust: gust stays "..."
    in.mask = APRSWX_F_TMAIN;
    TEST_ASSERT_EQUAL(AWX_OK, aprsWxBuildBody(out, sizeof(out), in));
    TEST_ASSERT_NOT_NULL(strstr(out, "_.../...g...t071"));
}

static void test_build_states_and_plain_text()
{
    AprsWxInputs in = mkIn(DEF_MASK, -0.5f, (float)NAN, 96.0f, 994.0f, 0.0f, -1, -1);
    aprsWxPlainText(out, sizeof(out), in);
    TEST_ASSERT_EQUAL_STRING("-0.5 \xC2\xB0" "C (main sensor) \xC2\xB7 96 % \xC2\xB7 994.0 hPa QNH \xC2\xB7 wind: no sensor", out);

    in.lat = 0.0; in.lon = 0.0;
    TEST_ASSERT_EQUAL(AWX_NOPOS, aprsWxBuildBody(out, sizeof(out), in));
    TEST_ASSERT_EQUAL_STRING("", out);
    aprsWxPlainText(out, sizeof(out), in);
    TEST_ASSERT_EQUAL_STRING("No report possible: no position", out);

    in = mkIn(DEF_MASK, (float)NAN, (float)NAN, 0.0f, 0.0f, 0.0f, 7, 9);
    TEST_ASSERT_EQUAL(AWX_NOVALUE, aprsWxBuildBody(out, sizeof(out), in));
    aprsWxPlainText(out, sizeof(out), in);
    TEST_ASSERT_EQUAL_STRING("No report possible: no weather value", out);

    in = mkIn(APRSWX_F_TSEC | APRSWX_F_BSTA | APRSWX_F_WIND | APRSWX_F_GUST, 1.0f, 3.04f, 0.0f, 1000.0f, 950.0f, 12, 20);
    aprsWxPlainText(out, sizeof(out), in);
    TEST_ASSERT_EQUAL_STRING("3.0 \xC2\xB0" "C (second sensor) \xC2\xB7 950.0 hPa station \xC2\xB7 wind 12 mph, gust 20 mph", out);
}

// wind direction and rain from outside (UDP)
static void test_wind_direction()
{
    AprsWxInputs in = mkIn(APRSWX_F_TMAIN | APRSWX_F_WIND | APRSWX_F_GUST, 21.5f, 0.0f, 0.0f, 0.0f, 0.0f, 5, 9);
    const int dirs[][2] = {{270, 270}, {7, 7}, {0, 360}, {360, 360}};
    for(const auto &d : dirs)
    {
        in.wdir_deg = d[0];
        char want[24];
        snprintf(want, sizeof(want), "_%03d/005g009t071", d[1]);
        TEST_ASSERT_EQUAL(AWX_OK, aprsWxBuildBody(out, sizeof(out), in));
        TEST_ASSERT_NOT_NULL_MESSAGE(strstr(out, want), out);
    }
    in.mph_avg = -1;
    in.mph_gust = -1;        // no speed known: no direction
    TEST_ASSERT_EQUAL(AWX_OK, aprsWxBuildBody(out, sizeof(out), in));
    TEST_ASSERT_NOT_NULL(strstr(out, "_.../...g...t071"));
    in.mph_avg = 5;
    in.mask = APRSWX_F_TMAIN;   // wind not selected
    TEST_ASSERT_EQUAL(AWX_OK, aprsWxBuildBody(out, sizeof(out), in));
    TEST_ASSERT_NOT_NULL(strstr(out, "_.../...g...t071"));
}

static void test_rain_fields()
{
    AprsWxInputs in = mkIn(APRSWX_F_TMAIN | APRSWX_F_HUM | APRSWX_F_RAIN, 21.5f, 0.0f, 45.0f, 0.0f, 0.0f, -1, -1);
    in.rain1h_mm = 2.54f;     // 10 hundredths of an inch
    in.rain24h_mm = 0.0f;
    TEST_ASSERT_EQUAL(AWX_OK, aprsWxBuildBody(out, sizeof(out), in));
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(out, "t071r010p000h45"), out);
    in.rain1h_mm = 25.4f;     // one inch
    TEST_ASSERT_EQUAL(AWX_OK, aprsWxBuildBody(out, sizeof(out), in));
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(out, "t071r100p000h45"), out);
    in.rain1h_mm = -1.0f;     // unknown: omitted
    in.rain24h_mm = 2000.0f;  // clamped
    TEST_ASSERT_EQUAL(AWX_OK, aprsWxBuildBody(out, sizeof(out), in));
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(out, "t071p999h45"), out);
    in.mask = APRSWX_F_TMAIN | APRSWX_F_HUM;
    in.rain1h_mm = 3.0f;
    TEST_ASSERT_EQUAL(AWX_OK, aprsWxBuildBody(out, sizeof(out), in));
    TEST_ASSERT_NOT_NULL(strstr(out, "t071h45"));
    // rain and wind alone are no report
    in = mkIn(APRSWX_F_RAIN | APRSWX_F_WIND | APRSWX_F_TMAIN, (float)NAN, 0.0f, 0.0f, 0.0f, 0.0f, 5, 9);
    in.rain1h_mm = 3.0f;
    TEST_ASSERT_EQUAL(AWX_NOVALUE, aprsWxBuildBody(out, sizeof(out), in));
}

static void test_longest_report_and_plain_text()
{
    AprsWxInputs in = mkIn(APRSWX_F_WIND | APRSWX_F_GUST | APRSWX_F_TSEC | APRSWX_F_RAIN | APRSWX_F_HUM | APRSWX_F_BSTA,
                           0.0f, -40.0f, 100.0f, 0.0f, 9999.9f, 999, 999);
    in.wdir_deg = 360;
    in.rain1h_mm = 500.0f;
    in.rain24h_mm = 2000.0f;
    char body[100];           // the size aprs_is_client.cpp uses
    TEST_ASSERT_EQUAL(AWX_OK, aprsWxBuildBody(body, sizeof(body), in));
    TEST_ASSERT_EQUAL_STRING("4824.47N/01144.28E_360/999g999t-40r999p999h00b99999", body);
    char text[160];           // AprsWxPreview::text
    aprsWxPlainText(text, sizeof(text), in);
    TEST_ASSERT_EQUAL_STRING("-40.0 \xC2\xB0" "C (second sensor) \xC2\xB7 rain 500.0 mm (1 h), 2000.0 mm (24 h) \xC2\xB7 100 % \xC2\xB7 "
                             "9999.9 hPa station \xC2\xB7 wind 999 mph, gust 999 mph, from 360 \xC2\xB0", text);
    in.rain1h_mm = -1.0f;
    in.rain24h_mm = -1.0f;
    aprsWxPlainText(text, sizeof(text), in);
    TEST_ASSERT_NOT_NULL(strstr(text, "rain: no value"));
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
    RUN_TEST(test_wind_direction);
    RUN_TEST(test_rain_fields);
    RUN_TEST(test_longest_report_and_plain_text);
    RUN_TEST(test_wind_none_unchanged);
    RUN_TEST(test_wind_kmh_to_mph);
    RUN_TEST(test_wind_window_independent);
    RUN_TEST(test_default_list_is_todays_report_fixed_line);
    RUN_TEST(test_default_list_byte_identical_to_old_path);
    RUN_TEST(test_unknown_qnh_omits_b_no_station_fallback);
    RUN_TEST(test_mask_selects_second_temp_and_station_pressure);
    RUN_TEST(test_mask_without_wind_and_gust_without_wind_or_gust);
    RUN_TEST(test_build_states_and_plain_text);
    return UNITY_END();
}
