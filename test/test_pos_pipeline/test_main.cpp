// Native tests for the GPS-11 W2 glue (src/pos_pipeline.*).
//
// The stored position (posPipelineStore) and its DDMM.MM on-air text are pinned with fixed values
// per TABLE row. The pipeline with the filter switched off must give the same.
//
//   pio test -e native -f test_pos_pipeline

#include <unity.h>

#include <math.h>
#include <stdio.h>
#include <string.h>

#include <pos_pipeline.h>

void setUp(void)    {}
void tearDown(void) {}

struct Node { double lat, lon; char lat_c, lon_c; };

// PositionToAPRS(bConvPos = true), not host-buildable: the lat/lon part of msg_start
static void aprs_latlon(const Node &n, char *out, size_t sz)
{
    double lat = fabs(n.lat), lon = fabs(n.lon);
    double slatr = 60.0, slonr = 60.0;
    double slat = (int)lat;
    slatr = (lat - slat) * slatr;
    slat = (slat * 100.) + slatr;
    double slon = (int)lon;
    slonr = (lon - slon) * slonr;
    slon = (slon * 100.) + slonr;
    snprintf(out, sz, "%07.2lf%c/%08.2lf%c", slat, n.lat_c, slon, n.lon_c);
}

// input, stored node_lat / node_lon / hemispheres, on-air text
struct In { double lat, lon, slat, slon; char lat_c, lon_c; const char *txt; };

static const In TABLE[] = {
    { 48.1234, 11.5678, 48.1234, 11.5678, 'N', 'E', "4807.40N/01134.07E" },   // typical
    { 48.0, 11.0, 48.0, 11.0, 'N', 'E', "4800.00N/01100.00E" },
    { -33.8688, 151.2093, 33.8688, 151.2093, 'S', 'E', "3352.13S/15112.56E" },   // S/E
    { 40.7128, -74.0060, 40.7128, 74.006, 'N', 'W', "4042.77N/07400.36W" },   // N/W
    { -34.6037, -58.3816, 34.6037, 58.3816, 'S', 'W', "3436.22S/05822.90W" },   // S/W
    { -0.0, -0.0, 0.0, 0.0, 'S', 'W', "0000.00S/00000.00W" },
    { 0.0, 0.0, 0.0, 0.0, 'N', 'E', "0000.00N/00000.00E" },
    { -0.00004, -0.00004, 0.0, 0.0, 'S', 'W', "0000.00S/00000.00W" },   // rounds to -0.0000 but is negative
    { 48.00005, 11.00005, 48.0001, 11.0, 'N', 'E', "4800.01N/01100.00E" },   // 1e-4 rounding edge
    { 48.000049999, 11.000049999, 48.0, 11.0, 'N', 'E', "4800.00N/01100.00E" },
    { 48.00015, 11.00015, 48.0001, 11.0001, 'N', 'E', "4800.01N/01100.01E" },
    { 47.99995, 10.99995, 47.9999, 11.0, 'N', 'E', "4759.99N/01100.00E" },
    { 48.000150001, 11.000149999, 48.0002, 11.0001, 'N', 'E', "4800.01N/01100.01E" },
    { -48.00005, -11.00005, 48.0001, 11.0, 'S', 'W', "4800.01S/01100.00W" },
    { 48.0083333, 11.0083333, 48.0083, 11.0083, 'N', 'E', "4800.50N/01100.50E" },   // 0.5' = 0.01' cell border at 48.0083333
    { 48.00833, 11.00833, 48.0083, 11.0083, 'N', 'E', "4800.50N/01100.50E" },
    { 48.008334, 11.008334, 48.0083, 11.0083, 'N', 'E', "4800.50N/01100.50E" },
    { 48.0083, 11.0083, 48.0083, 11.0083, 'N', 'E', "4800.50N/01100.50E" },
    { 48.00836, 11.00836, 48.0084, 11.0084, 'N', 'E', "4800.50N/01100.50E" },   // next cell
    { 48.016666, 11.016666, 48.0167, 11.0167, 'N', 'E', "4801.00N/01101.00E" },   // 1.0'
    { 48.999999, 11.999999, 49.0, 12.0, 'N', 'E', "4900.00N/01200.00E" },   // carry to the next degree
    { 89.99995, 179.99995, 89.9999, 180.0, 'N', 'E', "8959.99N/18000.00E" },
    { -89.99995, -179.99995, 89.9999, 180.0, 'S', 'W', "8959.99S/18000.00W" },
    { 0.00005, 0.00005, 0.0001, 0.0001, 'N', 'E', "0000.01N/00000.01E" },
};
#define NTABLE (sizeof(TABLE) / sizeof(TABLE[0]))

