// The few ESP-IDF calls the command code makes, logged instead of executed.
#pragma once
#include <cstdint>
typedef int esp_err_t;
#define ESP_OK 0
#define ESP_FAIL (-1)
typedef enum { ESP_PARTITION_TYPE_APP = 0, ESP_PARTITION_TYPE_DATA = 1 } esp_partition_type_t;
typedef enum { ESP_PARTITION_SUBTYPE_APP_FACTORY = 0, ESP_PARTITION_SUBTYPE_ANY = 0xff } esp_partition_subtype_t;
typedef struct { uint32_t address; uint32_t size; char label[17]; } esp_partition_t;
const esp_partition_t *esp_partition_find_first(esp_partition_type_t type, esp_partition_subtype_t subtype, const char *label);
esp_err_t esp_ota_set_boot_partition(const esp_partition_t *p);
void esp_restart(void);
esp_err_t esp_task_wdt_reset(void);
int64_t esp_timer_get_time(void);
typedef enum { ADC_0db = 0, ADC_2_5db = 1, ADC_6db = 2, ADC_11db = 3 } adc_attenuation_t;
void analogSetAttenuation(adc_attenuation_t a);
void analogSetPinAttenuation(uint8_t pin, adc_attenuation_t a);
