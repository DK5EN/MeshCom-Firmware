// DISP-PAGE-01 / DISP-PAGE-03 (#1294): src/page_ring.h -- click walk over the message ring and the
// Wireless Paper browse. The firmware wiring is pinned in test_display_clock (source pins).
#include <unity.h>
#include <stdio.h>
#include <string.h>

#include "page_ring.h"
#include "fnv1a.h"

void setUp(void) {}
void tearDown(void) {}

#define MAXSLOTS 16

struct Ring
{
    int lineAnz[MAXSLOTS];
    int last;
    int pageMax;
};

static void ring_init(Ring &r, int pageMax, int last)
{
    memset(&r, 0, sizeof(r));
    r.pageMax = pageMax;
    r.last = last;
}

// the way sendDisplay1306() writes it: store in slot `last`, advance, clear the next slot
static void ring_store(Ring &r)
{
    r.lineAnz[r.last] = 3;
    r.last++;
    if (r.last >= r.pageMax) r.last = 0;
    r.lineAnz[r.last] = 0;
}

static int ring_newest(const Ring &r) { return pageRingNewest(r.last, r.pageMax); }

// ring with n messages, the newest in slot k
static void ring_with(Ring &r, int pageMax, int k, int n)
{
    ring_init(r, pageMax, ((k - n + 1) % pageMax + pageMax) % pageMax);
    for (int i = 0; i < n; i++) ring_store(r);
}

// ---- DISP-PAGE-01 ----

// click from pointer = newest until Status; returns the number of messages visited, fills slots/ranks
static int walk(const Ring &r, int slots[], int ranks[])
{
    int pointer = ring_newest(r), visited = 0;
    for (int guard = 0; guard < 2 * MAXSLOTS; guard++)
    {
        PageClickStep s = pageClickStep(r.lineAnz, r.pageMax, r.last, pointer);
        if (s.kind == PageClickKind::Status) return visited;
        slots[visited] = s.slot;
        ranks[visited] = s.rank;
        visited++;
        pointer = s.nextPointer;
    }
    TEST_FAIL_MESSAGE("click walk does not end");
    return -1;
}

void test_depth_is_stored_count_for_every_ring_position(void)
{
    for (int k = 0; k < 6; k++)
        for (int n = 1; n <= 5; n++)
        {
            Ring r;
            ring_with(r, 6, k, n);
            int slots[MAXSLOTS], ranks[MAXSLOTS];
            const int visited = walk(r, slots, ranks);
            char msg[64];
            snprintf(msg, sizeof(msg), "newest slot %d, stored %d", k, n);
            TEST_ASSERT_EQUAL_INT_MESSAGE(n, visited, msg);
            for (int i = 0; i < n; i++)   // newest to oldest, rank n..1
            {
                TEST_ASSERT_EQUAL_INT_MESSAGE(((k - i) % 6 + 6) % 6, slots[i], msg);
                TEST_ASSERT_EQUAL_INT_MESSAGE(n - i, ranks[i], msg);
            }
        }
}

void test_wrapped_ring_shows_five_of_many(void)
{
    Ring r;
    ring_init(r, 6, 0);
    for (int i = 0; i < 23; i++) ring_store(r);
    int slots[MAXSLOTS], ranks[MAXSLOTS];
    TEST_ASSERT_EQUAL_INT(5, walk(r, slots, ranks));
    TEST_ASSERT_EQUAL_INT(5, ranks[0]);
    TEST_ASSERT_EQUAL_INT(1, ranks[4]);
}

void test_status_page_after_oldest_and_loop(void)
{
    Ring r;
    ring_with(r, 6, 3, 2);   // slots 3 (newest), 2
    PageClickStep s = pageClickStep(r.lineAnz, 6, r.last, 3);
    TEST_ASSERT_TRUE(s.kind == PageClickKind::Message);
    s = pageClickStep(r.lineAnz, 6, r.last, s.nextPointer);
    TEST_ASSERT_TRUE(s.kind == PageClickKind::Message);
    TEST_ASSERT_EQUAL_INT(2, s.slot);
    s = pageClickStep(r.lineAnz, 6, r.last, s.nextPointer);   // past the oldest
    TEST_ASSERT_TRUE(s.kind == PageClickKind::Status);
    TEST_ASSERT_EQUAL_INT(3, s.nextPointer);
    s = pageClickStep(r.lineAnz, 6, r.last, s.nextPointer);   // the newest again
    TEST_ASSERT_TRUE(s.kind == PageClickKind::Message);
    TEST_ASSERT_EQUAL_INT(3, s.slot);
    TEST_ASSERT_EQUAL_INT(2, s.rank);
}

