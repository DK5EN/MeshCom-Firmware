// Source pins for the stored-vs-live altitude split (ALT-QNH wave 6b-1a). meshcom_settings.node_alt is the STORED
// altitude only; the GPS paths write a live value (nodeAltLiveSet) and persist through altStoreDue(); every manual
// writer goes through nodeSetAlt(); a stored 0 migrates once on both platforms.
// Run: pio test -e native_aprswx -f test_alt_store_pins
#include <string>
#include <unity.h>

#include "../support/repo_file.h"

void setUp() {}
void tearDown() {}

static size_t count_of(const std::string &hay, const std::string &needle)
{
    size_t n = 0;
    for (size_t p = hay.find(needle); p != std::string::npos; p = hay.find(needle, p + needle.size()))
        n++;
    return n;
}

// Body of the function whose signature starts at `sig` (brace matched), "" when absent.
static std::string body_of(const std::string &src, const char *sig)
{
    size_t at = src.find(sig);
    if (at == std::string::npos)
        return "";
    size_t open = src.find('{', at);
    if (open == std::string::npos)
        return "";
    int depth = 0;
    for (size_t i = open; i < src.size(); i++)
    {
        if (src[i] == '{')
            depth++;
        else if (src[i] == '}' && --depth == 0)
            return src.substr(open, i - open + 1);
    }
    return "";
}

static std::string without_body(std::string src, const char *sig)
{
    const std::string b = body_of(src, sig);
    if (b.empty())
        return src;
    size_t p = src.find(b);
    return src.erase(p, b.size());
}

static void test_gps_paths_do_not_assign_node_alt(void)
{
    const std::string s = repo_slurp("src/gps_functions.cpp");
    // the only assignment is the altStoreDue() persist step
    const std::string rest = without_body(s, "static void nodeAltStoreCheck(void)");
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, (uint32_t)count_of(rest, "meshcom_settings.node_alt ="),
                                     "gps_functions.cpp assigns node_alt outside nodeAltStoreCheck()");
    TEST_ASSERT_EQUAL_UINT32(0, (uint32_t)count_of(s, "node_alt < 0"));   // negative altitudes are real: no clamp
    TEST_ASSERT_TRUE(s.find("nodeAltLiveSet((int)lroundf(altOut)") != std::string::npos);
    TEST_ASSERT_TRUE(s.find("nodeAltLiveShow((int)lroundf((float)gpsData.altitude))") != std::string::npos);   // TRACK: live, never stored
}

static void test_gps_store_goes_through_altStoreDue(void)
{
    const std::string s = repo_slurp("src/gps_functions.cpp");
    const std::string b = body_of(s, "static void nodeAltStoreCheck(void)");
    TEST_ASSERT_FALSE(b.empty());
    TEST_ASSERT_TRUE(b.find("altStoreDue(") != std::string::npos);
    TEST_ASSERT_TRUE(b.find("save_node_alt()") != std::string::npos);
    TEST_ASSERT_TRUE(s.find("nodeAltStoreCheck();") != std::string::npos);
}

static void test_live_minus_one_is_mapped_to_zero_and_now_is_defined_everywhere(void)
{
    const std::string s = repo_slurp("src/gps_functions.cpp");
    const std::string b = body_of(s, "static void nodeAltLiveApply(int alt_m, bool settled)");   // shared by LiveSet/LiveShow
    TEST_ASSERT_TRUE(b.find("alt_m == ALT_UNSET") != std::string::npos);
    TEST_ASSERT_TRUE(b.find("alt_m = 0") != std::string::npos);
    // defined before the ENABLE_GPS block: present on boards without GPS
    TEST_ASSERT_TRUE(s.find("int nodeAltNow(void)") < s.find("#ifdef ENABLE_GPS\n"));
    const std::string h = repo_slurp("src/gps_functions.h");
    TEST_ASSERT_TRUE(h.find("int nodeAltNow(void);") > h.find("#endif // ENABLE_GPS"));
    TEST_ASSERT_TRUE(h.find("void nodeAltLiveSet(int alt_m, bool settled);") != std::string::npos);
}

