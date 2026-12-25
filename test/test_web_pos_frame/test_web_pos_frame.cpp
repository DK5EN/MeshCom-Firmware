// POS-CFG-01 w5: web_pos_frame.h (tag block of the position payload) and web_int_clamp.h (postime/ptime read-back).
//   pio test -e native_web_coord -f test_web_pos_frame
#include <unity.h>
#include <string>

#include <web_functions/web_pos_frame.h>
#include <web_functions/web_int_clamp.h>
#include <prod_lock.h>

void setUp(void) {}
void tearDown(void) {}

static const char POS[] = "4807.12N/01128.34E-";   // 19 bytes: position, table, longitude, symbol

// the frame as PositionToAPRS() builds it: position, comment, "#name", tags; tagsAt = start of the tags
static std::string frame(const char *comment, const char *name, const char *tags, int *tagsAt)
{
    std::string f = POS;
    f += comment;
    f += name;
    *tagsAt = tags[0] ? (int)f.size() : -1;
    f += tags;
    return f;
}

static std::string tag(const std::string &f, int tagsAt, char letter, int *n = NULL)
{
    char t[48];
    const int r = webPosFrameTag(f.c_str(), tagsAt, letter, t, sizeof(t));
    if (n)
        *n = r;
    return t;
}

void test_slash_in_name_does_not_cut_battery(void)
{
    int at, n;
    const std::string f = frame("", "#Max/Berlin", "/B=080/N3", &at);
    TEST_ASSERT_EQUAL_STRING("B=080", tag(f, at, 'B', &n).c_str());
    TEST_ASSERT_EQUAL_INT(6, n);
    TEST_ASSERT_EQUAL_STRING("N3", tag(f, at, 'N', &n).c_str());
    TEST_ASSERT_EQUAL_INT(3, n);
}

void test_slash_in_name_without_battery_tag_is_not_a_tag(void)
{
    int at, n;
    const std::string f = frame("", "#Max/Berlin", "/N3", &at);
    tag(f, at, 'B', &n);
    TEST_ASSERT_EQUAL_INT(0, n);
    TEST_ASSERT_EQUAL_STRING("N3", tag(f, at, 'N', &n).c_str());
}

void test_name_ann_alps_with_battery_and_neighbours(void)
{
    int at, n;
    const std::string f = frame("", "#Ann/Alps", "/B=080/N3", &at);
    TEST_ASSERT_EQUAL_STRING("B=080", tag(f, at, 'B', &n).c_str());
    tag(f, at, 'A', &n);   // altitude is not in this frame; "/Alps" must not be taken for it
    TEST_ASSERT_EQUAL_INT(0, n);
}

void test_comment_and_name_in_front_of_tags(void)
{
    int at, n;
    const std::string f = frame("hello/B=1 ", "#Joe", "/B=087/A=1234/N2/R=1;2;", &at);
    TEST_ASSERT_EQUAL_STRING("B=087", tag(f, at, 'B', &n).c_str());
    TEST_ASSERT_EQUAL_STRING("A=1234", tag(f, at, 'A', &n).c_str());
    TEST_ASSERT_EQUAL_STRING("N2", tag(f, at, 'N', &n).c_str());
    TEST_ASSERT_EQUAL_STRING("R=1;2;", tag(f, at, 'R', &n).c_str());
    TEST_ASSERT_EQUAL_INT(7, n);
}

void test_no_tags(void)
{
    int at, n;
    const std::string f = frame("a comment", "#Max/Berlin", "", &at);
    TEST_ASSERT_EQUAL_INT(-1, at);
    tag(f, at, 'B', &n);
    TEST_ASSERT_EQUAL_INT(0, n);
}

void test_empty_frame(void)
{
    int n;
    tag(std::string(""), -1, 'B', &n);
    TEST_ASSERT_EQUAL_INT(0, n);
    tag(std::string(POS), -1, 'B', &n);   // position only
    TEST_ASSERT_EQUAL_INT(0, n);
    tag(std::string(POS), 19, 'B', &n);   // tagsAt at the end: no tag
    TEST_ASSERT_EQUAL_INT(0, n);
}

