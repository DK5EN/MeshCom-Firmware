// "--getset": keys, meaning and the longest packet of each topic (src/app_registers.h, docs/app-registers.md).
// Runs once with the ESP32 settings and once as a T-Deck; what the command sends per board is in test/cmd_golden.
#include <unity.h>
#include <string>
#include <stdio.h>

#include <Arduino.h>
#include <configuration.h>
#include "app_registers.h"
#include "ble_json_frame.h"
#include "blocked_calls.h"
#include "pos_values.h"

s_meshcom_settings meshcom_settings;

void setUp(void) { meshcom_settings = s_meshcom_settings(); }
void tearDown(void) {}

static std::string text(const JsonDocument &doc)
{
    std::string s;
    serializeJson(doc, s);
    return s;
}

// what the phone gets has every key: nothing was dropped to make it fit
static void fits(const JsonDocument &doc, size_t size)
{
    const std::string s = text(doc);
    TEST_ASSERT_LESS_OR_EQUAL_size_t_MESSAGE(BLE_JSON_PAYLOAD_MAX, s.size(), s.c_str());
    TEST_ASSERT_EQUAL_size_t_MESSAGE(size, s.size(), s.c_str());
}

template <size_t N> static void fill(char (&a)[N], char c = 'x')
{
    memset(a, c, N - 1);
    a[N - 1] = 0;
}

static void test_sys(void)
{
    JsonDocument doc;
    meshcom_settings.node_rm = 1;
    meshcom_settings.node_wifion = false;
    appRegSys(doc, true);
#if defined(HAS_ETHERNET)
    TEST_ASSERT_EQUAL_STRING("{\"TYP\":\"SY\",\"WIFI\":false,\"BLE\":true,\"NETM\":0,\"GWPH\":false,\"RM\":true,\"RMS\":false,"
                             "\"LPWR\":false,\"LBSLP\":false,\"GPIOC\":false,\"DHT\":11,\"RXAMP\":true}", text(doc).c_str());
    fits(doc, 143);
#else
    TEST_ASSERT_EQUAL_STRING("{\"TYP\":\"SY\",\"WIFI\":false,\"BLE\":true,\"GWPH\":false,\"RM\":true,\"RMS\":false,\"LPWR\":false,"
                             "\"GPIOC\":false,\"DHT\":11,\"RXAMP\":true}", text(doc).c_str());
#endif
    doc.clear();
    appRegSys(doc, false);
    TEST_ASSERT_TRUE(doc["RXAMP"].isNull());
}

static void test_tel_longest(void)
{
    fill(meshcom_settings.node_parm);
    fill(meshcom_settings.node_unit);
    fill(meshcom_settings.node_values);
    fill(meshcom_settings.node_format);
    fill(meshcom_settings.node_eqns);
    meshcom_settings.node_parm_time = 9999;
    JsonDocument doc;
    appRegTel1(doc);
    fits(doc, 205);
    TEST_ASSERT_EQUAL_STRING(meshcom_settings.node_values, doc["VALUES"].as<const char *>());
    doc.clear();
    appRegTel2(doc);
    fits(doc, 133);
}

static void test_upd(void)
{
    JsonDocument doc;
    appRegUpd(doc);
    TEST_ASSERT_EQUAL_STRING("{\"TYP\":\"UP\",\"MODE\":1,\"CHAN\":0,\"DAY\":0,\"DELAY\":3,\"TIME\":180}", text(doc).c_str());
}

static void test_aprswx_never_sends_the_passcode(void)
{
    JsonDocument doc;
    appRegAprsWx1(doc);
    TEST_ASSERT_FALSE(doc["PASS"].as<bool>());
    snprintf(meshcom_settings.node_aprsispass, sizeof(meshcom_settings.node_aprsispass), "24680");
    fill(meshcom_settings.node_aprswxcall);
    fill(meshcom_settings.node_aprsisserver);
    meshcom_settings.node_aprswxint = 1440;
    meshcom_settings.node_aprsisport = 65535;
    doc.clear();
    appRegAprsWx1(doc);
    TEST_ASSERT_TRUE(doc["PASS"].is<bool>() && doc["PASS"].as<bool>());
    TEST_ASSERT_TRUE(text(doc).find("24680") == std::string::npos);
    fits(doc, 127);
    char fields[sizeof(meshcom_settings.node_aprswxfld)];
    fill(fields);
    doc.clear();
    appRegAprsWx2(doc, fields);
    fits(doc, 62);
}

