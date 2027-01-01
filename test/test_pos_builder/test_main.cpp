// POSFRAME-BUILDER wave 2a: src/pos_builder.h (tag assembly of the user-selected position frame).
#include <unity.h>
#include <string>
#include <math.h>
#include "pos_builder.h"
#include "support/repo_file.h"

void setUp(void) {}
void tearDown(void) {}

// vals in posValueAt() order: P H T O F Q G C U I S D
static void fill(float *v, float val = NAN)
{
    for(size_t i = 0; i < posValueCount(); i++)
        v[i] = val;
}

static size_t idxOf(char l)
{
    for(size_t i = 0; i < posValueCount(); i++)
        if(posValueAt(i)->letter == l)
            return i;
    return 99;
}

static PosBuilderIn base(const char *letters, const float *v)
{
    PosBuilderIn in = {letters, v, "", false, "", "", "", "", "", 0};
    return in;
}

static void test_order_mandatory_first_grc_tele_last(void)
{
    float v[12];
    fill(v);
    v[idxOf('P')] = 1013.2f;
    v[idxOf('H')] = 45.0f;
    v[idxOf('T')] = 21.5f;
    PosBuilderIn in = base("TPH", v);   // selection order wins, not table order
    in.batt = "/B=087";
    in.alt = "/A=000272";
    in.ncnt = "/N3";
    in.grc = "/R=232;2321;";
    in.tele = "/Y=1";
    in.textLen = 10;
    char out[POS_TEXT_BUDGET + 1], dr[16];
    int n = posBuilderAssemble(out, sizeof(out), in, dr, sizeof(dr));
    TEST_ASSERT_EQUAL_STRING("/B=087/A=000272/N3/T=21.5/P=1013.2/H=45.0/R=232;2321;/Y=1", out);
    TEST_ASSERT_EQUAL_INT((int)strlen(out), n);
    TEST_ASSERT_EQUAL_STRING("", dr);
}

static void test_absent_values_skipped(void)
{
    float v[12];
    fill(v);
    v[idxOf('H')] = 40.0f;
    v[idxOf('P')] = 0.0f;   // boot value, not a reading
    PosBuilderIn in = base("PHTD", v);   // D with no bits: skipped
    in.batt = "/B=001";
    char out[POS_TEXT_BUDGET + 1], dr[16];
    posBuilderAssemble(out, sizeof(out), in, dr, sizeof(dr));
    TEST_ASSERT_EQUAL_STRING("/B=001/H=40.0", out);
    TEST_ASSERT_EQUAL_STRING("", dr);
}

static void test_none_and_empty_letters(void)
{
    float v[12];
    fill(v, 50.0f);
    PosBuilderIn in = base("-", v);
    in.batt = "/B=010";
    char out[POS_TEXT_BUDGET + 1];
    posBuilderAssemble(out, sizeof(out), in, NULL, 0);
    TEST_ASSERT_EQUAL_STRING("/B=010", out);
    in.letters = "";
    posBuilderAssemble(out, sizeof(out), in, NULL, 0);
    TEST_ASSERT_EQUAL_STRING("/B=010", out);
}

static void test_drops_from_the_end(void)
{
    float v[12];
    fill(v);
    v[idxOf('P')] = 1100.0f;
    v[idxOf('H')] = 100.0f;
    v[idxOf('T')] = -55.0f;
    v[idxOf('O')] = -55.0f;
    v[idxOf('Q')] = 1100.0f;
    PosBuilderIn in = base("PHTOQ", v);
    in.batt = "/B=100";                       // 6
    in.alt = "/A=-01640";                     // 9
    in.ncnt = "/N99";                         // 4 -> mandatory 19
    in.grc = "/R=232;2321;2322;999;";         // 21
    in.textLen = 23;
    char out[POS_TEXT_BUDGET + 1], dr[16];
    int n = posBuilderAssemble(out, sizeof(out), in, dr, sizeof(dr));
    TEST_ASSERT_EQUAL_STRING("Q", dr);
    TEST_ASSERT_EQUAL_INT(96 - 23, n);        // 23+19+21 + 9+8+8+8 = 96
    TEST_ASSERT_NULL(strstr(out, "/Q="));
    TEST_ASSERT_NOT_NULL(strstr(out, "/O=-55.0"));

    in.textLen = 30;                          // 7 more over: drops O and Q
    n = posBuilderAssemble(out, sizeof(out), in, dr, sizeof(dr));
    TEST_ASSERT_EQUAL_STRING("OQ", dr);
    TEST_ASSERT_TRUE(in.textLen + (size_t)n <= POS_TEXT_BUDGET);
}

