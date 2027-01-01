// APP-SENS-01 wave 1a: every sensor state combination through the real firmware code, written as the exact bytes
// the phone app receives (registers W, SE, S1 after the 244 byte fail-soft limit).
//
//   pio test -e native_app_sens                          compare with test/golden/app_sens/*
//   MC_APP_SENS_REGEN=1 pio test -e native_app_sens      rewrite the golden files (never edit them by hand)
//
// What is real: the sensor drivers (bmx280, bmp390, bme680, aht20, sht21, onewire DS18/DHT, mcu811, ina226, ltr390),
// src/sensor_refresh.cpp (the BMx/AHT20/SHT21 group, 1-Wire and UV read bodies), the register builders of
// src/ble_wx_json.h and src/ble_sens_json.h and bleJsonFrameFailSoft. The vendor libraries are stubs
// (test/support/sensor_stubs) that follow the vendor source in .pio/libdeps, including its failure behaviour.
//
// What is MODELLED (cannot be linked on the host) and therefore PINNED to the source text by test_model_pins, so a
// change in the real file fails the test instead of silently drifting from this copy:
//   - loopAction_bmp3 / loopAction_mcu811 / loopAction_ina226 (loop_actions_common.cpp) and their enabled() gates
//     (loop_actions_<platform>.cpp, loop_scheduler.cpp): they only copy a driver getter into meshcom_settings
//   - the LPS33 read of the RAK4631 (getPRESSURE in nrf52_main.cpp), the Adafruit LPS2X library is not stubbed
//   - the wind tick of esp32_main.cpp (windBegin/windTakePulses need the ESP-IDF GPIO driver)
//   - the order of the main loops and the boot-time setup calls (esp32_main.cpp, nrf52_main.cpp)
//   - the call site that fills the register builders from the firmware globals (src/commands/, --wx and
//     --seset): unlinkable command code, the keys and their order are in the real builders
//
// One scenario = a board, one state per sensor. The firmware boots (the real setup calls), then two rounds of the
// loop bodies run in the order of the main loop; for state "failed" round 1 delivers valid values and round 2 fails.
// Constants fixed for reproducibility: station altitude 0 m (QNH == QFE exactly, no libm powf in the golden bytes),
// the pins OWPIN / USERPIN of the reference boards, INA226 R 0.002 Ohm / 20 A.

#include <unity.h>

#include "../support/repo_file.h"
#include "../support/command_source.h"

#include <configuration.h>
#include <loop_functions_extern.h>
#include <meshcom_settings.h>

#include <Adafruit_AHTX0.h>
#include <Adafruit_BME680.h>
#include <Adafruit_BMP3XX.h>
#include <Adafruit_CCS811.h>
#include <BMx280MI.h>
#include <DHT_U.h>
#include <INA226.h>
#include <OneWire.h>
#include <SHTSensor.h>
#include <Wire.h>

#include <aht20.h>
#include <alt_qnh.h>
#include <bme680.h>
#include <bmp390.h>
#include <bmx280.h>
#include <ina226_functions.h>
#include <ltr390.h>
#include <mcu811.h>
#include <onewire_functions.h>
#include <sht21.h>
#include <wx_avg.h>

#include <ArduinoJson.h>
#include <ble_json_frame.h>
#include <ble_sens_json.h>
#include <ble_wx_json.h>
#include <sens_valid.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <map>
#include <set>
#include <string>
#include <vector>

// ---------------------------------------------------------------------------------------------------------------
// the read bodies of sensor_refresh.cpp are hidden from sensor_refresh.h on the host (#ifndef NATIVE_BUILD)
unsigned long sensorReadOneWire(void);
bool sensorBmxGroupPresent(void);
unsigned long sensorReadBmxGroup(void);
void sensorReadUv(bool keep_on_miss);
extern unsigned long uvTimeWait;

// globals the firmware owns in files this env does not compile
s_meshcom_settings meshcom_settings;
bool bAHT20ON = false, aht20_found = false, bSHT21ON = false, sht21_found = false;
bool bBMPON = false, bBMEON = false, bBMP3ON = false, bBME680ON = false, bMCU811ON = false, bINA226ON = false;
bool bmx_found = false, bmx_is_bme = false, bmp3_found = false, bme680_found = false, mcu811_found = false, ina226_found = false;
int bmx_start = 0;
bool bWXDEBUG = false, bDisplayCont = false, bONEWIRE = false, one_found = false, dht_found = false;
int one_start = 0;
bool node_temp_ok = false, node_temp2_ok = false;
bool bUVON = false, bWINDON = false, ltr390_found = false, bSOFTSERON = false, bLPS33 = false;
wx_mean_t wx_uv_mean, wx_wind_mean;
wx_gust_t wx_wind_gust;
uint32_t wx_uv_raw = 0;
float wx_uv_last = 0.0f;
PosUvState wx_uv_state;
float wx_wind_last_kmh = 0.0f;

static int g_station_alt = 0;   // m; 0 keeps QNH == QFE exactly (see the header)
int nodeAltNow(void) { return g_station_alt; }
void baroBaseEnsure(void) {}    // no base altitude in this set: ALT stays 0

// ---------------------------------------------------------------------------------------------------------------
// scenario model

enum Board { B_ESP32, B_NRF52 };
static const char *BOARD_NAME[] = {"esp32", "nrf52"};

enum St { ST_ABSENT, ST_OFF, ST_VALID, ST_ZERO, ST_FAILED, ST_MISSING, ST_NAN, ST_N };
static const char *ST_NAME[] = {"absent", "off", "valid", "zero", "failed", "missing", "nan"};

enum Sn { SN_BMP280, SN_BME280, SN_BME680, SN_BMP390, SN_AHT20, SN_SHT21, SN_LPS33, SN_DS18, SN_DHT, SN_INA226, SN_CCS811, SN_LTR390, SN_WIND, SN_N };
static const char *SN_NAME[] = {"bmp280", "bme280", "bme680", "bmp390", "aht20", "sht21", "lps33", "ds18", "dht", "ina226", "ccs811", "ltr390", "wind"};

struct Scn
{
    Board b = B_ESP32;
    St st[SN_N] = {};
    std::string kind;
    std::string id;
};

static bool on_board(Board b, Sn s)
{
    if (s == SN_LPS33) return b == B_NRF52;          // RAK4631 only
    if (s == SN_SHT21) return b == B_ESP32;          // RAK4631: ENABLE_SHT21_DISABLED, and the nRF52 loop never reads it
    if (s == SN_LTR390 || s == SN_WIND) return b == B_ESP32;   // ENABLE_LTR390 / ENABLE_WIND: ESP32 only
    return true;
}
static bool is_chip(Sn s) { return s == SN_BMP280 || s == SN_BME280 || s == SN_BME680; }   // share the I2C address, one at a time
static bool is_ow(Sn s) { return s == SN_DS18 || s == SN_DHT; }                            // one sensor on the 1-Wire pin
static bool st_on(St s) { return s != ST_ABSENT && s != ST_OFF; }                           // switch on
static bool st_found(St s) { return s == ST_VALID || s == ST_ZERO || s == ST_FAILED || s == ST_NAN; }   // chip answers at boot

static bool permitted(const Scn &s)
{
    int chips = 0, ows = 0;
    for (int i = 0; i < SN_N; i++)
    {
        if (s.st[i] == ST_ABSENT) continue;
        if (!on_board(s.b, (Sn)i)) return false;
        chips += is_chip((Sn)i);
        ows += is_ow((Sn)i);
    }
    return chips <= 1 && ows <= 1;
}

// physical input of a sensor in state valid (the stub gets exactly these numbers; values are exact in binary)
struct Ph { double t, h, p, g; };
static Ph phys_valid(Sn s)
{
    switch (s)
    {
    case SN_BMP280: return {21.25, 0, 1002.5, 0};
    case SN_BME280: return {22.5, 41.5, 1003.5, 0};
    case SN_BME680: return {23.5, 42.5, 1004.5, 123.5};
    case SN_BMP390: return {24.5, 0, 1005.5, 0};
    case SN_AHT20: return {25.5, 43.5, 0, 0};
    case SN_SHT21: return {26.5, 44.5, 0, 0};
    case SN_LPS33: return {27.5, 0, 1006.5, 0};
    case SN_DS18: return {28.5, 0, 0, 0};
    case SN_DHT: return {29.25, 45.5, 0, 0};
    default: return {0, 0, 0, 0};
    }
}
static const double INA_V = 12.5, INA_MV = 3.25, INA_MA = 1625.0, INA_MW = 20312.5, CCS_PPM = 450, UV_VALID = 5.0, WIND_VALID = 24.0;

// ---------------------------------------------------------------------------------------------------------------
// the quantities of the golden truth, in this order

enum Q { Q_TEMP, Q_TOUT, Q_HUM, Q_PRESS, Q_QNH, Q_ALT, Q_GAS, Q_CO2, Q_VBUS, Q_VSHUNT, Q_CURRENT, Q_POWER, Q_UV, Q_WIND, Q_GUST, Q_N };
struct QInfo { const char *name, *key, *unit; };
static const QInfo QS[Q_N] = {
    {"temp", "TEMP", "C"},      {"tout", "TOUT", "C"},    {"hum", "HUM", "%"},        {"press", "PRES", "hPa"},
    {"qnh", "QNH", "hPa"},      {"alt_press", "ALT", "m"}, {"gas", "GAS", "kOhm"},    {"co2", "CO2", "ppm"},
    {"vbus", "VBUS", "V"},      {"vshunt", "VSHUNT", "mV"}, {"current", "VAMP", "mA"}, {"power", "VPOW", "mW"},
    {"uv", "UVI", "UVI"},       {"wind", "WSPD", "km/h"}, {"gust", "WGST", "km/h"}};

struct Truth
{
    bool has = false, ok = false;
    double v = 0;
    Sn src = SN_N;   // the sensor the firmware's precedence rule picks (not written to the file)
};

// A sensor is "active" when the firmware really finds it after a boot.
static bool active(const Scn &s, Sn x)
{
    return st_found(s.st[x]) && on_board(s.b, x);
}

// Writers of a field in the order the loop bodies run (scheduler, LPS33, 1-Wire, UV, wind, BMx group, BME680) and the
// firmware's gate for each writer. The preferred sensor is the LAST active writer: it overwrites the others.
static std::vector<Sn> writers(const Scn &s, Q q)
{
    std::vector<Sn> w;
    auto add = [&](Sn x) { if (s.st[x] != ST_ABSENT && on_board(s.b, x)) w.push_back(x); };
    switch (q)
    {
    case Q_TEMP:   // loopAction_bmp3 (!aht20_found), LPS33, DHT, BMx (!aht20_found && !bmp3_found), AHT20, BME680
        add(SN_BMP390); add(SN_LPS33); add(SN_DHT); add(SN_BMP280); add(SN_BME280); add(SN_AHT20); add(SN_BME680);
        break;
    case Q_HUM:    // DHT, BME280 (BMP280 writes 0, see findings), AHT20, SHT21 (ESP32 only), BME680
        add(SN_DHT); add(SN_BME280); add(SN_AHT20); if (s.b == B_ESP32) add(SN_SHT21); add(SN_BME680);
        break;
    case Q_PRESS: case Q_QNH: case Q_ALT:   // BMP390, LPS33, BMx (!bmp3_found), BME680
        add(SN_BMP390); add(SN_LPS33); add(SN_BMP280); add(SN_BME280); add(SN_BME680);
        break;
    case Q_TOUT:   // DS18, SHT21 (ESP32 only)
        add(SN_DS18); if (s.b == B_ESP32) add(SN_SHT21);
        break;
    case Q_GAS: add(SN_BME680); break;
    case Q_CO2: add(SN_CCS811); break;
    case Q_VBUS: case Q_VSHUNT: case Q_CURRENT: case Q_POWER: add(SN_INA226); break;
    case Q_UV: add(SN_LTR390); break;
    case Q_WIND: case Q_GUST: add(SN_WIND); break;
    default: break;
    }
    return w;
}

static bool writer_gate(const Scn &s, Q q, Sn x)
{
    if (!active(s, x) && !(x == SN_LPS33 && st_on(s.st[x]))) return false;
    switch (q)
    {
    case Q_TEMP:
        if (x == SN_BMP390) return !active(s, SN_AHT20);
        if (x == SN_BMP280 || x == SN_BME280) return !active(s, SN_AHT20) && !active(s, SN_BMP390);
        return true;
    case Q_HUM:
        if (x == SN_BME280) return !active(s, SN_AHT20);
        return true;
    case Q_PRESS: case Q_QNH: case Q_ALT:
        if (x == SN_BMP280 || x == SN_BME280) return !active(s, SN_BMP390);
        return true;
    default: return true;
    }
}

static double phys_for(Sn x, St st, Q q)
{
    if (st == ST_ZERO) return 0.0;
    const Ph p = phys_valid(x);
    switch (q)
    {
    case Q_TEMP: case Q_TOUT: return p.t;
    case Q_HUM: return p.h;
    case Q_PRESS: case Q_QNH: return p.p;   // g_station_alt == 0: QNH == QFE
    case Q_GAS: return p.g;
    case Q_CO2: return CCS_PPM;
    case Q_VBUS: return INA_V;
    case Q_VSHUNT: return INA_MV;
    case Q_CURRENT: return INA_MA;
    case Q_POWER: return INA_MW;
    case Q_UV: return UV_VALID;
    case Q_WIND: case Q_GUST: return WIND_VALID;
    default: return 0.0;
    }
}

// What the firmware makes of a state at boot: bootINA226() keeps a stored `--ina226 off` (INA226-01) and switches a
// missing INA226 off.
static Scn effective(const Scn &s)
{
    Scn e = s;
    if (e.st[SN_INA226] == ST_MISSING) e.st[SN_INA226] = ST_OFF;
    return e;
}

// Truth from the stub's physical input and the firmware's precedence rule, never from the JSON.
static void compute_truth(const Scn &s0, Truth (&t)[Q_N])
{
    const Scn s = effective(s0);
    for (int qi = 0; qi < Q_N; qi++)
    {
        const Q q = (Q)qi;
        t[qi] = Truth();
        const std::vector<Sn> w = writers(s, q);
        if (w.empty()) continue;
        t[qi].has = true;
        // The value the display holds is the one of the last writer that DELIVERED: a writer that fails (or whose chip is
        // missing) does not overwrite, so the working sensor's value stays (APP-SENS-01: the truth used to name the
        // last active writer, failed or not). An LPS33 reading exactly 0 hPa is the library's "chip not there".
        Sn pick = SN_N, last_active = SN_N;
        for (Sn x : w)
            if (writer_gate(s, q, x))
            {
                last_active = x;
                const St sx = s.st[x];
                // a pressure of exactly 0 (PRES, QNH) is no reading on any sensor
                if (sx == ST_VALID || (sx == ST_ZERO && x != SN_LPS33 && q != Q_PRESS && q != Q_QNH)) pick = x;
            }
        if (pick == SN_N) pick = last_active;
        if (q == Q_ALT)   // no base altitude is set in this set: the barometric altitude is "not known" for every sensor
        {
            t[qi].ok = false;
            t[qi].src = pick;
            continue;
        }
        if (pick == SN_N) continue;   // nobody writes: ok = false
        t[qi].src = pick;
        const St st = s.st[pick];
        if (st == ST_VALID || (st == ST_ZERO && pick != SN_LPS33 && q != Q_PRESS && q != Q_QNH))
        {
            t[qi].ok = true;
            t[qi].v = phys_for(pick, st, q);
        }
        // failed / nan / lps33 missing: ok = false, v unknown
    }
}

