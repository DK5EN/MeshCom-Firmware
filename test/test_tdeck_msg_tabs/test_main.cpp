// TD-22: message tab cap, LRU eviction victim and active-index fix-up.
#include <unity.h>
#include <cstdint>
#include <t-deck/msg_tab_policy.h>
#include <t-deck/msg_longtext_join.h>
#include <string>
#include "../support/repo_file.h"

void setUp(void) {}
void tearDown(void) {}

static void test_below_cap_no_victim(void)
{
    uint32_t s[3] = {5, 1, 9};
    TEST_ASSERT_EQUAL_UINT32(MSG_TAB_NPOS, msg_tab_pick_victim(s, 3, 0, MSG_TAB_MAX_TABS));
}

static void test_lru_inactive_victim(void)
{
    uint32_t s[16];
    for(int i = 0; i < 16; i++) s[i] = 100 + i;
    s[7] = 3;
    TEST_ASSERT_EQUAL_UINT32(7, msg_tab_pick_victim(s, 16, 0, MSG_TAB_MAX_TABS));
}

static void test_active_never_victim(void)
{
    uint32_t s[16];
    for(int i = 0; i < 16; i++) s[i] = 100 + i;
    s[4] = 1;  // oldest overall, but active
    s[9] = 50; // oldest inactive
    TEST_ASSERT_EQUAL_UINT32(9, msg_tab_pick_victim(s, 16, 4, MSG_TAB_MAX_TABS));
}

static void test_tie_lowest_index(void)
{
    uint32_t s[16];
    for(int i = 0; i < 16; i++) s[i] = 10;
    TEST_ASSERT_EQUAL_UINT32(1, msg_tab_pick_victim(s, 16, 0, MSG_TAB_MAX_TABS));
    TEST_ASSERT_EQUAL_UINT32(0, msg_tab_pick_victim(s, 16, 5, MSG_TAB_MAX_TABS));
}

static void test_only_active_not_evictable(void)
{
    uint32_t s[1] = {1};
    TEST_ASSERT_EQUAL_UINT32(MSG_TAB_NPOS, msg_tab_pick_victim(s, 1, 0, 1));
}

static void test_erase_left_of_active(void)
{
    TEST_ASSERT_EQUAL_INT(2, msg_tab_index_after_erase(3, 1, 5));
}

static void test_erase_at_active(void)
{
    TEST_ASSERT_EQUAL_INT(3, msg_tab_index_after_erase(3, 3, 5));
}

static void test_erase_at_active_last(void)
{
    // active was last of 5; after erase 4 remain
    TEST_ASSERT_EQUAL_INT(3, msg_tab_index_after_erase(4, 4, 4));
}

static void test_erase_right_of_active(void)
{
    TEST_ASSERT_EQUAL_INT(1, msg_tab_index_after_erase(1, 3, 5));
}

static void test_erase_last_tab(void)
{
    TEST_ASSERT_EQUAL_INT(-1, msg_tab_index_after_erase(0, 0, 0));
}

static void test_trim_lru_inactive_with_bubbles(void)
{
    size_t c[4] = {5, 5, 5, 5};
    uint32_t s[4] = {10, 3, 7, 1}; // idx 3 oldest but active
    TEST_ASSERT_EQUAL_UINT32(1, msg_tab_pick_trim(c, s, 4, 3, MSG_ACTIVE_MIN_KEEP));
}

static void test_trim_skips_empty_tabs(void)
{
    size_t c[4] = {5, 0, 5, 5};
    uint32_t s[4] = {10, 1, 7, 8};
    TEST_ASSERT_EQUAL_UINT32(2, msg_tab_pick_trim(c, s, 4, 3, MSG_ACTIVE_MIN_KEEP));
}

static void test_trim_active_fallback_above_min(void)
{
    size_t c[3] = {0, 11, 0};
    uint32_t s[3] = {1, 2, 3};
    TEST_ASSERT_EQUAL_UINT32(1, msg_tab_pick_trim(c, s, 3, 1, MSG_ACTIVE_MIN_KEEP));
}

static void test_trim_npos_when_nothing(void)
{
    size_t c[3] = {0, MSG_ACTIVE_MIN_KEEP, 0};
    uint32_t s[3] = {1, 2, 3};
    TEST_ASSERT_EQUAL_UINT32(MSG_TAB_NPOS, msg_tab_pick_trim(c, s, 3, 1, MSG_ACTIVE_MIN_KEEP));
    TEST_ASSERT_EQUAL_UINT32(MSG_TAB_NPOS, msg_tab_pick_trim(c, s, 0, -1, MSG_ACTIVE_MIN_KEEP));
}

