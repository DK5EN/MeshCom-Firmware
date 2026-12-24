// GPS sky view (src/ui_common/ui_sky.cpp) through the real T-Deck Pro page and LVGL, see run.sh.
#include <lvgl.h>
#include <TinyGPS++.h>
#include <stdio.h>
#include <string.h>
#include "gps_skyplot.h"
#include "tdeck_pro_gps_sky.h"

static uint32_t s_now = 10000;
extern "C" uint32_t millis(void) { return s_now; }
TinyGPSPlus gps = {{true, 7000}};
static uint8_t s_fix = 1;
void ui_gps_get_fix(uint8_t *fix) { *fix = s_fix; }

static int s_failed = 0;
#define CHECK(c) do { if(!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); s_failed = 1; } } while(0)

static void flush(lv_disp_drv_t *drv, const lv_area_t *, lv_color_t *) { lv_disp_flush_ready(drv); }

static void display_init()
{
    static lv_color_t buf[240 * 320];
    static lv_disp_draw_buf_t draw;
    static lv_disp_drv_t drv;
    lv_init();
    lv_disp_draw_buf_init(&draw, buf, NULL, 240 * 320);
    lv_disp_drv_init(&drv);
    drv.hor_res = 240;
    drv.ver_res = 320;
    drv.draw_buf = &draw;
    drv.flush_cb = flush;
    lv_disp_drv_register(&drv);
}

// one GSV sentence with its checksum; fields = "prn,elev,az,snr" per satellite
static void feed(int count, const char *fields)
{
    char body[120], line[130];
    snprintf(body, sizeof(body), "GPGSV,1,1,%02d,%s", count, fields);
    unsigned char cs = 0;
    for(const char *p = body; *p; p++)
        cs ^= (unsigned char)*p;
    snprintf(line, sizeof(line), "$%s*%02X", body, cs);
    CHECK(gpsSkyParseLine(line, s_now));
}

static lv_obj_t *s_screen, *s_text_view;

static void dump(lv_obj_t *o, int depth)
{
    lv_area_t a;
    lv_obj_get_coords(o, &a);
    printf("%*s%d,%d %dx%d hidden=%d radius=%d bg=%d/%d border=%d/%d/%d text=%d", depth * 2, "",
           a.x1, a.y1, a.x2 - a.x1 + 1, a.y2 - a.y1 + 1, lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN),
           lv_obj_get_style_radius(o, 0), lv_obj_get_style_bg_opa(o, 0), lv_obj_get_style_bg_color(o, 0).full,
           lv_obj_get_style_border_width(o, 0), lv_obj_get_style_border_opa(o, 0),
           lv_obj_get_style_border_color(o, 0).full, lv_obj_get_style_text_color(o, 0).full);
    if(lv_obj_check_type(o, &lv_label_class))
        printf(" line=%d '%s'", lv_obj_get_style_text_font(o, 0)->line_height, lv_label_get_text(o));
    printf("\n");
    for(uint32_t i = 0; i < lv_obj_get_child_cnt(o); i++)
        dump(lv_obj_get_child(o, i), depth + 1);
}

static void show(const char *step, bool print)
{
    lv_obj_update_layout(s_screen);
    if(print)
    {
        printf("== %s\n", step);
        dump(s_screen, 0);
    }
}

