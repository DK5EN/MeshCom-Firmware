// ina226_detect.h -- INA226-ADDR-01: which chip at 0x40..0x4F is an INA226. Header-only, no Arduino, host-tested by
// test/test_ina226_detect.
#pragma once

#include <stdint.h>

namespace ina226det {

constexpr uint8_t kFirstAddr = 0x40;
constexpr uint8_t kLastAddr = 0x4F;

// node_sset3 bit "--ina226 on was given": the boot searches 0x40..0x4F. Without it the boot looks at 0x40 only. Older
// firmware used the same bit for "on", so the setting survives an update and a downgrade. node_ina226off wins over it.
constexpr int kSset3On = 0x0800;

constexpr uint8_t kRegConfig = 0x00;
constexpr uint8_t kRegManufacturer = 0xFE;   // soft reset command on an SHT21: read only after register 0x00
constexpr uint8_t kRegDie = 0xFF;

enum Chip {
    CHIP_NONE,      // not used
    CHIP_INA226,    // positively identified by its IDs
    CHIP_ASSUMED    // unknown IDs, taken as a clone
};

inline bool knownIds(uint16_t mfr, uint16_t die)
{
    if (mfr == 0x5449 && (die == 0x2260 || die == 0x2261))   // TI INA226
        return true;
    return mfr == 0x190F && die == 0x0000;                   // SQ52201
}

// chips that answer here and are positively something else
inline bool foreignIds(uint16_t mfr, uint16_t die)
{
    if (mfr == 0x8000 && die == 0x7FFF)   // ADS1115 at 0x48..0x4B: threshold registers, its conversion value is any number
        return true;
    if (mfr != 0x5449)
        return false;
    return die == 0x1050                  // HDC1080
        || (die & 0xFFF0) == 0x2270       // INA260
        || die == 0x3220;                 // INA3221
}

// Configuration register as an INA226 holds it: top bits 0100, mode "shunt and bus, continuous", and both
// conversion times at the power-on value (4) or at ours (7), any averaging. Power-on value is 0x4127.
inline bool configPattern(uint16_t cfg)
{
    const uint16_t vbus = (cfg >> 6) & 7;
    const uint16_t vsh = (cfg >> 3) & 7;
    return (cfg & 0xF007) == 0x4007 && (vbus == 4 || vbus == 7) && (vsh == 4 || vsh == 7);
}

// read(reg, val) reads a 16 bit register of the chip at addr and returns false on a bus error. The chip has
// already acknowledged its address.
template <class Read>
Chip identify(uint8_t addr, Read read)
{
    uint16_t cfg = 0;
    if (!read(kRegConfig, cfg))
        return CHIP_NONE;

    // 0x40 is also the SHT21 address
    if (addr == kFirstAddr && (cfg & 0xF000) != 0x4000)
        return CHIP_NONE;

    uint16_t mfr = 0, die = 0;
    if (read(kRegManufacturer, mfr) && read(kRegDie, die))
    {
        if (knownIds(mfr, die))
            return CHIP_INA226;
        if (foreignIds(mfr, die))
            return CHIP_NONE;
    }

    // 0x40 keeps working clones; elsewhere an unknown chip needs the full configuration pattern
    if (addr == kFirstAddr || configPattern(cfg))
        return CHIP_ASSUMED;
    return CHIP_NONE;
}

// First address with a usable chip, 0 = none. full = false looks at 0x40 only. probe(addr) returns the Chip there.
template <class Probe>
uint8_t find(bool full, Probe probe)
{
    const uint8_t last = full ? kLastAddr : kFirstAddr;
    for (uint8_t addr = kFirstAddr; addr <= last; addr++)
        if (probe(addr) != CHIP_NONE)
            return addr;
    return 0;
}

}  // namespace ina226det