static void test_tdeck_pro_gps_writes_the_live_value(void)
{
    const std::string s = repo_slurp("src/t-deck-pro/tdeck_pro.cpp");
    TEST_ASSERT_EQUAL_UINT32(0, (uint32_t)count_of(s, "meshcom_settings.node_alt ="));
    TEST_ASSERT_TRUE(s.find("nodeAltEmaFeed(") != std::string::npos);   // round 2: averaged like the RAK path
}

static void test_manual_writers_go_through_nodeSetAlt(void)
{
    const std::string phone = repo_slurp("src/phone_commands.cpp");
    const std::string tdeck = repo_slurp("src/t-deck/event_functions.cpp");
    const std::string cmd = repo_slurp("src/command_functions.cpp");
    TEST_ASSERT_EQUAL_UINT32(0, (uint32_t)count_of(phone, "meshcom_settings.node_alt ="));
    TEST_ASSERT_EQUAL_UINT32(0, (uint32_t)count_of(tdeck, "meshcom_settings.node_alt ="));
    TEST_ASSERT_TRUE(phone.find("nodeSetAlt(altitude)") != std::string::npos);
    TEST_ASSERT_TRUE(tdeck.find("nodeSetAlt((int)iNew)") != std::string::npos);
    TEST_ASSERT_TRUE(cmd.find("        nodeSetAlt(iVar);") != std::string::npos);   // --setalt (web setalt too)
    // command_functions.cpp: the one assignment lives in nodeSetAlt()
    TEST_ASSERT_EQUAL_UINT32(1, (uint32_t)count_of(cmd, "meshcom_settings.node_alt ="));
    const std::string b = body_of(cmd, "void nodeSetAlt(int alt)");
    TEST_ASSERT_TRUE(b.find("meshcom_settings.node_alt = alt;") != std::string::npos);
    TEST_ASSERT_TRUE(b.find("WZ_GPS_AltSeed") != std::string::npos);
    TEST_ASSERT_TRUE(b.find("baroBaseRelatch") != std::string::npos);
    TEST_ASSERT_TRUE(b.find("altKnown(alt)") != std::string::npos);   // -1 clears, nothing is seeded
}

static void test_setalt_accepts_negative_and_minus_one(void)
{
    const std::string cmd = repo_slurp("src/command_functions.cpp");
    TEST_ASSERT_TRUE(cmd.find("iVar < -1000 || iVar > 40000") != std::string::npos);
}

static void test_setpress_only_relatches(void)
{
    const std::string cmd = repo_slurp("src/command_functions.cpp");
    const size_t at = cmd.find("commandCheck(msg_text+2, (char*)\"setpress\")");
    TEST_ASSERT_TRUE(at != std::string::npos);
    const std::string blk = cmd.substr(at, 1400);
    TEST_ASSERT_TRUE(blk.find("baroBaseRelatch((float)nodeAltNow())") != std::string::npos);
    TEST_ASSERT_TRUE(blk.find("fBasePress =") == std::string::npos);
}

static void test_relatch_resets_base_pressure_in_the_drivers_and_allows_stored_alt(void)
{
    const std::string s = repo_slurp("src/gps_functions.cpp");
    const std::string r = body_of(s, "void baroBaseRelatch(float alt)");
    TEST_ASSERT_TRUE(r.find("bmxBaseSet(alt)") != std::string::npos);
    TEST_ASSERT_TRUE(r.find("bme680BaseSet(alt)") != std::string::npos);
    TEST_ASSERT_TRUE(r.find("fBaseAltidude") == std::string::npos);
    const std::string a = body_of(s, "bool baroBaseLatchAllowed()");
    TEST_ASSERT_TRUE(a.find("altKnown(meshcom_settings.node_alt)") < a.find("baroLatchAllowed("));
    TEST_ASSERT_TRUE(s.find("altRelatchDue(") != std::string::npos);   // relatch when the settled GPS value moves
}

