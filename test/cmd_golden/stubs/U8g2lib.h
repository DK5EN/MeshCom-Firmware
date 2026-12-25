#pragma once
#include <Arduino.h>
class U8G2 { public: void setContrast(uint8_t v) { rigEvent("u8g2.setContrast(%u)", (unsigned)v); } void setPowerSave(uint8_t v) { rigEvent("u8g2.setPowerSave(%u)", (unsigned)v); } };
