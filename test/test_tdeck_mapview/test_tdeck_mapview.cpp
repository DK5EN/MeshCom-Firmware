// TD-38: T-Deck SD map default view helpers (src/t-deck/tdeck_mapview.h).
#include <unity.h>
#include <cmath>
#include "t-deck/tdeck_mapview.h"

struct TileSet { int only_zoom; int probes; int lowest_probed; };

static bool tile_exists_only(int zoom, void *ctx)
{
    TileSet *t = (TileSet *)ctx;
    t->probes++;
    if (zoom < t->lowest_probed) t->lowest_probed = zoom;
    return zoom == t->only_zoom;
}

// A map set whose tiles exist at zooms <= max_zoom at the probed centre.
struct TilesUpTo { int max_zoom; int probes; };

static bool tile_exists_upto(int zoom, void *ctx)
{
    TilesUpTo *t = (TilesUpTo *)ctx;
    t->probes++;
    return zoom <= t->max_zoom;
}

// Munich, 294 px viewport (the T-Deck map tab).
static const double LAT = 48.14, LON = 11.58;
static const int VIEW_PX = 294;

static int compose(MapZoomState *s, int set_min, int set_max, int max_zoom_present)
{
    TilesUpTo t = {max_zoom_present, 0};
    return mapviewCompose(s, LAT, LON, VIEW_PX, set_min, set_max, tile_exists_upto, &t);
}

void setUp(void) {}
void tearDown(void) {}

// Regression (a): a tile that is missing at the user's zoom lowers only the
// composed zoom. Compose with only z5 present, then with z9 present: the user's
// zoom 9 is still there and the view is 9 again (the old code overwrote the
// user zoom with 5 and stayed at 5).
void test_fallback_does_not_overwrite_user_zoom(void)
{
    MapZoomState s = {9, 9, false};
    TEST_ASSERT_EQUAL_INT(5, compose(&s, 5, 12, 5));
    TEST_ASSERT_EQUAL_INT(9, s.user);
    TEST_ASSERT_EQUAL_INT(5, s.view);
    TEST_ASSERT_EQUAL_INT(9, compose(&s, 5, 12, 9));
    TEST_ASSERT_EQUAL_INT(9, s.user);
    TEST_ASSERT_EQUAL_INT(9, s.view);
}

// Regression (b): a 0/0 centre composes nothing and touches no state, so the
// 50 km default is still pending for the first real centre.
void test_null_position_is_never_composed(void)
{
    MapZoomState s = {8, 8, true};
    TilesUpTo t = {20, 0};
    TEST_ASSERT_EQUAL_INT(-1, mapviewCompose(&s, 0.0, 0.0, VIEW_PX, 3, 12, tile_exists_upto, &t));
    TEST_ASSERT_EQUAL_INT(0, t.probes);      // no tile probed (nothing "found" at 0/0)
    TEST_ASSERT_EQUAL_INT(8, s.user);
    TEST_ASSERT_EQUAL_INT(8, s.view);
    TEST_ASSERT_TRUE(s.unset);
    TEST_ASSERT_EQUAL_INT(9, compose(&s, 3, 12, 20));   // first real centre: 50 km default
    TEST_ASSERT_FALSE(s.unset);
}

// Regression (c): zoom-out while a fallback is shown (user 12, view 9) steps
// from the shown zoom: the next compose shows 8, the key is not dead.
void test_zoom_out_from_fallback_view(void)
{
    MapZoomState s = {12, 12, false};
    TEST_ASSERT_EQUAL_INT(9, compose(&s, 5, 14, 9));
    TEST_ASSERT_EQUAL_INT(12, s.user);
    mapviewZoomStep(&s, -1, 5, 14);
    TEST_ASSERT_EQUAL_INT(8, s.user);
    TEST_ASSERT_EQUAL_INT(8, compose(&s, 5, 14, 9));
    // zoom-in from the fallback view goes one above the shown zoom, not one above the stale user zoom
    s = (MapZoomState){12, 12, false};
    compose(&s, 5, 14, 9);
    mapviewZoomStep(&s, +1, 5, 14);
    TEST_ASSERT_EQUAL_INT(10, s.user);
    TEST_ASSERT_EQUAL_INT(9, compose(&s, 5, 14, 9));   // nothing deeper exists: view stays
}

