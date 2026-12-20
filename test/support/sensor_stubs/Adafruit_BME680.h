// Adafruit_BME680 stub (APP-SENS-01): begin() fails when the chip is absent, endReading() fails with
// mc_test_bme680_ok = false (the library returns false) and else leaves the planted raw values (pressure in Pa,
// gas resistance in Ohm) in the public members.
#pragma once

#include <Wire.h>
#include <cstdint>

#define BME680_OS_8X 4
#define BME680_OS_2X 2
#define BME680_OS_4X 3
#define BME680_FILTER_SIZE_3 2

inline bool mc_test_bme680_present = true;
inline bool mc_test_bme680_ok = true;
inline float mc_test_bme680_temp = 0.0f;
inline float mc_test_bme680_hum = 0.0f;
inline float mc_test_bme680_press_pa = 0.0f;
inline float mc_test_bme680_gas_ohm = 0.0f;

class Adafruit_BME680
{
public:
    bool begin(uint8_t = 0x77, bool = true) { return mc_test_bme680_present; }
    bool setTemperatureOversampling(uint8_t) { return true; }
    bool setHumidityOversampling(uint8_t) { return true; }
    bool setPressureOversampling(uint8_t) { return true; }
    bool setIIRFilterSize(uint8_t) { return true; }
    bool setGasHeater(uint16_t, uint16_t) { return true; }
    uint32_t beginReading() { return 150; }
    bool endReading()
    {
        if (!mc_test_bme680_ok)
            return false;
        temperature = mc_test_bme680_temp;
        humidity = mc_test_bme680_hum;
        pressure = mc_test_bme680_press_pa;
        gas_resistance = mc_test_bme680_gas_ohm;
        return true;
    }
    float temperature = 0.0f, pressure = 0.0f, humidity = 0.0f, gas_resistance = 0.0f;
};
