// EORA-TX-01: oscillator selection of the EoRa-S3-400TB (src/radio_osc_select.h) and source pins of the
// hardware path, which has no native harness (RadioLib, SPI).
//
//   pio test -e native_radio_osc

#include <unity.h>

#include <dirent.h>
#include <string>

#include <radio_osc_select.h>

#include "../support/repo_file.h"

void setUp(void) {}
void tearDown(void) {}

static const RadioOscOutcome SKIP = {false, false};
static const RadioOscOutcome OK_ = {true, true};
static const RadioOscOutcome FAIL_ = {true, false};

static void expect(const RadioOscProbes &p, bool today, uint16_t mv, RadioOscWhy why)
{
    const RadioOscChoice c = radioOscSelect(p);
    TEST_ASSERT_EQUAL_INT(today, c.today_call);
    TEST_ASSERT_EQUAL_UINT16(mv, c.mv);
    TEST_ASSERT_EQUAL_STRING(radioOscWhyWord(why), radioOscWhyWord(c.why));
}

// The four rows of the table in the handover.
static void test_row_both_ok_is_crystal(void)
{
    expect({{OK_, SKIP, SKIP}, OK_, SKIP}, false, 0, ROSC_WHY_XTAL_OK);
}

static void test_row_only_crystal_ok(void)
{
    expect({{OK_, SKIP, SKIP}, FAIL_, SKIP}, false, 0, ROSC_WHY_XTAL_OK);
}

static void test_row_tcxo_module(void)
{
    expect({{FAIL_, FAIL_, FAIL_}, OK_, SKIP}, false, 1600, ROSC_WHY_XTAL_FAIL);
    expect({{FAIL_, FAIL_, FAIL_}, FAIL_, OK_}, false, 2200, ROSC_WHY_XTAL_FAIL);
}

static void test_row_both_fail_is_todays_call(void)
{
    expect({{FAIL_, FAIL_, FAIL_}, FAIL_, FAIL_}, true, 1600, ROSC_WHY_BOTH_FAIL);
}

static void test_crystal_fails_once_then_passes(void)
{
    const RadioOscProbes p = {{FAIL_, OK_, SKIP}, OK_, SKIP};
    expect(p, false, 0, ROSC_WHY_XTAL_OK);
    TEST_ASSERT_FALSE(radioOscNeedXtalProbe(p));
}

static void test_crystal_probe_count(void)
{
    RadioOscProbes p = {};
    int n = 0;
    while (radioOscNeedXtalProbe(p) && n < 10)
        p.xtal[n++] = FAIL_;
    TEST_ASSERT_EQUAL_INT(3, n);

    RadioOscProbes first = {};
    TEST_ASSERT_TRUE(radioOscNeedXtalProbe(first));
    first.xtal[0] = OK_;
    TEST_ASSERT_FALSE(radioOscNeedXtalProbe(first));
}

static void test_tcxo22_only_after_both_failed(void)
{
    TEST_ASSERT_TRUE(radioOscNeedTcxo22({{FAIL_, FAIL_, FAIL_}, FAIL_, SKIP}));
    TEST_ASSERT_FALSE(radioOscNeedTcxo22({{FAIL_, FAIL_, FAIL_}, OK_, SKIP}));
    TEST_ASSERT_FALSE(radioOscNeedTcxo22({{OK_, SKIP, SKIP}, FAIL_, SKIP}));
    TEST_ASSERT_FALSE(radioOscNeedTcxo22({{FAIL_, OK_, SKIP}, FAIL_, SKIP}));
}

static void test_probe_error_mask(void)
{
    TEST_ASSERT_TRUE(radioOscProbeOk(0, 0));
    TEST_ASSERT_FALSE(radioOscProbeOk(0, 32));    // oscillator did not start
    TEST_ASSERT_FALSE(radioOscProbeOk(0, 64));    // PLL lock
    TEST_ASSERT_FALSE(radioOscProbeOk(0, 4));     // PLL calibration
    TEST_ASSERT_TRUE(radioOscProbeOk(0, 1));      // RC64k calibration: not an oscillator question
    TEST_ASSERT_TRUE(radioOscProbeOk(0, 256));    // PA ramp
    TEST_ASSERT_FALSE(radioOscProbeOk(-705, 0));  // BUSY timeout
    TEST_ASSERT_FALSE(radioOscProbeOk(-707, 0));  // SPI command failed
}

