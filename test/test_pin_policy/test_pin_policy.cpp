// Unity tests of src/pin_policy.h. Host only. Motivating defect: the RAK4631 brick (P0.00/P0.01 on the 32 kHz crystal).
#include <unity.h>
#include <string.h>
#include <string>
#include <stdlib.h>
#include "../support/repo_file.h"
#include "../../src/pin_policy.h"
#include "../../src/gpio_control.h"
#include "../../src/pin_repair_note.h"

void setUp(void) {}
void tearDown(void) {}

static PinContext ctx(PinChip c, bool octal, const PinBoardTable *t, uint64_t res = 0, uint64_t cl = 0, uint64_t soft = 0)
{
    PinContext x;
    x.chip = c; x.octal = octal; x.reserved = res; x.soft = soft; x.claimed = cl; x.table = t;
    return x;
}
static uint64_t B(int n) { return 1ULL << n; }

static size_t tableCount() { size_t n = 0; pinBoardAt(0, &n); return n; }

void test_tables_consistent(void)
{
    TEST_ASSERT_TRUE(tableCount() >= 4);
    for (size_t i = 0; i < tableCount(); i++)
    {
        const PinBoardTable *t = pinBoardAt(i, NULL);
        TEST_ASSERT_NOT_NULL(t);
        TEST_ASSERT_TRUE((t->used & t->freeOk) == 0);
        for (int p = 0; p < 64; p++)
        {
            if (!(t->freeOk & B(p))) continue;
            TEST_ASSERT_TRUE(pinChipExists(t->chip, p));
            TEST_ASSERT_FALSE(pinChipForbidden(t->chip, t->octal, p));
            TEST_ASSERT_FALSE(pinChipStrapping(t->chip, p));
            TEST_ASSERT_FALSE(pinChipInputOnly(t->chip, p));
        }
        TEST_ASSERT_EQUAL_PTR(t, pinBoardFor(t->env));
    }
}

void test_exact_sets(void)
{
    const char *tb[] = {"ttgo_tbeam", "ttgo_tbeam_SX1262", "ttgo_tbeam_SX1268"};
    for (int i = 0; i < 3; i++)
    {
        const PinBoardTable *t = pinBoardFor(tb[i]);
        TEST_ASSERT_NOT_NULL(t);
        TEST_ASSERT_TRUE(t->freeOk == (B(13) | B(25)));
    }
    const PinBoardTable *h = pinBoardFor("heltec_wifi_lora_32_V3");
    TEST_ASSERT_NOT_NULL(h);
    TEST_ASSERT_TRUE(h->freeOk == (B(2) | B(4) | B(5) | B(6)));
}

void test_unknown_env_no_output(void)
{
    const char *e[] = {"t_deck_plus", "unknown", NULL};
    for (int i = 0; i < 3; i++)
    {
        const PinBoardTable *t = pinBoardFor(e[i]);
        TEST_ASSERT_NULL(t);
        PinChip chips[] = {PIN_CHIP_ESP32, PIN_CHIP_ESP32S3, PIN_CHIP_NRF52840, PIN_CHIP_NONE};
        for (int k = 0; k < 4; k++)
            for (int p = 0; p < 64; p++) TEST_ASSERT_FALSE(pinCanOutput(ctx(chips[k], false, t), p));
    }
}

void test_classify_classic(void)
{
    PinContext c = ctx(PIN_CHIP_ESP32, false, NULL);
    for (int p = 6; p <= 11; p++) TEST_ASSERT_EQUAL(PIN_FORBIDDEN, pinClassify(c, p));
    TEST_ASSERT_EQUAL(PIN_FORBIDDEN, pinClassify(c, 1));
    TEST_ASSERT_EQUAL(PIN_FORBIDDEN, pinClassify(c, 3));
    TEST_ASSERT_EQUAL(PIN_FORBIDDEN, pinClassify(c, 24));
    TEST_ASSERT_EQUAL(PIN_FORBIDDEN, pinClassify(c, 40));
    TEST_ASSERT_EQUAL(PIN_FORBIDDEN, pinClassify(c, -1));
    TEST_ASSERT_EQUAL(PIN_INPUT_ONLY, pinClassify(c, 34));
    TEST_ASSERT_EQUAL(PIN_STRAPPING, pinClassify(c, 12));
    TEST_ASSERT_EQUAL(PIN_UNREVIEWED, pinClassify(c, 13));
}

