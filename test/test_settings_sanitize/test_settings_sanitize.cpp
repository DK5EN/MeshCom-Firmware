// Native Testsuite fuer sanitize_radio_params() / sanitize_cstring() (TM-32).
//
// Hintergrund: upstream #661 (RAK4631, Brown-out korrumpiert die Einstellungen,
// Firmware stuerzt ab, einzige Rettung ist Flash formatieren) und #57
// (RF_POWER: 1 -> kein LAN, kein Serial, kein BLE). Die Ladepfade pruefen Marker
// und Groesse der Struktur (N-12), nicht den Inhalt.
//
//   pio test -e native -f test_settings_sanitize

#include <unity.h>
#include "../support/repo_file.h"
#include "../support/command_source.h"

#include <string.h>
#include <math.h>
#include <limits.h>
#include <stdio.h>
#include <string>

#include <settings_sanitize.h>
#include <prod_lock.h>
#include <fw_schedule.h>

static const RadioLimits ESP32_LIMITS = { -9, 22, 400.0f, 960.0f, 0, 0, 17 };
static const RadioLimits NRF52_LIMITS = { 2, 22, 400.0e6f, 960.0e6f, 1, 1, 17 };

static int  g_log_calls;
static char g_last_field[32];

static void capture_log(const char *field, const char *, const char *)
{
    g_log_calls++;
    snprintf(g_last_field, sizeof(g_last_field), "%s", field);
}

void setUp(void)   { g_log_calls = 0; g_last_field[0] = 0; }
void tearDown(void) {}

static void test_gueltige_werte_bleiben_unveraendert(void)
{
    RadioParams p = { 20, 433.175f, 250.0f, 11, 6, 8 };
    TEST_ASSERT_EQUAL_INT(0, sanitize_radio_params(p, ESP32_LIMITS, capture_log));
    TEST_ASSERT_EQUAL_INT(20, p.power);
    TEST_ASSERT_EQUAL_FLOAT(433.175f, p.freq);
    TEST_ASSERT_EQUAL_FLOAT(250.0f, p.bw);
    TEST_ASSERT_EQUAL_INT(11, p.sf);
    TEST_ASSERT_EQUAL_INT(6, p.cr);
    TEST_ASSERT_EQUAL_INT(8, p.country);
    TEST_ASSERT_EQUAL_INT(0, g_log_calls);
}

static void test_sentinels_bleiben_erhalten(void)
{
    // "nicht gesetzt": power -20, freq/bw/sf/cr 0 -- die Firmware loest sie selbst auf
    RadioParams p = { -20, 0.0f, 0.0f, 0, 0, 0 };
    TEST_ASSERT_EQUAL_INT(0, sanitize_radio_params(p, ESP32_LIMITS, capture_log));
    TEST_ASSERT_EQUAL_INT(-20, p.power);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, p.freq);
    TEST_ASSERT_EQUAL_INT(0, p.sf);
}

static void test_power_ausserhalb_wird_zum_sentinel(void)
{
    RadioParams p = { 99, 433.175f, 250.0f, 11, 6, 0 };
    TEST_ASSERT_EQUAL_INT(1, sanitize_radio_params(p, ESP32_LIMITS, capture_log));
    TEST_ASSERT_EQUAL_INT(-20, p.power);
    TEST_ASSERT_EQUAL_STRING("node_power", g_last_field);

    // #57: RF_POWER 1 is out of range on the RAK (lowest 2) and becomes 2, not the default 22; the ESP32 limits here take it
    RadioParams r = { 1, 433175000.0f, 1.0f, 11, 2, 8 };
    TEST_ASSERT_EQUAL_INT(1, sanitize_radio_params(r, NRF52_LIMITS, capture_log));
    TEST_ASSERT_EQUAL_INT(2, r.power);
    RadioParams e = { 1, 433.175f, 250.0f, 11, 6, 8 };
    TEST_ASSERT_EQUAL_INT(0, sanitize_radio_params(e, ESP32_LIMITS, capture_log));
    TEST_ASSERT_EQUAL_INT(1, e.power);
}

// TXP-MIN-01: -9..0 dBm can no longer be set. A node that stored such a value was meant to be quiet: it goes to
// 1 dBm, not to the board default (22 dBm).
static void test_leise_leistung_wird_eins_nicht_vorgabe(void)
{
    const RadioLimits esp = { 1, 22, 400.0f, 960.0f, 0, 0, 17 };
    const int quiet[] = { 0, -1, -4, -9 };
    for (int v : quiet)
    {
        RadioParams p = { v, 433.175f, 250.0f, 11, 6, 8 };
        TEST_ASSERT_EQUAL_INT(1, sanitize_radio_params(p, esp, capture_log));
        TEST_ASSERT_EQUAL_INT(1, p.power);
    }
    // never settable: no power stored yet, or garbage
    RadioParams g = { -10, 433.175f, 250.0f, 11, 6, 8 };
    sanitize_radio_params(g, esp, capture_log);
    TEST_ASSERT_EQUAL_INT(-20, g.power);
    RadioParams n = { -20, 433.175f, 250.0f, 11, 6, 8 };
    TEST_ASSERT_EQUAL_INT(0, sanitize_radio_params(n, esp, capture_log));
    TEST_ASSERT_EQUAL_INT(-20, n.power);

    // nRF52 (index units): 0 means "not set" there (#1132), as before
    const RadioLimits nrf = { 1, 22, 400.0e6f, 960.0e6f, 1, 1, 17 };
    RadioParams z = { 0, 433175000.0f, 1.0f, 11, 2, 8 };
    sanitize_radio_params(z, nrf, capture_log);
    TEST_ASSERT_EQUAL_INT(-20, z.power);
    RadioParams q = { -4, 433175000.0f, 1.0f, 11, 2, 8 };
    sanitize_radio_params(q, nrf, capture_log);
    TEST_ASSERT_EQUAL_INT(1, q.power);
}

