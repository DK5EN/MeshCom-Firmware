// Twin test for countryProfile() (test plan U6, audit row D3-05).
//
// This is the first of the N1 characterization tests, and it is possible at
// all because the C5 carve-out moved the country table into its own
// translation unit that depends on nothing but the per-variant configuration
// macros -- no meshcom_settings, no radio globals.
//
// "Twin" here means built twice rather than run twice: the two platform sides
// differ only in those macros, so each native env supplies one variant's
// header (test/test_country_twin/stubs_esp32 and stubs_nrf52) and, for the
// nRF52 side, -D BOARD_RAK4630.
//
//   pio test -e native_country_esp32 -f test_country_twin
//   pio test -e native_country_nrf52 -f test_country_twin
//
// The pass condition is NOT "the two sides agree" -- they must not, the
// values are in different units (OPT-D14): MHz against Hz, kHz against a
// bandwidth index, a 4/N denominator against a coding-rate index. The pass
// condition is that each side still produces the table it produced before the
// unification, so the committed files under test/golden/native/ are the
// evidence, not this source.
//
// The table is also printed on every run, so regenerating a committed file
// after a deliberate change is a copy-paste from the test output rather than
// a hand edit.

#include <unity.h>
#include "../support/repo_file.h"

#include <stdio.h>
#include <string.h>
#include <string>

#include <configuration.h>
#include <country_profile.h>

#if defined(BOARD_RAK4630) || defined(USE_HELTEC_T114) || defined(BOARD_T_ECHO)
#define SIDE "nrf52"
#else
#define SIDE "esp32"
#endif

#define EXPECTED_PATH "test/golden/native/country-profile-" SIDE ".txt"

// 1..15 is the range --setctry accepts; 0 and 16 are there because the switch
// has a `default` and someone will eventually ask what it does with them.
static const int CODES[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9,
                            10, 11, 12, 13, 14, 15, 16};
static const int N_CODES = sizeof(CODES) / sizeof(CODES[0]);

void setUp(void) {}
void tearDown(void) {}

// One line per code, in the committed files' format. Country 7 is the one
// code that is not a table entry -- it validates what is already stored
// rather than assigning literals -- so it has no tuple to print.
static void format_row(int code, char *out, size_t n)
{
    CountryProfile p;
    memset(&p, 0, sizeof(p));
    if (!countryProfile(code, p))
    {
        snprintf(out, n, "%2d  MANUAL (not a table entry)", code);
        return;
    }
    snprintf(out, n, "%2d  freq=%.6f bw=%.1f sf=%d cr=%d track=%.6f preamble=%d",
             code, (double)p.freq, (double)p.bw, p.sf, p.cr,
             (double)p.track_freq, p.preamble);
}

static void test_country_7_is_not_a_table_entry(void)
{
    // The C5 carve lifted country 7 out of the switch, which left `default`
    // free to catch it and hand back the EU profile -- manual mode would have
    // silently become EU. This is that trap, pinned.
    CountryProfile p;
    memset(&p, 0, sizeof(p));
    TEST_ASSERT_FALSE(countryProfile(7, p));
}

static void test_every_other_code_is_a_table_entry(void)
{
    for (int i = 0; i < N_CODES; i++)
    {
        if (CODES[i] == 7)
            continue;
        CountryProfile p;
        memset(&p, 0, sizeof(p));
        char msg[64];
        snprintf(msg, sizeof(msg), "code %d", CODES[i]);
        TEST_ASSERT_TRUE_MESSAGE(countryProfile(CODES[i], p), msg);
    }
}