void test_empty_ring_and_boot_pointer(void)
{
    // boot: pageLastPointer = 0, pagePointer = 0, slot 0 empty.
    Ring r;
    ring_init(r, 6, 0);
    PageClickStep s = pageClickStep(r.lineAnz, 6, 0, 0);
    TEST_ASSERT_TRUE(s.kind == PageClickKind::Status);
    TEST_ASSERT_EQUAL_INT(-1, s.slot);
    TEST_ASSERT_EQUAL_INT(5, s.nextPointer);   // newest = last-1 wrapped; never an index below 0
    TEST_ASSERT_TRUE(s.nextPointer >= 0);
    for (int p = -2; p < 8; p++)               // any pointer, in or out of range, is Status
        TEST_ASSERT_TRUE(pageClickStep(r.lineAnz, 6, 0, p).kind == PageClickKind::Status);
}

void test_out_of_range_pointer_is_status_never_an_index(void)
{
    Ring r;
    ring_with(r, 6, 2, 3);
    TEST_ASSERT_TRUE(pageClickStep(r.lineAnz, 6, r.last, -1).kind == PageClickKind::Status);
    TEST_ASSERT_TRUE(pageClickStep(r.lineAnz, 6, r.last, 6).kind == PageClickKind::Status);
    TEST_ASSERT_TRUE(pageClickStep(r.lineAnz, 6, r.last, 99).kind == PageClickKind::Status);
}

// Fixed click sequences, six slots, starting at the newest: {status, slot, rank, next pointer}
struct ClickExp { int status, slot, rank, next; };
struct ClickRow { int start, stored; ClickExp c[8]; };

static const ClickRow CLICKS[] = {
    { 0, 0,  { {1,-1,0,5}, {1,-1,0,5}, {1,-1,0,5}, {1,-1,0,5}, {1,-1,0,5}, {1,-1,0,5}, {1,-1,0,5}, {1,-1,0,5} } },
    { 0, 1,  { {0,0,1,5}, {1,-1,0,0}, {0,0,1,5}, {1,-1,0,0}, {0,0,1,5}, {1,-1,0,0}, {0,0,1,5}, {1,-1,0,0} } },
    { 0, 3,  { {0,2,3,1}, {0,1,2,0}, {0,0,1,5}, {1,-1,0,2}, {0,2,3,1}, {0,1,2,0}, {0,0,1,5}, {1,-1,0,2} } },
    { 0, 5,  { {0,4,5,3}, {0,3,4,2}, {0,2,3,1}, {0,1,2,0}, {0,0,1,5}, {1,-1,0,4}, {0,4,5,3}, {0,3,4,2} } },
    { 2, 5,  { {0,0,5,5}, {0,5,4,4}, {0,4,3,3}, {0,3,2,2}, {0,2,1,1}, {1,-1,0,0}, {0,0,5,5}, {0,5,4,4} } },
    { 4, 23, { {0,2,5,1}, {0,1,4,0}, {0,0,3,5}, {0,5,2,4}, {0,4,1,3}, {1,-1,0,2}, {0,2,5,1}, {0,1,4,0} } },
};

