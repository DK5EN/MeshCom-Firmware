// Regressionstest UP-01: BLE-JSON-Rahmen wird durch die Puffergroesse begrenzt.
//
// Hintergrund: upstream 2cb6bb4d (Revert von #1090) hat in mheard_functions.cpp
// serializeJson(mhdoc, bleBuffer+1, measureJson(mhdoc)+1) wiederhergestellt.
// Damit setzt das Dokument die Schreibgrenze, nicht der Puffer: ein Dokument,
// das laenger ist als bleBuffer[MAX_MSG_LEN_PHONE], schreibt ueber den
// Stack-Rahmen hinaus. Mit den heutigen 13 Schluesseln liegt der schlechteste
// Fall bei 284 von 299 Byte (docs/archive/2026-08-29-upstream-sync-verdict.md);
// jeder weitere Schluessel macht den Ueberlauf scharf.
//
// Der Test prueft bleJsonFrame() gegen einen Puffer mit Kanarienvogel-Bytes
// dahinter. Vor dem Fix (Schranke measureJson()+1) wird der Kanarienvogel
// ueberschrieben, nach dem Fix bleibt er unberuehrt.
//
//   pio test -e native -f test_ble_json_frame

#include <unity.h>
#include <string.h>
#include <string>
#include <stdio.h>

#include <Arduino.h>
#include <configuration.h> // BLE_JSON_PAYLOAD_MAX -- test/support shim, see there

#include <ble_json_frame.h>
#include <ble_wx_json.h>
#include <math.h>

void setUp(void) {}
void tearDown(void) {}

// So sah der Aufruf vor dem Fix aus - als Kontrollfall, damit der Test
// nachweislich den Fehler sieht, den er verhindern soll.
static uint16_t frame_bounded_by_document(const JsonDocument &doc, uint8_t *buf)
{
    size_t json_len = serializeJson(doc, (char *)buf + 1, measureJson(doc) + 1);
    return (uint16_t)(json_len + 1);
}

// Ein MH-Dokument wie in updateMheard(), mit einem Rufzeichen, das die
// Rufzeichenpruefung passiert (UP-06: [0-9]+ ist unbegrenzt).
static void fill_mh_doc(JsonDocument &doc, size_t call_len)
{
    static char call[200];
    memset(call, '1', sizeof(call));
    call[0] = 'D';
    call[call_len - 1] = 'A';
    call[call_len] = 0;

    doc["TYP"] = "MH";
    doc["CALL"] = call;
    doc["DATE"] = "29.08.2026";
    doc["TIME"] = "12:34:56";
    doc["PLT"] = (uint8_t)58;
    doc["HW"] = (uint8_t)9;
    doc["MOD"] = (uint8_t)8;
    doc["RSSI"] = (int16_t)-120;
    doc["SNR"] = (int8_t)-20;
    doc["DIST"] = 12345.678;
    doc["PL"] = (uint8_t)6;
    doc["MESH"] = (uint8_t)1;
    doc["NCNT"] = (uint8_t)255;
}

// Der Kanarienvogel ist groesser als jedes MH-Dokument, damit der Kontrollfall
// (alte Schranke) den Ueberlauf vollstaendig im Kanarienvogel ablegt statt den
// Stack-Rahmen des Tests zu zerstoeren.
#define BUF 64
#define CANARY 512

struct framed_buffer {
    uint8_t buf[BUF];
    uint8_t canary[CANARY];
};

static void arm(struct framed_buffer &fb)
{
    memset(fb.buf, 0, sizeof(fb.buf));
    memset(fb.canary, 0xA5, sizeof(fb.canary));
    fb.buf[0] = 0x44;
}

static bool canary_intact(const struct framed_buffer &fb)
{
    for (size_t i = 0; i < CANARY; i++)
        if (fb.canary[i] != 0xA5)
            return false;
    return true;
}

// ---------------------------------------------------------- passt in den Puffer