void test_classify_s3(void)
{
    PinContext q = ctx(PIN_CHIP_ESP32S3, false, NULL), o = ctx(PIN_CHIP_ESP32S3, true, NULL);
    TEST_ASSERT_EQUAL(PIN_FORBIDDEN, pinClassify(q, 19));
    TEST_ASSERT_EQUAL(PIN_FORBIDDEN, pinClassify(q, 20));
    TEST_ASSERT_EQUAL(PIN_FORBIDDEN, pinClassify(q, 43));
    TEST_ASSERT_EQUAL(PIN_FORBIDDEN, pinClassify(q, 23));
    TEST_ASSERT_EQUAL(PIN_UNREVIEWED, pinClassify(q, 33));
    TEST_ASSERT_EQUAL(PIN_FORBIDDEN, pinClassify(o, 33));
    TEST_ASSERT_EQUAL(PIN_STRAPPING, pinClassify(q, 45));
}

void test_classify_nrf52(void)
{
    PinContext c = ctx(PIN_CHIP_NRF52840, false, NULL);
    for (int p = -1; p <= 48; p++)
    {
        PinClass k = pinClassify(c, p);
        if (p < 0 || p > 47 || mcPinReservedNrf52840(p)) TEST_ASSERT_EQUAL(PIN_FORBIDDEN, k);
        else TEST_ASSERT_EQUAL(PIN_UNREVIEWED, k);
        TEST_ASSERT_FALSE(pinCanOutput(c, p));
    }
    TEST_ASSERT_EQUAL(PIN_FORBIDDEN, pinClassify(c, 0));
    TEST_ASSERT_EQUAL(PIN_FORBIDDEN, pinClassify(c, 1));
    TEST_ASSERT_EQUAL(PIN_FORBIDDEN, pinClassify(c, 18));
    TEST_ASSERT_FALSE(pinCanAssign(c, PIN_FN_BUTTON, 1, 0));
    TEST_ASSERT_TRUE(pinCanAssign(c, PIN_FN_BUTTON, 5, 0));
}

void test_free_reserved_claimed(void)
{
    const PinBoardTable *t = pinBoardFor("ttgo_tbeam");
    PinContext c = ctx(PIN_CHIP_ESP32, false, t);
    TEST_ASSERT_EQUAL(PIN_FREE, pinClassify(c, 13));
    TEST_ASSERT_TRUE(pinCanOutput(c, 25));
    TEST_ASSERT_FALSE(pinCanOutput(c, 14));
    TEST_ASSERT_FALSE(pinCanOutput(c, 4));
    PinContext r = ctx(PIN_CHIP_ESP32, false, t, B(13));
    TEST_ASSERT_EQUAL(PIN_FORBIDDEN, pinClassify(r, 13));
    TEST_ASSERT_FALSE(pinCanOutput(r, 13));
    PinContext cl = ctx(PIN_CHIP_ESP32, false, t, 0, B(13));
    TEST_ASSERT_EQUAL(PIN_CLAIMED, pinClassify(cl, 13));
    TEST_ASSERT_FALSE(pinCanOutput(cl, 13));
    TEST_ASSERT_FALSE(pinCanAssign(cl, PIN_FN_BUTTON, 13, 0));
}

