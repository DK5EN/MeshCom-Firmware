// IDEE-08: firmware age. 12 months after the build date the node stops RX and TX.
// Pure logic, header-only, no Arduino includes. Wiring (boot, nightly, TX/RX gate, banner) lives elsewhere.
// Trusted date sources: GPS, NTP and the RTC chip only. {CET} over LoRa, --setdate (CMD), the phone app
// (PHONE) and soft-serial (SER) never move the stored date. The stored day (settings key node_fwtday)
// only ages forward and is accepted only inside [build_day, build_day + FW_EXPIRY_PLAUSIBLE_DAYS].
#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "clock_valid.h" // mcBuildYear, mcBdMonthAt, mcBdDigit

#define FW_EXPIRY_DAYS 365U
#define FW_EXPIRY_PLAUSIBLE_DAYS 400U

// Bench tests may pin the build date: -D MC_FW_BUILD_DATE_OVERRIDE=\"Jan 01 2026\"
#ifdef MC_FW_BUILD_DATE_OVERRIDE
#define FW_BUILD_DATE MC_FW_BUILD_DATE_OVERRIDE
#else
#define FW_BUILD_DATE __DATE__
#endif

// An unparsable build date would make fwBuildDayIndex() return 0 and fwExpired() never fire (fail open,
// silently). mcBuildYear() is constexpr, so the build breaks instead.
static_assert(mcBuildYear(FW_BUILD_DATE) != 0, "FW_BUILD_DATE does not parse (expected \"Mmm dd yyyy\"): firmware expiry would fail open");

// Days since 2000-01-01 (civil calendar, proleptic Gregorian). 0 for an invalid date (year < 2000,
// month 1..12, day 1..31).
inline uint32_t fwDayIndex(int year, int month, int day)
{
    if (year < 2000 || year > 2999 || month < 1 || month > 12 || day < 1 || day > 31)
        return 0;
    int y = year - (month <= 2 ? 1 : 0);
    int era = y / 400;
    int yoe = y - era * 400;
    int doy = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
    int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    long days = (long)era * 146097L + doe - 719468L; // days since 1970-01-01
    long idx = days - 10957L;                        // 2000-01-01 is day 10957 since 1970
    return idx > 0 ? (uint32_t)idx : 0;
}

// __DATE__ "Mmm dd yyyy" ("Dec  7 2026" with space-padded day). 0 on parse failure.
inline uint32_t fwBuildDayIndex(const char *date)
{
    int year = mcBuildYear(date); // validates "Mmm ? ? yyyy" shape and the month name
    if (year == 0)
        return 0;
    static const char months[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
    int month = 0;
    for (int i = 0; i < 12; i++)
        if (strncmp(date, months + i * 3, 3) == 0)
        {
            month = i + 1;
            break;
        }
    int d4 = date[4], d5 = date[5];
    int day;
    if (d4 == ' ' && mcBdDigit((char)d5))
        day = d5 - '0';
    else if (mcBdDigit((char)d4) && mcBdDigit((char)d5))
        day = (d4 - '0') * 10 + (d5 - '0');
    else
        return 0;
    return fwDayIndex(year, month, day);
}

// Source names as passed to CLK_SRC() / cTimeSource: "GPS", "NTP", "RTC" are trusted.
// Not trusted: "CET" (LoRa frame), "CMD" (--setdate), "PHONE" (app), "SER" (soft-serial), "INIT", NULL.
inline bool fwTimeSourceTrusted(const char *src)
{
    return src != nullptr && (strcmp(src, "GPS") == 0 || strcmp(src, "NTP") == 0 || strcmp(src, "RTC") == 0);
}

// New stored day. A clock day moves it (forward only) when the clock is valid, the source is trusted and the
// day lies in [build_day, build_day + 400]. stored_day 0 starts from build_day. Unparsable build (0): unchanged.
inline uint32_t fwTrustedDay(uint32_t clock_day, bool clock_valid, bool source_trusted, uint32_t stored_day,
                             uint32_t build_day)
{
    if (build_day == 0)
        return stored_day;
    if (stored_day == 0)
        stored_day = build_day;
    if (clock_valid && source_trusted && clock_day >= build_day && clock_day <= build_day + FW_EXPIRY_PLAUSIBLE_DAYS &&
        clock_day > stored_day)
        return clock_day;
    return stored_day;
}

// Expired when the trusted day is 365 or more days after the build day. Unparsable build never expires.
inline bool fwExpired(uint32_t build_day, uint32_t trusted_day)
{
    return build_day != 0 && trusted_day >= build_day + FW_EXPIRY_DAYS;
}
