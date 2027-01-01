// A second build of the real src/bmx280.cpp with the T-Echo address (variants/t_echo/configuration.h), in its own
// namespace. The headers are included first, at global scope, so that only the driver's definitions land in it.
#include "../../src/debug_gate.h"
#include <mesh_log.h>
#include <configuration.h>
#include "../../src/loop_functions.h"
#include "../../src/loop_functions_extern.h"
#include "../../src/gps_functions.h"
#include "../../src/alt_qnh.h"
#include "../../src/sens_range.h"
#include <Arduino.h>
#include <Wire.h>
#include "../../src/i2c_bus.h"
#include <BMx280MI.h>
#include "../../src/bmx280.h"

#define BME280_I2C_ADDRESS 0x77

namespace techo {
#include "../../src/bmx280.cpp"
}