// OW-PIN-01: --onewire gpio accepted pins above 7 on nRF52, the boot code reset them to 0 every time.
static void test_onewire_pin_ueberlebt_den_neustart(void)
{
    TEST_ASSERT_TRUE(repo_slurp("src/nrf52/nrf52_main.cpp").find("node_owgpio >") == std::string::npos);
    TEST_ASSERT_TRUE(repo_slurp("src/nrf52/nrf52_flash.cpp").find("pinRepairLoaded(pinBoardContext(PIN_FN_ONEWIRE), meshcom_settings.node_owgpio") != std::string::npos);
    // a fresh node uses the pin of the board; the old default 16 was only hidden by that reset
    TEST_ASSERT_TRUE(repo_slurp("src/meshcom_settings.h").find("node_owgpio, MC_PLATFORM_DEFAULT(36, 0)") != std::string::npos);
}

// TXP-SX127-01: a stored value above the limit goes to the limit, not to the default (RA-01: 10 dBm)
static void test_zu_hohe_leistung_wird_die_grenze(void)
{
    const RadioLimits sx127x = { 2, 20, 400.0f, 960.0f, 0, 0, 17 };
    const int stored[][2] = {{-9, 2}, {0, 2}, {1, 2}, {2, 2}, {17, 17}, {18, 17}, {19, 17}, {20, 20}, {21, 20}, {22, 20}};
    for (const auto &v : stored)
    {
        RadioParams p = { v[0], 433.175f, 250.0f, 11, 6, 8 };
        TEST_ASSERT_EQUAL_INT(v[0] == v[1] ? 0 : 1, sanitize_radio_params(p, sx127x, capture_log));
        TEST_ASSERT_EQUAL_INT(v[1], p.power);
    }
    // an SX126x board has no gap
    TEST_ASSERT_TRUE(txPowerAllowed(18, 1, 22));
    TEST_ASSERT_TRUE(txPowerAllowed(19, 1, 22));
    TEST_ASSERT_FALSE(txPowerAllowed(18, 2, 20));
    TEST_ASSERT_FALSE(txPowerAllowed(19, 2, 20));
    TEST_ASSERT_EQUAL_INT(17, txPowerClamp(19, 2, 20));
    TEST_ASSERT_EQUAL_INT(20, txPowerClamp(99, 2, 20));
    TEST_ASSERT_EQUAL_INT(2, txPowerClamp(-20, 2, 20));
    RadioParams g = { 23, 433.175f, 250.0f, 11, 6, 8 };
    sanitize_radio_params(g, sx127x, capture_log);
    TEST_ASSERT_EQUAL_INT(-20, g.power);
}

static void test_frequenz_muell_und_nan(void)
{
    RadioParams p = { 20, 1.0e9f, 250.0f, 11, 6, 0 };
    TEST_ASSERT_EQUAL_INT(1, sanitize_radio_params(p, ESP32_LIMITS, capture_log));
    TEST_ASSERT_EQUAL_FLOAT(0.0f, p.freq);

    RadioParams q = { 20, NAN, 250.0f, 11, 6, 0 };
    TEST_ASSERT_EQUAL_INT(1, sanitize_radio_params(q, ESP32_LIMITS, capture_log));
    TEST_ASSERT_EQUAL_FLOAT(0.0f, q.freq);

    // nRF52 rechnet in Hz
    RadioParams r = { 20, 433175000.0f, 1.0f, 11, 2, 8 };
    TEST_ASSERT_EQUAL_INT(0, sanitize_radio_params(r, NRF52_LIMITS, capture_log));
}

static void test_bandbreite_je_plattform(void)
{
    RadioParams e = { 20, 433.175f, 300.0f, 11, 6, 0 };     // ESP32: nur 125/250/500
    TEST_ASSERT_EQUAL_INT(1, sanitize_radio_params(e, ESP32_LIMITS, capture_log));
    TEST_ASSERT_EQUAL_FLOAT(0.0f, e.bw);

    RadioParams n = { 20, 433175000.0f, 250.0f, 11, 2, 0 };   // nRF52: Index 0..2, kHz-Wert ist Muell
    TEST_ASSERT_EQUAL_INT(1, sanitize_radio_params(n, NRF52_LIMITS, capture_log));
    TEST_ASSERT_EQUAL_FLOAT(0.0f, n.bw);

    RadioParams ok = { 20, 433175000.0f, 2.0f, 11, 2, 0 };
    TEST_ASSERT_EQUAL_INT(0, sanitize_radio_params(ok, NRF52_LIMITS, capture_log));
}