static void test_unknown_codes_fall_to_the_eu_default(void)
{
    // 0 and 16 have no row; the `default` is EU. Worth pinning because
    // "unknown country code" is exactly what a corrupt settings blob
    // produces. Code 3 (EA) used to fall here too; it has its own row since
    // RF-EA-PRE-01 (see test_ea_uses_the_short_preamble).
    CountryProfile eu, zero, sixteen;
    memset(&eu, 0, sizeof(eu));
    memset(&zero, 0, sizeof(zero));
    memset(&sixteen, 0, sizeof(sixteen));
    countryProfile(99, eu);
    countryProfile(0, zero);
    countryProfile(16, sixteen);
    TEST_ASSERT_EQUAL_MEMORY(&eu, &zero, sizeof(eu));
    TEST_ASSERT_EQUAL_MEMORY(&eu, &sixteen, sizeof(eu));
}

// RF-UK-CR-01: UK (1) and UK8 (9) set CR 4/6 on ESP32 (denominator 6) but
// CR 4/5 on the nRF52 (index 1). Both sides must send 4/6, which on the
// SX126x index scale (radio_units.h: index 1..4 = 4/5..4/8) is index 2.
static void test_uk_coding_rate_is_4_6_on_both_platforms(void)
{
    const int uk_codes[] = {1, 9};
    for (int i = 0; i < 2; i++)
    {
        CountryProfile p;
        memset(&p, 0, sizeof(p));
        TEST_ASSERT_TRUE(countryProfile(uk_codes[i], p));
        char msg[64];
        snprintf(msg, sizeof(msg), "code %d", uk_codes[i]);
#if defined(BOARD_RAK4630) || defined(USE_HELTEC_T114) || defined(BOARD_T_ECHO)
        TEST_ASSERT_EQUAL_INT_MESSAGE(2, p.cr, msg);   // index 2 = 4/6
#else
        TEST_ASSERT_EQUAL_INT_MESSAGE(6, p.cr, msg);   // denominator 6 = 4/6
#endif
    }
}

// RF-EA-PRE-01: EA (3) moved to the 8-symbol preamble like EU8; it used to
// fall to the EU default with LORA_PREAMBLE_LENGTH (32). Everything else
// stays the EU default.
static void test_ea_uses_the_short_preamble(void)
{
    CountryProfile ea, eu;
    memset(&ea, 0, sizeof(ea));
    memset(&eu, 0, sizeof(eu));
    TEST_ASSERT_TRUE(countryProfile(3, ea));
    TEST_ASSERT_TRUE(countryProfile(0, eu));
    TEST_ASSERT_EQUAL_INT(8, ea.preamble);
    TEST_ASSERT_EQUAL_FLOAT(eu.freq, ea.freq);
    TEST_ASSERT_EQUAL_FLOAT(eu.bw, ea.bw);
    TEST_ASSERT_EQUAL_INT(eu.sf, ea.sf);
    TEST_ASSERT_EQUAL_INT(eu.cr, ea.cr);
    TEST_ASSERT_EQUAL_FLOAT(eu.track_freq, ea.track_freq);
}

// RF-EU-RETIRE-01: EU (0) is retired. countryCanonical() maps it to EU8 (8),
// every other code passes through, and even a node that still asks for 0
// gets exactly the EU8 tuple, 8-symbol preamble included.
static void test_eu_is_retired_and_runs_as_eu8(void)
{
    TEST_ASSERT_EQUAL_INT(8, countryCanonical(0));
    for (int c = 1; c <= 16; c++)
        TEST_ASSERT_EQUAL_INT(c, countryCanonical(c));

    CountryProfile eu, eu8, unknown;
    memset(&eu, 0, sizeof(eu));
    memset(&eu8, 0, sizeof(eu8));
    memset(&unknown, 0, sizeof(unknown));
    TEST_ASSERT_TRUE(countryProfile(0, eu));
    TEST_ASSERT_TRUE(countryProfile(8, eu8));
    TEST_ASSERT_TRUE(countryProfile(16, unknown));
    TEST_ASSERT_EQUAL_MEMORY(&eu8, &eu, sizeof(eu));
    TEST_ASSERT_EQUAL_INT(8, unknown.preamble);
}

static void test_only_868_has_no_track_frequency(void)
{
    for(int code = 0; code <= 16; code++)
    {
        CountryProfile p;
        memset(&p, 0, sizeof(p));
        if(countryProfile(code, p))
            TEST_ASSERT_EQUAL_INT_MESSAGE(code != 5, countryHasTrackFreq(p.track_freq), "country");
    }
}