static void expect_row(const In &w, const Node &n)
{
    TEST_ASSERT_EQUAL_MEMORY(&w.slat, &n.lat, sizeof(double));
    TEST_ASSERT_EQUAL_MEMORY(&w.slon, &n.lon, sizeof(double));
    TEST_ASSERT_EQUAL_CHAR(w.lat_c, n.lat_c);
    TEST_ASSERT_EQUAL_CHAR(w.lon_c, n.lon_c);
    char t[64];
    aprs_latlon(n, t, sizeof(t));
    TEST_ASSERT_EQUAL_STRING(w.txt, t);
}

static Node helper_store(double lat, double lon)
{
    Node n;
    posPipelineStore(lat, lon, &n.lat, &n.lon, &n.lat_c, &n.lon_c);
    return n;
}

void test_helper_stores_the_table(void)
{
    for(size_t i = 0; i < NTABLE; i++)
        expect_row(TABLE[i], helper_store(TABLE[i].lat, TABLE[i].lon));
}

void test_disabled_pipeline_is_bit_identical(void)
{
    struct PosPipeline p;
    memset(&p, 0, sizeof(p));
    posPipelineReset(&p);
    posPipelineSetEnabled(&p, false);
    uint32_t t = 1000;
    for(size_t i = 0; i < NTABLE; i++, t += 3000)
    {
        double ol, oo;
        posPipelineFix(&p, t, TABLE[i].lat, TABLE[i].lon, 1.0f, true, 0.0f, 0.0f, POS_KF_MODE_FIXED, &ol, &oo);
        TEST_ASSERT_EQUAL_MEMORY(&TABLE[i].lat, &ol, sizeof(double));
        TEST_ASSERT_EQUAL_MEMORY(&TABLE[i].lon, &oo, sizeof(double));
        expect_row(TABLE[i], helper_store(ol, oo));
    }
}

void test_zeroed_struct_is_enabled(void)
{
    struct PosPipeline p;
    memset(&p, 0, sizeof(p));
    TEST_ASSERT_TRUE(posPipelineEnabled(&p));
}

// ---- pipeline behaviour ----
static void feed(struct PosPipeline *p, uint32_t t, double lat, double lon, float hdop,
                 enum PosFilterResult *r, double *ol, double *oo, float spd = 0.0f,
                 enum PosFilterMode m = POS_KF_MODE_FIXED)
{
    *r = posPipelineFix(p, t, lat, lon, hdop, true, spd, 0.0f, m, ol, oo);
}

void test_first_call_dt_zero_and_reseed(void)
{
    struct PosPipeline p;
    memset(&p, 0, sizeof(p));
    posPipelineReset(&p);
    enum PosFilterResult r; double ol, oo;
    feed(&p, 5000, 48.1, 11.5, 1.0f, &r, &ol, &oo);
    TEST_ASSERT_EQUAL_INT(POS_KF_RESEED, r);
    TEST_ASSERT_TRUE(p.have_last);
    TEST_ASSERT_EQUAL_UINT32(5000, p.last_ms);
    TEST_ASSERT_TRUE(fabs(ol - 48.1) < 1e-9 && fabs(oo - 11.5) < 1e-9);
}

void test_skip_keeps_timestamp_and_last_output(void)
{
    struct PosPipeline p;
    memset(&p, 0, sizeof(p));
    posPipelineReset(&p);
    enum PosFilterResult r; double ol, oo, sl, so;
    feed(&p, 1000, 48.1, 11.5, 1.0f, &r, &ol, &oo);
    feed(&p, 4000, 48.1, 11.5, 1.0f, &r, &ol, &oo);
    TEST_ASSERT_EQUAL_UINT32(4000, p.last_ms);
    feed(&p, 7000, 49.0, 12.0, 0.0f, &r, &sl, &so);   // hdop 0 -> SKIP
    TEST_ASSERT_EQUAL_INT(POS_KF_SKIP, r);
    TEST_ASSERT_EQUAL_UINT32(4000, p.last_ms);
    TEST_ASSERT_EQUAL_MEMORY(&ol, &sl, sizeof(double));
    TEST_ASSERT_EQUAL_MEMORY(&oo, &so, sizeof(double));
}