// ---------------------------------------------------------------------------------------------------------------
// the firmware side

static Board g_board = B_ESP32;

// The fake clock (ms). One scenario: boot, round 1 (valid reads), 200 s later round 2 (the state itself), then the
// registers are built. 200 s is past SENS_VALID_MS (180 s): a sensor that read in round 1 only is stale by then.
static const unsigned long T_BOOT = 100000, T_ROUND1 = 110000, T_ROUND2 = 310000;
static bool g_nostamp = false;   // MC_APP_SENS_NOSTAMP=1: forget every stamp after each round (the state without the stamps)

// --- modelled loop actions (pinned): copy a driver getter into the settings; the real file bodies are quoted in the pins
bool loopEnabled_bmp3(void) { return bBMP3ON && bmp3_found; }
void loopAction_bmp3(void)
{
    if (loopBMP390())
    {
        const uint32_t now = (uint32_t)millis();
        const bool press_good = isfinite(getPress3()) && getPress3() > 0.0;
        if (sensMayWrite(SENSQ_PRES, press_good, now))
        {
            meshcom_settings.node_press = getPress3();
            if (press_good)
                sensStamp(SENSQ_PRES, now);
        }
        if (!aht20_found)
        {
            const bool temp_good = isfinite(getTemp3());
            if (sensMayWrite(SENSQ_TEMP, temp_good, now))
            {
                meshcom_settings.node_temp = getTemp3();
                node_temp_ok = temp_good;
                if (temp_good)
                    sensStamp(SENSQ_TEMP, now);
            }
        }
        const float qnh_bmp3 = qnhFromQfe((float)getPress3(), (float)getTemp3(), nodeAltNow());
        if (sensMayWrite(SENSQ_QNH, press_good && isfinite(qnh_bmp3), now))
        {
            meshcom_settings.node_press_asl = isfinite(qnh_bmp3) ? qnh_bmp3 : 0.0f;
            if (press_good && isfinite(qnh_bmp3))
                sensStamp(SENSQ_QNH, now);
        }
        baroBaseEnsure();
        const int alt_bmp3 = getPressALT3();
        if (sensMayWrite(SENSQ_ALT, press_good && alt_bmp3 != 0, now))
        {
            meshcom_settings.node_press_alt = alt_bmp3;
            if (press_good && alt_bmp3 != 0)
                sensStamp(SENSQ_ALT, now);
        }
    }
    else if (bBMP3ON && bmp3_found)
    {
        sensDropStale((uint16_t)(SENS_BIT(SENSQ_PRES) | SENS_BIT(SENSQ_QNH) | SENS_BIT(SENSQ_ALT) |
                                 (aht20_found ? 0u : SENS_BIT(SENSQ_TEMP))), (uint32_t)millis());
    }
}
bool loopEnabled_ina226(void) { return g_board == B_ESP32 ? (bINA226ON && ina226_found) : bINA226ON; }
void loopAction_ina226(void)
{
    if (loopINA226())
    {
        const uint32_t now = (uint32_t)millis();
        const bool ina_good = ina226ReadOk();
        if (sensMayWrite(SENSQ_INA, ina_good, now))
        {
            meshcom_settings.node_vbus = getvBUS();
            meshcom_settings.node_vshunt = getvSHUNT();
            meshcom_settings.node_vcurrent = getvCURRENT();
            meshcom_settings.node_vpower = getvPOWER();
            if (ina_good)
                sensStamp(SENSQ_INA, now);
        }
    }
}
static bool model_mcu811_enabled(void) { return bMCU811ON && mcu811_found; }
static void model_mcu811_action(void)
{
    if (loopMCU811())
    {
        meshcom_settings.node_co2 = geteCO2();
        if (isfinite(geteCO2()))
            sensStamp(SENSQ_CO2, (uint32_t)millis());
    }
}

// --- modelled LPS33 read of the RAK4631 (getPRESSURE in nrf52_main.cpp); the library returns true and leaves the
// last register content when the bus fails (vendor source), a chip that is not there reads 0
static bool g_lps_fail = false, g_lps_missing = false;
static double g_lps_t = 0, g_lps_p = 0, g_lps_last_t = 0, g_lps_last_p = 0;
static int g_lps_reads = 0;
static float g_lps_seen_p = 0, g_lps_seen_t = 0;   // the static copies of getPRESSURE (nrf52_main.cpp)
static void model_getPRESSURE(void)
{
    double t = g_lps_t, p = g_lps_p;
    if (g_lps_missing) { t = 0; p = 0; }
    else if (g_lps_fail) { t = g_lps_last_t; p = g_lps_last_p; }
    else
    {
        if (p > 0) p += (g_lps_reads++ & 1) ? 0.015625 : 0.0;   // a real sensor never repeats the same pressure to the last digit
        g_lps_last_t = t; g_lps_last_p = p;
    }
    if (bLPS33)
    {
        const float pp = (float)p, tt = (float)t;
        const uint32_t now = (uint32_t)millis();
        const bool lps_fresh = isfinite(pp) && pp > 0.0f && (pp != g_lps_seen_p || tt != g_lps_seen_t);
        g_lps_seen_p = pp;
        g_lps_seen_t = tt;
        const bool temp_good = lps_fresh && isfinite(tt);
        if (sensMayWrite(SENSQ_PRES, lps_fresh, now))
        {
            meshcom_settings.node_press = lps_fresh ? pp : 0.0f;
            if (lps_fresh)
                sensStamp(SENSQ_PRES, now);
        }
        if (sensMayWrite(SENSQ_TEMP, temp_good, now))
        {
            meshcom_settings.node_temp = tt + meshcom_settings.node_tempi_off;
            node_temp_ok = temp_good;
            if (temp_good)
                sensStamp(SENSQ_TEMP, now);
        }
        {
            const float qnh_lps = qnhFromQfe(pp, tt + meshcom_settings.node_tempi_off, nodeAltNow());
            const bool qnh_good = lps_fresh && isfinite(qnh_lps);
            if (sensMayWrite(SENSQ_QNH, qnh_good, now))
            {
                meshcom_settings.node_press_asl = qnh_good ? qnh_lps : 0.0f;
                if (qnh_good)
                    sensStamp(SENSQ_QNH, now);
            }
        }
    }
    else
    {
        meshcom_settings.node_press = 0;
        meshcom_settings.node_press_asl = 0.0f;
        meshcom_settings.node_temp = 0;
        node_temp_ok = false;
    }
}

// --- modelled wind tick of esp32_main.cpp (pinned)
static int g_wind_pin = 0;
static bool g_wind_active = false, g_wind_nan = false;
static uint32_t g_wind_pulses = 0;
static void model_wind_tick(void)
{
    if (bWINDON && g_wind_active)
    {
        for (int sec = 0; sec < 3; sec++)   // three 1 s samples: the gust needs three
        {
            const float seconds = 1.0f;
            const uint32_t pulses = g_wind_pulses;
            const float kmh = windKmh(pulses, seconds, g_wind_nan ? NAN : WIND_CAL_DEFAULT);
            wx_wind_last_kmh = kmh;
            wxMeanAdd(&wx_wind_mean, kmh);
            if (isfinite(kmh)) sensStamp(SENSQ_WIND, (uint32_t)millis());
            wxGustAdd(&wx_wind_gust, kmh);
        }
    }
}

static void stubs_default(void)
{
    memset(mc_test_i2c_ack, 0, sizeof(mc_test_i2c_ack));
    mc_test_ltr_ready = true; mc_test_ltr_raw = 0;
    mc_test_aht_temp = mc_test_aht_hum = 0; mc_test_aht_ok = true; mc_test_aht_present = false;
    mc_test_sht_temp = mc_test_sht_hum = 0; mc_test_sht_ok = true; mc_test_sht_present = false;
    mc_test_bmx_present = false; mc_test_bmx_is_bme = false; mc_test_bmx_measure_ok = true; mc_test_bmx_has_value = true;
    mc_test_bmx_by_id = false; memset(mc_test_i2c_id, 0, sizeof(mc_test_i2c_id)); memset(mc_test_i2c_writes, 0, sizeof(mc_test_i2c_writes));
    mc_test_bmx_temp = mc_test_bmx_press_pa = mc_test_bmx_hum = 0;
    mc_test_bmp3_present = false; mc_test_bmp3_ok = true; mc_test_bmp3_temp = mc_test_bmp3_press_pa = 0;
    mc_test_bme680_present = false; mc_test_bme680_ok = true;
    mc_test_bme680_temp = mc_test_bme680_hum = mc_test_bme680_press_pa = mc_test_bme680_gas_ohm = 0;
    mc_test_ccs_present = false; mc_test_ccs_available = true; mc_test_ccs_error = 0; mc_test_ccs_eco2 = mc_test_ccs_tvoc = 0;
    mc_test_ina_present = false; mc_test_ina_ok = true;
    mc_test_ina_bus_v = mc_test_ina_shunt_mv = mc_test_ina_current_ma = mc_test_ina_power_mw = 0;
    mc_test_ow_present = false; mc_test_ow_crc_ok = true; mc_test_ow_temp = 0;
    mc_test_dht_temp = mc_test_dht_hum = NAN;   // no DHT on the pin: the library reports NaN
    g_lps_fail = g_lps_missing = false; g_lps_t = g_lps_p = 0;   // g_lps_last_* survive the two phases (the stale register content)
    g_wind_active = g_wind_nan = false; g_wind_pulses = 0;
}

// Plant the stub inputs of one phase (1 = the valid read of a later failing sensor, 2 = the state itself).
static void stubs_apply(const Scn &s, int phase)
{
    stubs_default();
    auto present = [&](Sn x) { return s.st[x] != ST_ABSENT && s.st[x] != ST_MISSING; };
    auto fail_now = [&](Sn x) { return s.st[x] == ST_FAILED && phase == 2; };
    auto vals = [&](Sn x, double &t, double &h, double &p, double &g) {
        const St st = s.st[x];
        const Ph v = phys_valid(x);
        t = v.t; h = v.h; p = v.p; g = v.g;
        if (st == ST_ZERO) t = h = p = g = 0;
        if (st == ST_NAN) t = h = p = g = NAN;
    };
    double t, h, p, g;

    for (Sn x : {SN_BMP280, SN_BME280})
        if (present(x))
        {
            vals(x, t, h, p, g);
            mc_test_bmx_present = true;
            mc_test_bmx_is_bme = (x == SN_BME280);
            mc_test_bmx_temp = (float)t; mc_test_bmx_press_pa = (float)(p * 100.0); mc_test_bmx_hum = (float)h;
            const uint8_t addr = (x == SN_BMP280) ? 0x77 : 0x76;   // I2C_ADDRESS_BMP / I2C_ADDRESS_BME
            mc_test_i2c_ack[addr] = !fail_now(x);
        }
    if (present(SN_BME680))
    {
        vals(SN_BME680, t, h, p, g);
        mc_test_bme680_present = true;
        mc_test_bme680_ok = !fail_now(SN_BME680);
        mc_test_bme680_temp = (float)t; mc_test_bme680_hum = (float)h; mc_test_bme680_press_pa = (float)(p * 100.0);
        mc_test_bme680_gas_ohm = (float)(g * 1000.0);
        mc_test_i2c_ack[0x76] = true;   // setupBME680 probes 0x76 and 0x77: exactly one answers
    }
    if (present(SN_BMP390))
    {
        vals(SN_BMP390, t, h, p, g);
        mc_test_bmp3_present = true; mc_test_bmp3_ok = !fail_now(SN_BMP390);
        mc_test_bmp3_temp = t; mc_test_bmp3_press_pa = p * 100.0;
    }
    if (present(SN_AHT20))
    {
        vals(SN_AHT20, t, h, p, g);
        mc_test_aht_present = true; mc_test_aht_ok = !fail_now(SN_AHT20);
        mc_test_aht_temp = (float)t; mc_test_aht_hum = (float)h;
    }
    if (present(SN_SHT21))
    {
        vals(SN_SHT21, t, h, p, g);
        mc_test_sht_present = true; mc_test_sht_ok = !fail_now(SN_SHT21);
        mc_test_sht_temp = (float)t; mc_test_sht_hum = (float)h;
    }
    if (present(SN_LPS33))
    {
        vals(SN_LPS33, t, h, p, g);
        g_lps_t = t; g_lps_p = p; g_lps_fail = fail_now(SN_LPS33);
    }
    else if (s.st[SN_LPS33] == ST_MISSING)
        g_lps_missing = true;
    if (present(SN_DS18))
    {
        mc_test_ow_present = true;
        mc_test_ow_temp = (s.st[SN_DS18] == ST_ZERO) ? 0.0f : (s.st[SN_DS18] == ST_NAN) ? 85.0f : (float)phys_valid(SN_DS18).t;   // 85.0 = the power-on value of a DS18B20 that never converted
        mc_test_ow_crc_ok = !fail_now(SN_DS18);
    }
    if (present(SN_DHT))
    {
        if (s.st[SN_DHT] == ST_VALID) { mc_test_dht_temp = (float)phys_valid(SN_DHT).t; mc_test_dht_hum = (float)phys_valid(SN_DHT).h; }
        else if (s.st[SN_DHT] == ST_ZERO) { mc_test_dht_temp = 0; mc_test_dht_hum = 0; }
        else if (s.st[SN_DHT] == ST_NAN) { mc_test_dht_temp = 125.0f; mc_test_dht_hum = 110.0f; }   // delivered, but outside the sensor's range
        else if (s.st[SN_DHT] == ST_FAILED) { mc_test_dht_temp = phase == 2 ? NAN : (float)phys_valid(SN_DHT).t; mc_test_dht_hum = phase == 2 ? NAN : (float)phys_valid(SN_DHT).h; }
        else if (s.st[SN_DHT] == ST_OFF) { mc_test_dht_temp = (float)phys_valid(SN_DHT).t; mc_test_dht_hum = (float)phys_valid(SN_DHT).h; }
    }
    if (present(SN_INA226))
    {
        mc_test_ina_present = true; mc_test_ina_ok = !fail_now(SN_INA226);
        if (s.st[SN_INA226] == ST_ZERO) { /* all zero */ }
        else if (s.st[SN_INA226] == ST_NAN)   // saturated registers
        { mc_test_ina_bus_v = 40.96f; mc_test_ina_shunt_mv = 81.92f; mc_test_ina_current_ma = 19999.4f; mc_test_ina_power_mw = 999939.0f; }
        else
        { mc_test_ina_bus_v = (float)INA_V; mc_test_ina_shunt_mv = (float)INA_MV; mc_test_ina_current_ma = (float)INA_MA; mc_test_ina_power_mw = (float)INA_MW; }
    }
    if (present(SN_CCS811))
    {
        mc_test_ccs_present = true; mc_test_ccs_available = !fail_now(SN_CCS811);
        mc_test_ccs_eco2 = (s.st[SN_CCS811] == ST_ZERO) ? 0 : (s.st[SN_CCS811] == ST_NAN) ? 8192 : (uint16_t)CCS_PPM;
        mc_test_ccs_error = (s.st[SN_CCS811] == ST_NAN) ? 1 : 0;   // the chip flags an error and keeps its saturated eCO2
    }
    if (present(SN_LTR390))
    {
        mc_test_i2c_ack[0x53] = true;
        mc_test_ltr_ready = !fail_now(SN_LTR390);
        mc_test_ltr_raw = (s.st[SN_LTR390] == ST_ZERO) ? 0 : (s.st[SN_LTR390] == ST_NAN) ? 0xFFFFF : (uint32_t)(UV_VALID * 2300.0);
    }
    if (s.st[SN_WIND] != ST_ABSENT && s.st[SN_WIND] != ST_MISSING)
    {
        g_wind_active = !fail_now(SN_WIND);   // the pin is released: no sample, the window keeps its old mean
        g_wind_pulses = (s.st[SN_WIND] == ST_ZERO) ? 0 : (uint32_t)(WIND_VALID / WIND_CAL_DEFAULT + 0.5);
        g_wind_nan = (s.st[SN_WIND] == ST_NAN);
    }
}

