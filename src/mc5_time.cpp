// MC5-TIME-01: schedule and body of the MeshCom 5 time frame (type 18), see mc5_time.h. Pure, no Arduino, no heap.
#include "mc5_time.h"

#include "cet_restamp.h"   // cetCivilFromDays(), the one civil date routine

namespace
{
const uint32_t kYearFirst = 2024, kYearLast = 2099;   // as cetEpochFromFields()
const uint8_t kErrMax = 2;                            // a received time with a larger error is not used
const uint8_t kErrOwn = 1;

// Seconds since 1970 -> civil date, true when the year is in range.
bool civil(uint32_t utc, Mc5TimeFields &v)
{
    int32_t y;
    uint32_t m, d;
    cetCivilFromDays((int32_t)(utc / 86400u), &y, &m, &d);
    if (y < (int32_t)kYearFirst || y > (int32_t)kYearLast)
        return false;
    const uint32_t s = utc % 86400u;
    v.year = (uint16_t)y;
    v.month = (uint16_t)m;
    v.day = (uint16_t)d;
    v.hour = (uint16_t)(s / 3600u);
    v.minute = (uint16_t)(s % 3600u / 60u);
    v.second = (uint16_t)(s % 60u);
    return true;
}
}   // namespace

void mc5TimeSwitch(Mc5TimeSched &t, bool on, uint32_t now, uint32_t rnd)
{
    t.on = on;
    t.from = now;
    t.wait = on ? rnd % MC5_TIME_FIRST_MS : 0;
}

void mc5TimeNext(Mc5TimeSched &t, uint32_t now, uint32_t rnd)
{
    t.from = now;
    t.wait = MC5_TIME_EVERY_MS + rnd % (MC5_TIME_SPREAD_MS + 1u);
}

bool mc5TimeDue(const Mc5TimeSched &t, uint32_t now)
{
    return t.on && (uint32_t)(now - t.from) >= t.wait;   // wraps with millis(); the waits are far below 2^31
}

int mc5TimeBody(uint64_t utcMs, uint32_t airMs, uint8_t source, uint8_t *out, size_t cap)
{
    if (source != MC5_TIME_NTP && source != MC5_TIME_GPS)
        return MC5_E_RANGE;
    const uint64_t sec = (utcMs + airMs + 500u) / 1000u;   // .500 rounds up
    Mc5TimeFields v;
    if (sec > 0xFFFFFFFFu || !civil((uint32_t)sec, v))
        return MC5_E_RANGE;
    Mc5Time t;
    t.utc = (uint32_t)sec;
    t.source = source;
    t.errSec = kErrOwn;
    return mc5T18Encode(t, out, cap);
}

bool mc5TimeRead(const uint8_t *body, size_t len, Mc5TimeFields &v)
{
    Mc5Time t;
    if (!body || mc5T18Decode(body, len, t) != 0)
        return false;
    if ((t.source != MC5_TIME_NTP && t.source != MC5_TIME_GPS) || t.errSec > kErrMax)   // 255 = not known
        return false;
    return civil(t.utc, v);
}
