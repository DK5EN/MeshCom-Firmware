// millis() for the LVGL C sources (LV_TICK_CUSTOM): the test clock of the C++ side.
#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C"
#endif
uint32_t lvhost_millis(void);
#define millis lvhost_millis
