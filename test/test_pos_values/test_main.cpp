// POSFRAME-BUILDER wave 1: src/pos_values.h (value table, keyword list, byte budget).
#include <unity.h>
#include <string>
#include <math.h>
#include <set>
#include "pos_values.h"
#include "pos_tag_assemble.h"
#include "pos_temp_slots.h"
#ifndef NBR_MAX_ROWS
#define NBR_MAX_ROWS 5   // nbr_matrix.h wants it from the env; only NBR_NCNT_AIR_MAX is used here
#endif
#include "nbr_matrix.h"
#include "support/repo_file.h"

// POS_MAND_N_LONGEST ("/N99") assumes the on-air neighbour count is capped to two digits. Lives here, not in
// pos_values.h: nbr_matrix.h needs the env's NBR_MAX_ROWS (and configuration_default.h).
static_assert(NBR_NCNT_AIR_MAX <= 99, "POS_MAND_N_LONGEST assumes /N with at most two digits");

void setUp(void) {}
void tearDown(void) {}

static void test_longest_per_value(void)
{
    struct { char l; float v; const char *tag; } c[] = {
        {'P', 5000, "/P=1100.0"}, {'H', 500, "/H=100.0"}, {'T', -500, "/T=-55.0"}, {'O', -500, "/O=-55.0"},
        {'F', 99999, "/F=9999"},  {'Q', 5000, "/Q=1100.0"}, {'G', 99999, "/G=9999.9"}, {'C', 99999, "/C=8192"},
        {'U', 99, "/U=36.00"},    {'I', -99999, "/I=-3200.0"}, {'S', 99, "/S=15.0"},
    };
    char b[32];
    for(auto &e : c)
    {
        int n = posValTag(b, sizeof b, e.l, e.v, false);
        TEST_ASSERT_EQUAL_STRING(e.tag, b);
        TEST_ASSERT_EQUAL_INT((int)strlen(e.tag), n);
        TEST_ASSERT_EQUAL_UINT8((uint8_t)n, posValueByLetter(e.l)->longest);
    }
    TEST_ASSERT_EQUAL_UINT8(11, posValueByLetter('D')->longest);
    TEST_ASSERT_EQUAL_UINT8(7, posValueByLetter('F')->longest);
    TEST_ASSERT_EQUAL_size_t(12, posValueCount());
    // a negative baro altitude is no reading (qfe > 0 gate), so the table's -500 end never reaches the air
    TEST_ASSERT_EQUAL_INT(0, posValTag(b, sizeof b, 'F', -9999, false));
}

static void test_clamp_both_ends(void)
{
    TEST_ASSERT_EQUAL_FLOAT(300.0f, posValClamp('P', 10));
    TEST_ASSERT_EQUAL_FLOAT(1100.0f, posValClamp('P', 2000));
    TEST_ASSERT_EQUAL_FLOAT(-55.0f, posValClamp('T', -80));
    TEST_ASSERT_EQUAL_FLOAT(125.0f, posValClamp('O', 200));
    TEST_ASSERT_EQUAL_FLOAT(0.0f, posValClamp('H', -1));
    TEST_ASSERT_EQUAL_FLOAT(15.0f, posValClamp('S', 20));
    TEST_ASSERT_EQUAL_FLOAT(21.5f, posValClamp('T', 21.5f));
    char b[32];
    posValTag(b, sizeof b, 'T', 21.54f, false);
    TEST_ASSERT_EQUAL_STRING("/T=21.5", b);
    posValTag(b, sizeof b, 'U', 4.2f, false);
    TEST_ASSERT_EQUAL_STRING("/U=4.20", b);
    posValTag(b, sizeof b, 'C', 412.4f, false);
    TEST_ASSERT_EQUAL_STRING("/C=412", b);
}

static void test_nan_unknown_digital_empty(void)
{
    char b[32] = "x";
    TEST_ASSERT_EQUAL_INT(0, posValTag(b, sizeof b, 'T', NAN, false));
    TEST_ASSERT_EQUAL_STRING("", b);
    strcpy(b, "x");
    TEST_ASSERT_EQUAL_INT(0, posValTag(b, sizeof b, 'Z', 1.0f, false));
    TEST_ASSERT_EQUAL_STRING("", b);
    strcpy(b, "x");
    TEST_ASSERT_EQUAL_INT(0, posValTag(b, sizeof b, 'D', 1.0f, false));
    TEST_ASSERT_EQUAL_STRING("", b);
    TEST_ASSERT_EQUAL_INT(0, posValTag(b, 4, 'P', 1000.0f, false));   // does not fit: never cut
    TEST_ASSERT_EQUAL_STRING("", b);
}

