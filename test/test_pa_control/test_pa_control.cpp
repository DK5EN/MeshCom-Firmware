// Pins of the Heltec V4 radio front end, V4.2 and V4.3 (src/esp32/pa_control.cpp). No such board is on the bench.
#include <unity.h>

#include <map>

#include <Arduino.h>
#include <meshcom_settings.h>

s_meshcom_settings meshcom_settings;

#ifndef INPUT
#define INPUT 0
#define OUTPUT 1
#endif

static std::map<int, int> level, mode;   // -1 = never driven
static int pullOfChip = LOW;             // what the chip pulls GPIO 2 to
static bool readBeforeSupply = false;

#undef pinMode
#undef digitalWrite
#undef digitalRead
static void tPinMode(int pin, int m) { mode[pin] = m; }
static void tDigitalWrite(int pin, int v) { level[pin] = v; }
static int tDigitalRead(int pin)
{
    if (!level.count(P_LORA_PA_POWER) || level[P_LORA_PA_POWER] != HIGH)
        readBeforeSupply = true;
    return pin == P_LORA_PA_EN && mode[pin] == INPUT ? pullOfChip : LOW;
}
#define pinMode tPinMode
#define digitalWrite tDigitalWrite
#define digitalRead tDigitalRead
#include "../../src/esp32/pa_control.cpp"

static int pin(int p) { return mode.count(p) && mode[p] == OUTPUT && level.count(p) ? level[p] : -1; }

void setUp(void) { level.clear(); mode.clear(); readBeforeSupply = false; meshcom_settings.node_rxamp = true; }
void tearDown(void) {}

static void boot(int pull)
{
    pullOfChip = pull;
    initPAControl();
    TEST_ASSERT_FALSE(readBeforeSupply);
    TEST_ASSERT_EQUAL_INT(HIGH, pin(P_LORA_PA_POWER));
    TEST_ASSERT_EQUAL_INT(HIGH, pin(P_LORA_PA_EN));
}

static void test_v43_drives_the_path_pin(void)
{
    boot(HIGH);
    TEST_ASSERT_EQUAL_INT(LOW, pin(P_LORA_PA_CTX));    // receive with the amplifier
    enablePATransmit();
    TEST_ASSERT_EQUAL_INT(HIGH, pin(P_LORA_PA_CTX));
    disablePATransmit();
    TEST_ASSERT_EQUAL_INT(LOW, pin(P_LORA_PA_CTX));
    TEST_ASSERT_EQUAL_INT(-1, pin(P_LORA_PA_TX_EN));
}

static void test_v42_keeps_its_pins(void)
{
    boot(LOW);
    TEST_ASSERT_EQUAL_INT(LOW, pin(P_LORA_PA_TX_EN));
    enablePATransmit();
    TEST_ASSERT_EQUAL_INT(HIGH, pin(P_LORA_PA_TX_EN));
    disablePATransmit();
    TEST_ASSERT_EQUAL_INT(LOW, pin(P_LORA_PA_TX_EN));
    TEST_ASSERT_EQUAL_INT(-1, pin(P_LORA_PA_CTX));
}

static void test_v43_amp_off_bypasses_from_boot(void)
{
    meshcom_settings.node_rxamp = false;
    boot(HIGH);
    TEST_ASSERT_TRUE(paHasRxBypass());
    TEST_ASSERT_EQUAL_INT(HIGH, pin(P_LORA_PA_CTX));   // receive around the amplifier
    enablePATransmit();
    TEST_ASSERT_EQUAL_INT(HIGH, pin(P_LORA_PA_CTX));
    disablePATransmit();
    TEST_ASSERT_EQUAL_INT(HIGH, pin(P_LORA_PA_CTX));
}

static void test_v43_switch_takes_effect_at_once(void)
{
    boot(HIGH);
    meshcom_settings.node_rxamp = false;
    paApplyRxAmp();
    TEST_ASSERT_EQUAL_INT(HIGH, pin(P_LORA_PA_CTX));
    meshcom_settings.node_rxamp = true;
    paApplyRxAmp();
    TEST_ASSERT_EQUAL_INT(LOW, pin(P_LORA_PA_CTX));
}

static void test_v43_switch_waits_for_the_end_of_a_send(void)
{
    boot(HIGH);
    enablePATransmit();
    meshcom_settings.node_rxamp = false;
    paApplyRxAmp();
    TEST_ASSERT_EQUAL_INT(HIGH, pin(P_LORA_PA_CTX));
    meshcom_settings.node_rxamp = true;
    paApplyRxAmp();
    TEST_ASSERT_EQUAL_INT(HIGH, pin(P_LORA_PA_CTX));   // still sending
    meshcom_settings.node_rxamp = false;
    disablePATransmit();
    TEST_ASSERT_EQUAL_INT(HIGH, pin(P_LORA_PA_CTX));
}

static void test_v42_has_no_bypass(void)
{
    meshcom_settings.node_rxamp = false;
    boot(LOW);
    TEST_ASSERT_FALSE(paHasRxBypass());
    paApplyRxAmp();
    TEST_ASSERT_EQUAL_INT(LOW, pin(P_LORA_PA_TX_EN));
    TEST_ASSERT_EQUAL_INT(-1, pin(P_LORA_PA_CTX));
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_v43_drives_the_path_pin);
    RUN_TEST(test_v42_keeps_its_pins);
    RUN_TEST(test_v43_amp_off_bypasses_from_boot);
    RUN_TEST(test_v43_switch_takes_effect_at_once);
    RUN_TEST(test_v43_switch_waits_for_the_end_of_a_send);
    RUN_TEST(test_v42_has_no_bypass);
    return UNITY_END();
}
