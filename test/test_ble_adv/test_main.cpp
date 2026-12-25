// BLE-IOS-NAME-01: the short advert (default, no --blelong) carries the callsign as manufacturer data in the
// scan response, so the phone app can name the node without the GAP name iOS cached from an earlier connection.
// Source pins on bleStackStart() in src/esp32/esp32_main.cpp (NimBLE is not host-buildable).
#include <unity.h>
#include <string>
#include "repo_file.h"

void setUp(void) {}
void tearDown(void) {}

static std::string advBlock(void)
{
    const std::string src = repo_slurp("src/esp32/esp32_main.cpp");
    const size_t a = src.find("static bool bleStackStart(bool startAdv)");
    const size_t b = src.find("pAdvertising->start();", a);
    TEST_ASSERT_TRUE_MESSAGE(a != std::string::npos && b != std::string::npos && a < b, "bleStackStart() advert block not found");
    return src.substr(a, b - a);
}

// the two branches of the advert: [if (bBLElong) .. else) and [else .. end of block)
static void branches(const std::string &blk, std::string &lng, std::string &shrt)
{
    const size_t i = blk.find("if (bBLElong)");
    const size_t e = blk.find("else", i);
    TEST_ASSERT_TRUE_MESSAGE(i != std::string::npos && e != std::string::npos, "bBLElong branches not found");
    lng = blk.substr(i, e - i);
    shrt = blk.substr(e);
}

static void test_short_advert_has_scan_response_with_callsign(void)
{
    std::string lng, shrt;
    branches(advBlock(), lng, shrt);
    const size_t mf = shrt.find("scanResp.setManufacturerData(strBLEManufData)");
    const size_t sr = shrt.find("pAdvertising->setScanResponseData(scanResp)");
    TEST_ASSERT_TRUE_MESSAGE(mf != std::string::npos, "short advert: scan response does not carry the callsign");
    TEST_ASSERT_TRUE_MESSAGE(sr != std::string::npos && mf < sr, "short advert: scan response data not set after filling it");
    TEST_ASSERT_TRUE_MESSAGE(shrt.find("enableScanResponse(true)") != std::string::npos, "short advert: scan response off");
    TEST_ASSERT_TRUE_MESSAGE(advBlock().find("enableScanResponse(false)") == std::string::npos,
                             "scan response switched off somewhere in the advert block");
}

static void test_long_advert_unchanged(void)
{
    std::string lng, shrt;
    branches(advBlock(), lng, shrt);
    TEST_ASSERT_TRUE_MESSAGE(lng.find("pAdvertising->setManufacturerData(strBLEManufData);") != std::string::npos,
                             "long advert lost its manufacturer data");
    TEST_ASSERT_TRUE_MESSAGE(lng.find("pAdvertising->addServiceUUID(SERVICE_UUID);") != std::string::npos,
                             "long advert lost its service UUID");
    TEST_ASSERT_TRUE_MESSAGE(lng.find("enableScanResponse(true)") != std::string::npos, "long advert: scan response off");
}

// The manufacturer string is "MCM" + g_ble_dev_name + "-xxxx-" + node_call; both names are char[10] (<= 9 chars),
// so at most 27 bytes, 29 with length and type: inside the 31-byte scan response. Read the sizes from the source
// so a larger buffer turns this red, and pin the guard plus its log line.
static void test_manufacturer_string_fits_scan_response(void)
{
    const std::string src = repo_slurp("src/esp32/esp32_main.cpp");
    TEST_ASSERT_TRUE_MESSAGE(src.find("char g_ble_dev_name[10]") != std::string::npos, "g_ble_dev_name size changed");
    TEST_ASSERT_TRUE_MESSAGE(src.find("\"MCM%s-%02x%02x-%s\"") != std::string::npos, "manufacturer string format changed");
    const std::string conf = repo_slurp("src/conf_frame.h");
    TEST_ASSERT_TRUE_MESSAGE(conf.find("node_call[10]") != std::string::npos, "node_call size changed");
    const std::string blk = advBlock();
    TEST_ASSERT_TRUE_MESSAGE(blk.find("strBLEManufData.size() <= 29") != std::string::npos, "no size guard");
    TEST_ASSERT_TRUE_MESSAGE(blk.find("ble.fail what=scan_rsp why=too_long len=%u") != std::string::npos, "guard failure not logged");
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_short_advert_has_scan_response_with_callsign);
    RUN_TEST(test_long_advert_unchanged);
    RUN_TEST(test_manufacturer_string_fits_scan_response);
    return UNITY_END();
}
