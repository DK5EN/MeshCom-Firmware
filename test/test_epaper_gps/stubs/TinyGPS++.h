// TinyGPS++ stand-in: the test sets the values; a '\n' completes a sentence.
#pragma once

#include <stdint.h>

struct McGpsValue
{
    bool valid = false;
    double v = 0;
    bool isValid() const { return valid; }
};

class TinyGPSPlus
{
public:
    struct : McGpsValue { double la = 0, lo = 0; double lat() const { return la; } double lng() const { return lo; } } location;
    struct : McGpsValue { uint16_t y = 0; uint8_t m = 0, d = 0; uint16_t year() const { return y; } uint8_t month() const { return m; } uint8_t day() const { return d; } } date;
    struct : McGpsValue { uint8_t h = 0, m = 0, s = 0; uint8_t hour() const { return h; } uint8_t minute() const { return m; } uint8_t second() const { return s; } } time;
    struct : McGpsValue { uint32_t value() const { return (uint32_t)v; } } satellites, hdop;
    struct : McGpsValue { double meters() const { return v; } } altitude;
    struct : McGpsValue { double kmph() const { return v; } } speed;
    uint32_t chars = 0;
    uint32_t charsProcessed() const { return chars; }
    bool encode(int c) { chars++; return c == '\n'; }
};
