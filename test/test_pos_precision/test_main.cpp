// Native tests for the WEB-UI-02 D2 position precision (src/pos_precision.h)
// and the call sites that apply it (source-grep, firmware files are not built here).
//
//   pio test -e native -f test_pos_precision

#include <unity.h>

#include <math.h>
#include <stdio.h>
#include <string>

#include <pos_precision.h>
#include "repo_file.h"

void setUp(void)    {}
void tearDown(void) {}

// Same arithmetic as PositionToAPRS (loop_functions.cpp, bConvPos): degrees -> DDMM.MM
static std::string ddmm(double deg)
{
    double a = fabs(deg);
    int d = (int)a;
    double v = d * 100.0 + (a - d) * 60.0;
    char b[24];
    snprintf(b, sizeof(b), "%07.2lf", v);
    return b;
}

#define EQD(a, b) TEST_ASSERT_TRUE(fabs((a) - (b)) < 1e-9)

static double fromMin(int deg, double min) { return deg + min / 60.0; }

void test_exact_and_invalid_unchanged(void)
{
    double v = 48.123456;
    EQD(v, posPrecisionRound(v, POSPRE_EXACT));
    EQD(v, posPrecisionRound(v, -1));
    EQD(v, posPrecisionRound(v, POSPRE_COUNT));
    EQD(-v, posPrecisionRound(-v, 99));
}

void test_steps_north_east(void)
{
    double v = fromMin(48, 7.4567);   // 48 deg 07.4567'
    TEST_ASSERT_EQUAL_STRING("4807.46", ddmm(posPrecisionRound(v, POSPRE_0_01)).c_str());
    TEST_ASSERT_EQUAL_STRING("4807.50", ddmm(posPrecisionRound(v, POSPRE_0_1)).c_str());
    TEST_ASSERT_EQUAL_STRING("4807.00", ddmm(posPrecisionRound(v, POSPRE_1)).c_str());
    TEST_ASSERT_EQUAL_STRING("4810.00", ddmm(posPrecisionRound(v, POSPRE_10)).c_str());
}

void test_signed_input_keeps_sign(void)
{
    double v = fromMin(16, 22.3333);
    double r = posPrecisionRound(-v, POSPRE_0_1);
    TEST_ASSERT_TRUE(r < 0.0);
    EQD(-posPrecisionRound(v, POSPRE_0_1), r);   // S/W mirror N/E
    TEST_ASSERT_EQUAL_STRING("1622.30", ddmm(r).c_str());
}

void test_carry_to_next_degree(void)
{
    double v = fromMin(47, 59.996);
    double r = posPrecisionRound(v, POSPRE_0_01);
    TEST_ASSERT_EQUAL_STRING("4800.00", ddmm(r).c_str());
    EQD(48.0, r);
    EQD(-48.0, posPrecisionRound(-v, POSPRE_0_01));
    TEST_ASSERT_EQUAL_STRING("4800.00", ddmm(posPrecisionRound(fromMin(47, 56.0), POSPRE_10)).c_str());
}

void test_coarse_value_shows_in_text(void)
{
    // the text of the rounded value carries zeros where the step is coarser than 0.01'
    std::string t = ddmm(posPrecisionRound(fromMin(11, 33.789), POSPRE_1));
    TEST_ASSERT_EQUAL_STRING("1134.00", t.c_str());
    TEST_ASSERT_EQUAL_STRING("1133.79", ddmm(fromMin(11, 33.789)).c_str());
}

void test_parse_name_round_trip(void)
{
    for (int i = 0; i < POSPRE_COUNT; i++)
    {
        int out = -7;
        TEST_ASSERT_TRUE(posPrecisionParse(posPrecisionName(i), &out));
        TEST_ASSERT_EQUAL_INT(i, out);
    }
    int out = 42;
    TEST_ASSERT_FALSE(posPrecisionParse("0.5", &out));
    TEST_ASSERT_FALSE(posPrecisionParse(NULL, &out));
    TEST_ASSERT_EQUAL_INT(42, out);
    TEST_ASSERT_EQUAL_STRING("exact", posPrecisionName(77));
}

// ---- call sites -----------------------------------------------------------

static std::string slice(const std::string &s, const char *from, const char *to)
{
    size_t a = s.find(from);
    TEST_ASSERT_TRUE_MESSAGE(a != std::string::npos, from);
    size_t b = s.find(to, a + 1);
    TEST_ASSERT_TRUE_MESSAGE(b != std::string::npos, to);
    return s.substr(a, b - a);
}

void test_send_position_rounds_before_aprs(void)
{
    std::string src = repo_slurp("src/loop_functions.cpp");
    std::string fn = slice(src, "void sendPosition(unsigned long", "\nvoid sendAPPPosition(");
    size_t r1 = fn.find("posPrecisionRound(lat, meshcom_settings.node_pospre)");
    size_t r2 = fn.find("posPrecisionRound(lon, meshcom_settings.node_pospre)");
    size_t p1 = fn.find("PositionToAPRS(");
    TEST_ASSERT_TRUE_MESSAGE(r1 != std::string::npos, "lat not rounded in sendPosition");
    TEST_ASSERT_TRUE_MESSAGE(r2 != std::string::npos, "lon not rounded in sendPosition");
    TEST_ASSERT_TRUE(p1 != std::string::npos);
    TEST_ASSERT_TRUE_MESSAGE(r1 < p1 && r2 < p1, "rounding must precede PositionToAPRS");
}

void test_send_app_position_not_rounded(void)
{
    std::string src = repo_slurp("src/loop_functions.cpp");
    size_t a = src.find("void sendAPPPosition(double");
    TEST_ASSERT_TRUE(a != std::string::npos);
    size_t b = src.find("\n}\n", a);
    TEST_ASSERT_TRUE(b != std::string::npos);
    TEST_ASSERT_TRUE(src.substr(a, b - a).find("posPrecisionRound") == std::string::npos);
}

void test_aprs_is_rounds_lat_lon(void)
{
    std::string src = repo_slurp("src/aprs_is_client.cpp");
    TEST_ASSERT_TRUE(src.find("#include \"pos_precision.h\"") != std::string::npos);
    TEST_ASSERT_TRUE(src.find("posPrecisionRound(meshcom_settings.node_lat, meshcom_settings.node_pospre)") != std::string::npos);
    TEST_ASSERT_TRUE(src.find("posPrecisionRound(meshcom_settings.node_lon, meshcom_settings.node_pospre)") != std::string::npos);
}

void test_declaration_matches_definition(void)
{
    std::string h = repo_slurp("src/loop_functions.h");
    size_t a = h.find("String PositionToAPRS(");
    TEST_ASSERT_TRUE(a != std::string::npos);
    std::string decl = h.substr(a, h.find(';', a) - a);
    TEST_ASSERT_TRUE_MESSAGE(decl.find("float co2") != std::string::npos, "declaration lacks co2");
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_exact_and_invalid_unchanged);
    RUN_TEST(test_steps_north_east);
    RUN_TEST(test_signed_input_keeps_sign);
    RUN_TEST(test_carry_to_next_degree);
    RUN_TEST(test_coarse_value_shows_in_text);
    RUN_TEST(test_parse_name_round_trip);
    RUN_TEST(test_send_position_rounds_before_aprs);
    RUN_TEST(test_send_app_position_not_rounded);
    RUN_TEST(test_aprs_is_rounds_lat_lon);
    RUN_TEST(test_declaration_matches_definition);
    return UNITY_END();
}
