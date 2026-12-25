// TBEAM1W-PWR-02: T-Beam 1W PA cap by supply voltage (src/tbeam1w_pa_cap.h).
#include <unity.h>
#include "../support/repo_file.h"
#include <cstdint>
#include <string>

#include "tbeam1w_pa_cap.h"

void setUp(void) {}
void tearDown(void) {}

static int8_t band(float mv, bool present, bool settled, int8_t prev)
{
    return tbeam1wPowerCap(mv, present, settled, prev);
}

static void test_constants(void)
{
    TEST_ASSERT_EQUAL_INT8(16, TBEAM1W_CAP_USB);
    TEST_ASSERT_EQUAL_INT8(18, TBEAM1W_CAP_BAT_LOW);
    TEST_ASSERT_EQUAL_INT8(19, TBEAM1W_CAP_BAT_HIGH);
}

static void test_usb_zero_mv(void)
{
    TEST_ASSERT_EQUAL_INT8(16, band(0.0f, true, true, 19));
    TEST_ASSERT_EQUAL_INT8(16, band(0.0f, true, true, 18));
    TEST_ASSERT_EQUAL_INT8(16, band(-5.0f, true, true, 18));
}

// The board reports any reading below 5000 mV as 0 = USB (read_batt(), batt_functions.cpp): a floating
// ADC on USB with a misfiring battery detector must still give the USB band, settled or not.
static void test_below_5v_is_usb(void)
{
    TEST_ASSERT_EQUAL_INT8(16, band(4800.0f, true, true, 18));
    TEST_ASSERT_EQUAL_INT8(16, band(4999.0f, true, false, 19));
    TEST_ASSERT_EQUAL_INT8(18, band(5000.0f, true, true, 18));
}

static void test_not_present(void)
{
    TEST_ASSERT_EQUAL_INT8(16, band(7800.0f, false, true, 19));
    TEST_ASSERT_EQUAL_INT8(16, band(7800.0f, false, false, 18));
}

static void test_present_not_settled(void)
{
    TEST_ASSERT_EQUAL_INT8(18, band(8000.0f, true, false, 16));
    TEST_ASSERT_EQUAL_INT8(18, band(8000.0f, true, false, 19));
    TEST_ASSERT_EQUAL_INT8(18, band(5000.0f, true, false, 19));
}

static void test_hysteresis_up_and_down(void)
{
    // rising from 18: stays until 7300
    TEST_ASSERT_EQUAL_INT8(18, band(7200.0f, true, true, 18));
    TEST_ASSERT_EQUAL_INT8(18, band(7299.0f, true, true, 18));
    TEST_ASSERT_EQUAL_INT8(19, band(7300.0f, true, true, 18));
    // falling from 19: stays until below 7100
    TEST_ASSERT_EQUAL_INT8(19, band(7200.0f, true, true, 19));
    TEST_ASSERT_EQUAL_INT8(19, band(7100.0f, true, true, 19));
    TEST_ASSERT_EQUAL_INT8(18, band(7099.0f, true, true, 19));
    // from USB / first reading: dead band counts as the lower battery band
    TEST_ASSERT_EQUAL_INT8(18, band(7200.0f, true, true, 16));
    TEST_ASSERT_EQUAL_INT8(19, band(7400.0f, true, true, 16));
    TEST_ASSERT_EQUAL_INT8(18, band(5100.0f, true, true, 16));
}

static void test_min_helper(void)
{
    TEST_ASSERT_EQUAL_INT8(-9, tbeam1wEffectivePower(-9, 16));
    TEST_ASSERT_EQUAL_INT8(15, tbeam1wEffectivePower(15, 16));
    TEST_ASSERT_EQUAL_INT8(16, tbeam1wEffectivePower(16, 16));
    TEST_ASSERT_EQUAL_INT8(16, tbeam1wEffectivePower(17, 16));
    TEST_ASSERT_EQUAL_INT8(19, tbeam1wEffectivePower(22, 19));
}

