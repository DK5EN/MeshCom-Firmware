// GPS driver and BQ27220 battery functions shared by T-Deck Pro and T5 e-paper
// (src/ui_common/peri_gps.cpp, bq_battery.cpp). The task and the gauge are stubs.
// The driver state is static: the failed starts run before the first good one.
#include <unity.h>

#include <Arduino.h>
#include <TinyGPS++.h>

#include "ui_common/peri_gps.h"
#include "ui_common/bq_battery.h"
#include "ui_common/gps_protocol.h"
#include "t-deck-pro/bq27220.h"

TinyGPSPlus gps;
int iGPSDEBUG = 0;
static HardwareSerial gpsPort;

// ---- module detection
static bool recoveryOk = false;
static bool probeFinds = false;
static int recoveries = 0, probes = 0;
static std::string bauds;     // rate of each recovery
bool gps_protocol_GPS_Recovery(HardwareSerial &port) { recoveries++; bauds += std::to_string(port.baud) + " "; return recoveryOk; }
static bool probe(HardwareSerial &, int rx, int tx)
{
    TEST_ASSERT_EQUAL_INT(44, rx);
    TEST_ASSERT_EQUAL_INT(43, tx);
    probes++;
    return probeFinds;
}

// ---- board callbacks
static std::string fed;
static int readies = 0, createsAtReady = -1;
static void feed(char c, uint32_t) { fed += c; }
static void ready(HardwareSerial &) { readies++; createsAtReady = mc_tasks.creates; }

static const GpsBoard plain = {&gpsPort, 44, 43, 38400, nullptr, nullptr, nullptr};
static const GpsBoard full  = {&gpsPort, 44, 43, 38400, nullptr, ready, feed};

// ---- gauge
static bool found = false, gaugeAnswers = false;
static uint16_t gaugePercent = 0;
BQ27220 bq27220;
bool bqBatteryFound(void) { return found; }
bool BQ27220::getBatteryStatus(BQ27220BatteryStatus *s)
{
    if (!gaugeAnswers)
        return false;
    s->full = 0x0008;
    return true;
}
uint16_t BQ27220::getVoltage(void) { return 3900; }
int16_t BQ27220::getCurrent(void) { return -120; }
uint16_t BQ27220::getTemperature(void) { return 2980; }
uint16_t BQ27220::getFullChargeCapacity(void) { return 1400; }
uint16_t BQ27220::getDesignCapacity(void) { return 1500; }
uint16_t BQ27220::getRemainingCapacity(void) { return 700; }
uint16_t BQ27220::getStateOfCharge(void) { return gaugePercent; }
uint16_t BQ27220::getStateOfHealth(void) { return 93; }

void setUp(void)
{
    mc_tasks.suspends = mc_tasks.resumes = 0;
    mc_tasks.last = nullptr;
    Serial.clear();
    Serial.rx.clear();
    Serial.pos = 0;
    gpsPort.rx.clear();
    gpsPort.pos = 0;
    fed.clear();
    bauds.clear();
}
void tearDown(void) {}

static void runTaskRound(const char *bytes)
{
    gpsPort.rx = bytes;
    gpsPort.pos = 0;
    TEST_ASSERT_NOT_NULL(mc_tasks.fn);
    try { mc_tasks.fn(nullptr); }
    catch (const McTaskRound &) {}
}

static void assertNoTaskTouched(void)
{
    ui_gps_task_suspend();
    ui_gps_task_resume();
    gps_task_suspend();
    gps_task_resume();
    TEST_ASSERT_EQUAL_INT(0, mc_tasks.suspends);
    TEST_ASSERT_EQUAL_INT(0, mc_tasks.resumes);
}

static void test_failed_init_touches_no_task(void)
{
    recoveryOk = false;
    recoveries = 0;
    TEST_ASSERT_FALSE(gps_init(full));
    TEST_ASSERT_EQUAL_INT(2, recoveries);
    TEST_ASSERT_EQUAL_STRING("38400 9600 ", bauds.c_str());
    TEST_ASSERT_EQUAL_UINT32(38400, gpsPort.baud);
    TEST_ASSERT_EQUAL_INT(44, gpsPort.rxPin);
    TEST_ASSERT_EQUAL_INT(43, gpsPort.txPin);
    TEST_ASSERT_EQUAL_INT(0, mc_tasks.creates);
    TEST_ASSERT_EQUAL_INT(0, readies);
    TEST_ASSERT_TRUE(Serial.captured().find("gps.fail why=connect") != std::string::npos);
    assertNoTaskTouched();
}

