// SHTSensor stub for the native sensor envs: readSample() succeeds (mc_test_sht_ok) and the getters return the raw
// reading the test planted in mc_test_sht_*; mc_test_sht_present = false makes init() fail.
#pragma once

inline float mc_test_sht_temp = 0.0f;
inline float mc_test_sht_hum = 0.0f;
inline bool mc_test_sht_ok = true;
inline bool mc_test_sht_present = true;

class SHTSensor
{
public:
    bool init() { return mc_test_sht_present; }
    bool readSample() { return mc_test_sht_ok; }
    float getTemperature() const { return mc_test_sht_temp; }
    float getHumidity() const { return mc_test_sht_hum; }
};