static void test_tswap(void)
{
    char b[32];
    posValTag(b, sizeof b, 'T', 20.0f, true);
    TEST_ASSERT_EQUAL_STRING("/O=20.0", b);
    posValTag(b, sizeof b, 'O', 20.0f, true);
    TEST_ASSERT_EQUAL_STRING("/T=20.0", b);
    posValTag(b, sizeof b, 'T', 20.0f, false);
    TEST_ASSERT_EQUAL_STRING("/T=20.0", b);
    posValTag(b, sizeof b, 'P', 1000.0f, true);
    TEST_ASSERT_EQUAL_STRING("/P=1000.0", b);
}

static void test_digital(void)
{
    char b[32];
    TEST_ASSERT_EQUAL_INT(11, posValTagDigital(b, sizeof b, "10100101"));
    TEST_ASSERT_EQUAL_STRING("/D=10100101", b);
    TEST_ASSERT_EQUAL_INT(0, posValTagDigital(b, sizeof b, "101"));
    TEST_ASSERT_EQUAL_STRING("", b);
    TEST_ASSERT_EQUAL_INT(0, posValTagDigital(b, 5, "10100101"));
}

static void test_parse_all_keywords(void)
{
    char l[16], e[64];
    const char *all = "press,hum,temp,onewire,baroalt,qnh,gasres,co2,vbus,vcurrent,uvindex,digital";
    TEST_ASSERT_TRUE(posValsParse(all, l, sizeof l, e, sizeof e));
    TEST_ASSERT_EQUAL_STRING("PHTOFQGCUISD", l);
    char kw[200];
    posValsToKw(l, kw, sizeof kw);
    TEST_ASSERT_EQUAL_STRING(all, kw);
    for(size_t i = 0; i < posValueCount(); i++)
    {
        const PosValueDef *d = posValueAt(i);
        TEST_ASSERT_TRUE(posValsParse(d->kw, l, sizeof l, e, sizeof e));
        TEST_ASSERT_EQUAL_CHAR(d->letter, l[0]);
        TEST_ASSERT_EQUAL_CHAR(0, l[1]);
        TEST_ASSERT_TRUE(posValueByKw(d->kw, strlen(d->kw)) == d);
    }
}

static void test_parse_special_and_errors(void)
{
    char l[16], e[64];
    TEST_ASSERT_TRUE(posValsParse("none", l, sizeof l, e, sizeof e));
    TEST_ASSERT_EQUAL_STRING("-", l);
    TEST_ASSERT_TRUE(posValsParse("off", l, sizeof l, e, sizeof e));
    TEST_ASSERT_EQUAL_STRING("", l);
    TEST_ASSERT_TRUE(posValsParse("  hum , press ,temp ", l, sizeof l, e, sizeof e));
    TEST_ASSERT_EQUAL_STRING("HPT", l);
    TEST_ASSERT_FALSE(posValsParse("press,foo", l, sizeof l, e, sizeof e));
    TEST_ASSERT_EQUAL_STRING("unknown value 'foo'", e);
    TEST_ASSERT_FALSE(posValsParse("hum,press,hum", l, sizeof l, e, sizeof e));
    TEST_ASSERT_EQUAL_STRING("duplicate value 'hum'", e);
    TEST_ASSERT_FALSE(posValsParse("none,hum", l, sizeof l, e, sizeof e));
    TEST_ASSERT_FALSE(posValsParse("hum,", l, sizeof l, e, sizeof e));
    TEST_ASSERT_FALSE(posValsParse("", l, sizeof l, e, sizeof e));
    char small[4];
    TEST_ASSERT_FALSE(posValsParse("press,hum,temp,qnh", small, sizeof small, e, sizeof e));
}