static void fw_reset(Board b)
{
    g_board = b;
    meshcom_settings = s_meshcom_settings();
    meshcom_settings.node_owgpio = (b == B_ESP32) ? 36 : 17;   // settings default / WB_IO1
    meshcom_settings.node_shunt = 0.002f;
    meshcom_settings.node_imax = 20.0f;
    meshcom_settings.node_isamp = 7;
    meshcom_settings.node_dht_type = 22;
    bAHT20ON = aht20_found = bSHT21ON = sht21_found = false;
    bBMPON = bBMEON = bBMP3ON = bBME680ON = bMCU811ON = bINA226ON = false;
    bmx_found = bmx_is_bme = bmp3_found = bme680_found = mcu811_found = ina226_found = false;
    bmx_start = 0; one_start = 0;
    bWXDEBUG = bDisplayCont = bONEWIRE = one_found = dht_found = false;
    node_temp_ok = node_temp2_ok = false;
    bUVON = bWINDON = ltr390_found = bSOFTSERON = bLPS33 = false;
    g_wind_pin = 0;
    g_lps_last_t = g_lps_last_p = 0;
    g_lps_reads = 0; g_lps_seen_p = g_lps_seen_t = 0;
    sensStampsClear();
    mc_test_set_millis(T_BOOT);
    wxMeanReset(&wx_uv_mean); wxMeanReset(&wx_wind_mean); wxGustReset(&wx_wind_gust);
    wx_uv_raw = 0; wx_uv_last = 0; wx_wind_last_kmh = 0;
    posUvInvalidate(&wx_uv_state);
    ltr390End();
    uvTimeWait = 0;
    Serial.clear();
}

// Boot: the setup calls in the order of the main (esp32_main.cpp 2332-2415, nrf52_main.cpp 1010-1245). The nRF52 main
// has no setupSHT21 (pinned): the RAK4631 build has no SHT21.
static void fw_boot(const Scn &s)
{
    const bool esp = (s.b == B_ESP32);
    auto on = [&](Sn x) { return st_on(s.st[x]); };
    bBMPON = on(SN_BMP280); bBMEON = on(SN_BME280); bBME680ON = on(SN_BME680);
    bBMP3ON = on(SN_BMP390); bAHT20ON = on(SN_AHT20); bSHT21ON = on(SN_SHT21);
    bMCU811ON = on(SN_CCS811); bLPS33 = on(SN_LPS33);
    bONEWIRE = on(SN_DS18) || on(SN_DHT);
    meshcom_settings.node_ina226off = (s.st[SN_INA226] == ST_OFF);
    if (esp) { bUVON = on(SN_LTR390); bWINDON = on(SN_WIND); }
    if (esp && on(SN_WIND)) g_wind_pin = 4;   // node_wind_pin exists only with ESP32 in the settings struct

    if (!esp && bONEWIRE) { init_onewire_ds18(); init_onewire_dht(); }   // nrf52_main.cpp:1014 comes before the I2C sensors
    setupBMX280(true);
    setupBMP390(true);
    setupAHT20(true);
    if (esp) { if (bUVON) ltr390_found = ltr390Begin(); }
    if (esp) setupSHT21(true);
    setupMCU811();
    setupBME680();
    bootINA226();
    if (esp && bONEWIRE) { init_onewire_ds18(); init_onewire_dht(); }
}

// One pass over the loop bodies in the order of the main loop (esp32_main.cpp: scheduler at 4873, then 1-Wire,
// UV, wind, BMx group, BME680 from 6100 on; nrf52_main.cpp: scheduler at 2050, LPS33 at 2813, then the same).
static void fw_round(Board b)
{
    const bool esp = (b == B_ESP32);
    // scheduler table (loop_scheduler.cpp): bmp3, mcu811, ina226
    if (loopEnabled_bmp3()) loopAction_bmp3();
    if (model_mcu811_enabled()) model_mcu811_action();
    if (loopEnabled_ina226()) loopAction_ina226();
    if (!esp && bLPS33) model_getPRESSURE();
    if (bONEWIRE)
    {
        (void)sensorReadOneWire();   // starts the DS18 conversion (and reads the DHT)
        (void)sensorReadOneWire();   // reads it, one second later
    }
    if (esp && bUVON && ltr390_found) sensorReadUv(false);
    if (esp) model_wind_tick();
    const bool sht = bSHT21ON;
    if (!esp) bSHT21ON = false;   // sensor_refresh.cpp: SENS_SHT21 only without NRF52_SERIES, the nRF52 loop never reads the SHT21
    if (sensorBmxGroupPresent())
    {
        (void)sensorReadBmxGroup();   // starts the BMx measurement
        (void)sensorReadBmxGroup();   // reads it
    }
    bSHT21ON = sht;
    if (bBME680ON && bme680_found)
    {
        (void)bme680_get_endTime();
        getBME680();
    }
    if (g_nostamp) sensStampsClear();
}

// --- the registers the phone gets (call site pinned; the keys and their order are the real builders)
struct Msgs { std::string w, se, s1; };

static bool has_key(JsonDocument &d, const char *k) { return !d.as<JsonObject>()[k].isNull(); }

static std::string frame(JsonDocument &doc, std::vector<std::string> *dropped)
{
    std::set<std::string> before;
    for (JsonPair kv : doc.as<JsonObject>()) before.insert(kv.key().c_str());
    uint8_t buf[300];
    memset(buf, 0, sizeof(buf));
    buf[0] = 0x44;
    const uint16_t len = bleJsonFrameFailSoft(doc, buf, sizeof(buf), BLE_JSON_PAYLOAD_MAX);
    TEST_ASSERT_TRUE_MESSAGE(len > 1, "frame builder refused the document");
    std::string out((const char *)buf + 1, len - 1);
    if (dropped)
    {
        JsonDocument back;
        TEST_ASSERT_TRUE(deserializeJson(back, out) == DeserializationError::Ok);
        for (const std::string &k : before)
            if (!has_key(back, k.c_str())) dropped->push_back(k);
    }
    return out;
}

static Msgs fw_messages(Board b, std::vector<std::string> *dropped)
{
    const bool esp = (b == B_ESP32);
    Msgs m;
    {
        JsonDocument wdoc;
        bleWxFixedKeys(wdoc, meshcom_settings);
        {
            uint16_t vok = 0, vbad = 0;
            sensMasksNow((uint32_t)millis(), &vok, &vbad);
            bleWxValidKeys(wdoc, vok, vbad);
        }
        float wxv_uv = 0.0f, wxv_ws = 0.0f, wxv_wg = 0.0f;
        bool wxok_uv = false, wxok_ws = false, wxok_wg = false;
        if (esp)   // ENABLE_LTR390 / ENABLE_WIND
        {
            wxok_uv = bUVON && wxMeanGet(&wx_uv_mean, &wxv_uv);
            wxok_ws = bWINDON && wxMeanGet(&wx_wind_mean, &wxv_ws);
            wxok_wg = bWINDON && wxGustGet(&wx_wind_gust, &wxv_wg);
        }
        bleWxOptionalKeys(wdoc, wxok_uv, wxv_uv, wxok_ws, wxv_ws, wxok_wg, wxv_wg);
        m.w = frame(wdoc, dropped);
    }
    {
        JsonDocument sdoc;
        BleSensSE sef;
        sef.bme = bBMEON;
        sef.bmp = bBMPON;
        sef.bmp3 = bBMP3ON;
        sef.bmp3f = bmp3_found;
        sef.aht = bAHT20ON;
        sef.ahtf = aht20_found;
        sef.bmxf = bmx_found;
        sef.b680 = bBME680ON;
        sef.f680 = bme680_found;
        sef.b811 = bMCU811ON;
        sef.f811 = mcu811_found;
        sef.ss = bSOFTSERON;
        sef.lps33 = bLPS33;
        sef.ow = bONEWIRE;
        sef.owpin = meshcom_settings.node_owgpio;
        sef.owf = one_found;
        sef.userpin = esp ? 0 : 10;   // BUTTON_PIN of the Heltec V3 / WB_IO6 of the RAK4631 (node_button_pin 0)
        bleSensSE(sdoc, sef);
        m.se = frame(sdoc, dropped);
    }
    {
        JsonDocument s1doc;
        BleSensS1 s1f;
        s1f.has_ina226 = true;   // ENABLE_INA226 on both boards
        s1f.ina226_found = ina226_found;
        s1f.shunt = meshcom_settings.node_shunt;
        s1f.imax = meshcom_settings.node_imax;
        s1f.samp = meshcom_settings.node_isamp;
        s1f.b226 = bINA226ON;
        s1f.inatx = meshcom_settings.node_inatx;
        s1f.sht = bSHT21ON;
        s1f.shtf = sht21_found;
        if (esp)
        {
            s1f.has_uvwind = true;
            s1f.uv = bUVON;
            s1f.uvf = ltr390_found;
            s1f.wind = bWINDON;
            s1f.wind_pin = g_wind_pin;
            s1f.wind_cal = WIND_CAL_DEFAULT;   // node_wind_cal default; the member exists only with ESP32
        }
        bleSensS1(s1doc, s1f);
        m.s1 = frame(s1doc, dropped);
    }
    return m;
}

// ---------------------------------------------------------------------------------------------------------------
// one scenario

struct Result
{
    std::string id, board, sens_json, truth_json;
    std::vector<std::string> msgs;   // W, SE, S1: the order of the app's requests --wx, --seset (Info.tsx)
    Truth truth[Q_N];
    std::vector<std::string> dropped;
};

static std::string num(double v)
{
    char b[48];
    snprintf(b, sizeof(b), "%.4f", v);
    std::string s = b;
    while (!s.empty() && s.back() == '0') s.pop_back();
    if (!s.empty() && s.back() == '.') s.pop_back();
    return s == "-0" ? "0" : s;
}

static std::string jesc(const std::string &s)
{
    std::string o;
    for (char c : s)
    {
        if (c == '"' || c == '\\') o += '\\';
        o += c;
    }
    return o;
}

static Result run_scenario(const Scn &s)
{
    fw_reset(s.b);
    stubs_apply(s, 1);   // boot sees working hardware
    fw_boot(s);
    stubs_apply(s, 1);
    mc_test_set_millis(T_ROUND1);
    fw_round(s.b);
    stubs_apply(s, 2);
    mc_test_set_millis(T_ROUND2);
    fw_round(s.b);

    Result r;
    r.id = s.id;
    r.board = BOARD_NAME[s.b];
    Msgs m = fw_messages(s.b, &r.dropped);
    r.msgs = {m.w, m.se, m.s1};

    r.sens_json = "{";
    bool first = true;
    for (int i = 0; i < SN_N; i++)
    {
        if (s.st[i] == ST_ABSENT) continue;
        r.sens_json += std::string(first ? "" : ",") + "\"" + SN_NAME[i] + "\":\"" + ST_NAME[s.st[i]] + "\"";
        first = false;
    }
    r.sens_json += "}";

    compute_truth(s, r.truth);
    r.truth_json = "{";
    first = true;
    for (int q = 0; q < Q_N; q++)
    {
        if (!r.truth[q].has) continue;
        r.truth_json += std::string(first ? "" : ",") + "\"" + QS[q].name + "\":{\"v\":" + (r.truth[q].ok ? num(r.truth[q].v) : std::string("null")) +
                        ",\"u\":\"" + QS[q].unit + "\",\"ok\":" + (r.truth[q].ok ? "true" : "false") + "}";
        first = false;
    }
    r.truth_json += "}";
    return r;
}

static std::string line_of(const Result &r)
{
    std::string o = "{\"id\":\"" + r.id + "\",\"board\":\"" + r.board + "\",\"sens\":" + r.sens_json + ",\"truth\":" + r.truth_json + ",\"msgs\":[";
    for (size_t i = 0; i < r.msgs.size(); i++) o += std::string(i ? "," : "") + "\"" + jesc(r.msgs[i]) + "\"";
    return o + "]}\n";
}

// ---------------------------------------------------------------------------------------------------------------
// scenario generation (deterministic)

struct DimVal { Sn s; St st; };
typedef std::vector<DimVal> Dim;

static Dim dim_group(std::initializer_list<Sn> members)
{
    Dim d;
    d.push_back({SN_N, ST_ABSENT});
    for (Sn m : members)
        for (int st = ST_OFF; st < ST_N; st++) d.push_back({m, (St)st});
    return d;
}
static Dim dim_single(Sn s)
{
    Dim d;
    for (int st = 0; st < ST_N; st++) d.push_back({s, (St)st});
    return d;
}

static std::vector<Dim> pair_dims(Board b)
{
    std::vector<Dim> d;
    d.push_back(dim_group({SN_BMP280, SN_BME280, SN_BME680}));
    d.push_back(dim_group({SN_DS18, SN_DHT}));
    for (Sn s : {SN_BMP390, SN_AHT20, SN_SHT21, SN_LPS33, SN_INA226, SN_CCS811, SN_LTR390, SN_WIND})
        if (on_board(b, s)) d.push_back(dim_single(s));
    return d;
}

static void dim_apply(Scn &sc, const Dim &d, int vi)
{
    for (const DimVal &v : d) if (v.s != SN_N) sc.st[v.s] = ST_ABSENT;
    const DimVal &v = d[vi];
    if (v.s != SN_N) sc.st[v.s] = v.st;
}

static Scn mk(Board b, const char *kind)
{
    Scn s;
    s.b = b;
    s.kind = kind;
    for (int i = 0; i < SN_N; i++) s.st[i] = ST_ABSENT;
    return s;
}

