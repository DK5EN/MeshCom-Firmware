// FORMAL-02 B8: pure helpers of src/spectral_sweep.h.
//
//   pio test -e native_spectral_sweep

#include <unity.h>

#include <cctype>
#include <map>
#include <set>
#include <string>
#include <vector>

#include <spectral_sweep.h>

#include "../support/repo_file.h"
#include "../support/command_source.h"

void setUp(void) {}
void tearDown(void) {}

static void test_range_433(void)
{
    SpecSweepRange r = specSweepRangeFor(433.175f);
    TEST_ASSERT_EQUAL_FLOAT(432.0f, r.start);
    TEST_ASSERT_EQUAL_FLOAT(434.0f, r.end);
    TEST_ASSERT_EQUAL_FLOAT(0.025f, r.step);
    TEST_ASSERT_EQUAL_INT(2048, r.samples);
}

static void test_range_869(void)
{
    SpecSweepRange r = specSweepRangeFor(869.525f);
    TEST_ASSERT_EQUAL_FLOAT(863.0f, r.start);
    TEST_ASSERT_EQUAL_FLOAT(870.0f, r.end);
    TEST_ASSERT_EQUAL_FLOAT(0.100f, r.step);
    TEST_ASSERT_EQUAL_INT(2048, r.samples);
}

// The cap in specSweepStepCount() makes a check of its own result vacuous at the limit: the window
// itself (end - start) / step must fit the result store, or the cap would silently cut the sweep.
static bool windowFitsStore(const SpecSweepRange &r)
{
    return (r.end - r.start) / r.step < SPS_MAX_STEPS - 0.5f;
}

static void test_step_counts(void)
{
    SpecSweepRange a = specSweepRangeFor(433.175f);
    SpecSweepRange b = specSweepRangeFor(869.525f);
    TEST_ASSERT_EQUAL_INT(81, specSweepStepCount(a));
    TEST_ASSERT_EQUAL_INT(71, specSweepStepCount(b));
    TEST_ASSERT_TRUE(windowFitsStore(a));
    TEST_ASSERT_TRUE(windowFitsStore(b));
}

// SPECTRUM-RANGE-01: every country row's centre frequency (src/country_profile.cpp kCountryRfProfiles,
// ESP32 column) must lie inside the scanned window with its widest channel (250 kHz) and the window
// must fit the result store. Before the fix only the 432-434 and 863-870 MHz windows existed, so UK,
// UK8, VR2, 435, 436, 442 and 915 scanned a window that does not contain their channel.
static void test_every_country_channel_inside_window(void)
{
    static const struct { const char *name; float mhz; float bw; int steps; } rows[] = {
        {"EU8/EU/EA/PL/US", 433.175f, 250, 81}, {"ON", 433.175f, 125, 81}, {"UK", 439.9125f, 125, 81},
        {"UK8", 439.9125f, 125, 81}, {"LA", 433.925f, 125, 81}, {"868", 869.525f, 250, 71}, {"915", 906.875f, 250, 71},
        {"VR2", 435.775f, 250, 81}, {"435", 435.750f, 250, 81}, {"436", 436.250f, 250, 81}, {"442", 442.000f, 250, 81},
        {"MAN low", 430.100f, 250, 81}, {"MAN 439", 439.000f, 125, 81}, {"edge 433.95/125", 433.95f, 125, 81},
    };
    for (unsigned i = 0; i < sizeof(rows) / sizeof(rows[0]); i++)
    {
        const SpecSweepRange r = specSweepRangeFor(rows[i].mhz, rows[i].bw);
        const float half = rows[i].bw / 2000.0f;
        TEST_ASSERT_TRUE_MESSAGE(r.start <= rows[i].mhz - half, rows[i].name);
        TEST_ASSERT_TRUE_MESSAGE(r.end >= rows[i].mhz + half, rows[i].name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(rows[i].steps, specSweepStepCount(r), rows[i].name);
        TEST_ASSERT_TRUE_MESSAGE(windowFitsStore(r), rows[i].name);
    }
}

// The windows that already fit stay byte-for-byte as before (no change for EU8, LA, 868 users).
static void test_fitting_windows_unchanged(void)
{
    const float in433[] = {433.175f, 433.925f};
    const float bw433[] = {250.0f, 125.0f};
    for (unsigned i = 0; i < 2; i++)
    {
        SpecSweepRange r = specSweepRangeFor(in433[i], bw433[i]);
        TEST_ASSERT_EQUAL_FLOAT(432.0f, r.start);
        TEST_ASSERT_EQUAL_FLOAT(434.0f, r.end);
    }
    SpecSweepRange r = specSweepRangeFor(869.525f, 250.0f);
    TEST_ASSERT_EQUAL_FLOAT(863.0f, r.start);
    TEST_ASSERT_EQUAL_FLOAT(870.0f, r.end);
    // UK: 439.9125 MHz, 125 kHz -> 438.900..440.900 (start on the 25 kHz grid)
    r = specSweepRangeFor(439.9125f, 125.0f);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 438.900f, r.start);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 440.900f, r.end);
    TEST_ASSERT_EQUAL_FLOAT(0.025f, r.step);
    // 915: 906.875 MHz -> 903.300..910.300 (100 kHz grid)
    r = specSweepRangeFor(906.875f, 250.0f);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 903.300f, r.start);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 910.300f, r.end);
    TEST_ASSERT_EQUAL_FLOAT(0.100f, r.step);
}