static void test_save_position_stores_no_altitude(void)
{
    const std::string s = repo_slurp("src/esp32/esp32_flash.cpp");
    const std::string b = body_of(s, "void save_position(void)");
    TEST_ASSERT_FALSE(b.empty());
    TEST_ASSERT_TRUE(b.find("node_alt") == std::string::npos);
    const std::string n = body_of(s, "void save_node_alt(void)\n{");
    TEST_ASSERT_TRUE(n.find("putInt(\"node_alt\"") != std::string::npos);
}

static void test_migration_hook_present_on_both_platforms(void)
{
    const std::string esp = repo_slurp("src/esp32/esp32_flash.cpp");
    const std::string nrf = repo_slurp("src/nrf52/nrf52_flash.cpp");
    const std::string init = body_of(esp, "void init_flash(void)");
    TEST_ASSERT_TRUE(init.find("altMigrateLegacyZero(") != std::string::npos);
    TEST_ASSERT_TRUE(init.find("\"alt_mig\"") != std::string::npos);
    // before the settings are sanitised / handed to anything else
    TEST_ASSERT_TRUE(init.find("altMigrateLegacyZero(") < init.find("bool settings_corrected = sanitize_loaded_settings()"));
    TEST_ASSERT_TRUE(nrf.find("altMigrateLegacyZero(") != std::string::npos);
    TEST_ASSERT_TRUE(nrf.find("altMigrateOnLoad(true);\n\t\tsanitize_loaded_settings();") != std::string::npos);
    TEST_ASSERT_TRUE(nrf.find("altMigrateOnLoad(false);\n\tsanitize_loaded_settings();") != std::string::npos);
}

// APP-INFO-QNH-01: the phone register W carries QNH always (0 = unknown). The app crashes on a missing key. The
// register itself is tested in test_ble_json_frame; this pins that the firmware builds W only through that function.
static void test_w_register_built_by_fixed_keys(void)
{
    const std::string cmd = repo_slurp("src/command_functions.cpp");
    TEST_ASSERT_TRUE(cmd.find("bleWxFixedKeys(wdoc, meshcom_settings);") != std::string::npos);
    TEST_ASSERT_TRUE(cmd.find("wdoc[\"QNH\"]") == std::string::npos);
    TEST_ASSERT_TRUE(cmd.find("pdoc[\"LAT\"] = jsonFinite(d_lat);") != std::string::npos);
    TEST_ASSERT_TRUE(cmd.find("pdoc[\"LON\"] = jsonFinite(d_lon);") != std::string::npos);
}

// ---- wave 6b rework ------------------------------------------------------------------------------------------

// RAK4631/faketec define ENABLE_GPS_DISABLED: gps_functions.h / alt_qnh.h must not hide behind ENABLE_GPS.
static void test_nrf52_main_includes_gps_and_alt_unconditionally(void)
{
    const std::string s = repo_slurp("src/nrf52/nrf52_main.cpp");
    TEST_ASSERT_TRUE(s.find("#include \"gps_functions.h\"") != std::string::npos);
    TEST_ASSERT_TRUE(s.find("#include \"alt_qnh.h\"") != std::string::npos);
    TEST_ASSERT_TRUE_MESSAGE(s.find("#if defined(ENABLE_GPS)\n#include \"gps_functions.h\"") == std::string::npos,
                             "gps_functions.h included only under ENABLE_GPS: RAK4631 does not compile");
    TEST_ASSERT_TRUE(s.find("#if defined(ENABLE_GPS)\n#include \"alt_qnh.h\"") == std::string::npos);
}