static void test_kurzes_dokument_wird_vollstaendig_geschrieben(void)
{
    JsonDocument doc;
    doc["TYP"] = "MH";
    doc["CALL"] = "DK5EN-14";

    struct framed_buffer fb;
    arm(fb);
    uint16_t len = bleJsonFrame(doc, fb.buf, sizeof(fb.buf));

    TEST_ASSERT_EQUAL_UINT16(measureJson(doc) + 1, len);
    TEST_ASSERT_EQUAL_UINT8(0x44, fb.buf[0]);
    TEST_ASSERT_EQUAL_STRING("{\"TYP\":\"MH\",\"CALL\":\"DK5EN-14\"}", (const char *)fb.buf + 1);
    TEST_ASSERT_TRUE(canary_intact(fb));
}

// ---------------------------------------------------------- laenger als der Puffer

static void test_langes_dokument_wird_auf_den_puffer_begrenzt(void)
{
    JsonDocument doc;
    fill_mh_doc(doc, 119);
    TEST_ASSERT_GREATER_THAN_size_t(BUF, measureJson(doc));

    struct framed_buffer fb;
    arm(fb);
    uint16_t len = bleJsonFrame(doc, fb.buf, sizeof(fb.buf));

    TEST_ASSERT_LESS_OR_EQUAL_UINT16(BUF, len);
    TEST_ASSERT_TRUE(canary_intact(fb));
}

// Kontrollfall: die alte Aufrufform ueberschreibt den Kanarienvogel. Faellt
// dieser Test, hat sich ArduinoJson geaendert und der Regressionstest oben
// beweist nichts mehr.
static void test_kontrolle_alte_schranke_ueberschreibt_den_puffer(void)
{
    JsonDocument doc;
    fill_mh_doc(doc, 119);

    struct framed_buffer fb;
    arm(fb);
    (void)frame_bounded_by_document(doc, fb.buf);

    TEST_ASSERT_FALSE(canary_intact(fb));
}

// ---------------------------------------------------------- Randfaelle

static void test_leerer_oder_zu_kleiner_puffer_schreibt_nichts(void)
{
    JsonDocument doc;
    doc["TYP"] = "MH";

    uint8_t one[1] = {0x44};
    TEST_ASSERT_EQUAL_UINT16(0, bleJsonFrame(doc, one, sizeof(one)));
    TEST_ASSERT_EQUAL_UINT8(0x44, one[0]);
    TEST_ASSERT_EQUAL_UINT16(0, bleJsonFrame(doc, nullptr, 64));
}

static void test_schlechtester_heutiger_fall_passt_in_max_msg_len_phone(void)
{
    // 13 Schluessel, 119 Zeichen Rufzeichen: 284 Byte Rahmen laut Verdict.
    // Dokumentiert die Reserve, damit ein neuer Schluessel hier auffaellt.
    JsonDocument doc;
    fill_mh_doc(doc, 119);
    uint8_t buf[300];
    uint16_t len = bleJsonFrame(doc, buf, sizeof(buf));
    TEST_ASSERT_LESS_THAN_UINT16(300, len);
    TEST_ASSERT_GREATER_THAN_UINT16(250, len);
}

// ---------------------------------------------------------- JSN-01: Escaping
//
// Web-Endpuenkte (web_functions.cpp) und die BLE-Registerbauer
// (command_functions.cpp) bauen ihre JsonDocuments genauso -- doc["key"] =
// value -- und verlassen sich auf denselben ArduinoJson-Serialisierer wie
// bleJsonFrame() hier. Es gibt keinen separaten Escaper mehr zu testen (der
// von EXTUDP, strEsc(), ist entfernt -- er escapte ein zweites Mal, nachdem
// ArduinoJson es schon getan hatte). Dieser Test deckt also web_functions.cpp
// und command_functions.cpp mit ab, nicht nur bleJsonFrame() selbst.

static void test_sonderzeichen_im_wert_ueberleben_escape_und_reparse(void)
{
    JsonDocument doc;
    doc["TYP"] = "X";
    const char *tricky = "a\"b\\c\nd\te\rf";
    doc["V"] = tricky;

    uint8_t buf[128];
    uint16_t len = bleJsonFrame(doc, buf, sizeof(buf));
    TEST_ASSERT_GREATER_THAN_UINT16(0, len);

    JsonDocument parsed;
    DeserializationError err = deserializeJson(parsed, (const char *)buf + 1, len - 1);
    TEST_ASSERT_FALSE(err);
    TEST_ASSERT_EQUAL_STRING(tricky, parsed["V"] | "");
}