static void test_level_table(void)
{
    TEST_ASSERT_EQUAL_UINT8(0, specSweepLevel(0, 2048));
    TEST_ASSERT_EQUAL_UINT8(1, specSweepLevel(1, 2048));      // tiny but non-zero stays visible
    TEST_ASSERT_EQUAL_UINT8(8, specSweepLevel(1024, 2048));   // 7.5 rounds to 8
    TEST_ASSERT_EQUAL_UINT8(15, specSweepLevel(2048, 2048));
    TEST_ASSERT_EQUAL_UINT8(15, specSweepLevel(60000, 2048)); // clamp
    TEST_ASSERT_EQUAL_UINT8(0, specSweepLevel(5, 0));
}

static void test_alpha_table(void)
{
    TEST_ASSERT_EQUAL_FLOAT(0.2f, specSweepAlpha(1));   // 1/15 < 0.2
    TEST_ASSERT_EQUAL_FLOAT(0.2f, specSweepAlpha(3));   // 0.2 exactly
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.533f, specSweepAlpha(8));
    TEST_ASSERT_EQUAL_FLOAT(1.0f, specSweepAlpha(15));
}

// Shading regression: half the samples in a bin must not shade like a near-empty one.
static void test_shading_regression(void)
{
    float fixedA = specSweepAlpha(specSweepLevel(1024, 2048));
    TEST_ASSERT_FLOAT_WITHIN(0.04f, 0.5f, fixedA);
    TEST_ASSERT_TRUE(fixedA > 0.4f);
}

static void test_nibble_roundtrip(void)
{
    uint8_t row[SPS_BYTES_PER_STEP];
    memset(row, 0, sizeof row);
    for (uint8_t i = 0; i < SPS_BINS; i++)
        specSweepSetNibble(row, i, (uint8_t)(i % 16));
    for (uint8_t i = 0; i < SPS_BINS; i++)
        TEST_ASSERT_EQUAL_UINT8(i % 16, specSweepGetNibble(row, i));
    specSweepSetNibble(row, 4, 0);   // overwrite does not disturb the neighbour
    TEST_ASSERT_EQUAL_UINT8(0, specSweepGetNibble(row, 4));
    TEST_ASSERT_EQUAL_UINT8(5, specSweepGetNibble(row, 5));
    TEST_ASSERT_EQUAL_UINT8(3, specSweepGetNibble(row, 3));
}

static void sink(void *ctx, const char *t)
{
    static_cast<std::string *>(ctx)->append(t);
}

static void test_render_three_steps(void)
{
    static SpecSweepResult r;
    memset(&r, 0, sizeof r);
    r.start = 432.0f;
    r.end = 432.075f;
    r.step = 0.025f;
    r.samples = 2048;
    r.steps = 3;
    r.own_freq = 432.025f;
    r.own_bw_khz = 125.0f;
    specSweepSetNibble(r.packed + 0 * SPS_BYTES_PER_STEP, 0, 15);
    specSweepSetNibble(r.packed + 1 * SPS_BYTES_PER_STEP, 2, 8);
    specSweepSetNibble(r.packed + 2 * SPS_BYTES_PER_STEP, 32, 1);

    std::string out;
    specSweepRenderText(sink, &out, r);

    // num_fsteps = 3, end_x = 60 + 4*10 = 100, end_y = 10 + 330 = 340, marker w = round(0.125/0.025*10) = 50,
    // centre = 60 + 9.99999 truncated to uint16 = 69 (float noise of the old expression, kept byte-identical), start = 69 - 25 = 44.
    const std::string want =
        "<svg viewbox=\"0, 0, 140, 400\" id=\"spectrum_display\" style=\"font-size:var(--fs-s);\">"
        "<line x1=\"60\" y1=\"340\" x2=\"100\" y2=\"340\" style=\"stroke:black;stroke-width:1\"/>\n"
        "<line x1=\"60\" y1=\"10\" x2=\"60\" y2=\"340\" style=\"stroke:black;stroke-width:1\"/>\n"
        "<text x=\"60\" y=\"380\" style=\"color: black;\">Freq [MHz]</text>\n"
        "<text x=\"0\" y=\"0\" f style=\"color: black;\" transform=\"translate(10, 340) rotate(-90)\")>RSSI [dBm]</text>\n"
        "<rect width=\"50\" height=\"330\" x=\"44\" y=\"10\" fill=\"rgba(0, 110, 129, 0.2)\" />"
        "<line x1=\"69\" y1=\"10\" x2=\"69\" y2=\"340\" style=\"stroke:rgba(114, 0, 129, 0.2); stroke-width:1\"/>\n";
    TEST_ASSERT_EQUAL_STRING(want.c_str(), out.substr(0, want.size()).c_str());

    // Bins 0 and 32 are both occupied: the window is the full scan range -9..-141 dBm (2.5 px per dB), so the
    // bins keep the 10 px rows of the old fixed axis; the grid is every 20 dB (-20 at y = 10 + 11*2.5 = 37.5 -> 38).
    TEST_ASSERT_NOT_EQUAL(std::string::npos, out.find("<text x=\"20\" y=\"44\" style=\"color: black;\">-20</text>\n"));
    TEST_ASSERT_EQUAL(std::string::npos, out.find(">-11</text>"));
    TEST_ASSERT_NOT_EQUAL(std::string::npos, out.find("within the scan range: -9 to -141 dBm.</p>"));
    TEST_ASSERT_NOT_EQUAL(std::string::npos, out.find("<rect width=\"10\" height=\"10\" x=\"60\" y=\"10\" fill=\"rgba(0,0,0,1.000)\"/>"));
    TEST_ASSERT_NOT_EQUAL(std::string::npos, out.find("<rect width=\"10\" height=\"10\" x=\"70\" y=\"30\" fill=\"rgba(0,0,0,0.533)\"/>"));
    TEST_ASSERT_NOT_EQUAL(std::string::npos, out.find("<rect width=\"10\" height=\"10\" x=\"80\" y=\"330\" fill=\"rgba(0,0,0,0.200)\"/>"));
    TEST_ASSERT_NOT_EQUAL(std::string::npos, out.find("<line x1=\"60\" y1=\"340\" x2=\"60\" y2=\"350\" style=\"stroke:grey; stroke-width:1\"/>\n"));
    TEST_ASSERT_NOT_EQUAL(std::string::npos, out.find("<text x=\"50\" y=\"365\" style=\"color: black;\">432.000</text>\n"));
    TEST_ASSERT_NOT_EQUAL(std::string::npos, out.find("</svg>\r\n<p>The node scans the frequency range (432.000 MHz - 432.075 MHz) in steps of 0.025 MHz. Each step is measured with a fixed 234 kHz receive filter, so neighbouring columns overlap and a narrow signal appears about 234 kHz wide.</p>\n<p>It performs 2048 measurements each step and puts them into 33 power-bins."));
}