// Regression (d): switching to a set with max zoom 8 composes at 8 and keeps
// the user's zoom 12 (one saved zoom for all sets); switching back shows 12.
void test_set_switch_keeps_user_zoom(void)
{
    MapZoomState s = {12, 12, false};
    TEST_ASSERT_EQUAL_INT(8, compose(&s, 3, 8, 20));
    TEST_ASSERT_EQUAL_INT(12, s.user);
    TEST_ASSERT_EQUAL_INT(8, s.view);
    TEST_ASSERT_EQUAL_INT(12, compose(&s, 3, 16, 20));
    TEST_ASSERT_EQUAL_INT(12, s.user);
}

void test_zoom_step_clamps_to_set(void)
{
    MapZoomState s = {8, 8, false};
    mapviewZoomStep(&s, +1, 3, 8);
    TEST_ASSERT_EQUAL_INT(8, s.user);        // at the set maximum
    s = (MapZoomState){3, 3, false};
    mapviewZoomStep(&s, -1, 3, 8);
    TEST_ASSERT_EQUAL_INT(3, s.user);        // at the set minimum
    s = (MapZoomState){2, 5, false};         // user below the set's range, shown 5
    mapviewZoomStep(&s, +1, 5, 9);
    TEST_ASSERT_EQUAL_INT(6, s.user);
}

void test_no_tile_at_all(void)
{
    MapZoomState s = {9, 9, false};
    TEST_ASSERT_EQUAL_INT(-1, compose(&s, 5, 12, 4));   // set starts at 5, tiles only up to 4
    TEST_ASSERT_EQUAL_INT(9, s.user);
    TEST_ASSERT_EQUAL_INT(9, s.view);
}

// No tile at any zoom: the shown zoom (and with it the origin of the image
// still on screen) must stay as it was, even when the user zoom differs.
void test_no_tile_keeps_view_zoom(void)
{
    MapZoomState s = {12, 9, false};
    TEST_ASSERT_EQUAL_INT(-1, compose(&s, 5, 14, 4));   // tiles only up to 4, set starts at 5
    TEST_ASSERT_EQUAL_INT(12, s.user);
    TEST_ASSERT_EQUAL_INT(9, s.view);
}

void test_fallback_stops_at_set_minimum(void)
{
    TileSet t = {-1, 0, 99};   // no tile at all
    int compose = mapviewFallbackZoom(9, 5, tile_exists_only, &t);
    TEST_ASSERT_EQUAL_INT(-1, compose);
    TEST_ASSERT_EQUAL_INT(5, t.lowest_probed);
    TEST_ASSERT_EQUAL_INT(5, t.probes);   // 9,8,7,6,5
}

void test_fallback_exact_zoom(void)
{
    TileSet t = {9, 0, 99};
    TEST_ASSERT_EQUAL_INT(9, mapviewFallbackZoom(9, 5, tile_exists_only, &t));
    TEST_ASSERT_EQUAL_INT(1, t.probes);
}

void test_zoom_for_width(void)
{
    TEST_ASSERT_EQUAL_INT(9, mapviewZoomForWidth(48.0, 294, 50000.0, 0, 20));
    TEST_ASSERT_EQUAL_INT(7, mapviewZoomForWidth(48.0, 294, 50000.0, 0, 7));    // clamp max
    TEST_ASSERT_EQUAL_INT(11, mapviewZoomForWidth(48.0, 294, 50000.0, 11, 20)); // clamp min
    TEST_ASSERT_EQUAL_INT(3, mapviewClampZoom(1, 3, 8));
    TEST_ASSERT_EQUAL_INT(8, mapviewClampZoom(12, 3, 8));
}