void test_tags_at_beyond_the_frame_is_safe(void)
{
    int n;
    tag(std::string(POS), 500, 'B', &n);
    TEST_ASSERT_EQUAL_INT(0, n);
}

// ---- web_int_clamp.h: typing 1..299 stores 300, the web must not report FAIL ----
void test_postime_clamped_to_the_floor_is_ok(void)
{
    TEST_ASSERT_TRUE(webIntMatches("postime", PRODLOCK_POSTIME_MIN, "1"));
    TEST_ASSERT_TRUE(webIntMatches("postime", PRODLOCK_POSTIME_MIN, "299"));
    TEST_ASSERT_TRUE(webIntMatches("postime", PRODLOCK_POSTIME_MIN, "300"));
    TEST_ASSERT_TRUE(webIntMatches("postime", PRODLOCK_POSTIME_MIN, " 120 "));
}

void test_postime_ceiling_and_zero(void)
{
    TEST_ASSERT_TRUE(webIntMatches("postime", PRODLOCK_POSTIME_MAX, "999999"));
    TEST_ASSERT_TRUE(webIntMatches("postime", 1800, "1800"));
    TEST_ASSERT_TRUE(webIntMatches("postime", 0, "0"));   // 0 = default interval, kept
}

void test_ptime_clamped_to_floor_and_ceiling_is_ok(void)
{
    TEST_ASSERT_TRUE(webIntMatches("ptime", PRODLOCK_PTIME_MIN, "1"));
    TEST_ASSERT_TRUE(webIntMatches("ptime", PRODLOCK_PTIME_MIN, "0"));
    TEST_ASSERT_TRUE(webIntMatches("ptime", PRODLOCK_PTIME_MAX, "500"));
    TEST_ASSERT_TRUE(webIntMatches("ptime", 30, "30"));
}

void test_a_refused_or_unrelated_value_still_fails(void)
{
    TEST_ASSERT_FALSE(webIntMatches("postime", 1800, "600"));    // setter did not store it
    TEST_ASSERT_FALSE(webIntMatches("postime", 1800, "abc"));    // not a number: no clamp-OK
    TEST_ASSERT_FALSE(webIntMatches("postime", PRODLOCK_POSTIME_MIN, "abc"));
    TEST_ASSERT_FALSE(webIntMatches("postime", PRODLOCK_POSTIME_MIN, ""));
    TEST_ASSERT_FALSE(webIntMatches("ptime", PRODLOCK_PTIME_MIN, "abc"));
    TEST_ASSERT_FALSE(webIntMatches("ptime", 30, "31"));
}

void test_value_max_is_the_longest_tag_of_the_range(void)
{
    char t[24];
    TEST_ASSERT_EQUAL_STRING("/T=-55.0", (webPosValMax(t, sizeof(t), 'T'), t));
    TEST_ASSERT_EQUAL_INT(8, webPosValMax(t, sizeof(t), 'O'));
    TEST_ASSERT_EQUAL_STRING("/P=1100.0", (webPosValMax(t, sizeof(t), 'P'), t));
    TEST_ASSERT_EQUAL_STRING("/H=100.0", (webPosValMax(t, sizeof(t), 'H'), t));   // vmin 0 is no reading, vmax wins
    TEST_ASSERT_EQUAL_STRING("/I=-3200.0", (webPosValMax(t, sizeof(t), 'I'), t));
    TEST_ASSERT_EQUAL_STRING("/F=-500", (webPosValMax(t, sizeof(t), 'F'), t));
    TEST_ASSERT_EQUAL_INT(3 + MCP17_BITS_LEN, webPosValMax(t, sizeof(t), 'D'));
    TEST_ASSERT_EQUAL_INT(0, webPosValMax(t, sizeof(t), 'Z'));
    TEST_ASSERT_EQUAL_STRING("", t);
    // every table entry: the chip's data-max equals the table's longest, so the page and the budget agree
    for (size_t i = 0; i < posValueCount(); i++)
        TEST_ASSERT_EQUAL_INT_MESSAGE(posValueAt(i)->longest, webPosValMax(t, sizeof(t), posValueAt(i)->letter), posValueAt(i)->kw);
    // too small a buffer: nothing, never a cut tag
    TEST_ASSERT_EQUAL_INT(0, webPosValMax(t, 5, 'P'));
}