// all-pairs over the dimensions (deterministic greedy): every pair of values of two dimensions meets in one scenario
static std::vector<Scn> gen_pairwise(Board b)
{
    const std::vector<Dim> dims = pair_dims(b);
    const int D = (int)dims.size();
    size_t V = 0;
    for (const Dim &d : dims) V = std::max(V, d.size());
    std::vector<char> cov((size_t)D * D * V * V, 0);
    auto at = [&](int i, size_t a, int j, size_t bb) -> char & { return cov[(((size_t)i * D + j) * V + a) * V + bb]; };
    std::vector<Scn> out;
    for (int i = 0; i < D; i++)
        for (int j = i + 1; j < D; j++)
            for (size_t a = 0; a < dims[i].size(); a++)
                for (size_t bb = 0; bb < dims[j].size(); bb++)
                {
                    if (at(i, a, j, bb)) continue;
                    std::vector<int> row(D, -1);
                    row[i] = (int)a;
                    row[j] = (int)bb;
                    for (int k = 0; k < D; k++)
                    {
                        if (row[k] >= 0) continue;
                        int best = 0, bestn = -1;
                        for (size_t v = 0; v < dims[k].size(); v++)
                        {
                            int n = 0;
                            for (int m = 0; m < D; m++)
                            {
                                if (row[m] < 0 || m == k) continue;
                                n += (m < k) ? !at(m, (size_t)row[m], k, v) : !at(k, v, m, (size_t)row[m]);
                            }
                            if (n > bestn) { bestn = n; best = (int)v; }
                        }
                        row[k] = best;
                    }
                    for (int x = 0; x < D; x++)
                        for (int y = x + 1; y < D; y++) at(x, (size_t)row[x], y, (size_t)row[y]) = 1;
                    Scn sc = mk(b, "pair");
                    for (int k = 0; k < D; k++) dim_apply(sc, dims[k], row[k]);
                    out.push_back(sc);
                }
    return out;
}

// every sensor in every state, the others absent (kind single) or valid (kind base)
static std::vector<Scn> gen_sweeps(Board b)
{
    std::vector<Scn> out;
    for (int base = 0; base < 2; base++)
        for (int i = 0; i < SN_N; i++)
        {
            if (!on_board(b, (Sn)i)) continue;
            for (int st = 0; st < ST_N; st++)
            {
                Scn sc = mk(b, base ? "base" : "single");
                if (base)
                {
                    for (int k = 0; k < SN_N; k++)
                        if (on_board(b, (Sn)k)) sc.st[k] = ST_VALID;
                    // one chip and one 1-Wire sensor at a time: BME280 and DS18 are the others' stand-ins
                    for (Sn c : {SN_BMP280, SN_BME680, SN_DHT}) sc.st[c] = ST_ABSENT;
                    if (is_chip((Sn)i)) { sc.st[SN_BME280] = ST_ABSENT; }
                    if (is_ow((Sn)i)) { sc.st[SN_DS18] = ST_ABSENT; }
                }
                sc.st[i] = (St)st;
                if (permitted(sc)) out.push_back(sc);
            }
        }
    return out;
}

// full product of the group that shares temperature / humidity / pressure: the I2C chip (one at a time, absent / valid /
// failed / missing), BMP390, AHT20, SHT21 (ESP32) or LPS33 (RAK4631), and the 1-Wire sensor (DS18 or DHT, absent / valid /
// failed). The other states (off, zero, nan, missing of the rest) are covered by the sweeps and the all-pairs set.
static std::vector<Scn> gen_product(Board b)
{
    std::vector<Scn> out;
    std::vector<DimVal> chip = {{SN_N, ST_ABSENT}};
    for (Sn c : {SN_BMP280, SN_BME280, SN_BME680})
        for (St st : {ST_VALID, ST_FAILED, ST_MISSING}) chip.push_back({c, st});
    const std::vector<DimVal> ow = {{SN_N, ST_ABSENT}, {SN_DS18, ST_VALID}, {SN_DS18, ST_FAILED}, {SN_DHT, ST_VALID}, {SN_DHT, ST_FAILED}};
    const St tri[3] = {ST_ABSENT, ST_VALID, ST_FAILED};
    std::vector<Sn> others = {SN_BMP390, SN_AHT20};
    others.push_back(b == B_ESP32 ? SN_SHT21 : SN_LPS33);
    const int n = (int)others.size();
    int total = 1;
    for (int i = 0; i < n; i++) total *= 3;
    for (const DimVal &c : chip)
        for (const DimVal &o : ow)
            for (int code = 0; code < total; code++)
            {
                Scn sc = mk(b, "prod");
                if (c.s != SN_N) sc.st[c.s] = c.st;
                if (o.s != SN_N) sc.st[o.s] = o.st;
                int cc = code;
                for (int i = 0; i < n; i++, cc /= 3) sc.st[others[i]] = tri[cc % 3];
                if (permitted(sc)) out.push_back(sc);
            }
    return out;
}

static std::vector<Scn> gen_all(Board b)
{
    std::vector<Scn> all;
    for (auto &v : {gen_sweeps(b), gen_product(b), gen_pairwise(b)}) all.insert(all.end(), v.begin(), v.end());
    std::map<std::string, int> n;
    for (Scn &s : all)
    {
        char buf[32];
        snprintf(buf, sizeof(buf), "-%04d", ++n[s.kind]);
        s.id = std::string(BOARD_NAME[b]) + "-" + s.kind + buf;
        TEST_ASSERT_TRUE_MESSAGE(permitted(s), s.id.c_str());
    }
    return all;
}

// ---------------------------------------------------------------------------------------------------------------
// findings and rules on the generated bytes

struct Finding { int n = 0; std::string first; };
static std::map<std::string, Finding> g_findings;   // class|quantity|sensor|state -> count
static std::set<std::string> g_dropped;
static int g_rule_fail = 0;
static std::string g_rule_first;

static void note(const std::string &key, const std::string &id)
{
    Finding &f = g_findings[key];
    if (f.n++ == 0) f.first = id;
}

static void rule_fail(const std::string &id, const std::string &what)
{
    if (g_rule_fail++ == 0) g_rule_first = id + ": " + what;
}

// APP-SENS-01: the bit of VOK / VBAD of a quantity (the contract in docs/campaign-app-sens-20261219.md)
static const int Q_BIT[Q_N] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 8, 8, 8, 9, 10, 10};
static const char *BIT_NAME[SENSQ_N] = {"temp", "tout", "hum", "press", "qnh", "alt_press", "gas", "co2", "ina226", "uv", "wind"};

// Cases where the firmware cannot tell: each is a finding (VALIDITY_GAP in findings.txt), never a silent pass.
// got / want: "VOK", "VBAD" or "neither". Returns the name of the gap, empty when the mismatch is a real failure.
static std::string validity_gap(const Scn &s, int bit, const std::string &got, const std::string &want)
{
    const bool tth = (bit == SENSQ_TEMP || bit == SENSQ_HUM);
    // a DHT that never answers in range (missing, or 125 C / 110 %) is never found: nothing on the pin says DHT or DS18
    const bool dht_never = (s.st[SN_DHT] == ST_MISSING || s.st[SN_DHT] == ST_NAN);
    if (bit == SENSQ_TOUT && dht_never && got == "VBAD" && want == "neither") return "DHT_NOT_FOUND_TAKEN_FOR_DS18";   // nothing on the wire tells the two apart
    if (tth && dht_never && got == "neither" && want == "VBAD") return "DHT_NOT_FOUND_TAKEN_FOR_DS18";
    if (bit == SENSQ_TOUT && s.st[SN_DS18] == ST_NAN && got == "VOK" && want == "VBAD") return "DS18_POWER_ON_85_IS_VALID";   // 85.0 = never converted
    if (bit == SENSQ_INA && s.st[SN_INA226] == ST_NAN && got == "VOK" && want == "VBAD") return "INA226_SATURATED_IS_VALID";   // no bus error, full-scale registers
    return "";
}

static void check_validity(const Scn &s0, const Result &r, JsonDocument &w)
{
    const Scn s = effective(s0);
    const unsigned vok = w["VOK"].as<unsigned>(), vbad = w["VBAD"].as<unsigned>();
    if (vok & vbad) rule_fail(r.id, "a bit is in VOK and VBAD");
    if ((vok | vbad) & ~SENS_ALL_MASK) rule_fail(r.id, "VOK / VBAD carry a bit beyond the contract");
    for (int bit = 0; bit < SENSQ_N; bit++)
    {
        bool has = false, ok_all = true, on = false;
        Sn src = SN_N;
        for (int qi = 0; qi < Q_N; qi++)
        {
            if (Q_BIT[qi] != bit || !r.truth[qi].has) continue;
            has = true;
            ok_all = ok_all && r.truth[qi].ok;
            src = r.truth[qi].src;
            for (Sn x : writers(s, (Q)qi)) on = on || st_on(s.st[x]);
        }
        // ALT: no base altitude is set in this set, so the barometric altitude is "not known": neither bit
        const bool want_ok = has && ok_all && bit != SENSQ_ALT, want_bad = has && !ok_all && on && bit != SENSQ_ALT;
        const bool got_ok = (vok >> bit) & 1, got_bad = (vbad >> bit) & 1;
        if (want_ok == got_ok && want_bad == got_bad) continue;
        const std::string key = std::string(BIT_NAME[bit]) + "|" + (src == SN_N ? "none" : SN_NAME[src]) + "|" + (src == SN_N ? "-" : ST_NAME[s.st[src]]) +
                                "|" + (got_ok ? "VOK" : got_bad ? "VBAD" : "neither") + "_want_" + (want_ok ? "VOK" : want_bad ? "VBAD" : "neither");
        const std::string got = got_ok ? "VOK" : got_bad ? "VBAD" : "neither", want = want_ok ? "VOK" : want_bad ? "VBAD" : "neither";
        const std::string gap = validity_gap(s, bit, got, want);
        if (!gap.empty()) note("VALIDITY_GAP|" + gap + "|" + BIT_NAME[bit], r.id);
        else { note("VALIDITY_FAIL|" + key, r.id); rule_fail(r.id, "validity " + key); }
    }
}

static void analyse(const Scn &s, const Result &r)
{
    // rule: every message is valid JSON within the 244 byte limit; W carries every fixed key, no null anywhere
    static const char *FIXED[] = {"TYP", "TEMP", "TOFFI", "TOUT", "TOFFO", "HUM", "PRES", "QNH", "ALT", "GAS", "CO2", "VBUS", "VSHUNT", "VAMP", "VPOW", "VOK", "VBAD"};
    JsonDocument w, se, s1;
    JsonDocument *docs[3] = {&w, &se, &s1};
    for (int i = 0; i < 3; i++)
    {
        if (r.msgs[i].size() > BLE_JSON_PAYLOAD_MAX) rule_fail(r.id, "message longer than 244 bytes");
        if (deserializeJson(*docs[i], r.msgs[i]) != DeserializationError::Ok) { rule_fail(r.id, "invalid JSON"); return; }
        if (r.msgs[i].find("null") != std::string::npos) rule_fail(r.id, "null in a message");
    }
    for (const char *k : FIXED)
        if (!has_key(w, k)) rule_fail(r.id, std::string("W lacks fixed key ") + k);
    check_validity(s, r, w);
    for (const std::string &d : r.dropped) g_dropped.insert(std::string(BOARD_NAME[s.b]) + ":" + d);

    for (int qi = 0; qi < Q_N; qi++)
    {
        const Truth &t = r.truth[qi];
        if (!t.has) continue;
        const char *key = QS[qi].key;
        const bool present = has_key(w, key);
        const double shown = present ? w[key].as<double>() : 0.0;
        const std::string src = (t.src == SN_N) ? "none" : SN_NAME[t.src];
        const std::string srcst = (t.src == SN_N) ? "-" : ST_NAME[s.st[t.src]];
        const bool optional = (qi == Q_UV || qi == Q_WIND || qi == Q_GUST);
        if (t.ok)
        {
            if (!present) { note(std::string("MISSING_KEY|") + QS[qi].name + "|" + src + "|" + srcst, r.id); continue; }
            const double tol = 0.001 * fabs(t.v) + 0.051;
            if (fabs(shown - t.v) > tol)
            {
                // APP-SENS-01: a row flagged valid must carry the value of the last GOOD writer (a bad read must not write
                // its fallback over another sensor's reading)
                if ((w["VOK"].as<unsigned>() >> Q_BIT[qi]) & 1)
                    rule_fail(r.id, std::string("VOK set but ") + key + " is " + num(shown) + ", the truth is " + num(t.v) + " (" + src + ":" + srcst + ")");
                const bool ratio = t.v != 0 && fabs(shown / t.v - 1000.0) < 1.0;
                note(std::string(ratio ? "UNIT_FACTOR_1000|" : "WRONG_VALUE|") + QS[qi].name + "|" + src + "|" + srcst + (shown == 0 ? "|shown_0" : "|shown_other"), r.id);
            }
            // single-writer quantities the app shows verbatim: the unit is a hard rule (INA226 mA, not A)
            if ((qi == Q_VBUS || qi == Q_VSHUNT || qi == Q_CURRENT || qi == Q_POWER || qi == Q_GAS) && fabs(shown - t.v) > tol)
                rule_fail(r.id, std::string("unit/value of ") + key);
        }
        else if (qi != Q_ALT)
        {
            if (present && shown != 0.0)
                note(std::string("STALE_SHOWN|") + QS[qi].name + "|" + src + "|" + srcst, r.id);   // a value shown though the sensor has no valid reading
            else if (!optional && t.src != SN_N && (srcst == "failed" || srcst == "nan"))
                note(std::string("FAIL_SHOWN_AS_ZERO|") + QS[qi].name + "|" + src + "|" + srcst, r.id);
        }
    }
    // a BMP280 has no humidity: it must not write its 0.0 over a valid DHT humidity (sensor_refresh.cpp)
    if (active(s, SN_BMP280) && !active(s, SN_AHT20) && s.st[SN_DHT] == ST_VALID && w["HUM"].as<double>() == 0.0)
        note("HUM_OVERWRITTEN_BY_BMP280|hum|bmp280|dht", r.id);
}

// ---------------------------------------------------------------------------------------------------------------
// golden files

static bool regen() { const char *e = getenv("MC_APP_SENS_REGEN"); return e && *e && strcmp(e, "0") != 0; }

static void golden_check(const char *rel, const std::string &content)
{
    if (regen())
    {
        FILE *f = fopen(repo_path(rel).c_str(), "wb");
        TEST_ASSERT_NOT_NULL_MESSAGE(f, rel);
        fwrite(content.data(), 1, content.size(), f);
        fclose(f);
        printf("regenerated %s (%u bytes)\n", rel, (unsigned)content.size());
        return;
    }
    const std::string want = repo_slurp(rel);
    if (want == content) return;
    size_t i = 0;
    while (i < want.size() && i < content.size() && want[i] == content[i]) i++;
    size_t a = want.rfind('\n', i), b = content.rfind('\n', i);
    a = (a == std::string::npos) ? 0 : a + 1;
    b = (b == std::string::npos) ? 0 : b + 1;
    printf("first difference in %s at byte %u\n  golden:    %.160s\n  generated: %.160s\n", rel, (unsigned)i, want.c_str() + a, content.c_str() + b);
    TEST_FAIL_MESSAGE("golden file differs: MC_APP_SENS_REGEN=1 rewrites it, check the diff first");
}