// ---- SPECTRUM-AUTOSCALE-01: Y axis = measured levels +-10 dB --------------------------------------------------

// A 433 MHz noise floor as on DK5EN-98 (2026-12-05): samples only in bins 24..26 (-107, -111, -115 dBm).
static SpecSweepResult &noiseFloorResult(void)
{
    static SpecSweepResult r;
    memset(&r, 0, sizeof r);
    r.start = 432.0f;
    r.end = 432.075f;
    r.step = 0.025f;
    r.samples = 2048;
    r.steps = 3;
    r.own_freq = 432.025f;
    r.own_bw_khz = 125.0f;
    specSweepSetNibble(r.packed + 0 * SPS_BYTES_PER_STEP, 24, 3);
    specSweepSetNibble(r.packed + 1 * SPS_BYTES_PER_STEP, 25, 15);
    specSweepSetNibble(r.packed + 2 * SPS_BYTES_PER_STEP, 26, 2);
    return r;
}

static void test_autoscale_window_noise_floor(void)
{
    const SpecSweepWindow w = specSweepWindow(noiseFloorResult());
    TEST_ASSERT_TRUE(w.autoscaled);
    TEST_ASSERT_EQUAL_INT(-97, w.top_dbm);      // -107 + 10
    TEST_ASSERT_EQUAL_INT(-125, w.bottom_dbm);  // -115 - 10
    TEST_ASSERT_EQUAL_INT(5, specSweepTickDb(w));
}

static void test_autoscale_render_noise_floor(void)
{
    std::string out;
    specSweepRenderText(sink, &out, noiseFloorResult());
    // 28 dB on 330 px. Grid -100..-125 every 5 dB; -100 sits 3 dB below the top: y = 10 + round(3*330/28) = 45.
    TEST_ASSERT_NOT_EQUAL(std::string::npos, out.find("<text x=\"20\" y=\"51\" style=\"color: black;\">-100</text>\n"));
    TEST_ASSERT_NOT_EQUAL(std::string::npos, out.find(">-125</text>"));
    TEST_ASSERT_EQUAL(std::string::npos, out.find(">-95</text>"));   // above the window
    TEST_ASSERT_EQUAL(std::string::npos, out.find(">-130</text>"));  // below the window
    TEST_ASSERT_EQUAL(std::string::npos, out.find(">-11</text>"));   // the old fixed axis is gone
    // Bin 25 (-111 dBm) is the band -109..-113: y = 10 + round(12*330/28) = 151 to 10 + round(16*330/28) = 199.
    TEST_ASSERT_NOT_EQUAL(std::string::npos, out.find("<rect width=\"10\" height=\"48\" x=\"70\" y=\"151\" fill=\"rgba(0,0,0,1.000)\"/>"));
    TEST_ASSERT_NOT_EQUAL(std::string::npos, out.find("<p>The RSSI axis is scaled to the measured power bins plus 10 dB margin, within the scan range: -97 to -125 dBm.</p>"));
}

static void test_autoscale_empty_keeps_full_range(void)
{
    SpecSweepResult &r = noiseFloorResult();
    memset(r.packed, 0, sizeof r.packed);
    const SpecSweepWindow w = specSweepWindow(r);
    TEST_ASSERT_FALSE(w.autoscaled);
    TEST_ASSERT_EQUAL_INT(-9, w.top_dbm);
    TEST_ASSERT_EQUAL_INT(-141, w.bottom_dbm);
    std::string out;
    specSweepRenderText(sink, &out, r);
    TEST_ASSERT_EQUAL(std::string::npos, out.find("The RSSI axis is scaled"));
}

