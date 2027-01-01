// posTempSlots() -- TEMP-SWAP-01: swap of the /T= and /O= position tags.
//
//   pio test -e native -f test_pos_temp_slots

#include <unity.h>

#include <math.h>

#include <pos_temp_slots.h>
#include <tele_interval.h>
#include <string>
#include <algorithm>
#include "../support/repo_file.h"
#include "../support/command_source.h"

void setUp(void) {}
void tearDown(void) {}

static void test_swap_off_is_identity(void)
{
    float t = -1, o = -1;
    posTempSlots(false, 21.5f, 18.25f, &t, &o);
    TEST_ASSERT_EQUAL_FLOAT(21.5f, t);
    TEST_ASSERT_EQUAL_FLOAT(18.25f, o);
}

static void test_swap_on_exchanges(void)
{
    float t = -1, o = -1;
    posTempSlots(true, 21.5f, 18.25f, &t, &o);
    TEST_ASSERT_EQUAL_FLOAT(18.25f, t);
    TEST_ASSERT_EQUAL_FLOAT(21.5f, o);
}

static void test_swap_on_without_ds18b20(void)
{
    float t = -1, o = -1;
    posTempSlots(true, 21.5f, 0.0f, &t, &o);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, t);
    TEST_ASSERT_EQUAL_FLOAT(21.5f, o);
}

static void test_both_zero(void)
{
    float t = -1, o = -1;
    posTempSlots(true, 0.0f, 0.0f, &t, &o);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, t);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, o);
    posTempSlots(false, 0.0f, 0.0f, &t, &o);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, t);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, o);
}

static void test_negative_values(void)
{
    float t = 0, o = 0;
    posTempSlots(true, -12.5f, -3.0f, &t, &o);
    TEST_ASSERT_EQUAL_FLOAT(-3.0f, t);
    TEST_ASSERT_EQUAL_FLOAT(-12.5f, o);
    posTempSlots(false, -12.5f, -3.0f, &t, &o);
    TEST_ASSERT_EQUAL_FLOAT(-12.5f, t);
    TEST_ASSERT_EQUAL_FLOAT(-3.0f, o);
}

static void test_nan_passes_through(void)
{
    float t = 0, o = 0;
    posTempSlots(false, NAN, 5.0f, &t, &o);
    TEST_ASSERT_TRUE(isnan(t));
    TEST_ASSERT_EQUAL_FLOAT(5.0f, o);
    posTempSlots(true, NAN, 5.0f, &t, &o);
    TEST_ASSERT_EQUAL_FLOAT(5.0f, t);
    TEST_ASSERT_TRUE(isnan(o));
}

/* The helper only matters if the encoder calls it: posTempSlots( must sit inside
 * PositionToAPRS(), before the /T= and /O= tags are formatted. */
static void test_encoder_calls_helper_before_tags(void)
{
    const std::string src = repo_slurp("src/loop_functions.cpp");
    const size_t fn = src.find("String PositionToAPRS(");
    TEST_ASSERT_TRUE_MESSAGE(fn != std::string::npos, "PositionToAPRS not found");
    const size_t end = src.find("\n}\n", fn);
    const std::string body = src.substr(fn, end - fn);
    const size_t call = body.find("posTempSlots(meshcom_settings.node_temp_swap");
    const size_t t_tag = body.find("posTagTemp(ctemp,");
    const size_t o_tag = body.find("posTagTemp(ctemp2,");
    TEST_ASSERT_TRUE_MESSAGE(call != std::string::npos, "PositionToAPRS does not call posTempSlots");
    TEST_ASSERT_TRUE(t_tag != std::string::npos && o_tag != std::string::npos);
    TEST_ASSERT_TRUE_MESSAGE(call < t_tag && call < o_tag, "posTempSlots must run before the tags are formatted");
    // concept B.8: the sensor-state mask (NAN when absent) runs before the slots are filled
    const size_t mask = body.find("posTempReading(node_temp_ok, temp)");
    TEST_ASSERT_TRUE_MESSAGE(mask != std::string::npos && mask < call, "posTempReading must mask temp before posTempSlots");
    const size_t mask2 = body.find("posTempReading(node_temp2_ok, temp2)");
    TEST_ASSERT_TRUE_MESSAGE(mask2 != std::string::npos && mask2 < call, "posTempReading must mask temp2 before posTempSlots");
}