void test_value_source_text_for_every_table_entry(void)
{
    for (size_t i = 0; i < posValueCount(); i++)
        TEST_ASSERT_TRUE_MESSAGE(webPosValSource(posValueAt(i)->letter)[0] != '\0', posValueAt(i)->kw);
    TEST_ASSERT_EQUAL_STRING("", webPosValSource('Z'));
}

void test_other_int_params_compare_plainly(void)
{
    TEST_ASSERT_TRUE(webIntMatches("beeptime", 7, "7"));
    TEST_ASSERT_FALSE(webIntMatches("beeptime", 300, "1"));   // no clamp for other names
    TEST_ASSERT_FALSE(webIntMatches("txpower", PRODLOCK_POSTIME_MIN, "1"));
}

// ---- POSFRAME-BUILDER w3 rework: the pure setter of the "posframe" parameter (web_setup.cpp calls it, stores on success only)
struct ApplyOut
{
    char letters[16];
    long tswap, postime;
    char why[120];
    bool ok;
};

static ApplyOut applyPf(const char *v, size_t a, size_t n, size_t g)
{
    ApplyOut o;
    memcpy(o.letters, "QQ", 3);   // sentinels: a refusal must leave them alone
    o.tswap = -7;
    o.postime = -9;
    o.why[0] = 0;
    o.ok = webPosFrameApply(v, a, n, g, o.letters, sizeof(o.letters), &o.tswap, &o.postime, o.why, sizeof(o.why));
    return o;
}

static void expectRefused(const char *v, size_t a, size_t n, size_t g, const char *why)
{
    const ApplyOut o = applyPf(v, a, n, g);
    TEST_ASSERT_FALSE_MESSAGE(o.ok, v);
    TEST_ASSERT_EQUAL_STRING_MESSAGE(why, o.why, v);
    TEST_ASSERT_EQUAL_STRING_MESSAGE("QQ", o.letters, "nothing is stored on a refusal");
    TEST_ASSERT_EQUAL_INT(-7, (int)o.tswap);
    TEST_ASSERT_EQUAL_INT(-9, (int)o.postime);
}

void test_apply_accepts_a_fitting_frame(void)
{
    const ApplyOut o = applyPf("press,hum|0|1800", 10, 0, 0);
    TEST_ASSERT_TRUE(o.ok);
    TEST_ASSERT_EQUAL_STRING("PH", o.letters);
    TEST_ASSERT_EQUAL_INT(0, (int)o.tswap);
    TEST_ASSERT_EQUAL_INT(1800, (int)o.postime);
    TEST_ASSERT_EQUAL_STRING("", o.why);
}

void test_apply_none_and_off(void)
{
    ApplyOut o = applyPf("none|1|900", 25, 26, 0);
    TEST_ASSERT_TRUE(o.ok);
    TEST_ASSERT_EQUAL_STRING("-", o.letters);   // mandatory parts only
    TEST_ASSERT_EQUAL_INT(1, (int)o.tswap);
    TEST_ASSERT_EQUAL_INT(900, (int)o.postime);
    o = applyPf("off|0|1800", 200, 200, 200);   // the classic frame has no builder budget
    TEST_ASSERT_TRUE(o.ok);
    TEST_ASSERT_EQUAL_STRING("", o.letters);
}

void test_apply_budget_edge_and_the_103_byte_case(void)
{
    // 22 + 26 + 19 (B, A, N at their longest) + 9 + 8 + 8 + 8 = 100: fits
    ApplyOut o = applyPf("press,hum,temp,onewire|0|1800", 22, 26, 0);
    TEST_ASSERT_TRUE(o.ok);
    TEST_ASSERT_EQUAL_STRING("PHTO", o.letters);
    expectRefused("press,hum,temp,onewire|0|1800", 23, 26, 0, "over budget by 1 byte: comment, name and tags need up to 101 of 100 bytes");
    expectRefused("press,hum,temp,onewire|0|1800", 25, 26, 0, "over budget by 3 bytes: comment, name and tags need up to 103 of 100 bytes");
    // the groups tag counts even without a position (the page cannot see it then)
    expectRefused("press,hum,temp,onewire|0|1800", 22, 26, 8, "over budget by 8 bytes: comment, name and tags need up to 108 of 100 bytes");
}