static void test_view_excess_no_hint(void)
{
    TEST_ASSERT_EQUAL_UINT32(1, msg_view_excess(11, false, 10));
    TEST_ASSERT_EQUAL_UINT32(0, msg_view_excess(10, false, 10));
    TEST_ASSERT_EQUAL_UINT32(0, msg_view_excess(3, false, 10));
    TEST_ASSERT_EQUAL_UINT32(25, msg_view_excess(50, false, 25));
}

static void test_view_excess_hint_not_counted(void)
{
    // hint label + 10 bubbles with target 10: nothing to remove
    TEST_ASSERT_EQUAL_UINT32(0, msg_view_excess(11, true, 10));
    TEST_ASSERT_EQUAL_UINT32(1, msg_view_excess(12, true, 10));
    TEST_ASSERT_EQUAL_UINT32(0, msg_view_excess(0, true, 0));
    TEST_ASSERT_EQUAL_UINT32(0, msg_view_excess(1, true, 0));
}

static void test_utf8_align_skips_continuation(void)
{
    // "a\xC3\xA4b" = a, U+00E4 (2 bytes), b; cutting at 2 lands on the continuation byte
    const char *s = "a\xC3\xA4" "b";
    TEST_ASSERT_EQUAL_UINT32(3, (uint32_t)msg_utf8_align(s, 4, 2));
    TEST_ASSERT_EQUAL_UINT32(1, (uint32_t)msg_utf8_align(s, 4, 1));
    TEST_ASSERT_EQUAL_UINT32(4, (uint32_t)msg_utf8_align(s, 4, 4));
}

static void test_system_body_keep_from(void)
{
    TEST_ASSERT_EQUAL_UINT32(0, msg_system_body_keep_from(0));
    TEST_ASSERT_EQUAL_UINT32(0, msg_system_body_keep_from(MSG_SYSTEM_BODY_MAX));
    TEST_ASSERT_EQUAL_UINT32(1, msg_system_body_keep_from(MSG_SYSTEM_BODY_MAX + 1));
    TEST_ASSERT_EQUAL_UINT32(976, msg_system_body_keep_from(2000));
}

// TD-35: source pin -- the heap trim (TD-22) drops bubbles but never a tab. Deleting the tab it had
// emptied made a conversation vanish while a newer one stayed (T-Deck user report, 11.22). The LVGL
// side is not host-runnable, so the body of msg_tabs_heap_trim() is checked as text.
static std::string tabs_func_body(const std::string &src, const char *sig)
{
    size_t a = src.find(sig);
    TEST_ASSERT_TRUE_MESSAGE(a != std::string::npos, sig);
    size_t b = src.find("\n}\n", a);
    TEST_ASSERT_TRUE_MESSAGE(b != std::string::npos, "function end");
    return src.substr(a, b - a);
}

static void test_heap_trim_never_removes_a_tab(void)
{
    std::string body = tabs_func_body(repo_slurp("src/t-deck/lv_obj_functions.cpp"),
                                      "static void msg_tabs_heap_trim(void)\n{");
    TEST_ASSERT_TRUE_MESSAGE(body.find("msg_tab_pick_trim(") != std::string::npos, "trim still picks a tab");
    TEST_ASSERT_TRUE_MESSAGE(body.find("b.erase(b.begin())") != std::string::npos, "trim still drops the oldest bubble");
    TEST_ASSERT_TRUE_MESSAGE(body.find("msg_tabs_remove_index") == std::string::npos,
                             "heap trim must not remove a tab (TD-35)");
}

// ---- MC5-FORMAT-01: parts of a long text as one bubble (msg_longtext_join.h) ----
static LtjResult ltAdd(LtJoin &j, const char *scope, int ctr, uint32_t ts, const std::string &t, uint8_t st = 0, uint32_t id = 0)
{
    return j.add(scope, ctr, ts, t.data(), t.size(), st, id);
}

