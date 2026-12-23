// LIVE-HAZ-01 W2 drivers-a: source pins for LIVE-14, LIVE-15, LIVE-19 (board-only files).
#include <unity.h>
#include <string>
#include "../support/repo_file.h"

void setUp(void) {}
void tearDown(void) {}

static bool has(const std::string &s, const char *n) { return s.find(n) != std::string::npos; }

void test_live14_status_getters_return_bus_result(void)
{
    std::string c = repo_slurp("src/t-deck-pro/bq27220.cpp");
    std::string h = repo_slurp("src/t-deck-pro/bq27220.h");
    TEST_ASSERT_TRUE(has(h, "bool readRegU16Checked("));
    TEST_ASSERT_TRUE(has(c, "return readRegU16Checked(CommandControl,"));
    TEST_ASSERT_TRUE(has(c, "return readRegU16Checked(CommandBatteryStatus,"));
    TEST_ASSERT_TRUE(has(c, "return readRegU16Checked(CommandOperationStatus,"));
    TEST_ASSERT_TRUE(has(c, "return readRegU16Checked(CommandMACData,"));
}

void test_live14_loop_uses_bq_only_on_read_success(void)
{
    std::string l = repo_slurp("src/esp32/loop_actions_esp32.cpp");
    TEST_ASSERT_TRUE(has(l, "const bool bq_read_ok = bq27220.getBatteryStatus(&bq_bs);"));
    TEST_ASSERT_TRUE(has(l, "if(bq_read_ok)"));
}

void test_live15_touch_init_false_on_begin_failure(void)
{
    std::string t = repo_slurp("src/t5-epaper/t5epaper_main.cpp");
    size_t b = t.find("ui.fail what=gt911");
    size_t s = t.find("touch.setHomeButtonCallback");
    TEST_ASSERT_TRUE(b != std::string::npos && s != std::string::npos && b < s);
    size_t r = t.find("return false;", b);
    TEST_ASSERT_TRUE(r != std::string::npos && r < s);
}

void test_live19_memcmp_and_memcpy_operands(void)
{
    std::string c = repo_slurp("src/t-deck-pro/bq27220.cpp");
    TEST_ASSERT_TRUE(has(c, "memcmp(old_data, &buffer[2], 4)"));
    TEST_ASSERT_FALSE(has(c, "*(uint32_t*)&(old_data[0])"));
    TEST_ASSERT_FALSE(has(c, "*(uint32_t*)&(buffer[2])"));
}

// T5-TEST-TX-01: the LoRa test screens send only what the operator sends, and leave the radio on receive.
static std::string t5Body(const std::string &src, const char *sig)
{
    const size_t a = src.find(sig);
    TEST_ASSERT_TRUE_MESSAGE(a != std::string::npos, sig);
    return src.substr(a, src.find("\n}", a) - a);
}

static void test_t5_test_screen_does_not_send_by_itself(void)
{
    const std::string mode = t5Body(repo_slurp("src/t5-epaper/peri_lora.cpp"), "void lora_set_mode(int mode)");
    TEST_ASSERT_TRUE(mode.find("startTransmit(") == std::string::npos);
    TEST_ASSERT_TRUE(mode.find("transmittedFlag = true;") != std::string::npos); // else lora_transmit() never sends

    const std::string ui = repo_slurp("src/t5-epaper/ui.cpp");
    TEST_ASSERT_TRUE(t5Body(ui, "static void lora_test_leave(void)").find("ui_lora_set_mode(LORA_MODE_RECV);") != std::string::npos);
    TEST_ASSERT_TRUE(t5Body(ui, "static void exit2_1(void)").find("lora_test_leave();") != std::string::npos);
    TEST_ASSERT_TRUE(t5Body(ui, "static void exit2_2(void)").find("lora_test_leave();") != std::string::npos);
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_live14_status_getters_return_bus_result);
    RUN_TEST(test_live14_loop_uses_bq_only_on_read_success);
    RUN_TEST(test_live15_touch_init_false_on_begin_failure);
    RUN_TEST(test_live19_memcmp_and_memcpy_operands);
    RUN_TEST(test_t5_test_screen_does_not_send_by_itself);
    return UNITY_END();
}
