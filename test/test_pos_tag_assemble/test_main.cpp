// POS-NAN-01 / POS-PARM-01: the tag block of the position frame (src/pos_tag_assemble.h, src/pos_ina226_tx.h)
// and the pins that PositionToAPRS() (src/loop_functions.cpp) really uses them.
#include <unity.h>
#include <math.h>
#include <stdio.h>
#include <string>
#include "pos_tag_assemble.h"
#include "pos_ina226_tx.h"
#include "pos_uv_tag.h"
#include "pos_temp_slots.h"
#include "../support/repo_file.h"
#include "../support/command_source.h"

void setUp() {}
void tearDown() {}

static std::string assemble(const char *const *tags, int n)
{
    char out[100];
    posTagsAssemble(out, sizeof(out), tags, n);
    return out;
}

void test_nan_temp_drops_only_its_tag()
{
    char cbatt[16] = "/B=087", ctemp[16], chum[16] = "/H=45.0";
    snprintf(ctemp, sizeof(ctemp), "/T=%.1f", (double)NAN);
    TEST_ASSERT_TRUE(posTagIsNan(ctemp));
    posTagClearNan(ctemp);
    const char *tags[] = {cbatt, chum, ctemp};
    TEST_ASSERT_EQUAL_STRING("/B=087/H=45.0", assemble(tags, 3).c_str());
}

void test_valid_tag_untouched()
{
    char t[16] = "/T=-3.5";
    posTagClearNan(t);
    TEST_ASSERT_EQUAL_STRING("/T=-3.5", t);
}

void test_overflow_skips_whole_tag_never_cuts()
{
    char out[20];
    const char *tags[] = {"/B=087", "/A=00123", "/P=1013.2", "/N5"};   // 6 + 8 = 14; /P= needs 9 more -> skipped; /N5 fits
    const size_t n = posTagsAssemble(out, sizeof(out), tags, 4);
    TEST_ASSERT_EQUAL_STRING("/B=087/A=00123/N5", out);
    TEST_ASSERT_EQUAL_UINT(strlen(out), n);
}

void test_exact_fit_and_one_over()
{
    char out[10];
    const char *fit[] = {"/B=087", "/N5"};     // 9 chars + NUL = 10
    posTagsAssemble(out, sizeof(out), fit, 2);
    TEST_ASSERT_EQUAL_STRING("/B=087/N5", out);
    const char *over[] = {"/B=087", "/N55"};   // 10 chars: does not fit
    posTagsAssemble(out, sizeof(out), over, 2);
    TEST_ASSERT_EQUAL_STRING("/B=087", out);
}

void test_posparmk_keeps_base_tags_with_parm()
{
    TEST_ASSERT_EQUAL_INT(POS_TAGS_NONE, posTagSet(true, false, true));
    TEST_ASSERT_EQUAL_INT(POS_TAGS_NONE, posTagSet(true, true, true, false));
    TEST_ASSERT_EQUAL_INT(POS_TAGS_BASE, posTagSet(true, false, true, true));
    TEST_ASSERT_EQUAL_INT(POS_TAGS_BASE, posTagSet(true, true, true, true));
    // PARM not set: the switch changes nothing
    TEST_ASSERT_EQUAL_INT(POS_TAGS_WEATHER, posTagSet(false, false, true, true));
    TEST_ASSERT_EQUAL_INT(POS_TAGS_INA226, posTagSet(false, true, true, true));

    char b[16], a[16], n[16];
    posTagBaseBatt(b, sizeof(b), true, 87);
    posTagBaseAlt(a, sizeof(a), 123, false);
    posTagBaseNcnt(n, sizeof(n), 7, 99);
    const char *tags[] = {b, a, n};
    TEST_ASSERT_EQUAL_STRING("/B=087/A=00123/N7", assemble(tags, 3).c_str());
}

