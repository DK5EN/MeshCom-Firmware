#pragma once
// DateTime/TimeSpan on timegm(), only the calls the command code uses.
#include <cstdint>
#include <ctime>
class TimeSpan { public: explicit TimeSpan(int32_t s) : s_(s) {} int32_t totalseconds() const { return s_; } private: int32_t s_; };
class DateTime
{
public:
    explicit DateTime(uint32_t t = 946684800u) { set((time_t)t); }
    DateTime(uint16_t y, uint8_t mo, uint8_t d, uint8_t h = 0, uint8_t mi = 0, uint8_t s = 0)
    {
        struct tm t = {};
        t.tm_year = y - 1900; t.tm_mon = mo - 1; t.tm_mday = d; t.tm_hour = h; t.tm_min = mi; t.tm_sec = s;
        set(timegm(&t));
    }
    uint16_t year() const { return (uint16_t)(tm_.tm_year + 1900); }
    uint8_t month() const { return (uint8_t)(tm_.tm_mon + 1); }
    uint8_t day() const { return (uint8_t)tm_.tm_mday; }
    uint8_t hour() const { return (uint8_t)tm_.tm_hour; }
    uint8_t minute() const { return (uint8_t)tm_.tm_min; }
    uint8_t second() const { return (uint8_t)tm_.tm_sec; }
    uint32_t unixtime() const { return (uint32_t)t_; }
    DateTime operator+(const TimeSpan &d) const { return DateTime((uint32_t)(t_ + d.totalseconds())); }
private:
    void set(time_t t) { t_ = t; gmtime_r(&t, &tm_); }
    time_t t_ = 0;
    struct tm tm_ = {};
};
