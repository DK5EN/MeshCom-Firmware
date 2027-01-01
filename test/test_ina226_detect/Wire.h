// Fake I2C bus for test_ina226_detect: chips with 16 bit registers at given addresses. Shadows
// test/support/sensor_stubs/Wire.h. Every register read is recorded.
#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <set>
#include <utility>
#include <vector>

struct FakeChip
{
    std::map<uint8_t, uint16_t> regs;   // a register that is not listed NACKs the read
};

inline std::map<uint8_t, FakeChip> fake_bus;
inline std::vector<std::pair<uint8_t, uint8_t>> fake_reads;   // (addr, reg) asked for
inline std::set<uint8_t> fake_touched;                        // addresses the bus was asked for

inline bool fake_ack(uint8_t addr)
{
    fake_touched.insert(addr);
    return fake_bus.count(addr) != 0;
}

inline bool fake_read(uint8_t addr, uint8_t reg, uint16_t *val)
{
    fake_reads.push_back({addr, reg});
    if (!fake_ack(addr) || !fake_bus[addr].regs.count(reg))
        return false;
    *val = fake_bus[addr].regs[reg];
    return true;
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
        if (nwr_++ == 0)
            reg_ = b;
        return 1;
    }
    uint8_t endTransmission(bool = true) { return fake_ack(addr_) ? 0 : 2; }
    size_t requestFrom(uint8_t addr, size_t n)
    {
        uint16_t v = 0;
        rx_n_ = rx_i_ = 0;
        if (!fake_read(addr, reg_, &v))
            return 0;
        rx_[0] = (uint8_t)(v >> 8);
        rx_[1] = (uint8_t)v;
        rx_n_ = n < 2 ? n : 2;
        return rx_n_;
    }
    int read() { return rx_i_ < rx_n_ ? rx_[rx_i_++] : -1; }

private:
    uint8_t addr_ = 0, reg_ = 0;
    size_t nwr_ = 0, rx_n_ = 0, rx_i_ = 0;
    uint8_t rx_[2] = {};
};

inline TwoWire Wire;
