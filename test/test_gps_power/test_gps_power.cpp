// W8 (docs/campaign-g9-hn-20261217.md): generic GPS power-off. Source pins:
//   a) `--gps off` / `--gps reset` call WZ_GPS_Deactivate()/WZ_GPS_Reset() on every board (no #if exclusion list)
//   b) WZ_GPS_Deactivate()/WZ_GPS_Reset() hold no BOARD_ macro: the variant's configuration.h says how
//      its GPS is switched off (GPS_POWER_PIN, GPS_STANDBY_PIN or GPS_POWER_PMU)
//   c) in-scope variants define exactly one method, the others none
//   d) `--gps on` powers the GPS back on on every board with a switch (also non-ENABLE_GPS: FakeTec)
//   e) V4 keeps its old reset sequence (no off-pulse), the 1 W keeps its 200 ms power cycle: opt-in GPS_POWER_CYCLE_MS
//   f) every power cut releases the UART TX line; nRF52 closes Serial1 only when it is open
//   g) FakeTec P0.24: configuration.h literal and variant.h GPS_EN_PIN agree (static_assert in pin_board.cpp)
//   h) without a supply switch: u-blox is put to sleep over the UART and woken again, the answer says what happened
//
//   pio test -e native -f test_gps_power

#include <unity.h>

#include <string>
#include <vector>

#include "../../src/gps_power.h"

#include "../support/repo_file.h"
#include "../support/command_source.h"

void setUp(void) {}
void tearDown(void) {}

// body of a free function: from its definition line to the first "\n}\n"
static std::string fnBody(const std::string &src, const char *sig)
{
    size_t a = src.find(sig);
    TEST_ASSERT_TRUE_MESSAGE(a != std::string::npos, sig);
    size_t b = src.find("\n}\n", a);
    TEST_ASSERT_TRUE(b != std::string::npos);
    return src.substr(a, b - a);
}

static bool hasPpExclusionBefore(const std::string &b, const char *call)
{
    size_t c = b.find(call);
    TEST_ASSERT_TRUE_MESSAGE(c != std::string::npos, call);
    // any preprocessor conditional between the handler start and the call
    return b.substr(0, c).find("#if") != std::string::npos;
}

static void test_gps_off_calls_deactivate_unconditionally(void)
{
    std::string b = command_handler("gps off");
    TEST_ASSERT_FALSE_MESSAGE(hasPpExclusionBefore(b, "WZ_GPS_Deactivate()"), "gps off: #if before WZ_GPS_Deactivate()");
}

static void test_gps_reset_calls_reset_unconditionally(void)
{
    std::string b = command_handler("gps reset");
    TEST_ASSERT_FALSE_MESSAGE(hasPpExclusionBefore(b, "WZ_GPS_Reset()"), "gps reset: #if before WZ_GPS_Reset()");
}

static void test_generic_functions_have_no_board_macro(void)
{
    std::string g = repo_slurp("src/gps_functions.cpp");
    const char *sigs[] = {"void WZ_GPS_Deactivate() {", "void WZ_GPS_Reset() {"};
    for (const char *s : sigs)
    {
        std::string body = fnBody(g, s);
        TEST_ASSERT_TRUE_MESSAGE(body.find("BOARD_") == std::string::npos, s);
        TEST_ASSERT_TRUE_MESSAGE(body.find("USE_HELTEC") == std::string::npos, s);
    }
}

static int methods(const char *variant)
{
    std::string h = repo_slurp((std::string("variants/") + variant + "/configuration.h").c_str());
    const char *keys[] = {"GPS_POWER_PIN", "GPS_STANDBY_PIN", "GPS_POWER_PMU"};
    int n = 0;
    for (const char *k : keys)
    {
        size_t pos = 0;
        std::string needle = std::string("#define ") + k;
        while ((pos = h.find(needle, pos)) != std::string::npos)
        {
            // a real define: at the start of a line (after optional blanks), name ends the token
            size_t ls = h.rfind('\n', pos);
            ls = (ls == std::string::npos) ? 0 : ls + 1;
            bool atStart = h.substr(ls, pos - ls).find_first_not_of(" \t") == std::string::npos;
            char nx = h[pos + needle.size()];
            if (atStart && (nx == ' ' || nx == '\t' || nx == '\n' || nx == '\r'))
                n++;
            pos += needle.size();
        }
    }
    return n;
}

