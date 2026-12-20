// MC5-TIME-01: when a node sends its time as a MeshCom 5 frame (type 18), and the body of it. No Arduino, no heap, no static RAM.
// Only nodes with a live NTP or GPS source send; a clock set from a received frame has rank {CET} and never sends, so a wrong time cannot
// travel on. A received time goes through cetApplyReceived() (net_time.h), the same gate as {CET}.
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "mc5_frames.h"

// 8 to 10 min: a clock is only set back by three agreeing frames within 30 min (CET_BACKSTEP_WINDOW_MS), one of them may be lost
#define MC5_TIME_EVERY_MS (8u * 60000u)
#define MC5_TIME_SPREAD_MS (2u * 60000u)
#define MC5_TIME_AGREE_S 3u           // a frame heard replaces the own one only when its time is this close to the own source
#define MC5_TIME_FIRST_MS 30000u      // after switching on: within this time

struct Mc5TimeSched { bool on; uint32_t from, wait; };   // due when now - from >= wait

void mc5TimeSwitch(Mc5TimeSched &t, bool on, uint32_t now, uint32_t rnd);   // on: first frame within MC5_TIME_FIRST_MS
void mc5TimeNext(Mc5TimeSched &t, uint32_t now, uint32_t rnd);   // own frame sent, or an agreeing one of another node heard: 8 to 10 min from now
bool mc5TimeDue(const Mc5TimeSched &t, uint32_t now);

// utcMs = time of the source now, airMs = airtime of the frame: the body holds the time at the end of the send, rounded to the second,
// errSec 1. source MC5_TIME_NTP or MC5_TIME_GPS, anything else or a time outside 2024..2099: Mc5Err.
int mc5TimeBody(uint64_t utcMs, uint32_t airMs, uint8_t source, uint8_t *out, size_t cap);

struct Mc5TimeFields { uint16_t year, month, day, hour, minute, second; };
// Body of a received frame. False: damaged, source not NTP or GPS, error unknown or above 2 s, or outside 2024..2099.
bool mc5TimeRead(const uint8_t *body, size_t len, Mc5TimeFields &v);