void test_base_tag_edges()
{
    char b[16], a[16], n[16];
    posTagBaseBatt(b, sizeof(b), true, 0);
    TEST_ASSERT_EQUAL_STRING("/B=000", b);
    posTagBaseBatt(b, sizeof(b), false, 50);
    TEST_ASSERT_EQUAL_STRING("", b);
    posTagBaseAlt(a, sizeof(a), 123, true);   // metres in, feet on air
    TEST_ASSERT_EQUAL_STRING("/A=000404", a);
    posTagBaseNcnt(n, sizeof(n), 500, 20);
    TEST_ASSERT_EQUAL_STRING("/N20", n);
    posTagBaseNcnt(n, sizeof(n), 0, 20);
    TEST_ASSERT_EQUAL_STRING("", n);
}

// ---- ALT-QNH wave 6: /A= is sent for every known altitude; ALT_UNSET (-1) drops the tag ----
void test_alt_tag_unset_absent_zero_and_negative_are_real()
{
    char a[16];
    posTagBaseAlt(a, sizeof(a), ALT_UNSET, true);
    TEST_ASSERT_EQUAL_STRING("", a);
    posTagBaseAlt(a, sizeof(a), ALT_UNSET, false);
    TEST_ASSERT_EQUAL_STRING("", a);
    posTagBaseAlt(a, sizeof(a), 0, true);
    TEST_ASSERT_EQUAL_STRING("/A=000000", a);
    posTagBaseAlt(a, sizeof(a), 495, true);
    TEST_ASSERT_EQUAL_STRING("/A=001624", a);
    posTagBaseAlt(a, sizeof(a), -430, true);   // -1411 ft: '-' plus five digits
    TEST_ASSERT_EQUAL_STRING("/A=-01411", a);
    posTagBaseAlt(a, sizeof(a), -430, false);
    TEST_ASSERT_EQUAL_STRING("/A=-00430", a);
    posTagBaseAlt(a, sizeof(a), 495, false);
    TEST_ASSERT_EQUAL_STRING("/A=00495", a);
}

void test_alt_tag_zero_still_dropped_whole_on_overflow()
{
    // byte budget: /A=000000 (9 bytes) now appears at 0 m; a tag that does not fit is skipped whole, never cut
    char b[16], a[16], n[16];
    posTagBaseBatt(b, sizeof(b), true, 87);
    posTagBaseAlt(a, sizeof(a), 0, true);
    posTagBaseNcnt(n, sizeof(n), 7, 99);
    const char *tags[] = {b, a, n};
    char out[16];                                   // 15 chars + NUL: B (6) + A (9) fit exactly, /N7 does not
    size_t len = posTagsAssemble(out, sizeof(out), tags, 3);
    TEST_ASSERT_EQUAL_STRING("/B=087/A=000000", out);
    TEST_ASSERT_EQUAL(15, (int)len);
    char tight[13];                                 // A does not fit, the shorter /N7 still does
    posTagsAssemble(tight, sizeof(tight), tags, 3);
    TEST_ASSERT_EQUAL_STRING("/B=087/N7", tight);
}