static void test_failed_task_create_touches_no_task(void)
{
    recoveryOk = true;
    mc_tasks.create_fails = true;
    gps_init(plain);
    mc_tasks.create_fails = false;
    assertNoTaskTouched();
}

static void test_good_init_acts_on_the_task(void)
{
    recoveryOk = true;
    const int creates = mc_tasks.creates;
    TEST_ASSERT_TRUE(gps_init(full));
    TEST_ASSERT_EQUAL_INT(creates + 1, mc_tasks.creates);
    TEST_ASSERT_EQUAL_INT(1, readies);
    TEST_ASSERT_EQUAL_INT(creates, createsAtReady);  // board setup before the task
    TEST_ASSERT_EQUAL_INT(1, mc_tasks.suspends);     // created suspended
    TEST_ASSERT_EQUAL_UINT32(3072, mc_tasks.stack);
    TEST_ASSERT_EQUAL_UINT(configMAX_PRIORITIES - 1, mc_tasks.prio);
    TEST_ASSERT_EQUAL_PTR(&mc_task_object, mc_tasks.last);
    mc_tasks.last = nullptr;
    ui_gps_task_resume();
    TEST_ASSERT_EQUAL_INT(1, mc_tasks.resumes);
    TEST_ASSERT_EQUAL_PTR(&mc_task_object, mc_tasks.last);
    mc_tasks.last = nullptr;
    ui_gps_task_suspend();
    TEST_ASSERT_EQUAL_INT(2, mc_tasks.suspends);
    TEST_ASSERT_EQUAL_PTR(&mc_task_object, mc_tasks.last);
}

static void test_probe_then_the_ubx_path(void)
{
    recoveries = 0;
    probes = 0;
    const GpsBoard t5 = {&gpsPort, 44, 43, 38400, probe, nullptr, nullptr};
    probeFinds = true;
    TEST_ASSERT_TRUE(gps_init(t5));
    TEST_ASSERT_EQUAL_INT(1, probes);
    TEST_ASSERT_EQUAL_INT(0, recoveries);

    probeFinds = false;     // no L76K: a T5 with a u-blox module
    recoveryOk = true;
    TEST_ASSERT_TRUE(gps_init(t5));
    TEST_ASSERT_EQUAL_INT(2, probes);
    TEST_ASSERT_EQUAL_STRING("38400 ", bauds.c_str());
}

static void setAllValid(bool v)
{
    gps.location.valid = gps.date.valid = gps.time.valid = gps.satellites.valid = gps.speed.valid = v;
}

static void test_values_after_a_valid_fix_and_reset_after_an_invalid_one(void)
{
    recoveryOk = true;
    TEST_ASSERT_TRUE(gps_init(plain));
    setAllValid(true);
    gps.location.la = 48.25; gps.location.lo = 16.5; gps.altitude.v = 201.7;
    gps.date.y = 2026; gps.date.m = 12; gps.date.d = 24;
    gps.time.h = 13; gps.time.m = 14; gps.time.s = 15;
    gps.satellites.v = 9; gps.hdop.v = 120; gps.speed.v = 4.5;
    iGPSDEBUG = 1;
    runTaskRound("$x\n");
    iGPSDEBUG = 0;
    TEST_ASSERT_TRUE(Serial.captured().find("gps.fix pos=48.250000,16.500000 date=12/24/2026 utc=13:14:15 vsat=9 spd=4.50") != std::string::npos);

    double lat, lng, alt, speed;
    uint16_t year;
    uint8_t month, day, hour, minute, second, fix;
    uint32_t vsat;
    int hdop;
    gps_get_coord(&lat, &lng, &alt);
    ui_gps_get_data(&year, &month, &day);
    ui_gps_get_time(&hour, &minute, &second);
    gps_get_satellites(&vsat, &hdop);
    ui_gps_get_speed(&speed);
    gps_get_fix(&fix);
    TEST_ASSERT_TRUE(lat == 48.25 && lng == 16.5 && alt == 201.0);
    TEST_ASSERT_EQUAL_UINT16(2026, year);
    TEST_ASSERT_EQUAL_UINT8(12, month);
    TEST_ASSERT_EQUAL_UINT8(24, day);
    TEST_ASSERT_EQUAL_UINT8(13, hour);
    TEST_ASSERT_EQUAL_UINT8(14, minute);
    TEST_ASSERT_EQUAL_UINT8(15, second);
    TEST_ASSERT_EQUAL_UINT32(9, vsat);
    TEST_ASSERT_EQUAL_INT(120, hdop);
    TEST_ASSERT_TRUE(speed == 4.5);
    TEST_ASSERT_EQUAL_UINT8(1, fix);

    setAllValid(false);
    runTaskRound("$y\n");
    gps_get_satellites(&vsat, &hdop);
    ui_gps_get_speed(&speed);
    gps_get_fix(&fix);
    TEST_ASSERT_EQUAL_UINT32(0, vsat);
    TEST_ASSERT_EQUAL_INT(9999, hdop);
    TEST_ASSERT_TRUE(speed == 0.0);
    TEST_ASSERT_EQUAL_UINT8(0, fix);
    gps_get_coord(&lat, &lng, &alt);
    TEST_ASSERT_TRUE(lat == 48.25 && alt == 201.0);  // last position stays

    setAllValid(true);
    gps.altitude.v = -30;
    runTaskRound("$z\n");
    gps_get_coord(&lat, &lng, &alt);
    TEST_ASSERT_TRUE(alt == 0.0);
}