static void test_in_scope_variants_define_one_method(void)
{
    const char *v[] = {"LilyGo_T-Beam-1W", "heltec_wifi_lora_32_V4", "heltec_t114", "faketec_v4",
                       "ttgo_tbeam", "ttgo_tbeam_SX1262", "ttgo_tbeam_SX1268",
                       "t_deck_pro", "t_echo", "ttgo_tbeam_supreme"};
    for (const char *s : v)
        TEST_ASSERT_EQUAL_INT_MESSAGE(1, methods(s), s);
}

static void test_out_of_scope_variants_define_none(void)
{
    const char *v[] = {"wiscore_rak4631", "t_deck", "t_deck_plus",
                       "heltec_wireless_tracker", "heltec_wifi_lora_32_V3", "heltec_wifi_lora_32_V2",
                       "vision-master-e213", "vision-master-e290"};
    for (const char *s : v)
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, methods(s), s);
}

// ---- rework items (advisor list) -------------------------------------------------------------------------------

static std::string cfg(const char *variant)
{
    return repo_slurp((std::string("variants/") + variant + "/configuration.h").c_str());
}

// value of a `#define NAME value` line (first token after the name), "" when not defined at a line start
static std::string defineValue(const std::string &h, const char *name)
{
    std::string needle = std::string("#define ") + name;
    size_t pos = 0;
    while ((pos = h.find(needle, pos)) != std::string::npos)
    {
        size_t ls = h.rfind('\n', pos);
        ls = (ls == std::string::npos) ? 0 : ls + 1;
        char nx = h[pos + needle.size()];
        if (h.substr(ls, pos - ls).find_first_not_of(" \t") == std::string::npos && (nx == ' ' || nx == '\t'))
        {
            size_t a = h.find_first_not_of(" \t", pos + needle.size());
            size_t e = h.find_first_of(" \t\r\n", a);
            return h.substr(a, e - a);
        }
        pos += needle.size();
    }
    return "";
}

// the preprocessor line (#if/#elif) that governs the first occurrence of `what` in `body`
static std::string governingIf(const std::string &body, const char *what)
{
    size_t c = body.find(what);
    TEST_ASSERT_TRUE_MESSAGE(c != std::string::npos, what);
    size_t i = body.rfind("#if", c);
    TEST_ASSERT_TRUE_MESSAGE(i != std::string::npos, what);
    size_t e = body.find('\n', i);
    return body.substr(i, e - i);
}

static std::string noComments(const std::string &in)
{
    std::string out;
    size_t i = 0;
    while (i < in.size())
    {
        size_t e = in.find('\n', i);
        if (e == std::string::npos) e = in.size();
        std::string line = in.substr(i, e - i);
        size_t c = line.find("//");
        out += (c == std::string::npos ? line : line.substr(0, c)) + "\n";
        i = e + 1;
    }
    return out;
}

static void test_gps_on_repowers_non_enable_gps_boards(void)
{
    std::string cmd = command_source();
    std::string body = noComments(fnBody(cmd, "static void tg_post_gps_on()"));
    TEST_ASSERT_TRUE_MESSAGE(body.find("WZ_GPS_Reset()") != std::string::npos, "tg_post_gps_on must reach WZ_GPS_Reset()");
    // ENABLE_GPS builds re-power through WZ_GPS_Init() (gpsInitDone=false); the others need the direct call
    TEST_ASSERT_TRUE_MESSAGE(governingIf(body, "WZ_GPS_Reset()").find("ENABLE_GPS") != std::string::npos,
                             "the direct WZ_GPS_Reset() belongs to the non-ENABLE_GPS builds");
    TEST_ASSERT_TRUE_MESSAGE(body.find("gpsInitDone = false;") != std::string::npos, "gpsInitDone stays");
}