static void test_exactly_100_fits_101_drops(void)
{
    float v[12];
    fill(v);
    v[idxOf('H')] = 100.0f;                   // "/H=100.0" = 8
    PosBuilderIn in = base("H", v);
    in.batt = "/B=100";
    in.textLen = POS_TEXT_BUDGET - 6 - 8;     // total exactly 100
    char out[POS_TEXT_BUDGET + 1], dr[16];
    posBuilderAssemble(out, sizeof(out), in, dr, sizeof(dr));
    TEST_ASSERT_EQUAL_STRING("/B=100/H=100.0", out);
    TEST_ASSERT_EQUAL_STRING("", dr);
    in.textLen++;                             // 101
    posBuilderAssemble(out, sizeof(out), in, dr, sizeof(dr));
    TEST_ASSERT_EQUAL_STRING("/B=100", out);
    TEST_ASSERT_EQUAL_STRING("H", dr);
}

static void test_never_drops_mandatory_grc_tele(void)
{
    float v[12];
    fill(v);
    v[idxOf('H')] = 50.0f;
    PosBuilderIn in = base("H", v);
    in.batt = "/B=100";
    in.alt = "/A=000272";
    in.ncnt = "/N3";
    in.grc = "/R=232;";
    in.tele = "/Y=1";
    in.textLen = 200;                          // hopeless: values go, the rest stays
    char out[POS_TEXT_BUDGET + 1], dr[16];
    posBuilderAssemble(out, sizeof(out), in, dr, sizeof(dr));
    TEST_ASSERT_EQUAL_STRING("/B=100/A=000272/N3/R=232;/Y=1", out);
    TEST_ASSERT_EQUAL_STRING("H", dr);
}

static void test_swap(void)
{
    float v[12];
    fill(v);
    v[idxOf('T')] = 20.0f;
    v[idxOf('O')] = 30.0f;
    PosBuilderIn in = base("TO", v);
    char out[POS_TEXT_BUDGET + 1];
    posBuilderAssemble(out, sizeof(out), in, NULL, 0);
    TEST_ASSERT_EQUAL_STRING("/T=20.0/O=30.0", out);
    in.tswap = true;
    posBuilderAssemble(out, sizeof(out), in, NULL, 0);
    TEST_ASSERT_EQUAL_STRING("/O=20.0/T=30.0", out);
}

static void test_digital(void)
{
    float v[12];
    fill(v);
    v[idxOf('H')] = 10.0f;
    PosBuilderIn in = base("DH", v);
    in.digitalBits = "10100000";
    char out[POS_TEXT_BUDGET + 1];
    posBuilderAssemble(out, sizeof(out), in, NULL, 0);
    TEST_ASSERT_EQUAL_STRING("/D=10100000/H=10.0", out);
}

static void test_big_block_not_truncated(void)
{
    // mandatory + grc + tele alone fill 100 bytes: the block is passed whole (no 99-byte cap)
    float v[12];
    fill(v);
    PosBuilderIn in = base("-", v);
    char grc[80];
    memset(grc, 'x', sizeof(grc));
    memcpy(grc, "/R=", 3);
    grc[75] = 0;                               // 75 bytes
    in.batt = "/B=100";                        // 6
    in.alt = "/A=000272";                      // 9
    in.ncnt = "/N3";                           // 3
    in.grc = grc;
    in.tele = "/Y=1";                          // 4 -> 97; add 3 more via text-free block
    char out[POS_TEXT_BUDGET + 1];
    int n = posBuilderAssemble(out, sizeof(out), in, NULL, 0);
    TEST_ASSERT_EQUAL_INT(6 + 9 + 3 + 75 + 4, n);
    memset(grc + 75, 'x', 3);
    grc[78] = 0;
    in.grc = grc;                              // 78 -> 100 bytes
    n = posBuilderAssemble(out, sizeof(out), in, NULL, 0);
    TEST_ASSERT_EQUAL_INT(100, n);
    TEST_ASSERT_EQUAL_STRING("/Y=1", out + 96);
}

