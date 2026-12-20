// Host test for src/mc5_extra.h (MC5-FORMAT-01): scaling and selection of the further position values, round trip
// through the real mc5Encode / mc5Decode.
//
//   pio test -e native_mc5_extra

#include <unity.h>

#include <math.h>
#include <string.h>

#include <mc5_codec.h>
#include <mc5_extra.h>
#include <test_inject_sens.h>
#include <pos_values.h>
#include "../support/repo_file.h"
#include <string>

void setUp(void) {}
void tearDown(void) {}

static Mc5ExtraIn allOn(void)
{
    Mc5ExtraIn in;
    memset(&in, 0, sizeof in);
    in.windOk = in.gustOk = in.powerOk = in.shuntOk = in.ntcOk = in.analogOk = true;
    return in;
}

static void test_all_off_is_empty(void)
{
    Mc5ExtraIn in;
    memset(&in, 0, sizeof in);
    in.windKmh = 12; in.gustKmh = 20; in.powerMw = 5; in.shuntMv = 1; in.ntcC = 20; in.analogV = 1;   // values without the flag
    Mc5Extra out[MC5_EXTRA_MAX];
    TEST_ASSERT_EQUAL_UINT8(0, mc5ExtraSelect(in, out));
}

static void test_scaling_and_order(void)
{
    Mc5ExtraIn in = allOn();
    in.windKmh = 12.34f; in.gustKmh = 20.0f; in.powerMw = 1234.0f; in.shuntMv = 12.34f; in.ntcC = 41.3f; in.analogV = 3.301f;
    Mc5Extra out[MC5_EXTRA_MAX];
    TEST_ASSERT_EQUAL_UINT8(6, mc5ExtraSelect(in, out));
    const uint8_t no[6] = { 1, 2, 7, 8, 9, 10 };
    const int32_t val[6] = { 123, 200, 1234, 1234, 413, 3301 };
    for(int i = 0; i < 6; i++)
    {
        TEST_ASSERT_EQUAL_UINT8(no[i], out[i].no);
        TEST_ASSERT_EQUAL_INT32(val[i], out[i].val);
    }
}

static void test_sign_and_rounding(void)
{
    Mc5ExtraIn in = allOn();
    in.windOk = in.gustOk = in.powerOk = false;
    in.shuntMv = -12.346f;       // -1234.6 -> -1235 (to nearest, away from zero at .5)
    in.ntcC = -5.25f;            // -52.5 -> -53
    in.analogV = 0.0004f;        // 0.4 -> 0
    Mc5Extra out[MC5_EXTRA_MAX];
    TEST_ASSERT_EQUAL_UINT8(3, mc5ExtraSelect(in, out));
    TEST_ASSERT_EQUAL_INT32(-1235, out[0].val);
    TEST_ASSERT_EQUAL_INT32(-53, out[1].val);
    TEST_ASSERT_EQUAL_INT32(0, out[2].val);
    in.analogV = 0.0006f;
    mc5ExtraSelect(in, out);
    TEST_ASSERT_EQUAL_INT32(1, out[2].val);
}

static void test_invalid_left_out(void)
{
    Mc5ExtraIn in = allOn();
    in.windKmh = NAN; in.gustKmh = INFINITY; in.powerMw = -1.0f; in.shuntMv = 90.0f; in.ntcC = -300.0f; in.analogV = 3.0e9f;
    Mc5Extra out[MC5_EXTRA_MAX];
    TEST_ASSERT_EQUAL_UINT8(0, mc5ExtraSelect(in, out));
    in.windKmh = -0.5f; in.gustKmh = -INFINITY; in.powerMw = 3.0e9f; in.shuntMv = NAN; in.ntcC = NAN; in.analogV = NAN;
    TEST_ASSERT_EQUAL_UINT8(0, mc5ExtraSelect(in, out));
}

static void test_one_bad_does_not_drop_the_others(void)
{
    Mc5ExtraIn in = allOn();
    in.windKmh = NAN; in.gustKmh = 7.0f; in.powerMw = 100.0f; in.shuntMv = 1.0f; in.ntcC = 20.0f; in.analogV = NAN;
    Mc5Extra out[MC5_EXTRA_MAX];
    TEST_ASSERT_EQUAL_UINT8(4, mc5ExtraSelect(in, out));
    TEST_ASSERT_EQUAL_UINT8(2, out[0].no);
    TEST_ASSERT_EQUAL_UINT8(9, out[3].no);
}

