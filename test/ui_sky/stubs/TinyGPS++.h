// Host stub: the fix age the T-Deck Pro sky page reads.
#pragma once
#include <stdint.h>
struct TinyGPSPlus
{
    struct Location
    {
        bool valid;
        uint32_t age_ms;
        bool isValid() const { return valid; }
        uint32_t age() const { return age_ms; }
    } location;
};
