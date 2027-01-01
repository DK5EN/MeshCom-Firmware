// Host tests for the APRS-IS weather field list (src/aprs_wx_fields.h) and the refusal rule
// (src/aprs_wx_refuse.h), WEBUI-EXT-APRSWX B.5 / B.7. Run: pio test -e native_aprswx
#include <unity.h>
#include <string.h>

#include "aprs_wx_fields.h"
#include "aprs_wx_refuse.h"

void setUp() {}
void tearDown() {}

static uint8_t m;
static char canon[APRSWX_FIELDS_BUF];
static const char *why;

static bool parse(const char *l)
{
    m = 0;
    canon[0] = 0x00;
    why = NULL;
    return aprsWxFieldsParse(l, &m, canon, sizeof(canon), &why);
}

static void test_default_list()
{
    TEST_ASSERT_TRUE(parse(APRSWX_FIELDS_DEFAULT));
    TEST_ASSERT_EQUAL_STRING("wind,gust,t:main,hum,b:qnh", canon);
    TEST_ASSERT_EQUAL_UINT8(APRSWX_F_WIND | APRSWX_F_GUST | APRSWX_F_TMAIN | APRSWX_F_HUM | APRSWX_F_QNH, m);
    TEST_ASSERT_TRUE(strlen(APRSWX_FIELDS_DEFAULT) <= 40);
}

static void test_canonical_report_order_and_spaces_and_case()
{
    TEST_ASSERT_TRUE(parse(" B:QNH , hum,t:second ,Gust,wind"));
    TEST_ASSERT_EQUAL_STRING("wind,gust,t:second,hum,b:qnh", canon);
    TEST_ASSERT_TRUE(parse("b:station,t:main"));
    TEST_ASSERT_EQUAL_STRING("t:main,b:station", canon);
    TEST_ASSERT_EQUAL_UINT8(APRSWX_F_TMAIN | APRSWX_F_BSTA, m);
    TEST_ASSERT_TRUE(parse("hum"));
    TEST_ASSERT_EQUAL_STRING("hum", canon);
}

static void test_longest_list_fits()
{
    TEST_ASSERT_TRUE(parse("wind,gust,t:second,hum,b:station"));
    TEST_ASSERT_TRUE(strlen(canon) <= 40);
}

// rain: its own word, report order between temperature and humidity; never a report on its own
static void test_rain_word()
{
    TEST_ASSERT_TRUE(parse("hum,rain,t:main"));
    TEST_ASSERT_EQUAL_STRING("t:main,rain,hum", canon);
    TEST_ASSERT_EQUAL_UINT8(APRSWX_F_TMAIN | APRSWX_F_RAIN | APRSWX_F_HUM, m);
    TEST_ASSERT_TRUE(parse("wind,gust,t:second,rain,hum,b:station"));
    TEST_ASSERT_EQUAL_STRING("wind,gust,t:second,rain,hum,b:station", canon);
    TEST_ASSERT_TRUE(strlen(canon) < APRSWX_FIELDS_BUF);
    TEST_ASSERT_FALSE(parse("wind,rain"));
    TEST_ASSERT_EQUAL_STRING(APRSWX_WHY_NONE, why);
    TEST_ASSERT_EQUAL_STRING("wind,gust,t:main,hum,b:qnh", APRSWX_FIELDS_DEFAULT);
}

static void test_refuse_unknown_word()
{
    TEST_ASSERT_FALSE(parse("wind,snow,hum"));
    TEST_ASSERT_EQUAL_STRING(APRSWX_WHY_UNKNOWN, why);
    TEST_ASSERT_FALSE(parse("wind,,hum"));
    TEST_ASSERT_EQUAL_STRING(APRSWX_WHY_UNKNOWN, why);
    TEST_ASSERT_FALSE(parse("hum,"));
    TEST_ASSERT_EQUAL_STRING(APRSWX_WHY_UNKNOWN, why);
    TEST_ASSERT_FALSE(parse("t:third"));
    TEST_ASSERT_EQUAL_STRING(APRSWX_WHY_UNKNOWN, why);
    TEST_ASSERT_FALSE(parse("t:mainmainmainmain"));
    TEST_ASSERT_EQUAL_STRING(APRSWX_WHY_UNKNOWN, why);
}

