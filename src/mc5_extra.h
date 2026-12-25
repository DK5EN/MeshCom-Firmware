// mc5_extra.h -- the measured values that MeshCom 4 has no tag for, as "further values" of the MeshCom 5 position frame
// (MC5-FORMAT-01; table "Further values" in docs/architecture/13-mc5-frame-format.md). Pure: no globals, no Arduino.
// The caller fills Mc5ExtraIn from the node's own state (a value only when its sensor is enabled and has delivered one), this
// header scales and selects. Every value that is not a finite number, would not fit int32 after scaling, or is physically
// impossible is left out, never clamped. Numbers come out ascending (the codec requires it).
#pragma once

#include <math.h>
#include <stdint.h>
#include "mc5_codec.h"

struct Mc5ExtraIn
{
    bool windOk, gustOk, powerOk, shuntOk, ntcOk, analogOk;   // sensor enabled and has delivered a value
    float windKmh, gustKmh;     // mean and gust of the APRS weather window, km/h        -> no 1, 2: 0.1 km/h
    float powerMw;              // INA226 power, mW                                       -> no 7: mW
    float shuntMv;              // INA226 shunt voltage, mV                               -> no 8: 0.01 mV
    float ntcC;                 // NTC temperature, degrees C                             -> no 9: 0.1 degree
    float analogV;              // analog input, V                                        -> no 10: 0.001
};

static const float MC5_EXTRA_SHUNT_MAX_MV = 81.92f;   // INA226 shunt register range (+-81.92 mV): more is not a measurement

// Value * scale rounded to nearest (half away from zero); false when not finite or outside int32.
static inline bool mc5ExtraScale(float v, double scale, int32_t *out)
{
    if(!isfinite(v))
        return false;
    double r = (double)v * scale;
    r = r < 0 ? -floor(-r + 0.5) : floor(r + 0.5);
    if(!(r >= -2147483648.0 && r <= 2147483647.0))
        return false;
    *out = (int32_t)r;
    return true;
}

// Fills out[] (room for MC5_EXTRA_MAX) ascending by number; returns the count (0 = nothing to send).
static inline uint8_t mc5ExtraSelect(const Mc5ExtraIn &in, Mc5Extra *out)
{
    uint8_t n = 0;
    int32_t v;
    if(in.windOk && in.windKmh >= 0 && mc5ExtraScale(in.windKmh, 10.0, &v))
        out[n++] = Mc5Extra{ MC5_X_WIND, v };
    if(in.gustOk && in.gustKmh >= 0 && mc5ExtraScale(in.gustKmh, 10.0, &v))
        out[n++] = Mc5Extra{ MC5_X_GUST, v };
    if(in.powerOk && in.powerMw >= 0 && mc5ExtraScale(in.powerMw, 1.0, &v))
        out[n++] = Mc5Extra{ MC5_X_POWER, v };
    if(in.shuntOk && fabsf(in.shuntMv) <= MC5_EXTRA_SHUNT_MAX_MV && mc5ExtraScale(in.shuntMv, 100.0, &v))
        out[n++] = Mc5Extra{ MC5_X_SHUNT, v };
    if(in.ntcOk && in.ntcC > -273.15f && mc5ExtraScale(in.ntcC, 10.0, &v))
        out[n++] = Mc5Extra{ MC5_X_NTC, v };
    if(in.analogOk && mc5ExtraScale(in.analogV, 1000.0, &v))
        out[n++] = Mc5Extra{ MC5_X_ANALOG, v };
    return n;
}

// Sets the further values of a decoded frame (replaces any); false when there is nothing to add.
static inline bool mc5ExtraApply(Mc5Frame &f, const Mc5ExtraIn &in)
{
    Mc5Extra tmp[MC5_EXTRA_MAX];
    uint8_t n = mc5ExtraSelect(in, tmp);
    if(n == 0)
        return false;
    for(uint8_t i = 0; i < n; i++)
        f.extra[i] = tmp[i];
    f.extraCount = n;
    return true;
}
