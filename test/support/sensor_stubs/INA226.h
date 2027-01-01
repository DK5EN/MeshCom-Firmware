// INA226 stub (RobTillaart/INA226, APP-SENS-01). Vendor behaviour in .pio/libdeps: _readRegister() returns 0 when the
// bus access fails, so every getter returns 0 (no NaN, no error flag the firmware looks at). mc_test_ina_ok = false
// is that bus fault; the planted values are bus V, shunt mV, current mA, power mW.
// INA226-ADDR-01: a suite can put chips on a fake bus with mc_test_ina_ack / mc_test_ina_reg. Without the hooks a
// genuine TI INA226 answers at every address while mc_test_ina_present is set.
#pragma once

#include <cstdint>

#define INA226_ERR_NONE 0x0000
#define INA226_1024_SAMPLES 7

inline bool mc_test_ina_present = true;
inline bool mc_test_ina_ok = true;
inline float mc_test_ina_bus_v = 0.0f, mc_test_ina_shunt_mv = 0.0f, mc_test_ina_current_ma = 0.0f, mc_test_ina_power_mw = 0.0f;

inline bool (*mc_test_ina_ack)(uint8_t addr) = nullptr;
inline bool (*mc_test_ina_reg)(uint8_t addr, uint8_t reg, uint16_t *val) = nullptr;   // false = the read NACKs
inline uint8_t mc_test_ina_setup_addr = 0;   // address of the last setMaxCurrentShunt()
inline int mc_test_ina_setups = 0;

class INA226
{
public:
    explicit INA226(uint8_t addr) : addr_(addr) {}
    bool begin() { return mc_test_ina_ack ? mc_test_ina_ack(addr_) : mc_test_ina_present; }
    uint16_t getRegister(uint8_t reg)
    {
        uint16_t val = 0;
        bool ok;
        if (mc_test_ina_reg)
            ok = mc_test_ina_reg(addr_, reg, &val);
        else
        {
            ok = mc_test_ina_present;
            val = reg == 0x00 ? 0x4127 : reg == 0xFE ? 0x5449 : reg == 0xFF ? 0x2260 : 0;
        }
        err_ = ok ? 0 : -1;
        return ok ? val : 0;
    }
    int setMaxCurrentShunt(float, float, bool = true)
    {
        mc_test_ina_setup_addr = addr_;
        mc_test_ina_setups++;
        return INA226_ERR_NONE;
    }
    bool setAverage(uint8_t) { return true; }
    bool setShuntVoltageConversionTime(uint8_t) { return true; }
    bool setBusVoltageConversionTime(uint8_t) { return true; }
    float getBusVoltage() { return value(mc_test_ina_bus_v); }
    float getShuntVoltage_mV() { return value(mc_test_ina_shunt_mv); }
    float getCurrent_mA() { return value(mc_test_ina_current_ma); }
    float getPower_mW() { return value(mc_test_ina_power_mw); }
    int getLastError() { return err_; }   // vendor: _error = -1 / -2 on a failed bus access, cleared by the read

private:
    float value(float v)
    {
        err_ = mc_test_ina_ok ? 0 : -1;
        return mc_test_ina_ok ? v : 0.0f;
    }

    uint8_t addr_;
    int err_ = 0;
};