void test_click_sequences(void)
{
    for (const ClickRow &row : CLICKS)
    {
        Ring r;
        ring_init(r, 6, row.start);
        for (int i = 0; i < row.stored; i++) ring_store(r);
        int pointer = ring_newest(r);
        for (int i = 0; i < 8; i++)
        {
            char msg[64];
            snprintf(msg, sizeof(msg), "start %d, stored %d, click %d", row.start, row.stored, i);
            const PageClickStep s = pageClickStep(r.lineAnz, 6, r.last, pointer);
            TEST_ASSERT_EQUAL_INT_MESSAGE(row.c[i].status, s.kind == PageClickKind::Status, msg);
            TEST_ASSERT_EQUAL_INT_MESSAGE(row.c[i].slot, s.slot, msg);
            TEST_ASSERT_EQUAL_INT_MESSAGE(row.c[i].rank, s.rank, msg);
            TEST_ASSERT_EQUAL_INT_MESSAGE(row.c[i].next, s.nextPointer, msg);
            pointer = s.nextPointer;
        }
    }
}

// every fill 0..9 at every write position with every pointer of a ten-slot ring
void test_click_step_sweep_checksum(void)
{
    const int PM = 10;
    uint32_t h = FNV1A_INIT;
    for (int last = 0; last < PM; last++)
        for (int fill = 0; fill < PM; fill++)
            for (int pointer = 0; pointer < PM; pointer++)
            {
                Ring r;
                ring_init(r, PM, ((last - fill) % PM + PM) % PM);
                for (int i = 0; i < fill; i++) ring_store(r);
                const PageClickStep s = pageClickStep(r.lineAnz, PM, r.last, pointer);
                h = fnv1aAdd(h, (uint32_t)s.kind);
                h = fnv1aAdd(h, (uint32_t)s.slot);
                h = fnv1aAdd(h, (uint32_t)s.rank);
                h = fnv1aAdd(h, (uint32_t)s.nextPointer);
            }
    TEST_ASSERT_EQUAL_HEX32(0xAB4F371E, h);
}

// ---- DISP-PAGE-03 ----

static const int WPMAX = 10, WPBROWSE = 4;

static WpBrowseResult wpClick(const Ring &r, const WpBrowseState &st)
{
    return wpBrowseClick(r.lineAnz, r.pageMax, r.last, WPBROWSE, st);
}

void test_first_click_after_arrival_shows_second_newest(void)
{
    Ring r;
    ring_with(r, WPMAX, 7, 3);   // slots 5, 6, 7; newest 7
    WpBrowseState st = { false, true, 7 };
    WpBrowseResult a = wpClick(r, st);
    TEST_ASSERT_FALSE(a.status);
    TEST_ASSERT_EQUAL_INT(6, a.slot);
    TEST_ASSERT_EQUAL_INT(2, a.rank);
    TEST_ASSERT_FALSE(a.next.liveNewest);
    WpBrowseResult b = wpClick(r, a.next);
    TEST_ASSERT_FALSE(b.status);
    TEST_ASSERT_EQUAL_INT(5, b.slot);
    TEST_ASSERT_EQUAL_INT(1, b.rank);
    WpBrowseResult c = wpClick(r, b.next);
    TEST_ASSERT_TRUE(c.status);
    WpBrowseResult d = wpClick(r, c.next);
    TEST_ASSERT_FALSE(d.status);
    TEST_ASSERT_EQUAL_INT(7, d.slot);
    TEST_ASSERT_EQUAL_INT(3, d.rank);   // not live any more
}

void test_single_message_arrival_click_goes_to_status(void)
{
    Ring r;
    ring_with(r, WPMAX, 0, 1);
    WpBrowseState st = { false, true, 0 };
    TEST_ASSERT_TRUE(wpClick(r, st).status);
    TEST_ASSERT_FALSE(wpClick(r, st).next.liveNewest);
}

void test_fresh_arrival_supersedes_pending_status_step(void)
{
    Ring r;
    ring_with(r, WPMAX, 4, 3);
    WpBrowseState st = { true, true, 4 };   // status step left over from the last walk, then an arrival
    const WpBrowseResult a = wpClick(r, st);
    TEST_ASSERT_FALSE(a.status);
    TEST_ASSERT_EQUAL_INT(3, a.slot);
    TEST_ASSERT_EQUAL_INT(2, a.rank);
}

// Fixed click sequences, ten slots, browse window 4: {status, slot, rank, status next, pointer}
struct WpExp { int status, slot, rank, statusStep, pointer; };
struct WpRow { int start, stored, live; WpExp c[7]; };

