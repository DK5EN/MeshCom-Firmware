#pragma once
#include <Arduino.h>
#include <rig_log.h>
struct SDStub
{
    bool begin(int = 0) { return false; }
    bool exists(const char *p) { rigEvent("SD.exists(\"%s\")", p); return false; }
};
extern SDStub SD;