void test_assign(void)
{
    PinContext c = ctx(PIN_CHIP_ESP32, false, NULL);
    for (int f = 0; f < PIN_FN_COUNT; f++) TEST_ASSERT_TRUE(pinCanAssign(c, (PinFunc)f, 0, 0));
    TEST_ASSERT_TRUE(pinCanAssign(c, PIN_FN_BUTTON, 0, 0));
    TEST_ASSERT_TRUE(pinCanAssign(c, PIN_FN_BUTTON, 12, 12));  // default on a strapping pin
    TEST_ASSERT_FALSE(pinCanAssign(c, PIN_FN_BUTTON, 12, 38)); // non-default strapping
    TEST_ASSERT_FALSE(pinCanAssign(c, PIN_FN_BUTTON, 12, 0));
    TEST_ASSERT_TRUE(pinCanAssign(c, PIN_FN_BUTTON, 34, 0));
    TEST_ASSERT_TRUE(pinCanAssign(c, PIN_FN_ANALOG, 36, 0));
    TEST_ASSERT_FALSE(pinCanAssign(c, PIN_FN_WIND, 35, 0));    // anemometer needs a pull-up: input-only refused
    TEST_ASSERT_FALSE(pinCanAssign(c, PIN_FN_ONEWIRE, 34, 0)); // 1-Wire needs an output
    TEST_ASSERT_FALSE(pinCanAssign(c, PIN_FN_BUTTON, 6, 0));
    TEST_ASSERT_TRUE(pinCanAssign(c, PIN_FN_ONEWIRE, 13, 0));
}

void test_assign_input_only(void)
{
    PinContext c = ctx(PIN_CHIP_ESP32, false, NULL);
    for (int p = 34; p <= 39; p++)
    {
        TEST_ASSERT_TRUE(pinCanAssign(c, PIN_FN_ANALOG, p, 0));
        TEST_ASSERT_TRUE(pinCanAssign(c, PIN_FN_BUTTON, p, 0));
        TEST_ASSERT_FALSE(pinCanAssign(c, PIN_FN_ONEWIRE, p, 0));
        TEST_ASSERT_FALSE(pinCanAssign(c, PIN_FN_WIND, p, 0));
    }
    // the board default stays assignable whatever its class
    TEST_ASSERT_TRUE(pinCanAssign(c, PIN_FN_ONEWIRE, 36, 36));
}

void test_repair_loaded(void)
{
    PinContext c = ctx(PIN_CHIP_ESP32, false, NULL);
    TEST_ASSERT_EQUAL_INT(0, pinRepairLoaded(c, 6, 0));     // SPI flash -> board default
    TEST_ASSERT_EQUAL_INT(0, pinRepairLoaded(c, 1, 4));     // console TX
    TEST_ASSERT_EQUAL_INT(0, pinRepairLoaded(c, 99, 0));    // not a pin of the chip
    TEST_ASSERT_EQUAL_INT(0, pinRepairLoaded(c, 0, 4));     // 0 stays 0
    TEST_ASSERT_EQUAL_INT(12, pinRepairLoaded(c, 12, 0));   // strapping kept
    TEST_ASSERT_EQUAL_INT(34, pinRepairLoaded(c, 34, 0));   // input-only kept
    TEST_ASSERT_EQUAL_INT(13, pinRepairLoaded(c, 13, 0));   // unreviewed kept
    TEST_ASSERT_EQUAL_INT(1, pinRepairLoaded(c, 1, 1));     // equals the board default: kept
    PinContext cl = ctx(PIN_CHIP_ESP32, false, NULL, 0, B(13));
    TEST_ASSERT_EQUAL_INT(13, pinRepairLoaded(cl, 13, 0));  // claimed kept
    PinContext r = ctx(PIN_CHIP_ESP32, false, NULL, B(13));
    TEST_ASSERT_EQUAL_INT(0, pinRepairLoaded(r, 13, 0));    // radio / variant reserved -> repaired
    PinContext s3 = ctx(PIN_CHIP_ESP32S3, true, NULL);
    TEST_ASSERT_EQUAL_INT(0, pinRepairLoaded(s3, 35, 0));   // octal PSRAM
    TEST_ASSERT_EQUAL_INT(46, pinRepairLoaded(s3, 46, 0));  // S3 strapping kept
}

// GPIO-01 W1b rework: HARD (radio, Ethernet, SD, SPI bus) vs SOFT (I2C, GPS, button, Vext, battery, ...) board pins.
// Heltec V2: GPS_RX 13 / GPS_TX 12 are only a convention while GPS is off, so a stored 1-Wire pin there keeps working.
void test_repair_soft_pin_kept(void)
{
    PinContext c = ctx(PIN_CHIP_ESP32, false, NULL, 0, 0, B(13) | B(12));   // soft = GPS pins
    TEST_ASSERT_EQUAL_INT(13, pinRepairLoaded(c, 13, 0));   // stored onewire on a soft (GPS) pin is kept
    TEST_ASSERT_EQUAL_INT(12, pinRepairLoaded(c, 12, 0));
}