static const WpRow WPCLICKS[] = {
    { 0, 0, 0, { {1,-1,0,0,9}, {1,-1,0,0,9}, {1,-1,0,0,9}, {1,-1,0,0,9}, {1,-1,0,0,9}, {1,-1,0,0,9}, {1,-1,0,0,9} } },
    { 0, 0, 1, { {1,-1,0,0,9}, {1,-1,0,0,9}, {1,-1,0,0,9}, {1,-1,0,0,9}, {1,-1,0,0,9}, {1,-1,0,0,9}, {1,-1,0,0,9} } },
    { 0, 1, 0, { {0,0,1,1,0}, {1,-1,0,0,0}, {0,0,1,1,0}, {1,-1,0,0,0}, {0,0,1,1,0}, {1,-1,0,0,0}, {0,0,1,1,0} } },
    { 0, 1, 1, { {1,-1,0,0,0}, {0,0,1,1,0}, {1,-1,0,0,0}, {0,0,1,1,0}, {1,-1,0,0,0}, {0,0,1,1,0}, {1,-1,0,0,0} } },
    { 0, 3, 0, { {0,2,3,0,1}, {0,1,2,0,0}, {0,0,1,1,0}, {1,-1,0,0,2}, {0,2,3,0,1}, {0,1,2,0,0}, {0,0,1,1,0} } },
    { 0, 3, 1, { {0,1,2,0,0}, {0,0,1,1,0}, {1,-1,0,0,2}, {0,2,3,0,1}, {0,1,2,0,0}, {0,0,1,1,0}, {1,-1,0,0,2} } },
    { 0, 5, 0, { {0,4,4,0,3}, {0,3,3,0,2}, {0,2,2,0,1}, {0,1,1,1,1}, {1,-1,0,0,4}, {0,4,4,0,3}, {0,3,3,0,2} } },
    { 0, 5, 1, { {0,3,3,0,2}, {0,2,2,0,1}, {0,1,1,1,1}, {1,-1,0,0,4}, {0,4,4,0,3}, {0,3,3,0,2}, {0,2,2,0,1} } },
    { 0, 9, 0, { {0,8,4,0,7}, {0,7,3,0,6}, {0,6,2,0,5}, {0,5,1,1,5}, {1,-1,0,0,8}, {0,8,4,0,7}, {0,7,3,0,6} } },
    { 0, 9, 1, { {0,7,3,0,6}, {0,6,2,0,5}, {0,5,1,1,5}, {1,-1,0,0,8}, {0,8,4,0,7}, {0,7,3,0,6}, {0,6,2,0,5} } },
    { 7, 6, 0, { {0,2,4,0,1}, {0,1,3,0,0}, {0,0,2,0,9}, {0,9,1,1,9}, {1,-1,0,0,2}, {0,2,4,0,1}, {0,1,3,0,0} } },
    { 7, 6, 1, { {0,1,3,0,0}, {0,0,2,0,9}, {0,9,1,1,9}, {1,-1,0,0,2}, {0,2,4,0,1}, {0,1,3,0,0}, {0,0,2,0,9} } },
};

void test_wp_click_sequences(void)
{
    for (const WpRow &row : WPCLICKS)
    {
        Ring r;
        ring_init(r, WPMAX, row.start);
        for (int i = 0; i < row.stored; i++) ring_store(r);
        WpBrowseState st = { false, row.live != 0, ring_newest(r) };
        for (int i = 0; i < 7; i++)
        {
            char msg[64];
            snprintf(msg, sizeof(msg), "start %d, stored %d, live %d, click %d", row.start, row.stored, row.live, i);
            const WpBrowseResult n = wpClick(r, st);
            TEST_ASSERT_EQUAL_INT_MESSAGE(row.c[i].status, n.status, msg);
            TEST_ASSERT_EQUAL_INT_MESSAGE(row.c[i].slot, n.slot, msg);
            TEST_ASSERT_EQUAL_INT_MESSAGE(row.c[i].rank, n.rank, msg);
            TEST_ASSERT_EQUAL_INT_MESSAGE(row.c[i].statusStep, n.next.statusStep, msg);
            TEST_ASSERT_EQUAL_INT_MESSAGE(row.c[i].pointer, n.next.pointer, msg);
            st = n.next;
        }
    }
}

