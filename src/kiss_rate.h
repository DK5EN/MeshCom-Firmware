// KISS-RATE-01 W1: pure admission verdicts for KISS message/position injections.
// No Arduino, header-only; the caller passes `now` (millis()) and the airtime estimate.
// Order of checks: busy (P6), retry cap (P5), minimum interval (P2), airtime budget (P3).
// A refused frame changes no state except its counter; kissRateCharge() books an accepted one.
// Constants are overridable (-D or configuration_global.h); KISS_RATE_ENABLE 0 is read by the caller.
#pragma once
#include <stdint.h>
#include "backpressure.h"   // BP_QUIET, BackPressure::QRS_MIN_DEPTH (P6 b, c)

#ifndef KISS_RATE_ENABLE
#define KISS_RATE_ENABLE 1
#endif
#ifndef KISS_MIN_INTERVAL_MS
#define KISS_MIN_INTERVAL_MS 10000UL        // P2
#endif
#ifndef KISS_WINDOW_MS
#define KISS_WINDOW_MS 300000UL             // P3, = PRIO_STAT_INTERVAL_S * 1000
#endif
#ifndef KISS_AIRTIME_BUDGET_MS
#define KISS_AIRTIME_BUDGET_MS 15000UL      // P3
#endif
#ifndef KISS_RETRY_MAX
#define KISS_RETRY_MAX 3                    // P5: copies accepted after the first
#endif
#ifndef KISS_RETRY_WINDOW_MS
#define KISS_RETRY_WINDOW_MS 600000UL       // P5
#endif
#ifndef KISS_RETRY_SLOTS
#define KISS_RETRY_SLOTS 8                  // P5
#endif
#define KISS_BUSY_DEPTH (BackPressure::QRS_MIN_DEPTH)   // P6 b: the pool depth where QRS starts

enum KissRateVerdictT { KR_OK = 0, KR_INTERVAL, KR_BUDGET, KR_BUSY, KR_RETRYCAP };

struct KissRateRetry {
    uint32_t key;
    uint32_t first_ms;
    uint8_t  count;   // accepted copies; 0 = slot free
};

struct KissRate {
    bool     has_last;
    uint32_t last_ms;
    uint32_t window_start_ms;
    uint32_t airtime_used_ms;
    KissRateRetry retry[KISS_RETRY_SLOTS];
    uint32_t accepted;
    uint32_t refused_interval, refused_budget, refused_busy, refused_retry;
};

static inline void kissRateInit(KissRate& s)
{
    s = KissRate();
    s.has_last = false;
}

static inline uint16_t kissRateSecs(uint32_t ms)   // round up, clamp to 16 bit
{
    uint32_t v = (ms + 999UL) / 1000UL;
    return v > 0xFFFFu ? (uint16_t)0xFFFFu : (uint16_t)v;
}

static inline bool kissRateWindowExpired(const KissRate& s, uint32_t now)
{
    return !s.has_last || (uint32_t)(now - s.window_start_ms) >= KISS_WINDOW_MS;
}

static inline KissRateRetry* kissRateFind(KissRate& s, uint32_t now, uint32_t key)
{
    for (int i = 0; i < KISS_RETRY_SLOTS; i++) {
        KissRateRetry& r = s.retry[i];
        if (r.count && r.key == key && (uint32_t)(now - r.first_ms) < KISS_RETRY_WINDOW_MS) return &r;
    }
    return nullptr;
}

// wait_s (optional): seconds until the verdict can change, 0 when unknown.
static inline KissRateVerdictT kissRateAdmit(KissRate& s, uint32_t now, uint32_t airtime_ms, uint32_t key,
                                             bool user_waiting, int depth, int bp_state,
                                             uint16_t* wait_s = nullptr)
{
    uint32_t wait_ms = 0;
    KissRateVerdictT v = KR_OK;
    if (user_waiting || depth >= KISS_BUSY_DEPTH || bp_state != (int)BP_QUIET) {
        v = KR_BUSY;
        s.refused_busy++;
    } else {
        KissRateRetry* r = kissRateFind(s, now, key);
        if (r && r->count >= 1 + KISS_RETRY_MAX) {
            v = KR_RETRYCAP;
            wait_ms = KISS_RETRY_WINDOW_MS - (uint32_t)(now - r->first_ms);
            s.refused_retry++;
        } else if (s.has_last && (uint32_t)(now - s.last_ms) < KISS_MIN_INTERVAL_MS) {
            v = KR_INTERVAL;
            wait_ms = KISS_MIN_INTERVAL_MS - (uint32_t)(now - s.last_ms);
            s.refused_interval++;
        } else {
            uint32_t used = kissRateWindowExpired(s, now) ? 0 : s.airtime_used_ms;
            if (used + airtime_ms > KISS_AIRTIME_BUDGET_MS) {
                v = KR_BUDGET;
                wait_ms = kissRateWindowExpired(s, now) ? 0 : KISS_WINDOW_MS - (uint32_t)(now - s.window_start_ms);
                s.refused_budget++;
            }
        }
    }
    if (wait_s) *wait_s = kissRateSecs(wait_ms);
    return v;
}

static inline void kissRateCharge(KissRate& s, uint32_t now, uint32_t airtime_ms, uint32_t key)
{
    if (kissRateWindowExpired(s, now)) {
        s.window_start_ms = now;
        s.airtime_used_ms = 0;
    }
    s.airtime_used_ms += airtime_ms;
    s.last_ms = now;
    s.has_last = true;
    s.accepted++;

    KissRateRetry* r = kissRateFind(s, now, key);
    if (r) { if (r->count < 255) r->count++; return; }
    // free or expired slot first, else the oldest
    int pick = -1;
    uint32_t oldest_age = 0;
    for (int i = 0; i < KISS_RETRY_SLOTS; i++) {
        uint32_t age = (uint32_t)(now - s.retry[i].first_ms);
        if (!s.retry[i].count || age >= KISS_RETRY_WINDOW_MS) { pick = i; break; }
        if (pick < 0 || age > oldest_age) { pick = i; oldest_age = age; }
    }
    s.retry[pick].key = key;
    s.retry[pick].first_ms = now;
    s.retry[pick].count = 1;
}