static void test_autoscale_strong_signal_widens(void)
{
    SpecSweepResult &r = noiseFloorResult();
    specSweepSetNibble(r.packed + 1 * SPS_BYTES_PER_STEP, 12, 1);  // one hit at -59 dBm
    const SpecSweepWindow w = specSweepWindow(r);
    TEST_ASSERT_EQUAL_INT(-49, w.top_dbm);
    TEST_ASSERT_EQUAL_INT(-125, w.bottom_dbm);
    TEST_ASSERT_EQUAL_INT(10, specSweepTickDb(w));
    std::string out;
    specSweepRenderText(sink, &out, r);
    TEST_ASSERT_NOT_EQUAL(std::string::npos, out.find(">-50</text>"));  // highest multiple of 10 <= -49
    TEST_ASSERT_EQUAL(std::string::npos, out.find(">-40</text>"));
}

static void test_autoscale_clamps_to_scan_range(void)
{
    SpecSweepResult &r = noiseFloorResult();
    memset(r.packed, 0, sizeof r.packed);
    specSweepSetNibble(r.packed, 1, 4);    // -15 dBm: +10 would be -5, above the scan range
    specSweepSetNibble(r.packed, 31, 4);   // -135 dBm: -10 would be -145, below it
    const SpecSweepWindow w = specSweepWindow(r);
    TEST_ASSERT_TRUE(w.autoscaled);
    TEST_ASSERT_EQUAL_INT(-9, w.top_dbm);
    TEST_ASSERT_EQUAL_INT(-141, w.bottom_dbm);
}

static void test_autoscale_y_mapping(void)
{
    const SpecSweepWindow w = {-97, -125, true};
    TEST_ASSERT_EQUAL_INT(10, specSweepY(w, -97.0f, 10, 330));
    TEST_ASSERT_EQUAL_INT(340, specSweepY(w, -125.0f, 10, 330));
    TEST_ASSERT_EQUAL_INT(10, specSweepY(w, -50.0f, 10, 330));    // clamped
    TEST_ASSERT_EQUAL_INT(340, specSweepY(w, -140.0f, 10, 330));  // clamped
}

// ---- source pins: the hardware path has no native harness (RadioLib, SPI) ----------------------------------

// Body of the function whose definition line starts with `sig`: from there to the first "\n}\n".
static std::string fnBody(const std::string &src, const char *sig)
{
    const size_t at = src.find(sig);
    TEST_ASSERT_TRUE_MESSAGE(at != std::string::npos, sig);
    const size_t end = src.find("\n}\n", at);
    TEST_ASSERT_TRUE_MESSAGE(end != std::string::npos, sig);
    return src.substr(at, end - at);
}

static bool has(const std::string &s, const char *needle)
{
    return s.find(needle) != std::string::npos;
}

static int countOf(const std::string &s, const char *needle)
{
    int n = 0;
    for (size_t at = s.find(needle); at != std::string::npos; at = s.find(needle, at + 1))
        n++;
    return n;
}

static void test_pin_setup_uses_chip_helpers(void)
{
    const std::string src = repo_slurp("src/esp32/esp32_main.cpp");
    const std::string setup = fnBody(src, "void esp32setup()\n{");
    TEST_ASSERT_TRUE(has(setup, "loraChipBegin()"));
    TEST_ASSERT_TRUE(has(setup, "loraApplyChipExtras();"));
    // the chip settings live in the helpers only; a copy in setup would drift from the post-scan restore
    TEST_ASSERT_FALSE(has(setup, "radio.begin("));
    TEST_ASSERT_FALSE(has(setup, "setCurrentLimit"));
    TEST_ASSERT_FALSE(has(setup, "setRxBoostedGainMode"));
    TEST_ASSERT_FALSE(has(setup, "setTCXO"));
    const std::string extras = fnBody(src, "int loraApplyChipExtras(void)");
    TEST_ASSERT_TRUE(has(extras, "setTCXO(1.8)"));
    TEST_ASSERT_TRUE(has(extras, "setRxBoostedGainMode(bBOOSTEDGAIN)"));
    TEST_ASSERT_TRUE(has(extras, "setCurrentLimit(CURRENT_LIMIT)"));
    TEST_ASSERT_TRUE(has(fnBody(src, "int loraChipBegin(void)"), "setDio2AsRfSwitch(true)"));
}

static void test_pin_finish_scan_restores_setup_state(void)
{
    const std::string scan = repo_slurp("src/spectral_scan.cpp");
    const std::string fin = fnBody(scan, "int sx126x_spectral_finish_scan()");
    TEST_ASSERT_TRUE(has(fin, "loraChipBegin()"));
    TEST_ASSERT_TRUE(has(fin, "loraApplyChipExtras()"));
    TEST_ASSERT_TRUE(has(fin, "lora_setchip_meshcom()"));
    TEST_ASSERT_FALSE(has(fin, "radio.begin("));
    TEST_ASSERT_TRUE(has(fin, "radio.config_fail what=spectrum rc=%d step=%s"));
    TEST_ASSERT_TRUE(has(fin, "return rc;"));
    // advisor rework 2: setup only logs an extras error and still applies the node's channel and LoRa parameters;
    // after a scan the same must happen, so setchip runs right after the extras, not gated on their result
    TEST_ASSERT_TRUE_MESSAGE(has(fin, "const int extras = loraApplyChipExtras();\n    const bool setchip_ok = lora_setchip_meshcom();"),
                             "lora_setchip_meshcom() must run after a successful begin whatever the extras returned");
    // the legacy console scan has no caller for the status and says so
    TEST_ASSERT_TRUE(has(scan, "(void)sx126x_spectral_finish_scan();"));
}