void test_pin_alt_qnh_sites()
{
    const std::string lf = repo_slurp("src/loop_functions.cpp");
    TEST_ASSERT_TRUE(lf.find("\"/A=%06i\"") == std::string::npos);   // one /A= encoder: posTagBaseAlt
    TEST_ASSERT_TRUE(lf.find("posTagBaseAlt(calt, sizeof(calt), alt, bFuss)") != std::string::npos);
    TEST_ASSERT_TRUE(lf.find("nodeAltNow(), meshcom_settings.node_press, meshcom_settings.node_hum") != std::string::npos);
    TEST_ASSERT_TRUE(lf.find("lon_c, nodeAltNow(), press, hum") != std::string::npos);   // sendPosition ignores its alt argument
    TEST_ASSERT_TRUE(lf.find("\"QNH  : -- hPa\"") != std::string::npos);
    TEST_ASSERT_TRUE(lf.find("if(qnh > 0 && !bMCU811ON && !bBME680ON)") != std::string::npos);   // /Q= only for a known QNH
    const std::string wx = repo_slurp("src/web_functions/web_page_wx.cpp");
    TEST_ASSERT_TRUE(wx.find("not set (altitude unknown)") != std::string::npos);
    // no reading yet (boot): no "0.0 hPa" and no "altitude unknown" while the altitude is known
    const size_t wq = wx.find("meshcom_settings.node_press <= 0.0f");
    TEST_ASSERT_TRUE(wq != std::string::npos);
    TEST_ASSERT_TRUE(wx.find("waiting for the first reading", wq) < wx.find("not set (altitude unknown)"));
    TEST_ASSERT_TRUE(wx.find("bGPSON ? nodeAltNow()") != std::string::npos);
    const std::string in = repo_slurp("src/web_functions/web_page_info.cpp");
    TEST_ASSERT_TRUE(in.find("altitude not set") != std::string::npos);
    const std::string su = repo_slurp("src/web_functions/web_page_setup.cpp");
    // operator 2026-12-13: the Position card field shows the altitude in use (nodeAltNow: GPS with a fix, else stored)
    TEST_ASSERT_TRUE(su.find("const int altNow = nodeAltNow();") != std::string::npos);
    TEST_ASSERT_TRUE(su.find("altKnown(altNow) ? String(altNow) : String(\"\")") != std::string::npos);   // unknown: empty field, "not set" is the hint
    TEST_ASSERT_TRUE(su.find("inputmode=\\\"numeric\\\" placeholder=\\\"not set\\\">") != std::string::npos);
    TEST_ASSERT_TRUE(su.find("Altitude in use: from GPS while it has a fix, else the stored one. The check mark stores the value in the field; -1 clears it.") != std::string::npos);
    const std::string tj = repo_slurp("src/extern_tele_json.h");
    TEST_ASSERT_TRUE(tj.find("if(qnh > 0.0f)") != std::string::npos);
    const std::string t114 = repo_slurp("src/nrf52/t114_wx_page.cpp");
    TEST_ASSERT_TRUE(t114.find("QNH  : -- hPa") != std::string::npos);
}

// ---- POS-CFG-01 wave 3: /S= UV index, validity of the reading (src/pos_uv_tag.h, pure) ----
void test_uv_valid_only_after_a_read()
{
    PosUvState st;
    posUvInvalidate(&st);
    TEST_ASSERT_FALSE_MESSAGE(posUvValid(&st, 0), "nothing was read yet: no reading exists");
    TEST_ASSERT_FALSE(posUvValid(&st, 1000000));
    posUvSampled(&st, 70000);
    TEST_ASSERT_TRUE(posUvValid(&st, 70000));
    TEST_ASSERT_TRUE(posUvValid(&st, 70000 + POS_UV_MAX_AGE_MS));          // exactly 3 intervals old: still valid
    TEST_ASSERT_FALSE(posUvValid(&st, 70000 + POS_UV_MAX_AGE_MS + 1));     // older: the sample is stale
    TEST_ASSERT_EQUAL_UINT32(3u * POS_UV_READ_MS, POS_UV_MAX_AGE_MS);
}

void test_uv_invalid_after_begin_end_failure()
{
    PosUvState st;
    posUvSampled(&st, 5000);
    TEST_ASSERT_TRUE(posUvValid(&st, 6000));
    posUvInvalidate(&st);   // ltr390Begin() / ltr390End() (--uv on / off) and a failed read call this
    TEST_ASSERT_FALSE(posUvValid(&st, 6000));
    posUvSampled(&st, 7000);
    posUvInvalidate(&st);   // a failed read keeps no old value alive
    TEST_ASSERT_FALSE(posUvValid(&st, 7000));
}

void test_uv_age_survives_millis_wrap()
{
    PosUvState st;
    posUvSampled(&st, 0xFFFFFF00u);
    TEST_ASSERT_TRUE(posUvValid(&st, 0x00000100u));               // 512 ms later across the 32-bit wrap
    TEST_ASSERT_FALSE(posUvValid(&st, 0xFFFFFF00u + POS_UV_MAX_AGE_MS + 5));
}

