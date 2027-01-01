#pragma once

// Position interval while GPS is switched on but gives no position: no module answers, or the module
// has no fix. The configured --postime applies, as with --gps off; without one the default interval.
// Before this, the fallback after ten empty polls was always POSINFO_INTERVAL (1800 s) and --postime
// was ignored (upstream issue #1327).
static inline unsigned int gpsNoFixInterval(int nodePostime, unsigned int defaultInterval)
{
    return nodePostime > 0 ? (unsigned int)nodePostime : defaultInterval;
}

// TRACK off: --postime alone sets the interval, with or without a fix. TRACK on: smart sending, whose
// idle value is the default interval. For every GPS path that has no smart rate to hand out.
static inline unsigned int gpsIdleInterval(bool track, int nodePostime, unsigned int defaultInterval)
{
    return track ? defaultInterval : gpsNoFixInterval(nodePostime, defaultInterval);
}

// The track bit on air. A --postime other than the default does not make a beacon a track beacon.
static inline bool posTrackBeacon(bool track, unsigned long interval, unsigned int defaultInterval)
{
    return track && interval != defaultInterval;
}