static void test_pin_rearm_checks_start_receive(void)
{
    const std::string src = repo_slurp("src/esp32/esp32_main.cpp");
    const std::string rearm = fnBody(src, "bool loraRxRearmAfterScan(void)");
    TEST_ASSERT_TRUE(has(rearm, "const int state = radio.startReceive("));
    TEST_ASSERT_TRUE(has(rearm, "state != RADIOLIB_ERR_NONE"));
    TEST_ASSERT_TRUE(has(rearm, "radio.config_fail what=spectrum rc=%d step=rx"));
    TEST_ASSERT_TRUE(has(rearm, "return false;"));
}

static void test_pin_disarm_refuses_midair_and_no_radio(void)
{
    const std::string src = repo_slurp("src/esp32/esp32_main.cpp");
    const std::string dis = fnBody(src, "bool loraRxDisarmForScan(void)");
    TEST_ASSERT_TRUE(has(dis, "!bRadio"));
    TEST_ASSERT_TRUE(has(dis, "loraPacketMidAir()"));
    const std::string mid = fnBody(src, "static bool loraPacketMidAir(void)");
    TEST_ASSERT_TRUE(has(mid, "loraIrqPacketActive("));
    TEST_ASSERT_TRUE(has(mid, "loraRssiIsSignal("));
    // one definition of the mid-air IRQ mask: the RX-timeout path, the TX gate and the disarm share it
    TEST_ASSERT_EQUAL_INT(1, countOf(src, "RADIOLIB_SX126X_IRQ_PREAMBLE_DETECTED"));
    TEST_ASSERT_EQUAL_INT(1, countOf(src, "-126.0f"));
    TEST_ASSERT_TRUE(countOf(src, "loraIrqPacketActive(") >= 4);
    TEST_ASSERT_TRUE(countOf(src, "loraRssiIsSignal(") >= 3);
}

static void test_pin_sweep_reports_failed_restore(void)
{
    const std::string sw = repo_slurp("src/spectral_sweep.cpp");
    TEST_ASSERT_TRUE(has(sw, "SPS_REINIT"));
    TEST_ASSERT_TRUE(has(sw, "SPS_NORADIO"));
    const std::string restore = fnBody(sw, "static bool spectralSweepRestore(void)");
    TEST_ASSERT_TRUE(has(restore, "sx126x_spectral_finish_scan()"));
    TEST_ASSERT_TRUE(has(restore, "loraRxRearmAfterScan()"));
    // no call of finish/rearm outside the shared restore except the nomem path (chip untouched there)
    TEST_ASSERT_EQUAL_INT(1, countOf(sw, "sx126x_spectral_finish_scan()"));
    TEST_ASSERT_TRUE(has(sw, "return restored ? rc : (int8_t)SPS_REINIT;"));
    const std::string web = repo_slurp("src/web_functions/web_functions.cpp");
    TEST_ASSERT_TRUE(has(web, "The radio could not be restored after the scan (see the serial log). Reboot the node."));
    TEST_ASSERT_TRUE(has(web, "<p>No radio.</p>"));
    // the page reloads after every scan, failed ones too, so the error text shows (SPECTRUM-AUTO-01: in mc.js specRun())
    TEST_ASSERT_TRUE(has(web, "onclick=\\\"specToggle()\\\""));
    TEST_ASSERT_TRUE(has(repo_slurp("src/web_functions/web/mc.js"), "if(cpage=='spectrum')loadPage('spectrum',csender,false);"));
    TEST_ASSERT_TRUE(has(repo_slurp("src/web_functions/Web-API_documentation.txt"), "/callfunction/?spectrumscan"));
}

// SPECTRUM-TDECKPLUS-01: a status read right after SetSpectrScanParams stalls the patched scan for good
// (Heltec V3 and T-Deck Plus, 2026-11-28: every step timed out). The poll must wait before every read.
static void test_pin_scan_waits_before_first_status_read(void)
{
    const std::string scan = repo_slurp("src/spectral_scan.cpp");
    const std::string fn = fnBody(scan, "uint16_t *sx126x_spectral_scan_freq(float freq, uint16_t samples)");
    const size_t start = fn.find("radio.spectralScanStart(samples)");
    const size_t wait = fn.find("delay(SPECTRAL_POLL_MS);");
    const size_t read = fn.find("radio.spectralScanGetStatus()");
    TEST_ASSERT_TRUE(start != std::string::npos && wait != std::string::npos && read != std::string::npos);
    TEST_ASSERT_TRUE_MESSAGE(start < wait && wait < read, "wait before the first status read, never read right after the start");
    TEST_ASSERT_EQUAL_INT(1, countOf(fn, "radio.spectralScanGetStatus()"));   // the only read sits behind the wait
    TEST_ASSERT_TRUE(has(fn, "> SPECTRAL_STEP_TIMEOUT_MS"));                 // still bounded
    TEST_ASSERT_TRUE(has(scan, "#define SPECTRAL_POLL_MS 10UL"));
}