static void test_sf_und_cr_bereiche(void)
{
    RadioParams p = { 20, 433.175f, 250.0f, 13, 9, 0 };
    TEST_ASSERT_EQUAL_INT(2, sanitize_radio_params(p, ESP32_LIMITS, capture_log));
    TEST_ASSERT_EQUAL_INT(0, p.sf);
    TEST_ASSERT_EQUAL_INT(0, p.cr);

    RadioParams n = { 20, 433175000.0f, 1.0f, 5, 6, 0 };    // nRF52: cr ist Index 1..4, 6 ist Muell; sf 5 auch
    TEST_ASSERT_EQUAL_INT(2, sanitize_radio_params(n, NRF52_LIMITS, capture_log));
    TEST_ASSERT_EQUAL_INT(0, n.cr);
    TEST_ASSERT_EQUAL_INT(0, n.sf);
}

static void test_country_index(void)
{
    RadioParams p = { 20, 433.175f, 250.0f, 11, 6, 17 };    // max_country ist exklusiv
    TEST_ASSERT_EQUAL_INT(1, sanitize_radio_params(p, ESP32_LIMITS, capture_log));
    TEST_ASSERT_EQUAL_INT(0, p.country);
    RadioParams q = { 20, 433.175f, 250.0f, 11, 6, -1 };
    TEST_ASSERT_EQUAL_INT(1, sanitize_radio_params(q, ESP32_LIMITS, capture_log));
    TEST_ASSERT_EQUAL_INT(0, q.country);
}

static void test_alles_muell_zaehlt_jedes_feld(void)
{
    RadioParams p = { 127, -5.0f, 7.0f, 99, 99, 200 };
    TEST_ASSERT_EQUAL_INT(6, sanitize_radio_params(p, ESP32_LIMITS, capture_log));
    TEST_ASSERT_EQUAL_INT(6, g_log_calls);
}

static void test_ohne_logger(void)
{
    RadioParams p = { 127, 433.175f, 250.0f, 11, 6, 0 };
    TEST_ASSERT_EQUAL_INT(1, sanitize_radio_params(p, ESP32_LIMITS, NULL));
}

static void test_max_hop_text_plausibilitaet(void)
{
    // CS-01: eine alte Settings-Datei / ein fehlender NVS-Key liefert 0 --
    // ohne diesen Pfad wuerde die Node mit Hop-Limit 0 senden.
    int v = 0;
    TEST_ASSERT_TRUE(sanitize_max_hop_text(v, capture_log));
    TEST_ASSERT_EQUAL_INT(4, v);
    TEST_ASSERT_EQUAL_INT(1, g_log_calls);
    TEST_ASSERT_EQUAL_STRING("max_hop_text", g_last_field);

    // 7 ist die on-air Obergrenze MAX_HOP_LIMIT, als Einstellung nicht erlaubt
    v = 7;
    TEST_ASSERT_TRUE(sanitize_max_hop_text(v, capture_log));
    TEST_ASSERT_EQUAL_INT(4, v);

    v = -3;
    TEST_ASSERT_TRUE(sanitize_max_hop_text(v, NULL));
    TEST_ASSERT_EQUAL_INT(4, v);

    // gueltige Werte bleiben unangetastet und melden nichts
    g_log_calls = 0;
    for (int good = 1; good <= 6; good++)
    {
        v = good;
        TEST_ASSERT_FALSE(sanitize_max_hop_text(v, capture_log));
        TEST_ASSERT_EQUAL_INT(good, v);
    }
    TEST_ASSERT_EQUAL_INT(0, g_log_calls);
}

static void test_1132_resolve_tx_power_sentinels(void)
{
    // #1132: both "not set" sentinels (0 pre-v4.35p, -20 since upstream
    // 50c1ce59) resolve to the board default; anything else -- including a
    // valid negative SX1262 setting -- passes through untouched.
    TEST_ASSERT_EQUAL_INT(22, resolve_tx_power(-20, 22));
    TEST_ASSERT_EQUAL_INT(22, resolve_tx_power(0, 22));
    TEST_ASSERT_EQUAL_INT(-9, resolve_tx_power(-9, 22));
    TEST_ASSERT_EQUAL_INT(10, resolve_tx_power(10, 22));
    TEST_ASSERT_EQUAL_INT(22, resolve_tx_power(22, 22));
    TEST_ASSERT_EQUAL_INT(10, resolve_tx_power(-20, 10));
}

static void test_cstring_terminator(void)
{
    char ok[10] = "DK5EN-14";
    TEST_ASSERT_FALSE(sanitize_cstring(ok, sizeof(ok)));
    TEST_ASSERT_EQUAL_STRING("DK5EN-14", ok);

    char bad[10];
    memset(bad, 'A', sizeof(bad));
    TEST_ASSERT_TRUE(sanitize_cstring(bad, sizeof(bad)));
    TEST_ASSERT_EQUAL_INT(9, (int)strlen(bad));

    TEST_ASSERT_FALSE(sanitize_cstring(NULL, 10));
    TEST_ASSERT_FALSE(sanitize_cstring(bad, 0));
}

// TBEAM_1W (2S, BAT_MIN 6.5 V / BAT_MAX 8.1 V): nach einem Wipe liefert
// preferences.getFloat("node_maxv", 4.200) den 1S-Default. BAT-01 rechnet das
// Plausibilitaetsband relativ zu node_maxv (2.31..4.83 V), der 7.6-V-Pack faellt
// heraus, Anzeige bleibt dauerhaft auf "USB". Muss beim Laden auf 8.1 V zurueck.
static void test_maxv_2s_nach_wipe_auf_boardwert(void)
{
    float v = 4.2f;
    TEST_ASSERT_TRUE(sanitize_max_voltage(v, 6.5f, 8.1f, capture_log));
    TEST_ASSERT_EQUAL_FLOAT(8.1f, v);
    TEST_ASSERT_EQUAL_INT(1, g_log_calls);
    TEST_ASSERT_EQUAL_STRING("node_maxv", g_last_field);
}