struct BoardRun { std::string text; int scenarios = 0, merged = 0; std::vector<Result> res; std::vector<Scn> scn; };

static BoardRun run_board(Board b, bool analyse_it)
{
    BoardRun br;
    std::set<std::string> seen;
    for (const Scn &s : gen_all(b))
    {
        Result r = run_scenario(s);
        br.scenarios++;
        const std::string key = r.msgs[0] + "\n" + r.msgs[1] + "\n" + r.msgs[2] + "\n" + r.truth_json;
        if (!seen.insert(key).second) { br.merged++; continue; }   // identical bytes and truth: one line is enough
        if (analyse_it) analyse(s, r);
        br.text += line_of(r);
        br.res.push_back(r);
        br.scn.push_back(s);
    }
    return br;
}

static std::string findings_text()
{
    std::string o = "# APP-SENS-01 findings of the generator, one line per class|quantity|sensor|state (n scenarios, first id)\n";
    for (const auto &kv : g_findings)
        o += kv.first + "  n=" + std::to_string(kv.second.n) + "  first=" + kv.second.first + "\n";
    for (const std::string &d : g_dropped) o += "DROPPED_BY_244|" + d + "\n";
    return o;
}

// ---------------------------------------------------------------------------------------------------------------
// tests

static BoardRun g_run[2];
static bool g_run_done = false;

static void ensure_run()
{
    if (g_run_done) return;
    g_findings.clear();
    g_dropped.clear();
    for (int b = 0; b < 2; b++) g_run[b] = run_board((Board)b, true);
    g_run_done = true;
}

static void test_golden_esp32(void)
{
    ensure_run();
    printf("esp32: %d scenarios, %d merged as identical, %u lines, %u bytes\n", g_run[0].scenarios, g_run[0].merged, (unsigned)g_run[0].res.size(), (unsigned)g_run[0].text.size());
    golden_check("test/golden/app_sens/esp32.jsonl", g_run[0].text);
}

static void test_golden_nrf52(void)
{
    ensure_run();
    printf("nrf52: %d scenarios, %d merged as identical, %u lines, %u bytes\n", g_run[1].scenarios, g_run[1].merged, (unsigned)g_run[1].res.size(), (unsigned)g_run[1].text.size());
    golden_check("test/golden/app_sens/nrf52.jsonl", g_run[1].text);
}

static void test_golden_findings(void)
{
    ensure_run();
    golden_check("test/golden/app_sens/findings.txt", findings_text());
}

// the firmware rules on every scenario: valid JSON, 244 bytes, fixed W keys, no null, units of the single-writer values
static void test_rules_hold_on_every_scenario(void)
{
    ensure_run();
    if (g_rule_fail)
    {
        printf("%d rule violations, first: %s\n", g_rule_fail, g_rule_first.c_str());
        for (const auto &kv : g_findings)
            if (kv.first.rfind("VALIDITY_FAIL|", 0) == 0) printf("  %s  n=%d  first=%s\n", kv.first.c_str(), kv.second.n, kv.second.first.c_str());
        TEST_FAIL_MESSAGE(g_rule_first.c_str());
    }
}

// no register loses a key to the 244 byte fail-soft limit
static void test_no_key_dropped_by_the_limit(void)
{
    ensure_run();
    for (const std::string &d : g_dropped) printf("DROPPED_BY_244 %s\n", d.c_str());
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, (uint32_t)g_dropped.size(), "a key was dropped by bleJsonFrameFailSoft (see the list above)");
}

// a leak of driver state between scenarios would make the file depend on the order: run the second board backwards
static void test_scenarios_do_not_depend_on_the_order(void)
{
    for (int b = 0; b < 2; b++)
    {
        const std::vector<Scn> all = gen_all((Board)b);
        for (size_t k = 0; k < all.size(); k += 7)   // a stride keeps this fast, the offset differs from the main pass
        {
            const Scn &s = all[all.size() - 1 - k];
            const Result a = run_scenario(s);
            (void)run_scenario(all[(k * 13) % all.size()]);   // an unrelated scenario in between
            const Result c = run_scenario(s);
            TEST_ASSERT_EQUAL_STRING_MESSAGE(line_of(a).c_str(), line_of(c).c_str(), s.id.c_str());
        }
    }
}


// ---------------------------------------------------------------------------------------------------------------
// APP-SENS-01 validity: the pure rule with a fake clock, and the real chain (drivers, stamps, sensMasksNow)

static void pin(const std::string &src, const char *file, const char *text);

static void masks_now(unsigned *vok, unsigned *vbad)
{
    uint16_t o = 0, b = 0;
    sensMasksNow((uint32_t)millis(), &o, &b);
    *vok = o;
    *vbad = b;
}

#define BITQ(q) (1u << (q))

// one scenario sensor driven through rounds at chosen times: a BME280 for the I2C group, the DS18 for 1-Wire
static void boot_one(Sn x, bool esp = true)
{
    Scn sc = mk(esp ? B_ESP32 : B_NRF52, "case");
    sc.st[x] = ST_VALID;
    fw_reset(sc.b);
    stubs_apply(sc, 1);
    fw_boot(sc);
    stubs_apply(sc, 1);
}

static void round_at(Sn x, St st, unsigned long t, bool esp = true)
{
    Scn sc = mk(esp ? B_ESP32 : B_NRF52, "case");
    sc.st[x] = st;
    stubs_apply(sc, 2);
    mc_test_set_millis(t);
    fw_round(sc.b);
}

// the pure rule: stamp, age limit, wrap, never, boot phase, the two masks never overlap
static void test_validity_rule_pure(void)
{
    uint32_t st[SENSQ_N] = {0};
    uint16_t ok = 0, bad = 0;
    const uint16_t T = BITQ(SENSQ_TEMP);
    // boot phase: found, never read, the first SENS_VALID_MS: neither; after that bad; never found: bad at once
    sensMasks(5000, st, T, 0, &ok, &bad);
    TEST_ASSERT_EQUAL_UINT16(0, ok); TEST_ASSERT_EQUAL_UINT16(0, bad);
    sensMasks(SENS_VALID_MS + 1, st, T, 0, &ok, &bad);
    TEST_ASSERT_EQUAL_UINT16(0, ok); TEST_ASSERT_EQUAL_UINT16(T, bad);
    sensMasks(5000, st, 0, T, &ok, &bad);
    TEST_ASSERT_EQUAL_UINT16(0, ok); TEST_ASSERT_EQUAL_UINT16(T, bad);
    // a stamp at millis() == 0 counts (0 is "never")
    sensStampsClear();
    sensStamp(SENSQ_TEMP, 0);
    TEST_ASSERT_TRUE(sensStamps()[SENSQ_TEMP] != 0);
    // one missed read (60 s) and two (120 s) keep the value; the limit is 180 s; then bad
    sensStampsClear();
    sensStamp(SENSQ_TEMP, 1000000);
    for (uint32_t age : {0u, 60000u, 120000u, SENS_VALID_MS}) {
        sensMasks(1000000 + age, sensStamps(), T, 0, &ok, &bad);
        TEST_ASSERT_EQUAL_UINT16_MESSAGE(T, ok, "valid inside the limit"); TEST_ASSERT_EQUAL_UINT16(0, bad);
    }
    sensMasks(1000000 + SENS_VALID_MS + 1, sensStamps(), T, 0, &ok, &bad);
    TEST_ASSERT_EQUAL_UINT16(0, ok); TEST_ASSERT_EQUAL_UINT16(T, bad);
    // recovery: a new stamp clears bad
    sensStamp(SENSQ_TEMP, 1000000 + 400000);
    sensMasks(1000000 + 400000 + 10, sensStamps(), T, 0, &ok, &bad);
    TEST_ASSERT_EQUAL_UINT16(T, ok); TEST_ASSERT_EQUAL_UINT16(0, bad);
    // millis() wraps: a stamp 30 s before the wrap is 70 s old 40 s after it, 262 s old at 200 s
    sensStampsClear();
    sensStamp(SENSQ_TEMP, 0xFFFFFFFFu - 30000u);
    sensMasks(40000, sensStamps(), T, 0, &ok, &bad);
    TEST_ASSERT_EQUAL_UINT16(T, ok); TEST_ASSERT_EQUAL_UINT16(0, bad);
    sensMasks(200000, sensStamps(), T, 0, &ok, &bad);
    TEST_ASSERT_EQUAL_UINT16(0, ok); TEST_ASSERT_EQUAL_UINT16(T, bad);
    // not expected: neither bit, even with a fresh stamp (a sensor switched off)
    sensStampsClear();
    sensStamp(SENSQ_TEMP, 5000);
    sensMasks(6000, sensStamps(), 0, 0, &ok, &bad);
    TEST_ASSERT_EQUAL_UINT16(0, ok); TEST_ASSERT_EQUAL_UINT16(0, bad);
    // a bit is never in both masks, whatever the inputs
    for (uint32_t i = 0; i < 4000; i++)
    {
        uint32_t stamps[SENSQ_N];
        for (int q = 0; q < SENSQ_N; q++) stamps[q] = (uint32_t)((i * 2654435761u) >> (q % 7)) % 400000u;
        sensMasks((uint32_t)(i * 97u), stamps, (uint16_t)(i * 31u), (uint16_t)(i * 17u), &ok, &bad);
        TEST_ASSERT_EQUAL_UINT16(0, ok & bad);
        TEST_ASSERT_EQUAL_UINT16(0, (ok | bad) & ~SENS_ALL_MASK);
    }
    sensStampsClear();
}

// the real chain: one missed read keeps VOK, the third missed one does not, recovery clears VBAD
static void test_validity_missed_reads_and_recovery(void)
{
    unsigned ok, bad;
    boot_one(SN_BME280);
    mc_test_set_millis(T_ROUND1);
    round_at(SN_BME280, ST_VALID, T_ROUND1);
    masks_now(&ok, &bad);
    TEST_ASSERT_TRUE(ok & BITQ(SENSQ_TEMP)); TEST_ASSERT_FALSE(bad & BITQ(SENSQ_TEMP));
    TEST_ASSERT_TRUE(ok & BITQ(SENSQ_HUM)); TEST_ASSERT_TRUE(ok & BITQ(SENSQ_PRES));
    round_at(SN_BME280, ST_FAILED, T_ROUND1 + 60000);    // one missed read
    masks_now(&ok, &bad);
    TEST_ASSERT_TRUE_MESSAGE(ok & BITQ(SENSQ_TEMP), "one missed read must keep the row valid");
    TEST_ASSERT_EQUAL_FLOAT_MESSAGE(22.5f, meshcom_settings.node_temp, "a missed read must not send a 0: the last good value stays");
    TEST_ASSERT_EQUAL_FLOAT(41.5f, meshcom_settings.node_hum);
    round_at(SN_BME280, ST_FAILED, T_ROUND1 + 120000);   // two
    masks_now(&ok, &bad);
    TEST_ASSERT_TRUE_MESSAGE(ok & BITQ(SENSQ_TEMP), "two missed reads must keep the row valid");
    round_at(SN_BME280, ST_FAILED, T_ROUND1 + 180000);   // three: 180 s since the last good read, still inside
    masks_now(&ok, &bad);
    TEST_ASSERT_TRUE(ok & BITQ(SENSQ_TEMP));
    round_at(SN_BME280, ST_FAILED, T_ROUND1 + 240000);   // four
    masks_now(&ok, &bad);
    TEST_ASSERT_FALSE(ok & BITQ(SENSQ_TEMP)); TEST_ASSERT_TRUE_MESSAGE(bad & BITQ(SENSQ_TEMP), "a sensor silent for 240 s must be bad");
    TEST_ASSERT_TRUE(bad & BITQ(SENSQ_HUM)); TEST_ASSERT_TRUE(bad & BITQ(SENSQ_PRES));
    TEST_ASSERT_EQUAL_UINT32(0, ok & bad);
    round_at(SN_BME280, ST_VALID, T_ROUND1 + 300000);    // recovery
    masks_now(&ok, &bad);
    TEST_ASSERT_TRUE(ok & BITQ(SENSQ_TEMP)); TEST_ASSERT_FALSE(bad & BITQ(SENSQ_TEMP));
}

// INA226-01: a chip that answers is used at boot without any command; after `--ina226 off` it stays off over a restart
static void test_ina226_switch_over_a_restart(void)
{
    mc_test_ina_present = true;
    meshcom_settings.node_ina226off = 0;
    bINA226ON = ina226_found = false;
    bootINA226();
    TEST_ASSERT_TRUE_MESSAGE(bINA226ON && ina226_found, "auto detection is gone");

    meshcom_settings.node_ina226off = 1;
    bINA226ON = ina226_found = true;
    bootINA226();
    TEST_ASSERT_FALSE_MESSAGE(bINA226ON || ina226_found, "--ina226 off is lost at the restart");

    meshcom_settings.node_ina226off = 0;   // --ina226 on
    setupINA226();
    TEST_ASSERT_TRUE(bINA226ON && ina226_found);
}

// the INA226: zeros after a bus fault are bad, a real 0 (no error) is valid, the stored values stay as the library gave them
static void test_validity_ina226_bus_fault_vs_real_zero(void)
{
    unsigned ok, bad;
    boot_one(SN_INA226);
    round_at(SN_INA226, ST_VALID, T_ROUND1);
    masks_now(&ok, &bad);
    TEST_ASSERT_TRUE(ok & BITQ(SENSQ_INA));
    round_at(SN_INA226, ST_ZERO, T_ROUND1 + 60000);      // all registers 0, no bus error: a real 0
    masks_now(&ok, &bad);
    TEST_ASSERT_TRUE_MESSAGE(ok & BITQ(SENSQ_INA), "a real 0 is valid");
    TEST_ASSERT_EQUAL_FLOAT(0.0f, meshcom_settings.node_vcurrent);
    round_at(SN_INA226, ST_FAILED, T_ROUND1 + 300000);   // bus fault: the library returns 0, no fresh stamp
    masks_now(&ok, &bad);
    TEST_ASSERT_FALSE(ok & BITQ(SENSQ_INA)); TEST_ASSERT_TRUE_MESSAGE(bad & BITQ(SENSQ_INA), "zeros after a bus fault are bad");
    TEST_ASSERT_EQUAL_FLOAT(0.0f, meshcom_settings.node_vcurrent);   // the value itself keeps its behaviour
}