// SPECTRUM-CONSOLE-01: "--spectrum" must go through the guarded sweep (busy check, RX disarm, re-arm),
// never straight to sx126x_spectral_scan(). No host seam reaches the radio, so this pins the source.
static void test_pin_console_spectrum_uses_guarded_sweep(void)
{
    const std::string blk = command_handler("spectrum");
    TEST_ASSERT_TRUE(has(blk, "spectralSweepConsole("));
    TEST_ASSERT_FALSE(has(command_source(), "sx126x_spectral_scan("));
    const std::string sw = repo_slurp("src/spectral_sweep.cpp");
    const std::string con = fnBody(sw, "int8_t spectralSweepConsole(Print &out)");
    TEST_ASSERT_TRUE(has(con, "spectralSweepRun()"));
    TEST_ASSERT_TRUE(has(con, "SCAN ERR "));
}

// Spectrum text: the step is not a bandwidth; the fixed receive filter is one constant for scan and text.
static void test_render_text_step_wider_than_filter_drops_overlap(void)
{
    static SpecSweepResult r;
    memset(&r, 0, sizeof r);
    r.start = 432.0f;
    r.end = 432.5f;
    r.step = 0.25f;
    r.samples = 2048;
    r.steps = 3;
    r.own_freq = 432.25f;
    r.own_bw_khz = 125.0f;
    std::string out;
    specSweepRenderText(sink, &out, r);
    TEST_ASSERT_TRUE(has(out, "<p>The node scans the frequency range (432.000 MHz - 432.500 MHz) in steps of 0.250 MHz. Each step is measured with a fixed 234 kHz receive filter.</p>\n"));
    TEST_ASSERT_FALSE(has(out, "overlap"));
    TEST_ASSERT_FALSE(has(out, "bandwith"));
}

static void test_pin_scan_filter_uses_shared_constant(void)
{
    const std::string sc = repo_slurp("src/spectral_scan.cpp");
    TEST_ASSERT_TRUE(has(sc, "radio.setRxBandwidth(SPS_RX_BW_KHZ)"));
    TEST_ASSERT_FALSE(has(sc, "setRxBandwidth(234"));
}

static void test_console_line_and_rc_names(void)
{
    static SpecSweepResult r;
    memset(&r, 0, sizeof r);
    r.start = 863.0f;
    r.step = 0.1f;
    r.steps = 2;
    specSweepSetNibble(r.packed + SPS_BYTES_PER_STEP, 0, 15);
    specSweepSetNibble(r.packed + SPS_BYTES_PER_STEP, 32, 3);
    char line[SPS_BINS * 3 + 40];
    TEST_ASSERT_TRUE(specSweepConsoleLine(line, sizeof line, r, 0) > 0);
    TEST_ASSERT_EQUAL_STRING("SCAN 863.000 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, END", line);
    TEST_ASSERT_TRUE(specSweepConsoleLine(line, sizeof line, r, 1) > 0);
    TEST_ASSERT_EQUAL_STRING("SCAN 863.100 15,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,3, END", line);
    TEST_ASSERT_EQUAL_UINT(0, specSweepConsoleLine(line, sizeof line, r, 2));   // beyond steps
    TEST_ASSERT_EQUAL_UINT(0, specSweepConsoleLine(line, 20, r, 0));            // buffer too small
    TEST_ASSERT_EQUAL_STRING("busy", specSweepRcName(SPS_BUSY));
    TEST_ASSERT_EQUAL_STRING("unsupported", specSweepRcName(SPS_UNSUPPORTED));
    TEST_ASSERT_EQUAL_STRING("unknown", specSweepRcName(-100));
}

// F5: which variants get --setboostedgain and the spectrum scan. The #if lists are read from the sources and
// evaluated against the macros each variant really builds with, so a typo or a missing chip macro shows up
// as a variant name, not as a text mismatch.
typedef std::set<std::string> Macros;

static const std::map<std::string, Macros> &variantMacros()
{
    static std::map<std::string, Macros> v;
    if (v.empty())
    {
        const std::string all = repo_slurp("test/golden/native/variant-macros-effective.txt");
        for (size_t a = 0, b; (b = all.find('\n', a)) != std::string::npos; a = b + 1)
        {
            const std::string line = all.substr(a, b - a);
            const size_t sp = line.find(' ');
            if (sp != std::string::npos)
                v[line.substr(0, sp)].insert(line.substr(sp + 1, line.find('=', sp) - sp - 1));
        }
    }
    return v;
}

static bool evalOr(const char *&p, const Macros &m);

static void skipSpace(const char *&p)
{
    while (*p == ' ' || *p == '\t')
        p++;
}

static std::string readIdent(const char *&p)
{
    skipSpace(p);
    std::string id;
    while (isalnum((unsigned char)*p) || *p == '_')
        id += *p++;
    return id;
}

static bool macroDefined(const std::string &name, const Macros &m);

static bool evalUnary(const char *&p, const Macros &m)
{
    skipSpace(p);
    if (*p == '!')
    {
        p++;
        return !evalUnary(p, m);
    }
    if (*p == '(')
    {
        p++;
        const bool v = evalOr(p, m);
        skipSpace(p);
        p++;   // ')'
        return v;
    }
    const std::string word = readIdent(p);
    if (word != "defined")   // "#if MC_DIAG" and the like: set or not, as the variant builds it
        return macroDefined(word, m);
    skipSpace(p);
    const bool paren = *p == '(';
    if (paren)
        p++;
    const std::string name = readIdent(p);
    if (paren)
    {
        skipSpace(p);
        p++;
    }
    return macroDefined(name, m);
}