static void test_v4_keeps_old_reset_sequence(void)
{
    std::string v4 = cfg("heltec_wifi_lora_32_V4");
    TEST_ASSERT_EQUAL_STRING("HV4_GPS_EN_ACTIVE", defineValue(v4, "GPS_POWER_ON").c_str());
    TEST_ASSERT_EQUAL_STRING("1000", defineValue(v4, "GPS_POWER_SETTLE_MS").c_str());
    TEST_ASSERT_EQUAL_STRING("150", defineValue(v4, "GPS_RESET_MS").c_str());
    TEST_ASSERT_EQUAL_STRING_MESSAGE("", defineValue(v4, "GPS_POWER_CYCLE_MS").c_str(), "V4 has no off-pulse");
    // the generic Reset has no unconditional off-pulse: V4 (and every board without the define) goes straight to "on"
    std::string body = noComments(fnBody(repo_slurp("src/gps_functions.cpp"), "void WZ_GPS_Reset() {"));
    TEST_ASSERT_TRUE_MESSAGE(body.find("delay(200)") == std::string::npos, "hard-coded 200 ms off-pulse in WZ_GPS_Reset()");
}

static void test_1w_keeps_power_cycle_and_reset_cycle_is_opt_in(void)
{
    TEST_ASSERT_EQUAL_STRING("200", defineValue(cfg("LilyGo_T-Beam-1W"), "GPS_POWER_CYCLE_MS").c_str());
    TEST_ASSERT_EQUAL_STRING("", defineValue(cfg("heltec_t114"), "GPS_POWER_CYCLE_MS").c_str());
    TEST_ASSERT_EQUAL_STRING("", defineValue(cfg("faketec_v4"), "GPS_POWER_CYCLE_MS").c_str());
    std::string body = fnBody(repo_slurp("src/gps_functions.cpp"), "void WZ_GPS_Reset() {");
    TEST_ASSERT_TRUE_MESSAGE(body.find("GPS_POWER_CYCLE_MS") != std::string::npos, "Reset uses GPS_POWER_CYCLE_MS");
    TEST_ASSERT_TRUE_MESSAGE(body.find("delay(200)") == std::string::npos, "no hard-coded off-pulse");
    TEST_ASSERT_TRUE_MESSAGE(governingIf(body, "GPS_POWER_CYCLE_MS").find("defined(GPS_POWER_CYCLE_MS)") != std::string::npos,
                             "the off-pulse is compiled only where GPS_POWER_CYCLE_MS is defined");
}

static void test_serial1_end_is_guarded(void)
{
    std::string body = noComments(fnBody(repo_slurp("src/gps_functions.cpp"), "void WZ_GPS_Deactivate() {"));
    size_t pos = 0;
    int n = 0;
    while ((pos = body.find("Serial1.end()", pos)) != std::string::npos)
    {
        TEST_ASSERT_TRUE_MESSAGE(pos >= 13 && body.compare(pos - 13, 13, "if (Serial1) ") == 0,
                                 "Serial1.end() without the `if (Serial1)` guard (hangs on a closed port)");
        n++;
        pos += 13;
    }
    TEST_ASSERT_TRUE_MESSAGE(n >= 1, "nRF52 power cut closes Serial1");
    // every power cut, not only the standby one: the governing condition names all three methods
    std::string g = governingIf(body, "if (Serial1) Serial1.end();");
    TEST_ASSERT_TRUE(g.find("GPS_STANDBY_PIN") != std::string::npos);
    TEST_ASSERT_TRUE(g.find("GPS_POWER_PIN") != std::string::npos);
    TEST_ASSERT_TRUE(g.find("GPS_POWER_PMU") != std::string::npos);
}

static void test_tx_released_on_every_power_cut(void)
{
    std::string body = fnBody(repo_slurp("src/gps_functions.cpp"), "void WZ_GPS_Deactivate() {");
    std::string g = governingIf(body, "pinMode(GPS_TX_PIN, INPUT);");
    TEST_ASSERT_TRUE_MESSAGE(g.find("GPS_POWER_PMU") != std::string::npos, "TX release must cover PMU boards (T-Beam)");
    TEST_ASSERT_TRUE_MESSAGE(g.find("GPS_POWER_PIN") != std::string::npos, "TX release must cover pin boards");
}

static void test_faketec_uart_reattached_on_power_on(void)
{
    std::string body = fnBody(repo_slurp("src/gps_functions.cpp"), "void WZ_GPS_Reset() {");
    size_t b = body.find("Serial1.begin(");
    TEST_ASSERT_TRUE_MESSAGE(b != std::string::npos, "Reset re-opens Serial1 on nRF52 boards without WZ_GPS_Init()");
    std::string g = governingIf(body, "Serial1.begin(");
    TEST_ASSERT_TRUE(g.find("NRF52_SERIES") != std::string::npos);
    TEST_ASSERT_TRUE_MESSAGE(g.find("ENABLE_GPS") != std::string::npos, "ENABLE_GPS builds re-open in WZ_GPS_Init()");
}