// not live: every fill at every write position with every pointer, with and without a pending status step
void test_wp_not_live_sweep_checksum(void)
{
    uint32_t h = FNV1A_INIT;
    for (int last = 0; last < WPMAX; last++)
        for (int fill = 0; fill < WPMAX; fill++)
            for (int pointer = 0; pointer < WPMAX; pointer++)
                for (int ss = 0; ss < 2; ss++)
                {
                    Ring r;
                    ring_init(r, WPMAX, ((last - fill) % WPMAX + WPMAX) % WPMAX);
                    for (int i = 0; i < fill; i++) ring_store(r);
                    const WpBrowseState st = { ss != 0, false, pointer };
                    const WpBrowseResult n = wpClick(r, st);
                    h = fnv1aAdd(h, n.status);
                    h = fnv1aAdd(h, n.next.statusStep);
                    h = fnv1aAdd(h, (uint32_t)n.next.pointer);
                    h = fnv1aAdd(h, n.next.liveNewest);
                    h = fnv1aAdd(h, (uint32_t)n.slot);
                    h = fnv1aAdd(h, (uint32_t)n.rank);
                }
    TEST_ASSERT_EQUAL_HEX32(0x607F7D49, h);
}

void test_rank_on_arrival(void)
{
    for (int count = 1; count <= 9; count++)
        TEST_ASSERT_EQUAL_INT(count < WPBROWSE ? count : WPBROWSE, wpBrowseShow(count, WPBROWSE));
    // the live counter and the rank of the first click walk agree: newest = wpBrowseShow()
    for (int fill = 1; fill <= 9; fill++)
    {
        Ring r;
        ring_with(r, WPMAX, 3, fill);
        const WpBrowseState st = { false, false, 3 };   // browse from the newest, not live
        TEST_ASSERT_EQUAL_INT(wpBrowseShow(pageRingCount(r.lineAnz, WPMAX, r.last), WPBROWSE), wpClick(r, st).rank);
    }
}

// T114-DARK-01 (#1314, --msgwake off): a message stored while the display stays dark is not on the panel
// (liveNewest false), but its arrival must still cancel a status step left over from the last walk, so the
// first click shows that message (newest, full rank) and not the status page.
static void test_suppressed_arrival_cancels_status_step_and_shows_newest(void)
{
    int lineAnz[WPMAX] = {0};
    for (int i = 0; i < 5; i++) lineAnz[i] = 2;
    const int last = 5;                              // newest slot = 4
    WpBrowseState st = { true, false, 4, true };     // pending status step, suppressed arrival
    const WpBrowseResult r = wpBrowseClick(lineAnz, WPMAX, last, WPBROWSE, st);
    TEST_ASSERT_FALSE_MESSAGE(r.status, "first click after a suppressed arrival went to the status page");
    TEST_ASSERT_EQUAL_INT(4, r.slot);
    TEST_ASSERT_EQUAL_INT(wpBrowseShow(5, WPBROWSE), r.rank);
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_depth_is_stored_count_for_every_ring_position);
    RUN_TEST(test_wrapped_ring_shows_five_of_many);
    RUN_TEST(test_status_page_after_oldest_and_loop);
    RUN_TEST(test_empty_ring_and_boot_pointer);
    RUN_TEST(test_out_of_range_pointer_is_status_never_an_index);
    RUN_TEST(test_click_sequences);
    RUN_TEST(test_click_step_sweep_checksum);
    RUN_TEST(test_first_click_after_arrival_shows_second_newest);
    RUN_TEST(test_single_message_arrival_click_goes_to_status);
    RUN_TEST(test_fresh_arrival_supersedes_pending_status_step);
    RUN_TEST(test_wp_click_sequences);
    RUN_TEST(test_wp_not_live_sweep_checksum);
    RUN_TEST(test_rank_on_arrival);
    RUN_TEST(test_suppressed_arrival_cancels_status_step_and_shows_newest);
    return UNITY_END();
}