/* Concept B.8: presence is a runtime flag the driver sets with a good reading, not "sensor found". */
static void test_boot_window_zero_is_no_value(void)
{
    // ESP32 boot: node_temp is 0.0 (esp32_main.cpp) until the first BMx read ~62 s later, flag false
    TEST_ASSERT_TRUE(isnan(posTempReading(false, 0.0f)));
}

static void test_dropout_stale_value_is_no_value(void)
{
    // DS18B20 dropout: ds18_found cleared, old node_temp2 stays in memory, flag false
    TEST_ASSERT_TRUE(isnan(posTempReading(false, 21.5f)));
}

static void test_zero_celsius_reading_is_a_value(void)
{
    const float v = posTempReading(true, 0.0f);
    TEST_ASSERT_FALSE(isnan(v));
    TEST_ASSERT_EQUAL_FLOAT(0.0f, v);
    TEST_ASSERT_EQUAL_FLOAT(-3.5f, posTempReading(true, -3.5f));
}

static void test_swap_keeps_flags_per_value(void)
{
    // masked values travel with the swap: temp OK (0.0 C), temp2 missing -> /T= none, /O= 0.0
    float t = -1, o = -1;
    posTempSlots(true, posTempReading(true, 0.0f), posTempReading(false, 0.0f), &t, &o);
    TEST_ASSERT_TRUE(isnan(t));
    TEST_ASSERT_EQUAL_FLOAT(0.0f, o);
}

/* Driver pins: every writer of node_temp / node_temp2 maintains the flag. */
static std::string fnBody(const std::string &src, const char *sig)
{
    const size_t a = src.find(sig);
    TEST_ASSERT_TRUE_MESSAGE(a != std::string::npos, sig);
    const size_t b = src.find("\n}\n", a);
    return src.substr(a, b - a);
}

static void test_pin_flags_defined_and_declared(void)
{
    TEST_ASSERT_TRUE(repo_slurp("src/loop_functions.cpp").find("bool node_temp_ok = false;") != std::string::npos);
    TEST_ASSERT_TRUE(repo_slurp("src/loop_functions.cpp").find("bool node_temp2_ok = false;") != std::string::npos);
    const std::string h = repo_slurp("src/loop_functions_extern.h");
    TEST_ASSERT_TRUE(h.find("extern bool node_temp_ok;") != std::string::npos);
    TEST_ASSERT_TRUE(h.find("extern bool node_temp2_ok;") != std::string::npos);
    // the report path reads the same flag (boot window of the first APRS-IS report)
    TEST_ASSERT_TRUE(repo_slurp("src/aprs_is_client.cpp").find("posTempReading(node_temp_ok, meshcom_settings.node_temp)") != std::string::npos);
}

static void test_pin_bmx280_failed_read_clears_flag(void)
{
    const std::string s = repo_slurp("src/bmx280.cpp");
    const size_t nan = s.find("if(!tempOk)");
    TEST_ASSERT_TRUE(nan != std::string::npos);
    const std::string seg = s.substr(nan, 260);
    const size_t fb = seg.find("fTemp = 0.0;");
    const size_t no = seg.find("fTempOk = false;");
    const size_t yes = seg.find("fTempOk = true;");
    TEST_ASSERT_TRUE_MESSAGE(fb != std::string::npos && no != std::string::npos && yes != std::string::npos, "NaN branch / good branch must set fTempOk");
    TEST_ASSERT_TRUE_MESSAGE(fb < no && no < yes, "fTempOk=false belongs to the NaN fallback, true to the reading");
    // both mains hand the flag over together with the value
    // SENS-07: both mains share sensorReadBmxGroup() (src/sensor_refresh.cpp)
    // property: the flag follows the driver's own getTempOk() of the same read (a NaN read is the 0.0 fallback, not a reading)
    const std::string sr = repo_slurp("src/sensor_refresh.cpp");
    TEST_ASSERT_TRUE(sr.find("const bool bmx_good = getTempOk();") != std::string::npos);
    TEST_ASSERT_TRUE(sr.find("node_temp_ok = bmx_good;") != std::string::npos);
}