static void fillFrame(Mc5Frame &f)
{
    memset(&f, 0, sizeof f);
    f.type = 1;
    strcpy(f.call, "DK5EN");
    f.ssid = 1;
    f.id = 0x1234;
    f.lat = 123456; f.lon = 54321;
    f.symTable = '/'; f.symbol = '#';
}

static void test_round_trip(void)
{
    Mc5ExtraIn in = allOn();
    in.windKmh = 12.3f; in.gustKmh = 25.0f; in.powerMw = 40000.0f; in.shuntMv = -0.5f; in.ntcC = -12.3f; in.analogV = 3.3f;
    static Mc5Frame f, g;
    fillFrame(f);
    TEST_ASSERT_TRUE(mc5ExtraApply(f, in));
    uint8_t buf[255];
    int n = mc5Encode(f, buf, sizeof buf);
    TEST_ASSERT_GREATER_THAN(0, n);
    TEST_ASSERT_EQUAL_INT(0, mc5Decode(buf, (size_t)n, g));
    TEST_ASSERT_EQUAL_UINT8(6, g.extraCount);
    const uint8_t no[6] = { 1, 2, 7, 8, 9, 10 };
    const int32_t val[6] = { 123, 250, 40000, -50, -123, 3300 };
    for(int i = 0; i < 6; i++)
    {
        TEST_ASSERT_EQUAL_UINT8(no[i], g.extra[i].no);
        TEST_ASSERT_EQUAL_INT32(val[i], g.extra[i].val);
    }
}

static void test_apply_nothing_leaves_frame(void)
{
    static Mc5Frame f;
    fillFrame(f);
    Mc5ExtraIn in;
    memset(&in, 0, sizeof in);
    TEST_ASSERT_FALSE(mc5ExtraApply(f, in));
    TEST_ASSERT_EQUAL_UINT8(0, f.extraCount);
}

// A frame with the longest comment and name still encodes with the values, or fails cleanly (the caller keeps the copy without).
static void test_near_size_limit(void)
{
    Mc5ExtraIn in = allOn();
    in.windKmh = 100.0f; in.gustKmh = 150.0f; in.powerMw = 2.0e6f; in.shuntMv = 80.0f; in.ntcC = 85.0f; in.analogV = 3000.0f;
    static Mc5Frame f;
    fillFrame(f);
    static const uint8_t text[32] = "0123456789012345678901234567890";
    f.comment = text; f.commentLen = 31;
    f.name = text; f.nameLen = 31;
    uint8_t small[255];
    int without = mc5Encode(f, small, sizeof small);
    TEST_ASSERT_GREATER_THAN(0, without);
    TEST_ASSERT_TRUE(mc5ExtraApply(f, in));
    int with = mc5Encode(f, small, sizeof small);
    TEST_ASSERT_GREATER_THAN(without, with);
    TEST_ASSERT_LESS_OR_EQUAL(255, with);
    // too small a buffer: an error, nothing written beyond cap
    uint8_t tight[255];
    memset(tight, 0xA5, sizeof tight);
    int r = mc5Encode(f, tight, (size_t)(with - 1));
    TEST_ASSERT_LESS_THAN(0, r);
    for(int i = with - 1; i < 255; i++)
        TEST_ASSERT_EQUAL_UINT8(0xA5, tight[i]);
}

// ---- bench instrument "--inject sens" (src/test_inject_sens.h) -------------------------------------------------
static char g_lines[40][96];
static int g_nlines;

static void emitCollect(void *, const char *line)
{
    if(g_nlines < 40)
        snprintf(g_lines[g_nlines++], sizeof g_lines[0], "%s", line);
}

static int sensCmd(TiSensState &st, const char *args)
{
    g_nlines = 0;
    tiSensCommand(&st, args, emitCollect, NULL);
    return g_nlines;
}

static TiSensState freshState(void)
{
    TiSensState st;
    memset(&st, 0, sizeof st);
    return st;
}