static void test_lt_single_unchanged(void)
{
    LtJoin j;
    LtjResult r = ltAdd(j, "a", 5, 0, "hello (1/2) world");
    TEST_ASSERT_EQUAL(LTJ_PLAIN, r.kind);
    TEST_ASSERT_EQUAL_STRING("hello (1/2) world", r.text.c_str());
    TEST_ASSERT_EQUAL_UINT8(0, r.marker);
    r = ltAdd(j, "a", 5, 0, "(0/3) x");
    TEST_ASSERT_EQUAL(LTJ_PLAIN, r.kind);
    TEST_ASSERT_EQUAL_STRING("(0/3) x", r.text.c_str());
}

// LT-STORE-01: one part came directly, one from a store node, one over a relay: the path in the header differs
static void test_lt_scope_ignores_the_path(void)
{
    LtJoin j;
    const std::string direct = ltjScope("DK5EN-1", "DK5EN-1 -> DK5EN-2");
    LtjResult r = ltAdd(j, direct.c_str(), 424, 1000, "(1/3) A ");
    TEST_ASSERT_EQUAL(LTJ_NEW, r.kind);
    r = ltAdd(j, ltjScope("DK5EN-1", "DK5EN-1,DK5EN-3 -> DK5EN-2").c_str(), 425, 2000, "(2/3) B ");
    TEST_ASSERT_EQUAL(LTJ_MERGED, r.kind);
    r = ltAdd(j, ltjScope("DK5EN-1", "DK5EN-1,DK5EN-4,DK5EN-5 -> DK5EN-2").c_str(), 426, 3000, "(3/3) C");
    TEST_ASSERT_EQUAL(LTJ_MERGED, r.kind);
    TEST_ASSERT_EQUAL_STRING("A B C", r.text.c_str());
    // sender, destination and conversation still count
    TEST_ASSERT_TRUE(direct != ltjScope("DK5EN-1", "DK5EN-9 -> DK5EN-2"));
    TEST_ASSERT_TRUE(direct != ltjScope("DK5EN-1", "DK5EN-1 -> DK5EN-9"));
    TEST_ASSERT_TRUE(direct != ltjScope("9999", "DK5EN-1 -> DK5EN-2"));
    TEST_ASSERT_EQUAL_STRING("g\nYou", ltjScope("g", "You").c_str());
}

static void test_lt_emcom_single(void)
{
    LtJoin j;
    LtjResult r = ltAdd(j, "a", 5, 0, "[EMCOM] help here");
    TEST_ASSERT_EQUAL(LTJ_PLAIN, r.kind);
    TEST_ASSERT_EQUAL_UINT8(1, r.marker);
    TEST_ASSERT_EQUAL_STRING("help here", r.text.c_str());
    r = ltAdd(j, "a", 6, 0, "[EMCOM!] now");
    TEST_ASSERT_EQUAL_UINT8(2, r.marker);
    TEST_ASSERT_EQUAL_STRING("now", r.text.c_str());
    r = ltAdd(j, "a", 7, 0, "[EMCOM] ");   // bare marker stays text
    TEST_ASSERT_EQUAL_UINT8(0, r.marker);
    TEST_ASSERT_EQUAL_STRING("[EMCOM] ", r.text.c_str());
}

static void test_lt_order_and_join_no_trim(void)
{
    LtJoin j;
    LtjResult r = ltAdd(j, "a", 10, 1000, "(1/3) one ");
    TEST_ASSERT_EQUAL(LTJ_NEW, r.kind);
    TEST_ASSERT_EQUAL_STRING("one [parts 2-3 missing]", r.text.c_str());
    r = ltAdd(j, "a", 11, 2000, "(2/3) two ");
    TEST_ASSERT_EQUAL(LTJ_MERGED, r.kind);
    TEST_ASSERT_EQUAL_STRING("one two [part 3 missing]", r.text.c_str());
    r = ltAdd(j, "a", 12, 3000, "(3/3) three");
    TEST_ASSERT_EQUAL_STRING("one two three", r.text.c_str());
    TEST_ASSERT_EQUAL_UINT8(3, r.got);
    TEST_ASSERT_EQUAL_STRING("3 parts", ltjDetail(*j.find(r.gid)).c_str());
}

