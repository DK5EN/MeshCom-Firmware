// The T-LoRa V2.1 has no LoRa-APRS path in doTX(): whatever the country, no such frame may be queued there.
#define BOARD_TLORA_OLV216 1
#include <country_profile.h>

bool tloraHasTrackFreq(float track_freq)
{
    return countryHasTrackFreq(track_freq);
}