static void test_todays_call_mode(void)
{
    TEST_ASSERT_EQUAL_UINT16(1600, radioOscTodayMv(false, 32));
    TEST_ASSERT_EQUAL_UINT16(1600, radioOscTodayMv(true, 0));
    TEST_ASSERT_EQUAL_UINT16(1600, radioOscTodayMv(true, 64));
    TEST_ASSERT_EQUAL_UINT16(0, radioOscTodayMv(true, 32));   // RadioLib fell back to crystal mode
}

static void test_why_words_and_levels(void)
{
    TEST_ASSERT_EQUAL_STRING("xtal_ok", radioOscWhyWord(ROSC_WHY_XTAL_OK));
    TEST_ASSERT_EQUAL_STRING("xtal_fail", radioOscWhyWord(ROSC_WHY_XTAL_FAIL));
    TEST_ASSERT_EQUAL_STRING("both_fail", radioOscWhyWord(ROSC_WHY_BOTH_FAIL));
    TEST_ASSERT_EQUAL_STRING("no_chip", radioOscWhyWord(ROSC_WHY_NO_CHIP));
    TEST_ASSERT_EQUAL_STRING("begin_fail", radioOscWhyWord(ROSC_WHY_BEGIN_FAIL));
    TEST_ASSERT_EQUAL_STRING("command", radioOscWhyWord(ROSC_WHY_COMMAND));
    TEST_ASSERT_TRUE(radioOscWhyIsError(ROSC_WHY_BOTH_FAIL));
    TEST_ASSERT_TRUE(radioOscWhyIsError(ROSC_WHY_NO_CHIP));
    TEST_ASSERT_TRUE(radioOscWhyIsError(ROSC_WHY_BEGIN_FAIL));
    TEST_ASSERT_FALSE(radioOscWhyIsError(ROSC_WHY_XTAL_OK));
    TEST_ASSERT_FALSE(radioOscWhyIsError(ROSC_WHY_COMMAND));
}

// ---- source pins ------------------------------------------------------------------------------------

static std::string slurpLf(const char *rel)
{
    std::string s = repo_slurp(rel);
    for (size_t at = s.find('\r'); at != std::string::npos; at = s.find('\r', at))
        s.erase(at, 1);
    return s;
}

// Body of the function whose definition starts with `sig`: from there to the first "\n}\n".
static std::string fnBody(const std::string &src, const char *sig)
{
    const size_t at = src.find(sig);
    TEST_ASSERT_TRUE_MESSAGE(at != std::string::npos, sig);
    const size_t end = src.find("\n}\n", at);
    TEST_ASSERT_TRUE_MESSAGE(end != std::string::npos, sig);
    return src.substr(at, end - at);
}

static size_t after(const std::string &s, const char *needle, size_t from)
{
    const size_t at = s.find(needle, from);
    TEST_ASSERT_TRUE_MESSAGE(at != std::string::npos, needle);
    return at;
}

static void test_pin_only_eora_takes_the_new_begin(void)
{
    const std::string body = fnBody(slurpLf("src/esp32/esp32_main.cpp"), "int loraChipBegin(void)\n{");
    const char *expected =
        "int loraChipBegin(void)\n"
        "{\n"
        "    #if defined(BOARD_E220)\n"
        "        return radio.begin(434.0F, 125.0F, 9, 7, SYNC_WORD_SX127x, 10, LORA_PREAMBLE_LENGTH, /*float tcxoVoltage = 0*/ 1.6F, /*bool useRegulatorLDO = false*/ false);\n"
        "    #elif defined(EXTERNAL_RADIO)\n"
        "        return RADIOLIB_ERR_NONE;   // the bridge owns the RF chip\n"
        "    #elif defined(BOARD_T_ETH_ELITE)\n"
        "        int state = radio.begin(433.175);\n"
        "        const int dio2 = radio.setDio2AsRfSwitch(true);\n"
        "        const int tcxo = radio.setTCXO(1.8);\n"
        "        if(state == RADIOLIB_ERR_NONE) state = dio2;\n"
        "        if(state == RADIOLIB_ERR_NONE) state = tcxo;\n"
        "        return state;\n"
        "    #elif defined(BOARD_EORA_S3_400TB)\n"
        "        return radioOscBegin();   // EORA-TX-01: detects crystal or TCXO once per start\n"
        "    #else\n"
        "        return radio.begin(433.175);\n"
        "    #endif";
    TEST_ASSERT_EQUAL_STRING(expected, body.c_str());
}