static bool evalAnd(const char *&p, const Macros &m)
{
    bool v = evalUnary(p, m);
    for (skipSpace(p); p[0] == '&' && p[1] == '&'; skipSpace(p))
    {
        p += 2;
        const bool r = evalUnary(p, m);
        v = v && r;
    }
    return v;
}

static bool evalOr(const char *&p, const Macros &m)
{
    bool v = evalAnd(p, m);
    for (skipSpace(p); p[0] == '|' && p[1] == '|'; skipSpace(p))
    {
        p += 2;
        const bool r = evalAnd(p, m);
        v = v || r;
    }
    return v;
}

static bool evalCond(const std::string &c, const Macros &m)
{
    const char *p = c.c_str();
    return evalOr(p, m);
}

// Is any line of file that contains anchor compiled for a build with the macros m?
static bool compiledFor(const char *file, const char *anchor, const Macros &m)
{
    struct Level { bool active; bool taken; };
    std::vector<Level> stack;
    const std::string src = repo_slurp(file);
    std::string line;
    bool found = false;
    for (size_t a = 0; a < src.size();)
    {
        size_t b = src.find('\n', a);
        if (b == std::string::npos)
            b = src.size();
        std::string part = src.substr(a, b - a);
        a = b + 1;
        if (!part.empty() && part.back() == '\r')
            part.pop_back();
        if (!part.empty() && part.back() == '\\')
        {
            line += part.substr(0, part.size() - 1);
            continue;
        }
        line += part;
        const std::string full = line.substr(0, line.find("//"));
        line.clear();

        size_t h = full.find_first_not_of(" \t");
        if (h != std::string::npos && full[h] == '#')
        {
            const char *p = full.c_str() + h + 1;
            const std::string kw = readIdent(p);
            if (kw == "if" || kw == "ifdef" || kw == "ifndef")
            {
                bool v;
                if (kw == "if")
                    v = evalCond(p, m);
                else
                    v = macroDefined(readIdent(p), m) == (kw == "ifdef");
                stack.push_back({v, v});
                continue;
            }
            if (kw == "elif" || kw == "else")
            {
                Level &l = stack.back();
                l.active = !l.taken && (kw == "else" || evalCond(p, m));
                l.taken = l.taken || l.active;
                continue;
            }
            if (kw == "endif")
            {
                stack.pop_back();
                continue;
            }
        }
        if (full.find(anchor) != std::string::npos)
        {
            found = true;
            bool active = true;
            for (const Level &l : stack)
                active = active && l.active;
            if (active)
                return true;
        }
    }
    TEST_ASSERT_TRUE_MESSAGE(found, anchor);
    return false;
}

// The two shared feature macros are defined in radio_object.h; every other name is a variant macro.
static bool macroDefined(const std::string &name, const Macros &m)
{
    if (name != "MC_HAS_BOOSTED_GAIN" && name != "MC_HAS_SPECTRUM_SCAN")
        return m.count(name) != 0;
    const std::string def = "#define " + name;
    return compiledFor("src/radio_object.h", def.c_str(), m);
}

static std::string variantsCompiling(const char *file, const char *anchor)
{
    std::string out;
    for (const auto &v : variantMacros())
        if (compiledFor(file, anchor, v.second))
            out += v.first + "\n";
    return out;
}

static std::string sortedLines(std::set<std::string> s)
{
    std::string out;
    for (const std::string &n : s)
        out += n + "\n";
    return out;
}

// ESP32 boards with an SX126x radio object.
static const std::set<std::string> kSx126xEsp32 = {
    "E22-DevKitC", "E22_1262-DevKitC", "E22_1262_S3-DevKitC-1-N16R8", "E22_1268_S3-DevKitC-1-N16R8",
    "E22_XML-DevKitC", "EoRa-S3-400TB", "LilyGo_T-Beam-1W", "LilyGo_T3_S3_V1_3", "LilyGo_T_Connect_Pro",
    "T-ETH-ELITE_1262", "esp32-loraprs-e22", "heltec_wifi_lora_32_V3", "heltec_wifi_lora_32_V4",
    "heltec_wireless_stick", "heltec_wireless_tracker", "t_deck", "t_deck_plus", "t_deck_pro",
    "ttgo_tbeam_SX1262", "ttgo_tbeam_SX1268", "ttgo_tbeam_supreme", "vision-master-e213",
    "vision-master-e213-preview", "vision-master-e290", "vision-master-e290-otp", "wireless-paper",
};

static void test_variants_with_boosted_gain(void)
{
    std::set<std::string> want = kSx126xEsp32;
    want.insert({"faketec_v4", "heltec_t114", "t_echo", "wiscore_rak4631"});   // nRF52: nrf52_radio.cpp applies it
    const std::string w = sortedLines(want);
    const char *const cmd = "src/commands/cmd_radio.cpp";
    TEST_ASSERT_EQUAL_STRING(w.c_str(), variantsCompiling(cmd, "static CmdEnd cmdSetboostedgainOn").c_str());
    TEST_ASSERT_EQUAL_STRING(w.c_str(), variantsCompiling(cmd, "{\"setboostedgain on\"").c_str());
    TEST_ASSERT_EQUAL_STRING(w.c_str(), variantsCompiling("src/commands/cmd_help.cpp", "--setboostedgain on/off").c_str());
}