static void test_pin_boot_init_clears_flags(void)
{
    for(const char *f : {"src/esp32/esp32_main.cpp", "src/nrf52/nrf52_main.cpp"})
    {
        const std::string s = repo_slurp(f);
        const size_t a = s.find("meshcom_settings.node_temp2 = 0.0;");
        TEST_ASSERT_TRUE_MESSAGE(a != std::string::npos, f);
        const std::string seg = s.substr(a, 400);
        TEST_ASSERT_TRUE_MESSAGE(seg.find("node_temp_ok = false;") != std::string::npos, f);
        TEST_ASSERT_TRUE_MESSAGE(seg.find("node_temp2_ok = false;") != std::string::npos, f);
    }
}

static void test_pin_ds18_dropout_clears_flag(void)
{
    const std::string b = fnBody(repo_slurp("src/onewire_functions.cpp"), "bool loop_onewire_ds18()");
    size_t n = 0, pos = 0;
    while((pos = b.find("ds18_found = false;", pos)) != std::string::npos)
    {
        // property: every ds18_found=false (dropout, CRC error, no device) clears the flag within a few lines, directly or
        // through ds18Dropout(), which clears it unless another sensor's good outdoor temperature is current (below)
        const size_t flag = std::min(b.find("node_temp2_ok = false;", pos), b.find("ds18Dropout();", pos));
        TEST_ASSERT_TRUE_MESSAGE(flag != std::string::npos && flag - pos < 80, "ds18_found=false without node_temp2_ok=false");
        ++n;
        pos += 5;
    }
    TEST_ASSERT_TRUE_MESSAGE(n >= 5, "DS18B20 dropout sites changed, re-check the pin");
    TEST_ASSERT_TRUE(b.find("node_temp2_ok = true;") != std::string::npos);
    {
        // property: a dropout clears the flag unless another sensor's reading of TOUT is still fresh
        const std::string full = repo_slurp("src/onewire_functions.cpp");
        const size_t d = full.find("static void ds18Dropout(void)");
        TEST_ASSERT_TRUE(d != std::string::npos);
        const std::string db = full.substr(d, 200);
        TEST_ASSERT_TRUE(db.find("if(sensMayWrite(SENSQ_TOUT, false, (uint32_t)millis()))") != std::string::npos);
        TEST_ASSERT_TRUE(db.find("node_temp2_ok = false;") != std::string::npos);
    }
    // DHT: good read sets, NaN read and init clear
    const std::string s = repo_slurp("src/onewire_functions.cpp");
    TEST_ASSERT_TRUE(s.find("node_temp_ok = true;") != std::string::npos);
    TEST_ASSERT_TRUE(s.find("node_temp_ok = false;") != std::string::npos);
}

static void test_pin_nrf52_shtc3_and_lps22_set_flags(void)
{
    const std::string s = repo_slurp("src/nrf52/nrf52_main.cpp");
    const std::string shtc3 = fnBody(s, "void getTEMP(void)\n{");
    TEST_ASSERT_TRUE_MESSAGE(shtc3.find("node_temp2_ok = shtc3_read_ok") != std::string::npos, "SHTC3 (node_temp2) does not set node_temp2_ok");
    const std::string lps = fnBody(s, "void getPRESSURE(void)\n{");
    TEST_ASSERT_TRUE_MESSAGE(lps.find("node_temp_ok = temp_good;") != std::string::npos, "LPS22 (node_temp) does not set node_temp_ok");
    TEST_ASSERT_TRUE_MESSAGE(lps.find("node_temp_ok = false;") != std::string::npos, "LPS22 fallback 0 does not clear node_temp_ok");
}

static void test_pin_extudp_injection_sets_flags(void)
{
    const std::string b = fnBody(repo_slurp("src/extudp_functions.cpp"), "static void handleExternTelemetry(");
    const size_t t = b.find("node_temp = inputJson[\"temp\"]");
    const size_t t2 = b.find("node_temp2 = inputJson[\"temp2\"]");
    TEST_ASSERT_TRUE(t != std::string::npos && t2 != std::string::npos);
    const size_t f1 = b.find("node_temp_ok = inputJson[\"temp\"].is<float>();", t);
    const size_t f2 = b.find("node_temp2_ok = inputJson[\"temp2\"].is<float>();", t2);
    TEST_ASSERT_TRUE_MESSAGE(f1 != std::string::npos && f1 - t < 100, "injected temp does not set node_temp_ok");
    TEST_ASSERT_TRUE_MESSAGE(f2 != std::string::npos && f2 - t2 < 100, "injected temp2 does not set node_temp2_ok");
}

