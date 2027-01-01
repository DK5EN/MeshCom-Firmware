#ifndef _INA226_FUNCTIONS_H_
#define _INA226_FUNCTIONS_H_

#include <Arduino.h>
#include "ina226_detect.h"

bool setupINA226();    // searches 0x40, then 0x41..0x4F
void bootINA226();     // nothing when switched off (node_ina226off); full search with a stored "on", else 0x40 only
uint8_t ina226Address();   // address of the INA226 in use, 0 = none
ina226det::Chip ina226Probe(uint8_t addr);   // reads only; also names the chip in the bus scan
bool loopINA226();
bool ina226ReadOk();   // APP-SENS-01: the last loopINA226() read had no bus error

float getvBUS();
float getvSHUNT();
float getvCURRENT();
float getvPOWER();

#endif