static void test_pin_loop_hooks(void)
{
    const std::string src = slurpLf("src/esp32/esp32_main.cpp");
    const std::string loop = fnBody(src, "void esp32loop()\n{");
    after(loop, "radioOscService(millis());", 0);
    TEST_ASSERT_TRUE(loop.find("radioOscService(") < after(loop, "\n    if(bRadio)\n", 0));
    const std::string tx = fnBody(src, "static void loraTxStep(bool fromWait)\n{");
    const size_t done = after(tx, "radio.finishTransmit();", 0);
    const size_t hook = after(tx, "radioOscTxDone();", done);
    TEST_ASSERT_TRUE(hook < after(tx, "mc5PhaseBegin()", done));
}

static void test_pin_low_level_only_on_eora(void)
{
    TEST_ASSERT_TRUE(slurpLf("platformio.ini").find("RADIOLIB_LOW_LEVEL") == std::string::npos);
    DIR *d = opendir(repo_path("variants").c_str());
    TEST_ASSERT_NOT_NULL(d);
    int seen = 0;
    for (struct dirent *e = readdir(d); e != NULL; e = readdir(d))
    {
        const std::string name = e->d_name;
        if (name[0] == '.')
            continue;
        std::string ini;
        if (!repo_try_slurp(("variants/" + name + "/platformio.ini").c_str(), ini))
            continue;
        seen++;
        const bool has = ini.find("-D RADIOLIB_LOW_LEVEL=1") != std::string::npos;
        TEST_ASSERT_EQUAL_INT_MESSAGE(name == "EoRa-S3-400TB", has, name.c_str());
    }
    closedir(d);
    TEST_ASSERT_TRUE(seen > 10);
}

static void test_pin_set_restores_the_radio(void)
{
    const std::string set = fnBody(slurpLf("src/esp32/radio_osc.cpp"), "RadioOscRes radioOscSet(RadioOscReq req)\n{");
    const size_t disarm = after(set, "if (!loraRxDisarmForScan())", 0);
    const size_t busy = after(set, "return ROSC_SET_BUSY;", disarm);
    const size_t extras = after(set, "loraApplyChipExtras()", busy);
    const size_t setchip = after(set, "lora_setchip_meshcom()", extras);
    const size_t rearm = after(set, "loraRxRearmAfterScan()", setchip);
    // no way out between a successful disarm and the re-arm
    const size_t out = set.find("return", busy + 6);
    TEST_ASSERT_TRUE(out != std::string::npos && out > rearm);
}

static void test_pin_detection_starts_with_todays_call(void)
{
    const std::string src = slurpLf("src/esp32/radio_osc.cpp");
    const std::string detect = fnBody(src, "static int16_t oscDetect(void)\n{");
    const size_t first = after(detect, "radio.begin(433.175);", 0);
    TEST_ASSERT_TRUE(first < after(detect, "oscDetectProbe(", 0));
    TEST_ASSERT_TRUE(first < after(detect, "oscBeginCurrent()", 0));
    TEST_ASSERT_TRUE(detect.find("oscBegin(") == std::string::npos);
}

// No bench board is an EoRa: the order of the steps that decide a probe is pinned here.
static void test_pin_probe_order(void)
{
    const std::string src = slurpLf("src/esp32/radio_osc.cpp");
    const std::string probe = fnBody(src, "static OscProbe oscProbe(uint16_t mv, uint8_t n)\n{");
    size_t at = after(probe, "p.rc = radio.reset();", 0);
    at = after(probe, "delay(ROSC_PAUSE_MS);", at);
    at = after(probe, "p.rc = radio.setTCXO(mv / 1000.0F);", at);
    at = after(probe, "p.rc = radio.clearDeviceErrors();", at);
    at = after(probe, "p.rc = oscCalibrate(&p.cal_us);", at);
    at = after(probe, "radio.standby();", at);
    at = after(probe, "p.err = radio.getDeviceErrors();", at);
    after(probe, "p.ok = radioOscProbeOk(p.rc, p.err);", at);
    after(src, "ROSC_PAUSE_MS = 50;", 0);
    after(src, "ROSC_CAL_TIMEOUT_US = 100000;", 0);
    const std::string cal = fnBody(src, "static int16_t oscCalibrate(uint32_t *cal_us)\n{");
    at = after(cal, "while (mod->hal->digitalRead(mod->getGpio()))", 0);
    at = after(cal, "if ((uint32_t)(micros() - t0) >= ROSC_CAL_TIMEOUT_US)", at);
    at = after(cal, "return RADIOLIB_ERR_SPI_CMD_TIMEOUT;", at);
    after(cal, "return mod->SPIcheckStream();", at);
}