void test_repair_hard_pin_reset(void)
{
    PinContext c = ctx(PIN_CHIP_ESP32, false, NULL, B(18), 0, B(13));       // hard = radio SCK
    TEST_ASSERT_EQUAL_INT(0, pinRepairLoaded(c, 18, 0));    // stored onewire on a hard (radio) pin is reset to 0
    TEST_ASSERT_EQUAL_INT(13, pinRepairLoaded(c, 13, 0));   // soft still kept in the same context
}

void test_soft_pin_refused_by_can_assign(void)
{
    PinContext c = ctx(PIN_CHIP_ESP32, false, NULL, 0, 0, B(13));
    TEST_ASSERT_EQUAL(PIN_FORBIDDEN, pinClassify(c, 13));
    for (int f = 0; f < PIN_FN_COUNT; f++) TEST_ASSERT_FALSE(pinCanAssign(c, (PinFunc)f, 13, 0));  // soft pin refused
    TEST_ASSERT_TRUE(pinCanAssign(c, PIN_FN_ONEWIRE, 13, 13));   // the function's own board default stays assignable
    TEST_ASSERT_TRUE(pinCanAssign(c, PIN_FN_ONEWIRE, 14, 0));
}

void test_names(void)
{
    for (int k = PIN_FORBIDDEN; k <= PIN_FREE; k++) TEST_ASSERT_TRUE(strlen(pinClassName((PinClass)k)) > 0);
    for (int f = 0; f < PIN_FN_COUNT; f++) TEST_ASSERT_TRUE(strlen(pinFuncName((PinFunc)f)) > 0);
    TEST_ASSERT_EQUAL_STRING("free", pinClassName(PIN_FREE));
    TEST_ASSERT_EQUAL_STRING("wind", pinFuncName(PIN_FN_WIND));
}

// NOTIFY-01: the beeper output (PIN_FN_BUZZER) and its LED (PIN_FN_BEEPLED) are output functions.
void test_beeper_functions(void)
{
    TEST_ASSERT_EQUAL_STRING("buz", pinFuncName(PIN_FN_BUZZER));
    TEST_ASSERT_EQUAL_STRING("bled", pinFuncName(PIN_FN_BEEPLED));
    TEST_ASSERT_EQUAL_INT(6, (int)PIN_FN_COUNT);
    const PinFunc fns[] = {PIN_FN_BUZZER, PIN_FN_BEEPLED};
    for (PinFunc f : fns)
    {
        PinContext c = ctx(PIN_CHIP_ESP32, false, NULL);
        TEST_ASSERT_TRUE(pinCanAssign(c, f, 0, 0));    // 0 = off
        TEST_ASSERT_TRUE(pinCanAssign(c, f, 13, 0));   // an unreviewed pin
        TEST_ASSERT_TRUE(pinCanAssign(c, f, 25, 0));
        TEST_ASSERT_FALSE(pinCanAssign(c, f, 6, 0));   // SPI flash
        TEST_ASSERT_FALSE(pinCanAssign(c, f, 34, 0));  // input-only: an output needs a driver
        TEST_ASSERT_FALSE(pinCanAssign(c, f, 36, 0));
        PinContext hard = ctx(PIN_CHIP_ESP32, false, NULL, B(18));   // board pin (radio)
        TEST_ASSERT_FALSE(pinCanAssign(hard, f, 18, 0));
        PinContext soft = ctx(PIN_CHIP_ESP32, false, NULL, 0, 0, B(21));   // board pin (I2C)
        TEST_ASSERT_FALSE(pinCanAssign(soft, f, 21, 0));
        PinContext other = ctx(PIN_CHIP_ESP32, false, NULL, 0, B(13));     // pin of another enabled function
        TEST_ASSERT_FALSE(pinCanAssign(other, f, 13, 0));
        // load repair: a forbidden stored pin goes back to 0, a usable one stays
        TEST_ASSERT_EQUAL_INT(0, pinRepairLoaded(hard, 18, 0));
        TEST_ASSERT_EQUAL_INT(0, pinRepairLoaded(c, 6, 0));
        TEST_ASSERT_EQUAL_INT(25, pinRepairLoaded(c, 25, 0));
    }
}