static void test_lookup_ends(void)
{
    TEST_ASSERT_EQUAL_INT16(48, tbeam1wEstimateDbmx10(-9, false));
    TEST_ASSERT_EQUAL_INT16(307, tbeam1wEstimateDbmx10(22, false));
    TEST_ASSERT_EQUAL_INT16(49, tbeam1wEstimateDbmx10(-9, true));
    TEST_ASSERT_EQUAL_INT16(326, tbeam1wEstimateDbmx10(22, true));
    TEST_ASSERT_EQUAL_INT16(48, tbeam1wEstimateDbmx10(-30, false));   // clamped
    TEST_ASSERT_EQUAL_INT16(326, tbeam1wEstimateDbmx10(99, true));
    TEST_ASSERT_EQUAL_INT16(291, tbeam1wEstimateDbmx10(16, false));
    TEST_ASSERT_EQUAL_INT16(300, tbeam1wEstimateDbmx10(16, true));
}

static void test_no_fold_back(void)
{
    const int8_t caps[3] = {TBEAM1W_CAP_USB, TBEAM1W_CAP_BAT_LOW, TBEAM1W_CAP_BAT_HIGH};
    for (int c = 0; c < 3; c++) {
        TEST_ASSERT_TRUE(caps[c] < 22);
        const bool bat = caps[c] != TBEAM1W_CAP_USB;
        int16_t prev = -32768;
        for (int s = -9; s <= 22; s++) {
            const int16_t out = tbeam1wEstimateDbmx10(tbeam1wEffectivePower((int8_t)s, caps[c]), bat);
            TEST_ASSERT_TRUE_MESSAGE(out >= prev, "output fell when the setting rose");
            prev = out;
        }
    }
}

static void test_capped_helper_off_board_is_identity(void)
{
    // no BOARD_TBEAM_1W in this env: every other board keeps today's behaviour
    TEST_ASSERT_EQUAL_INT8(22, tbeam1wCappedPower(22));
    TEST_ASSERT_EQUAL_INT8(-9, tbeam1wCappedPower(-9));
}

static void test_power_text(void)
{
    char b[96];
    tbeam1wPowerText(b, sizeof b, 20, 19, true);
    TEST_ASSERT_EQUAL_STRING("20 dBm (effective 19, about 32 dBm / 1.6 W)", b);
    tbeam1wPowerText(b, sizeof b, 22, 16, false);
    TEST_ASSERT_EQUAL_STRING("22 dBm (effective 16, about 29 dBm / 813 mW)", b);
    tbeam1wPowerText(b, sizeof b, 2, 16, false);
    TEST_ASSERT_EQUAL_STRING("2 dBm (effective 2, about 16 dBm / 43 mW)", b);
}

static void test_source_pins(void)
{
    const std::string boot = repo_slurp("src/esp32/esp32_main.cpp");
    const std::string run = repo_slurp("src/lora_setchip.cpp");
    TEST_ASSERT_TRUE(boot.find("rfApplyOutputPower(radio, tbeam1wCappedPower(tx_power))") != std::string::npos);
    TEST_ASSERT_TRUE(run.find("rfApplyOutputPower(radio, tbeam1wCappedPower(tx_power))") != std::string::npos);
    TEST_ASSERT_TRUE(boot.find("rfApplyOutputPower(radio, tx_power)") == std::string::npos);
    TEST_ASSERT_TRUE(run.find("rfApplyOutputPower(radio, tx_power)") == std::string::npos);
    TEST_ASSERT_TRUE(boot.find("#include \"tbeam1w_pa_cap.h\"") != std::string::npos);
    TEST_ASSERT_TRUE(run.find("#include \"tbeam1w_pa_cap.h\"") != std::string::npos);
    // write-back stores the uncapped value, and happens before the capped apply
    const size_t wb = boot.find("meshcom_settings.node_power = tx_power;");
    const size_t ap = boot.find("rfApplyOutputPower(radio, tbeam1wCappedPower(tx_power))");
    TEST_ASSERT_TRUE(wb != std::string::npos && ap != std::string::npos && wb < ap);
    TEST_ASSERT_TRUE(boot.find("meshcom_settings.node_power = tbeam1w") == std::string::npos);
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_constants);
    RUN_TEST(test_usb_zero_mv);
    RUN_TEST(test_below_5v_is_usb);
    RUN_TEST(test_not_present);
    RUN_TEST(test_present_not_settled);
    RUN_TEST(test_hysteresis_up_and_down);
    RUN_TEST(test_min_helper);
    RUN_TEST(test_lookup_ends);
    RUN_TEST(test_no_fold_back);
    RUN_TEST(test_capped_helper_off_board_is_identity);
    RUN_TEST(test_power_text);
    RUN_TEST(test_source_pins);
    return UNITY_END();
}