static void test_pin_forced_begin_needs_a_passed_probe(void)
{
    const std::string set = fnBody(slurpLf("src/esp32/radio_osc.cpp"), "RadioOscRes radioOscSet(RadioOscReq req)\n{");
    after(set, "if (s_osc.forced.ok)\n        {\n            rc = oscBegin(want);", 0);
    TEST_ASSERT_TRUE(set.find("oscBegin(want)") == set.rfind("oscBegin("));
    // a radio that did not come back is never reported as "back in the old mode"
    const size_t rearm = after(set, "if (!loraRxRearmAfterScan())", 0);
    after(set, "if (!up)\n        res = ROSC_SET_DOWN;", rearm);
}

static void test_pin_fallback_and_single_detection(void)
{
    const std::string src = slurpLf("src/esp32/radio_osc.cpp");
    const std::string cur = fnBody(src, "static int16_t oscBeginCurrent(void)\n{");
    size_t at = after(cur, "s_osc.rc = oscBegin(s_osc.mv);", 0);
    at = after(cur, "s_osc.why = ROSC_WHY_BEGIN_FAIL;", at);
    after(cur, "oscBeginToday();", at);
    const std::string begin = fnBody(src, "int radioOscBegin(void)\n{");
    at = after(begin, "if (s_detected)\n        return oscBeginCurrent();", 0);
    at = after(begin, "s_detected = true;", at);
    after(begin, "return oscDetect();", at);
}

// RadioLib closes the SPI bus after "chip not found"; without the board's pins the next begin() cannot work.
static void test_pin_spi_pins_before_every_begin(void)
{
    const std::string src = slurpLf("src/esp32/radio_osc.cpp");
    after(src, "SPI.begin(RADIO_SCLK_PIN, RADIO_MISO_PIN, RADIO_MOSI_PIN);", 0);
    int begins = 0;
    for (size_t at = src.find("radio.begin("); at != std::string::npos; at = src.find("radio.begin(", at + 1))
    {
        const size_t line = src.rfind('\n', at) + 1;
        if (src.compare(line, 2, "//") == 0 || src.find("//", line) < at)
            continue;   // a comment
        begins++;
        const size_t prev = src.rfind('\n', line - 2) + 1;
        TEST_ASSERT_EQUAL_STRING("    oscSpiUp();\n", src.substr(prev, line - prev).c_str());
    }
    TEST_ASSERT_EQUAL_INT(3, begins);
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_row_both_ok_is_crystal);
    RUN_TEST(test_row_only_crystal_ok);
    RUN_TEST(test_row_tcxo_module);
    RUN_TEST(test_row_both_fail_is_todays_call);
    RUN_TEST(test_crystal_fails_once_then_passes);
    RUN_TEST(test_crystal_probe_count);
    RUN_TEST(test_tcxo22_only_after_both_failed);
    RUN_TEST(test_probe_error_mask);
    RUN_TEST(test_todays_call_mode);
    RUN_TEST(test_why_words_and_levels);
    RUN_TEST(test_pin_only_eora_takes_the_new_begin);
    RUN_TEST(test_pin_loop_hooks);
    RUN_TEST(test_pin_low_level_only_on_eora);
    RUN_TEST(test_pin_set_restores_the_radio);
    RUN_TEST(test_pin_detection_starts_with_todays_call);
    RUN_TEST(test_pin_probe_order);
    RUN_TEST(test_pin_forced_begin_needs_a_passed_probe);
    RUN_TEST(test_pin_fallback_and_single_detection);
    RUN_TEST(test_pin_spi_pins_before_every_begin);
    return UNITY_END();
}