void test_centre_chain(void)
{
    double la = 0, lo = 0;
    TEST_ASSERT_TRUE(mapviewPickCentre(true, 1, 2, true, 3, 4, true, 5, 6, &la, &lo));
    TEST_ASSERT_TRUE(la == 1); TEST_ASSERT_TRUE(lo == 2);
    TEST_ASSERT_TRUE(mapviewPickCentre(false, 1, 2, true, 3, 4, true, 5, 6, &la, &lo));
    TEST_ASSERT_TRUE(la == 3); TEST_ASSERT_TRUE(lo == 4);
    TEST_ASSERT_TRUE(mapviewPickCentre(false, 1, 2, false, 3, 4, true, 5, 6, &la, &lo));
    TEST_ASSERT_TRUE(la == 5); TEST_ASSERT_TRUE(lo == 6);
    la = 42; lo = 42;
    TEST_ASSERT_FALSE(mapviewPickCentre(false, 1, 2, false, 3, 4, false, 5, 6, &la, &lo));
    TEST_ASSERT_TRUE(la == 42);   // untouched: no 0/0 compose
}

void test_record_valid(void)
{
    MapViewRecord r = {MAPVIEW_REC_VERSION, 9, 48.1, 11.5};
    TEST_ASSERT_TRUE(mapviewRecordValid(r));
    MapViewRecord b = r; b.version = 0;       TEST_ASSERT_FALSE(mapviewRecordValid(b));
    b = r; b.zoom = -1;                       TEST_ASSERT_FALSE(mapviewRecordValid(b));
    b = r; b.zoom = 21;                       TEST_ASSERT_FALSE(mapviewRecordValid(b));
    b = r; b.lat = 85.5;                      TEST_ASSERT_FALSE(mapviewRecordValid(b));
    b = r; b.lon = -180.5;                    TEST_ASSERT_FALSE(mapviewRecordValid(b));
    b = r; b.lat = NAN;                       TEST_ASSERT_FALSE(mapviewRecordValid(b));
    b = r; b.lon = NAN;                       TEST_ASSERT_FALSE(mapviewRecordValid(b));
    b = r; b.lat = 0.0;  b.lon = 0.0;         TEST_ASSERT_FALSE(mapviewRecordValid(b));   // no position
    b = r; b.lat = 0.0004; b.lon = -0.0004;   TEST_ASSERT_FALSE(mapviewRecordValid(b));   // near 0/0
    b = r; b.lat = 0.0; b.lon = 11.5;         TEST_ASSERT_TRUE(mapviewRecordValid(b));    // equator is a place
}

void test_debounce(void)
{
    TEST_ASSERT_FALSE(mapviewShouldWrite(false, 100000, 0, 5000, true));   // unchanged: never
    TEST_ASSERT_FALSE(mapviewShouldWrite(true, 1000, 0, 5000, false));     // still within quiet time
    TEST_ASSERT_TRUE(mapviewShouldWrite(true, 5000, 0, 5000, false));
    TEST_ASSERT_TRUE(mapviewShouldWrite(true, 10, 0, 5000, true));         // force
    TEST_ASSERT_FALSE(mapviewShouldWrite(true, 100, 4294967000u, 5000, false)); // millis wrap
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_fallback_does_not_overwrite_user_zoom);
    RUN_TEST(test_null_position_is_never_composed);
    RUN_TEST(test_zoom_out_from_fallback_view);
    RUN_TEST(test_set_switch_keeps_user_zoom);
    RUN_TEST(test_zoom_step_clamps_to_set);
    RUN_TEST(test_no_tile_at_all);
    RUN_TEST(test_no_tile_keeps_view_zoom);
    RUN_TEST(test_fallback_stops_at_set_minimum);
    RUN_TEST(test_fallback_exact_zoom);
    RUN_TEST(test_zoom_for_width);
    RUN_TEST(test_centre_chain);
    RUN_TEST(test_record_valid);
    RUN_TEST(test_debounce);
    return UNITY_END();
}