static void test_pin_other_writers_set_flag(void)
{
    const char *files[] = {"src/bme680.cpp", "src/loop_actions_common.cpp"};
    for(const char *f : files)
        // property: the writer sets the flag from the goodness of its own read (a NaN is no reading)
        TEST_ASSERT_TRUE_MESSAGE(repo_slurp(f).find("node_temp_ok = temp_good;") != std::string::npos, f);
    const std::string e = repo_slurp("src/sensor_refresh.cpp");   // SENS-07: shared BMx/AHT/SHT body of both mains
    TEST_ASSERT_TRUE(e.find("node_temp_ok = t_good;   // concept B.8: loopAHT20()") != std::string::npos);
    TEST_ASSERT_TRUE(e.find("node_temp2_ok = t_good;   // concept B.8: loopSHT21()") != std::string::npos);
}

// Concept B.8, advisor round 2: a failed SHT21 / AHT20 read returns false (no fresh value) and the caller clears the flag;
// before, loopSHT21() returned true after a readSample() error and loopAHT20() ignored getEvent().
static void test_pin_failed_reads_never_flag_a_reading(void)
{
    const std::string sht = repo_slurp("src/sht21.cpp");
    const size_t err = sht.find("wx.fail chip=sht21 why=read");
    TEST_ASSERT_TRUE(err != std::string::npos);
    TEST_ASSERT_TRUE_MESSAGE(sht.find("return false;", err) < sht.find("else", err), "sht21: readSample error must return false");
    TEST_ASSERT_TRUE_MESSAGE(repo_slurp("src/aht20.cpp").find("if(!aht.getEvent(&humidity, &temp))") != std::string::npos, "aht20: getEvent result checked");
    const std::string e = repo_slurp("src/sensor_refresh.cpp");   // SENS-07: shared BMx/AHT/SHT body of both mains
    // property: a failed read clears the flag unless another sensor's good reading of the quantity is still fresh
    TEST_ASSERT_TRUE(e.find("else if(bAHT20ON && aht20_found)   // failed read\n        sensDropStale(SENS_BIT(SENSQ_TEMP) | SENS_BIT(SENSQ_HUM), now);") != std::string::npos);
    TEST_ASSERT_TRUE(e.find("else if(bSHT21ON && sht21_found)   // failed read\n        sensDropStale(SENS_BIT(SENSQ_TOUT) | SENS_BIT(SENSQ_HUM), now);") != std::string::npos);
    const std::string x = repo_slurp("src/extudp_functions.cpp");
    TEST_ASSERT_TRUE(x.find("node_temp_ok = inputJson[\"temp\"].is<float>();") != std::string::npos);
    TEST_ASSERT_TRUE(x.find("node_temp2_ok = inputJson[\"temp2\"].is<float>();") != std::string::npos);
}

// TEMP-DISP-01: the displays (OLED, T114 WX page, web WX page, --wx) show "--" instead of a stale value.
static void test_reading_text_value(void)
{
    char b[12];
    TEST_ASSERT_EQUAL_STRING("21.5", tempReadingText(b, sizeof(b), true, 21.5f));
    TEST_ASSERT_EQUAL_STRING("-3.2", tempReadingText(b, sizeof(b), true, -3.2f));
    TEST_ASSERT_EQUAL_STRING("0.0", tempReadingText(b, sizeof(b), true, 0.0f));   // 0.0 C with ok is a reading
}

static void test_reading_text_no_reading(void)
{
    char b[12];
    TEST_ASSERT_EQUAL_STRING("--", tempReadingText(b, sizeof(b), false, 21.5f));   // stale value after a failed read
    TEST_ASSERT_EQUAL_STRING("--", tempReadingText(b, sizeof(b), true, NAN));
    char tiny[3];
    TEST_ASSERT_EQUAL_STRING("--", tempReadingText(tiny, sizeof(tiny), false, 1.0f));
}

