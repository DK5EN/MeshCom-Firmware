// F10: step of the periodic own telemetry on ESP32. Pure C/C++, host-testable.
#pragma once

#include <stdint.h>

#define TELE_FAST_MS 15000u

// PARM, UNIT, EQNS and the first T# (next < 5) go out in short steps, after that the configured interval applies.
// stalled: the last attempt built no frame (telemetry off or not configured), so there is nothing to hurry for.
static inline uint32_t telemetryStepMs(uint32_t full_ms, int next, bool stalled)
{
    return (next < 5 && !stalled) ? TELE_FAST_MS : full_ms;
}