void test_uv_tag_format_and_clamp()
{
    PosUvState st;
    char t[16];
    posUvSampled(&st, 100);
    TEST_ASSERT_TRUE(posUvTag(t, sizeof(t), &st, 200, 4.2f));
    TEST_ASSERT_EQUAL_STRING("/S=4.2", t);
    TEST_ASSERT_TRUE(posUvTag(t, sizeof(t), &st, 200, 0.0f));
    TEST_ASSERT_EQUAL_STRING("/S=0.0", t);
    TEST_ASSERT_TRUE(posUvTag(t, sizeof(t), &st, 200, 15.0f));
    TEST_ASSERT_EQUAL_STRING("/S=15.0", t);
    TEST_ASSERT_TRUE(posUvTag(t, sizeof(t), &st, 200, 15.04f));
    TEST_ASSERT_EQUAL_STRING("/S=15.0", t);
    TEST_ASSERT_TRUE(posUvTag(t, sizeof(t), &st, 200, 99.0f));    // 0..15 clamp: a sensor spike does not go on air
    TEST_ASSERT_EQUAL_STRING("/S=15.0", t);
    TEST_ASSERT_TRUE(posUvTag(t, sizeof(t), &st, 200, -3.0f));
    TEST_ASSERT_EQUAL_STRING("/S=0.0", t);
    TEST_ASSERT_TRUE(posUvTag(t, sizeof(t), &st, 200, 1e30f));
    TEST_ASSERT_EQUAL_STRING("/S=15.0", t);
    TEST_ASSERT_TRUE(posUvTag(t, sizeof(t), &st, 200, INFINITY));
    TEST_ASSERT_EQUAL_STRING("/S=15.0", t);
    strcpy(t, "x");
    TEST_ASSERT_FALSE(posUvTag(t, sizeof(t), &st, 200, NAN));     // NaN: no tag
    TEST_ASSERT_EQUAL_STRING("", t);
}

void test_uv_tag_empty_when_invalid()
{
    PosUvState st;
    char t[16] = "x";
    posUvInvalidate(&st);
    TEST_ASSERT_FALSE_MESSAGE(posUvTag(t, sizeof(t), &st, 100, 0.0f), "a never-read sensor must not send /S=0.0");
    TEST_ASSERT_EQUAL_STRING("", t);
    posUvSampled(&st, 100);
    strcpy(t, "x");
    TEST_ASSERT_FALSE(posUvTag(t, sizeof(t), &st, 100 + POS_UV_MAX_AGE_MS + 1, 3.0f));   // stale
    TEST_ASSERT_EQUAL_STRING("", t);
    TEST_ASSERT_FALSE(posUvTag(t, 0, &st, 100, 3.0f));
    char tiny[4] = "x";
    TEST_ASSERT_FALSE(posUvTag(tiny, sizeof(tiny), &st, 100, 3.0f));   // does not fit: empty, never cut
    TEST_ASSERT_EQUAL_STRING("", tiny);
}

// ---- source pins: PositionToAPRS() uses the helpers ----
static std::string tagBlock()
{
    const std::string src = repo_slurp("src/loop_functions.cpp");
    const size_t a = src.find("String PositionToAPRS(");
    TEST_ASSERT_TRUE(a != std::string::npos);
    const size_t b = src.find("Tags + Kommentar + Name sind auf POS_TEXT_BUDGET", a);
    TEST_ASSERT_TRUE(b != std::string::npos);
    return src.substr(a, b - a);
}

void test_pin_no_return_empty_on_nan()
{
    // Every NaN-checked tag clears only itself (advisor S1: all eight weather tags plus the INA226 pair)
    const std::string blk = tagBlock();
    TEST_ASSERT_TRUE_MESSAGE(blk.find("posTagIsNan(") == std::string::npos, "a NaN tag still checked the old way");
    static const char *const cleared[] = {"cpress", "chum", "ctemp", "ctemp2", "cqfe", "cqnh", "cgasres", "cco2", "cinaU", "cinaI"};
    for (const char *t : cleared) {
        // /T= and /O= are built by posTagTemp(), which clears a NaN tag itself (concept B.8)
        const bool temp = strcmp(t, "ctemp") == 0 || strcmp(t, "ctemp2") == 0;
        const std::string pin = std::string(temp ? "posTagTemp(" : "posTagClearNan(") + t + (temp ? "," : ")");
        TEST_ASSERT_TRUE_MESSAGE(blk.find(pin) != std::string::npos, pin.c_str());
    }
    TEST_ASSERT_TRUE_MESSAGE(repo_slurp("src/loop_functions.cpp").find("temp = test_inject_temp(temp);") != std::string::npos,
                             "NaN bench hook not inside PositionToAPRS (beacon and preview)");
}

