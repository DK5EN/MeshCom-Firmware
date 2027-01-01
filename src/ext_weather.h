#pragma once
// Wind and rain supplied from outside (external UDP "tele"): no own sensor measures direction or rain, and wind / gust
// only without the reed anemometer. They feed the telemetry channels and the APRS-IS weather report, never the beacon.
// Header-only, no heap, host-tested with a fake clock.

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

enum ExtWx : uint8_t
{
    EXTWX_WIND = 0,   // km/h
    EXTWX_GUST,       // km/h
    EXTWX_WDIR,       // degrees
    EXTWX_RAIN1H,     // mm, last hour
    EXTWX_RAIN24H,    // mm, last 24 hours
    EXTWX_N
};

#define EXTWX_SHARED inline __attribute__((noinline))   // one copy for all callers (RAK4631 flash)
#define EXTWX_VALID_MS 7200000u   // a value expires 2 h after it was last received

// name = the "tele" field and the --values keyword
EXTWX_SHARED const char *extWxName(ExtWx f)
{
    static const char *const names[EXTWX_N] = {"wind", "gust", "wdir", "rain1h", "rain24h"};
    return names[f];
}

struct ExtWxSlot
{
    float value;
    uint32_t at;
    bool set;
};

// The function-local static is shared by every translation unit.
inline ExtWxSlot *extWxSlots(void)
{
    static ExtWxSlot s_slots[EXTWX_N];
    return s_slots;
}

static inline void extWxClear(ExtWx f) { extWxSlots()[f].set = false; }
static inline void extWxClearAll(void) { memset(extWxSlots(), 0, sizeof(ExtWxSlot) * EXTWX_N); }

// false = out of range or NaN, the old value stays. 0 is a reading.
EXTWX_SHARED bool extWxSet(ExtWx f, float value, uint32_t now_ms)
{
    static const uint16_t max[EXTWX_N] = {400, 400, 360, 500, 2000};
    if (!(value >= 0.0f && value <= (float)max[f]))
        return false;
    extWxSlots()[f] = {value, now_ms, true};
    return true;
}

// Wrap safe (unsigned difference). An expired slot is cleared, so a millis() wrap cannot bring it back.
EXTWX_SHARED bool extWxGet(ExtWx f, uint32_t now_ms, float *value)
{
    ExtWxSlot &s = extWxSlots()[f];
    if (s.set && (uint32_t)(now_ms - s.at) > EXTWX_VALID_MS)
        s.set = false;
    if (!s.set)
        return false;
    *value = s.value;
    return true;
}

// Telemetry value text for a keyword: false (buf "") for another keyword or without a value.
EXTWX_SHARED bool extWxText(const char *name, uint32_t now_ms, char *buf, size_t n)
{
    buf[0] = 0;
    for (int i = 0; i < EXTWX_N; i++)
    {
        float v;
        if (strcmp(name, extWxName((ExtWx)i)) != 0 || !extWxGet((ExtWx)i, now_ms, &v))
            continue;
        snprintf(buf, n, i == EXTWX_WDIR ? "%.0f" : "%.1f", (double)v);
        return true;
    }
    return false;
}
