// Adafruit_AHTX0 stub for the native sensor envs: getEvent() returns the raw reading the test planted in
// mc_test_aht_temp / mc_test_aht_hum; mc_test_aht_ok = false is a failed read (the library returns false),
// mc_test_aht_present = false makes begin() fail (no chip on the bus).
#pragma once

#include <Adafruit_Sensor.h>
#include <Wire.h>


inline float mc_test_aht_temp = 0.0f;
inline float mc_test_aht_hum = 0.0f;
inline bool mc_test_aht_ok = true;
inline bool mc_test_aht_present = true;

class Adafruit_AHTX0
{
public:
    bool begin(TwoWire *) { return mc_test_aht_present; }
    bool getEvent(sensors_event_t *humidity, sensors_event_t *temp)
    {
        if (!mc_test_aht_ok)
            return false;
        humidity->relative_humidity = mc_test_aht_hum;
        temp->temperature = mc_test_aht_temp;
        return true;
    }
};