// the boot phase: before the first read was due neither bit; a sensor never found is bad at once
static void test_validity_boot_phase(void)
{
    unsigned ok, bad;
    boot_one(SN_BME280);
    mc_test_set_millis(5000);
    masks_now(&ok, &bad);
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, ok | bad, "found, first read not due: neither bit");
    mc_test_set_millis(SENS_VALID_MS + 5000);
    masks_now(&ok, &bad);
    TEST_ASSERT_TRUE_MESSAGE(bad & BITQ(SENSQ_TEMP), "found but never read for three intervals: bad");
    Scn sc = mk(B_ESP32, "case");
    sc.st[SN_BME280] = ST_MISSING;
    fw_reset(B_ESP32);
    stubs_apply(sc, 1);
    fw_boot(sc);
    mc_test_set_millis(5000);
    masks_now(&ok, &bad);
    TEST_ASSERT_TRUE_MESSAGE(bad & BITQ(SENSQ_TEMP), "switched on, never found: bad at once");
    TEST_ASSERT_EQUAL_UINT32(0, ok);
}

// millis() wraps between two reads: the unsigned age stays right (real chain)
static void test_validity_millis_wrap(void)
{
    unsigned ok, bad;
    boot_one(SN_BME280);
    round_at(SN_BME280, ST_VALID, 0xFFFFFFFFul - 30000ul);
    round_at(SN_BME280, ST_FAILED, 40000ul);              // 70 s after the good read, across the wrap
    masks_now(&ok, &bad);
    TEST_ASSERT_TRUE_MESSAGE(ok & BITQ(SENSQ_TEMP), "the wrap must not make a 70 s old read stale");
    round_at(SN_BME280, ST_FAILED, 200000ul);             // 262 s
    masks_now(&ok, &bad);
    TEST_ASSERT_TRUE(bad & BITQ(SENSQ_TEMP));
}

static JsonDocument w_doc_of(const Result &r)
{
    JsonDocument d;
    TEST_ASSERT_TRUE(deserializeJson(d, r.msgs[0]) == DeserializationError::Ok);
    return d;
}

// two sensors for one quantity, one fails and the other still delivers: the row is valid and the value is the working one's
static void check_two(Sn a, St sa, Sn b, St sb, const char *key, double want, unsigned bit)
{
    Scn sc = mk(B_ESP32, "two");
    sc.st[a] = sa;
    sc.st[b] = sb;
    TEST_ASSERT_TRUE(permitted(sc));
    const Result r = run_scenario(sc);
    JsonDocument w = w_doc_of(r);
    std::string id = std::string(SN_NAME[a]) + ":" + ST_NAME[sa] + "+" + SN_NAME[b] + ":" + ST_NAME[sb];
    TEST_ASSERT_TRUE_MESSAGE(w["VOK"].as<unsigned>() & BITQ(bit), (id + " row must be valid").c_str());
    TEST_ASSERT_FALSE_MESSAGE(w["VBAD"].as<unsigned>() & BITQ(bit), (id + " row must not be bad").c_str());
    TEST_ASSERT_FLOAT_WITHIN_MESSAGE(0.06f, (float)want, w[key].as<float>(), (id + ": the display must show the working sensor's value, not a stale one").c_str());
}

static void test_validity_two_sensors_one_fails(void)
{
    // temperature writers in loop order: BMP390, LPS33, DHT, BMP280, BME280, AHT20, BME680 (a later one wins)
    check_two(SN_DHT, ST_VALID, SN_BME680, ST_FAILED, "TEMP", phys_valid(SN_DHT).t, SENSQ_TEMP);     // the later one fails: the DHT value stays
    check_two(SN_DHT, ST_FAILED, SN_BME680, ST_VALID, "TEMP", phys_valid(SN_BME680).t, SENSQ_TEMP);   // the earlier one fails: the BME680 wins as always
    check_two(SN_DHT, ST_VALID, SN_BME280, ST_FAILED, "HUM", phys_valid(SN_DHT).h, SENSQ_HUM);
    check_two(SN_DHT, ST_FAILED, SN_BME280, ST_VALID, "HUM", phys_valid(SN_BME280).h, SENSQ_HUM);
    {
        // FINDING: a BMP390 that was found but fails keeps the BME280 out of PRES / QNH / ALT (`!bmp3_found` gate in
        // sensor_refresh.cpp): a working BME280 pressure is never shown. The row is flagged bad (no stale value shown as valid).
        Scn sc = mk(B_ESP32, "two");
        sc.st[SN_BMP390] = ST_FAILED;
        sc.st[SN_BME280] = ST_VALID;
        JsonDocument w = w_doc_of(run_scenario(sc));
        TEST_ASSERT_TRUE(w["VBAD"].as<unsigned>() & BITQ(SENSQ_PRES));
        TEST_ASSERT_FALSE(w["VOK"].as<unsigned>() & BITQ(SENSQ_PRES));
    }
    check_two(SN_BMP390, ST_VALID, SN_BME280, ST_FAILED, "PRES", phys_valid(SN_BMP390).p, SENSQ_PRES);
    check_two(SN_DS18, ST_FAILED, SN_SHT21, ST_VALID, "TOUT", phys_valid(SN_SHT21).t, SENSQ_TOUT);
    check_two(SN_DS18, ST_VALID, SN_SHT21, ST_FAILED, "TOUT", phys_valid(SN_DS18).t, SENSQ_TOUT);
    check_two(SN_AHT20, ST_VALID, SN_SHT21, ST_FAILED, "HUM", phys_valid(SN_AHT20).h, SENSQ_HUM);
}

// the stamp sites in the real files are what the model above exercises: pin the statements the host cannot link
static void test_validity_pins(void)
{
    const std::string common = repo_slurp("src/loop_actions_common.cpp");
    for (const char *t : {"const bool press_good = isfinite(getPress3()) && getPress3() > 0.0;", "if(sensMayWrite(SENSQ_PRES, press_good, now))", "sensStamp(SENSQ_PRES, now);",
                          "const bool temp_good = isfinite(getTemp3());", "if(sensMayWrite(SENSQ_TEMP, temp_good, now))", "sensStamp(SENSQ_TEMP, now);",
                          "if(sensMayWrite(SENSQ_QNH, press_good && isfinite(qnh_bmp3), now))", "sensStamp(SENSQ_QNH, now);",
                          "const int alt_bmp3 = getPressALT3();", "if(sensMayWrite(SENSQ_ALT, press_good && alt_bmp3 != 0, now))", "sensStamp(SENSQ_ALT, now);",
                          "if(isfinite(geteCO2()))\n            sensStamp(SENSQ_CO2, (uint32_t)millis());",
                          "const bool ina_good = ina226ReadOk();", "if(sensMayWrite(SENSQ_INA, ina_good, now))", "sensStamp(SENSQ_INA, now);"})
        pin(common, "src/loop_actions_common.cpp", t);
    const std::string nm = repo_slurp("src/nrf52/nrf52_main.cpp");
    for (const char *t : {"pressure.pressure > 0.0f &&", "(pressure.pressure != s_lps_last_p || lps_temp != s_lps_last_t);",
                          "if(sensMayWrite(SENSQ_PRES, lps_fresh, now))", "if(sensMayWrite(SENSQ_TEMP, temp_good, now))", "const bool qnh_good = lps_fresh && isfinite(qnh_lps);",
                          "if(sensMayWrite(SENSQ_QNH, qnh_good, now))", "sensStamp(SENSQ_PRES, now);", "sensStamp(SENSQ_TEMP, now);", "sensStamp(SENSQ_QNH, now);"})
        pin(nm, "src/nrf52/nrf52_main.cpp", t);
    const std::string cf = command_source();
    for (const char *t : {"sensMasksNow((uint32_t)millis(), &svok, &svbad);", "bleWxValidKeys(wdoc, svok, svbad);"})
        pin(cf, "the command code", t);
    // VOK / VBAD come after the fixed keys and before the optional ones (the 244 byte limit drops the optional ones first)
    TEST_ASSERT_TRUE(cf.find("bleWxFixedKeys(wdoc, meshcom_settings);") < cf.find("bleWxValidKeys(wdoc, svok, svbad);"));
    TEST_ASSERT_TRUE(cf.find("bleWxValidKeys(wdoc, svok, svbad);") < cf.find("bleWxOptionalKeys(wdoc, wxok_uv"));
    // the wind tick lives in esp32_main.cpp and is modelled in model_wind_tick
    pin(repo_slurp("src/esp32/esp32_main.cpp"), "src/esp32/esp32_main.cpp", "sensStamp(SENSQ_WIND, (uint32_t)millis());");
    // the stamp table is 11 x 4 bytes, no heap
    TEST_ASSERT_EQUAL_UINT32(44, (uint32_t)(sizeof(uint32_t) * SENSQ_N));
}

// ---------------------------------------------------------------------------------------------------------------
// pins of the modelled parts: the quoted statements must still be in the real files

static void pin(const std::string &src, const char *file, const char *text)
{
    std::string msg = std::string(file) + " no longer contains: " + text;
    TEST_ASSERT_TRUE_MESSAGE(src.find(text) != std::string::npos, msg.c_str());
}

static void test_model_pins(void)
{
    const std::string esp = repo_slurp("src/esp32/loop_actions_esp32.cpp"), nrf = repo_slurp("src/nrf52/loop_actions_nrf52.cpp");
    const std::string common = repo_slurp("src/loop_actions_common.cpp");
    for (const char *t : {"if(loopBMP390())", "meshcom_settings.node_press = getPress3();", "if(!aht20_found)", "meshcom_settings.node_temp = getTemp3();",
                          "node_temp_ok = temp_good;   // concept B.8: loopBMP390() delivered",
                          "const float qnh_bmp3 = qnhFromQfe((float)getPress3(), (float)getTemp3(), nodeAltNow());",
                          "meshcom_settings.node_press_asl = isfinite(qnh_bmp3) ? qnh_bmp3 : 0.0f;", "baroBaseEnsure();",
                          "meshcom_settings.node_press_alt = alt_bmp3;", "else if(bBMP3ON && bmp3_found)", "if(loopMCU811())", "meshcom_settings.node_co2 = geteCO2();",
                          "if(loopINA226())", "meshcom_settings.node_vbus = getvBUS();", "meshcom_settings.node_vshunt = getvSHUNT();",
                          "meshcom_settings.node_vcurrent = getvCURRENT();", "meshcom_settings.node_vpower = getvPOWER();"})
        pin(common, "src/loop_actions_common.cpp", t);
    // the shared action bodies live in one file only: no copy may come back into a platform file
    for (const char *t : {"loopBMP390()", "loopMCU811()", "loopINA226()"})
    {
        TEST_ASSERT_TRUE_MESSAGE(esp.find(t) == std::string::npos, t);
        TEST_ASSERT_TRUE_MESSAGE(nrf.find(t) == std::string::npos, t);
    }
    pin(esp, "src/esp32/loop_actions_esp32.cpp", "return bMCU811ON && mcu811_found;");
    pin(nrf, "src/nrf52/loop_actions_nrf52.cpp", "bool on = bMCU811ON && mcu811_found;");
    pin(esp, "src/esp32/loop_actions_esp32.cpp", "bool on = bINA226ON && ina226_found;");
    pin(nrf, "src/nrf52/loop_actions_nrf52.cpp", "bool on = bINA226ON;");
    pin(repo_slurp("src/loop_scheduler.cpp"), "src/loop_scheduler.cpp", "return bBMP3ON && bmp3_found;");
    const std::string sched = repo_slurp("src/loop_scheduler.cpp");
    const size_t a = sched.find("{ \"bmp3\""), b = sched.find("{ \"mcu811\""), c = sched.find("{ \"ina226\"");
    TEST_ASSERT_TRUE_MESSAGE(a != std::string::npos && a < b && b < c, "scheduler order bmp3, mcu811, ina226 changed");

    // the main loops: the order of the bodies and the setups
    const std::string em = repo_slurp("src/esp32/esp32_main.cpp"), nm = repo_slurp("src/nrf52/nrf52_main.cpp");
    pin(em, "src/esp32/esp32_main.cpp", "lreduction = sensorReadOneWire();");
    pin(em, "src/esp32/esp32_main.cpp", "if(bUVON && ltr390_found && (uint32_t)(millis() - uvTimeWait) >= POS_UV_READ_MS)");
    pin(em, "src/esp32/esp32_main.cpp", "sensorReadUv();");
    pin(em, "src/esp32/esp32_main.cpp", "if(bWINDON && windActive())");
    pin(em, "src/esp32/esp32_main.cpp", "float kmh = windKmh(pulses, seconds, meshcom_settings.node_wind_cal);");
    pin(em, "src/esp32/esp32_main.cpp", "wx_wind_last_kmh = kmh;");
    pin(em, "src/esp32/esp32_main.cpp", "wxMeanAdd(&wx_wind_mean, kmh);");
    pin(em, "src/esp32/esp32_main.cpp", "wxGustAdd(&wx_wind_gust, kmh);");
    pin(em, "src/esp32/esp32_main.cpp", "if(sensorBmxGroupPresent())");
    pin(em, "src/esp32/esp32_main.cpp", "lreduction = sensorReadBmxGroup();");
    pin(em, "src/esp32/esp32_main.cpp", "if(bBME680ON && bme680_found)");
    pin(em, "src/esp32/esp32_main.cpp", "getBME680();");
    pin(em, "src/esp32/esp32_main.cpp", "ltr390_found = ltr390Begin();");
    pin(nm, "src/nrf52/nrf52_main.cpp", "unsigned long lreduction = sensorReadOneWire();");
    pin(nm, "src/nrf52/nrf52_main.cpp", "lreduction = sensorReadBmxGroup();");
    pin(nm, "src/nrf52/nrf52_main.cpp", "getBME680();");
    pin(nm, "src/nrf52/nrf52_main.cpp", "if(bLPS33)");
    pin(nm, "src/nrf52/nrf52_main.cpp", "getPRESSURE();");
    // loop order of the main files: scheduler before the 1-Wire / BMx / BME680 bodies
    TEST_ASSERT_TRUE_MESSAGE(em.find("loopSchedulerRun(millis());") < em.find("lreduction = sensorReadOneWire();") &&
                                 em.find("lreduction = sensorReadOneWire();") < em.find("sensorReadUv();") && em.find("sensorReadUv();") < em.find("wxGustAdd(&wx_wind_gust, kmh);") &&
                                 em.find("wxGustAdd(&wx_wind_gust, kmh);") < em.find("lreduction = sensorReadBmxGroup();") && em.find("lreduction = sensorReadBmxGroup();") < em.rfind("getBME680();"),
                             "esp32_main.cpp: the order scheduler, 1-Wire, UV, wind, BMx group, BME680 changed");
    TEST_ASSERT_TRUE_MESSAGE(nm.find("loopSchedulerRun(millis());") < nm.find("getPRESSURE();") && nm.find("getPRESSURE();") < nm.find("unsigned long lreduction = sensorReadOneWire();") &&
                                 nm.find("unsigned long lreduction = sensorReadOneWire();") < nm.find("lreduction = sensorReadBmxGroup();") && nm.find("lreduction = sensorReadBmxGroup();") < nm.rfind("getBME680();"),
                             "nrf52_main.cpp: the order scheduler, LPS33, 1-Wire, BMx group, BME680 changed");
    // boot: the setups that exist. The nRF52 main has no setupSHT21 (not in the RAK4631 build)
    for (const char *t : {"setupBMX280(true);", "setupBMP390(true);", "setupAHT20(true);", "setupSHT21(true);", "setupMCU811();", "setupBME680();", "bootINA226();", "init_onewire_ds18();", "init_onewire_dht();"})
        pin(em, "src/esp32/esp32_main.cpp", t);
    for (const char *t : {"setupBMX280(true);", "setupBMP390(true);", "setupAHT20(true);", "setupMCU811();", "setupBME680();", "bootINA226();", "init_onewire_ds18();", "init_onewire_dht();"})
        pin(nm, "src/nrf52/nrf52_main.cpp", t);
    TEST_ASSERT_TRUE_MESSAGE(nm.find("setupSHT21(") == std::string::npos,
                             "nrf52_main.cpp now sets up the SHT21: update fw_boot and on_board");

    // LPS33 read body
    pin(nm, "src/nrf52/nrf52_main.cpp", "meshcom_settings.node_press = lps_fresh ? pressure.pressure : 0.0f;");
    pin(nm, "src/nrf52/nrf52_main.cpp", "const float lps_temp = temp.temperature + meshcom_settings.node_tempi_off;");
    pin(nm, "src/nrf52/nrf52_main.cpp", "node_temp_ok = temp_good;");
    pin(nm, "src/nrf52/nrf52_main.cpp", "const float qnh_lps = qnhFromQfe(pressure.pressure, lps_temp, nodeAltNow());");
    pin(nm, "src/nrf52/nrf52_main.cpp", "meshcom_settings.node_press_asl = qnh_good ? qnh_lps : 0.0f;");

    // nRF52 never reads the SHT21 in the shared body
    pin(repo_slurp("src/sensor_refresh.cpp"), "src/sensor_refresh.cpp", "#if defined(ENABLE_SHT21) && !defined(NRF52_SERIES)");

    // the call site that fills the builders (command code, --wx and --seset)
    const std::string cf = command_source();
    for (const char *t : {"bleWxFixedKeys(wdoc, meshcom_settings);", "wxok_uv = bUVON && wxMeanGet(&wx_uv_mean, &wxv_uv);", "wxok_ws = bWINDON && wxMeanGet(&wx_wind_mean, &wxv_ws);",
                          "wxok_wg = bWINDON && wxGustGet(&wx_wind_gust, &wxv_wg);", "bleWxOptionalKeys(wdoc, wxok_uv, wxv_uv, wxok_ws, wxv_ws, wxok_wg, wxv_wg);",
                          "sef.bme = bBMEON;", "sef.bmp = bBMPON;", "sef.bmp3 = bBMP3ON;", "sef.bmp3f = bmp3_found;", "sef.aht = bAHT20ON;", "sef.ahtf = aht20_found;",
                          "sef.bmxf = bmx_found;", "sef.b680 = bBME680ON;", "sef.f680 = bme680_found;", "sef.b811 = bMCU811ON;", "sef.f811 = mcu811_found;", "sef.ss = bSOFTSERON;",
                          "sef.lps33 = bLPS33;", "sef.ow = bONEWIRE;", "sef.owpin = meshcom_settings.node_owgpio;", "sef.owf = one_found;", "sef.userpin = ibt;",
                          "bleSensSE(sensdoc, sef);", "s1f.has_ina226 = true;", "s1f.ina226_found = ina226_found;", "s1f.shunt = meshcom_settings.node_shunt;",
                          "s1f.imax = meshcom_settings.node_imax;", "s1f.samp = meshcom_settings.node_isamp;", "s1f.b226 = bINA226ON;", "s1f.inatx = meshcom_settings.node_inatx;",
                          "s1f.sht = bSHT21ON;", "s1f.shtf = sht21_found;", "s1f.has_uvwind = true;", "s1f.uv = bUVON;", "s1f.uvf = ltr390_found;", "s1f.wind = bWINDON;",
                          "s1f.wind_pin = meshcom_settings.node_wind_pin;", "s1f.wind_cal = meshcom_settings.node_wind_cal;", "bleSensS1(sensdoc1, s1f);"})
        pin(cf, "the command code", t);
    pin(cf, "the command code", "#if defined(ESP32)\n    s1f.has_uvwind = true;");
    // order the app asks for the registers (Info.tsx: --info, --pos, --wx, --seset): W first, then SE and S1
    TEST_ASSERT_TRUE_MESSAGE(cf.find("bleSensSE(sensdoc, sef);") < cf.find("bleSensS1(sensdoc1, s1f);"), "SE is built after S1");
}