static void test_tokw_and_valid(void)
{
    char k[64];
    posValsToKw("", k, sizeof k);
    TEST_ASSERT_EQUAL_STRING("off", k);
    posValsToKw("-", k, sizeof k);
    TEST_ASSERT_EQUAL_STRING("none", k);
    posValsToKw("PxH", k, sizeof k);
    TEST_ASSERT_EQUAL_STRING("press,hum", k);
    TEST_ASSERT_TRUE(posValsLettersValid(""));
    TEST_ASSERT_TRUE(posValsLettersValid("-"));
    TEST_ASSERT_TRUE(posValsLettersValid("PHT"));
    TEST_ASSERT_FALSE(posValsLettersValid("PHP"));
    TEST_ASSERT_FALSE(posValsLettersValid("P-"));
    TEST_ASSERT_FALSE(posValsLettersValid("PZ"));
    TEST_ASSERT_FALSE(posValsLettersValid("p"));
    TEST_ASSERT_FALSE(posValsLettersValid(NULL));
}

static void test_budget(void)
{
    TEST_ASSERT_EQUAL_INT(100, POS_TEXT_BUDGET);
    PosBudget a = posBudgetCheck("PHTOQ", 16, 7, 21, false, NULL);
    TEST_ASSERT_EQUAL_INT(105, a.maxTotal);
    TEST_ASSERT_EQUAL_INT(5, a.over);
    TEST_ASSERT_EQUAL_INT(4, a.firstOverIdx);
    char r[128];
    posBudgetReason(r, sizeof r, a);
    TEST_ASSERT_EQUAL_STRING("over budget by 5 bytes: comment, name and tags need up to 105 of 100 bytes", r);

    PosBudget b = posBudgetCheck("PHTO", 16, 7, 21, false, NULL);
    TEST_ASSERT_EQUAL_INT(96, b.maxTotal);
    TEST_ASSERT_EQUAL_INT(-4, b.over);
    TEST_ASSERT_EQUAL_INT(-1, b.firstOverIdx);
    TEST_ASSERT_EQUAL_UINT(0, posBudgetReason(r, sizeof r, b));
    TEST_ASSERT_EQUAL_STRING("", r);

    PosBudget c = posBudgetCheck("-", 25, 20, 39, false, NULL);
    TEST_ASSERT_EQUAL_INT(3, c.over);
    TEST_ASSERT_EQUAL_INT(-2, c.firstOverIdx);

    PosBudget d = posBudgetCheck("PHTO", 16, 7, 21, true, NULL);
    TEST_ASSERT_EQUAL_INT(100, d.maxTotal);
    TEST_ASSERT_EQUAL_INT(0, d.over);

    int nl[2] = {7, 6};
    PosBudget n = posBudgetCheck("PH", 0, 0, 0, false, nl);
    TEST_ASSERT_EQUAL_INT(19 + 13, n.now);
    TEST_ASSERT_EQUAL_INT(19 + 17, n.maxTotal);
}

// POS-VKEY-01: the /V= key (POS_VKEY_LEN) is counted once for a list with U, I, G or C, never for PHT.
static void test_budget_version_key(void)
{
    TEST_ASSERT_EQUAL_INT(4, POS_VKEY_LEN);
    const PosBudget pht = posBudgetCheck("PHT", 0, 0, 0, false, NULL);
    TEST_ASSERT_EQUAL_INT(19 + 9 + 8 + 8, pht.maxTotal);
    const char *with[] = {"U", "I", "G", "C"};
    const int longest[] = {8, 10, 9, 7};
    for(int i = 0; i < 4; i++)
    {
        const PosBudget b = posBudgetCheck(with[i], 0, 0, 0, false, NULL);
        TEST_ASSERT_EQUAL_INT(19 + longest[i] + POS_VKEY_LEN, b.maxTotal);
        TEST_ASSERT_EQUAL_INT(b.maxTotal, b.now);
    }
    // once, however many of them
    TEST_ASSERT_EQUAL_INT(19 + 8 + 10 + 9 + 7 + POS_VKEY_LEN, posBudgetCheck("UIGC", 0, 0, 0, false, NULL).maxTotal);
    // a key-free letter in front does not move the key's slot, the key arrives with the first U/I/G/C
    const int nl[2] = {7, 6};
    const PosBudget n = posBudgetCheck("PU", 0, 0, 0, false, nl);
    TEST_ASSERT_EQUAL_INT(19 + 7 + 6 + POS_VKEY_LEN, n.now);
    // firstOverIdx: 19 + 9 (P) + 8 (U) + 4 (key) = 40; base 60 text puts U exactly at 100, one more byte tips it
    TEST_ASSERT_EQUAL_INT(-1, posBudgetCheck("PU", 60, 0, 0, false, NULL).firstOverIdx);
    TEST_ASSERT_EQUAL_INT(1, posBudgetCheck("PU", 61, 0, 0, false, NULL).firstOverIdx);
    // without the key letter the same text fits
    TEST_ASSERT_EQUAL_INT(-1, posBudgetCheck("PT", 61, 0, 0, false, NULL).firstOverIdx);
    // key first: it is the U's cost, so a list of only G over the line points at G (idx 0)
    TEST_ASSERT_EQUAL_INT(0, posBudgetCheck("GP", 69, 0, 0, false, NULL).firstOverIdx);
}