// --gpio checks against pinBoardContext(PIN_FN_COUNT): a claimed beeper pin is refused, an unclaimed one is free.
void test_beeper_pin_refused_by_gpio_when_claimed(void)
{
    GpioCtl g;
    gpioSetMaster(g, true);
    PinClass why = PIN_FREE;
    PinContext claimed = ctx(PIN_CHIP_ESP32, false, pinBoardFor("ttgo_tbeam"), 0, B(25) | B(26));   // buzzer + LED pins
    TEST_ASSERT_EQUAL(GPIO_REFUSED_CLASS, gpioDo(g, claimed, 25, GPIO_OP_ON, &why));
    TEST_ASSERT_EQUAL(PIN_CLAIMED, why);
    TEST_ASSERT_EQUAL(GPIO_REFUSED_CLASS, gpioDo(g, claimed, 26, GPIO_OP_ON, &why));
    PinContext unset = ctx(PIN_CHIP_ESP32, false, pinBoardFor("ttgo_tbeam"));   // 0 = not claimed
    TEST_ASSERT_EQUAL(GPIO_OK, gpioDo(g, unset, 25, GPIO_OP_ON, &why));
}

// src/pin_board.cpp and esp32_flash.cpp need the board macros and are not compiled natively: pin the plumbing in the source.
void test_beeper_board_plumbing_in_source(void)
{
    const std::string pb = repo_slurp("src/pin_board.cpp");
    TEST_ASSERT_TRUE(pb.find("case PIN_FN_BUZZER: v = meshcom_settings.node_beep_pin; break;") != std::string::npos);
    TEST_ASSERT_TRUE(pb.find("case PIN_FN_BEEPLED: v = meshcom_settings.node_beep_led; break;") != std::string::npos);
    TEST_ASSERT_TRUE(pb.find("f == PIN_FN_BUZZER || f == PIN_FN_BEEPLED") != std::string::npos);   // 0 = off, no default
    TEST_ASSERT_TRUE(pb.find("except != PIN_FN_BUZZER") != std::string::npos);                   // claimed while set
    TEST_ASSERT_TRUE(pb.find("except != PIN_FN_BEEPLED") != std::string::npos);
    const std::string fl = repo_slurp("src/esp32/esp32_flash.cpp");
    TEST_ASSERT_TRUE(fl.find("&meshcom_settings.node_beep_pin, PIN_FN_BUZZER") != std::string::npos);
    TEST_ASSERT_TRUE(fl.find("&meshcom_settings.node_beep_led, PIN_FN_BEEPLED") != std::string::npos);
}

// A3c F10: the loader refuses strapping pads for BUZZER / BEEPLED, like the setter (pinCanAssign); a module on a strap pin
// can change the boot mode. (Non-RTC pads get no deep-sleep hold: accepted gap, see the phase A verdict.)
// (pin_board.cpp is not compiled natively: pin the body, and the policy fact it relies on).
void test_beeper_loader_refuses_strapping_pins(void)
{
    for (int pin : {0, 2, 5, 12, 15})
        TEST_ASSERT_EQUAL(PIN_STRAPPING, pinClassify(ctx(PIN_CHIP_ESP32, false, NULL), pin));
    const std::string pb = repo_slurp("src/pin_board.cpp");
    const size_t b = pb.find("bool pinBoardLoadedUsable(PinFunc f, int pin)\n{");
    TEST_ASSERT_TRUE_MESSAGE(b != std::string::npos, "pinBoardLoadedUsable() not found");
    const size_t e = pb.find("\n}\n", b);
    TEST_ASSERT_TRUE(e != std::string::npos);
    const std::string body = pb.substr(b, e - b);
    TEST_ASSERT_TRUE_MESSAGE(
        body.find("if (k == PIN_STRAPPING && (f == PIN_FN_BUZZER || f == PIN_FN_BEEPLED)) return false;") != std::string::npos,
        "pinBoardLoadedUsable() does not refuse strapping pins for the beeper outputs");
    // before the final verdict, and the wind input keeps its strapping pins (no working setup breaks)
    TEST_ASSERT_TRUE(body.find("PIN_STRAPPING") < body.find("return k != PIN_FORBIDDEN"));
    TEST_ASSERT_TRUE(body.find("PIN_FN_WIND") > body.find("return k != PIN_FORBIDDEN"));
}

