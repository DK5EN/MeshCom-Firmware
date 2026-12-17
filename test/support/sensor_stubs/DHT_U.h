// DHT_Unified stub for env:native_temp_offset: getEvent() returns the raw reading the test planted
// in mc_test_dht_temp / mc_test_dht_hum (NAN = failed read, as the real library reports it).
#pragma once

#include <Adafruit_Sensor.h>

inline float mc_test_dht_temp = 0.0f;
inline float mc_test_dht_hum = 0.0f;

class DHT_Unified
{
public:
    struct Temperature
    {
        void getEvent(sensors_event_t *e) { e->temperature = mc_test_dht_temp; }
        void getSensor(sensor_t *s) { s->min_delay = 1000000; }
    };
    struct Humidity
    {
        void getEvent(sensors_event_t *e) { e->relative_humidity = mc_test_dht_hum; }
    };

    DHT_Unified(uint8_t, uint8_t) {}
    void begin() {}
    Temperature temperature() { return Temperature(); }
    Humidity humidity() { return Humidity(); }
};