static void test_maxv_plausible_werte_bleiben(void)
{
    float v = 8.2f;   // Issue #1053: von Hand gesetzter 2S-Wert
    TEST_ASSERT_FALSE(sanitize_max_voltage(v, 6.5f, 8.1f, capture_log));
    TEST_ASSERT_EQUAL_FLOAT(8.2f, v);

    v = 4.2f;         // 1S-Board, Default nach Wipe: unveraendert
    TEST_ASSERT_FALSE(sanitize_max_voltage(v, 3.3f, 4.1f, capture_log));
    TEST_ASSERT_EQUAL_FLOAT(4.2f, v);
    TEST_ASSERT_EQUAL_INT(0, g_log_calls);
}

static void test_maxv_grenze_null_und_nan(void)
{
    float v = 6.5f;   // gleich BAT_MIN: Prozentskala haette Nenner 0
    TEST_ASSERT_TRUE(sanitize_max_voltage(v, 6.5f, 8.1f, NULL));
    TEST_ASSERT_EQUAL_FLOAT(8.1f, v);

    v = 0.0f;
    TEST_ASSERT_TRUE(sanitize_max_voltage(v, 3.3f, 4.1f, NULL));
    TEST_ASSERT_EQUAL_FLOAT(4.1f, v);

    v = NAN;
    TEST_ASSERT_TRUE(sanitize_max_voltage(v, 3.3f, 4.1f, NULL));
    TEST_ASSERT_EQUAL_FLOAT(4.1f, v);
}

/* Boot path (esp32_flash.cpp sanitize_loaded_settings()): sanitize_radio_params(),
 * sanitize_max_hop_text(), then prodLockNormalise(), in that order, the fixed
 * counts summed. sanitize_loaded_settings() itself is not linkable in this env
 * (it reads the global meshcom_settings, Serial and the board's TX_POWER_*), so
 * bootSanitize() below replays its sequence over a stand-in struct. The three
 * calls are the real ones; only the glue is mirrored. The production default is
 * --nbrrelay on: node_sset4 bits 0x1800. */
struct BootSettings {
    int node_sset, node_sset4, node_pingtime, node_pingmax, node_specsamples, max_hop_pos;
    int node_postime, node_parm_time, node_stor, node_autoupd, node_updchan;
    float node_specstart, node_specend, node_specstep;
    char node_pingcall[20];
    int node_power, node_sf, node_cr, node_country, max_hop_text;
    float node_freq, node_bw;
};

static int bootSanitize(BootSettings &s, bool instrument)
{
    RadioParams p = { s.node_power, s.node_freq, s.node_bw, s.node_sf, s.node_cr, s.node_country };
    int fixed = sanitize_radio_params(p, ESP32_LIMITS, capture_log);
    if(fixed > 0)
    {
        s.node_power = p.power; s.node_freq = p.freq; s.node_bw = p.bw;
        s.node_sf = p.sf; s.node_cr = p.cr; s.node_country = p.country;
    }
    if(sanitize_max_hop_text(s.max_hop_text, capture_log))
        fixed++;
    return fixed + prodLockNormalise(s, instrument, true);
}

static void test_boot_nbrrelay_on_in_production(void)
{
    BootSettings s;
    memset(&s, 0, sizeof(s));
    s.node_parm_time = 15; s.node_autoupd = 1; s.node_pingmax = 5;
    s.node_specstart = 432.0f; s.node_specend = 434.0f; s.node_specstep = 0.025f;
    s.node_specsamples = 2048; s.max_hop_pos = 2;
    s.node_power = 20; s.node_freq = 433.175f; s.node_bw = 250.0f; s.node_sf = 11; s.node_cr = 6;
    s.node_country = 8; s.max_hop_text = 4;

    TEST_ASSERT_EQUAL_INT(1, bootSanitize(s, false));        /* fresh struct: only sset4 0 -> 0x1800 */
    TEST_ASSERT_EQUAL_HEX(0x1800, s.node_sset4);
    TEST_ASSERT_EQUAL_INT(0, bootSanitize(s, false));        /* second boot: idempotent */
    TEST_ASSERT_EQUAL_INT(0, g_log_calls);

    /* a corrupt radio field and the foreign sset4 bits are repaired in one boot, counts add up */
    s.node_power = 99;
    s.node_sset4 = 0x3B00;
    TEST_ASSERT_EQUAL_INT(2, bootSanitize(s, false));
    TEST_ASSERT_EQUAL_INT(-20, s.node_power);
    TEST_ASSERT_EQUAL_HEX(0x1800, s.node_sset4);

    s.node_sset4 = 0x0400 | 0x0002;
    bootSanitize(s, false);
    TEST_ASSERT_EQUAL_HEX(0x1C02, s.node_sset4);             /* --nbrdebug + foreign bit survive */

    s.node_sset4 = 0;
    TEST_ASSERT_EQUAL_INT(0, bootSanitize(s, true));         /* INSTRUMENT: as stored */
    TEST_ASSERT_EQUAL_HEX(0, s.node_sset4);
    s.node_sset4 = 0x3B00;
    bootSanitize(s, true);
    TEST_ASSERT_EQUAL_HEX(0x3B00, s.node_sset4);
}