static void test_lt_gap_and_late_part(void)
{
    LtJoin j;
    ltAdd(j, "a", 20, 0, "(1/4) A");
    LtjResult r = ltAdd(j, "a", 23, 10, "(4/4) D");
    TEST_ASSERT_EQUAL(LTJ_MERGED, r.kind);
    TEST_ASSERT_EQUAL_STRING("A[parts 2-3 missing]D", r.text.c_str());
    TEST_ASSERT_EQUAL_STRING("2 of 4 parts", ltjDetail(*j.find(r.gid)).c_str());
    r = ltAdd(j, "a", 21, 20, "(2/4) B");
    TEST_ASSERT_EQUAL_STRING("AB[part 3 missing]D", r.text.c_str());
    r = ltAdd(j, "a", 22, 30, "(3/4) C");
    TEST_ASSERT_EQUAL_STRING("ABCD", r.text.c_str());
}

static void test_lt_part_before_part_one(void)
{
    LtJoin j;
    LtjResult r = ltAdd(j, "a", 31, 0, "(2/2) B");
    TEST_ASSERT_EQUAL(LTJ_NEW, r.kind);
    TEST_ASSERT_EQUAL_STRING("[part 1 missing]B", r.text.c_str());
    r = ltAdd(j, "a", 30, 5, "(1/2) A");
    TEST_ASSERT_EQUAL(LTJ_MERGED, r.kind);
    TEST_ASSERT_EQUAL_STRING("AB", r.text.c_str());
}

static void test_lt_duplicate_ignored(void)
{
    LtJoin j;
    ltAdd(j, "a", 40, 0, "(1/2) A");
    LtjResult r = ltAdd(j, "a", 40, 5, "(1/2) other");
    TEST_ASSERT_EQUAL(LTJ_DUP, r.kind);
    TEST_ASSERT_EQUAL_STRING("A[part 2 missing]", r.text.c_str());
}

static void test_lt_two_interleaved_texts(void)
{
    LtJoin j;
    LtjResult a1 = ltAdd(j, "a", 50, 0, "(1/2) A1");
    LtjResult b1 = ltAdd(j, "a", 60, 1, "(1/2) B1");   // other counter, same sender
    LtjResult c1 = ltAdd(j, "b", 50, 2, "(1/2) C1");   // other sender, same counter
    TEST_ASSERT_NOT_EQUAL(a1.gid, b1.gid);
    TEST_ASSERT_NOT_EQUAL(a1.gid, c1.gid);
    LtjResult b2 = ltAdd(j, "a", 61, 3, "(2/2) B2");
    LtjResult a2 = ltAdd(j, "a", 51, 4, "(2/2) A2");
    TEST_ASSERT_EQUAL_STRING("B1B2", b2.text.c_str());
    TEST_ASSERT_EQUAL_STRING("A1A2", a2.text.c_str());
    TEST_ASSERT_EQUAL(a1.gid, a2.gid);
}

static void test_lt_counter_wrap(void)
{
    LtJoin j;
    ltAdd(j, "a", 999, 0, "(1/3) x");
    LtjResult r = ltAdd(j, "a", 0, 1, "(2/3) y");     // 999 + 1 wraps to 0 (counter mod 1000)
    TEST_ASSERT_EQUAL(LTJ_MERGED, r.kind);
    r = ltAdd(j, "a", 1, 2, "(3/3) z");
    TEST_ASSERT_EQUAL_STRING("xyz", r.text.c_str());
}

static void test_lt_same_key_after_window(void)
{
    LtJoin j;
    LtjResult a = ltAdd(j, "a", 70, 0, "(1/2) A");
    LtjResult in = ltAdd(j, "a", 71, LTJ_WINDOW_MS, "(2/2) B");        // exactly 15 min: still the same text
    TEST_ASSERT_EQUAL(LTJ_MERGED, in.kind);
    TEST_ASSERT_EQUAL(a.gid, in.gid);
    LtjResult late = ltAdd(j, "a", 70, LTJ_WINDOW_MS + 1, "(1/2) C");  // one ms later than the first part + window
    TEST_ASSERT_EQUAL(LTJ_NEW, late.kind);
    TEST_ASSERT_NOT_EQUAL(a.gid, late.gid);
    TEST_ASSERT_EQUAL_STRING("C[part 2 missing]", late.text.c_str());
}

static void test_lt_unknown_counter_not_grouped(void)
{
    LtJoin j;
    LtjResult r = ltAdd(j, "a", -1, 0, "(1/2) A");
    TEST_ASSERT_EQUAL(LTJ_PLAIN, r.kind);
    TEST_ASSERT_EQUAL_STRING("(1/2) A", r.text.c_str());
}

