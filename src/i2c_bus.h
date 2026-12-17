// i2c_bus.h -- LIVE-I2C-01 step 1: checked I2C register access and bus (re)begin with timeout.
// Header-only templates so a host test can pass a fake bus; on boards W is TwoWire.
//
// Timeout: ESP32 Wire has setTimeOut(ms) (core default 50 ms; set explicitly here so every re-begin
// re-applies it). The nRF52 Adafruit core has no timeout API (it busy-waits): there the timeout argument
// is a documented no-op.
//
// Bus start: ESP32 has begin(sda, scl, hz). The nRF52 Adafruit core has only begin() (master),
// begin(uint8_t) (slave), setPins(sda, scl) and setClock(hz): pins first, then begin(), then the clock
// (begin() resets the frequency to 100 kHz). Every non-ESP32 build, including the host test with its
// nRF52-shaped fake bus, takes that sequence, so a call the nRF52 core lacks does not compile on the host.
#pragma once

#include <stddef.h>
#include <stdint.h>

// Begin the bus on the given pins and clock. timeout_ms is applied on ESP32 only. Returns the result of begin()
// on ESP32; true on nRF52 (its begin() returns void).
template <class W>
bool i2cBusBegin(W &w, int sda, int scl, uint32_t hz, uint16_t timeout_ms)
{
#if defined(ESP32)
    bool ok = w.begin(sda, scl, hz);
    w.setTimeOut(timeout_ms);
    return ok;
#else
    (void)timeout_ms;
    w.setPins((uint8_t)sda, (uint8_t)scl);
    w.begin();
    w.setClock(hz);
    return true;   // the nRF52 core's begin() returns void
#endif
}

// Write n bytes to register reg. False on a non-zero endTransmission (NACK, timeout, bus error).
template <class W>
bool i2cWriteReg(W &w, uint8_t addr, uint8_t reg, const uint8_t *buf, size_t n)
{
    w.beginTransmission(addr);
    w.write(reg);
    for (size_t i = 0; i < n; i++)
        w.write(buf[i]);
    return w.endTransmission() == 0;
}

// Read n bytes from register reg into buf. False on NACK, on fewer than n bytes, or on any read() < 0.
// buf content is unspecified on failure; callers must not use it.
template <class W>
bool i2cReadReg(W &w, uint8_t addr, uint8_t reg, uint8_t *buf, size_t n)
{
    w.beginTransmission(addr);
    w.write(reg);
    if (w.endTransmission(false) != 0)
        return false;
    if ((size_t)w.requestFrom(addr, (size_t)n) != n)
        return false;
    for (size_t i = 0; i < n; i++)
    {
        int v = w.read();
        if (v < 0)
            return false;
        buf[i] = (uint8_t)v;
    }
    return true;
}
