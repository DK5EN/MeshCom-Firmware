// Fake U8G2 for test_display_sleep: records the sleep commands display_sleep.cpp sends.
#pragma once

#include <string>
#include <vector>

inline std::vector<std::string> g_ev;   // ordered record of everything the fakes were asked to do

struct U8G2
{
    void setPowerSave(int on) { g_ev.push_back(on ? "oled_sleep" : "oled_wake"); }
};