bool tloraHasTrackFreq(float track_freq);    // tlora.cpp

static void test_tlora_v21_never_queues_lora_aprs(void)
{
    CountryProfile p;
    memset(&p, 0, sizeof(p));
    TEST_ASSERT_TRUE(countryProfile(0, p));
    TEST_ASSERT_TRUE(countryHasTrackFreq(p.track_freq));
    TEST_ASSERT_FALSE(tloraHasTrackFreq(p.track_freq));
}

static void test_track_freq_is_per_platform_unit(void)
{
    // RF-09 (OPT-D14): Poland (15) used to carry a bare 434.855f in the shared
    // track_freq column, which is MHz -- right on ESP32, 434.855 Hz on the
    // nRF52 (RADIOLIB_ERR_INVALID_FREQUENCY on --track on). Every other
    // table-driven code must keep track_freq == this platform's
    // LORA_APRS_FREQUENCY, so the split cannot drift. Code 5 (868) is the
    // documented 999 "none" sentinel (RF-08) and is pinned as such.
    CountryProfile p;
    memset(&p, 0, sizeof(p));
    TEST_ASSERT_TRUE(countryProfile(15, p));
#if defined(BOARD_RAK4630) || defined(USE_HELTEC_T114) || defined(BOARD_T_ECHO)
    TEST_ASSERT_FLOAT_WITHIN(1.0f, 434855000.0f, p.track_freq);
#else
    TEST_ASSERT_FLOAT_WITHIN(1e-3f, 434.855f, p.track_freq);
#endif

    for (int i = 0; i < N_CODES; i++)
    {
        int code = CODES[i];
        if (code == 7 || code == 15)
            continue;
        memset(&p, 0, sizeof(p));
        TEST_ASSERT_TRUE(countryProfile(code, p));
        char msg[64];
        snprintf(msg, sizeof(msg), "code %d", code);
        if (code == 5)
            TEST_ASSERT_EQUAL_FLOAT_MESSAGE(999.0f, p.track_freq, msg);
        else
            TEST_ASSERT_EQUAL_FLOAT_MESSAGE((float)LORA_APRS_FREQUENCY,
                                            p.track_freq, msg);
    }
}

#if defined(BOARD_RAK4630) || defined(USE_HELTEC_T114) || defined(BOARD_T_ECHO)
// F4: LoRa-APRS of the SX126x boards. Literal register values: only PL (15) has its own frequency,
// SF and CR; every other code keeps 433775000 Hz SF12 CR 4/5, US (10) sends SF7 CR 4/6.
static void test_lora_aprs_parameters_per_country(void)
{
    for (int i = 0; i < N_CODES; i++)
    {
        const int code = CODES[i];
        const LoraAprsRf rf = countryLoraAprsRf(code);
        char msg[64];
        snprintf(msg, sizeof(msg), "code %d", code);
        const bool pl = (code == 15);
        const bool us = (code == 10);
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(pl ? 434855000u : 433775000u, rf.freq, msg);
        TEST_ASSERT_EQUAL_INT_MESSAGE(pl ? 9 : (us ? 7 : 12), rf.tx_sf, msg);
        TEST_ASSERT_EQUAL_INT_MESSAGE(pl ? 3 : (us ? 2 : 1), rf.tx_cr, msg);
        TEST_ASSERT_EQUAL_INT_MESSAGE(pl ? 9 : 12, rf.rx_sf, msg);
        TEST_ASSERT_EQUAL_INT_MESSAGE(pl ? 3 : 1, rf.rx_cr, msg);
    }
}