static void test_sens_set_list_off(void)
{
    TiSensState st = freshState();
    TEST_ASSERT_EQUAL_INT(1, sensCmd(st, ""));
    TEST_ASSERT_EQUAL_STRING("[INJ];sens;none", g_lines[0]);
    TEST_ASSERT_EQUAL_INT(1, sensCmd(st, " wind=12.5"));
    TEST_ASSERT_EQUAL_STRING("[INJ];sens;wind;12.5", g_lines[0]);
    TEST_ASSERT_EQUAL_INT(2, sensCmd(st, "ntc=-4.25 analog=0"));
    TEST_ASSERT_EQUAL_STRING("[INJ];sens;ntc;-4.25", g_lines[0]);
    TEST_ASSERT_EQUAL_STRING("[INJ];sens;analog;0", g_lines[1]);
    TEST_ASSERT_EQUAL_INT(3, sensCmd(st, ""));   // listed in id order
    TEST_ASSERT_EQUAL_STRING("[INJ];sens;wind;12.5", g_lines[0]);
    TEST_ASSERT_EQUAL_STRING("[INJ];sens;ntc;-4.25", g_lines[1]);
    TEST_ASSERT_EQUAL_STRING("[INJ];sens;analog;0", g_lines[2]);
    TEST_ASSERT_EQUAL_INT(1, sensCmd(st, "wind=off"));
    TEST_ASSERT_EQUAL_STRING("[INJ];sens;wind;off", g_lines[0]);
    TEST_ASSERT_FALSE(tiSensHas(&st, TI_WIND));
    TEST_ASSERT_TRUE(tiSensHas(&st, TI_NTC));
    TEST_ASSERT_EQUAL_INT(1, sensCmd(st, "wind=off"));   // off of an inactive value is fine
    TEST_ASSERT_EQUAL_INT(1, sensCmd(st, "off"));
    TEST_ASSERT_EQUAL_STRING("[INJ];sens;all;off", g_lines[0]);
    TEST_ASSERT_EQUAL_UINT32(0, st.mask);
    sensCmd(st, "");
    TEST_ASSERT_EQUAL_STRING("[INJ];sens;none", g_lines[0]);
}

static void test_sens_names_and_aliases(void)
{
    TiSensState st = freshState();
    const struct { const char *name; int id; const char *canon; } t[] = {
        {"wind", TI_WIND, "wind"}, {"gust", TI_GUST, "gust"}, {"power", TI_POWER, "power"}, {"shunt", TI_SHUNT, "shunt"},
        {"ntc", TI_NTC, "ntc"}, {"analog", TI_ANALOG, "analog"}, {"temp", TI_TEMP, "temp"}, {"temp2", TI_TEMP2, "temp2"},
        {"out", TI_TEMP2, "temp2"}, {"onewire", TI_TEMP2, "temp2"}, {"hum", TI_HUM, "hum"}, {"press", TI_PRESS, "press"},
        {"qfe", TI_QFE, "qfe"}, {"baroalt", TI_QFE, "qfe"}, {"qnh", TI_QNH, "qnh"}, {"gas", TI_GAS, "gas"},
        {"gasres", TI_GAS, "gas"}, {"co2", TI_CO2, "co2"}, {"uv", TI_UV, "uv"}, {"uvindex", TI_UV, "uv"},
        {"vbus", TI_VBUS, "vbus"}, {"vcurrent", TI_VCURRENT, "vcurrent"},
    };
    for(const auto &e : t)
    {
        char arg[40];
        snprintf(arg, sizeof arg, "%s=1.5", e.name);
        sensCmd(st, "off");
        TEST_ASSERT_EQUAL_INT(1, sensCmd(st, arg));
        char want[64];
        snprintf(want, sizeof want, "[INJ];sens;%s;1.5", e.canon);
        TEST_ASSERT_EQUAL_STRING(want, g_lines[0]);
        TEST_ASSERT_EQUAL_UINT32(1u << e.id, st.mask);
    }
}

