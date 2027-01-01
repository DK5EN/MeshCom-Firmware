// BLE-RESUME-01: when does the loop try again to bring Bluetooth back after an update check stopped it and the
// restart failed (no memory)? Five tries 30 s apart, then one every 10 minutes, without end. Before, the loop gave up
// after the fifth try and the node stayed unreachable for the app until a reboot.
#pragma once
#include <stdint.h>

#define BLE_RESUME_FAST_TRIES 5
#define BLE_RESUME_FAST_MS    30000UL
#define BLE_RESUME_SLOW_MS    600000UL

// tries: attempts so far; sinceMs: time since the last one (unsigned millis() difference)
inline bool bleResumeRetryDue(uint8_t tries, uint32_t sinceMs)
{
    return sinceMs >= (tries < BLE_RESUME_FAST_TRIES ? BLE_RESUME_FAST_MS : BLE_RESUME_SLOW_MS);
}

// the counter stays at the limit, so it cannot wrap back to the fast phase
inline uint8_t bleResumeRetryCount(uint8_t tries)
{
    return tries < BLE_RESUME_FAST_TRIES ? (uint8_t)(tries + 1) : tries;
}
