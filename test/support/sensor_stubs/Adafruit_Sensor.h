// Shared event type of the sensor stubs (Adafruit Unified Sensor), only the fields the drivers read.
#pragma once

#include <cstdint>

struct sensors_event_t
{
    float temperature;
    float relative_humidity;
};

struct sensor_t
{
    int32_t min_delay;
};