// The relatch decision compares the KALMAN value with the base and re-anchoring resets the fusion with the base.
static void test_relatch_on_kalman_value_and_fusion_reset(void)
{
    const std::string s = repo_slurp("src/gps_functions.cpp");
    const std::string r = body_of(s, "void baroBaseRelatch(float alt)");
    TEST_ASSERT_TRUE_MESSAGE(r.find("altFusionReset(&s_altFusion)") != std::string::npos,
                             "baroBaseRelatch() must reset the fusion together with the base");
    TEST_ASSERT_TRUE_MESSAGE(s.find("altRelatchDue(") != std::string::npos, "relatch decision not via altRelatchDue()");
    const size_t at = s.find("altRelatchDue(");
    TEST_ASSERT_TRUE(s.substr(at, 160).find("s_alt.x") != std::string::npos);
    TEST_ASSERT_TRUE_MESSAGE(s.find("abs((int)lroundf(altOut)") == std::string::npos,
                             "relatch compares the fused output with the base (feedback)");
}

// A stored altitude latches the barometer base at boot: baroBaseEnsure() at every pressure site.
static void test_base_ensure_latches_stored_altitude_and_sites_call_it(void)
{
    const std::string s = repo_slurp("src/gps_functions.cpp");
    const std::string e = body_of(s, "void baroBaseEnsure(void)");
    TEST_ASSERT_FALSE_MESSAGE(e.empty(), "baroBaseEnsure() missing");
    TEST_ASSERT_TRUE(e.find("s_baroBaseKnown") != std::string::npos);
    TEST_ASSERT_TRUE(e.find("altKnown(nodeAltNow())") != std::string::npos);
    TEST_ASSERT_TRUE(e.find("baroBaseLatchAllowed()") != std::string::npos);
    TEST_ASSERT_TRUE(e.find("baroBaseRelatch((float)nodeAltNow())") != std::string::npos);
    const std::string k = body_of(s, "bool baroBaseKnown(void)");
    TEST_ASSERT_TRUE(k.find("return s_baroBaseKnown;") != std::string::npos);
    const std::string h = repo_slurp("src/gps_functions.h");
    TEST_ASSERT_TRUE(h.find("void baroBaseEnsure(void);") != std::string::npos);
    TEST_ASSERT_TRUE(h.find("bool baroBaseKnown(void);") != std::string::npos);
    TEST_ASSERT_TRUE(h.find("void baroBaseClear(void);") != std::string::npos);
    // SENS-07: the BMx280 body of both main loops moved into sensorReadBmxGroup() (src/sensor_refresh.cpp)
    for (const char *f : {"src/sensor_refresh.cpp", "src/esp32/loop_actions_esp32.cpp",
                          "src/nrf52/loop_actions_nrf52.cpp", "src/bme680.cpp"})
    {
        const std::string c = repo_slurp(f);
        TEST_ASSERT_TRUE_MESSAGE(c.find("baroBaseEnsure();") != std::string::npos, f);
    }
    TEST_ASSERT_TRUE_MESSAGE(s.find("latched at once") == std::string::npos, "stale comment: nothing latches by itself");
}

static void test_barometric_altitude_shown_only_with_a_base(void)
{
    const std::string d = repo_slurp("src/loop_functions.cpp");
    const size_t at = d.find("char cgps[8] = \"--\", cbar[8] = \"--\";");
    TEST_ASSERT_TRUE(at != std::string::npos);
    TEST_ASSERT_TRUE_MESSAGE(d.substr(at, 400).find("baroBaseKnown()") != std::string::npos, "OLED shows 0m without a base");
    const std::string w = repo_slurp("src/web_functions/web_page_wx.cpp");
    TEST_ASSERT_TRUE_MESSAGE(w.find("baroBaseKnown()") != std::string::npos, "WX page shows 0 m without a base");
}