static void test_posframe_longest(void)
{
    char vals[POS_VALS_KW_MAX];
    fill(vals);
    meshcom_settings.node_postime = 86400;
    JsonDocument doc;
    appRegPosFrame(doc, vals);
#if defined(ENABLE_LTR390)
    fits(doc, 156);
#else
    TEST_ASSERT_TRUE(doc["UVTAG"].isNull());
    fits(doc, 142);
#endif
    TEST_ASSERT_TRUE(doc["TSWAP"].is<bool>());
}

#if defined(APP_REG_BEEP)
static void test_beep_says_true_for_beeps(void)
{
    JsonDocument doc;
    appRegBeep(doc);
    TEST_ASSERT_TRUE(doc["DM"].as<bool>());
    TEST_ASSERT_TRUE(doc["GRP"].as<bool>());
    meshcom_settings.node_beep_dm_off = 1;
    meshcom_settings.node_beep_emgrp = 99999;
    meshcom_settings.node_beep_time = 3600;
    meshcom_settings.node_beep_pin = meshcom_settings.node_beep_led = 48;
    doc.clear();
    appRegBeep(doc);
    TEST_ASSERT_TRUE(doc["DM"].is<bool>());
    TEST_ASSERT_FALSE(doc["DM"].as<bool>());
    TEST_ASSERT_TRUE(doc["GRP"].as<bool>());
    fits(doc, 137);
}
#endif

static void test_disp(void)
{
    JsonDocument doc;
#if defined(APP_REG_TDECK)
    meshcom_settings.node_tdeck_theme = 2;
    meshcom_settings.node_bl_fnight = 1;
    appRegDisp(doc);
    TEST_ASSERT_EQUAL_STRING("{\"TYP\":\"DP\",\"THEME\":2,\"FONT\":0,\"BRIGHT\":16,\"BRNIGHT\":4,\"BLMODE\":2}", text(doc).c_str());
    meshcom_settings.node_bl_auto = true;
    doc.clear();
    appRegDisp(doc);
    TEST_ASSERT_EQUAL(1, doc["BLMODE"].as<int>());
#else
    appRegDisp(doc);
    TEST_ASSERT_EQUAL_STRING("{\"TYP\":\"DP\",\"CONTR\":255}", text(doc).c_str());
#endif
}

static void ioNames(JsonDocument &doc)
{
    doc["TYP"] = "INA";
    appRegIoNames(doc, meshcom_settings.node_mcp17t, BLE_JSON_PAYLOAD_MAX);
    TEST_ASSERT_EQUAL_size_t(8, doc["N"].as<JsonArrayConst>().size());
}

static void test_ionames(void)
{
    for (int i = 0; i < 8; i++)
        fill(meshcom_settings.node_mcp17t[i]);
    JsonDocument doc;
    ioNames(doc);
    fits(doc, 163);

    // only quotes: two bytes each, every name is cut to the same length, the array stays whole
    for (int i = 0; i < 8; i++)
        fill(meshcom_settings.node_mcp17t[i], '"');
    doc.clear();
    ioNames(doc);
    TEST_ASSERT_LESS_OR_EQUAL_size_t(BLE_JSON_PAYLOAD_MAX, text(doc).size());
    TEST_ASSERT_EQUAL_size_t(12, strlen(doc["N"][0].as<const char *>()));
}

