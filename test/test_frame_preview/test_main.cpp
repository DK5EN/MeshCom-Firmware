// WEB-UI-02 D5 "what would go out now": source pins that the preview paths share code with the send paths
// and that the send paths keep their old behaviour. loop_functions.cpp is not compiled by a native env, so
// the call sites are pinned by source text (test/support/repo_file.h).
#include <unity.h>
#include "../support/repo_file.h"
#include <string>

void setUp(void) {}
void tearDown(void) {}

static std::string src;

// Text of the function starting at the line that begins with `head`, up to the next line "}" at column 0.
static std::string funcBody(const char *head)
{
    const std::string key = std::string("\n") + head;
    size_t a = src.find(key);
    TEST_ASSERT_TRUE_MESSAGE(a != std::string::npos, head);
    size_t b = src.find("\n}\n", a);
    TEST_ASSERT_TRUE(b != std::string::npos);
    return src.substr(a, b - a);
}

static int countOf(const std::string &hay, const std::string &needle)
{
    int n = 0;
    for (size_t p = hay.find(needle); p != std::string::npos; p = hay.find(needle, p + 1))
        n++;
    return n;
}

void test_send_position_calls_keep_old_argument_list(void)   // ALT-QNH: altitude is nodeAltNow(), the alt parameter is unused
{
    const std::string body = funcBody("void sendPosition(");
    const std::string tail = "co2, qfe, qnh).c_str());";
    TEST_ASSERT_EQUAL_INT(2, countOf(body, "PositionToAPRS("));
    TEST_ASSERT_EQUAL_INT(1, countOf(body, "PositionToAPRS(true, false, true, lat, lat_c, lon, lon_c, nodeAltNow(), press, hum, temp, temp2, gasres, " + tail));
    TEST_ASSERT_EQUAL_INT(1, countOf(body, "PositionToAPRS(true, bsendTele, true, lat, lat_c, lon, lon_c, nodeAltNow(), press, hum, temp, temp2, gasres, " + tail));
    TEST_ASSERT_TRUE(body.find("dryRun") == std::string::npos);
    // the third caller (WX path) keeps its argument list as well
    TEST_ASSERT_TRUE(src.find("PositionToAPRS(true, false, true, lat, lat_c, lon, lon_c, ALT_UNSET, 0, 0, NAN, temp2, 0, 0, 0, 0).c_str()") != std::string::npos);
}

void test_position_dryrun_skips_only_the_drop_record(void)
{
    const std::string body = funcBody("String PositionToAPRS(");
    TEST_ASSERT_TRUE(body.find("bool dryRun, PosTextFit *fitOut") != std::string::npos);
    TEST_ASSERT_TRUE(body.find("if(!dryRun && posTextDropRecord(txtFit, strlen(strconcat)))") != std::string::npos);
    TEST_ASSERT_EQUAL_INT(1, countOf(body, "posTextDropRecord("));
    // the budget itself is not re-implemented
    TEST_ASSERT_EQUAL_INT(1, countOf(body, "posTextFit("));
}

void test_own_position_payload_uses_the_periodic_fields_and_precision(void)
{
    const std::string body = funcBody("String buildOwnPositionPayload(");
    TEST_ASSERT_TRUE(body.find("posPrecisionRound(meshcom_settings.node_lat, meshcom_settings.node_pospre)") != std::string::npos);
    TEST_ASSERT_TRUE(body.find("posPrecisionRound(meshcom_settings.node_lon, meshcom_settings.node_pospre)") != std::string::npos);
    TEST_ASSERT_TRUE(body.find("meshcom_settings.node_press_alt, meshcom_settings.node_press_asl, dryRun, &fit)") != std::string::npos);
    TEST_ASSERT_TRUE(body.find("posTextFit(") == std::string::npos);
    TEST_ASSERT_TRUE(body.find("sendPosition(") == std::string::npos);
}

