// Position interval with GPS: --postime without position (upstream #1327) and with TRACK off (F1), the
// track bit, and the scale of the shown HDOP (F16).
//
//   pio test -e native_gps_interval

#include <unity.h>

#include <string>

#include <gps_interval.h>

#include "../support/repo_file.h"

void setUp(void) {}
void tearDown(void) {}

static void test_postime_set_wins(void)
{
    TEST_ASSERT_EQUAL_UINT(300u, gpsNoFixInterval(300, 1800u));
    TEST_ASSERT_EQUAL_UINT(86400u, gpsNoFixInterval(86400, 1800u));
}

static void test_postime_unset_gives_default(void)
{
    TEST_ASSERT_EQUAL_UINT(1800u, gpsNoFixInterval(0, 1800u));
    TEST_ASSERT_EQUAL_UINT(1800u, gpsNoFixInterval(-5, 1800u));
}

// F1: TRACK off = --postime alone; TRACK on keeps the default as its idle value.
static void test_idle_track_off_uses_postime(void)
{
    TEST_ASSERT_EQUAL_UINT(600u, gpsIdleInterval(false, 600, 1800u));
    TEST_ASSERT_EQUAL_UINT(1800u, gpsIdleInterval(false, 0, 1800u));
}

static void test_idle_track_on_keeps_default(void)
{
    TEST_ASSERT_EQUAL_UINT(1800u, gpsIdleInterval(true, 600, 1800u));
    TEST_ASSERT_EQUAL_UINT(1800u, gpsIdleInterval(true, 0, 1800u));
}

static void test_track_bit(void)
{
    TEST_ASSERT_FALSE(posTrackBeacon(false, 600, 1800u));    // --postime beacon
    TEST_ASSERT_FALSE(posTrackBeacon(false, 0x9999, 1800u)); // --sendpos with TRACK off
    TEST_ASSERT_FALSE(posTrackBeacon(false, 0, 1800u));      // --sendtele with TRACK off
    TEST_ASSERT_FALSE(posTrackBeacon(true, 1800, 1800u));    // standing still
    TEST_ASSERT_TRUE(posTrackBeacon(true, 15, 1800u));       // moving
    TEST_ASSERT_TRUE(posTrackBeacon(true, 0, 1800u));        // --sendtrack
}

static size_t countOf(const std::string &s, const std::string &needle)
{
    size_t n = 0;
    for (size_t p = s.find(needle); p != std::string::npos; p = s.find(needle, p + 1))
        n++;
    return n;
}

// Every "ten empty polls" fallback uses the helper; none sets POSINFO_INTERVAL directly any more.
static void pinFile(const char *path, size_t expectedSites)
{
    std::string src = repo_slurp(path);
    TEST_ASSERT_FALSE_MESSAGE(src.empty(), path);
    TEST_ASSERT_EQUAL_size_t_MESSAGE(expectedSites, countOf(src, "no_gps_reset_counter > 10"), path);
    TEST_ASSERT_EQUAL_size_t_MESSAGE(expectedSites,
        countOf(src, "posinfo_interval = gpsIdleInterval(bDisplayTrack, meshcom_settings.node_postime, POSINFO_INTERVAL);\n                        no_gps_reset_counter = 0;") +
        countOf(src, "posinfo_interval = gpsIdleInterval(bDisplayTrack, meshcom_settings.node_postime, POSINFO_INTERVAL);\n                no_gps_reset_counter = 0;"), path);
    TEST_ASSERT_TRUE_MESSAGE(src.find("#include \"gps_interval.h\"") != std::string::npos, path);
}

static void test_pin_esp32_fallback_uses_postime(void) { pinFile("src/esp32/esp32_main.cpp", 1); }
static void test_pin_nrf52_fallbacks_use_postime(void) { pinFile("src/nrf52/nrf52_main.cpp", 2); }

static void pinCount(const char *path, const char *needle, size_t expected)
{
    std::string src = repo_slurp(path);
    TEST_ASSERT_FALSE_MESSAGE(src.empty(), path);
    std::string msg = std::string(path) + ": " + needle;
    TEST_ASSERT_EQUAL_size_t_MESSAGE(expected, countOf(src, needle), msg.c_str());
}