void test_pin_tag_list_order()
{
    // Legacy frame (node_posvals empty): byte identity with the old strncat chain minus the four never-filled
    // water-level buffers (POSFRAME-BUILDER W2a, POS-VKEY-01 restored /V=): same order, cversion between cgrc and cinaU. cuv (POS-CFG-01 wave 3) is deliberately LAST, after
    // ctele: when the 100-byte budget is short, /S= is the tag that gives way, never group / tele.
    std::string blk = tagBlock();
    std::string flat;
    for (char c : blk) if (c != ' ' && c != '\n') flat += c;
    TEST_ASSERT_TRUE_MESSAGE(flat.find("posTagList[]={cbatt,calt,cncnt,cpress,chum,ctemp,ctemp2,cqfe,cqnh,cgasres,cco2,"
                                       "cgrc,cversion,cinaU,cinaI,cdigital,ctele,cuv};") != std::string::npos,
                             "tag list changed");
    // the legacy list still goes through posTagsAssemble with the old 99-byte cap; the dead water-level buffers are gone, /V= is back
    TEST_ASSERT_TRUE(flat.find("posTagsAssemble(strconcat,100,posTagList,") != std::string::npos);
    TEST_ASSERT_TRUE(flat.find("cversion") != std::string::npos);
    TEST_ASSERT_TRUE(flat.find("csfpegel") == std::string::npos);
    TEST_ASSERT_TRUE(flat.find("csftemp") == std::string::npos);
    TEST_ASSERT_TRUE(flat.find("csfbatt") == std::string::npos);
    TEST_ASSERT_TRUE(flat.find("\"/V=") != std::string::npos);
    // builder branch: selected frame, no tag family, unswapped temperatures, posTagSet kept for the legacy path
    TEST_ASSERT_TRUE(flat.find("useBuilder=posValsInUse(meshcom_settings.node_posvals);") != std::string::npos);
    TEST_ASSERT_TRUE(flat.find("useBuilder?POS_TAGS_NONE:posTagSet(") != std::string::npos);
    TEST_ASSERT_TRUE(flat.find(":posTagSet(") != std::string::npos);
    TEST_ASSERT_TRUE(flat.find("if(!useBuilder){floatt_slot,o_slot;posTempSlots(") != std::string::npos);
    TEST_ASSERT_TRUE(flat.find("posBuilderVals(bvals,press,hum,tempRaw,temp2Raw,gasres,co2,qfe,qnh);") != std::string::npos);
    TEST_ASSERT_TRUE(flat.find("posBuilderAssemble(strconcat,sizeof(strconcat),bin,dropTmp,sizeof(dropTmp));") != std::string::npos);
}

// POS-VKEY-01: the classic frame carries /V= again: 5 with the INA226 family, 3 with BME680 gas, 2 with MCU811 CO2
// (CO2 comes second and wins). Source-text pin; whitespace stripped.
void test_pin_vkey_literals_and_conditions()
{
    std::string flat;
    for (char c : tagBlock()) if (c != ' ' && c != '\n') flat += c;
    TEST_ASSERT_TRUE(flat.find("charcversion[5]={0};") != std::string::npos);
    const size_t ina = flat.find("posTags==POS_TAGS_INA226)");
    const size_t v5 = flat.find("snprintf(cversion,sizeof(cversion),\"%s\",\"/V=5\");");
    TEST_ASSERT_TRUE(ina != std::string::npos && v5 != std::string::npos && v5 > ina);
    const size_t g = flat.find("if(gasres>0&&(bBME680ON||test_inject_sens_has(TI_GAS)||sensExtAir(SENSQ_GAS,gasres))){snprintf(cversion,sizeof(cversion),\"%s\",\"/V=3\");");
    const size_t c = flat.find("if(co2>0&&(bMCU811ON||test_inject_sens_has(TI_CO2)||sensExtAir(SENSQ_CO2,co2))){snprintf(cversion,sizeof(cversion),\"%s\",\"/V=2\");");
    TEST_ASSERT_TRUE_MESSAGE(g != std::string::npos, "/V=3 not under gasres>0 && bBME680ON");
    TEST_ASSERT_TRUE_MESSAGE(c != std::string::npos, "/V=2 not under co2>0 && bMCU811ON");
    TEST_ASSERT_TRUE_MESSAGE(c > g, "/V=2 must come after /V=3 (CO2 wins)");
}