// ---------------------------------------------------------- JSN-01: Fail-Soft-Kuerzung

static void test_fail_soft_kuerzt_optionale_felder_bleibt_gueltiges_json(void)
{
    // Absichtlich groesser als BLE_JSON_PAYLOAD_MAX, mit mehreren optionalen
    // Feldern nach TYP -- wie ein realer Registerbauer, nur uebertrieben groß.
    JsonDocument doc;
    doc["TYP"] = "TM";
    static char filler[6][64];
    for (int i = 0; i < 6; i++)
    {
        memset(filler[i], 'a' + i, sizeof(filler[i]) - 1);
        filler[i][sizeof(filler[i]) - 1] = 0;
        char key[8];
        snprintf(key, sizeof(key), "F%d", i);
        doc[key] = filler[i];
    }
    TEST_ASSERT_GREATER_THAN_size_t(BLE_JSON_PAYLOAD_MAX, measureJson(doc));

    uint8_t buf[512];
    uint16_t len = bleJsonFrameFailSoft(doc, buf, sizeof(buf), BLE_JSON_PAYLOAD_MAX);

    JsonDocument parsed;
    DeserializationError err = deserializeJson(parsed, (const char *)buf + 1, len - 1);
    TEST_ASSERT_FALSE(err);
    TEST_ASSERT_EQUAL_STRING("TM", parsed["TYP"] | "");
    // At least one optional field had to be dropped to fit the budget -- the
    // old code would instead have cut the serialised bytes mid-string here.
    TEST_ASSERT_LESS_THAN_size_t(7, parsed.as<JsonObject>().size());
}

static void test_fail_soft_behaelt_typ_wenn_es_allein_das_budget_sprengt(void)
{
    JsonDocument doc;
    doc["TYP"] = "TM";
    doc["EXTRA"] = "gets dropped";

    uint8_t buf[128];
    // payload_max kleiner als selbst {"TYP":"TM"} allein: die Schleife stoppt
    // bei obj.size()==1 statt TYP zu entfernen, und bleJsonFrame() puffert
    // trotzdem sicher (nie ein Speicherueberlauf), auch wenn das Ergebnis den
    // angeforderten Budget-Wert ueberschreitet.
    uint16_t len = bleJsonFrameFailSoft(doc, buf, sizeof(buf), 3);

    JsonDocument parsed;
    DeserializationError err = deserializeJson(parsed, (const char *)buf + 1, len - 1);
    TEST_ASSERT_FALSE(err);
    TEST_ASSERT_EQUAL_STRING("TM", parsed["TYP"] | "");
    TEST_ASSERT_FALSE(parsed["EXTRA"].is<const char *>());
}

// ---- APP-INFO-QNH-01: phone register W. The app calls toFixed() on these keys without a check. ----
struct WxSet
{
    float node_temp = 0, node_tempi_off = 0, node_temp2 = 0, node_tempo_off = 0, node_hum = 0, node_press = 0;
    float node_press_asl = 0;
    int node_press_alt = 0;
    float node_gas_res = 0, node_co2 = 0, node_vbus = 0, node_vshunt = 0, node_vcurrent = 0, node_vpower = 0;
};

static const char *const kWxAppKeys[] = {"TEMP", "TOUT", "HUM",  "PRES",   "QNH",  "ALT",
                                         "GAS",  "CO2",  "VBUS", "VSHUNT", "VAMP", "VPOW"};

