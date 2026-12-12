// POS-NAN-01 / POS-PARM-01: the tag block of the position frame (src/pos_tag_assemble.h, src/pos_ina226_tx.h)
// and the pins that PositionToAPRS() (src/loop_functions.cpp) really uses them.
#include <unity.h>
#include <math.h>
#include <stdio.h>
#include <string>
#include "pos_tag_assemble.h"
#include "pos_ina226_tx.h"
#include "../support/repo_file.h"

void setUp() {}
void tearDown() {}

static std::string assemble(const char *const *tags, int n)
{
    char out[100];
    posTagsAssemble(out, sizeof(out), tags, n);
    return out;
}

void test_nan_temp_drops_only_its_tag()
{
    char cbatt[16] = "/B=087", ctemp[16], chum[16] = "/H=45.0";
    snprintf(ctemp, sizeof(ctemp), "/T=%.1f", (double)NAN);
    TEST_ASSERT_TRUE(posTagIsNan(ctemp));
    posTagClearNan(ctemp);
    const char *tags[] = {cbatt, chum, ctemp};
    TEST_ASSERT_EQUAL_STRING("/B=087/H=45.0", assemble(tags, 3).c_str());
}

void test_valid_tag_untouched()
{
    char t[16] = "/T=-3.5";
    posTagClearNan(t);
    TEST_ASSERT_EQUAL_STRING("/T=-3.5", t);
}

void test_overflow_skips_whole_tag_never_cuts()
{
    char out[20];
    const char *tags[] = {"/B=087", "/A=00123", "/P=1013.2", "/N5"};   // 6 + 8 = 14; /P= needs 9 more -> skipped; /N5 fits
    const size_t n = posTagsAssemble(out, sizeof(out), tags, 4);
    TEST_ASSERT_EQUAL_STRING("/B=087/A=00123/N5", out);
    TEST_ASSERT_EQUAL_UINT(strlen(out), n);
}

void test_exact_fit_and_one_over()
{
    char out[10];
    const char *fit[] = {"/B=087", "/N5"};     // 9 chars + NUL = 10
    posTagsAssemble(out, sizeof(out), fit, 2);
    TEST_ASSERT_EQUAL_STRING("/B=087/N5", out);
    const char *over[] = {"/B=087", "/N55"};   // 10 chars: does not fit
    posTagsAssemble(out, sizeof(out), over, 2);
    TEST_ASSERT_EQUAL_STRING("/B=087", out);
}

void test_posparmk_keeps_base_tags_with_parm()
{
    TEST_ASSERT_EQUAL_INT(POS_TAGS_NONE, posTagSet(true, false, true));
    TEST_ASSERT_EQUAL_INT(POS_TAGS_NONE, posTagSet(true, true, true, false));
    TEST_ASSERT_EQUAL_INT(POS_TAGS_BASE, posTagSet(true, false, true, true));
    TEST_ASSERT_EQUAL_INT(POS_TAGS_BASE, posTagSet(true, true, true, true));
    // PARM not set: the switch changes nothing
    TEST_ASSERT_EQUAL_INT(POS_TAGS_WEATHER, posTagSet(false, false, true, true));
    TEST_ASSERT_EQUAL_INT(POS_TAGS_INA226, posTagSet(false, true, true, true));

    char b[16], a[16], n[16];
    posTagBaseBatt(b, sizeof(b), true, 87);
    posTagBaseAlt(a, sizeof(a), 123, false);
    posTagBaseNcnt(n, sizeof(n), 7, 99);
    const char *tags[] = {b, a, n};
    TEST_ASSERT_EQUAL_STRING("/B=087/A=00123/N7", assemble(tags, 3).c_str());
}

void test_base_tag_edges()
{
    char b[16], a[16], n[16];
    posTagBaseBatt(b, sizeof(b), true, 0);
    TEST_ASSERT_EQUAL_STRING("/B=000", b);
    posTagBaseBatt(b, sizeof(b), false, 50);
    TEST_ASSERT_EQUAL_STRING("", b);
    posTagBaseAlt(a, sizeof(a), 405, true);
    TEST_ASSERT_EQUAL_STRING("/A=000405", a);
    posTagBaseAlt(a, sizeof(a), 0, false);
    TEST_ASSERT_EQUAL_STRING("", a);
    posTagBaseNcnt(n, sizeof(n), 500, 20);
    TEST_ASSERT_EQUAL_STRING("/N20", n);
    posTagBaseNcnt(n, sizeof(n), 0, 20);
    TEST_ASSERT_EQUAL_STRING("", n);
}