static void test_variants_with_spectrum_scan(void)
{
    std::set<std::string> want = kSx126xEsp32;
    want.erase("t_deck_pro");   // no scan patch (RadioLib 7.1.2)
    const std::string w = sortedLines(want);
    TEST_ASSERT_EQUAL_STRING(w.c_str(), variantsCompiling("src/spectral_sweep.cpp", "static SpecSweepResult *s_result").c_str());
    TEST_ASSERT_EQUAL_STRING(w.c_str(), variantsCompiling("src/spectral_scan.cpp", "SX126x_patch_scan.h").c_str());
}

// The command stores the flag and restarts; it only takes effect where the boot applies it to the chip.
static void test_boosted_gain_is_applied_where_the_command_exists(void)
{
    for (const auto &v : variantMacros())
        if (v.second.count("ESP32") && compiledFor("src/commands/cmd_radio.cpp", "{\"setboostedgain on\"", v.second))
            TEST_ASSERT_TRUE_MESSAGE(compiledFor("src/esp32/esp32_main.cpp", "setRxBoostedGainMode(bBOOSTEDGAIN)", v.second),
                                     v.first.c_str());
}

// The E22 modules have an external RX/TX switch. RadioLib puts it to idle in standby() and the scan start
// does not set it back, so the sweep has to select receive itself, before every step.
static void test_pin_scan_selects_rx_on_external_rf_switch(void)
{
    const std::string scan = repo_slurp("src/spectral_scan.cpp");
    const size_t rx = scan.find("digitalWrite(E22_RXEN, HIGH);");
    const size_t tx = scan.find("digitalWrite(E22_TXEN, LOW);");
    const size_t start = scan.find("radio.spectralScanStart(samples)");
    TEST_ASSERT_TRUE(rx != std::string::npos && rx < start);
    TEST_ASSERT_TRUE(tx != std::string::npos && tx < start);
    TEST_ASSERT_TRUE(scan.find("radio.setFrequency(freq)") < rx);

    const std::set<std::string> e22 = {"E22-DevKitC", "E22_1262-DevKitC", "E22_1262_S3-DevKitC-1-N16R8",
                                       "E22_1268_S3-DevKitC-1-N16R8", "E22_XML-DevKitC"};
    TEST_ASSERT_EQUAL_STRING(sortedLines(e22).c_str(),
                             variantsCompiling("src/spectral_scan.cpp", "digitalWrite(E22_RXEN, HIGH);").c_str());
}

// Without this include the macro is unknown and every board silently gets the "unsupported" stub.
static void test_pin_scan_files_include_the_feature_macro(void)
{
    for (const char *f : {"src/spectral_sweep.cpp", "src/spectral_scan.h"})
        TEST_ASSERT_TRUE_MESSAGE(repo_slurp(f).find("#include \"radio_object.h\"") != std::string::npos, f);
}

// EoRa modules come with a crystal or a TCXO: the scan has to start with the mode detected at boot.
static void test_scan_uses_the_detected_oscillator_on_eora(void)
{
    TEST_ASSERT_EQUAL_STRING("EoRa-S3-400TB\n", variantsCompiling("src/spectral_scan.cpp", "radioOscVolts())").c_str());
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_range_433);
    RUN_TEST(test_range_869);
    RUN_TEST(test_step_counts);
    RUN_TEST(test_every_country_channel_inside_window);
    RUN_TEST(test_fitting_windows_unchanged);
    RUN_TEST(test_level_table);
    RUN_TEST(test_alpha_table);
    RUN_TEST(test_shading_regression);
    RUN_TEST(test_nibble_roundtrip);
    RUN_TEST(test_render_three_steps);
    RUN_TEST(test_autoscale_window_noise_floor);
    RUN_TEST(test_autoscale_render_noise_floor);
    RUN_TEST(test_autoscale_empty_keeps_full_range);
    RUN_TEST(test_autoscale_strong_signal_widens);
    RUN_TEST(test_autoscale_clamps_to_scan_range);
    RUN_TEST(test_autoscale_y_mapping);
    RUN_TEST(test_pin_setup_uses_chip_helpers);
    RUN_TEST(test_pin_finish_scan_restores_setup_state);
    RUN_TEST(test_pin_rearm_checks_start_receive);
    RUN_TEST(test_pin_disarm_refuses_midair_and_no_radio);
    RUN_TEST(test_pin_sweep_reports_failed_restore);
    RUN_TEST(test_pin_scan_waits_before_first_status_read);
    RUN_TEST(test_pin_console_spectrum_uses_guarded_sweep);
    RUN_TEST(test_render_text_step_wider_than_filter_drops_overlap);
    RUN_TEST(test_pin_scan_filter_uses_shared_constant);
    RUN_TEST(test_console_line_and_rc_names);
    RUN_TEST(test_variants_with_boosted_gain);
    RUN_TEST(test_variants_with_spectrum_scan);
    RUN_TEST(test_boosted_gain_is_applied_where_the_command_exists);
    RUN_TEST(test_pin_scan_selects_rx_on_external_rf_switch);
    RUN_TEST(test_pin_scan_files_include_the_feature_macro);
    RUN_TEST(test_scan_uses_the_detected_oscillator_on_eora);
    return UNITY_END();
}