static void test_lt_weakest_state(void)
{
    LtJoin j;
    ltAdd(j, "a", 80, 0, "(1/3) a", 2, 101);   // ACK
    LtjResult r = ltAdd(j, "a", 81, 1, "(2/3) b", 1, 102);   // heard
    TEST_ASSERT_EQUAL_UINT8(1, r.status);
    r = ltAdd(j, "a", 82, 2, "(3/3) c", 4, 103);   // held
    TEST_ASSERT_EQUAL_UINT8(1, r.status);          // heard < held < ACK
    TEST_ASSERT_EQUAL_UINT16(r.gid, j.setStatus(102, 4, &r));
    TEST_ASSERT_EQUAL_UINT8(4, r.status);          // held, held, ACK
    j.setStatus(102, 2, &r);
    TEST_ASSERT_EQUAL_UINT8(4, r.status);          // held is weaker than ACK
    j.setStatus(103, 2, &r);
    TEST_ASSERT_EQUAL_UINT8(2, r.status);          // all ACK
    j.setStatus(101, 3, &r);
    TEST_ASSERT_EQUAL_UINT8(3, r.status);          // any failed part = failed
    TEST_ASSERT_EQUAL_UINT16(0, j.setStatus(999, 1, &r));
}

static void test_lt_emcom_long(void)
{
    LtJoin j;
    LtjResult r = ltAdd(j, "a", 90, 0, "[EMCOM] (1/2) first ");
    TEST_ASSERT_EQUAL_UINT8(1, r.marker);
    r = ltAdd(j, "a", 91, 1, "[EMCOM!] (2/2) second");
    TEST_ASSERT_EQUAL_UINT8(2, r.marker);
    TEST_ASSERT_EQUAL_STRING("first second", r.text.c_str());
}

static void test_lt_group_cap_forgets_oldest(void)
{
    LtJoin j;
    LtjResult first = ltAdd(j, "a", 0, 0, "(1/2) x");
    for(int i = 1; i <= LTJ_MAX_GROUPS; i++) ltAdd(j, "a", i * 10, 0, "(1/2) y");
    TEST_ASSERT_NULL(j.find(first.gid));
}


// F17: the user deletes a long text while parts are still on their way
static bool ltGone(const LtJoin &j, const char *scope, int ctr, uint32_t ts, const std::string &t)
{
    return j.discarded(scope, ctr, ts, t.data(), t.size());
}

static void test_lt_deleted_text_stays_deleted(void)
{
    LtJoin j;
    ltAdd(j, "a", 10, 1000, "(1/3) one ");
    TEST_ASSERT_FALSE(ltGone(j, "a", 11, 2000, "(2/3) two "));
    const LtjResult r = ltAdd(j, "a", 11, 2000, "(2/3) two ");
    TEST_ASSERT_FALSE(ltGone(j, "a", 12, 3000, "(3/3) three"));
    j.discard(r.gid);
    TEST_ASSERT_TRUE(ltGone(j, "a", 12, 3000, "(3/3) three"));
    TEST_ASSERT_TRUE_MESSAGE(ltGone(j, "a", 11, 3000, "(2/3) two "), "a repeat of a shown part");
    TEST_ASSERT_TRUE(ltGone(j, "a", 12, 1000 + LTJ_WINDOW_MS, "(3/3) three"));

    // anything else is not touched
    TEST_ASSERT_FALSE(ltGone(j, "b", 12, 3000, "(3/3) three"));                  // other sender
    TEST_ASSERT_FALSE(ltGone(j, "a", 20, 3000, "(1/3) next text"));              // other counter
    TEST_ASSERT_FALSE(ltGone(j, "a", 12, 3000, "(3/4) other length"));
    TEST_ASSERT_FALSE(ltGone(j, "a", 12, 3000, "no part prefix"));
    TEST_ASSERT_FALSE(ltGone(j, "a", -1, 3000, "(3/3) three"));                  // loaded text: never grouped
    TEST_ASSERT_EQUAL(LTJ_NEW, ltAdd(j, "a", 20, 3000, "(1/3) next text").kind);
    TEST_ASSERT_FALSE(ltGone(j, "a", 21, 4000, "(2/3) more"));
    j.discard(0);
    TEST_ASSERT_FALSE(ltGone(j, "a", 21, 4000, "(2/3) more"));
}

