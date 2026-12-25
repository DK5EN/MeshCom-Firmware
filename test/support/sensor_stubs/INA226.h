// INA226 stub (RobTillaart/INA226, APP-SENS-01). Vendor behaviour in .pio/libdeps: _readRegister() returns 0 when the
// bus access fails, so every getter returns 0 (no NaN, no error flag the firmware looks at). mc_test_ina_ok = false
// is that bus fault; the planted values are bus V, shunt mV, current mA, power mW.
#pragma once

#include <cstdint>

#define INA226_ERR_NONE 0x0000
#define INA226_1024_SAMPLES 7

inline bool mc_test_ina_present = true;
inline bool mc_test_ina_ok = true;
inline float mc_test_ina_bus_v = 0.0f, mc_test_ina_shunt_mv = 0.0f, mc_test_ina_current_ma = 0.0f, mc_test_ina_power_mw = 0.0f;

class INA226
{
public:
    explicit INA226(uint8_t) {}
    bool begin() { return mc_test_ina_present; }
    int setMaxCurrentShunt(float, float, bool = true) { return INA226_ERR_NONE; }
    bool setAverage(uint8_t) { return true; }
    bool setShuntVoltageConversionTime(uint8_t) { return true; }
    bool setBusVoltageConversionTime(uint8_t) { return true; }
    float getBusVoltage() { return mc_test_ina_ok ? mc_test_ina_bus_v : 0.0f; }
    float getShuntVoltage_mV() { return mc_test_ina_ok ? mc_test_ina_shunt_mv : 0.0f; }
    float getCurrent_mA() { return mc_test_ina_ok ? mc_test_ina_current_ma : 0.0f; }
    float getPower_mW() { return mc_test_ina_ok ? mc_test_ina_power_mw : 0.0f; }
    int getLastError() { return mc_test_ina_ok ? 0 : -1; }   // vendor: _error = -1 / -2 on a failed bus access, cleared by the read
};