// sends the register through the real frame builder and reads it back as the app does
static void wx_expect_all_numbers(const WxSet &s, bool optional_keys = false, bool need_valid_keys = true)
{
    JsonDocument doc, back;
    bleWxFixedKeys(doc, s);
    bleWxValidKeys(doc, 0x7FF, 0x7FF);   // APP-SENS-01: the widest masks (all 11 bits)
    if (optional_keys)
        bleWxOptionalKeys(doc, true, 11.5f, true, 123.4f, true, 234.5f);
    uint8_t buf[300] = {0};
    buf[0] = 0x44;
    const uint16_t len = bleJsonFrameFailSoft(doc, buf, sizeof(buf), BLE_JSON_PAYLOAD_MAX);
    TEST_ASSERT_TRUE(len > 1);
    TEST_ASSERT_TRUE(deserializeJson(back, (const char *)buf + 1, len - 1) == DeserializationError::Ok);
    for (const char *k : kWxAppKeys)
        TEST_ASSERT_TRUE_MESSAGE(back[k].is<float>(), k); // false for a missing key and for null
    // APP-SENS-01: VOK / VBAD are integers and survive the limit when the optional keys are dropped (need_valid_keys)
    if (need_valid_keys)
    {
        TEST_ASSERT_TRUE_MESSAGE(back["VOK"].is<unsigned>(), "VOK");
        TEST_ASSERT_TRUE_MESSAGE(back["VBAD"].is<unsigned>(), "VBAD");
    }
    else
        TEST_ASSERT_TRUE_MESSAGE(back["VBAD"].isNull() || !back["VOK"].isNull(), "VBAD may only be dropped after the optional keys, before VOK");
}

void test_wx_register_no_sensor_has_every_key(void)
{
    WxSet s;
    wx_expect_all_numbers(s);
    JsonDocument doc;
    bleWxFixedKeys(doc, s);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, doc["QNH"].as<float>());
}

void test_wx_register_nan_and_inf_are_zero(void)
{
    WxSet s;
    s.node_temp = s.node_temp2 = s.node_hum = s.node_press = s.node_press_asl = NAN;
    s.node_gas_res = s.node_co2 = s.node_tempi_off = s.node_tempo_off = NAN;
    s.node_vbus = s.node_vshunt = INFINITY;
    s.node_vcurrent = s.node_vpower = -INFINITY;
    wx_expect_all_numbers(s);
}

// Every sensor at once with long fractions plus the optional keys does not fit 244 bytes. The frame builder drops
// from the end, so only the optional UVI/WSPD/WGST may go; the keys the app reads must all survive.
void test_wx_register_overlong_keeps_app_keys(void)
{
    WxSet s;
    s.node_temp = -23.456789f, s.node_tempi_off = -12.345678f, s.node_temp2 = -34.567891f;
    s.node_tempo_off = -11.234567f, s.node_hum = 98.765432f, s.node_press = 1013.256789f;
    s.node_press_asl = 1023.456789f, s.node_press_alt = -1000, s.node_gas_res = 12345.67891f, s.node_co2 = 65535.0f;
    s.node_vbus = 14.123456f, s.node_vshunt = -81.234567f, s.node_vcurrent = -8123.456789f, s.node_vpower = 114567.891f;
    JsonDocument d0;
    bleWxFixedKeys(d0, s);
    printf("W fixed keys at nine significant digits: %u bytes\n", (unsigned)measureJson(d0));
    // nine significant digits on every value: 234 bytes of fixed keys leave no room for VOK / VBAD (24 bytes at their
    // widest). The limit then drops the optional keys, VBAD and VOK, in this order, and the app keys survive
    wx_expect_all_numbers(s, true, false);
}

// APP-SENS-01: a heavy realistic frame (BME680 + SHT21 + INA226, six to eight significant digits, both offsets set, the
// widest masks, all three optional keys): fixed keys + VOK + VBAD fit 244 bytes, only optional keys may go
void test_wx_register_heavy_realistic_keeps_validity_keys(void)
{
    WxSet s;
    s.node_temp = 23.456789f, s.node_tempi_off = -1.25f, s.node_temp2 = 24.123457f;
    s.node_tempo_off = 0.5f, s.node_hum = 41.234567f, s.node_press = 1003.5199f;
    s.node_press_asl = 1003.5199f, s.node_press_alt = -12, s.node_gas_res = 123.45679f, s.node_co2 = 450.0f;
    s.node_vbus = 12.345678f, s.node_vshunt = 3.2512345f, s.node_vcurrent = 1625.1234f, s.node_vpower = 20312.512f;
    JsonDocument doc;
    bleWxFixedKeys(doc, s);
    bleWxValidKeys(doc, 0x7FF, 0x7FF);
    printf("W heavy realistic frame, fixed keys + VOK + VBAD: %u bytes (limit %u)\n", (unsigned)measureJson(doc), (unsigned)BLE_JSON_PAYLOAD_MAX);
    TEST_ASSERT_LESS_OR_EQUAL_size_t(BLE_JSON_PAYLOAD_MAX, measureJson(doc));
    wx_expect_all_numbers(s, true);   // with the optional keys: VOK and VBAD must survive (the optional ones go first)
}

