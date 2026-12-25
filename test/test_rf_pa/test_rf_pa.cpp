// TBEAM1W-PWR-01 (#1301): boot and runtime path must configure the SX126x PA the same way.
#include <unity.h>
#include "../support/repo_file.h"
#include <cstdint>
#include <fstream>
#include <sstream>
#include <string>

#include "rf_pa.h"

struct MockRadio {
    int calls = 0;
    int8_t power = 0;
    bool optimize = true;
    int16_t setOutputPower(int8_t p, bool o)
    {
        calls++;
        power = p;
        optimize = o;
        return 0;
    }
};

void setUp(void) {}
void tearDown(void) {}

static void test_helper_passes_optimize_false_by_default(void)
{
    MockRadio r;
    TEST_ASSERT_EQUAL_INT16(0, rfApplyOutputPower(r, 12));
    TEST_ASSERT_EQUAL_INT(1, r.calls);
    TEST_ASSERT_EQUAL_INT8(12, r.power);
    TEST_ASSERT_FALSE(r.optimize);
}

// RadioLib 7.1.2 (T-Deck Pro) has no two-argument overload: the table path must compile
// against a radio that only offers setOutputPower(int8_t) and must call exactly that.
struct OneArgRadio {
    int calls = 0;
    int8_t power = 0;
    int16_t setOutputPower(int8_t p)
    {
        calls++;
        power = p;
        return 0;
    }
};

static void test_helper_tdeckpro_keeps_table(void)
{
    OneArgRadio r;
    TEST_ASSERT_EQUAL_INT16(0, rfApplyOutputPowerTable(r, -9));
    TEST_ASSERT_EQUAL_INT(1, r.calls);
    TEST_ASSERT_EQUAL_INT8(-9, r.power);
}

static std::string slurp(const char *rel)
{
    return repo_slurp(rel);
}

static void test_tdeckpro_dispatch_uses_the_one_arg_overload(void)
{
    std::string s = slurp("src/rf_pa.h");
    size_t a = s.find("#if defined(BOARD_T_DECK_PRO)\n    return rfApplyOutputPowerTable(r, power);");
    TEST_ASSERT_TRUE_MESSAGE(a != std::string::npos, "T-Deck Pro must take the one-argument table path");
}

static void test_both_paths_use_the_helper(void)
{
    const char *files[] = {"src/lora_setchip.cpp", "src/esp32/esp32_main.cpp"};
    for (const char *rel : files) {
        std::string s = slurp(rel);
        TEST_ASSERT_TRUE_MESSAGE(s.find("rfApplyOutputPower(radio,") != std::string::npos, rel);
        TEST_ASSERT_TRUE_MESSAGE(s.find("radio.setOutputPower(") == std::string::npos, rel);
        TEST_ASSERT_TRUE_MESSAGE(s.find("#include \"rf_pa.h\"") != std::string::npos, rel);
    }
}

// RX-SINGLE-01: an SX127x takes the SX126x "endless" value as a limit of 1023 symbols and then stops
// receiving, so every receive start must use the per-chip constant.
static void test_endless_receive_is_per_chip(void)
{
    std::string s = slurp("src/esp32/esp32_main.cpp");
    const char *def = "#ifdef SX127X\n#define LORA_RX_ENDLESS 0\n#else\n#define LORA_RX_ENDLESS RADIOLIB_SX126X_RX_TIMEOUT_INF\n#endif";
    TEST_ASSERT_TRUE(s.find(def) != std::string::npos);
    int raw = 0, starts = 0;
    for (size_t p = s.find("RADIOLIB_SX126X_RX_TIMEOUT_INF"); p != std::string::npos; p = s.find("RADIOLIB_SX126X_RX_TIMEOUT_INF", p + 1))
        raw++;
    TEST_ASSERT_EQUAL_INT_MESSAGE(1, raw, "use LORA_RX_ENDLESS");
    const std::string call = "radio.startReceive(";
    for (size_t p = s.find(call); p != std::string::npos; p = s.find(call, p + 1)) {
        starts++;
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, s.compare(p + call.size(), 15, "LORA_RX_ENDLESS"), "startReceive without LORA_RX_ENDLESS");
    }
    TEST_ASSERT_GREATER_THAN_INT(5, starts);
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_endless_receive_is_per_chip);
    RUN_TEST(test_helper_passes_optimize_false_by_default);
    RUN_TEST(test_helper_tdeckpro_keeps_table);
    RUN_TEST(test_tdeckpro_dispatch_uses_the_one_arg_overload);
    RUN_TEST(test_both_paths_use_the_helper);
    return UNITY_END();
}