// POS-CFG-01 wave 3: /S= UV index, behind node_uvtag (default off), weather set only, last reading, LTR390 boards only,
// and only while the reading is valid (posUvTag() / wx_uv_state, src/pos_uv_tag.h).
void test_pin_uvtag_wired()
{
    const std::string blk = tagBlock();
    TEST_ASSERT_TRUE_MESSAGE(blk.find("meshcom_settings.node_uvtag") != std::string::npos, "node_uvtag not read");
    TEST_ASSERT_TRUE_MESSAGE(blk.find("posUvTag(cuv") != std::string::npos, "the /S= block does not use posUvTag()");
    TEST_ASSERT_TRUE_MESSAGE(blk.find("wx_uv_last") != std::string::npos, "UV tag must use the last reading wx_uv_last");
    TEST_ASSERT_TRUE_MESSAGE(blk.find("wx_uv_state") != std::string::npos, "UV tag must check the validity state");
    TEST_ASSERT_TRUE_MESSAGE(blk.find("wx_uv_mean") == std::string::npos, "UV tag must not use the telemetry average");
    TEST_ASSERT_TRUE_MESSAGE(blk.find("ltr390_found") != std::string::npos && blk.find("bUVON") != std::string::npos,
                             "UV tag needs bUVON and ltr390_found");
    TEST_ASSERT_TRUE_MESSAGE(blk.find("ENABLE_LTR390") != std::string::npos, "UV tag not guarded by ENABLE_LTR390");
}

// The /S= block sits in the weather branch (the final else of the posTags chain), not in INA226 or BASE.
void test_pin_uvtag_in_weather_branch()
{
    const std::string blk = tagBlock();
    const size_t ina = blk.find("posTags == POS_TAGS_INA226");
    TEST_ASSERT_TRUE_MESSAGE(ina != std::string::npos, "INA226 branch not found");
    const size_t weather = blk.find("\n    else\n    {\n", ina);   // the weather branch: plain else after the INA226 branch
    TEST_ASSERT_TRUE_MESSAGE(weather != std::string::npos, "weather branch not found");
    const size_t wend = blk.find("\n    }\n", weather + 1);
    TEST_ASSERT_TRUE_MESSAGE(wend != std::string::npos, "weather branch end not found");
    const size_t uv = blk.find("posUvTag(cuv");
    TEST_ASSERT_TRUE_MESSAGE(uv != std::string::npos, "no posUvTag(cuv");
    TEST_ASSERT_TRUE_MESSAGE(uv > weather && uv < wend, "the /S= block is not inside the weather branch");
    TEST_ASSERT_TRUE_MESSAGE(blk.find("posUvTag(cuv", uv + 1) == std::string::npos, "/S= written in a second place");
}

void test_assemble_equals_concat_when_it_fits()
{
    // Advisor S2: for every tag set of at most 99 bytes the result equals plain concatenation
    unsigned seed = 12345u;
    for (int round = 0; round < 2000; round++) {
        char store[8][24];
        const char *tags[8];
        std::string want;
        for (int i = 0; i < 8; i++) {
            seed = seed * 1103515245u + 12345u;
            int len = (int)((seed >> 16) % 14);   // 0..13 chars
            if (want.size() + (size_t)len > 99) len = 0;
            for (int k = 0; k < len; k++) store[i][k] = (char)('A' + (k + i) % 26);
            store[i][len] = 0;
            tags[i] = store[i];
            want += store[i];
        }
        char dst[100];
        const size_t got = posTagsAssemble(dst, sizeof(dst), tags, 8);
        TEST_ASSERT_EQUAL_size_t(want.size(), got);
        TEST_ASSERT_EQUAL_STRING(want.c_str(), dst);
    }
}