static void test_faketec_gps_pin_matches_variant_h(void)
{
    std::string vh = repo_slurp("variants/faketec_v4/variant.h");
    size_t a = vh.find("GPS_EN_PIN = ");
    TEST_ASSERT_TRUE(a != std::string::npos);
    std::string num = vh.substr(a + 13, vh.find(';', a) - (a + 13));
    TEST_ASSERT_EQUAL_STRING(num.c_str(), defineValue(cfg("faketec_v4"), "GPS_POWER_PIN").c_str());
    std::string pb = repo_slurp("src/pin_board.cpp");
    size_t s = pb.find("static_assert(GPS_POWER_PIN == GPS_EN_PIN");
    TEST_ASSERT_TRUE_MESSAGE(s != std::string::npos, "pin_board.cpp: static_assert(GPS_POWER_PIN == GPS_EN_PIN, ...)");
    size_t i = pb.rfind("#if", s);
    TEST_ASSERT_TRUE_MESSAGE(pb.substr(i, pb.find('\n', i) - i).find("BOARD_FAKETEC_V4") != std::string::npos,
                             "static_assert under the FakeTec build");
}

// ---- no supply switch: sleep command, wake, answer -------------------------------------------------------------

static void test_off_state(void)
{
    TEST_ASSERT_EQUAL_INT(GPS_OFF_CUT, gpsOffState(true, false, false, false));
    TEST_ASSERT_EQUAL_INT(GPS_OFF_ASLEEP, gpsOffState(false, false, true, true));    // u-blox went quiet
    TEST_ASSERT_EQUAL_INT(GPS_OFF_RUNS, gpsOffState(false, false, true, false));     // u-blox still sends
    TEST_ASSERT_EQUAL_INT(GPS_OFF_ASLEEP, gpsOffState(false, true, false, false));   // L76K standby pin
    TEST_ASSERT_EQUAL_INT(GPS_OFF_RUNS, gpsOffState(false, true, true, false));      // pin does nothing on u-blox
    TEST_ASSERT_EQUAL_INT(GPS_OFF_RUNS, gpsOffState(false, false, false, false));
    TEST_ASSERT_EQUAL_STRING("GPS: module off", gpsOffText(GPS_OFF_CUT));
    TEST_ASSERT_EQUAL_STRING("GPS: module asleep", gpsOffText(GPS_OFF_ASLEEP));
    TEST_ASSERT_EQUAL_STRING("GPS: module runs on, this board cannot switch it", gpsOffText(GPS_OFF_RUNS));
}

static void test_pmreq_frame(void)
{
    const uint8_t want[GPS_PMREQ_LEN] = {0xB5, 0x62, 0x02, 0x41, 0x10, 0x00, 0, 0, 0, 0, 0, 0, 0, 0,
                                         0x06, 0, 0, 0, 0x08, 0, 0, 0, 0x61, 0x6B};
    uint8_t got[GPS_PMREQ_LEN];
    gpsUbloxPmreq(got);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(want, got, GPS_PMREQ_LEN);
}

static void test_new_pins(void)
{
    TEST_ASSERT_EQUAL_STRING("BOARD_GPS_EN", defineValue(cfg("t_deck_pro"), "GPS_POWER_PIN").c_str());
    TEST_ASSERT_EQUAL_STRING("HIGH", defineValue(cfg("t_deck_pro"), "GPS_POWER_ON").c_str());
    TEST_ASSERT_EQUAL_STRING("34", defineValue(cfg("t_echo"), "GPS_STANDBY_PIN").c_str());
    TEST_ASSERT_EQUAL_STRING("7", defineValue(cfg("ttgo_tbeam_supreme"), "GPS_STANDBY_PIN").c_str());
}

