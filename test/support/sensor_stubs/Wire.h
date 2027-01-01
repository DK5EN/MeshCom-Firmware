// Wire stub for the native sensor envs. The sensor TUs pass &Wire to the driver libraries, reset the bus on
// MC_I2C_NEEDS_BUS_RESET boards, and the LTR390 driver and the BMx280 register shim talk to it directly.
// A small bus model: an address answers (mc_test_i2c_ack[addr]) or NACKs; the LTR390 at 0x53 has the registers the
// driver reads (part id, status, UVS data), driven by mc_test_ltr_ready / mc_test_ltr_raw. Every other address
// returns zero bytes. APP-SENS-01: this is what makes "sensor failed" a bus fault as on the hardware.
#pragma once

#include <cstddef>
#include <cstdint>

inline bool mc_test_i2c_ack[128] = {};   // false = the address NACKs (no device, or the device failed)
inline bool mc_test_ltr_ready = true;    // LTR390 MAIN_STATUS data-ready bit
inline uint32_t mc_test_ltr_raw = 0;     // LTR390 20-bit UVS counts
inline uint8_t mc_test_i2c_id[128] = {};  // chip id register 0xD0 (BMx280 / BME680) per address
inline int mc_test_i2c_writes[128] = {};  // data bytes written per address (a register pointer alone is no write)

inline uint8_t mc_test_i2c_reg(uint8_t addr, uint8_t reg)
{
    if (addr == 0x53)   // LTR390: PART_ID 0x06, MAIN_STATUS 0x07, UVS_DATA 0x10..0x12 (LSB first)
    {
        switch (reg)
        {
        case 0x06: return 0xB2;
        case 0x07: return mc_test_ltr_ready ? 0x08 : 0x00;
        case 0x10: return (uint8_t)(mc_test_ltr_raw & 0xFF);
        case 0x11: return (uint8_t)((mc_test_ltr_raw >> 8) & 0xFF);
        case 0x12: return (uint8_t)((mc_test_ltr_raw >> 16) & 0x0F);
        default: return 0;
        }
    }
    return reg == 0xD0 ? mc_test_i2c_id[addr] : 0;
}

class TwoWire
{
public:
    void begin(int = 0, int = 0) {}
    void end() {}
    void setPins(uint8_t, uint8_t) {}
    void setClock(uint32_t) {}
    void setTimeOut(uint16_t) {}

    void beginTransmission(uint8_t addr) { addr_ = addr; nwr_ = 0; }
    size_t write(uint8_t b)
    {
        if (nwr_ == 0)
            reg_ = b;
        else if (addr_ < 128)
            mc_test_i2c_writes[addr_]++;
        nwr_++;
        return 1;
    }
    uint8_t endTransmission(bool = true) { return (addr_ < 128 && mc_test_i2c_ack[addr_]) ? 0 : 2; }
    uint8_t requestFrom(uint8_t addr, uint8_t n) { return request(addr, n); }
    uint8_t requestFrom(uint8_t addr, size_t n) { return request(addr, n); }
    int available() { return (int)(rx_n_ - rx_i_); }
    int read() { return rx_i_ < rx_n_ ? rx_[rx_i_++] : -1; }

private:
    uint8_t request(uint8_t addr, size_t n)
    {
        rx_i_ = rx_n_ = 0;
        if (addr >= 128 || !mc_test_i2c_ack[addr])
            return 0;
        for (size_t i = 0; i < n && i < sizeof(rx_); i++)
            rx_[rx_n_++] = mc_test_i2c_reg(addr, (uint8_t)(reg_ + i));
        return (uint8_t)rx_n_;
    }

    uint8_t addr_ = 0, reg_ = 0;
    size_t nwr_ = 0;
    uint8_t rx_[16] = {};
    size_t rx_n_ = 0, rx_i_ = 0;
};

inline TwoWire Wire;
