// Bus stand-in for bq27220.h; the suite fakes the gauge methods, no byte moves.
#pragma once

#include <stddef.h>
#include <stdint.h>

class TwoWire
{
public:
    bool begin(int = -1, int = -1) { return true; }
    void setPins(int, int) {}
    void setClock(uint32_t) {}
    void beginTransmission(uint8_t) {}
    size_t write(uint8_t) { return 1; }
    uint8_t endTransmission(bool = true) { return 2; }
    size_t requestFrom(uint8_t, size_t) { return 0; }
    int read() { return -1; }
};
inline TwoWire Wire;