static void test_ionames_cut_keeps_whole_characters(void)
{
    char names[8][16] = {};
    for (int i = 0; i < 8; i++)
        snprintf(names[i], sizeof(names[i]), "\"\"\"\"\"\"\"\"\"\"\"\xC3\xA4\"\"");   // 11 quotes, an a umlaut in bytes 11 and 12
    JsonDocument doc;
    doc["TYP"] = "INA";
    appRegIoNames(doc, names, BLE_JSON_PAYLOAD_MAX - 20);
    const std::string n = doc["N"][0].as<const char *>();
    TEST_ASSERT_TRUE(n.empty() || ((uint8_t)n.back() & 0x80) == 0 || ((uint8_t)n[n.size() - 2] == 0xC3 && (uint8_t)n.back() == 0xA4));
    TEST_ASSERT_EQUAL_size_t(11, n.size());
}

static void test_blocklist_longest(void)
{
    char calls[BLOCKLIST_CSV_MAX];
    fill(calls);
    JsonDocument doc;
    doc["TYP"] = "BC";
    doc["CALLS"] = calls;
    fits(doc, 182);
}

// Every key reads its own member: one member at a time gets a value no other has, and only that key may change.
template <typename T> static void only(void (*build)(JsonDocument &), const char *key, T &member, T value, const char *json)
{
    meshcom_settings = s_meshcom_settings();
    JsonDocument before, after;
    build(before);
    member = value;
    build(after);
    std::string got;
    serializeJson(after[key], got);
    TEST_ASSERT_EQUAL_STRING_MESSAGE(json, got.c_str(), key);
    TEST_ASSERT_EQUAL_size_t(before.as<JsonObject>().size(), after.as<JsonObject>().size());
    for (JsonPair kv : after.as<JsonObject>())
        if (strcmp(kv.key().c_str(), key) != 0)
            TEST_ASSERT_TRUE_MESSAGE(before[kv.key()] == kv.value(), kv.key().c_str());
}

static void sys(JsonDocument &d) { appRegSys(d, true); }
static void posFrame(JsonDocument &d) { appRegPosFrame(d, "off"); }

static void test_every_key_reads_its_own_member(void)
{
    s_meshcom_settings &m = meshcom_settings;
    only(sys, "WIFI", m.node_wifion, false, "false");
    only(sys, "BLE", m.node_bleon, false, "false");
#if defined(HAS_ETHERNET)
    only(sys, "NETM", m.node_netmode, 1, "1");
    only(sys, "LBSLP", m.node_lowbattsleep, 1, "true");
#endif
    only(sys, "GWPH", m.node_gwphone, true, "true");
    only(sys, "RM", m.node_rm, 1, "true");
    only(sys, "RMS", m.node_rmstrict, 1, "true");
    only(sys, "LPWR", m.node_lowpower, true, "true");
    only(sys, "GPIOC", m.node_gpioctl, 1, "true");
    only(sys, "DHT", m.node_dht_type, 22, "22");
    only(sys, "RXAMP", m.node_rxamp, false, "false");
    only(appRegUpd, "MODE", m.node_autoupd, 2, "2");
    only(appRegUpd, "CHAN", m.node_updchan, 1, "1");
    only(appRegUpd, "DAY", m.node_auday, 7, "7");
    only(appRegUpd, "DELAY", m.node_audelay, 5, "5");
    only(appRegUpd, "TIME", m.node_autime, 1439, "1439");
    only(appRegAprsWx1, "ON", m.node_aprswx, 1, "true");
    only(appRegAprsWx1, "INT", m.node_aprswxint, 77, "77");
    only(appRegAprsWx1, "PORT", m.node_aprsisport, 1234, "1234");
    only(posFrame, "PTIME", m.node_postime, 600, "600");
    only(posFrame, "TSWAP", m.node_temp_swap, 1, "true");
    only(posFrame, "KEEP", m.node_posparmk, true, "true");
#if defined(ENABLE_LTR390)
    only(posFrame, "UVTAG", m.node_uvtag, true, "true");
#endif
    only(appRegTel1, "PTIME", m.node_parm_time, 33, "33");
#if defined(APP_REG_BEEP)
    only(appRegBeep, "ON", m.node_beep, true, "true");
    only(appRegBeep, "ALARM", m.node_beep_alarm, 1, "true");
    only(appRegBeep, "TIME", m.node_beep_time, 77, "77");
    only(appRegBeep, "EMGRP", m.node_beep_emgrp, 9999, "9999");
    only(appRegBeep, "DM", m.node_beep_dm_off, (uint8_t)1, "false");
    only(appRegBeep, "GRP", m.node_beep_grp_off, (uint8_t)1, "false");
    only(appRegBeep, "MDM", m.node_beep_mel_dm, (uint8_t)1, "1");
    only(appRegBeep, "MGRP", m.node_beep_mel_grp, (uint8_t)2, "2");
    only(appRegBeep, "MALM", m.node_beep_mel_alm, (uint8_t)3, "3");
    only(appRegBeep, "PIN", m.node_beep_pin, 41, "41");
    only(appRegBeep, "LED", m.node_beep_led, 42, "42");
    only(appRegBeep, "POL", m.node_beep_pol, 1, "1");
#endif
#if defined(APP_REG_TDECK)
    only(appRegDisp, "THEME", m.node_tdeck_theme, (uint8_t)1, "1");
    only(appRegDisp, "FONT", m.node_tdeck_chatfont, (uint8_t)2, "2");
    only(appRegDisp, "BRIGHT", m.node_bl_day, 9, "9");
    only(appRegDisp, "BRNIGHT", m.node_bl_night, 3, "3");
#else
    only(appRegDisp, "CONTR", m.node_contrast, 100, "100");
#endif
}