/* TD-23: T-Deck backlight levels; 0 (panel off) and 17 are reset to the default */
static void test_backlight_level(void)
{
    int v = 0;
    TEST_ASSERT_TRUE(sanitize_backlight_level(v, 16, "node_bl_day", capture_log));
    TEST_ASSERT_EQUAL_INT(16, v);
    TEST_ASSERT_EQUAL_STRING("node_bl_day", g_last_field);

    v = 17;
    TEST_ASSERT_TRUE(sanitize_backlight_level(v, 4, "node_bl_night", capture_log));
    TEST_ASSERT_EQUAL_INT(4, v);

    v = -3;
    TEST_ASSERT_TRUE(sanitize_backlight_level(v, 4, "node_bl_night", capture_log));
    TEST_ASSERT_EQUAL_INT(4, v);
    TEST_ASSERT_EQUAL_INT(3, g_log_calls);

    const int ok[] = {1, 2, 8, 16};
    for (unsigned i = 0; i < 4; i++)
    {
        v = ok[i];
        TEST_ASSERT_FALSE(sanitize_backlight_level(v, 4, "node_bl_night", capture_log));
        TEST_ASSERT_EQUAL_INT(ok[i], v);
    }
    TEST_ASSERT_EQUAL_INT(3, g_log_calls);
}

/* SENS-04: node_dht_type is 11 or 22; 0 (wiped), 7, 33 and negatives fall back to 11. */
static void test_dht_type_sanitize(void)
{
    const int bad[] = {0, 7, 33, -1, 21, 12};
    for (unsigned i = 0; i < sizeof(bad) / sizeof(bad[0]); i++)
    {
        int v = bad[i];
        TEST_ASSERT_TRUE(sanitize_dht_type(v, capture_log));
        TEST_ASSERT_EQUAL_INT(11, v);
        TEST_ASSERT_EQUAL_STRING("node_dht", g_last_field);
    }
    int v = 22;
    TEST_ASSERT_FALSE(sanitize_dht_type(v, capture_log));
    TEST_ASSERT_EQUAL_INT(22, v);
    v = 11;
    TEST_ASSERT_FALSE(sanitize_dht_type(v, capture_log));
    TEST_ASSERT_EQUAL_INT(11, v);
}

static char g_new_value[8];
static void capture_new(const char *, const char *, const char *newv)
{
    g_log_calls++;
    snprintf(g_new_value, sizeof(g_new_value), "%s", newv);
}

static void test_ping_target_ungueltig_wird_geleert(void)
{
    char pc[10];

    snprintf(pc, sizeof(pc), "%s", "255.");
    TEST_ASSERT_TRUE(sanitize_ping_target(pc, sizeof(pc), "OE3XIR-12", capture_new));
    TEST_ASSERT_EQUAL_STRING("", pc);
    TEST_ASSERT_EQUAL_INT(1, g_log_calls);
    TEST_ASSERT_EQUAL_STRING("\"\"", g_new_value);

    snprintf(pc, sizeof(pc), "%s", "2025");
    TEST_ASSERT_TRUE(sanitize_ping_target(pc, sizeof(pc), "OE3XWJ-12", capture_log));
    TEST_ASSERT_EQUAL_STRING("", pc);

    snprintf(pc, sizeof(pc), "%s", "TEST");
    TEST_ASSERT_TRUE(sanitize_ping_target(pc, sizeof(pc), "OE3XIR-12", capture_log));
    TEST_ASSERT_EQUAL_STRING("", pc);

    snprintf(pc, sizeof(pc), "%s", "OE3XIR-12");   // own call
    TEST_ASSERT_TRUE(sanitize_ping_target(pc, sizeof(pc), "OE3XIR-12", NULL));
    TEST_ASSERT_EQUAL_STRING("", pc);
}

static void test_ping_target_gueltig_und_leer_bleiben(void)
{
    char pc[10];

    snprintf(pc, sizeof(pc), "%s", "DK5EN-1");
    g_log_calls = 0;
    TEST_ASSERT_FALSE(sanitize_ping_target(pc, sizeof(pc), "OE3XIR-12", capture_log));
    TEST_ASSERT_EQUAL_STRING("DK5EN-1", pc);
    TEST_ASSERT_EQUAL_INT(0, g_log_calls);

    pc[0] = 0;
    TEST_ASSERT_FALSE(sanitize_ping_target(pc, sizeof(pc), "OE3XIR-12", capture_log));
    TEST_ASSERT_EQUAL_INT(0, g_log_calls);
}

static void test_ping_target_ohne_terminator(void)
{
    char pc[4] = { '2', '0', '2', '5' };
    TEST_ASSERT_TRUE(sanitize_ping_target(pc, sizeof(pc), "OE3XIR-12", NULL));
    TEST_ASSERT_EQUAL_STRING("", pc);
}