// SHT21-TEMP-01: with only an SHT21 the I2C row shows its value, any other I2C sensor keeps the row
static void test_i2c_row_sht21_only(void)
{
    char b[12];
    TEST_ASSERT_EQUAL_STRING("21.5", i2cTempText(b, sizeof(b), false, true, false, 0.0f, true, 21.5f));
    TEST_ASSERT_EQUAL_STRING("--", i2cTempText(b, sizeof(b), false, true, true, 9.0f, false, 21.5f));    // failed SHT21 read
    TEST_ASSERT_EQUAL_STRING("19.0", i2cTempText(b, sizeof(b), true, true, true, 19.0f, true, 21.5f));   // BMx and SHT21
    TEST_ASSERT_EQUAL_STRING("--", i2cTempText(b, sizeof(b), true, true, false, 19.0f, true, 21.5f));    // BMx failed: no mix-up
    TEST_ASSERT_EQUAL_STRING("19.0", i2cTempText(b, sizeof(b), true, false, true, 19.0f, true, 3.0f));   // 1-Wire is not the I2C row
}

static void test_pin_displays_use_reading_text(void)
{
    const std::string oled = fnBody(repo_slurp("src/loop_functions.cpp"), "void sendDisplayWX()");
    TEST_ASSERT_TRUE_MESSAGE(oled.find("i2cTempText(ct, sizeof(ct), otherI2c, bSHT21ON, node_temp_ok, meshcom_settings.node_temp, node_temp2_ok, meshcom_settings.node_temp2)") != std::string::npos, "OLED");
    TEST_ASSERT_TRUE_MESSAGE(oled.find("TEMP : %.1f") == std::string::npos, "OLED prints node_temp raw");
    const std::string t114 = repo_slurp("src/nrf52/t114_wx_page.cpp");
    TEST_ASSERT_TRUE_MESSAGE(t114.find("tempReadingText(ct, sizeof(ct), node_temp_ok, meshcom_settings.node_temp)") != std::string::npos, "T114 temp");
    TEST_ASSERT_TRUE_MESSAGE(t114.find("tempReadingText(ct, sizeof(ct), node_temp2_ok, meshcom_settings.node_temp2)") != std::string::npos, "T114 temp2");
    TEST_ASSERT_TRUE_MESSAGE(t114.find("node_temp != 0.0f") == std::string::npos, "T114: 0.0 is a reading");
    TEST_ASSERT_TRUE_MESSAGE(t114.find("%.1f C\", meshcom_settings.node_temp") == std::string::npos, "T114 prints a temperature raw");
    const std::string web = repo_slurp("src/web_functions/web_page_wx.cpp");
    TEST_ASSERT_TRUE_MESSAGE(web.find("i2cTempText(ct, sizeof(ct), wxOtherTemp, wxSht, node_temp_ok, meshcom_settings.node_temp, node_temp2_ok, meshcom_settings.node_temp2)") != std::string::npos, "web temp");
    TEST_ASSERT_TRUE_MESSAGE(web.find("tempReadingText(ct2, sizeof(ct2), node_temp2_ok, meshcom_settings.node_temp2)") != std::string::npos, "web temp2");
    TEST_ASSERT_TRUE_MESSAGE(web.find("&deg;C</td></tr>\\n\", meshcom_settings.node_temp") == std::string::npos, "web prints a temperature raw");
    const std::string cmd = command_source();
    TEST_ASSERT_TRUE_MESSAGE(cmd.find("tempReadingText(ct, sizeof(ct), node_temp_ok, meshcom_settings.node_temp), meshcom_settings.node_tempi_off") != std::string::npos, "--wx temp");
    TEST_ASSERT_TRUE_MESSAGE(cmd.find("tempReadingText(ct2, sizeof(ct2), node_temp2_ok, meshcom_settings.node_temp2), meshcom_settings.node_tempo_off") != std::string::npos, "--wx temp2");
    TEST_ASSERT_TRUE_MESSAGE(cmd.find("...TEMP: %.1f") == std::string::npos, "--wx prints a temperature raw");
    TEST_ASSERT_TRUE_MESSAGE(repo_slurp("src/ble_wx_json.h").find("wdoc[\"TEMP\"] = jsonFinite(s.node_temp);") != std::string::npos, "BLE stays unchanged (operator 2026-12-17)");
}

// F10: ESP32 takes the short first telemetry steps (nRF52 has them), before the SOFTSER timing overrides them
static void test_pin_esp32_telemetry_fast_start(void)
{
    const std::string e = repo_slurp("src/esp32/esp32_main.cpp");
    const size_t a = e.find("akt_timer = telemetryStepMs(akt_timer, iNextTelemetry, tele_stalled);");
    const size_t b = e.find("akt_timer = 20 * 1000;");
    TEST_ASSERT_TRUE_MESSAGE(a != std::string::npos && b != std::string::npos && a < b, "no fast start before the SOFTSER override");
    TEST_ASSERT_TRUE_MESSAGE(e.find("tele_stalled = (iNextTelemetry == tele_step);") != std::string::npos, "a frame that was not built must stop the short steps");
}