static void test_source_pins(void)
{
    std::string s = repo_slurp("src/loop_functions.cpp");
    TEST_ASSERT_TRUE(s.find("#include \"pos_builder.h\"") != std::string::npos);
    TEST_ASSERT_TRUE(s.find("posBuilderAssemble(") != std::string::npos);
    TEST_ASSERT_TRUE(s.find("posTagSet(") != std::string::npos);   // legacy path stays
    TEST_ASSERT_TRUE(s.find("cversion") != std::string::npos);   // classic frame keeps its /V= key
    TEST_ASSERT_TRUE(s.find("csfpegel") == std::string::npos);
    TEST_ASSERT_TRUE(s.find("csftemp") == std::string::npos);
    TEST_ASSERT_TRUE(s.find("csfbatt") == std::string::npos);
    TEST_ASSERT_TRUE(s.find("\"/V=") != std::string::npos);
    TEST_ASSERT_TRUE(s.find("posValsInUse(meshcom_settings.node_posvals)") != std::string::npos);
    TEST_ASSERT_TRUE(s.find("node_posvals[0] != 0") == std::string::npos);   // one "builder in use" rule
    const std::string w = repo_slurp("src/web_functions/web_page_info.cpp");
    TEST_ASSERT_TRUE(w.find("posValsInUse(meshcom_settings.node_posvals)") != std::string::npos);
    TEST_ASSERT_TRUE(w.find("node_posvals[0]") == std::string::npos);
}

// whitespace and // comments removed, so a commented-out line never satisfies a pin
static std::string flat(const std::string &t)
{
    std::string f;
    bool comment = false;
    for(size_t i = 0; i < t.size(); i++)
    {
        const char c = t[i];
        if(c == '\n')
            comment = false;
        else if(!comment && c == '/' && i + 1 < t.size() && t[i + 1] == '/')
            comment = true;
        if(!comment && c != ' ' && c != '\n')
            f += c;
    }
    return f;
}

// the text from "head" up to the first "\n}\n" after it (a top-level function body)
static std::string funcOf(const std::string &src, const char *head)
{
    const size_t a = src.find(head);
    TEST_ASSERT_TRUE_MESSAGE(a != std::string::npos, head);
    const size_t b = src.find("\n}\n", a);
    TEST_ASSERT_TRUE(b != std::string::npos);
    return src.substr(a, b - a);
}