static void test_console_is_not_read_and_feed_only_when_set(void)
{
    recoveryOk = true;
    TEST_ASSERT_TRUE(gps_init(plain));
    Serial.rx = "--reboot\n";
    runTaskRound("abc");
    TEST_ASSERT_EQUAL_INT(0, Serial.reads);
    TEST_ASSERT_EQUAL_INT(3, (int)gpsPort.pos);
    TEST_ASSERT_TRUE(fed.empty());

    TEST_ASSERT_TRUE(gps_init(full));
    runTaskRound("def");
    TEST_ASSERT_EQUAL_STRING("def", fed.c_str());
}

static void test_battery_with_missing_chip(void)
{
    found = false;
    gaugeAnswers = false;
    TEST_ASSERT_FALSE(ui_battery_27220_is_vaild());
    TEST_ASSERT_EQUAL_UINT16(0, ui_battery_27220_get_status());
    TEST_ASSERT_FALSE(ui_battery_27220_get_input());
    TEST_ASSERT_FALSE(ui_battery_27220_get_charge_finish());
}

static void test_battery_values_and_level(void)
{
    found = true;
    gaugeAnswers = true;
    TEST_ASSERT_TRUE(ui_battery_27220_is_vaild());
    TEST_ASSERT_EQUAL_UINT16(0x0008, ui_battery_27220_get_status());
    TEST_ASSERT_EQUAL_UINT16(3900, ui_battery_27220_get_voltage());
    TEST_ASSERT_EQUAL_INT16(-120, ui_battery_27220_get_current());
    TEST_ASSERT_EQUAL_UINT16(2980, ui_battery_27220_get_temperature());
    TEST_ASSERT_EQUAL_UINT16(1400, ui_battery_27220_get_full_capacity());
    TEST_ASSERT_EQUAL_UINT16(1500, ui_battery_27220_get_design_capacity());
    TEST_ASSERT_EQUAL_UINT16(700, ui_battery_27220_get_remain_capacity());
    TEST_ASSERT_EQUAL_UINT16(93, ui_battery_27220_get_health());
    const struct { uint16_t percent; const char *level; } cases[] = {
        {0, "empty"}, {19, "empty"}, {20, "1"}, {40, "2"}, {65, "3"}, {90, "full"}};
    for (const auto &c : cases)
    {
        gaugePercent = c.percent;
        TEST_ASSERT_EQUAL_UINT16(c.percent, ui_battery_27220_get_percent());
        TEST_ASSERT_EQUAL_STRING(c.level, ui_battert_27220_get_percent_level());
    }
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_failed_init_touches_no_task);
    RUN_TEST(test_failed_task_create_touches_no_task);
    RUN_TEST(test_good_init_acts_on_the_task);
    RUN_TEST(test_probe_then_the_ubx_path);
    RUN_TEST(test_values_after_a_valid_fix_and_reset_after_an_invalid_one);
    RUN_TEST(test_console_is_not_read_and_feed_only_when_set);
    RUN_TEST(test_battery_with_missing_chip);
    RUN_TEST(test_battery_values_and_level);
    return UNITY_END();
}