// F10: unconfigured telemetry keeps the configured interval, configured telemetry reaches its first T# in short steps
static void test_telemetry_step(void)
{
    const uint32_t full = 900000;
    TEST_ASSERT_EQUAL_UINT32(TELE_FAST_MS, telemetryStepMs(full, 0, false));
    TEST_ASSERT_EQUAL_UINT32(TELE_FAST_MS, telemetryStepMs(full, 4, false));
    TEST_ASSERT_EQUAL_UINT32(full, telemetryStepMs(full, 5, false));

    // the loop's bookkeeping: a frame advances the counter, no frame (off, not configured) leaves it
    for (bool configured : {false, true})
    {
        int next = 0;
        bool stalled = false;
        uint32_t t = 0;
        int attempts = 0;
        while (t <= 3600000 && next < 5)
        {
            const int before = next;
            next += configured ? 1 : 0;
            stalled = (next == before);
            attempts++;
            t += telemetryStepMs(full, next, stalled);
        }
        if (configured)
            TEST_ASSERT_EQUAL_UINT32(4 * TELE_FAST_MS + full, t);   // the fifth frame (first T#) left after 4 short steps
        else
            TEST_ASSERT_EQUAL_MESSAGE(5, attempts, "unconfigured: one attempt per interval, not every 15 s");
    }
}

// F8: the T-Connect Pro starts the sensor bus on its own pins (39/40) before the first I2C user
static void test_pin_t_connect_pro_wire(void)
{
    const std::string e = repo_slurp("src/esp32/esp32_main.cpp");
    const size_t w = e.find("Wire.begin(I2C_SDA, I2C_SCL);");
    TEST_ASSERT_TRUE(w != std::string::npos);
    const size_t guard = e.rfind("#if", w);
    TEST_ASSERT_TRUE_MESSAGE(e.substr(guard, w - guard).find("BOARD_T_CONNECT_PRO") == std::string::npos, "T-Connect Pro left out of Wire.begin");
    for(const char *user : {"setupBMX280(true);", "setupBME680();", "setupMCP23017();", "bootINA226();"})
        TEST_ASSERT_TRUE_MESSAGE(w < e.find(user), user);
    const std::string c = repo_slurp("variants/LilyGo_T_Connect_Pro/configuration.h");
    TEST_ASSERT_TRUE(c.find("#define I2C_SDA                     (39)") != std::string::npos);
    TEST_ASSERT_TRUE(c.find("#define I2C_SCL                     (40)") != std::string::npos);
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_swap_off_is_identity);
    RUN_TEST(test_swap_on_exchanges);
    RUN_TEST(test_swap_on_without_ds18b20);
    RUN_TEST(test_both_zero);
    RUN_TEST(test_negative_values);
    RUN_TEST(test_nan_passes_through);
    RUN_TEST(test_encoder_calls_helper_before_tags);
    RUN_TEST(test_boot_window_zero_is_no_value);
    RUN_TEST(test_dropout_stale_value_is_no_value);
    RUN_TEST(test_zero_celsius_reading_is_a_value);
    RUN_TEST(test_swap_keeps_flags_per_value);
    RUN_TEST(test_pin_flags_defined_and_declared);
    RUN_TEST(test_pin_bmx280_failed_read_clears_flag);
    RUN_TEST(test_pin_boot_init_clears_flags);
    RUN_TEST(test_pin_ds18_dropout_clears_flag);
    RUN_TEST(test_pin_nrf52_shtc3_and_lps22_set_flags);
    RUN_TEST(test_pin_extudp_injection_sets_flags);
    RUN_TEST(test_pin_other_writers_set_flag);
    RUN_TEST(test_pin_failed_reads_never_flag_a_reading);
    RUN_TEST(test_reading_text_value);
    RUN_TEST(test_reading_text_no_reading);
    RUN_TEST(test_i2c_row_sht21_only);
    RUN_TEST(test_pin_displays_use_reading_text);
    RUN_TEST(test_pin_esp32_telemetry_fast_start);
    RUN_TEST(test_telemetry_step);
    RUN_TEST(test_pin_t_connect_pro_wire);
    return UNITY_END();
}