// Every sensor-backed value is gated on its sensor flag in posBuilderVals(): a value whose sensor is off or stale is NAN,
// so the builder frame never sends a stale or never-read number (the legacy chain had the same gates per tag).
// test_inject_sens_*: the real value, unless an INSTRUMENT build was fed one over the console (test_inject_sens.h).
static void test_sensor_gates_pinned(void)
{
    const std::string src = repo_slurp("src/loop_functions.cpp");
    const std::string vals = flat(funcOf(src, "static void posBuilderVals("));
    const char *const pins[] = {
        "case'G':x=(bBME680ON||test_inject_sens_has(TI_GAS)||sensExtAir(SENSQ_GAS,gasres))?gasres:NAN;break;",
        "case'C':x=(bMCU811ON||test_inject_sens_has(TI_CO2)||sensExtAir(SENSQ_CO2,co2))?co2:NAN;break;",
        "case'U':x=test_inject_sens_or(TI_VBUS,bINA226ON?meshcom_settings.node_vbus:NAN);break;",
        "case'I':x=test_inject_sens_or(TI_VCURRENT,bINA226ON?meshcom_settings.node_vcurrent:NAN);break;",
        "#if defined(ENABLE_LTR390)case'S':x=test_inject_sens_or(TI_UV,(bUVON&&ltr390_found&&posUvValid(&wx_uv_state,(uint32_t)millis()))?wx_uv_last:NAN);break;#else",
    };
    for(const char *pin : pins)
        TEST_ASSERT_TRUE_MESSAGE(vals.find(flat(pin)) != std::string::npos, pin);
    // the classic (tag) frame takes an externally supplied value the same way
    const std::string legacy = flat(funcOf(src, "String PositionToAPRS("));
    TEST_ASSERT_TRUE_MESSAGE(legacy.find("if(gasres>0&&(bBME680ON||test_inject_sens_has(TI_GAS)||sensExtAir(SENSQ_GAS,gasres)))") != std::string::npos, "classic /G=");
    TEST_ASSERT_TRUE_MESSAGE(legacy.find("if(co2>0&&(bMCU811ON||test_inject_sens_has(TI_CO2)||sensExtAir(SENSQ_CO2,co2)))") != std::string::npos, "classic /C=");
    // 'D' has no value; its bits are read only with an MCP23017, in the beacon and in the web "values now" list
    const std::string pos = flat(funcOf(src, "String PositionToAPRS("));
    TEST_ASSERT_TRUE_MESSAGE(pos.find("if(bMCP23017)mcp17PortABits(meshcom_settings.node_mcp17in,meshcom_settings.node_mcp17io,cbitsAir);") != std::string::npos,
                             "beacon: digital bits not gated on bMCP23017");
    const std::string now = flat(funcOf(src, "size_t posValuesNow("));
    TEST_ASSERT_TRUE_MESSAGE(now.find("e.present=bMCP23017;if(bMCP23017)") != std::string::npos, "values now: digital not gated on bMCP23017");
}

// /Y=1 is reserved by nobody (only the manual --sendtele sends it, the builder drops values from the end); the "left
// out" record is written by the own frames only, never by the phone position.
static void test_tele_not_reserved_and_record_owner(void)
{
    const std::string src = repo_slurp("src/loop_functions.cpp");
    const std::string bi = flat(funcOf(src, "void posBudgetInputs("));
    TEST_ASSERT_TRUE_MESSAGE(bi.find("if(teleOn!=NULL)*teleOn=false;") != std::string::npos, "posBudgetInputs reserves /Y=1");
    TEST_ASSERT_TRUE_MESSAGE(bi.find("node_parm") == std::string::npos, "posBudgetInputs still reads --parm");
    const std::string app = flat(funcOf(src, "void sendAPPPosition("));
    const size_t on = app.find("posValsNoRecord=true;");
    const size_t call = app.find("PositionToAPRS(");
    const size_t off = app.find("posValsNoRecord=false;");
    TEST_ASSERT_TRUE_MESSAGE(on != std::string::npos && call != std::string::npos && off != std::string::npos && on < call && call < off,
                             "sendAPPPosition does not fence its frame off the left-out record");
    const std::string pos = flat(funcOf(src, "String PositionToAPRS("));
    TEST_ASSERT_TRUE_MESSAGE(pos.find("if(!posValsNoRecord)memcpy(posValsDropped,dropTmp,sizeof(posValsDropped));") != std::string::npos,
                             "the record is not written conditionally");
}

// POS-VKEY-01: /V= derived from the kept values: U or I -> 5, else C -> 2, else G -> 3, else none.
static void vkeyRun(const char *letters, char *out, size_t cap, char *dr, size_t dcap, size_t textLen = 0,
                    const char *grc = "", const char *tele = "")
{
    float v[12];
    fill(v);
    v[idxOf('P')] = 1013.2f;
    v[idxOf('H')] = 45.0f;
    v[idxOf('T')] = 21.5f;
    v[idxOf('G')] = 352.9f;
    v[idxOf('C')] = 412.0f;
    v[idxOf('U')] = 5.0f;
    v[idxOf('I')] = 100.0f;
    PosBuilderIn in = base(letters, v);
    in.textLen = textLen;
    in.grc = grc;
    in.tele = tele;
    posBuilderAssemble(out, cap, in, dr, dcap);
}