static void test_refuse_double_field()
{
    TEST_ASSERT_FALSE(parse("t:main,t:second"));
    TEST_ASSERT_EQUAL_STRING(APRSWX_WHY_DOUBLE, why);
    TEST_ASSERT_FALSE(parse("b:qnh,hum,b:station"));
    TEST_ASSERT_EQUAL_STRING(APRSWX_WHY_DOUBLE, why);
    TEST_ASSERT_FALSE(parse("hum,hum"));
    TEST_ASSERT_EQUAL_STRING(APRSWX_WHY_DOUBLE, why);
    TEST_ASSERT_FALSE(parse("wind,wind,hum"));
    TEST_ASSERT_EQUAL_STRING(APRSWX_WHY_DOUBLE, why);
}

static void test_refuse_gust_without_wind()
{
    TEST_ASSERT_FALSE(parse("gust,hum"));
    TEST_ASSERT_EQUAL_STRING(APRSWX_WHY_GUST, why);
    TEST_ASSERT_TRUE(parse("wind,gust,hum"));
}

static void test_refuse_nothing_to_report()
{
    TEST_ASSERT_FALSE(parse(""));
    TEST_ASSERT_EQUAL_STRING(APRSWX_WHY_NONE, why);
    TEST_ASSERT_FALSE(parse("   "));
    TEST_ASSERT_EQUAL_STRING(APRSWX_WHY_NONE, why);
    TEST_ASSERT_FALSE(parse("wind,gust"));
    TEST_ASSERT_EQUAL_STRING(APRSWX_WHY_NONE, why);
    TEST_ASSERT_FALSE(parse("wind"));
    TEST_ASSERT_EQUAL_STRING(APRSWX_WHY_NONE, why);
    TEST_ASSERT_EQUAL_STRING("Choose at least one of temperature, humidity, pressure.", why);
}

static void test_refuse_too_long_and_untouched_outputs()
{
    m = 0x55;
    strcpy(canon, "keep");
    TEST_ASSERT_FALSE(aprsWxFieldsParse("wind,gust,t:main,hum,b:qnh,wind,gust,t:main,hum", &m, canon, sizeof(canon), &why));
    TEST_ASSERT_EQUAL_STRING(APRSWX_WHY_LONG, why);
    TEST_ASSERT_EQUAL_UINT8(0x55, m);
    TEST_ASSERT_EQUAL_STRING("keep", canon);
    TEST_ASSERT_FALSE(aprsWxFieldsParse(NULL, &m, canon, sizeof(canon), NULL));   // NULL why / list are safe
}

static void test_mask_or_default_falls_back()
{
    TEST_ASSERT_EQUAL_UINT8(APRSWX_F_TSEC | APRSWX_F_HUM, aprsWxFieldsMaskOrDefault("t:second,hum"));
    const uint8_t def = APRSWX_F_WIND | APRSWX_F_GUST | APRSWX_F_TMAIN | APRSWX_F_HUM | APRSWX_F_QNH;
    TEST_ASSERT_EQUAL_UINT8(def, aprsWxFieldsMaskOrDefault(""));
    TEST_ASSERT_EQUAL_UINT8(def, aprsWxFieldsMaskOrDefault("garbage"));
    TEST_ASSERT_EQUAL_UINT8(def, aprsWxFieldsMaskOrDefault(NULL));
}

static void test_to_string_small_buffer_never_overruns()
{
    char b[8];
    memset(b, 'x', sizeof(b));
    size_t n = aprsWxFieldsToString(0x7F, b, sizeof(b));
    TEST_ASSERT_TRUE(n < sizeof(b));
    TEST_ASSERT_EQUAL(strlen(b), n);
}

// --- B.7 refusal, first failing check in table order ------------------------------------------------------------
static AprsWxRefuseIn allOk()
{
    AprsWxRefuseIn in;
    in.wxcall_ok = true;
    in.passcode_set = true;
    in.wifi_ok = true;
    in.fields_mask = APRSWX_F_WIND | APRSWX_F_GUST | APRSWX_F_TMAIN | APRSWX_F_HUM | APRSWX_F_QNH;
    return in;
}

static void test_refuse_each_row_exact_text()
{
    AprsWxRefuseIn in = allOk();
    TEST_ASSERT_NULL(aprsWxRefuseWhy(in));

    in = allOk(); in.wxcall_ok = false;
    TEST_ASSERT_EQUAL_STRING("Set a WX call first (CALL-SSID, not the node call).", aprsWxRefuseWhy(in));
    in = allOk(); in.passcode_set = false;
    TEST_ASSERT_EQUAL_STRING("Set the APRS-IS passcode first.", aprsWxRefuseWhy(in));
    in = allOk(); in.wifi_ok = false;
    TEST_ASSERT_EQUAL_STRING("Set a Wi-Fi network first (Settings, IP network; AP mode off).", aprsWxRefuseWhy(in));
    in = allOk(); in.fields_mask = APRSWX_F_WIND | APRSWX_F_GUST;
    TEST_ASSERT_EQUAL_STRING("Choose at least one of temperature, humidity, pressure.", aprsWxRefuseWhy(in));
}