static void test_sens_invalid_changes_nothing(void)
{
    TiSensState st = freshState();
    sensCmd(st, "wind=7 temp=21.5");
    const TiSensState before = st;
    const char *bad[] = {
        "foo=1", "wind", "wind=", "wind=abc", "wind=nan", "wind=NaN", "wind=inf", "wind=-inf", "wind=infinity", "wind=1e999",
        "wind=1e39", "wind=1,5", "wind=0x10", "wind=1.2.3", "wind=--1", "wind=+", "wind=.", "wind=12km", "wind=1e", "Wind=1",
        "=5", "wind=5 bogus=1", "bogus=1 wind=5", "wind=5 temp=nan", "wind=5 hum", "wind=123456789012345678901234567",
    };
    for(const char *b : bad)
    {
        TEST_ASSERT_EQUAL_INT_MESSAGE(1, sensCmd(st, b), b);
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, strncmp(g_lines[0], "[INJ];sens;err;", 15), b);
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(before.mask, st.mask, b);
        TEST_ASSERT_EQUAL_MEMORY_MESSAGE(before.v, st.v, sizeof st.v, b);
    }
    sensCmd(st, "wind=5 hum");   // the reason names the token
    TEST_ASSERT_EQUAL_STRING("[INJ];sens;err;usage:hum", g_lines[0]);
    sensCmd(st, "foo=1");
    TEST_ASSERT_EQUAL_STRING("[INJ];sens;err;unknown_name:foo", g_lines[0]);
    sensCmd(st, "wind=nan");
    TEST_ASSERT_EQUAL_STRING("[INJ];sens;err;bad_value:wind=nan", g_lines[0]);
    // too many pairs: refused whole
    std::string many;
    for(int i = 0; i < TI_SENS_MAX_PAIRS + 1; i++)
        many += "wind=1 ";
    sensCmd(st, many.c_str());
    TEST_ASSERT_EQUAL_STRING("[INJ];sens;err;too_many", g_lines[0]);
    TEST_ASSERT_EQUAL_UINT32(before.mask, st.mask);
}

static void test_sens_value_forms(void)
{
    float v = 99.0f;
    TEST_ASSERT_TRUE(tiSensParseValue("-0.5", 4, &v));
    TEST_ASSERT_EQUAL_FLOAT(-0.5f, v);
    TEST_ASSERT_TRUE(tiSensParseValue("+3", 2, &v));
    TEST_ASSERT_EQUAL_FLOAT(3.0f, v);
    TEST_ASSERT_TRUE(tiSensParseValue("1e2", 3, &v));
    TEST_ASSERT_EQUAL_FLOAT(100.0f, v);
    TEST_ASSERT_TRUE(tiSensParseValue("0", 1, &v));
    TEST_ASSERT_EQUAL_FLOAT(0.0f, v);
    TEST_ASSERT_TRUE(tiSensParseValue(".5", 2, &v));
    TEST_ASSERT_EQUAL_FLOAT(0.5f, v);
    v = 7.0f;
    TEST_ASSERT_FALSE(tiSensParseValue("nan", 3, &v));
    TEST_ASSERT_EQUAL_FLOAT(7.0f, v);   // untouched on failure
    TEST_ASSERT_FALSE(tiSensParseValue("", 0, &v));
    TEST_ASSERT_FALSE(tiSensParseValue(NULL, 3, &v));
}

// Nothing injected: every hook leaves its inputs byte for byte as they were.
static void test_sens_nothing_injected_changes_nothing(void)
{
    TiSensState st = freshState();
    float p = 1013.2f, h = 45.5f, t = NAN, t2 = -3.5f, g = 0.0f, c = 450.0f, q = 1020.1f;
    int f = 123;
    tiSensPosArgs(&st, &p, &h, &t, &t2, &g, &c, &f, &q);
    TEST_ASSERT_EQUAL_FLOAT(1013.2f, p);
    TEST_ASSERT_TRUE(isnan(t));
    TEST_ASSERT_EQUAL_INT(123, f);
    Mc5ExtraIn in = allOn();
    in.windKmh = 3; in.ntcC = -1;
    const Mc5ExtraIn copy = in;
    tiSensExtra(&st, &in);
    TEST_ASSERT_EQUAL_MEMORY(&copy, &in, sizeof in);
    TEST_ASSERT_EQUAL_FLOAT(5.0f, tiSensOr(&st, TI_TEMP, 5.0f));
    TEST_ASSERT_FALSE(tiSensHas(&st, -1));
    TEST_ASSERT_FALSE(tiSensHas(&st, TI_COUNT));
}