// One store check, in the one setter: every GPS path (RAK getGPS, T-Deck Pro, ...) stores through it.
static void test_live_set_runs_the_store_check_once(void)
{
    const std::string s = repo_slurp("src/gps_functions.cpp");
    const std::string b = body_of(s, "void nodeAltLiveSet(int alt_m, bool settled)");
    TEST_ASSERT_TRUE_MESSAGE(b.find("nodeAltStoreCheck();") != std::string::npos, "nodeAltLiveSet() does not store");
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(1, (uint32_t)count_of(s, "nodeAltStoreCheck();"), "store check called from two places");
    TEST_ASSERT_TRUE(s.find("static void nodeAltStoreCheck(void)") < s.find("void nodeAltLiveSet(int alt_m, bool settled)"));
}

static void test_rak_first_fix_needs_valid_altitude_and_ten_fixes(void)
{
    const std::string n = repo_slurp("src/nrf52/nrf52_main.cpp");
    const size_t at = n.find("nodeAltEmaFeed(");
    TEST_ASSERT_TRUE(at != std::string::npos);
    const std::string blk = n.substr(at > 300 ? at - 300 : 0, 400);
    TEST_ASSERT_TRUE_MESSAGE(blk.find("tinyGPSPlus.altitude.isValid()") != std::string::npos, "no altitude validity guard");
    const std::string gf = repo_slurp("src/gps_functions.cpp");
    const std::string feed = body_of(gf, "void nodeAltEmaFeed(int sample_m)");
    TEST_ASSERT_TRUE(feed.find("altEmaStep(") != std::string::npos);
    TEST_ASSERT_TRUE_MESSAGE(feed.find("nodeAltLiveSet(s_altEma, settled)") != std::string::npos, "settled from the first fix");
    const std::string t = repo_slurp("src/t-deck-pro/tdeck_pro.cpp");
    const size_t g = t.find("nodeAltEmaFeed((int)");
    TEST_ASSERT_TRUE(g != std::string::npos);
    TEST_ASSERT_TRUE_MESSAGE(t.substr(g > 200 ? g - 200 : 0, 260).find("alt != 0") != std::string::npos,
                             "T-Deck Pro: a fix without altitude is stored as a settled 0 m");
}

static void test_phone_alt_frame_is_range_checked_and_not_reseeding(void)
{
    const std::string p = repo_slurp("src/phone_commands.cpp");
    const size_t at = p.find("case PFC_ALT:");
    TEST_ASSERT_TRUE(at != std::string::npos);
    const std::string blk = p.substr(at, 900);
    TEST_ASSERT_TRUE_MESSAGE(blk.find("altInRange(altitude)") != std::string::npos, "PFC_ALT not range checked");
    TEST_ASSERT_TRUE_MESSAGE(blk.find("altitude != meshcom_settings.node_alt") != std::string::npos,
                             "periodic phone frames re-seed the filter / reset the base");
}

// /F= is ONE thing: barometric altitude anchored to the base, on every sensor.
static void test_every_sensor_anchors_f_on_the_base(void)
{
    for (const char *f : {"src/bmx280.cpp", "src/bme680.cpp", "src/bmp390.cpp"})
    {
        const std::string c = repo_slurp(f);
        TEST_ASSERT_TRUE_MESSAGE(c.find("baroAltFromBase(") != std::string::npos, f);
        TEST_ASSERT_TRUE_MESSAGE(c.find("readAltitude(") == std::string::npos, f);
    }
    const std::string h = repo_slurp("src/bmp390.h");
    TEST_ASSERT_TRUE(h.find("void bmp390BaseSet(float alt_m);") != std::string::npos);
    TEST_ASSERT_TRUE(h.find("void bmp390BaseClear(void);") != std::string::npos);
    TEST_ASSERT_TRUE(h.find("getAltitude3") == std::string::npos);
    for (const char *f : {"src/esp32/loop_actions_esp32.cpp", "src/nrf52/loop_actions_nrf52.cpp"})
    {
        const std::string c = repo_slurp(f);
        // property: the BMP390 altitude is the base-anchored getPressALT3(), written under the sensMayWrite rule (APP-SENS-01:
        // a bad read must not overwrite another sensor's fresh altitude), never a fixed 0
        TEST_ASSERT_TRUE_MESSAGE(c.find("const int alt_bmp3 = getPressALT3();") != std::string::npos, f);
        TEST_ASSERT_TRUE_MESSAGE(c.find("node_press_alt = alt_bmp3;") != std::string::npos, f);
        TEST_ASSERT_TRUE_MESSAGE(c.find("node_press_alt = 0;") == std::string::npos, f);
    }
    const std::string g = repo_slurp("src/gps_functions.cpp");
    const std::string r = body_of(g, "void baroBaseRelatch(float alt)");
    TEST_ASSERT_TRUE(r.find("bmp390BaseSet(alt)") != std::string::npos);
    const std::string t = repo_slurp("src/extern_tele_json.h");
    TEST_ASSERT_TRUE_MESSAGE(t.find("against 1013.25 hPa (APRS /F=)") == std::string::npos, "stale /F= comment");
}

