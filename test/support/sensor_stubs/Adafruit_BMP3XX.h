// Adafruit_BMP3XX stub (APP-SENS-01): performReading() succeeds (mc_test_bmp3_ok) and leaves the planted raw
// temperature (deg C) and pressure (Pa) in the public members, as the library does; begin_I2C() fails when the chip is absent.
#pragma once

#include <Wire.h>
#include <cstdint>

#define BMP3_OVERSAMPLING_8X 3
#define BMP3_OVERSAMPLING_4X 2
#define BMP3_IIR_FILTER_COEFF_3 2
#define BMP3_ODR_50_HZ 2

inline bool mc_test_bmp3_present = true;
inline bool mc_test_bmp3_ok = true;
inline double mc_test_bmp3_temp = 0.0;
inline double mc_test_bmp3_press_pa = 0.0;

class Adafruit_BMP3XX
{
public:
    bool begin_I2C(uint8_t = 0x77, TwoWire * = nullptr) { return mc_test_bmp3_present; }
    bool setTemperatureOversampling(uint8_t) { return true; }
    bool setPressureOversampling(uint8_t) { return true; }
    bool setIIRFilterCoeff(uint8_t) { return true; }
    bool setOutputDataRate(uint8_t) { return true; }
    bool performReading()
    {
        if (!mc_test_bmp3_ok)
            return false;
        temperature = mc_test_bmp3_temp;
        pressure = mc_test_bmp3_press_pa;
        return true;
    }
    double temperature = 0.0;
    double pressure = 0.0;
};