static void test_vkey_rule(void)
{
    char out[POS_TEXT_BUDGET + 1], dr[16];
    vkeyRun("UI", out, sizeof(out), dr, sizeof(dr));
    TEST_ASSERT_NOT_NULL(strstr(out, "/V=5"));
    vkeyRun("PHTG", out, sizeof(out), dr, sizeof(dr));
    TEST_ASSERT_NOT_NULL(strstr(out, "/V=3"));
    vkeyRun("PHTC", out, sizeof(out), dr, sizeof(dr));
    TEST_ASSERT_NOT_NULL(strstr(out, "/V=2"));
    vkeyRun("PHT", out, sizeof(out), dr, sizeof(dr));
    TEST_ASSERT_NULL(strstr(out, "/V="));
    vkeyRun("-", out, sizeof(out), dr, sizeof(dr));
    TEST_ASSERT_NULL(strstr(out, "/V="));
    vkeyRun("PHTGCU", out, sizeof(out), dr, sizeof(dr));   // U wins over weather, G and C
    TEST_ASSERT_NOT_NULL(strstr(out, "/V=5"));
    TEST_ASSERT_NULL(strstr(out, "/V=2"));
    TEST_ASSERT_NULL(strstr(out, "/V=3"));
    vkeyRun("GC", out, sizeof(out), dr, sizeof(dr));       // C before G
    TEST_ASSERT_NOT_NULL(strstr(out, "/V=2"));
}

static void test_vkey_position(void)
{
    char out[POS_TEXT_BUDGET + 1], dr[16];
    vkeyRun("PU", out, sizeof(out), dr, sizeof(dr), 0, "/R=232;", "/Y=1");
    const char *r = strstr(out, "/R="), *k = strstr(out, "/V=5"), *y = strstr(out, "/Y=1");
    TEST_ASSERT_NOT_NULL(r);
    TEST_ASSERT_NOT_NULL(k);
    TEST_ASSERT_NOT_NULL(y);
    TEST_ASSERT_TRUE(r < k);
    TEST_ASSERT_TRUE(k < y);
    TEST_ASSERT_EQUAL_STRING("/V=5/Y=1", k);
}

static void test_vkey_budget(void)
{
    char out[POS_TEXT_BUDGET + 1], dr[16];
    vkeyRun("PU", out, sizeof(out), dr, sizeof(dr), 0);
    const size_t body = strlen(out) - POS_VKEY_LEN;   // tags without the key
    // exactly fits with the key
    vkeyRun("PU", out, sizeof(out), dr, sizeof(dr), POS_TEXT_BUDGET - body - POS_VKEY_LEN);
    TEST_ASSERT_EQUAL_STRING("", dr);
    TEST_ASSERT_NOT_NULL(strstr(out, "/V=5"));
    TEST_ASSERT_EQUAL_UINT(body + POS_VKEY_LEN, strlen(out));
    // one byte more: the key counts, U goes, the key goes with it
    vkeyRun("PU", out, sizeof(out), dr, sizeof(dr), POS_TEXT_BUDGET - body - POS_VKEY_LEN + 1);
    TEST_ASSERT_EQUAL_STRING("U", dr);
    TEST_ASSERT_NULL(strstr(out, "/V="));
    TEST_ASSERT_NULL(strstr(out, "/U="));
    TEST_ASSERT_NOT_NULL(strstr(out, "/P="));
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_order_mandatory_first_grc_tele_last);
    RUN_TEST(test_absent_values_skipped);
    RUN_TEST(test_none_and_empty_letters);
    RUN_TEST(test_drops_from_the_end);
    RUN_TEST(test_exactly_100_fits_101_drops);
    RUN_TEST(test_never_drops_mandatory_grc_tele);
    RUN_TEST(test_swap);
    RUN_TEST(test_digital);
    RUN_TEST(test_big_block_not_truncated);
    RUN_TEST(test_source_pins);
    RUN_TEST(test_sensor_gates_pinned);
    RUN_TEST(test_tele_not_reserved_and_record_owner);
    RUN_TEST(test_vkey_rule);
    RUN_TEST(test_vkey_position);
    RUN_TEST(test_vkey_budget);
    return UNITY_END();
}
