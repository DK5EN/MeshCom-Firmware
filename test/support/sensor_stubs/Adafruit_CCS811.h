// Adafruit_CCS811 stub (APP-SENS-01), semantics of the vendor source in .pio/libdeps (Adafruit CCS811 v1.1.x):
// readData() returns 0 on SUCCESS and the error code (>0) when the chip flags an error; it returns 0 as well when
// no data is available. available() is the data-ready bit. The eCO2 / TVOC getters return the last frame read.
#pragma once

#include <Wire.h>
#include <cstdint>

inline bool mc_test_ccs_present = true;
inline bool mc_test_ccs_available = true;
inline uint8_t mc_test_ccs_error = 0;       // != 0: the chip flags an error and readData() returns this code
inline uint16_t mc_test_ccs_eco2 = 0;
inline uint16_t mc_test_ccs_tvoc = 0;

class Adafruit_CCS811
{
public:
    bool begin(uint8_t = 0x5A, TwoWire * = nullptr) { return mc_test_ccs_present; }
    bool available() { return mc_test_ccs_available; }
    double calculateTemperature() { return 25.0; }
    void setTempOffset(float) {}
    uint8_t readData()
    {
        if (!available())
            return 0;
        eco2_ = mc_test_ccs_eco2;
        tvoc_ = mc_test_ccs_tvoc;
        return mc_test_ccs_error;
    }
    uint16_t geteCO2() { return eco2_; }
    uint16_t getTVOC() { return tvoc_; }

private:
    uint16_t eco2_ = 0, tvoc_ = 0;
};
