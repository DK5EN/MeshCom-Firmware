// Fake TFT_eSPI for test_display_sleep: only the sleep-in / sleep-out commands.
#pragma once

#include <cstdint>
#include "U8g2lib.h"   // g_ev

struct TFT_eSPI
{
    void writecommand(uint8_t c) { g_ev.push_back(c == 0x10 ? "slpin" : "slpout"); }
};