// OW-PIN-01: nRF52840 at load: free pins above 7 stay, radio pins and pins the chip does not have become 0
static void test_nrf52_load_keeps_free_pins(void)
{
    PinContext c = {};
    c.chip = PIN_CHIP_NRF52840;
    c.reserved = pinBit(43) | pinBit(47);
    for (int pin : {8, 16, 17, 33, 34})
        TEST_ASSERT_EQUAL_INT(pin, pinRepairLoaded(c, pin, 17));
    for (int pin : {-1, 1, 18, 43, 47, 48, 77})
        TEST_ASSERT_EQUAL_INT(0, pinRepairLoaded(c, pin, 17));
}

// GPIO-19-01: Heltec V3 / Wireless Stick V3 do not wire 19/20 to the USB socket (R3, R29 not fitted)
static PinContext heltecV3()
{
    PinContext c = ctx(PIN_CHIP_ESP32S3, false, pinBoardFor("heltec_wifi_lora_32_V3"));
    c.usbFree = true;
    return c;
}

static void test_v3_usb_pins_usable_for_a_sensor(void)
{
    const PinContext c = heltecV3();
    for (int pin : {19, 20})
    {
        TEST_ASSERT_EQUAL(PIN_UNREVIEWED, pinClassify(c, pin));
        TEST_ASSERT_TRUE(pinCanAssign(c, PIN_FN_ONEWIRE, pin, 0));
        TEST_ASSERT_EQUAL_INT(pin, pinRepairLoaded(c, pin, 0));
        TEST_ASSERT_FALSE(pinCanOutput(c, pin));
    }
    TEST_ASSERT_TRUE(pinCanAssign(c, PIN_FN_ONEWIRE, 7, 0));   // operators use GPIO 7 for OneWire
    TEST_ASSERT_FALSE(pinCanOutput(c, 7));
    TEST_ASSERT_FALSE(pinCanAssign(c, PIN_FN_ONEWIRE, 43, 0)); // the console stays forbidden
    TEST_ASSERT_FALSE(pinCanAssign(c, PIN_FN_ONEWIRE, 26, 0)); // flash too
}

static void test_s3_without_define_keeps_usb_ban(void)
{
    const PinContext c = ctx(PIN_CHIP_ESP32S3, false, NULL);
    for (int pin : {19, 20})
    {
        TEST_ASSERT_FALSE(pinCanAssign(c, PIN_FN_ONEWIRE, pin, 0));
        TEST_ASSERT_EQUAL_INT(0, pinRepairLoaded(c, pin, 0));
    }
}

static bool hasText(const char *path, const char *text) { return repo_slurp(path).find(text) != std::string::npos; }

static void test_usb_free_define_per_board(void)
{
    const char *def = "#define PIN_USB_GPIO_FREE";
    TEST_ASSERT_TRUE(hasText("variants/heltec_wifi_lora_32_V3/configuration.h", def));
    TEST_ASSERT_TRUE(hasText("variants/heltec_wireless_stick/configuration.h", def));
    TEST_ASSERT_FALSE(hasText("variants/heltec_wifi_lora_32_V4/configuration.h", def));
    TEST_ASSERT_FALSE(hasText("variants/E22_1262_S3-DevKitC-1-N16R8/configuration.h", def));
    TEST_ASSERT_FALSE(hasText("variants/E22_1268_S3-DevKitC-1-N16R8/configuration.h", def));
    TEST_ASSERT_TRUE(hasText("src/pin_board.cpp", "#if defined(PIN_USB_GPIO_FREE)\n    c.usbFree = true;"));
}

