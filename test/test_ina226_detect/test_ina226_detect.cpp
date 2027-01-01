// INA226-ADDR-01: an INA226 module away from 0x40 (often 0x44) is found. The real src/ina226_functions.cpp and
// src/i2c_scanner.cpp run against the fake bus in Wire.h and the library stub test/support/sensor_stubs/INA226.h.

#include <unity.h>

#include <configuration.h>
#include <loop_functions_extern.h>
#include <meshcom_settings.h>

#include <INA226.h>
#include <Wire.h>

#include <i2c_scanner.h>
#include <ina226_functions.h>

#include <string>

s_meshcom_settings meshcom_settings;
bool bINA226ON = false, ina226_found = false;

static FakeChip chip(uint16_t cfg, uint16_t mfr, uint16_t die)
{
    return FakeChip{{{0x00, cfg}, {0xFE, mfr}, {0xFF, die}}};
}
static FakeChip ina226(uint16_t die = 0x2260) { return chip(0x4127, 0x5449, die); }
static FakeChip sht3x() { return FakeChip{}; }   // acknowledges its address, NACKs every register read

static bool was_read(uint8_t addr, uint8_t reg)
{
    for (const auto &r : fake_reads)
        if (r.first == addr && r.second == reg)
            return true;
    return false;
}

void setUp(void)
{
    fake_bus.clear();
    fake_reads.clear();
    fake_touched.clear();
    mc_test_ina_ack = fake_ack;
    mc_test_ina_reg = fake_read;
    mc_test_ina_setup_addr = 0;
    mc_test_ina_setups = 0;
    meshcom_settings.node_ina226off = 0;
    meshcom_settings.node_sset3 = 0;
    meshcom_settings.node_shunt = 0.002f;
    meshcom_settings.node_imax = 10.0f;
    bINA226ON = ina226_found = false;
}
void tearDown(void) {}

static void expect_on(uint8_t addr)
{
    TEST_ASSERT_TRUE(setupINA226());
    TEST_ASSERT_TRUE(bINA226ON);
    TEST_ASSERT_TRUE(ina226_found);
    TEST_ASSERT_EQUAL_HEX8(addr, ina226Address());
    TEST_ASSERT_EQUAL_HEX8(addr, mc_test_ina_setup_addr);
}

static void expect_off(void)
{
    TEST_ASSERT_FALSE(setupINA226());
    TEST_ASSERT_FALSE(bINA226ON);
    TEST_ASSERT_FALSE(ina226_found);
    TEST_ASSERT_EQUAL_HEX8(0, ina226Address());
    TEST_ASSERT_EQUAL_INT(0, mc_test_ina_setups);   // nothing written to a foreign chip
}

static void test_at_0x40(void) { fake_bus[0x40] = ina226(); expect_on(0x40); }
static void test_at_0x44(void)
{
    fake_bus[0x44] = ina226();
    Serial.clear();
    expect_on(0x44);
    TEST_ASSERT_TRUE(Serial.captured().find("wx.sensor chip=ina226 i2c=44 ") != std::string::npos);
}
static void test_at_0x4f(void) { fake_bus[0x4F] = ina226(); expect_on(0x4F); }
static void test_die_2261(void) { fake_bus[0x44] = ina226(0x2261); expect_on(0x44); }
static void test_sq52201(void) { fake_bus[0x44] = chip(0x4127, 0x190F, 0x0000); expect_on(0x44); }
static void test_0x40_wins(void) { fake_bus[0x40] = ina226(); fake_bus[0x44] = ina226(); expect_on(0x40); }
static void test_sht_at_0x40_ina_at_0x44(void)
{
    fake_bus[0x40] = sht3x();
    fake_bus[0x44] = ina226();
    expect_on(0x44);
    TEST_ASSERT_FALSE(was_read(0x40, 0xFE));   // SHT21 soft reset command
}

static void test_sht3x_at_0x44_refused(void) { fake_bus[0x44] = sht3x(); expect_off(); TEST_ASSERT_FALSE(was_read(0x44, 0xFE)); }
static void test_sht21_at_0x40_refused(void) { fake_bus[0x40] = sht3x(); expect_off(); TEST_ASSERT_FALSE(was_read(0x40, 0xFE)); }
static void test_sht21_answering_ff_refused(void)
{
    fake_bus[0x40] = chip(0xFFFF, 0xFFFF, 0xFFFF);
    expect_off();
    TEST_ASSERT_FALSE(was_read(0x40, 0xFE));
}
static void test_hdc1080_at_0x40_refused(void) { fake_bus[0x40] = chip(0x4127, 0x5449, 0x1050); expect_off(); }
static void test_ina260_refused(void) { fake_bus[0x40] = chip(0x6127, 0x5449, 0x2270); expect_off(); }
static void test_ina3221_refused(void) { fake_bus[0x41] = chip(0x4127, 0x5449, 0x3220); expect_off(); }
static void test_unknown_ids_at_0x40_accepted(void) { fake_bus[0x40] = chip(0x4527, 0x0000, 0x0000); expect_on(0x40); }
static void test_clone_without_id_registers_at_0x40(void) { fake_bus[0x40] = FakeChip{{{0x00, 0x4127}}}; expect_on(0x40); }
static void test_unknown_ids_power_on_config_at_0x44(void) { fake_bus[0x44] = chip(0x4127, 0x7FFF, 0x7FFF); expect_on(0x44); }
static void test_unknown_ids_our_config_at_0x44(void) { fake_bus[0x44] = chip(0x4FFF, 0x0000, 0x0000); expect_on(0x44); }
static void test_unknown_ids_other_value_at_0x48_refused(void)
{
    fake_bus[0x48] = chip(0x4B00, 0x4B00, 0x5000);   // a temperature sensor at 75 degC
    expect_off();
}
static void test_ads1115_refused(void) { fake_bus[0x48] = chip(0x4127, 0x8000, 0x7FFF); expect_off(); }   // a reading that looks like our config
static void test_unknown_ids_wrong_mode_refused(void) { fake_bus[0x49] = chip(0x4126, 0, 0); expect_off(); }
static void test_unknown_ids_wrong_shunt_time_refused(void) { fake_bus[0x49] = chip(0x4107, 0, 0); expect_off(); }
static void test_unknown_ids_wrong_bus_time_refused(void) { fake_bus[0x49] = chip(0x4027, 0, 0); expect_off(); }
static void test_none(void) { expect_off(); }