int main(int argc, char **argv)
{
    const bool print = argc > 1 && strcmp(argv[1], "dump") == 0;
    display_init();
    s_screen = lv_scr_act();
    s_text_view = lv_obj_create(s_screen);
    tdeckProGpsSkyCreate(s_screen, s_text_view);
    show("created", print);

    // screen: text view, card, info, button. card: 3 rings, 4 letters, the dots
    lv_obj_t *card = lv_obj_get_child(s_screen, 1);
    lv_obj_t *info = lv_obj_get_child(s_screen, 2);
    lv_obj_t *btn = lv_obj_get_child(s_screen, 3);
    CHECK(lv_obj_get_child_cnt(card) == 7 + GPS_SKY_MAX_SATS);
    const int radius[3] = {88, 58, 29};
    for(int i = 0; i < 3; i++)
    {
        lv_obj_t *r = lv_obj_get_child(card, i);
        CHECK(lv_obj_get_x(r) == 120 - radius[i] && lv_obj_get_y(r) == 112 - radius[i]);
        CHECK(lv_obj_get_width(r) == 2 * radius[i] && lv_obj_get_height(r) == 2 * radius[i]);
    }
    const char *letters[4] = {"N", "S", "W", "E"};
    for(int i = 0; i < 4; i++)
        CHECK(strcmp(lv_label_get_text(lv_obj_get_child(card, 3 + i)), letters[i]) == 0);
    lv_obj_t *dot[5];
    for(int i = 0; i < 5; i++)
        dot[i] = lv_obj_get_child(card, 7 + i);
    CHECK(lv_obj_has_flag(s_text_view, LV_OBJ_FLAG_HIDDEN));

    // zenith strong, north horizon middle, weak, not tracked, one without elevation
    feed(4, "01,90,000,40,02,00,000,25,03,45,090,10,04,30,180,");
    feed(1, "05,,200,30");
    tdeckProGpsSkyRefresh();
    show("satellites", print);
    struct { int x, y, size; bool filled; } want[4] = {
        {120, 112, 10, true}, {120, 24, 6, true}, {164, 112, 8, false}, {120, 171, 4, false}};
    for(int i = 0; i < 4; i++)
    {
        CHECK(!lv_obj_has_flag(dot[i], LV_OBJ_FLAG_HIDDEN));
        CHECK(lv_obj_get_width(dot[i]) == want[i].size && lv_obj_get_height(dot[i]) == want[i].size);
        CHECK(lv_obj_get_x(dot[i]) == want[i].x - want[i].size / 2);
        CHECK(lv_obj_get_y(dot[i]) == want[i].y - want[i].size / 2);
        CHECK(lv_obj_get_style_bg_opa(dot[i], 0) == (want[i].filled ? LV_OPA_COVER : LV_OPA_TRANSP));
        CHECK(lv_obj_get_style_border_width(dot[i], 0) == (want[i].filled ? 0 : 1));
    }
    CHECK(lv_obj_has_flag(dot[4], LV_OBJ_FLAG_HIDDEN));   // no elevation
    CHECK(strcmp(lv_label_get_text(info), "SAT 5\nAGE   7s") == 0);

    // no fix: text changes, the unchanged sky is not drawn again
    s_fix = 0;
    lv_obj_add_flag(dot[0], LV_OBJ_FLAG_HIDDEN);
    tdeckProGpsSkyRefresh();
    CHECK(strcmp(lv_label_get_text(info), "SAT 5\nAGE   --s") == 0);
    CHECK(lv_obj_has_flag(dot[0], LV_OBJ_FLAG_HIDDEN));

    // text view and back forces a redraw
    lv_obj_add_state(btn, LV_STATE_CHECKED);
    lv_event_send(btn, LV_EVENT_VALUE_CHANGED, NULL);
    show("text view", print);
    CHECK(lv_obj_has_flag(card, LV_OBJ_FLAG_HIDDEN) && lv_obj_has_flag(info, LV_OBJ_FLAG_HIDDEN));
    lv_obj_clear_state(btn, LV_STATE_CHECKED);
    lv_event_send(btn, LV_EVENT_VALUE_CHANGED, NULL);
    CHECK(!lv_obj_has_flag(dot[0], LV_OBJ_FLAG_HIDDEN));

    // all satellites gone: dots hidden
    s_now += GPS_SKY_FRESH_MS + 1000;
    tdeckProGpsSkyRefresh();
    show("gone", print);
    for(int i = 0; i < 5; i++)
        CHECK(lv_obj_has_flag(dot[i], LV_OBJ_FLAG_HIDDEN));
    CHECK(strncmp(lv_label_get_text(info), "SAT 0\n", 6) == 0);

    // the screen is left and entered again: the new objects are filled
    lv_obj_clean(s_screen);
    s_text_view = lv_obj_create(s_screen);
    tdeckProGpsSkyCreate(s_screen, s_text_view);
    feed(1, "01,90,000,40");
    tdeckProGpsSkyRefresh();
    show("rebuilt", print);
    CHECK(!lv_obj_has_flag(lv_obj_get_child(lv_obj_get_child(s_screen, 1), 7), LV_OBJ_FLAG_HIDDEN));

    printf(s_failed ? "FAIL ui_sky\n" : "PASS ui_sky\n");
    return s_failed;
}