// Install schedule (src/fw_schedule.h): ESP32 has no decode() clamp (nRF52 has), so sanitize_loaded_settings()
// must repair a corrupt delay / weekday / time itself. Unrepaired, node_audelay -1 prints "3" but computes as 0 and
// node_autime 5000 prints 03:00 but computes as 23:59 (the planner clamps, the printer falls back to defaults).
static void test_au_schedule_corrupt_values_go_to_defaults(void)
{
    int d = -1, w = 0, m = 5000;
    TEST_ASSERT_EQUAL_INT(2, fwSchedSanitize(d, w, m));
    TEST_ASSERT_EQUAL_INT(3, d);
    TEST_ASSERT_EQUAL_INT(0, w);
    TEST_ASSERT_EQUAL_INT(180, m);
    int d2 = 99, w2 = -4, m2 = -1;
    TEST_ASSERT_EQUAL_INT(3, fwSchedSanitize(d2, w2, m2));
    TEST_ASSERT_EQUAL_INT(3, d2);
    TEST_ASSERT_EQUAL_INT(0, w2);
    TEST_ASSERT_EQUAL_INT(180, m2);
    int dg = 7, wg = 7, mg = 1439; // valid edge values are kept
    TEST_ASSERT_EQUAL_INT(0, fwSchedSanitize(dg, wg, mg));
    TEST_ASSERT_EQUAL_INT(7, dg);
    TEST_ASSERT_EQUAL_INT(1439, mg);
}

// A RAK with --button gpio 1 stored hung in the first delay() of setup after every
// reboot: P0.01 is the 32 kHz crystal. Console and web were dead, a reflash kept it.
static std::string read_src(const char *path)
{
    return repo_slurp(path);
}

static void test_nrf52_reserved_pins(void)
{
    TEST_ASSERT_TRUE(mcPinReservedNrf52840(0));
    TEST_ASSERT_TRUE(mcPinReservedNrf52840(1));
    TEST_ASSERT_TRUE(mcPinReservedNrf52840(18));
    TEST_ASSERT_FALSE(mcPinReservedNrf52840(2));
    TEST_ASSERT_FALSE(mcPinReservedNrf52840(9));
    TEST_ASSERT_FALSE(mcPinReservedNrf52840(99));
}

static void test_nrf52_load_path_repairs_reserved_pins(void)
{
    const std::string src = read_src("src/nrf52/nrf52_flash.cpp");
    const size_t at = src.find("void sanitize_loaded_settings(void)");
    TEST_ASSERT_TRUE(at != std::string::npos);
    const std::string body = src.substr(at, 4000);
    TEST_ASSERT_TRUE_MESSAGE(body.find("mcPinReservedNrf52840(meshcom_settings.node_button_pin)") != std::string::npos, "button pin");
    TEST_ASSERT_TRUE_MESSAGE(body.find("mcPinReservedNrf52840(meshcom_settings.node_analog_pin)") != std::string::npos, "analog pin");
    TEST_ASSERT_TRUE_MESSAGE(body.find("mcPinReservedNrf52840(meshcom_settings.node_owgpio)") != std::string::npos, "onewire pin");
}

static void test_console_refuses_reserved_pins(void)
{
    for (const char *cmd : {"button gpio ", "analog gpio "})
        TEST_ASSERT_TRUE_MESSAGE(command_handler(cmd).find("mcPinReservedNrf52840") != std::string::npos, cmd);
}

static void test_au_schedule_esp32_load_path_calls_the_repair(void)
{
    FILE *f = repo_fopen("src/esp32/esp32_flash.cpp", "rb");
    TEST_ASSERT_NOT_NULL_MESSAGE(f, "src/esp32/esp32_flash.cpp not readable (run from the repo root)");
    static char buf[64 * 1024];
    size_t n = 0, r;
    std::string src;
    while ((r = fread(buf, 1, sizeof(buf), f)) > 0)
        src.append(buf, r), n += r;
    fclose(f);
    const size_t at = src.find("bool sanitize_loaded_settings(void)");
    TEST_ASSERT_TRUE(at != std::string::npos);
    const size_t end = src.find("\n}\n", at);
    const std::string body = src.substr(at, end - at);
    TEST_ASSERT_TRUE_MESSAGE(body.find("fixed += fwSchedSanitize(meshcom_settings.node_audelay, meshcom_settings.node_auday, meshcom_settings.node_autime)") != std::string::npos,
                             "sanitize_loaded_settings() does not repair the install schedule settings");
}

/* TEMP-SWAP-01: node_temp_swap is 0 or 1; ESP32 NVS does not clamp, so both load paths normalise anything else to 0. */
static void test_temp_swap_sanitize(void)
{
    const int bad[] = {2, 5, -1, 255};
    for (unsigned i = 0; i < sizeof(bad) / sizeof(bad[0]); i++)
    {
        int v = bad[i];
        TEST_ASSERT_TRUE(sanitize_temp_swap(v, capture_log));
        TEST_ASSERT_EQUAL_INT(0, v);
        TEST_ASSERT_EQUAL_STRING("node_tswap", g_last_field);
    }
    int v = 1;
    TEST_ASSERT_FALSE(sanitize_temp_swap(v, capture_log));
    TEST_ASSERT_EQUAL_INT(1, v);
    v = 0;
    TEST_ASSERT_FALSE(sanitize_temp_swap(v, capture_log));
    TEST_ASSERT_EQUAL_INT(0, v);

    const struct { const char *file; const char *fn; } paths[] = {
        {"src/esp32/esp32_flash.cpp", "bool sanitize_loaded_settings(void)"},
        {"src/nrf52/nrf52_flash.cpp", "void sanitize_loaded_settings(void)"},
    };
    for (const auto &p : paths)
    {
        const std::string src = read_src(p.file);
        const size_t at = src.find(p.fn);
        TEST_ASSERT_TRUE_MESSAGE(at != std::string::npos, p.file);
        const size_t end = src.find("\n}\n", at);
        TEST_ASSERT_TRUE_MESSAGE(src.substr(at, end - at).find("sanitize_temp_swap(meshcom_settings.node_temp_swap") != std::string::npos, p.file);
    }
}

