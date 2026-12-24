// Operator steps: key codes into the real keypad_loop(), touches into LVGL's
// pointer input device. Included after the unit under test, so cases may look at
// its static objects.
#pragma once
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "Adafruit_TCA8418.h"
#include "display_sleep.h"

bool deckproTouchSwallowed(bool touched);   // tdeck_pro_refresh.cpp

#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);           \
            exit(1);                                                         \
        }                                                                    \
    } while (0)

// TCA8418 key numbers: a press is 129..163, the release of the same key 1..35
// K_1 is the W key, which gives '1' on the SYM layer
enum Key { K_I = 3, K_T = 6, K_R = 7, K_E = 8, K_1 = 9, K_BACKSPACE = 11, K_L = 12, K_H = 15, K_ALT = 30, K_CAP = 35 };

static lv_point_t s_touch;
static bool s_touch_down;

static void run_loop()
{
    for (int i = 0; i < 5; i++) {
        mc_test_clock_ms += 50;
        lv_task_handler();
        keypad_loop();
        displayOffTick();               // as esp32loop()
    }
}

static void key(Key k)
{
    g_keys.push_back(128 + k);
    g_keys.push_back(k);
    run_loop();
}

static void alt_key(Key k)  // ALT held while k is pressed
{
    g_keys.push_back(128 + K_ALT);
    g_keys.push_back(128 + k);
    g_keys.push_back(k);
    g_keys.push_back(K_ALT);
    run_loop();
}

static int screen_id() { return scr_mgr_get_top_id(); }
static int screen_count() { return lv_disp_get_default()->screen_cnt; }

static void tap(lv_obj_t *obj)
{
    lv_obj_update_layout(lv_scr_act());
    lv_area_t a;
    lv_obj_get_coords(obj, &a);
    for (lv_obj_t *p = lv_obj_get_parent(obj); p && !lv_obj_has_flag(p, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
         p = lv_obj_get_parent(p)) {
        lv_area_t b;
        lv_obj_get_coords(p, &b);
        if (b.x1 > a.x1) a.x1 = b.x1;
        if (b.y1 > a.y1) a.y1 = b.y1;
        if (b.x2 < a.x2) a.x2 = b.x2;
        if (b.y2 < a.y2) a.y2 = b.y2;
    }
    s_touch.x = (a.x1 + a.x2) / 2;
    s_touch.y = (a.y1 + a.y2) / 2;
    s_touch_down = true;
    run_loop();
    s_touch_down = false;
    run_loop();
}

static lv_obj_t *find_label(lv_obj_t *o, const char *text)
{
    if (lv_obj_check_type(o, &lv_label_class) && !strcmp(lv_label_get_text(o), text))
        return o;
    for (uint32_t i = 0; i < lv_obj_get_child_cnt(o); i++)
        if (lv_obj_t *x = find_label(lv_obj_get_child(o, i), text))
            return x;
    return nullptr;
}

static lv_obj_t *button_of(const char *text)
{
    lv_obj_t *label = find_label(lv_scr_act(), text);
    if (!label) {
        printf("FAIL: no '%s' on screen %d\n", text, screen_id());
        exit(1);
    }
    return lv_obj_get_parent(label);
}

static void menu(const char *name)  // tap a menu icon
{
    CHECK(screen_id() == SCREEN0_ID);
    tap(button_of(name));
    CHECK(screen_id() != SCREEN0_ID);
}

static void back()  // tap the arrow in the head line
{
    int from = screen_id();
    tap(button_of(LV_SYMBOL_LEFT));
    CHECK(screen_id() != from);
}

static void rig_init()
{
    snprintf(meshcom_settings.node_call, sizeof(meshcom_settings.node_call), "DK5EN");
    meshcom_settings.node_lat_c = 'N';
    meshcom_settings.node_lon_c = 'E';
    meshcom_settings.node_lat = 48.1;
    meshcom_settings.node_lon = 11.5;

    lv_init();
    static lv_disp_draw_buf_t draw_buf;
    static lv_color_t pixels[240 * 320];
    lv_disp_draw_buf_init(&draw_buf, pixels, nullptr, 240 * 320);
    static lv_disp_drv_t disp;
    lv_disp_drv_init(&disp);
    disp.hor_res = 240;
    disp.ver_res = 320;
    disp.draw_buf = &draw_buf;
    disp.flush_cb = [](lv_disp_drv_t *d, const lv_area_t *, lv_color_t *) { lv_disp_flush_ready(d); };
    lv_disp_drv_register(&disp);
    static lv_indev_drv_t indev;
    lv_indev_drv_init(&indev);
    indev.type = LV_INDEV_TYPE_POINTER;
    indev.read_cb = [](lv_indev_drv_t *, lv_indev_data_t *d) {
        d->point = s_touch;
        const bool swallowed = deckproTouchSwallowed(s_touch_down);   // as touchpad_read()
        d->state = s_touch_down && !swallowed ? LV_INDEV_STATE_PR : LV_INDEV_STATE_REL;
    };
    lv_indev_drv_register(&indev);

    ui_deckpro_entry();
    run_loop();
}