static void test_set_alt_unset_clears_the_barometer_bases(void)
{
    const std::string cmd = repo_slurp("src/command_functions.cpp");
    const std::string b = body_of(cmd, "void nodeSetAlt(int alt)");
    const size_t unset = b.find("if(!altKnown(alt))");
    TEST_ASSERT_TRUE(unset != std::string::npos);
    TEST_ASSERT_TRUE_MESSAGE(b.substr(unset, 120).find("baroBaseClear();") != std::string::npos, "-1 keeps the bases");
    const std::string g = repo_slurp("src/gps_functions.cpp");
    const std::string c = body_of(g, "void baroBaseClear(void)");
    TEST_ASSERT_TRUE(c.find("s_baroBaseKnown = false;") != std::string::npos);
    TEST_ASSERT_TRUE(c.find("bmxBaseClear()") != std::string::npos);
    TEST_ASSERT_TRUE(c.find("bme680BaseClear()") != std::string::npos);
    TEST_ASSERT_TRUE(c.find("bmp390BaseClear()") != std::string::npos);
    TEST_ASSERT_TRUE_MESSAGE(cmd.find("T-Deck setup, config import)") == std::string::npos,
                             "nodeSetAlt comment claims the config import uses it");
}

static void test_periodic_position_sends_the_current_altitude(void)
{
    for (const char *f : {"src/esp32/esp32_main.cpp", "src/nrf52/nrf52_main.cpp"})
    {
        const std::string c = repo_slurp(f);
        TEST_ASSERT_TRUE_MESSAGE(c.find("node_lon_c, meshcom_settings.node_alt, meshcom_settings.node_press") == std::string::npos, f);
    }
}

// Round 2 (advisor 2026-12-13): a typed altitude must reseed the GPS average, not be overwritten by the old one.
static void test_typed_altitude_resets_the_gps_average(void)
{
    const std::string g = repo_slurp("src/gps_functions.cpp");
    const std::string r = body_of(g, "void nodeAltLiveReset(void)");
    TEST_ASSERT_TRUE_MESSAGE(r.find("s_altEmaFixes = 0;") != std::string::npos, "average not reset");
    TEST_ASSERT_TRUE(r.find("s_altEma = ALT_UNSET;") != std::string::npos);
    const std::string c = repo_slurp("src/command_functions.cpp");
    TEST_ASSERT_TRUE_MESSAGE(body_of(c, "void nodeSetAlt(int alt)").find("nodeAltLiveReset();") != std::string::npos,
                             "nodeSetAlt() keeps the old GPS average");
    const std::string n = repo_slurp("src/nrf52/nrf52_main.cpp");
    TEST_ASSERT_TRUE_MESSAGE(n.find("static int alt_ema") == std::string::npos, "RAK average is a function-local static");
}