void test_pin_assembly_uses_helper_not_strncat()
{
    const std::string blk = tagBlock();
    TEST_ASSERT_TRUE_MESSAGE(blk.find("posTagTemp(ctemp,") != std::string::npos, "NaN temp does not clear its own tag");
    TEST_ASSERT_TRUE_MESSAGE(blk.find("posTagsAssemble(") != std::string::npos, "no posTagsAssemble call");
    TEST_ASSERT_TRUE_MESSAGE(blk.find("strncat(strconcat") == std::string::npos, "strncat cut still in the tag block");
}

void test_pin_parmkeep_wired()
{
    const std::string blk = tagBlock();
    TEST_ASSERT_TRUE_MESSAGE(blk.find("meshcom_settings.node_posparmk") != std::string::npos, "node_posparmk not read");
    TEST_ASSERT_TRUE_MESSAGE(blk.find("POS_TAGS_BASE") != std::string::npos, "no BASE branch");
}

// The validity state is fed at every place that can change what the sensor delivers.
void test_pin_uv_state_fed_everywhere()
{
    const std::string esp = repo_slurp("src/sensor_refresh.cpp");   // SENS-07: sensorReadUv() shared by loop and refresh
    const size_t rd = esp.find("if(ltr390Read(&uvRaw, &uvi))");
    TEST_ASSERT_TRUE_MESSAGE(rd != std::string::npos, "UV read path not found");
    const size_t ok = esp.find("posUvSampled(&wx_uv_state", rd);
    const size_t bad = esp.find("posUvInvalidate(&wx_uv_state);   // a failed read", rd);
    const size_t wxm = esp.find("wxMeanAdd(&wx_uv_mean, uvi);", rd);
    TEST_ASSERT_TRUE_MESSAGE(ok != std::string::npos && ok < wxm, "a successful read does not mark the sample valid");
    TEST_ASSERT_TRUE_MESSAGE(bad != std::string::npos && bad > wxm && bad - rd < 600, "a failed read does not invalidate");
    const std::string mainc = repo_slurp("src/esp32/esp32_main.cpp");   // boot begin and the loop's read gate stay there
    const size_t beg = mainc.find("posUvInvalidate(&wx_uv_state);   // POS-CFG-01 w3: no reading before the first sample");
    TEST_ASSERT_TRUE_MESSAGE(beg != std::string::npos && mainc.find("ltr390_found = ltr390Begin();", beg) - beg < 200, "boot begin does not invalidate");
    TEST_ASSERT_TRUE_MESSAGE(mainc.find("POS_UV_READ_MS") != std::string::npos, "read gate not tied to POS_UV_READ_MS");
    const std::string cmd = command_source();
    const size_t on = cmd.find("static void tg_post_uv_on()");
    const size_t off = cmd.find("static void tg_post_uv_off()");
    TEST_ASSERT_TRUE(on != std::string::npos && off != std::string::npos);
    TEST_ASSERT_TRUE_MESSAGE(cmd.substr(on, off - on).find("posUvInvalidate(&wx_uv_state)") != std::string::npos, "--uv on does not invalidate");
    TEST_ASSERT_TRUE_MESSAGE(cmd.substr(off, 160).find("posUvInvalidate(&wx_uv_state)") != std::string::npos, "--uv off does not invalidate");
}

// A board without the LTR390 driver says so next to the uvtag state (web Info row and --info).
void test_pin_uvtag_no_sensor_note()
{
    const std::string web = repo_slurp("src/web_functions/web_page_info.cpp");
    TEST_ASSERT_TRUE_MESSAGE(web.find("no UV sensor in this build") != std::string::npos, "Info row has no no-sensor note");
    TEST_ASSERT_TRUE(web.find("infoOnOff(\"UV index tag (/S=)\", meshcom_settings.node_uvtag, uvNote)") != std::string::npos);
    const std::string cmd = command_source();
    const size_t u = cmd.find("printfdeb(\"UVTAG: ");
    TEST_ASSERT_TRUE_MESSAGE(u != std::string::npos, "--info has no UVTAG line");
    TEST_ASSERT_TRUE_MESSAGE(cmd.substr(u, 300).find("(no UV sensor in this build)") != std::string::npos, "--info has no no-sensor note");
}