static void test_presence_gate(void)
{
    const float nz = -0.0f;
    const char gt0[] = "PHFQGC";
    const char num[] = "TOUIS";
    char b[32];
    for(const char *p = gt0; *p; p++)
    {
        TEST_ASSERT_FALSE_MESSAGE(posValPresent(*p, 0.0f), p);
        TEST_ASSERT_FALSE_MESSAGE(posValPresent(*p, nz), p);
        TEST_ASSERT_FALSE_MESSAGE(posValPresent(*p, NAN), p);
        TEST_ASSERT_FALSE_MESSAGE(posValPresent(*p, -5.0f), p);
        TEST_ASSERT_TRUE_MESSAGE(posValPresent(*p, 5.0f), p);
        strcpy(b, "x");
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, posValTag(b, sizeof b, *p, 0.0f, false), p);
        TEST_ASSERT_EQUAL_STRING_MESSAGE("", b, p);
        strcpy(b, "x");
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, posValTag(b, sizeof b, *p, nz, false), p);
        TEST_ASSERT_EQUAL_STRING_MESSAGE("", b, p);
        strcpy(b, "x");
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, posValTag(b, sizeof b, *p, NAN, false), p);
        TEST_ASSERT_EQUAL_STRING_MESSAGE("", b, p);
        TEST_ASSERT_TRUE_MESSAGE(posValTag(b, sizeof b, *p, 5.0f, false) > 0, p);
    }
    for(const char *p = num; *p; p++)
    {
        TEST_ASSERT_TRUE_MESSAGE(posValPresent(*p, 0.0f), p);
        TEST_ASSERT_TRUE_MESSAGE(posValPresent(*p, nz), p);
        TEST_ASSERT_FALSE_MESSAGE(posValPresent(*p, NAN), p);
        TEST_ASSERT_TRUE_MESSAGE(posValPresent(*p, 5.0f), p);
        TEST_ASSERT_TRUE_MESSAGE(posValTag(b, sizeof b, *p, 0.0f, false) > 0, p);
        TEST_ASSERT_TRUE_MESSAGE(posValTag(b, sizeof b, *p, nz, false) > 0, p);
        strcpy(b, "x");
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, posValTag(b, sizeof b, *p, NAN, false), p);
        TEST_ASSERT_EQUAL_STRING_MESSAGE("", b, p);
    }
    TEST_ASSERT_TRUE(posValPresent('D', 0.0f));
    TEST_ASSERT_TRUE(posValPresent('D', NAN));
    TEST_ASSERT_FALSE(posValPresent('Z', 5.0f));

    // 0.0 C and -0.0 C are readings and print exactly like posTagTemp (which never clamps or normalises)
    char ref[32];
    posValTag(b, sizeof b, 'T', 0.0f, false);
    TEST_ASSERT_EQUAL_STRING("/T=0.0", b);
    posValTag(b, sizeof b, 'T', nz, false);
    posTagTemp(ref, sizeof ref, 'T', nz);
    TEST_ASSERT_EQUAL_STRING("/T=-0.0", ref);
    TEST_ASSERT_EQUAL_STRING(ref, b);
    posValTag(b, sizeof b, 'O', nz, false);
    posTagTemp(ref, sizeof ref, 'O', nz);
    TEST_ASSERT_EQUAL_STRING(ref, b);
    // the old behaviour this gate removes: press 0 as "/P=300.0", baro altitude 0 as "/F=0", co2 -0.0 as "/C=-0"
    TEST_ASSERT_EQUAL_INT(0, posValTag(b, sizeof b, 'P', 0.0f, false));
    TEST_ASSERT_EQUAL_INT(0, posValTag(b, sizeof b, 'F', 0.0f, false));
    TEST_ASSERT_EQUAL_INT(0, posValTag(b, sizeof b, 'C', nz, false));
    TEST_ASSERT_EQUAL_INT(0, posValTag(b, sizeof b, 'H', nz, false));
}