static void test_sens_pos_args_replace_only_injected(void)
{
    TiSensState st = freshState();
    sensCmd(st, "temp=-12.3 press=987.6 qfe=1234.4 gas=55.5 qnh=0");
    float p = 1013.2f, h = 45.5f, t = NAN, t2 = -3.5f, g = 0.0f, c = 450.0f, q = 1020.1f;
    int f = 123;
    tiSensPosArgs(&st, &p, &h, &t, &t2, &g, &c, &f, &q);
    TEST_ASSERT_EQUAL_FLOAT(987.6f, p);
    TEST_ASSERT_EQUAL_FLOAT(45.5f, h);       // not injected
    TEST_ASSERT_EQUAL_FLOAT(-12.3f, t);      // replaces even a NaN (sensor without a reading)
    TEST_ASSERT_EQUAL_FLOAT(-3.5f, t2);
    TEST_ASSERT_EQUAL_FLOAT(55.5f, g);
    TEST_ASSERT_EQUAL_FLOAT(450.0f, c);
    TEST_ASSERT_EQUAL_INT(1234, f);          // qfe is an integer on air
    TEST_ASSERT_EQUAL_FLOAT(0.0f, q);        // an injected 0 is passed on (the tag builder decides about 0)
    sensCmd(st, "qfe=-0.6");
    tiSensPosArgs(&st, &p, &h, &t, &t2, &g, &c, &f, &q);
    TEST_ASSERT_EQUAL_INT(-1, f);
}

// Injected value -> Mc5ExtraIn -> mc5ExtraSelect/Apply -> mc5Encode -> mc5Decode.
static bool roundTrip(const char *args, Mc5Frame &g)
{
    TiSensState st = freshState();
    sensCmd(st, args);
    Mc5ExtraIn in;
    memset(&in, 0, sizeof in);
    tiSensExtra(&st, &in);
    static Mc5Frame f;
    fillFrame(f);
    if(!mc5ExtraApply(f, in))
        return false;
    uint8_t buf[255];
    int n = mc5Encode(f, buf, sizeof buf);
    TEST_ASSERT_GREATER_THAN(0, n);
    TEST_ASSERT_EQUAL_INT(0, mc5Decode(buf, (size_t)n, g));
    return true;
}

static void test_sens_end_to_end_all_six(void)
{
    static Mc5Frame g;
    TEST_ASSERT_TRUE(roundTrip("wind=12.3 gust=25 power=40000 shunt=-0.5 ntc=-12.3 analog=3.3", g));
    TEST_ASSERT_EQUAL_UINT8(6, g.extraCount);
    const uint8_t no[6] = { 1, 2, 7, 8, 9, 10 };
    const int32_t val[6] = { 123, 250, 40000, -50, -123, 3300 };
    for(int i = 0; i < 6; i++)
    {
        TEST_ASSERT_EQUAL_UINT8(no[i], g.extra[i].no);
        TEST_ASSERT_EQUAL_INT32(val[i], g.extra[i].val);
    }
}

// An injected 0 is sent for every value (real NTC and analog code treats 0.0 as "not delivered"; injection does not).
static void test_sens_end_to_end_zero_is_sent(void)
{
    static Mc5Frame g;
    TEST_ASSERT_TRUE(roundTrip("wind=0 gust=0 power=0 shunt=0 ntc=0 analog=0", g));
    TEST_ASSERT_EQUAL_UINT8(6, g.extraCount);
    for(int i = 0; i < 6; i++)
        TEST_ASSERT_EQUAL_INT32(0, g.extra[i].val);
    TEST_ASSERT_TRUE(roundTrip("ntc=0", g));
    TEST_ASSERT_EQUAL_UINT8(1, g.extraCount);
    TEST_ASSERT_EQUAL_UINT8(MC5_X_NTC, g.extra[0].no);
    TEST_ASSERT_TRUE(roundTrip("analog=0", g));
    TEST_ASSERT_EQUAL_UINT8(MC5_X_ANALOG, g.extra[0].no);
    TEST_ASSERT_TRUE(roundTrip("gust=0", g));          // gust alone, without wind
    TEST_ASSERT_EQUAL_UINT8(MC5_X_GUST, g.extra[0].no);
    TEST_ASSERT_TRUE(roundTrip("shunt=0", g));
    TEST_ASSERT_EQUAL_UINT8(MC5_X_SHUNT, g.extra[0].no);
}