// Heltec V4: the transmit amplifier pins are HARD reserved (refused when set, repaired at load)
static void test_v4_amplifier_pins_reserved(void)
{
    const std::string ini = repo_slurp("variants/heltec_wifi_lora_32_V4/platformio.ini");
    const std::string pb = repo_slurp("src/pin_board.cpp");
    const size_t h = pb.find("constexpr int kHard[]"), s = pb.find("constexpr int kSoft[]");
    TEST_ASSERT_TRUE(h != std::string::npos && s != std::string::npos && h < s);
    const std::string hard = pb.substr(h, s - h);
    uint64_t res = 0;
    for (const char *m : {"P_LORA_PA_POWER", "P_LORA_PA_EN", "P_LORA_PA_TX_EN", "P_LORA_PA_CTX"})
    {
        const size_t d = ini.find(std::string("-D ") + m + "=");
        TEST_ASSERT_TRUE_MESSAGE(d != std::string::npos, m);
        res |= B(atoi(ini.c_str() + d + strlen(m) + 4));
        TEST_ASSERT_TRUE_MESSAGE(hard.find(std::string("WX_RES(") + m + ")") != std::string::npos, m);
    }
    TEST_ASSERT_TRUE(res == (B(2) | B(5) | B(7) | B(46)));
    const PinContext c = ctx(PIN_CHIP_ESP32S3, false, NULL, res);
    for (int pin : {2, 5, 7, 46})
    {
        TEST_ASSERT_FALSE(pinCanAssign(c, PIN_FN_ONEWIRE, pin, 0));
        TEST_ASSERT_EQUAL_INT(0, pinRepairLoaded(c, pin, 0));
    }
}