static void test_texts_read_their_own_member(void)
{
    s_meshcom_settings &m = meshcom_settings;
    snprintf(m.node_parm, sizeof(m.node_parm), "p");
    snprintf(m.node_unit, sizeof(m.node_unit), "u");
    snprintf(m.node_values, sizeof(m.node_values), "v");
    snprintf(m.node_format, sizeof(m.node_format), "f");
    snprintf(m.node_eqns, sizeof(m.node_eqns), "e");
    JsonDocument doc;
    appRegTel1(doc);
    TEST_ASSERT_EQUAL_STRING("{\"TYP\":\"TL1\",\"PTIME\":15,\"PARM\":\"p\",\"UNIT\":\"u\",\"VALUES\":\"v\"}", text(doc).c_str());
    doc.clear();
    appRegTel2(doc);
    TEST_ASSERT_EQUAL_STRING("{\"TYP\":\"TL2\",\"FORMAT\":\"f\",\"EQNS\":\"e\"}", text(doc).c_str());
}

// The set commands cut by bytes and can leave half an umlaut at the end.
static void test_half_a_character_at_the_end_is_left_out(void)
{
    s_meshcom_settings &m = meshcom_settings;
    memcpy(m.node_mcp17t[0], "Gartenbewaesss\xC3", 16);
    fill(m.node_format);
    m.node_format[sizeof(m.node_format) - 2] = (char)0xC3;
    JsonDocument doc;
    ioNames(doc);
    TEST_ASSERT_EQUAL_STRING("Gartenbewaesss", doc["N"][0].as<const char *>());
    doc.clear();
    appRegTel2(doc);
    TEST_ASSERT_EQUAL_size_t(48, strlen(doc["FORMAT"].as<const char *>()));
    snprintf(m.node_format, sizeof(m.node_format), "Gr\xC3\xBC\xC3\x9F");   // whole characters stay
    doc.clear();
    appRegTel2(doc);
    TEST_ASSERT_EQUAL_STRING(m.node_format, doc["FORMAT"].as<const char *>());
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_sys);
    RUN_TEST(test_every_key_reads_its_own_member);
    RUN_TEST(test_texts_read_their_own_member);
    RUN_TEST(test_half_a_character_at_the_end_is_left_out);
    RUN_TEST(test_tel_longest);
    RUN_TEST(test_upd);
    RUN_TEST(test_aprswx_never_sends_the_passcode);
    RUN_TEST(test_posframe_longest);
#if defined(APP_REG_BEEP)
    RUN_TEST(test_beep_says_true_for_beeps);
#endif
    RUN_TEST(test_disp);
    RUN_TEST(test_ionames);
    RUN_TEST(test_ionames_cut_keeps_whole_characters);
    RUN_TEST(test_blocklist_longest);
    return UNITY_END();
}