static void test_sens_end_to_end_limits(void)
{
    static Mc5Frame g;
    // shunt register range +-81.92 mV, NTC just above absolute zero, big and small analog, width steps of the codec (127/128)
    TEST_ASSERT_TRUE(roundTrip("shunt=81.92 ntc=-273.1 analog=2147483", g));
    TEST_ASSERT_EQUAL_UINT8(3, g.extraCount);
    TEST_ASSERT_EQUAL_INT32(8192, g.extra[0].val);
    TEST_ASSERT_EQUAL_INT32(-2731, g.extra[1].val);
    TEST_ASSERT_EQUAL_INT32(2147483000, g.extra[2].val);
    TEST_ASSERT_TRUE(roundTrip("shunt=-81.92 power=2000000 wind=0.1 gust=1000", g));
    TEST_ASSERT_EQUAL_INT32(1, g.extra[0].val);
    TEST_ASSERT_EQUAL_INT32(10000, g.extra[1].val);
    TEST_ASSERT_EQUAL_INT32(2000000, g.extra[2].val);
    TEST_ASSERT_EQUAL_INT32(-8192, g.extra[3].val);
    TEST_ASSERT_TRUE(roundTrip("wind=12.7 gust=12.8", g));   // 127 and 128: one byte, two bytes
    TEST_ASSERT_EQUAL_INT32(127, g.extra[0].val);
    TEST_ASSERT_EQUAL_INT32(128, g.extra[1].val);
    // outside what a measurement can be: injected, but left out by mc5ExtraSelect, never clamped
    TEST_ASSERT_FALSE(roundTrip("shunt=81.93 ntc=-273.15 analog=2147484 power=-1 wind=-0.1 gust=-5", g));
    // one left out does not drop the others
    TEST_ASSERT_TRUE(roundTrip("shunt=90 ntc=21.5", g));
    TEST_ASSERT_EQUAL_UINT8(1, g.extraCount);
    TEST_ASSERT_EQUAL_UINT8(MC5_X_NTC, g.extra[0].no);
    TEST_ASSERT_EQUAL_INT32(215, g.extra[0].val);
}

// The injected value overrides what the real collection found, and off hands the real value back.
static void test_sens_overrides_real_collection(void)
{
    TiSensState st = freshState();
    Mc5ExtraIn in;
    memset(&in, 0, sizeof in);
    in.ntcOk = false; in.ntcC = 0.0f;               // real code: 0.0 means "not delivered"
    in.windOk = true; in.windKmh = 40.0f;
    sensCmd(st, "ntc=0 wind=5");
    tiSensExtra(&st, &in);
    TEST_ASSERT_TRUE(in.ntcOk);
    TEST_ASSERT_EQUAL_FLOAT(5.0f, in.windKmh);
    sensCmd(st, "wind=off");
    in.windKmh = 40.0f;
    tiSensExtra(&st, &in);
    TEST_ASSERT_EQUAL_FLOAT(40.0f, in.windKmh);
}

// The hooks stay where the tests above assume them; no hook, no value on air.
static void test_sens_hooks_in_sources(void)
{
    const std::string lf = repo_slurp("src/loop_functions.cpp");
    TEST_ASSERT_TRUE(lf.find("test_inject_pos_args(&press, &hum, &temp, &temp2, &gasres, &co2, &qfe, &qnh);") != std::string::npos);
    TEST_ASSERT_TRUE(lf.find("test_inject_sens_or(TI_VBUS,") != std::string::npos);
    TEST_ASSERT_TRUE(lf.find("test_inject_sens_or(TI_VCURRENT,") != std::string::npos);
    TEST_ASSERT_TRUE(lf.find("test_inject_sens_or(TI_UV,") != std::string::npos);
    TEST_ASSERT_TRUE(lf.find("test_inject_sens_has(TI_GAS)") != std::string::npos);
    TEST_ASSERT_TRUE(lf.find("test_inject_sens_has(TI_CO2)") != std::string::npos);
    const std::string rd = repo_slurp("src/mc5_radio.cpp");
    const size_t hook = rd.find("test_inject_mc5_extra(&in);");
    const size_t gate = rd.find("if(!(in.windOk || in.gustOk || in.powerOk || in.shuntOk || in.ntcOk || in.analogOk))");
    TEST_ASSERT_TRUE(hook != std::string::npos && gate != std::string::npos && hook < gate);   // the hook runs before the "nothing to add" exit
    // real code, reported not changed: a measured 0.0 counts as "not delivered" for NTC and analog
    TEST_ASSERT_TRUE(rd.find("in.ntcOk = in.ntcC != 0.0f;") != std::string::npos);
    TEST_ASSERT_TRUE(rd.find("in.analogOk = fAnalogValue != 0.0f;") != std::string::npos);
    const std::string ti = repo_slurp("src/test_inject.cpp");
    TEST_ASSERT_TRUE(ti.find("tiSensCommand(&gTiSens, args + 4, tiSensEmitSerial, NULL);") != std::string::npos);
    // MC_INJECT_HOOKS=0: the hooks are inline stubs that return their input; the state and the command are not compiled
    const std::string th = repo_slurp("src/test_inject.h");
    const size_t off = th.find("#else\n\n// MC_INJECT_HOOKS=0");
    TEST_ASSERT_TRUE(off != std::string::npos);
    TEST_ASSERT_TRUE(th.find("inline float test_inject_sens_or(int, float real)", off) != std::string::npos);
    TEST_ASSERT_TRUE(th.find("TiSensState", off) == std::string::npos);
}