// boot repair notice: nothing, then several pins, then a short buffer, then a full note
static void test_pin_repair_note(void)
{
    char out[160] = "x";
    TEST_ASSERT_FALSE(pinRepairText(out, sizeof(out)));
    pinRepairNote("onewire", 26);
    pinRepairNote("button", 30);
    TEST_ASSERT_TRUE(pinRepairText(out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("onewire gpio 26, button gpio 30", out);
    char small[10];
    TEST_ASSERT_TRUE(pinRepairText(small, sizeof(small)));
    TEST_ASSERT_EQUAL_STRING("onewire g", small);
    for (int i = 0; i < 20; i++)
        pinRepairNote("beep led", -2147483647);
    TEST_ASSERT_TRUE(pinRepairText(out, sizeof(out)));
    const std::string full(out);
    TEST_ASSERT_TRUE(full.size() < PIN_REPAIR_NOTE_MAX);
    TEST_ASSERT_EQUAL_STRING("-2147483647", full.substr(full.size() - 11).c_str()); // no half entry
}

static void test_boot_repair_notes_every_dropped_pin(void)
{
    const std::string es = repo_slurp("src/esp32/esp32_flash.cpp");
    TEST_ASSERT_TRUE(es.find("pinRepairNote(r.label, was);") != std::string::npos);
    const std::string nrf = repo_slurp("src/nrf52/nrf52_flash.cpp");
    for (const char *call : {"drop_pin(meshcom_settings.node_button_pin, 0, \"node_button_pin\", \"button\", \"reserved\");",
                             "drop_pin(meshcom_settings.node_analog_pin, 99, \"node_analog_pin\", \"analog\", \"reserved\");",
                             "drop_pin(meshcom_settings.node_owgpio, 0, \"node_owgpio\", \"onewire\", \"reserved\");"})
        TEST_ASSERT_TRUE_MESSAGE(nrf.find(call) != std::string::npos, call);
}

// body of one command handler in src/commands/
static std::string handler(const char *file, const char *name)
{
    const std::string s = repo_slurp(file);
    const size_t a = s.find(std::string("static CmdEnd ") + name + "(CmdCtx &ctx)\n{");
    TEST_ASSERT_TRUE_MESSAGE(a != std::string::npos, name);
    const size_t b = s.find("\n}\n", a);
    TEST_ASSERT_TRUE(b != std::string::npos);
    return s.substr(a, b - a);
}

static int count(const std::string &s, const char *what)
{
    int n = 0;
    for (size_t p = s.find(what); p != std::string::npos; p = s.find(what, p + 1))
        n++;
    return n;
}

// every refusal of a pin setter answers the phone with the register that holds the pin
static void test_refused_pin_setters_send_the_status(void)
{
    struct Row { const char *file, *name, *refused; int refusals, plainDone; };
    const Row rows[] = {
        // plainDone: the "return CMD_DONE" that are no refusal (windpin: not in this build; beep: success)
        {"src/commands/cmd_sensors.cpp", "cmdOnewireGpio", "return pinKept(ctx);", 4, 0},
        {"src/commands/cmd_sensors.cpp", "cmdWindpin", "return pinKept(ctx);", 3, 1},
        {"src/commands/cmd_io.cpp", "cmdButtonGpio", "return pinKept(ctx, ctx.wantSens);", 3, 0},
        {"src/commands/cmd_io.cpp", "cmdAnalogGpio", "return pinKept(ctx, ctx.wantAnalog);", 3, 0},
        {"src/commands/cmd_display.cpp", "cmdBeepPin", "return beepPinKept(ctx);", 3, 1},
        {"src/commands/cmd_display.cpp", "cmdBeepLed", "return beepPinKept(ctx);", 3, 1},
    };
    for (const Row &r : rows)
    {
        const std::string body = handler(r.file, r.name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(r.refusals, count(body, r.refused), r.name);
        TEST_ASSERT_EQUAL_INT_MESSAGE(r.plainDone, count(body, "return CMD_DONE;"), r.name);
    }
    // the reserved-pin messages of the nRF52 / RAK guards reach the phone too
    TEST_ASSERT_TRUE(handler("src/commands/cmd_sensors.cpp", "cmdOnewireGpio").find("cmdRefuse(\"GPIO 0-2") != std::string::npos);
    TEST_ASSERT_TRUE(handler("src/commands/cmd_io.cpp", "cmdButtonGpio").find("cmdRefuse(NRF_PIN_REFUSED, \"BUTTON\")") != std::string::npos);
    TEST_ASSERT_TRUE(handler("src/commands/cmd_io.cpp", "cmdAnalogGpio").find("cmdRefuse(NRF_PIN_REFUSED, \"ANALOG\")") != std::string::npos);
}

// --onewire on without any pin says so, after the switch is stored, and still answers with the status
static void test_onewire_on_without_pin_says_so(void)
{
    const std::string body = handler("src/commands/cmd_sensors.cpp", "cmdOnewireOn");
    const size_t save = body.find("save_settings()");
    const size_t say = body.find("if(meshcom_settings.node_owgpio <= 0 && pinBoardDefault(PIN_FN_ONEWIRE) < 0)\n        cmdRefuse(\"onewire: no pin set, use --onewire gpio <n>\\n\");");
    TEST_ASSERT_TRUE(save != std::string::npos && say != std::string::npos && save < say);
    TEST_ASSERT_EQUAL_INT(0, count(body, "return CMD_DONE;"));
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_beeper_loader_refuses_strapping_pins);
    RUN_TEST(test_tables_consistent);
    RUN_TEST(test_exact_sets);
    RUN_TEST(test_unknown_env_no_output);
    RUN_TEST(test_classify_classic);
    RUN_TEST(test_classify_s3);
    RUN_TEST(test_classify_nrf52);
    RUN_TEST(test_free_reserved_claimed);
    RUN_TEST(test_assign);
    RUN_TEST(test_assign_input_only);
    RUN_TEST(test_repair_loaded);
    RUN_TEST(test_repair_soft_pin_kept);
    RUN_TEST(test_repair_hard_pin_reset);
    RUN_TEST(test_soft_pin_refused_by_can_assign);
    RUN_TEST(test_names);
    RUN_TEST(test_beeper_functions);
    RUN_TEST(test_beeper_pin_refused_by_gpio_when_claimed);
    RUN_TEST(test_beeper_board_plumbing_in_source);
    RUN_TEST(test_nrf52_load_keeps_free_pins);
    RUN_TEST(test_v3_usb_pins_usable_for_a_sensor);
    RUN_TEST(test_s3_without_define_keeps_usb_ban);
    RUN_TEST(test_usb_free_define_per_board);
    RUN_TEST(test_v4_amplifier_pins_reserved);
    RUN_TEST(test_pin_repair_note);
    RUN_TEST(test_boot_repair_notes_every_dropped_pin);
    RUN_TEST(test_refused_pin_setters_send_the_status);
    RUN_TEST(test_onewire_on_without_pin_says_so);
    return UNITY_END();
}