static void test_t_deck_pro_key_and_switch_use_the_command(void)
{
    std::string key = noComments(repo_slurp("src/t-deck-pro/peri_keypad.cpp"));
    TEST_ASSERT_TRUE_MESSAGE(key.find("bGPSON = ! bGPSON") == std::string::npos, "ALT+G only flips the flag");
    TEST_ASSERT_TRUE_MESSAGE(key.find("\"--gps off\"") != std::string::npos, "ALT+G runs --gps on|off");
    std::string port = noComments(fnBody(repo_slurp("src/t-deck-pro/ui_deckpro_port.cpp"),
                                         "void ui_setting_set_gps_status(bool on)"));
    TEST_ASSERT_TRUE_MESSAGE(port.find("digitalWrite(") == std::string::npos, "UI switch drives the pin itself");
    TEST_ASSERT_TRUE_MESSAGE(port.find("\"--gps off\"") != std::string::npos, "UI switch runs --gps on|off");
}

static void test_gps_off_answers_what_happened(void)
{
    std::string b = command_handler("gps off");
    TEST_ASSERT_TRUE_MESSAGE(b.find("gpsOffText(") != std::string::npos, "gps off does not say what happened");
}

static void test_boot_with_gps_off_detects_the_module_first(void)
{
    std::string body = noComments(fnBody(repo_slurp("src/gps_functions.cpp"), "void gpsBootApplyPower() {"));
    size_t d = body.find("gpsDetectModule()");
    TEST_ASSERT_TRUE_MESSAGE(d != std::string::npos, "no detection before the module is put to sleep");
    TEST_ASSERT_TRUE(d < body.find("WZ_GPS_Deactivate()"));
    TEST_ASSERT_TRUE_MESSAGE(body.find("gpsSearchAtBoot(builtIn, meshcom_settings.node_gpssleep, pinBoardClaimed(") != std::string::npos,
                             "an add-on GPS is searched on pins that may drive something else");
    TEST_ASSERT_TRUE_MESSAGE(command_handler("gps off").find("node_gpssleep = WZ_GPS_OffState() == GPS_OFF_ASLEEP") !=
                             std::string::npos, "a restart forgets that the module was asleep");
}

static void test_search_at_boot(void)
{
    const GpsPins gps = {44, 43}, none = {0, 0};
    TEST_ASSERT_TRUE(gpsSearchAtBoot(true, false, ~0ULL, gps, true, gps));        // built in: always
    TEST_ASSERT_FALSE(gpsSearchAtBoot(false, false, 0, gps, false, none));        // never put to sleep
    TEST_ASSERT_TRUE(gpsSearchAtBoot(false, true, 0, gps, false, none));          // asleep before the restart
    TEST_ASSERT_FALSE(gpsSearchAtBoot(false, true, 1ULL << 43, gps, false, none));
    TEST_ASSERT_FALSE(gpsSearchAtBoot(false, true, 1ULL << 44, gps, false, none));
    TEST_ASSERT_FALSE(gpsSearchAtBoot(false, true, 0, gps, true, {5, 43}));       // soft serial took a pin
    TEST_ASSERT_FALSE(gpsSearchAtBoot(false, true, 0, gps, true, {44, 6}));
    TEST_ASSERT_TRUE(gpsSearchAtBoot(false, true, 0, gps, true, {5, 6}));
    TEST_ASSERT_TRUE(gpsSearchAtBoot(false, true, 0, gps, false, {44, 43}));      // stored pins, soft serial off
}

static void test_sleep_mark_after_the_boot_search(void)
{
    TEST_ASSERT_TRUE(gpsKeepSleepMark(true, true, false));
    TEST_ASSERT_TRUE(gpsKeepSleepMark(false, true, false));     // heard, type not recognised: try again next time
    TEST_ASSERT_FALSE(gpsKeepSleepMark(false, true, true));     // an L76K now
    TEST_ASSERT_FALSE(gpsKeepSleepMark(false, false, false));   // nothing there
    std::string body = noComments(fnBody(repo_slurp("src/gps_functions.cpp"), "void gpsBootApplyPower() {"));
    TEST_ASSERT_TRUE(body.find("!gpsKeepSleepMark(s_gpsOffState == GPS_OFF_ASLEEP, heard, l76k)") != std::string::npos);
    TEST_ASSERT_TRUE(body.find("heard = detectedBaud > 0;") > body.find("gpsDetectModule()"));
}

static void test_quiet_check_ignores_the_burst_on_its_way(void)
{
    TEST_ASSERT_FALSE(gpsStillSends('$', 0));
    TEST_ASSERT_FALSE(gpsStillSends('$', 500));
    TEST_ASSERT_TRUE(gpsStillSends('$', 501));
    TEST_ASSERT_FALSE(gpsStillSends('G', 1000));
    TEST_ASSERT_TRUE_MESSAGE(GPS_QUIET_MS >= GPS_BURST_MS + 1000u, "a module that sends once a second must be heard");
}