// ---- Concept B.8: 0.0 C is a reading; only NAN (no sensor) drops /T= and /O= ----
void test_zero_celsius_tags_go_out()
{
    char t[16], o[16];
    posTagTemp(t, sizeof(t), 'T', 0.0f);
    posTagTemp(o, sizeof(o), 'O', 0.0f);
    TEST_ASSERT_EQUAL_STRING("/T=0.0", t);
    TEST_ASSERT_EQUAL_STRING("/O=0.0", o);
    const char *tags[] = {t, o};
    const std::string frame = assemble(tags, 2);
    TEST_ASSERT_NOT_NULL(strstr(frame.c_str(), "/T=0.0"));
    TEST_ASSERT_NOT_NULL(strstr(frame.c_str(), "/O=0.0"));
}

void test_no_sensor_nan_has_no_temp_tags()
{
    char t[16], o[16];
    posTagTemp(t, sizeof(t), 'T', posTempReading(false, 0.0f));   // no sensor, nothing delivered
    posTagTemp(o, sizeof(o), 'O', NAN);
    const char *tags[] = {t, o};
    TEST_ASSERT_EQUAL_STRING("", assemble(tags, 2).c_str());
    // a stored good reading of 0.0 keeps its tag; without the flag (boot value, failed read, dropout) nothing passes
    TEST_ASSERT_EQUAL_FLOAT(0.0f, posTempReading(true, 0.0f));
    TEST_ASSERT_TRUE(isnan(posTempReading(false, 21.5f)));
    TEST_ASSERT_TRUE(isnan(posTempReading(true, NAN)));
}

void test_pin_encoder_has_no_zero_gate()
{
    const std::string src = repo_slurp("src/loop_functions.cpp");
    TEST_ASSERT_TRUE_MESSAGE(src.find("if(temp != 0)") == std::string::npos, "/T= still gated on temp != 0");
    TEST_ASSERT_TRUE_MESSAGE(src.find("if(temp2 != 0)") == std::string::npos, "/O= still gated on temp2 != 0");
    TEST_ASSERT_TRUE_MESSAGE(src.find("posTagTemp(ctemp") != std::string::npos, "/T= not built by posTagTemp");
    TEST_ASSERT_TRUE_MESSAGE(src.find("posTagTemp(ctemp2") != std::string::npos, "/O= not built by posTagTemp");
}

int main()
{
    UNITY_BEGIN();
    RUN_TEST(test_zero_celsius_tags_go_out);
    RUN_TEST(test_no_sensor_nan_has_no_temp_tags);
    RUN_TEST(test_pin_encoder_has_no_zero_gate);
    RUN_TEST(test_nan_temp_drops_only_its_tag);
    RUN_TEST(test_valid_tag_untouched);
    RUN_TEST(test_overflow_skips_whole_tag_never_cuts);
    RUN_TEST(test_exact_fit_and_one_over);
    RUN_TEST(test_posparmk_keeps_base_tags_with_parm);
    RUN_TEST(test_base_tag_edges);
    RUN_TEST(test_pin_no_return_empty_on_nan);
    RUN_TEST(test_pin_tag_list_order);
    RUN_TEST(test_pin_vkey_literals_and_conditions);
    RUN_TEST(test_assemble_equals_concat_when_it_fits);
    RUN_TEST(test_pin_assembly_uses_helper_not_strncat);
    RUN_TEST(test_pin_parmkeep_wired);
    RUN_TEST(test_pin_uvtag_wired);
    RUN_TEST(test_pin_uvtag_in_weather_branch);
    RUN_TEST(test_alt_tag_unset_absent_zero_and_negative_are_real);
    RUN_TEST(test_alt_tag_zero_still_dropped_whole_on_overflow);
    RUN_TEST(test_pin_alt_qnh_sites);
    RUN_TEST(test_uv_valid_only_after_a_read);
    RUN_TEST(test_uv_invalid_after_begin_end_failure);
    RUN_TEST(test_uv_age_survives_millis_wrap);
    RUN_TEST(test_uv_tag_format_and_clamp);
    RUN_TEST(test_uv_tag_empty_when_invalid);
    RUN_TEST(test_pin_uv_state_fed_everywhere);
    RUN_TEST(test_pin_uvtag_no_sensor_note);
    return UNITY_END();
}