void test_skip_before_any_output_returns_raw(void)
{
    struct PosPipeline p;
    memset(&p, 0, sizeof(p));
    posPipelineReset(&p);
    enum PosFilterResult r; double ol, oo;
    feed(&p, 1000, 49.0, 12.0, 0.0f, &r, &ol, &oo);
    TEST_ASSERT_EQUAL_INT(POS_KF_SKIP, r);
    TEST_ASSERT_TRUE((49.0) == (ol));
    TEST_ASSERT_TRUE((12.0) == (oo));
    TEST_ASSERT_FALSE(p.have_last);
}

void test_reject_advances_timestamp(void)
{
    struct PosPipeline p;
    memset(&p, 0, sizeof(p));
    posPipelineReset(&p);
    enum PosFilterResult r; double ol, oo;
    feed(&p, 1000, 48.1, 11.5, 1.0f, &r, &ol, &oo);
    feed(&p, 4000, 48.1, 11.5, 1.0f, &r, &ol, &oo);
    feed(&p, 7000, 48.2, 11.5, 1.0f, &r, &ol, &oo);   // ~11 km away: gated
    TEST_ASSERT_EQUAL_INT(POS_KF_REJECT, r);
    TEST_ASSERT_EQUAL_UINT32(7000, p.last_ms);
    TEST_ASSERT_TRUE(fabs(ol - 48.1) < 1e-3);          // output stays near the old position
}

void test_millis_rollover_dt(void)
{
    // 2 s before the wrap, 1 s after: dt = 3 s, not ~4.29e9 (that would re-seed in TRACK)
    struct PosPipeline p;
    memset(&p, 0, sizeof(p));
    posPipelineReset(&p);
    enum PosFilterResult r; double ol, oo;
    feed(&p, 0xFFFFFFFFu - 1999u, 48.1, 11.5, 1.0f, &r, &ol, &oo, 5.0f, POS_KF_MODE_TRACK);
    feed(&p, 0xFFFFFFFFu - 999u, 48.1, 11.5, 1.0f, &r, &ol, &oo, 5.0f, POS_KF_MODE_TRACK);
    feed(&p, 1000u, 48.1, 11.5, 1.0f, &r, &ol, &oo, 5.0f, POS_KF_MODE_TRACK);
    TEST_ASSERT_EQUAL_INT(POS_KF_OK, r);
    TEST_ASSERT_EQUAL_UINT32(1000, p.last_ms);
}

// stationary FIXED node with a tiny deterministic wobble
static void run_still(struct PosPipeline *p, uint32_t *t, int n, double *ol, double *oo)
{
    enum PosFilterResult r;
    for(int i = 0; i < n; i++, *t += 3000)
    {
        double w = 1e-6 * ((i % 5) - 2);
        feed(p, *t, 48.1 + w, 11.5 - w, 1.0f, &r, ol, oo);
    }
}

void test_hold_active_while_still(void)
{
    struct PosPipeline p;
    memset(&p, 0, sizeof(p));
    posPipelineReset(&p);
    uint32_t t = 1000;
    double ol, oo;
    run_still(&p, &t, 40, &ol, &oo);
    TEST_ASSERT_TRUE(posFilterIsStill(&p.filter));
    TEST_ASSERT_TRUE(p.hold.init);
    double hl = p.hold.lat;
    run_still(&p, &t, 20, &ol, &oo);
    TEST_ASSERT_TRUE((hl) == (ol));     // held cell value
}