static void test_track_mode_never_stores(void)
{
    const std::string g = repo_slurp("src/gps_functions.cpp");
    TEST_ASSERT_TRUE(g.find("nodeAltLiveShow((int)lroundf((float)gpsData.altitude));") != std::string::npos);
    TEST_ASSERT_TRUE(body_of(g, "void nodeAltLiveShow(int alt_m)").find("nodeAltStoreCheck") == std::string::npos);
}

static void test_store_reanchors_and_settle_keeps_a_close_base(void)
{
    const std::string g = repo_slurp("src/gps_functions.cpp");
    TEST_ASSERT_TRUE_MESSAGE(body_of(g, "static void nodeAltStoreCheck(void)").find("baroBaseRelatch(") != std::string::npos,
                             "a GPS store leaves the barometer on the old base");
    const size_t e = g.find("s_altConvergedOnce = true;");
    TEST_ASSERT_TRUE(e != std::string::npos);
    TEST_ASSERT_TRUE_MESSAGE(g.substr(e, 400).find("fabsf(s_alt.x - s_baroBaseAlt) > (float)ALT_STORE_MIN_DELTA_M") != std::string::npos,
                             "settle re-anchors even within 5 m");
}

static void test_tdeck_save_without_change_does_not_reseed(void)
{
    const std::string t = repo_slurp("src/t-deck/event_functions.cpp");
    TEST_ASSERT_TRUE(t.find("(int)iNew != meshcom_settings.node_alt)") != std::string::npos);
}

static void test_nrf52_legacy_migration_marks_after_save(void)
{
    const std::string f = repo_slurp("src/nrf52/nrf52_flash.cpp");
    const size_t m = f.find("*** Migrated legacy settings into the keyed store ***");
    TEST_ASSERT_TRUE(m != std::string::npos);
    TEST_ASSERT_TRUE_MESSAGE(f.substr(m > 200 ? m - 200 : 0, 200).find("altMigMarkerWrite();") != std::string::npos,
                             "legacy path marks only on the next boot");
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_gps_paths_do_not_assign_node_alt);
    RUN_TEST(test_gps_store_goes_through_altStoreDue);
    RUN_TEST(test_live_minus_one_is_mapped_to_zero_and_now_is_defined_everywhere);
    RUN_TEST(test_tdeck_pro_gps_writes_the_live_value);
    RUN_TEST(test_manual_writers_go_through_nodeSetAlt);
    RUN_TEST(test_setalt_accepts_negative_and_minus_one);
    RUN_TEST(test_setpress_only_relatches);
    RUN_TEST(test_relatch_resets_base_pressure_in_the_drivers_and_allows_stored_alt);
    RUN_TEST(test_save_position_stores_no_altitude);
    RUN_TEST(test_migration_hook_present_on_both_platforms);
    RUN_TEST(test_w_register_built_by_fixed_keys);
    RUN_TEST(test_nrf52_main_includes_gps_and_alt_unconditionally);
    RUN_TEST(test_relatch_on_kalman_value_and_fusion_reset);
    RUN_TEST(test_base_ensure_latches_stored_altitude_and_sites_call_it);
    RUN_TEST(test_barometric_altitude_shown_only_with_a_base);
    RUN_TEST(test_live_set_runs_the_store_check_once);
    RUN_TEST(test_rak_first_fix_needs_valid_altitude_and_ten_fixes);
    RUN_TEST(test_phone_alt_frame_is_range_checked_and_not_reseeding);
    RUN_TEST(test_every_sensor_anchors_f_on_the_base);
    RUN_TEST(test_set_alt_unset_clears_the_barometer_bases);
    RUN_TEST(test_periodic_position_sends_the_current_altitude);
    RUN_TEST(test_typed_altitude_resets_the_gps_average);
    RUN_TEST(test_track_mode_never_stores);
    RUN_TEST(test_store_reanchors_and_settle_keeps_a_close_base);
    RUN_TEST(test_tdeck_save_without_change_does_not_reseed);
    RUN_TEST(test_nrf52_legacy_migration_marks_after_save);
    return UNITY_END();
}
