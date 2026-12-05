// LIVE-HAZ-01 W1 (LIVE-08, LIVE-12, decision D2): clock validity by build year and UTC offset in seconds.
// Header-only, no Arduino includes.
#pragma once

#include <math.h>
#include <stddef.h>
#include <stdint.h>

// Build year from __DATE__ ("Sep 25 2026", day space-padded; same format fwTlsBuildFloor in fw_tls_time.h
// parses). Returns the 4-digit year, 0 when the string does not parse. NULL is allowed and returns 0.
constexpr int mcBuildYear(const char *date)
{
    if (date == nullptr)
        return 0;
    const char *months = "JanFebMarAprMayJunJulAugSepOctNovDec";
    bool mo_ok = false;
    for (int i = 0; i < 12 && !mo_ok; i++)
        mo_ok = date[0] == months[i * 3] && date[1] == months[i * 3 + 1] && date[2] == months[i * 3 + 2];
    if (!mo_ok || date[3] != ' ')
        return 0;
    // day: " 5" or "05"/"25"; then a space, then 4 digits (reads stop at the first NUL, never beyond it)
    for (int i = 4; i < 6; i++) {
        if (date[i] == '\0')
            return 0;
    }
    if (date[6] != ' ')
        return 0;
    int y = 0;
    for (int i = 7; i < 11; i++) {
        if (date[i] < '0' || date[i] > '9')
            return 0;
        y = y * 10 + (date[i] - '0');
    }
    return y;
}

// D2: the clock is valid when its year is at least the firmware's build year. floor_year 0 (unparsable build
// date) or negative falls back to year >= 2024.
inline bool mcClockYearValid(int year, int floor_year)
{
    return year >= (floor_year > 0 ? floor_year : 2024);
}

// UTC offset in hours -> seconds, rounded to the nearest second, clamped to -12..+14 h; NaN/inf -> 0.
inline int32_t mcUtcOffsetSeconds(float hours)
{
    if (!isfinite(hours))
        return 0;
    if (hours < -12.0f)
        hours = -12.0f;
    else if (hours > 14.0f)
        hours = 14.0f;
    return (int32_t)lroundf(hours * 3600.0f);
}