// 'T' = main reading, 'O' = second sensor; posValTag swaps the on-air letter like posTempSlots + posTagTemp.
static void test_temp_contract_matches_slots(void)
{
    const float main_t = 21.55f, second_t = -17.8f;
    for(int sw = 0; sw < 2; sw++)
    {
        const bool swap = sw != 0;
        float tslot, oslot;
        posTempSlots(swap, main_t, second_t, &tslot, &oslot);
        char rt[32], ro[32], bt[32], bo[32];
        posTagTemp(rt, sizeof rt, 'T', tslot);
        posTagTemp(ro, sizeof ro, 'O', oslot);
        posValTag(bt, sizeof bt, 'T', main_t, swap);
        posValTag(bo, sizeof bo, 'O', second_t, swap);
        std::set<std::string> want = {rt, ro};
        std::set<std::string> got = {bt, bo};
        TEST_ASSERT_TRUE_MESSAGE(want == got, swap ? "swap on" : "swap off");
        TEST_ASSERT_EQUAL_size_t(2, got.size());
    }
}

static void test_grid_against_todays_helpers(void)
{
    const float grid[] = {21.55f, 0.05f, 99.95f, 1099.96f, 4.8f, -17.8f};
    PosUvState st;
    posUvSampled(&st, 1000);
    for(float v : grid)
    {
        char got[32], ref[32];
        for(const char *p = "PHTOFQGCUISD"; *p; p++)
        {
            const char l = *p;
            if(l == 'D')
                continue;
            ref[0] = 0;
            if(posValPresent(l, v))
            {
                const double c = (double)posValClamp(l, v);   // range only; the formats below are the real ones
                switch(l)
                {
                    case 'T': case 'O': posTagTemp(ref, sizeof ref, l, (float)c); break;
                    case 'S': posUvTag(ref, sizeof ref, &st, 1000, v); break;
                    case 'F': snprintf(ref, sizeof ref, "/F=%i", (int)lroundf((float)c)); break;
                    case 'C': snprintf(ref, sizeof ref, "/C=%.0f", c); break;
                    case 'U': snprintf(ref, sizeof ref, "/U=%.2f", c); break;
                    case 'I': snprintf(ref, sizeof ref, "/I=%.1f", c); break;
                    default:  snprintf(ref, sizeof ref, "/%c=%.1f", l, c); break;
                }
            }
            posValTag(got, sizeof got, l, v, false);
            char msg[48];
            snprintf(msg, sizeof msg, "%c %g", l, (double)v);
            TEST_ASSERT_EQUAL_STRING_MESSAGE(ref, got, msg);
        }
    }
    // the exact formats of the loop_functions.cpp tags, unclamped values inside their range
    char b[32], r[32];
    posValTag(b, sizeof b, 'P', 1013.25f, false);
    snprintf(r, sizeof r, "/P=%.1f", 1013.25);
    TEST_ASSERT_EQUAL_STRING(r, b);
    posValTag(b, sizeof b, 'U', 4.8f, false);
    snprintf(r, sizeof r, "/U=%.2f", (double)4.8f);
    TEST_ASSERT_EQUAL_STRING(r, b);
    posValTag(b, sizeof b, 'I', -17.8f, false);
    snprintf(r, sizeof r, "/I=%.1f", (double)-17.8f);
    TEST_ASSERT_EQUAL_STRING(r, b);
}