// F4: lora_setchip.cpp needs the radio driver and is not host-buildable, so the call site is pinned
// in the source: the nRF52 half of lora_setchip_aprs() takes all five values from the function.
static void test_lora_setchip_aprs_uses_the_country_parameters(void)
{
    const std::string src = repo_slurp("src/lora_setchip.cpp");
    const size_t from = src.find("bool lora_setchip_aprs()");
    TEST_ASSERT_TRUE(from != std::string::npos);
    const size_t to = src.find("\n#else", from);
    TEST_ASSERT_TRUE(to != std::string::npos);
    const std::string body = src.substr(from, to - from);

    const size_t rx = body.find("Radio.SetRxConfig(");
    const size_t tx = body.find("Radio.SetTxConfig(");
    TEST_ASSERT_TRUE(rx != std::string::npos && tx != std::string::npos && rx < tx);
    const std::string rxCall = body.substr(rx, tx - rx);
    const std::string txCall = body.substr(tx);

    TEST_ASSERT_TRUE(body.find("countryLoraAprsRf(meshcom_settings.node_country)") != std::string::npos);
    TEST_ASSERT_TRUE(body.find("Radio.SetChannel(aprs.freq)") != std::string::npos);
    TEST_ASSERT_TRUE(rxCall.find("aprs.rx_sf") != std::string::npos);
    TEST_ASSERT_TRUE(rxCall.find("aprs.rx_cr") != std::string::npos);
    TEST_ASSERT_TRUE(txCall.find("aprs.tx_sf") != std::string::npos);
    TEST_ASSERT_TRUE(txCall.find("aprs.tx_cr") != std::string::npos);
    TEST_ASSERT_TRUE(body.find("LORA_APRS_SPREADING_FACTOR") == std::string::npos);
    TEST_ASSERT_TRUE(body.find("(uint32_t)LORA_APRS_FREQUENCY") == std::string::npos);
}
#endif

static void test_table_matches_the_committed_baseline(void)
{
    printf("\n--- countryProfile(), " SIDE " side ---\n");
    char rows[N_CODES][128];
    for (int i = 0; i < N_CODES; i++)
    {
        format_row(CODES[i], rows[i], sizeof(rows[i]));
        printf("%s\n", rows[i]);
    }
    printf("--- end, baseline: " EXPECTED_PATH " ---\n\n");

    FILE *f = repo_fopen(EXPECTED_PATH, "r");
    TEST_ASSERT_NOT_NULL_MESSAGE(
        f, "no committed baseline at " EXPECTED_PATH
           " -- copy the table printed above into it");

    char line[128];
    int i = 0;
    while (fgets(line, sizeof(line), f) && i < N_CODES)
    {
        size_t len = strlen(line);
        while (len && (line[len - 1] == '\n' || line[len - 1] == '\r'))
            line[--len] = '\0';
        if (len == 0 || line[0] == '#')
            continue;
        char msg[256];
        snprintf(msg, sizeof(msg), "row %d: baseline %s", i, line);
        TEST_ASSERT_EQUAL_STRING_MESSAGE(line, rows[i], msg);
        i++;
    }
    fclose(f);
    TEST_ASSERT_EQUAL_INT_MESSAGE(N_CODES, i,
                                  "baseline has a different number of rows");
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_country_7_is_not_a_table_entry);
    RUN_TEST(test_every_other_code_is_a_table_entry);
    RUN_TEST(test_unknown_codes_fall_to_the_eu_default);
    RUN_TEST(test_uk_coding_rate_is_4_6_on_both_platforms);
    RUN_TEST(test_ea_uses_the_short_preamble);
    RUN_TEST(test_eu_is_retired_and_runs_as_eu8);
    RUN_TEST(test_track_freq_is_per_platform_unit);
    RUN_TEST(test_only_868_has_no_track_frequency);
    RUN_TEST(test_tlora_v21_never_queues_lora_aprs);
#if defined(BOARD_RAK4630) || defined(USE_HELTEC_T114) || defined(BOARD_T_ECHO)
    RUN_TEST(test_lora_aprs_parameters_per_country);
    RUN_TEST(test_lora_setchip_aprs_uses_the_country_parameters);
#endif
    RUN_TEST(test_table_matches_the_committed_baseline);
    return UNITY_END();
}
