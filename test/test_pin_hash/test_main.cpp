// IMAGE-SLIM-01 item 1: pinHashSha256() of src/pin_hash.h must equal the CryptoCell hash it replaces,
// i.e. SHA-256 of the 6-digit zero-padded decimal text (vectors from Python hashlib).
//
//   pio test -e native_pin_hash

#include <unity.h>

#include <stdint.h>
#include <string.h>

#include <pin_hash.h>

#include "repo_file.h"

static void expectPin(uint32_t pin, const char *want)
{
    uint8_t d[32];
    char hex[65];
    pinHashSha256(pin, d);
    hexLower(d, 32, hex);
    TEST_ASSERT_EQUAL_STRING(want, hex);
}

void test_pin_vectors(void)
{
    expectPin(0, "91b4d142823f7d20c5f08df69122de43f35f057a988d9619f6d3138485c9a203");
    expectPin(1, "a7fda0b61e2047f0f1057d1f5f064c272fd5d490961c531f4df64b0dd354683a");
    expectPin(7, "ad621a23bd5c2474c1fe0909a8a38bb5fcccd382e855f97ef06d63a06b22dd7d");
    expectPin(42, "9e3acb89b9d56624b229a2a8f0811e3b21b2eeb6fea8d439b37e0fa92d9a38df");
    expectPin(100000, "3bb78535cc9555ff19fe3556aaa41c78a0a45c64d49ba2bc564507648a8e77a1");
    expectPin(123456, "8d969eef6ecad3c29a3a629280e686cf0c3f5d5a86aff3ca12020c923adc6c92");
    expectPin(999999, "937377f056160fc4b15e0b770c67136a5f03c15205b4d3bf918268fefa2c6d0a");
}

// The firmware side uses exactly this helper, and the RAK may only drop the CryptoCell code while pairing has a static PIN.
void test_firmware_uses_it(void)
{
    const std::string pc = repo_slurp("src/phone_commands.cpp");
    const size_t a = pc.find("static void hash_pin(");
    TEST_ASSERT_TRUE(a != std::string::npos);
    const std::string fn = pc.substr(a, pc.find("\n}\n", a) - a);
    TEST_ASSERT_TRUE(fn.find("\n    pinHashSha256(pin_code, out_hash);") != std::string::npos);
}

void test_no_cryptocell_needs_the_static_pin(void)
{
    if (repo_slurp("variants/wiscore_rak4631/platformio.ini").find("\n\t-include src/nrf52/no_cc310.h") == std::string::npos)
        return;
    const std::string ble = repo_slurp("src/nrf52/nrf52_ble.cpp");
    TEST_ASSERT_TRUE(ble.find("\n\tBluefruit.Security.setPIN(PAIRING_PIN);") != std::string::npos);
    TEST_ASSERT_TRUE(ble.find("setPairPasskeyCallback") == std::string::npos);
}

void setUp(void) {}
void tearDown(void) {}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_pin_vectors);
    RUN_TEST(test_firmware_uses_it);
    RUN_TEST(test_no_cryptocell_needs_the_static_pin);
    return UNITY_END();
}