static void test_mandatory_widths_against_real_helpers(void)
{
    char a1[32], a2[32], a3[32], b[32], n[32];
    posTagBaseAlt(a1, sizeof a1, 40000, true);
    posTagBaseAlt(a2, sizeof a2, -1000, true);
    posTagBaseAlt(a3, sizeof a3, 40000, false);
    posTagBaseBatt(b, sizeof b, true, 100);
    posTagBaseNcnt(n, sizeof n, 500, NBR_NCNT_AIR_MAX);
    TEST_ASSERT_LESS_OR_EQUAL_size_t(POS_MAND_A_LONGEST, strlen(a1));
    TEST_ASSERT_LESS_OR_EQUAL_size_t(POS_MAND_A_LONGEST, strlen(a2));
    TEST_ASSERT_LESS_OR_EQUAL_size_t(POS_MAND_A_LONGEST, strlen(a3));
    size_t amax = strlen(a1);
    if(strlen(a2) > amax) amax = strlen(a2);
    if(strlen(a3) > amax) amax = strlen(a3);
    TEST_ASSERT_EQUAL_size_t(POS_MAND_A_LONGEST, amax);
    TEST_ASSERT_LESS_OR_EQUAL_size_t(POS_MAND_B_LONGEST, strlen(b));
    TEST_ASSERT_EQUAL_size_t(POS_MAND_B_LONGEST, strlen(b));
    TEST_ASSERT_LESS_OR_EQUAL_size_t(POS_MAND_N_LONGEST, strlen(n));
    TEST_ASSERT_EQUAL_size_t(POS_MAND_N_LONGEST, strlen(n));
}

static void test_letters_valid_bounded_scan(void)
{
    char f[16];
    memset(f, 'P', sizeof f);                       // 16 bytes, no NUL anywhere
    TEST_ASSERT_FALSE(posValsLettersValid(f));
    memcpy(f, "PHTOFQGCUISD", 12);
    memset(f + 12, 'P', 4);                         // valid letters up front, then no terminator
    TEST_ASSERT_FALSE(posValsLettersValid(f));
    memset(f, 0, sizeof f);
    memcpy(f, "PHTOFQGCUISD", 12);                  // the full 12-value list fits and is valid
    TEST_ASSERT_TRUE(posValsLettersValid(f));
}

static void test_kw_buffer_bound(void)
{
    char l[16], e[64], kw[POS_VALS_KW_MAX];
    const char *all = "press,hum,temp,onewire,baroalt,qnh,gasres,co2,vbus,vcurrent,uvindex,digital";
    TEST_ASSERT_TRUE(posValsParse(all, l, sizeof l, e, sizeof e));
    size_t n = posValsToKw(l, kw, sizeof kw);
    TEST_ASSERT_EQUAL_STRING(all, kw);
    TEST_ASSERT_EQUAL_size_t(strlen(all), n);
    TEST_ASSERT_LESS_THAN_size_t(POS_VALS_KW_MAX, strlen(all) + 1);
    // exactly fitting works, one byte short gives "" and 0 (no silent cut)
    char tight[128];
    TEST_ASSERT_EQUAL_size_t(strlen(all), posValsToKw(l, tight, strlen(all) + 1));
    strcpy(kw, "x");
    TEST_ASSERT_EQUAL_size_t(0, posValsToKw(l, kw, strlen(all)));
    TEST_ASSERT_EQUAL_STRING("", kw);
    strcpy(kw, "x");
    TEST_ASSERT_EQUAL_size_t(0, posValsToKw("PH", kw, 5));
    TEST_ASSERT_EQUAL_STRING("", kw);
}

static void test_in_use_rule(void)
{
    TEST_ASSERT_FALSE(posValsInUse(NULL));
    TEST_ASSERT_FALSE(posValsInUse(""));            // classic frame
    TEST_ASSERT_TRUE(posValsInUse("-"));            // builder, mandatory parts only
    TEST_ASSERT_TRUE(posValsInUse("PH"));
    TEST_ASSERT_FALSE(posValsInUse("PP"));          // corrupt: duplicate
    TEST_ASSERT_FALSE(posValsInUse("P-"));          // corrupt: '-' not alone
    TEST_ASSERT_FALSE(posValsInUse("Z"));           // corrupt: unknown letter
    char f[16];
    memset(f, 'P', sizeof f);                       // no terminator
    TEST_ASSERT_FALSE(posValsInUse(f));
}

