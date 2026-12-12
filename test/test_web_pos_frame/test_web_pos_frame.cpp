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

void test_other_int_params_compare_plainly(void)
{
    TEST_ASSERT_TRUE(webIntMatches("beeptime", 7, "7"));
    TEST_ASSERT_FALSE(webIntMatches("beeptime", 300, "1"));   // no clamp for other names
    TEST_ASSERT_FALSE(webIntMatches("txpower", PRODLOCK_POSTIME_MIN, "1"));
}

int main(int, char **)
{
    UNITY_BEGIN();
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
    return UNITY_END();
}
