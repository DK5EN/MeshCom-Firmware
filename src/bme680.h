#ifndef _BME680_H_
#define _BME680_H_

#include <Arduino.h>
#include "bme680_delay.h"

#if defined (ENABLE_BMX680)

void setupBME680(void);

uint32_t bme680_get_endTime();   // 0 = no measurement started

void getBME680();

void bme680BaseClear(void);        // altitude "not set": forget the base
void bme680BaseSet(float alt_m);   // base altitude + reset of the base pressure (re-anchored on the next read)

#endif

#endif