// ---- source pins: PositionToAPRS() uses the helpers ----
static std::string tagBlock()
{
    const std::string src = repo_slurp("src/loop_functions.cpp");
    const size_t a = src.find("String PositionToAPRS(");
    TEST_ASSERT_TRUE(a != std::string::npos);
    const size_t b = src.find("Tags + Kommentar + Name sind auf POS_TEXT_BUDGET", a);
    TEST_ASSERT_TRUE(b != std::string::npos);
    return src.substr(a, b - a);
}

void test_pin_no_return_empty_on_nan()
{
    // Every NaN-checked tag clears only itself (advisor S1: all eight weather tags plus the INA226 pair)
    const std::string blk = tagBlock();
    TEST_ASSERT_TRUE_MESSAGE(blk.find("posTagIsNan(") == std::string::npos, "a NaN tag still checked the old way");
    static const char *const cleared[] = {"cpress", "chum", "ctemp", "ctemp2", "cqfe", "cqnh", "cgasres", "cco2", "cinaU", "cinaI"};
    for (const char *t : cleared) {
        const std::string pin = std::string("posTagClearNan(") + t + ")";
        TEST_ASSERT_TRUE_MESSAGE(blk.find(pin) != std::string::npos, pin.c_str());
    }
    TEST_ASSERT_TRUE_MESSAGE(repo_slurp("src/loop_functions.cpp").find("temp = test_inject_temp(temp);") != std::string::npos,
                             "NaN bench hook not inside PositionToAPRS (beacon and preview)");
}

void test_pin_tag_list_order()
{
    // Byte identity with the old strncat chain: same 21 tags, same order
    std::string blk = tagBlock();
    std::string flat;
    for (char c : blk) if (c != ' ' && c != '\n') flat += c;
    TEST_ASSERT_TRUE_MESSAGE(flat.find("posTagList[]={cbatt,calt,cncnt,cpress,chum,ctemp,ctemp2,cqfe,cqnh,cgasres,cco2,"
                                       "cgrc,csfpegel,csfpegel2,csftemp,csfbatt,cversion,cinaU,cinaI,cdigital,ctele};") != std::string::npos,
                             "tag list changed");
}

void test_assemble_equals_concat_when_it_fits()
{
    // Advisor S2: for every tag set of at most 99 bytes the result equals plain concatenation
    unsigned seed = 12345u;
    for (int round = 0; round < 2000; round++) {
        char store[8][24];
        const char *tags[8];
        std::string want;
        for (int i = 0; i < 8; i++) {
            seed = seed * 1103515245u + 12345u;
            int len = (int)((seed >> 16) % 14);   // 0..13 chars
            if (want.size() + (size_t)len > 99) len = 0;
            for (int k = 0; k < len; k++) store[i][k] = (char)('A' + (k + i) % 26);
            store[i][len] = 0;
            tags[i] = store[i];
            want += store[i];
        }
        char dst[100];
        const size_t got = posTagsAssemble(dst, sizeof(dst), tags, 8);
        TEST_ASSERT_EQUAL_size_t(want.size(), got);
        TEST_ASSERT_EQUAL_STRING(want.c_str(), dst);
    }
}

void test_pin_assembly_uses_helper_not_strncat()
{
    const std::string blk = tagBlock();
    TEST_ASSERT_TRUE_MESSAGE(blk.find("posTagClearNan(ctemp)") != std::string::npos, "NaN temp does not clear its own tag");
    TEST_ASSERT_TRUE_MESSAGE(blk.find("posTagsAssemble(") != std::string::npos, "no posTagsAssemble call");
    TEST_ASSERT_TRUE_MESSAGE(blk.find("strncat(strconcat") == std::string::npos, "strncat cut still in the tag block");
}

void test_pin_parmkeep_wired()
{
    const std::string blk = tagBlock();
    TEST_ASSERT_TRUE_MESSAGE(blk.find("meshcom_settings.node_posparmk") != std::string::npos, "node_posparmk not read");
    TEST_ASSERT_TRUE_MESSAGE(blk.find("POS_TAGS_BASE") != std::string::npos, "no BASE branch");
}

int main()
{
    UNITY_BEGIN();
    RUN_TEST(test_nan_temp_drops_only_its_tag);
    RUN_TEST(test_valid_tag_untouched);
    RUN_TEST(test_overflow_skips_whole_tag_never_cuts);
    RUN_TEST(test_exact_fit_and_one_over);
    RUN_TEST(test_posparmk_keeps_base_tags_with_parm);
    RUN_TEST(test_base_tag_edges);
    RUN_TEST(test_pin_no_return_empty_on_nan);
    RUN_TEST(test_pin_tag_list_order);
    RUN_TEST(test_assemble_equals_concat_when_it_fits);
    RUN_TEST(test_pin_assembly_uses_helper_not_strncat);
    RUN_TEST(test_pin_parmkeep_wired);
    return UNITY_END();
}