void test_hold_released_on_moving_and_reseed(void)
{
    struct PosPipeline p;
    memset(&p, 0, sizeof(p));
    posPipelineReset(&p);
    uint32_t t = 1000;
    double ol, oo;
    enum PosFilterResult r;
    run_still(&p, &t, 40, &ol, &oo);
    TEST_ASSERT_TRUE(p.hold.init);
    // walking: reported speed 1.5 m/s for a while -> still -> moving
    for(int i = 0; i < 20 && posFilterIsStill(&p.filter); i++, t += 3000)
        feed(&p, t, 48.1, 11.5, 1.0f, &r, &ol, &oo, 1.5f);
    TEST_ASSERT_FALSE(posFilterIsStill(&p.filter));
    TEST_ASSERT_EQUAL_UINT16(1, p.filter.n_moving);
    TEST_ASSERT_FALSE(p.hold.init);
    // output is the filtered position while moving
    double fl, fo;
    posFilterGet(&p.filter, &fl, &fo);
    TEST_ASSERT_TRUE((fl) == (ol));
    TEST_ASSERT_TRUE((fo) == (oo));

    // reseed resets the hold: settle still again, then relocate far for > RESEED_MS
    struct PosPipeline q;
    memset(&q, 0, sizeof(q));
    posPipelineReset(&q);
    t = 1000;
    run_still(&q, &t, 40, &ol, &oo);
    TEST_ASSERT_TRUE(q.hold.init);
    for(int i = 0; i < 40; i++, t += 3000)
    {
        feed(&q, t, 49.0, 12.0, 1.0f, &r, &ol, &oo);
        if(r == POS_KF_RESEED) break;
    }
    TEST_ASSERT_EQUAL_INT(POS_KF_RESEED, r);
    // hold was reset and re-seeded by the same call with the new value
    TEST_ASSERT_TRUE(fabs(q.hold.lat - 49.0) < 1e-3);
}

// A Setup save that rewrites the unchanged position keeps the filter; a changed one resets it.
void test_manual_set_resets_only_on_change(void)
{
    struct PosPipeline p;
    memset(&p, 0, sizeof(p));
    double ol, oo;
    posPipelineFix(&p, 1000, 48.1234, 11.5678, 1.0f, true, 0.0f, 0.0f, POS_KF_MODE_FIXED, &ol, &oo);
    TEST_ASSERT_TRUE(p.filter.init);

    posPipelineManualSet(&p, 48.1234, 'N', 11.5678, 'E', 48.1234, 'N', 11.5678, 'E');
    TEST_ASSERT_TRUE(p.filter.init);
    TEST_ASSERT_TRUE(p.have_last);

    posPipelineManualSet(&p, 48.1234, 'N', 11.5678, 'E', 48.1234, 'S', 11.5678, 'E');
    TEST_ASSERT_FALSE(p.filter.init);

    posPipelineFix(&p, 2000, 48.1234, 11.5678, 1.0f, true, 0.0f, 0.0f, POS_KF_MODE_FIXED, &ol, &oo);
    posPipelineManualSet(&p, 48.1234, 'N', 11.5678, 'E', 48.1234, 'N', 11.5679, 'E');
    TEST_ASSERT_FALSE(p.filter.init);
}

void test_disable_and_reset_semantics(void)
{
    struct PosPipeline p;
    memset(&p, 0, sizeof(p));
    posPipelineReset(&p);
    uint32_t t = 1000;
    double ol, oo;
    run_still(&p, &t, 10, &ol, &oo);
    TEST_ASSERT_TRUE(p.filter.init);
    posPipelineSetEnabled(&p, true);          // no change: no reset
    TEST_ASSERT_TRUE(p.filter.init);
    posPipelineSetEnabled(&p, false);
    TEST_ASSERT_FALSE(p.filter.init);
    TEST_ASSERT_FALSE(p.hold.init);
    TEST_ASSERT_FALSE(p.have_last);
    posPipelineSetEnabled(&p, true);
    run_still(&p, &t, 3, &ol, &oo);
    posPipelineReset(&p);
    TEST_ASSERT_TRUE(posPipelineEnabled(&p)); // reset keeps the switch
    TEST_ASSERT_FALSE(p.filter.init);
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_helper_stores_the_table);
    RUN_TEST(test_disabled_pipeline_is_bit_identical);
    RUN_TEST(test_zeroed_struct_is_enabled);
    RUN_TEST(test_first_call_dt_zero_and_reseed);
    RUN_TEST(test_skip_keeps_timestamp_and_last_output);
    RUN_TEST(test_skip_before_any_output_returns_raw);
    RUN_TEST(test_reject_advances_timestamp);
    RUN_TEST(test_millis_rollover_dt);
    RUN_TEST(test_hold_active_while_still);
    RUN_TEST(test_hold_released_on_moving_and_reseed);
    RUN_TEST(test_disable_and_reset_semantics);
    RUN_TEST(test_manual_set_resets_only_on_change);
    return UNITY_END();
}