void test_apply_counts_the_version_key(void)
{
    // POS-VKEY-01: 22 + 26 + 19 + 9 + 8 + 8 + 8 (vbus) = 100 without the key; U, I, G or C carry /V= (4 bytes) more
    ApplyOut o = applyPf("press,hum,temp,onewire|0|1800", 22, 26, 0);
    TEST_ASSERT_TRUE(o.ok);
    expectRefused("press,hum,temp,vbus|0|1800", 22, 26, 0, "over budget by 4 bytes: comment, name and tags need up to 104 of 100 bytes");
    expectRefused("press,hum,temp,vcurrent|0|1800", 22, 26, 0, "over budget by 6 bytes: comment, name and tags need up to 106 of 100 bytes");
    expectRefused("press,hum,temp,co2|0|1800", 22, 26, 0, "over budget by 3 bytes: comment, name and tags need up to 103 of 100 bytes");
    expectRefused("press,hum,temp,gasres|0|1800", 22, 26, 0, "over budget by 5 bytes: comment, name and tags need up to 105 of 100 bytes");
    // the key is counted once, not per letter: vbus + vcurrent = 8 + 10 + 4 on top of text and mandatory
    expectRefused("vbus,vcurrent|0|1800", 40, 26, 0, "over budget by 7 bytes: comment, name and tags need up to 107 of 100 bytes");
}

void test_apply_refuses_each_bad_field_and_stores_nothing(void)
{
    expectRefused("press", 0, 0, 0, "expected values|tempswap|postime");
    expectRefused("press|0", 0, 0, 0, "expected values|tempswap|postime");
    expectRefused("", 0, 0, 0, "expected values|tempswap|postime");
    expectRefused("foo|0|1800", 0, 0, 0, "unknown value 'foo'");
    expectRefused("press,press|0|1800", 0, 0, 0, "duplicate value 'press'");
    expectRefused("press,none|0|1800", 0, 0, 0, "'none' stands alone");
    expectRefused("|0|1800", 0, 0, 0, "empty value");
    expectRefused("press|2|1800", 0, 0, 0, "tempswap must be 0 or 1");
    expectRefused("press||1800", 0, 0, 0, "tempswap must be 0 or 1");
    expectRefused("press|0|", 0, 0, 0, "postime must be a whole number of seconds");
    expectRefused("press|0|abc", 0, 0, 0, "postime must be a whole number of seconds");
    expectRefused("press|0|-5", 0, 0, 0, "postime must be a whole number of seconds");
    expectRefused("press|0|1234567", 0, 0, 0, "postime must be a whole number of seconds");
}

void test_apply_keeps_a_pipe_in_the_last_field_a_refusal(void)
{
    expectRefused("press|0|1800|x", 0, 0, 0, "postime must be a whole number of seconds");
}

void test_apply_small_output_buffer_is_a_refusal_not_an_overflow(void)
{
    char letters[3] = {'Q', 'Q', 0};
    long ts = -7, pt = -9;
    char why[120] = "";
    TEST_ASSERT_FALSE(webPosFrameApply("press,hum,temp|0|1800", 0, 0, 0, letters, sizeof(letters), &ts, &pt, why, sizeof(why)));
    TEST_ASSERT_EQUAL_STRING("QQ", letters);
    TEST_ASSERT_TRUE(why[0] != 0);
}

// ---- the classic frame's values, read back from the dry frame (data-posvals of the builder when no list is stored)
static std::string classic(const char *tags, bool swap)
{
    int at;
    const std::string f = frame("", "", tags, &at);
    char out[16];
    const size_t n = webPosClassicLetters(f.c_str(), at, swap, out, sizeof(out));
    TEST_ASSERT_EQUAL_UINT(strlen(out), n);
    return out;
}