// One reader per port: two tasks on the same bytes split the sentences.
static void test_t_deck_pro_page_reads_what_the_main_loop_parsed(void)
{
    const std::string ui = noComments(repo_slurp("src/t-deck-pro/ui_deckpro.cpp"));
    TEST_ASSERT_TRUE_MESSAGE(ui.find("ui_gps_task_resume") == std::string::npos, "the GPS page starts a second reader");
    const std::string m = noComments(repo_slurp("src/esp32/esp32_main.cpp"));
    TEST_ASSERT_TRUE(m.find("tdeck_set_gps") == std::string::npos);
    const size_t loop = m.find("igps = WZ_GPS_Loop();"), page = m.find("gps_values_update();");
    TEST_ASSERT_TRUE_MESSAGE(page != std::string::npos && loop < page, "the page takes the new-position flag from the main loop");
    TEST_ASSERT_TRUE_MESSAGE(repo_slurp("src/gps_functions.cpp").find("defined(BOARD_T_DECK_PLUS) || defined(BOARD_T_DECK_PRO)\n#define GPS_TDECK 1") !=
                             std::string::npos, "the sky plot of the T-Deck Pro gets no satellites");
}

static void test_t_deck_pro_keeps_the_stored_gps_setting_at_boot(void)
{
    const std::string s = repo_slurp("src/esp32/esp32_main.cpp");
    TEST_ASSERT_TRUE_MESSAGE(s.find("bGPSON=false;") == std::string::npos, "the boot overrides the stored --gps on");
}

static void test_scan_wakes_a_sleeping_module(void)
{
    std::string g = repo_slurp("src/gps_functions.cpp");
    size_t a = g.find("static int gpsScanBauds()");
    TEST_ASSERT_TRUE(a != std::string::npos);
    std::string body = g.substr(a, g.find("unsigned long detectBaudrate()", a) - a);
    TEST_ASSERT_TRUE_MESSAGE(body.find("GPS_UART.write(0xFF)") != std::string::npos, "no wake byte before the scan");
}

static void test_gps_on_wakes_without_gps_init(void)
{
    std::string body = fnBody(repo_slurp("src/gps_functions.cpp"), "void WZ_GPS_Reset() {");
    TEST_ASSERT_TRUE_MESSAGE(body.find("GPS_UART.write(0xFF)") != std::string::npos, "RAK: nothing wakes the module");
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_gps_off_calls_deactivate_unconditionally);
    RUN_TEST(test_gps_reset_calls_reset_unconditionally);
    RUN_TEST(test_generic_functions_have_no_board_macro);
    RUN_TEST(test_in_scope_variants_define_one_method);
    RUN_TEST(test_out_of_scope_variants_define_none);
    RUN_TEST(test_gps_on_repowers_non_enable_gps_boards);
    RUN_TEST(test_v4_keeps_old_reset_sequence);
    RUN_TEST(test_1w_keeps_power_cycle_and_reset_cycle_is_opt_in);
    RUN_TEST(test_serial1_end_is_guarded);
    RUN_TEST(test_tx_released_on_every_power_cut);
    RUN_TEST(test_faketec_uart_reattached_on_power_on);
    RUN_TEST(test_faketec_gps_pin_matches_variant_h);
    RUN_TEST(test_off_state);
    RUN_TEST(test_pmreq_frame);
    RUN_TEST(test_new_pins);
    RUN_TEST(test_t_deck_pro_key_and_switch_use_the_command);
    RUN_TEST(test_gps_off_answers_what_happened);
    RUN_TEST(test_boot_with_gps_off_detects_the_module_first);
    RUN_TEST(test_search_at_boot);
    RUN_TEST(test_sleep_mark_after_the_boot_search);
    RUN_TEST(test_quiet_check_ignores_the_burst_on_its_way);
    RUN_TEST(test_t_deck_pro_page_reads_what_the_main_loop_parsed);
    RUN_TEST(test_t_deck_pro_keeps_the_stored_gps_setting_at_boot);
    RUN_TEST(test_scan_wakes_a_sleeping_module);
    RUN_TEST(test_gps_on_wakes_without_gps_init);
    return UNITY_END();
}
