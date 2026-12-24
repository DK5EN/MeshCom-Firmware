// Keyboard controller: the rig pushes key codes into g_keys, keypad_loop() reads them.
#pragma once
#include "Arduino.h"
#include <deque>
inline std::deque<int> g_keys;
struct TwoWireStub {
    void begin(int, int) {}
    void beginTransmission(int) {}
    int endTransmission(bool) { return 0; }
};
inline TwoWireStub Wire;
inline bool i2cIsInit(int) { return true; }
struct Adafruit_TCA8418 {
    bool begin(int, TwoWireStub *) { return true; }
    void matrix(int, int) {}
    void flush() {}
    int available() { return (int)g_keys.size(); }
    int getEvent()
    {
        if (g_keys.empty())
            return 0;
        int k = g_keys.front();
        g_keys.pop_front();
        return k;
    }
};
#define log_w(...)
#define log_e(...)
inline void digitalWrite(int, int) {}