/* SENS-05: both settings load paths run sanitize_dht_type(), so a stored 15 never shows in --info/--persiststat. */
static void test_dht_type_sanitised_on_both_load_paths(void)
{
    const struct { const char *file; const char *fn; } paths[] = {
        {"src/esp32/esp32_flash.cpp", "bool sanitize_loaded_settings(void)"},
        {"src/nrf52/nrf52_flash.cpp", "void sanitize_loaded_settings(void)"},
    };
    for (const auto &p : paths)
    {
        const std::string src = read_src(p.file);
        const size_t at = src.find(p.fn);
        TEST_ASSERT_TRUE_MESSAGE(at != std::string::npos, p.file);
        const size_t end = src.find("\n}\n", at);
        TEST_ASSERT_TRUE_MESSAGE(src.substr(at, end - at).find("sanitize_dht_type(meshcom_settings.node_dht_type") != std::string::npos, p.file);
    }
    int v = 15; /* inside the schema range 11..22, still invalid */
    TEST_ASSERT_TRUE(sanitize_dht_type(v, capture_log));
    TEST_ASSERT_EQUAL_INT(11, v);
}

/* DHT-PROBE-01: "found" means a read returned numbers, never the driver's static type name. */
static void test_dht_probe_no_sensor_never_found(void)
{
    bool found = false;
    uint8_t tries = 3;
    for (int i = 0; i < 3; i++)
        dht_probe_step(found, tries, false);
    TEST_ASSERT_FALSE(found);
    TEST_ASSERT_EQUAL_UINT8(0, tries);
    dht_probe_step(found, tries, false); /* stays at 0 */
    TEST_ASSERT_EQUAL_UINT8(0, tries);
}

static void test_dht_probe_valid_read_found(void)
{
    bool found = false;
    uint8_t tries = 3;
    dht_probe_step(found, tries, false);
    TEST_ASSERT_FALSE(found);
    TEST_ASSERT_EQUAL_UINT8(2, tries);
    dht_probe_step(found, tries, true);
    TEST_ASSERT_TRUE(found);
    TEST_ASSERT_EQUAL_UINT8(0, tries);
}

static void test_dht_found_survives_bad_read(void)
{
    bool found = true;
    uint8_t tries = 0;
    dht_probe_step(found, tries, false);
    TEST_ASSERT_TRUE(found);
    dht_probe_step(found, tries, true);
    TEST_ASSERT_TRUE(found);
}

static void test_dht_status_words(void)
{
    TEST_ASSERT_EQUAL_STRING("found", dht_status_word(true, true, 0));
    TEST_ASSERT_EQUAL_STRING("read error", dht_status_word(true, false, 0));
    TEST_ASSERT_EQUAL_STRING("probing", dht_status_word(false, false, 2));
    TEST_ASSERT_EQUAL_STRING("not found", dht_status_word(false, false, 0));
    /* the status line buffer is 16 bytes: " (" + word + ")" + NUL */
    const char *all[] = { dht_status_word(true, true, 0), dht_status_word(true, false, 0),
                          dht_status_word(false, false, 2), dht_status_word(false, false, 0) };
    for (const char *w : all)
        TEST_ASSERT_TRUE(strlen(w) + 4 <= 16);
}

static void test_dht_init_has_no_static_found(void)
{
    const std::string ow = read_src("src/onewire_functions.cpp");
    TEST_ASSERT_TRUE(ow.find("dht_probe_step(") != std::string::npos);
    TEST_ASSERT_TRUE(ow.find("dht_name_matches(") == std::string::npos);
    TEST_ASSERT_TRUE(ow.find("Unified Sensor found") == std::string::npos);
    const std::string cmd = command_source();
    TEST_ASSERT_TRUE_MESSAGE(cmd.find("dht_status_word(") != std::string::npos, "command code");
    const std::string esp = read_src("src/esp32/esp32_main.cpp");
    TEST_ASSERT_TRUE_MESSAGE(esp.find("if(dht_found)") == std::string::npos, "esp32_main.cpp gate");
    const std::string nrf = read_src("src/nrf52/nrf52_main.cpp");
    TEST_ASSERT_TRUE_MESSAGE(nrf.find("if(dht_found)") == std::string::npos, "nrf52_main.cpp gate");
}

/* WIFI-TXP-01 (upstream #1353): node_wifi_power is dBm; legacy default 60 was 0.25 dBm units. */
static int wifi_fix(int v, bool expect_corrected, int expect)
{
    g_log_calls = 0;
    bool r = sanitize_wifi_power(v, capture_log);
    TEST_ASSERT_EQUAL(expect_corrected, r);
    TEST_ASSERT_EQUAL_INT(expect, v);
    TEST_ASSERT_EQUAL_INT(expect_corrected ? 1 : 0, g_log_calls);
    return v;
}

