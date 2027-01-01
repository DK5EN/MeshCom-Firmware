#pragma once
// POSINFO-LAG-01: position beacon due / minimum-spacing decision.
// posinfo_timer_min is the time of the last send. Before POSINFO-LAG-01 the main
// loops refreshed it on every pass in which no beacon was due, so the minimum
// spacing always started when the beacon became due and every beacon went out
// ~30 s late.
// Pure, no Arduino dependency, uint32_t rollover-safe: tested by test/test_posinfo_timer.
#include <stdint.h>

// beacon is due: interval elapsed, first position, or one-shot request
static inline bool posinfoDue(uint32_t now_ms, uint32_t timer_ms, uint32_t interval_s,
                              bool first, bool shot)
{
    return (uint32_t)(now_ms - timer_ms) >= (uint32_t)(interval_s * 1000u) || first || shot;
}

// First position after boot: not before POSINFO_FIRST_MS uptime, no upper limit. It stays pending
// until the caller saw it go out, so a node that gets its position late does not wait one interval.
#define POSINFO_FIRST_MS  100000u
#define POSINFO_STABLE_MS  60000u

struct PosStable
{
    bool have;
    double lat, lon;
    char lat_c, lon_c;
    uint32_t since_ms;
};

// Call on every pass. Both coordinates are required, and without a GPS fix they must have rested for
// POSINFO_STABLE_MS: --setlat and --setlon store one after the other. The fix overrides the rest time,
// a moving GPS node would never reach it.
static inline bool posinfoFirstDue(PosStable &s, bool pending, uint32_t now_ms,
                                   double lat, char lat_c, double lon, char lon_c, bool fix)
{
    if (!pending)
        return false;

    if (!s.have || lat != s.lat || lon != s.lon || lat_c != s.lat_c || lon_c != s.lon_c)
    {
        // found at the first pass = loaded from flash, unchanged since boot
        s.since_ms = s.have ? now_ms : 0;
        s.have = true;
        s.lat = lat;
        s.lon = lon;
        s.lat_c = lat_c;
        s.lon_c = lon_c;
    }

    if (now_ms <= POSINFO_FIRST_MS || lat == 0.0 || lon == 0.0)
        return false;

    return fix || (uint32_t)(now_ms - s.since_ms) >= POSINFO_STABLE_MS;
}

// minimum spacing min_ms since the stamp has elapsed
static inline bool posinfoSpacingOk(uint32_t now_ms, uint32_t last_send_ms, uint32_t min_ms)
{
    return (uint32_t)(now_ms - last_send_ms) >= min_ms;
}

// Automatic beacons (periodic / track / smart-beaconing / posinfo_shot) keep min_ms (POSINFO_AUTO_MIN_MS,
// beacon_rate.h) from the LAST position TX of any kind: the later of posinfo_timer_min (last automatic
// send) and the last sendPosition() TX (also instant beacons: --sendpos, button, EXTUDP). Comparing
// elapsed times instead of raw stamps keeps it uint32_t rollover-safe; "later stamp" == "smaller elapsed".
static inline bool posinfoAutoSpacingOk(uint32_t now_ms, uint32_t timer_min_ms,
                                        bool have_own_tx, uint32_t own_tx_ms, uint32_t min_ms)
{
    if (!posinfoSpacingOk(now_ms, timer_min_ms, min_ms))
        return false;
    return !have_own_tx || posinfoSpacingOk(now_ms, own_tx_ms, min_ms);
}

// Rule: posinfo_timer_min is stamped only when a beacon is actually sent; no pass may refresh it.