// the stub libraries follow the vendor source in .pio/libdeps: pin the two behaviours the findings rest on
static void test_vendor_behaviour_pins(void)
{
    std::string ccs;
    if (repo_try_slurp(".pio/libdeps/wiscore_rak4631/Adafruit CCS811 Library/Adafruit_CCS811.cpp", ccs))
    {
        TEST_ASSERT_TRUE_MESSAGE(ccs.find("if (_status.ERROR)\n      return buf[5];\n\n    else\n      return 0;") != std::string::npos, "CCS811 readData() no longer returns 0 on success");
    }
    std::string ina;
    if (repo_try_slurp(".pio/libdeps/wiscore_rak4631/INA226/INA226.cpp", ina))
    {
        TEST_ASSERT_TRUE_MESSAGE(ina.find("_error = -1;\n    return 0;") != std::string::npos, "INA226 _readRegister no longer returns 0 on a bus error");
        std::string h;
        TEST_ASSERT_TRUE(repo_try_slurp(".pio/libdeps/wiscore_rak4631/INA226/INA226.h", h));
        TEST_ASSERT_TRUE_MESSAGE(h.find("float    getCurrent_mA()      { return getCurrent()      * 1e3; };") != std::string::npos, "INA226 getCurrent_mA changed");
    }
    // the firmware side: 0 is success (APP-SENS-01, it was read as `i > 0` and a healthy sensor never gave a value)
    TEST_ASSERT_TRUE(repo_slurp("src/mcu811.cpp").find("uint8_t i = ccs.readData();") != std::string::npos);
    TEST_ASSERT_TRUE(repo_slurp("src/mcu811.cpp").find("if(i == 0)") != std::string::npos);
}

void setUp(void) {}
void tearDown(void) {}

// P-0547: the bus read succeeds, the values are nonsense. They must not reach node_temp / node_press; the last good
// values stay, and with no good value ever the temperature is marked as no reading.
static void test_out_of_range_is_no_reading(void)
{
    struct { float t, p; bool tOk, pOk; } v[] = {
        {-138.8f, 1540.0f, false, false},   // the report
        {-140.9f, 1313.0f, false, false},   // raw value 0 through the BMP280 formula (data sheet calibration)
        {-40.0f, 300.0f, true, true}, {85.0f, 1100.0f, true, true},
        {-40.1f, 1000.0f, false, false}, {85.1f, 1000.0f, false, false},
        {20.0f, 299.9f, true, false}, {20.0f, 1250.1f, true, false},
        {NAN, 1000.0f, false, false}, {20.0f, NAN, true, false},
    };
    for (Sn chip : {SN_BMP280, SN_BME280, SN_BME680, SN_BMP390})
        for (const auto &x : v)
            for (int seen : {0, 1})   // without and with a good reading before
            {
                Scn s;
                s.st[chip] = ST_VALID;
                fw_reset(s.b);
                stubs_apply(s, 1);
                meshcom_settings.node_tempi_off = 100.0f;   // the check comes before the correction
                fw_boot(s);
                const Ph good = phys_valid(chip);
                if (seen) { fw_round(s.b); }
                mc_test_bmx_temp = mc_test_bme680_temp = x.t; mc_test_bmp3_temp = x.t;
                mc_test_bmx_press_pa = mc_test_bme680_press_pa = x.p * 100.0f; mc_test_bmp3_press_pa = x.p * 100.0;
                fw_round(s.b);
                char at[80];
                snprintf(at, sizeof(at), "%s t=%.1f p=%.1f seen=%d", SN_NAME[chip], x.t, x.p, seen);
                TEST_ASSERT_EQUAL_MESSAGE(x.tOk || seen, node_temp_ok, at);
                if (x.tOk || seen)
                    TEST_ASSERT_FLOAT_WITHIN_MESSAGE(0.05f, (x.tOk ? x.t : (float)good.t) + 100.0f, meshcom_settings.node_temp, at);
                const float press = x.pOk ? x.p : seen ? (float)good.p : 0.0f;
                TEST_ASSERT_FLOAT_WITHIN_MESSAGE(0.1f, press, meshcom_settings.node_press, at);
            }
}

// The humidity is computed with the temperature of the same measurement: with a refused one it is no reading. The last
// good value stays, and with none before the field is 0 and not stamped.
static void test_refused_temperature_takes_the_humidity_along(void)
{
    for (Sn chip : {SN_BME280, SN_BME680})
        for (int seen : {0, 1})
        {
            Scn s;
            s.st[chip] = ST_VALID;
            fw_reset(s.b);
            stubs_apply(s, 1);
            fw_boot(s);
            const Ph good = phys_valid(chip);
            if (seen) { fw_round(s.b); }
            mc_test_bmx_temp = mc_test_bme680_temp = -140.9f;
            mc_test_bmx_hum = mc_test_bme680_hum = 77.0f;
            fw_round(s.b);
            TEST_ASSERT_FLOAT_WITHIN_MESSAGE(0.05f, seen ? (float)good.h : 0.0f, meshcom_settings.node_hum, SN_NAME[chip]);
        }
}

// F19: --bme on searched only 0x76 and --bmp on only 0x77, although the driver reads both chip types.
namespace techo { void setupBMX280(bool bNewStart); }   // bmx280.cpp with the T-Echo define, see techo_bmx.cpp

static const uint8_t ID_BMP280 = 0x58, ID_BME280 = 0x60, ID_BME680 = 0x61;

// ids at 0x76 / 0x77; 0 = nothing answers. A BMP390 answers, but has no BMx280 id at 0xD0 (id -1).
static void bmx_probe(void (*setup)(bool), bool bmeCmd, int at76, int at77)
{
    fw_reset(B_ESP32);
    stubs_default();
    mc_test_bmx_by_id = true;
    const int at[2] = {at76, at77};
    for (int i = 0; i < 2; i++)
    {
        mc_test_i2c_ack[0x76 + i] = at[i] != 0;
        mc_test_i2c_id[0x76 + i] = at[i] > 0 ? (uint8_t)at[i] : 0;
    }
    bBMEON = bmeCmd;
    bBMPON = !bmeCmd;
    setup(false);
}

static bool logged(const char *s) { return Serial.captured().find(s) != std::string::npos; }

static void test_bmx_found_at_either_address(void)
{
    for (bool bmeCmd : {true, false})
        for (int chip : {(int)ID_BMP280, (int)ID_BME280})
            for (int addr : {0x76, 0x77})
            {
                char at[64], line[64];
                snprintf(at, sizeof(at), "cmd=%s chip=%02X addr=%02X", bmeCmd ? "bme" : "bmp", chip, addr);
                bmx_probe(setupBMX280, bmeCmd, addr == 0x76 ? chip : 0, addr == 0x77 ? chip : 0);
                TEST_ASSERT_TRUE_MESSAGE(bmx_found, at);
                TEST_ASSERT_EQUAL_MESSAGE(chip == ID_BME280, bmx_is_bme, at);
                snprintf(line, sizeof(line), "wx.sensor chip=%s i2c=%02X", chip == ID_BME280 ? "bme280" : "bmp280", addr);
                TEST_ASSERT_TRUE_MESSAGE(logged(line), at);
                // later register access goes to the address in use
                memset(mc_test_i2c_writes, 0, sizeof(mc_test_i2c_writes));
                loopBMX280();
                TEST_ASSERT_TRUE_MESSAGE(mc_test_i2c_writes[addr] > 0, at);
                TEST_ASSERT_EQUAL_MESSAGE(0, mc_test_i2c_writes[addr ^ 1], at);
            }
}

static void test_bmx_configured_address_first(void)
{
    bmx_probe(setupBMX280, true, ID_BME280, ID_BMP280);
    TEST_ASSERT_TRUE(logged("wx.sensor chip=bme280 i2c=76"));
    bmx_probe(setupBMX280, false, ID_BME280, ID_BMP280);
    TEST_ASSERT_TRUE(logged("wx.sensor chip=bmp280 i2c=77"));
    // T-Echo: both commands start at 0x77
    bmx_probe(techo::setupBMX280, true, ID_BMP280, ID_BME280);
    TEST_ASSERT_TRUE(logged("wx.sensor chip=bme280 i2c=77"));
    bmx_probe(techo::setupBMX280, true, ID_BME280, 0);
    TEST_ASSERT_TRUE(logged("wx.sensor chip=bme280 i2c=76"));
}

static void test_bmx_none_and_foreign_chip(void)
{
    bmx_probe(setupBMX280, true, 0, 0);
    TEST_ASSERT_FALSE(bmx_found);
    TEST_ASSERT_TRUE(logged("wx.fail chip=bmx280 why=init i2c=76"));
    TEST_ASSERT_TRUE(logged("wx.fail chip=bmx280 why=init i2c=77"));
    bmx_probe(setupBMX280, false, 0, 0);
    TEST_ASSERT_TRUE(logged("wx.fail chip=bmx280 why=init i2c=77"));
    TEST_ASSERT_TRUE(logged("wx.fail chip=bmx280 why=init i2c=76"));

    // BME680 and BMP390 at either side: rejected by chip id, never written to (no reset)
    for (int foreign : {(int)ID_BME680, -1})
        for (bool bmeCmd : {true, false})
            for (int addr : {0x76, 0x77})
            {
                bmx_probe(setupBMX280, bmeCmd, addr == 0x76 ? foreign : 0, addr == 0x77 ? foreign : 0);
                TEST_ASSERT_FALSE(bmx_found);
                TEST_ASSERT_EQUAL(0, mc_test_i2c_writes[addr]);
            }

    // --bmp on, --390 BMP390 at 0x77, BME280 at 0x76
    bmx_probe(setupBMX280, false, ID_BME280, -1);
    TEST_ASSERT_TRUE(logged("wx.sensor chip=bme280 i2c=76"));
    TEST_ASSERT_EQUAL(0, mc_test_i2c_writes[0x77]);
}

// F11: a BME680 that stops answering is logged once until the next good read (before: on every loop pass)
static int count_logged(const char *s)
{
    int n = 0;
    for (size_t at = Serial.captured().find(s); at != std::string::npos; at = Serial.captured().find(s, at + 1))
        n++;
    return n;
}

static void test_f11_bme680_dead_logs_once(void)
{
    boot_one(SN_BME680);
    mc_test_bme680_ok = false;
    Serial.clear();
    for (int i = 0; i < 5; i++) getBME680();
    TEST_ASSERT_EQUAL_MESSAGE(1, count_logged("wx.fail chip=bme680 why=read"), "one line per failure");
    mc_test_bme680_ok = true;
    getBME680();
    mc_test_bme680_ok = false;
    Serial.clear();
    for (int i = 0; i < 3; i++) getBME680();
    TEST_ASSERT_EQUAL_MESSAGE(1, count_logged("wx.fail chip=bme680 why=read"), "a new failure after a good read is logged again");
}

