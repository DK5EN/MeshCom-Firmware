// BMx280MI stub (APP-SENS-01): the interface the firmware's BMx280Wire subclass needs. begin()/measure()/hasValue()
// go through the subclass' register functions, so a bus fault (NACK at the chip address, see Wire.h) sets the
// driver's io_ok_ flag exactly as on the hardware. Values are the raw readings the test planted (Pa for pressure).
#pragma once

#include <cmath>
#include <cstdint>

inline bool mc_test_bmx_present = true;     // begin() finds the chip
inline bool mc_test_bmx_is_bme = false;     // BME280 (has humidity) or BMP280
inline bool mc_test_bmx_measure_ok = true;  // measure() starts a conversion
inline bool mc_test_bmx_has_value = true;   // hasValue() reports a finished conversion
inline float mc_test_bmx_temp = 0.0f;
inline float mc_test_bmx_press_pa = 0.0f;
inline float mc_test_bmx_hum = 0.0f;
// true: begin() reads the chip id (register 0xD0) over the bus and rejects anything but BMP280 (0x58) / BME280
// (0x60) before any write, as BMx280MI::begin() does; present / is_bme above are then ignored.
inline bool mc_test_bmx_by_id = false;

class BMx280MI
{
public:
    enum Bmx280_osrs_h_t { OSRS_H_x16 = 0b101 };
    enum Bmx280_osrs_p_t { OSRS_P_x16 = 0b101 };
    enum Bmx280_osrs_t_t { OSRS_T_x16 = 0b101 };

    virtual ~BMx280MI() {}
    bool begin()
    {
        if (!beginInterface())
            return false;
        if (!mc_test_bmx_by_id)
            return mc_test_bmx_present;
        id_ = readRegister(0xD0);
        return id_ == 0x58 || id_ == 0x60;
    }
    void resetToDefaults() { writeRegister(0xE0, 0xB6); }
    void writeOversamplingPressure(Bmx280_osrs_p_t) {}
    void writeOversamplingTemperature(Bmx280_osrs_t_t) {}
    void writeOversamplingHumidity(Bmx280_osrs_h_t) {}
    bool isBME280() { return mc_test_bmx_by_id ? id_ == 0x60 : mc_test_bmx_is_bme; }
    bool measure()
    {
        writeRegister(0xF4, 0x25);
        return mc_test_bmx_measure_ok;
    }
    bool hasValue()
    {
        (void)readRegister(0xF3);   // status register: a bus fault shows up here
        return mc_test_bmx_has_value;
    }
    float getTemperature() { return mc_test_bmx_temp; }
    float getPressure() { return mc_test_bmx_press_pa; }
    float getHumidity() { return mc_test_bmx_hum; }

private:
    uint8_t id_ = 0;
    virtual bool beginInterface() = 0;
    virtual uint8_t readRegister(uint8_t reg) = 0;
    virtual uint32_t readRegisterBurst(uint8_t reg, uint8_t length) = 0;
    virtual void writeRegister(uint8_t reg, uint8_t data) = 0;
};
