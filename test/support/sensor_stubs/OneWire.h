// OneWire stub for the native sensor envs. Default: an empty bus (the DS18B20 path only has to compile). APP-SENS-01:
// mc_test_ow_present puts one DS18B20 on the bus: search() returns its ROM once per search, the Read Scratchpad
// command (0xBE) yields the 9 scratchpad bytes for mc_test_ow_temp (12 bit, 1/16 deg C); mc_test_ow_crc_ok = false
// corrupts the scratchpad CRC as a noisy line does.
#pragma once

#include <cstdint>

inline bool mc_test_ow_present = false;
inline bool mc_test_ow_crc_ok = true;
inline float mc_test_ow_temp = 0.0f;

class OneWire
{
public:
    void begin(uint8_t) {}
    uint8_t search(uint8_t *a)
    {
        if (!mc_test_ow_present || searched_)
            return 0;
        searched_ = true;
        a[0] = 0x28;
        for (int i = 1; i < 7; i++)
            a[i] = (uint8_t)(0x10 + i);
        a[7] = crc8(a, 7);
        return 1;
    }
    void reset_search() { searched_ = false; }
    uint8_t reset() { return mc_test_ow_present ? 1 : 0; }
    void select(const uint8_t *) {}
    void write(uint8_t cmd, uint8_t = 0)
    {
        if (cmd == 0xBE)
            build();
    }
    uint8_t read() { return rd_ < 9 ? pad_[rd_++] : 0xFF; }
    static uint8_t crc8(const uint8_t *addr, uint8_t len)
    {
        uint8_t crc = 0;
        while (len--)
        {
            uint8_t inbyte = *addr++;
            for (uint8_t i = 8; i; i--)
            {
                uint8_t mix = (crc ^ inbyte) & 0x01;
                crc >>= 1;
                if (mix)
                    crc ^= 0x8C;
                inbyte >>= 1;
            }
        }
        return crc;
    }

private:
    void build()
    {
        const int16_t raw = (int16_t)(mc_test_ow_temp * 16.0f + (mc_test_ow_temp < 0 ? -0.5f : 0.5f));
        pad_[0] = (uint8_t)(raw & 0xFF);
        pad_[1] = (uint8_t)((raw >> 8) & 0xFF);
        pad_[2] = 0x4B; pad_[3] = 0x46; pad_[4] = 0x7F; pad_[5] = 0xFF; pad_[6] = 0x0C; pad_[7] = 0x10;
        pad_[8] = crc8(pad_, 8);
        if (!mc_test_ow_crc_ok)
            pad_[8] ^= 0x5A;
        rd_ = 0;
    }
    bool searched_ = false;
    uint8_t pad_[9] = {};
    uint8_t rd_ = 0;
};
