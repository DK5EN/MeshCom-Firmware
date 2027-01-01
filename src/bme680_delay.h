// F11: when the BME680 state machine of both main loops runs next. Pure C/C++, host-testable.
#pragma once

#include <stdint.h>

#define BME680_RETRY_MS 60000   // after a measurement that could not be started

// The value of delay_bme680 after bme680_get_endTime() (end time of the started measurement, 0 = the start failed).
// <= 0: the next loop pass reads; > 0: the loops wait for their 60 s timer. The signed difference of the unsigned
// times survives the millis() wrap; a failed start must not look like an end time in the past.
static inline int bme680NextDelay(uint32_t end_ms, uint32_t now_ms)
{
    if (end_ms == 0)
        return BME680_RETRY_MS;
    return (int32_t)(end_ms - now_ms);
}