void test_classic_letters_follow_what_the_frame_sends(void)
{
    // the table order, whatever the order of the tags in the frame
    TEST_ASSERT_EQUAL_STRING("PHT", classic("/B=080/A=000481/P=1005.1/H=42.5/T=21.3", false).c_str());
    TEST_ASSERT_EQUAL_STRING("", classic("/B=080/A=000481/N3", false).c_str());
    TEST_ASSERT_EQUAL_STRING("", classic("", false).c_str());
    // a value with a reading the frame left out (dropped for the budget, or sensor off) is not listed
    TEST_ASSERT_EQUAL_STRING("PQ", classic("/P=1005.1/Q=1013.2", false).c_str());
    TEST_ASSERT_EQUAL_STRING("FGCUISD", classic("/F=481/G=12.3/C=420/U=12.40/I=1.5/S=3.1/D=10100000", false).c_str());
}

void test_classic_letters_map_the_swapped_temperatures_back(void)
{
    // swap off: /T= is the main temperature (temp), /O= the second sensor (onewire)
    TEST_ASSERT_EQUAL_STRING("T", classic("/T=21.3", false).c_str());
    TEST_ASSERT_EQUAL_STRING("O", classic("/O=18.2", false).c_str());
    // swap on: the main temperature goes out as /O=, the second as /T=
    TEST_ASSERT_EQUAL_STRING("T", classic("/O=21.3", true).c_str());
    TEST_ASSERT_EQUAL_STRING("O", classic("/T=18.2", true).c_str());
    TEST_ASSERT_EQUAL_STRING("TO", classic("/T=18.2/O=21.3", true).c_str());
}

void test_classic_letters_ignore_a_slash_in_the_name_and_no_frame(void)
{
    int at;
    const std::string f = frame("", "#Max/Pete", "/H=42.5", &at);   // "/Pete" is no tag
    char out[16];
    webPosClassicLetters(f.c_str(), at, false, out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("H", out);
    webPosClassicLetters("", -1, false, out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("", out);
    TEST_ASSERT_EQUAL_UINT(0, webPosClassicLetters("x", 0, false, out, 1));   // a buffer of one byte: just the NUL
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_value_max_is_the_longest_tag_of_the_range);
    RUN_TEST(test_value_source_text_for_every_table_entry);
    RUN_TEST(test_slash_in_name_does_not_cut_battery);
    RUN_TEST(test_slash_in_name_without_battery_tag_is_not_a_tag);
    RUN_TEST(test_name_ann_alps_with_battery_and_neighbours);
    RUN_TEST(test_comment_and_name_in_front_of_tags);
    RUN_TEST(test_no_tags);
    RUN_TEST(test_empty_frame);
    RUN_TEST(test_tags_at_beyond_the_frame_is_safe);
    RUN_TEST(test_postime_clamped_to_the_floor_is_ok);
    RUN_TEST(test_postime_ceiling_and_zero);
    RUN_TEST(test_ptime_clamped_to_floor_and_ceiling_is_ok);
    RUN_TEST(test_a_refused_or_unrelated_value_still_fails);
    RUN_TEST(test_other_int_params_compare_plainly);
    RUN_TEST(test_apply_accepts_a_fitting_frame);
    RUN_TEST(test_apply_none_and_off);
    RUN_TEST(test_apply_budget_edge_and_the_103_byte_case);
    RUN_TEST(test_apply_refuses_each_bad_field_and_stores_nothing);
    RUN_TEST(test_apply_keeps_a_pipe_in_the_last_field_a_refusal);
    RUN_TEST(test_apply_small_output_buffer_is_a_refusal_not_an_overflow);
    RUN_TEST(test_apply_counts_the_version_key);
    RUN_TEST(test_classic_letters_follow_what_the_frame_sends);
    RUN_TEST(test_classic_letters_map_the_swapped_temperatures_back);
    RUN_TEST(test_classic_letters_ignore_a_slash_in_the_name_and_no_frame);
    return UNITY_END();
}