static void test_wifi_power_sanitize(void)
{
    wifi_fix(60, true, 15);
    wifi_fix(15, false, 15);
    wifi_fix(2, false, 2);
    wifi_fix(20, false, 20);
    wifi_fix(21, true, 5);
    wifi_fix(84, true, 20);
    wifi_fix(85, true, 15);
    wifi_fix(0, true, 15);
    wifi_fix(-5, true, 15);
    wifi_fix(200, true, 15);
    wifi_fix(INT_MIN, true, 15);
    wifi_fix(INT_MAX, true, 15);
    int v = 60;
    TEST_ASSERT_TRUE(sanitize_wifi_power(v, nullptr));
    TEST_ASSERT_EQUAL_INT(15, v);
}

static void test_wifi_power_idf_arg(void)
{
    TEST_ASSERT_EQUAL_INT(60, wifi_power_idf_arg(15));
    TEST_ASSERT_EQUAL_INT(8, wifi_power_idf_arg(2));
    TEST_ASSERT_EQUAL_INT(80, wifi_power_idf_arg(20));
    TEST_ASSERT_EQUAL_INT(32, wifi_power_idf_arg(8));
    for (int d = -300; d <= 300; d++)
    {
        int a = wifi_power_idf_arg(d);
        TEST_ASSERT_TRUE(a >= 8 && a <= 84);
    }
    TEST_ASSERT_TRUE(wifi_power_idf_arg(INT_MIN) >= 8 && wifi_power_idf_arg(INT_MIN) <= 84);
    TEST_ASSERT_TRUE(wifi_power_idf_arg(INT_MAX) >= 8 && wifi_power_idf_arg(INT_MAX) <= 84);
}

/* WIFI-TXP-02: the ESP-IDF argument follows the same 2..20 dBm rule as --wifitxpower (it clamped at 21). */
static void test_wifi_power_idf_arg_follows_rule_max(void)
{
    TEST_ASSERT_EQUAL_INT(80, wifi_power_idf_arg(21));
    TEST_ASSERT_EQUAL_INT(80, wifi_power_idf_arg(84));
    TEST_ASSERT_EQUAL_INT(80, wifi_power_idf_arg(WIFI_TXPOWER_DBM_MAX));
    TEST_ASSERT_EQUAL_INT(4 * WIFI_TXPOWER_DBM_MIN, wifi_power_idf_arg(0));
}

static int8_t wifi_old_arg(int v) { return (int8_t)v * 4; }

static void test_wifi_power_old_formula_regression(void)
{
    int old = wifi_old_arg(60);
    TEST_ASSERT_TRUE(old < 8 || old > 84);
    int v = 60;
    sanitize_wifi_power(v, nullptr);
    TEST_ASSERT_EQUAL_INT(60, wifi_power_idf_arg(v));
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_gueltige_werte_bleiben_unveraendert);
    RUN_TEST(test_sentinels_bleiben_erhalten);
    RUN_TEST(test_power_ausserhalb_wird_zum_sentinel);
    RUN_TEST(test_leise_leistung_wird_eins_nicht_vorgabe);
    RUN_TEST(test_onewire_pin_ueberlebt_den_neustart);
    RUN_TEST(test_zu_hohe_leistung_wird_die_grenze);
    RUN_TEST(test_frequenz_muell_und_nan);
    RUN_TEST(test_bandbreite_je_plattform);
    RUN_TEST(test_sf_und_cr_bereiche);
    RUN_TEST(test_country_index);
    RUN_TEST(test_alles_muell_zaehlt_jedes_feld);
    RUN_TEST(test_ohne_logger);
    RUN_TEST(test_max_hop_text_plausibilitaet);
    RUN_TEST(test_1132_resolve_tx_power_sentinels);
    RUN_TEST(test_cstring_terminator);
    RUN_TEST(test_maxv_2s_nach_wipe_auf_boardwert);
    RUN_TEST(test_maxv_plausible_werte_bleiben);
    RUN_TEST(test_maxv_grenze_null_und_nan);
    RUN_TEST(test_boot_nbrrelay_on_in_production);
    RUN_TEST(test_backlight_level);
    RUN_TEST(test_dht_type_sanitize);
    RUN_TEST(test_ping_target_ungueltig_wird_geleert);
    RUN_TEST(test_ping_target_gueltig_und_leer_bleiben);
    RUN_TEST(test_ping_target_ohne_terminator);
    RUN_TEST(test_au_schedule_corrupt_values_go_to_defaults);
    RUN_TEST(test_au_schedule_esp32_load_path_calls_the_repair);
    RUN_TEST(test_nrf52_reserved_pins);
    RUN_TEST(test_nrf52_load_path_repairs_reserved_pins);
    RUN_TEST(test_console_refuses_reserved_pins);
    RUN_TEST(test_dht_type_sanitised_on_both_load_paths);
    RUN_TEST(test_temp_swap_sanitize);
    RUN_TEST(test_dht_probe_no_sensor_never_found);
    RUN_TEST(test_dht_probe_valid_read_found);
    RUN_TEST(test_dht_found_survives_bad_read);
    RUN_TEST(test_dht_status_words);
    RUN_TEST(test_dht_init_has_no_static_found);
    RUN_TEST(test_wifi_power_sanitize);
    RUN_TEST(test_wifi_power_idf_arg);
    RUN_TEST(test_wifi_power_idf_arg_follows_rule_max);
    RUN_TEST(test_wifi_power_old_formula_regression);
    return UNITY_END();
}