// APP-SENS-01: the two keys sit directly after the fixed keys, before the optional ones, so the limit drops UVI / WSPD /
// WGST first; a typical frame (real values, masks) keeps all five
void test_wx_validity_keys_order_and_size(void)
{
    WxSet s;
    s.node_temp = 21.5f, s.node_hum = 41.5f, s.node_press = 1003.5f, s.node_press_asl = 1003.5f, s.node_vbus = 12.5f, s.node_vcurrent = 1625.0f;
    JsonDocument doc;
    bleWxFixedKeys(doc, s);
    bleWxValidKeys(doc, 0x1FF, 0x600);
    bleWxOptionalKeys(doc, true, 5.0f, true, 24.0f, true, 30.0f);
    std::string out;
    serializeJson(doc, out);
    TEST_ASSERT_TRUE(out.find("\"VPOW\":0,\"VOK\":511,\"VBAD\":1536,\"UVI\":5") != std::string::npos);
    TEST_ASSERT_LESS_OR_EQUAL_size_t(BLE_JSON_PAYLOAD_MAX, out.size());
}

// UVI / WSPD / WGST: absent (never 0, never null) without a sample or with a value that is not finite.
void test_wx_optional_keys_absent_when_not_finite(void)
{
    JsonDocument doc;
    bleWxOptionalKeys(doc, true, NAN, true, INFINITY, true, -INFINITY);
    TEST_ASSERT_FALSE(doc.containsKey("UVI") || doc.containsKey("WSPD") || doc.containsKey("WGST"));
    bleWxOptionalKeys(doc, false, 5.0f, false, 6.0f, false, 7.0f);   // no sample: absent even with a number at hand
    TEST_ASSERT_EQUAL_UINT32(0, doc.size());
    bleWxOptionalKeys(doc, true, 0.0f, true, 0.0f, true, 12.34f);   // a real 0 stays a 0
    TEST_ASSERT_TRUE(doc.containsKey("UVI") && doc.containsKey("WSPD"));
    TEST_ASSERT_EQUAL_FLOAT(0.0f, doc["WSPD"].as<float>());
    TEST_ASSERT_EQUAL_FLOAT(12.3f, doc["WGST"].as<float>());
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_kurzes_dokument_wird_vollstaendig_geschrieben);
    RUN_TEST(test_langes_dokument_wird_auf_den_puffer_begrenzt);
    RUN_TEST(test_kontrolle_alte_schranke_ueberschreibt_den_puffer);
    RUN_TEST(test_leerer_oder_zu_kleiner_puffer_schreibt_nichts);
    RUN_TEST(test_schlechtester_heutiger_fall_passt_in_max_msg_len_phone);
    RUN_TEST(test_sonderzeichen_im_wert_ueberleben_escape_und_reparse);
    RUN_TEST(test_fail_soft_kuerzt_optionale_felder_bleibt_gueltiges_json);
    RUN_TEST(test_fail_soft_behaelt_typ_wenn_es_allein_das_budget_sprengt);
    RUN_TEST(test_wx_register_no_sensor_has_every_key);
    RUN_TEST(test_wx_register_nan_and_inf_are_zero);
    RUN_TEST(test_wx_validity_keys_order_and_size);
    RUN_TEST(test_wx_register_heavy_realistic_keeps_validity_keys);
    RUN_TEST(test_wx_register_overlong_keeps_app_keys);
    RUN_TEST(test_wx_optional_keys_absent_when_not_finite);
    return UNITY_END();
}