static void test_boot_auto_looks_at_0x40_only(void)
{
    fake_bus[0x44] = ina226();
    bootINA226();
    TEST_ASSERT_FALSE(bINA226ON);
    for (uint8_t a : fake_touched)
        TEST_ASSERT_EQUAL_HEX8(0x40, a);
}
static void test_boot_auto_takes_0x40(void)
{
    fake_bus[0x40] = ina226();
    bootINA226();
    TEST_ASSERT_TRUE(bINA226ON);
    TEST_ASSERT_EQUAL_HEX8(0x40, ina226Address());
}
static void test_boot_stored_on_searches(void)
{
    fake_bus[0x44] = ina226();
    meshcom_settings.node_sset3 = 0x0800;
    bootINA226();
    TEST_ASSERT_TRUE(bINA226ON);
    TEST_ASSERT_EQUAL_HEX8(0x44, ina226Address());
}
static void test_boot_off_survives(void)
{
    fake_bus[0x40] = ina226();
    meshcom_settings.node_ina226off = 1;
    meshcom_settings.node_sset3 = 0x0800;   // a leftover "on" must not win
    bootINA226();
    TEST_ASSERT_FALSE(bINA226ON);
    TEST_ASSERT_FALSE(ina226_found);
    TEST_ASSERT_EQUAL_HEX8(0, ina226Address());
    TEST_ASSERT_TRUE(fake_touched.empty());
}

static void expect_scan(const char *line)
{
    const std::string out = scanI2C().c_str();
    TEST_ASSERT_TRUE_MESSAGE(out.find(line) != std::string::npos, out.c_str());
}
static void test_scan_ina226_by_id(void) { fake_bus[0x44] = ina226(); expect_scan("[I2C-0]...0x44 INA226\n"); }
static void test_scan_sht_labels(void)
{
    fake_bus[0x40] = sht3x();
    fake_bus[0x44] = sht3x();
    fake_bus[0x45] = sht3x();
    fake_bus[0x48] = sht3x();
    expect_scan("[I2C-0]...0x40 INA226/SHT21/T-DECK\n");
    expect_scan("[I2C-0]...0x44 INA226/SHT3x/SHT4x\n");
    expect_scan("[I2C-0]...0x45 INA226/SHT3x/SHT4x\n");
    expect_scan("[I2C-0]...0x48 INA226/other\n");
    TEST_ASSERT_FALSE(was_read(0x40, 0xFE));
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_at_0x40);
    RUN_TEST(test_at_0x44);
    RUN_TEST(test_at_0x4f);
    RUN_TEST(test_die_2261);
    RUN_TEST(test_sq52201);
    RUN_TEST(test_0x40_wins);
    RUN_TEST(test_sht_at_0x40_ina_at_0x44);
    RUN_TEST(test_sht3x_at_0x44_refused);
    RUN_TEST(test_sht21_at_0x40_refused);
    RUN_TEST(test_sht21_answering_ff_refused);
    RUN_TEST(test_hdc1080_at_0x40_refused);
    RUN_TEST(test_ina260_refused);
    RUN_TEST(test_ina3221_refused);
    RUN_TEST(test_unknown_ids_at_0x40_accepted);
    RUN_TEST(test_clone_without_id_registers_at_0x40);
    RUN_TEST(test_unknown_ids_power_on_config_at_0x44);
    RUN_TEST(test_unknown_ids_our_config_at_0x44);
    RUN_TEST(test_unknown_ids_other_value_at_0x48_refused);
    RUN_TEST(test_ads1115_refused);
    RUN_TEST(test_unknown_ids_wrong_mode_refused);
    RUN_TEST(test_unknown_ids_wrong_shunt_time_refused);
    RUN_TEST(test_unknown_ids_wrong_bus_time_refused);
    RUN_TEST(test_none);
    RUN_TEST(test_boot_auto_looks_at_0x40_only);
    RUN_TEST(test_boot_auto_takes_0x40);
    RUN_TEST(test_boot_stored_on_searches);
    RUN_TEST(test_boot_off_survives);
    RUN_TEST(test_scan_ina226_by_id);
    RUN_TEST(test_scan_sht_labels);
    return UNITY_END();
}
