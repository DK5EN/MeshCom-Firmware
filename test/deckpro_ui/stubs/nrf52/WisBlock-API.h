// The settings struct as the ESP32 build sees it.
#pragma once
#define ESP32
#include "meshcom_settings.h"
#undef ESP32
void save_settings();
