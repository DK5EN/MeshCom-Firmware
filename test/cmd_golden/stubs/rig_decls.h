// Declarations that src/ hides behind #ifndef NATIVE_BUILD. The rig needs them; it defines them in rig_stubs.
#pragma once
#include <cstdint>
struct NbrMatrix;
extern NbrMatrix nbrMatrix;
bool sensorRefreshNow(uint32_t now_ms);
#if defined(ESP32)
namespace netif_mtu { void applyConfiguredMtu(int32_t configured); }
#endif
#if INSTRUMENT_ENABLED
int oledTextTest(const char *utf8, int font, int hold_s);
void tdeck_pattern_cmd(const char *args);
#if defined(ESP32)
#include <WiFi.h>
#endif
#endif
#if defined(ESP32)
enum esp_sleep_ext1_wakeup_mode_t { ESP_EXT1_WAKEUP_ALL_LOW = 0, ESP_EXT1_WAKEUP_ANY_LOW = 0, ESP_EXT1_WAKEUP_ANY_HIGH = 1 };
int esp_sleep_enable_ext1_wakeup(uint64_t mask, esp_sleep_ext1_wakeup_mode_t mode);
void esp_deep_sleep_start(void);
#endif
