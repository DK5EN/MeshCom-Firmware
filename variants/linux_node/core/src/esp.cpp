// ESP-IDF system calls and the ESP object.
#include "Arduino.h"
#include "esp_heap_caps.h"
#include "esp_sleep.h"

#include <malloc.h>
#include <vector>

namespace {
const uint32_t kFreeHeap = 8u * 1024 * 1024;  // fixed: MeshCom's low-memory guards never trip on a PC

size_t heap_or_none(uint32_t caps) { return (caps & MALLOC_CAP_SPIRAM) ? 0 : kFreeHeap; }
}

EspClass ESP;

void EspClass::restart() { esp_restart(); }
uint32_t EspClass::getFreeHeap() { return kFreeHeap; }
uint32_t EspClass::getMinFreeHeap() { return kFreeHeap; }
uint32_t EspClass::getMaxAllocHeap() { return kFreeHeap; }

uint64_t EspClass::getEfuseMac() {
    uint8_t mac[6];
    port_mac(mac);
    uint64_t v = 0;
    for (int i = 5; i >= 0; i--) v = (v << 8) | mac[i];  // byte 0 of the address is the lowest byte, as on the chip
    return v;
}

extern "C" {

esp_reset_reason_t esp_reset_reason(void) { return ESP_RST_POWERON; }
static std::vector<shutdown_handler_t> g_shutdown;
esp_err_t esp_register_shutdown_handler(shutdown_handler_t handler) { g_shutdown.push_back(handler); return ESP_OK; }
void esp_restart(void) {
    for (auto it = g_shutdown.rbegin(); it != g_shutdown.rend(); ++it) (*it)();
    port_restart();
    __builtin_unreachable();
}
uint32_t esp_get_free_heap_size(void) { return kFreeHeap; }
uint32_t esp_get_minimum_free_heap_size(void) { return kFreeHeap; }
uint32_t esp_random(void) { return port_random_u32(); }
void esp_fill_random(void *buf, size_t len) { port_random_bytes(buf, len); }
esp_err_t esp_read_mac(uint8_t *mac, esp_mac_type_t) { port_mac(mac); return ESP_OK; }
int64_t esp_timer_get_time(void) { return (int64_t)port_now_us(); }
size_t heap_caps_get_free_size(uint32_t caps) { return heap_or_none(caps); }
size_t heap_caps_get_minimum_free_size(uint32_t caps) { return heap_or_none(caps); }
size_t heap_caps_get_largest_free_block(uint32_t caps) { return heap_or_none(caps); }
size_t heap_caps_get_total_size(uint32_t caps) { return heap_or_none(caps); }
size_t heap_caps_get_allocated_size(void *p) { return malloc_usable_size(p); }
void heap_caps_get_info(multi_heap_info_t *info, uint32_t caps) {
    *info = multi_heap_info_t{};
    info->total_free_bytes = info->largest_free_block = info->minimum_free_bytes = heap_or_none(caps);
}

void esp_deep_sleep_start(void) { exit(0); }

const char *esp_err_to_name(esp_err_t code) { return code == ESP_OK ? "ESP_OK" : "ESP_FAIL"; }

}  // extern "C"
