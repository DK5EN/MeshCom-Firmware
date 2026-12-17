// OneWire stub for env:native_temp_offset: an empty bus, the DS18B20 path only has to compile.
#pragma once

#include <cstdint>

class OneWire
{
public:
    void begin(uint8_t) {}
    uint8_t search(uint8_t *) { return 0; }
    void reset_search() {}
    uint8_t reset() { return 0; }
    void select(const uint8_t *) {}
    void write(uint8_t, uint8_t = 0) {}
    uint8_t read() { return 0; }
    static uint8_t crc8(const uint8_t *, uint8_t) { return 0; }
};