static void test_f11_loops_share_the_delay_rule(void)
{
    for (const char *f : {"src/esp32/esp32_main.cpp", "src/nrf52/nrf52_main.cpp"})
        pin(repo_slurp(f), f, "delay_bme680 = bme680NextDelay(bme680_get_endTime(), millis());");
    // a start that failed also ages the values: getBME680() is not reached while the chip stays silent
    const std::string b = repo_slurp("src/bme680.cpp");
    const size_t fn = b.find("bme680_get_endTime()\n{"), end = b.find("void getBME680()");
    TEST_ASSERT_TRUE(fn != std::string::npos && fn < end);
    TEST_ASSERT_TRUE_MESSAGE(b.substr(fn, end - fn).find("bme680ReadFailed();") != std::string::npos, "failed start must log and age");
}

// the delay of both loops: wait after a failed start (end 0) at any uptime, signed difference across the wrap
static void test_f11_next_delay(void)
{
    for (uint32_t now : {0u, 1000u, 0x80000000u, 0x90000000u, 0xFFFFFFF0u})
        TEST_ASSERT_EQUAL_INT(BME680_RETRY_MS, bme680NextDelay(0, now));
    TEST_ASSERT_EQUAL_INT(190, bme680NextDelay(1190, 1000));
    TEST_ASSERT_EQUAL_INT(190, bme680NextDelay(174u, 0xFFFFFFF0u));   // end time behind the wrap
    TEST_ASSERT_TRUE(bme680NextDelay(1000, 61000) <= 0);              // a measurement already done: read at once
}

// F2: a sensor that stops answering must not keep its values as current; past SENS_VALID_MS they are "no value"
static void expect_dead_values(Sn x, bool hum, bool gas)
{
    boot_one(x);
    round_at(x, ST_VALID, T_ROUND1);
    TEST_ASSERT_TRUE(node_temp_ok);
    TEST_ASSERT_TRUE(meshcom_settings.node_press > 0.0f && meshcom_settings.node_press_asl > 0.0f);
    meshcom_settings.node_press_alt = 123;   // no base altitude in this set: plant a value and its stamp
    sensStamp(SENSQ_ALT, T_ROUND1);
    round_at(x, ST_FAILED, T_ROUND1 + 60000);
    TEST_ASSERT_TRUE_MESSAGE(node_temp_ok, "inside the limit the last good value stays");
    TEST_ASSERT_TRUE(meshcom_settings.node_press > 0.0f && meshcom_settings.node_press_asl > 0.0f);
    round_at(x, ST_FAILED, T_ROUND1 + 240000);
    TEST_ASSERT_FALSE_MESSAGE(node_temp_ok, "dead sensor: temperature still flagged as a reading");
    TEST_ASSERT_EQUAL_FLOAT_MESSAGE(0.0f, meshcom_settings.node_press, "dead sensor: pressure");
    TEST_ASSERT_EQUAL_FLOAT_MESSAGE(0.0f, meshcom_settings.node_press_asl, "dead sensor: QNH");
    TEST_ASSERT_EQUAL_MESSAGE(0, meshcom_settings.node_press_alt, "dead sensor: pressure altitude");
    if (hum) TEST_ASSERT_EQUAL_FLOAT_MESSAGE(0.0f, meshcom_settings.node_hum, "dead sensor: humidity");
    if (gas) TEST_ASSERT_EQUAL_FLOAT_MESSAGE(0.0f, meshcom_settings.node_gas_res, "dead sensor: gas");
    round_at(x, ST_VALID, T_ROUND1 + 300000);
    TEST_ASSERT_TRUE_MESSAGE(node_temp_ok && meshcom_settings.node_press > 0.0f, "recovery");
}

static void test_f2_dead_bmp280(void) { expect_dead_values(SN_BMP280, false, false); }
static void test_f2_dead_bme280(void) { expect_dead_values(SN_BME280, true, false); }
static void test_f2_dead_bmp390(void)
{
    expect_dead_values(SN_BMP390, false, false);   // modelled body, the real one is pinned:
    pin(repo_slurp("src/loop_actions_common.cpp"), "src/loop_actions_common.cpp", "sensDropStale(");
}
static void test_f2_dead_bme680(void) { expect_dead_values(SN_BME680, true, true); }

static void test_f2_dead_lps33(void)
{
    boot_one(SN_LPS33, false);
    round_at(SN_LPS33, ST_VALID, T_ROUND1, false);
    TEST_ASSERT_TRUE(node_temp_ok && meshcom_settings.node_press > 0.0f);
    round_at(SN_LPS33, ST_FAILED, T_ROUND1 + 240000, false);   // the library keeps returning the last registers
    TEST_ASSERT_FALSE_MESSAGE(node_temp_ok, "dead LPS: temperature still flagged as a reading");
    TEST_ASSERT_EQUAL_FLOAT_MESSAGE(0.0f, meshcom_settings.node_press, "dead LPS: pressure");
    TEST_ASSERT_EQUAL_FLOAT_MESSAGE(0.0f, meshcom_settings.node_press_asl, "dead LPS: QNH");
    // modelled read, the real one is pinned:
    const std::string nm = repo_slurp("src/nrf52/nrf52_main.cpp");
    for (const char *t : {"meshcom_settings.node_press = lps_fresh ? pressure.pressure : 0.0f;", "node_temp_ok = temp_good;",
                          "meshcom_settings.node_press_asl = qnh_good ? qnh_lps : 0.0f;"})
        pin(nm, "src/nrf52/nrf52_main.cpp", t);
}

// the SHTC3 of the RAK4631 writes humidity too: without a stamp a dead BME280 would zero it
static void test_f2_shtc3_humidity_is_stamped(void)
{
    const std::string nm = repo_slurp("src/nrf52/nrf52_main.cpp");
    const size_t a = nm.find("void getTEMP(void)\n{"), b = nm.find("void getPRESSURE(void)\n{");
    TEST_ASSERT_TRUE(a != std::string::npos && a < b);
    TEST_ASSERT_TRUE_MESSAGE(nm.substr(a, b - a).find("sensStamp(SENSQ_HUM") != std::string::npos, "SHTC3 humidity not stamped");
}

// what no dead sensor delivered stays: injected values (external UDP writes no stamp), another good sensor, a running measurement
static void test_f2_other_values_survive(void)
{
    for (St st : {ST_ABSENT, ST_MISSING})
    {
        Scn s = mk(B_ESP32, "case");
        s.st[SN_BME280] = st;
        s.st[SN_BMP390] = st;
        fw_reset(s.b);
        stubs_apply(s, 1);
        fw_boot(s);
        meshcom_settings.node_temp = 11; node_temp_ok = true;
        meshcom_settings.node_hum = 22; meshcom_settings.node_press = 33; meshcom_settings.node_press_asl = 44;
        meshcom_settings.node_press_alt = 55; meshcom_settings.node_gas_res = 66;
        for (unsigned long t : {T_ROUND1, T_ROUND1 + 600000})
        {
            mc_test_set_millis(t);
            fw_round(s.b);
        }
        TEST_ASSERT_TRUE(node_temp_ok);
        TEST_ASSERT_EQUAL_FLOAT(11, meshcom_settings.node_temp);
        TEST_ASSERT_EQUAL_FLOAT(22, meshcom_settings.node_hum);
        TEST_ASSERT_EQUAL_FLOAT(33, meshcom_settings.node_press);
        TEST_ASSERT_EQUAL_FLOAT(44, meshcom_settings.node_press_asl);
        TEST_ASSERT_EQUAL(55, meshcom_settings.node_press_alt);
        TEST_ASSERT_EQUAL_FLOAT(66, meshcom_settings.node_gas_res);
    }

    // a DHT keeps delivering temperature and humidity beside a dead BME280
    Scn s = mk(B_ESP32, "case");
    s.st[SN_BME280] = ST_VALID;
    s.st[SN_DHT] = ST_VALID;
    fw_reset(s.b);
    stubs_apply(s, 1);
    fw_boot(s);
    mc_test_set_millis(T_ROUND1);
    fw_round(s.b);
    s.st[SN_BME280] = ST_FAILED;
    stubs_apply(s, 2);
    mc_test_set_millis(T_ROUND1 + 240000);
    fw_round(s.b);
    TEST_ASSERT_TRUE(node_temp_ok);
    TEST_ASSERT_EQUAL_FLOAT((float)phys_valid(SN_DHT).h, meshcom_settings.node_hum);

    // a healthy BME280: the start pass returns false like a failure and must change nothing
    boot_one(SN_BME280);
    round_at(SN_BME280, ST_VALID, T_ROUND1);
    mc_test_set_millis(T_ROUND1 + 60000);
    (void)sensorReadBmxGroup();
    TEST_ASSERT_TRUE(node_temp_ok);
    TEST_ASSERT_EQUAL_FLOAT((float)phys_valid(SN_BME280).p, meshcom_settings.node_press);
}

// F2 with F21: once the values of a dead sensor are dropped, external UDP may supply them; the next pass keeps them
static void test_f2_injected_after_drop_stays(void)
{
    boot_one(SN_BME280);
    round_at(SN_BME280, ST_VALID, T_ROUND1);
    round_at(SN_BME280, ST_FAILED, T_ROUND1 + 240000);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, meshcom_settings.node_press);
    meshcom_settings.node_temp = 11; node_temp_ok = true;
    meshcom_settings.node_hum = 22; meshcom_settings.node_press = 33; meshcom_settings.node_press_asl = 44;
    round_at(SN_BME280, ST_FAILED, T_ROUND1 + 300000);
    TEST_ASSERT_TRUE(node_temp_ok);
    TEST_ASSERT_EQUAL_FLOAT(22, meshcom_settings.node_hum);
    TEST_ASSERT_EQUAL_FLOAT(33, meshcom_settings.node_press);
    TEST_ASSERT_EQUAL_FLOAT(44, meshcom_settings.node_press_asl);
    // a good read starts a new episode: the next failure drops again
    round_at(SN_BME280, ST_VALID, T_ROUND1 + 360000);
    round_at(SN_BME280, ST_FAILED, T_ROUND1 + 600000);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, meshcom_settings.node_press);
}

// a value from external UDP replaces that of a dead sensor: no later failed read may wipe it, a good read takes over
static void inject(SensQ q) { *sensExternal() |= SENS_BIT(q); }

static void test_f21_external_value_survives_a_dead_sensor(void)
{
    // accepted after the 180 s limit, but before the first failed read that would drop the old value
    boot_one(SN_BME280);
    round_at(SN_BME280, ST_VALID, T_ROUND1);
    meshcom_settings.node_temp = 11; node_temp_ok = true; inject(SENSQ_TEMP);
    meshcom_settings.node_press = 33; inject(SENSQ_PRES);
    round_at(SN_BME280, ST_FAILED, T_ROUND1 + 239000);
    TEST_ASSERT_TRUE(node_temp_ok);
    TEST_ASSERT_EQUAL_FLOAT(33, meshcom_settings.node_press);
    TEST_ASSERT_EQUAL_FLOAT(0, meshcom_settings.node_hum);   // not supplied: dropped
    round_at(SN_BME280, ST_VALID, T_ROUND1 + 300000);
    TEST_ASSERT_EQUAL_HEX16(0, *sensExternal());
    TEST_ASSERT_TRUE(meshcom_settings.node_press > 900);

    // AHT20 and LPS33 reset their values on every failed read, not once
    boot_one(SN_AHT20);
    round_at(SN_AHT20, ST_VALID, T_ROUND1);
    round_at(SN_AHT20, ST_FAILED, T_ROUND1 + 240000);
    TEST_ASSERT_FALSE(node_temp_ok);
    TEST_ASSERT_EQUAL_FLOAT(0, meshcom_settings.node_hum);
    meshcom_settings.node_temp = 11; node_temp_ok = true; inject(SENSQ_TEMP);
    round_at(SN_AHT20, ST_FAILED, T_ROUND1 + 300000);
    TEST_ASSERT_TRUE(node_temp_ok);

    boot_one(SN_LPS33, false);
    round_at(SN_LPS33, ST_VALID, T_ROUND1, false);
    round_at(SN_LPS33, ST_FAILED, T_ROUND1 + 240000, false);
    meshcom_settings.node_press = 33; inject(SENSQ_PRES);
    meshcom_settings.node_temp = 11; node_temp_ok = true; inject(SENSQ_TEMP);
    round_at(SN_LPS33, ST_FAILED, T_ROUND1 + 300000, false);
    TEST_ASSERT_EQUAL_FLOAT(33, meshcom_settings.node_press);
    TEST_ASSERT_TRUE(node_temp_ok);
}

int main(int, char **)
{
    const char *ns = getenv("MC_APP_SENS_NOSTAMP");   // failing-before evidence: the rule against firmware without stamps
    g_nostamp = ns && *ns && strcmp(ns, "0") != 0;
    UNITY_BEGIN();
    RUN_TEST(test_model_pins);
    RUN_TEST(test_vendor_behaviour_pins);
    RUN_TEST(test_scenarios_do_not_depend_on_the_order);
    RUN_TEST(test_rules_hold_on_every_scenario);
    RUN_TEST(test_no_key_dropped_by_the_limit);
    RUN_TEST(test_golden_esp32);
    RUN_TEST(test_golden_nrf52);
    RUN_TEST(test_golden_findings);
    RUN_TEST(test_validity_rule_pure);
    RUN_TEST(test_validity_missed_reads_and_recovery);
    RUN_TEST(test_ina226_switch_over_a_restart);
    RUN_TEST(test_validity_ina226_bus_fault_vs_real_zero);
    RUN_TEST(test_validity_boot_phase);
    RUN_TEST(test_validity_millis_wrap);
    RUN_TEST(test_validity_two_sensors_one_fails);
    RUN_TEST(test_validity_pins);
    RUN_TEST(test_out_of_range_is_no_reading);
    RUN_TEST(test_refused_temperature_takes_the_humidity_along);
    RUN_TEST(test_bmx_found_at_either_address);
    RUN_TEST(test_bmx_configured_address_first);
    RUN_TEST(test_bmx_none_and_foreign_chip);
    RUN_TEST(test_f11_bme680_dead_logs_once);
    RUN_TEST(test_f11_loops_share_the_delay_rule);
    RUN_TEST(test_f11_next_delay);
    RUN_TEST(test_f2_dead_bmp280);
    RUN_TEST(test_f2_dead_bme280);
    RUN_TEST(test_f2_dead_bmp390);
    RUN_TEST(test_f2_dead_bme680);
    RUN_TEST(test_f2_dead_lps33);
    RUN_TEST(test_f2_shtc3_humidity_is_stamped);
    RUN_TEST(test_f2_other_values_survive);
    RUN_TEST(test_f2_injected_after_drop_stays);
    RUN_TEST(test_f21_external_value_survives_a_dead_sensor);
    return UNITY_END();
}