static void test_refuse_order_is_table_order()
{
    AprsWxRefuseIn in;
    in.wxcall_ok = false; in.passcode_set = false; in.wifi_ok = false; in.fields_mask = 0;
    TEST_ASSERT_EQUAL_STRING(APRSWX_REFUSE_WXCALL, aprsWxRefuseWhy(in));
    in.wxcall_ok = true;
    TEST_ASSERT_EQUAL_STRING(APRSWX_REFUSE_PASS, aprsWxRefuseWhy(in));
    in.passcode_set = true;
    TEST_ASSERT_EQUAL_STRING(APRSWX_REFUSE_WIFI, aprsWxRefuseWhy(in));
    in.wifi_ok = true;
    TEST_ASSERT_EQUAL_STRING(APRSWX_WHY_NONE, aprsWxRefuseWhy(in));
    in.fields_mask = APRSWX_F_BSTA;
    TEST_ASSERT_NULL(aprsWxRefuseWhy(in));
}

// APRSWX-NOW-01: "Send weather report now" did nothing and said nothing while the reports were off
void test_send_now_is_refused_while_reports_are_off(void)
{
    TEST_ASSERT_EQUAL_STRING("Weather reports are off: switch them on first.", aprsWxSendRefuseWhy(false, NULL));
    TEST_ASSERT_EQUAL_STRING(APRSWX_REFUSE_OFF, aprsWxSendRefuseWhy(false, APRSWX_REFUSE_PASS));
    TEST_ASSERT_EQUAL_STRING(APRSWX_REFUSE_PASS, aprsWxSendRefuseWhy(true, APRSWX_REFUSE_PASS));
    TEST_ASSERT_NULL(aprsWxSendRefuseWhy(true, NULL));
}

static void test_refuse_any_one_value_is_enough()
{
    AprsWxRefuseIn in = allOk();
    const uint8_t one[] = {APRSWX_F_TMAIN, APRSWX_F_TSEC, APRSWX_F_HUM, APRSWX_F_QNH, APRSWX_F_BSTA};
    for(uint8_t f : one)
    {
        in.fields_mask = f;
        TEST_ASSERT_NULL(aprsWxRefuseWhy(in));
    }
}

// --- settings row: NVS key length and default ---------------------------------------------------------------
static void test_setting_key_and_default()
{
    TEST_ASSERT_TRUE(strlen("node_aprswxfld") <= 15);
    TEST_ASSERT_TRUE(sizeof(APRSWX_FIELDS_DEFAULT) <= APRSWX_FIELDS_BUF);
}

// Web data-fields renders this string: an invalid stored list shows the list the node actually sends (the default),
// a valid one its canonical form (advisor round 2, campaign WEBUI-EXT wave 4).
static void test_effective_list_string_for_the_web(void)
{
    const char *bad[] = {"wind", "wind,foo,hum", "t:main,t:second", "", "gust"};
    for(const char *b : bad)
    {
        char out[48];
        aprsWxFieldsToString(aprsWxFieldsMaskOrDefault(b), out, sizeof(out));
        TEST_ASSERT_EQUAL_STRING_MESSAGE("wind,gust,t:main,hum,b:qnh", out, b);
    }
    char out[48];
    aprsWxFieldsToString(aprsWxFieldsMaskOrDefault("HUM, t:second"), out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("t:second,hum", out);
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_default_list);
    RUN_TEST(test_canonical_report_order_and_spaces_and_case);
    RUN_TEST(test_longest_list_fits);
    RUN_TEST(test_rain_word);
    RUN_TEST(test_refuse_unknown_word);
    RUN_TEST(test_refuse_double_field);
    RUN_TEST(test_refuse_gust_without_wind);
    RUN_TEST(test_refuse_nothing_to_report);
    RUN_TEST(test_refuse_too_long_and_untouched_outputs);
    RUN_TEST(test_mask_or_default_falls_back);
    RUN_TEST(test_to_string_small_buffer_never_overruns);
    RUN_TEST(test_refuse_each_row_exact_text);
    RUN_TEST(test_refuse_order_is_table_order);
    RUN_TEST(test_send_now_is_refused_while_reports_are_off);
    RUN_TEST(test_refuse_any_one_value_is_enough);
    RUN_TEST(test_setting_key_and_default);
    RUN_TEST(test_effective_list_string_for_the_web);
    return UNITY_END();
}