static void test_edit_alias_list(void)
{
    char o[16];
    TEST_ASSERT_TRUE(posValsEdit("PH", "UI", true, o, sizeof o));
    TEST_ASSERT_EQUAL_STRING("PHUI", o);            // appended in the given order
    TEST_ASSERT_TRUE(posValsEdit("PHUI", "UI", true, o, sizeof o));
    TEST_ASSERT_EQUAL_STRING("PHUI", o);            // already there: unchanged
    TEST_ASSERT_TRUE(posValsEdit("PU", "UI", true, o, sizeof o));
    TEST_ASSERT_EQUAL_STRING("PUI", o);             // only the missing letter is appended
    TEST_ASSERT_TRUE(posValsEdit("PHUI", "UI", false, o, sizeof o));
    TEST_ASSERT_EQUAL_STRING("PH", o);
    TEST_ASSERT_TRUE(posValsEdit("UI", "UI", false, o, sizeof o));
    TEST_ASSERT_EQUAL_STRING("-", o);               // empty result is "-"
    TEST_ASSERT_TRUE(posValsEdit("PH", "S", false, o, sizeof o));
    TEST_ASSERT_EQUAL_STRING("PH", o);              // off for an absent letter: unchanged
    TEST_ASSERT_TRUE(posValsEdit("-", "S", true, o, sizeof o));
    TEST_ASSERT_EQUAL_STRING("S", o);               // "-" makes room
    TEST_ASSERT_TRUE(posValsEdit("-", "S", false, o, sizeof o));
    TEST_ASSERT_EQUAL_STRING("-", o);
    TEST_ASSERT_TRUE(posValsEdit("", "S", true, o, sizeof o));
    TEST_ASSERT_EQUAL_STRING("S", o);
    TEST_ASSERT_TRUE(posValsEdit("PHTO", "SI", false, o, sizeof o));
    TEST_ASSERT_EQUAL_STRING("PHTO", o);
    // all twelve fit the 16-byte field
    TEST_ASSERT_TRUE(posValsEdit("PHTOFQGCUIS", "D", true, o, sizeof o));
    TEST_ASSERT_EQUAL_STRING("PHTOFQGCUISD", o);
    // unusable buffers and a result that does not fit: false, never a cut list
    TEST_ASSERT_FALSE(posValsEdit("PH", "S", true, NULL, 16));
    TEST_ASSERT_FALSE(posValsEdit("PH", "S", true, o, 1));
    TEST_ASSERT_FALSE(posValsEdit("PH", "UI", true, o, 4));   // PHUI needs 5 bytes
    TEST_ASSERT_EQUAL_STRING("", o);
    TEST_ASSERT_TRUE(posValsEdit("PH", "U", true, o, 4));     // PHU fits exactly
    TEST_ASSERT_EQUAL_STRING("PHU", o);
}

static void test_source_pins(void)
{
    std::string s = repo_slurp("src/meshcom_settings.h");
    TEST_ASSERT_TRUE(s.find("A(char, node_posvals, [16], {0})") != std::string::npos);
    std::string j = repo_slurp("src/config_json.h");
    TEST_ASSERT_TRUE(j.find("X(\"node_posvals\"") != std::string::npos);
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_longest_per_value);
    RUN_TEST(test_clamp_both_ends);
    RUN_TEST(test_nan_unknown_digital_empty);
    RUN_TEST(test_tswap);
    RUN_TEST(test_digital);
    RUN_TEST(test_parse_all_keywords);
    RUN_TEST(test_parse_special_and_errors);
    RUN_TEST(test_tokw_and_valid);
    RUN_TEST(test_budget);
    RUN_TEST(test_budget_version_key);
    RUN_TEST(test_presence_gate);
    RUN_TEST(test_temp_contract_matches_slots);
    RUN_TEST(test_grid_against_todays_helpers);
    RUN_TEST(test_mandatory_widths_against_real_helpers);
    RUN_TEST(test_letters_valid_bounded_scan);
    RUN_TEST(test_kw_buffer_bound);
    RUN_TEST(test_in_use_rule);
    RUN_TEST(test_edit_alias_list);
    RUN_TEST(test_source_pins);
    return UNITY_END();
}