// Injected MeshCom 4 values -> the real tag builder (pos_values.h): every injectable letter gives its tag, clamped as on air.
static void test_sens_mc4_tags(void)
{
    TiSensState st = freshState();
    sensCmd(st, "press=1013.25 hum=45.5 temp=-12.34 temp2=0 qfe=123 qnh=1020.1 gas=123.46 co2=450 uv=7.5 vbus=12.345 vcurrent=-250.5");
    float p = 0, h = 0, t = NAN, t2 = NAN, g = 0, c = 0, q = 0;
    int f = 0;
    tiSensPosArgs(&st, &p, &h, &t, &t2, &g, &c, &f, &q);
    const float uv = tiSensOr(&st, TI_UV, NAN), vb = tiSensOr(&st, TI_VBUS, NAN), vc = tiSensOr(&st, TI_VCURRENT, NAN);
    const struct { char letter; float v; const char *tag; } t4[] = {
        {'P', p, "/P=1013.2"}, {'H', h, "/H=45.5"}, {'T', t, "/T=-12.3"}, {'O', t2, "/O=0.0"}, {'F', (float)f, "/F=123"},
        {'Q', q, "/Q=1020.1"}, {'G', g, "/G=123.5"}, {'C', c, "/C=450"}, {'S', uv, "/S=7.5"}, {'U', vb, "/U=12.35"},
        {'I', vc, "/I=-250.5"},
    };
    for(const auto &e : t4)
    {
        char tag[24];
        TEST_ASSERT_TRUE_MESSAGE(posValPresent(e.letter, e.v), tag);
        posValTag(tag, sizeof tag, e.letter, e.v, false);
        TEST_ASSERT_EQUAL_STRING(e.tag, tag);
    }
    // limits: clamped to the documented range, an injected 0 is a reading for temperatures, not for pressure and the like
    sensCmd(st, "temp=200 hum=0 press=0");
    tiSensPosArgs(&st, &p, &h, &t, &t2, &g, &c, &f, &q);
    char tag[24];
    posValTag(tag, sizeof tag, 'T', t, false);
    TEST_ASSERT_EQUAL_STRING("/T=125.0", tag);
    TEST_ASSERT_FALSE(posValPresent('H', h));
    TEST_ASSERT_FALSE(posValPresent('P', p));
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_all_off_is_empty);
    RUN_TEST(test_scaling_and_order);
    RUN_TEST(test_sign_and_rounding);
    RUN_TEST(test_invalid_left_out);
    RUN_TEST(test_one_bad_does_not_drop_the_others);
    RUN_TEST(test_round_trip);
    RUN_TEST(test_apply_nothing_leaves_frame);
    RUN_TEST(test_near_size_limit);
    RUN_TEST(test_sens_set_list_off);
    RUN_TEST(test_sens_names_and_aliases);
    RUN_TEST(test_sens_invalid_changes_nothing);
    RUN_TEST(test_sens_value_forms);
    RUN_TEST(test_sens_nothing_injected_changes_nothing);
    RUN_TEST(test_sens_pos_args_replace_only_injected);
    RUN_TEST(test_sens_end_to_end_all_six);
    RUN_TEST(test_sens_end_to_end_zero_is_sent);
    RUN_TEST(test_sens_end_to_end_limits);
    RUN_TEST(test_sens_overrides_real_collection);
    RUN_TEST(test_sens_mc4_tags);
    RUN_TEST(test_sens_hooks_in_sources);
    return UNITY_END();
}