// the mark goes with its group: after the join window, or when newer texts push it out
static void test_lt_discard_mark_does_not_leak(void)
{
    LtJoin j;
    j.discard(ltAdd(j, "a", 10, 1000, "(1/2) x").gid);
    TEST_ASSERT_FALSE(ltGone(j, "a", 10, 1001 + LTJ_WINDOW_MS, "(1/2) y"));
    const LtjResult again = ltAdd(j, "a", 10, 1001 + LTJ_WINDOW_MS, "(1/2) y");
    TEST_ASSERT_EQUAL(LTJ_NEW, again.kind);
    TEST_ASSERT_FALSE_MESSAGE(ltGone(j, "a", 11, 1002 + LTJ_WINDOW_MS, "(2/2) z"), "the old mark hides the new text");

    LtJoin k;
    k.discard(ltAdd(k, "a", 10, 0, "(1/2) x").gid);
    for(int i = 1; i <= LTJ_MAX_GROUPS; i++)
        ltAdd(k, "a", 100 + 10 * i, i, "(1/2) other");
    TEST_ASSERT_FALSE(ltGone(k, "a", 11, 20, "(2/2) y"));
}

// the delete marks the text, and a later part is dropped before a tab, a bubble or an alert comes of it
static void test_lt_discard_is_wired(void)
{
    const std::string lv = repo_slurp("src/t-deck/lv_obj_functions.cpp");
    const std::string del = tabs_func_body(lv, "static void bubble_delete_event_cb(lv_event_t * e)\n{");
    const size_t mark = del.find("s_lt.discard(b.lt_gid)");
    TEST_ASSERT_TRUE_MESSAGE(mark != std::string::npos, "delete does not mark the text");
    TEST_ASSERT_TRUE_MESSAGE(mark < del.find("entry->bubbles.erase("), "b is gone after the erase");

    const std::string add = tabs_func_body(lv, "static void msg_tabs_add_message(const String &group, const MsgBubble &bubble)\n{");
    const size_t gone = add.find("s_lt.discarded(");
    TEST_ASSERT_TRUE_MESSAGE(gone != std::string::npos, "later parts are not dropped");
    TEST_ASSERT_TRUE_MESSAGE(gone < add.find("msg_tabs_get_or_create_entry("), "dropped after its tab came back");
    const size_t quiet = add.find("s_lt_merged = true;", gone);
    TEST_ASSERT_TRUE_MESSAGE(quiet != std::string::npos && quiet < add.find("return;", gone), "a dropped part alerts");
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_below_cap_no_victim);
    RUN_TEST(test_lru_inactive_victim);
    RUN_TEST(test_active_never_victim);
    RUN_TEST(test_tie_lowest_index);
    RUN_TEST(test_only_active_not_evictable);
    RUN_TEST(test_erase_left_of_active);
    RUN_TEST(test_erase_at_active);
    RUN_TEST(test_erase_at_active_last);
    RUN_TEST(test_erase_right_of_active);
    RUN_TEST(test_erase_last_tab);
    RUN_TEST(test_trim_lru_inactive_with_bubbles);
    RUN_TEST(test_trim_skips_empty_tabs);
    RUN_TEST(test_trim_active_fallback_above_min);
    RUN_TEST(test_trim_npos_when_nothing);
    RUN_TEST(test_view_excess_no_hint);
    RUN_TEST(test_view_excess_hint_not_counted);
    RUN_TEST(test_system_body_keep_from);
    RUN_TEST(test_utf8_align_skips_continuation);
    RUN_TEST(test_heap_trim_never_removes_a_tab);
    RUN_TEST(test_lt_single_unchanged);
    RUN_TEST(test_lt_scope_ignores_the_path);
    RUN_TEST(test_lt_emcom_single);
    RUN_TEST(test_lt_order_and_join_no_trim);
    RUN_TEST(test_lt_gap_and_late_part);
    RUN_TEST(test_lt_part_before_part_one);
    RUN_TEST(test_lt_duplicate_ignored);
    RUN_TEST(test_lt_two_interleaved_texts);
    RUN_TEST(test_lt_counter_wrap);
    RUN_TEST(test_lt_same_key_after_window);
    RUN_TEST(test_lt_unknown_counter_not_grouped);
    RUN_TEST(test_lt_weakest_state);
    RUN_TEST(test_lt_emcom_long);
    RUN_TEST(test_lt_group_cap_forgets_oldest);
    RUN_TEST(test_lt_deleted_text_stays_deleted);
    RUN_TEST(test_lt_discard_mark_does_not_leak);
    RUN_TEST(test_lt_discard_is_wired);
    return UNITY_END();
}
