// What the command code uses of the nRF52 API header; the real one pulls in Bluefruit and the SoftDevice.
#pragma once
#include <Arduino.h>
#include <meshcom_settings.h>
extern s_meshcom_settings meshcom_settings;
boolean save_settings(void);