void test_send_telemetry_uses_the_shared_builder(void)
{
    const std::string body = funcBody("void sendTelemetry(int ID)");
    TEST_ASSERT_TRUE(body.find("telemetryBuildFrame(ID, false, msg_text, sizeof(msg_text))") != std::string::npos);
    // the keyword chain lives once, in the builder
    TEST_ASSERT_EQUAL_INT(1, countOf(src, "strValue == \"vcurrent\""));
    TEST_ASSERT_TRUE(body.find("strValue ==") == std::string::npos);
}

// GW-TELE-01: a gateway hands its telemetry to the server only while the server answers, otherwise it goes out over LoRa
void test_telemetry_of_a_gateway_needs_a_live_server(void)
{
    const std::string body = funcBody("void sendTelemetry(int ID)");
    TEST_ASSERT_TRUE(body.find("const bool bToServer = gwLinkServerAlive(bGATEWAY, meshcom_settings.node_hasIPaddress, millis());") != std::string::npos);
    const size_t udp = body.find("if(bToServer)");
    const size_t els = body.find("else", udp);
    const size_t lora = body.find("addTxRingEntry(msg_buffer, (uint16_t)aprsmsg.msg_len", udp);
    TEST_ASSERT_TRUE(udp != std::string::npos && els != std::string::npos && lora != std::string::npos);
    TEST_ASSERT_TRUE(body.find("addNodeData(", udp) < els);
    TEST_ASSERT_TRUE(els < lora);
    TEST_ASSERT_EQUAL_INT(1, countOf(body, "addNodeData("));
}

void test_telemetry_preview_has_no_side_effects(void)
{
    const std::string body = funcBody("bool telemetryPreview(");
    TEST_ASSERT_TRUE(body.find("telemetryBuildFrame(0, true,") != std::string::npos);
    TEST_ASSERT_TRUE(body.find("iNextTelemetry") == std::string::npos);
    TEST_ASSERT_TRUE(body.find("wxGustReset") == std::string::npos);
    TEST_ASSERT_TRUE(body.find("wxMeanReset") == std::string::npos);
    TEST_ASSERT_TRUE(body.find("memset") == std::string::npos);
    TEST_ASSERT_TRUE(body.find("finalizeAndSendAPRS") == std::string::npos);
    TEST_ASSERT_TRUE(body.find("addTxRingEntry") == std::string::npos);
}

void test_builder_guards_every_side_effect_with_dryrun(void)
{
    const std::string body = funcBody("static bool telemetryBuildFrame(");
    TEST_ASSERT_EQUAL_INT(1, countOf(body, "iNextTelemetry++"));
    TEST_ASSERT_TRUE(body.find("if(!dryRun)\n        {\n            iNextTelemetry++;") != std::string::npos);
    TEST_ASSERT_TRUE(body.find("if(!dryRun)\n            {\n                if(DBG_WX)") != std::string::npos);
    TEST_ASSERT_TRUE(body.find("if(!dryRun)\n            {\n                memset(meshcom_settings.node_parm_1") != std::string::npos);
    TEST_ASSERT_TRUE(body.find("dryRun ? strTelemetryLocal : ::strTelemetry") != std::string::npos);
    TEST_ASSERT_TRUE(body.find("finalizeAndSendAPRS") == std::string::npos);
}

int main(int, char **)
{
    src = repo_slurp("src/loop_functions.cpp");
    UNITY_BEGIN();
    RUN_TEST(test_send_position_calls_keep_old_argument_list);
    RUN_TEST(test_position_dryrun_skips_only_the_drop_record);
    RUN_TEST(test_own_position_payload_uses_the_periodic_fields_and_precision);
    RUN_TEST(test_send_telemetry_uses_the_shared_builder);
    RUN_TEST(test_telemetry_of_a_gateway_needs_a_live_server);
    RUN_TEST(test_telemetry_preview_has_no_side_effects);
    RUN_TEST(test_builder_guards_every_side_effect_with_dryrun);
    return UNITY_END();
}