#define IDLE "gpsIdleInterval(bDisplayTrack, meshcom_settings.node_postime, POSINFO_INTERVAL)"
#define POSTIME "gpsNoFixInterval(meshcom_settings.node_postime, POSINFO_INTERVAL);"

// F1: with TRACK off no GPS path may replace --postime by the default interval.
static void test_pin_gps_loop_keeps_postime(void)
{
    pinCount("src/gps_functions.cpp", IDLE, 2);
    pinCount("src/gps_functions.cpp", "igps = POSINFO_INTERVAL", 0);
}

static void test_pin_nrf52_idle_paths_keep_postime(void)
{
    pinCount("src/nrf52/nrf52_main.cpp", IDLE, 6);   // start value, two fallbacks, GPS off, no fix, boot
    pinCount("src/nrf52/nrf52_main.cpp", "igps = POSINFO_INTERVAL", 0);
    pinCount("src/nrf52/nrf52_main.cpp", "return POSINFO_INTERVAL", 0);
    pinCount("src/nrf52/nrf52_main.cpp", "posinfo_interval = POSINFO_INTERVAL;", 0);
}

static void test_pin_smartbeaconing_track_off_keeps_postime(void)
{
    pinCount("src/loop_functions.cpp", "return " POSTIME, 1);
}

static void test_pin_track_off_and_gps_off_keep_postime(void)
{
    pinCount("src/commands/cmd_position.cpp", "posinfo_interval = " POSTIME, 2);
}

// F1: TRACK on with GPS off or without a module is not a --postime beacon either.
static void test_pin_track_on_never_uses_postime(void)
{
    pinCount("src/esp32/esp32_main.cpp", "igps = " IDLE ";", 1);   // GPS off
    pinCount("src/esp32/esp32_main.cpp", IDLE, 3);                 // and the fallback, and the boot value
    for (const char *f : {"src/esp32/esp32_main.cpp", "src/nrf52/nrf52_main.cpp", "src/commands/cmd_position.cpp"})
        pinCount(f, "= meshcom_settings.node_postime;", 0);
    pinCount("src/commands/cmd_position.cpp", "bDisplayTrack=true;\n    posinfo_interval = POSINFO_INTERVAL;", 1);
    pinCount("src/commands/cmd_position.cpp", "posinfo_interval = " IDLE ";", 1);   // --postime
}

// F1: a --postime other than 1800 s must not put the track bit on air.
static void test_pin_track_bit_needs_track_mode(void)
{
    pinCount("src/loop_functions.cpp", "if(intervall != POSINFO_INTERVAL)", 0);
    pinCount("src/loop_functions.cpp", "if(posTrackBeacon(bDisplayTrack, intervall, POSINFO_INTERVAL))", 2);
}

// F16: TinyGPS++ value() is HDOP * 100; what is shown is HDOP itself.
static void test_pin_shown_hdop_is_scaled(void)
{
    pinCount("src/nrf52/nrf52_main.cpp", "fposinfo_hdop = tinyGPSPlus.hdop.hdop();", 1);
    pinCount("src/nrf52/nrf52_main.cpp", "(int)tinyGPSPlus.hdop.value()", 0);
    pinCount("src/ui_common/peri_gps.cpp", "gps_hdop = gps.hdop.value();", 0);
    pinCount("src/nrf52/nrf52_main.cpp", "tinyGPSPlus.hdop.value() < 300", 1);   // the decision stays on the raw value
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_postime_set_wins);
    RUN_TEST(test_postime_unset_gives_default);
    RUN_TEST(test_idle_track_off_uses_postime);
    RUN_TEST(test_idle_track_on_keeps_default);
    RUN_TEST(test_track_bit);
    RUN_TEST(test_pin_esp32_fallback_uses_postime);
    RUN_TEST(test_pin_nrf52_fallbacks_use_postime);
    RUN_TEST(test_pin_gps_loop_keeps_postime);
    RUN_TEST(test_pin_nrf52_idle_paths_keep_postime);
    RUN_TEST(test_pin_smartbeaconing_track_off_keeps_postime);
    RUN_TEST(test_pin_track_off_and_gps_off_keep_postime);
    RUN_TEST(test_pin_track_on_never_uses_postime);
    RUN_TEST(test_pin_track_bit_needs_track_mode);
    RUN_TEST(test_pin_shown_hdop_is_scaled);
    return UNITY_END();
}
