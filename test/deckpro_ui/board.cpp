// Board and firmware functions the T-Deck Pro screens call, reduced to what the
// cases observe: sent texts, commands, saves.
#include "Arduino.h"
#include "board.h"
#include <GxEPD2_BW.h>
#include "node_position.h"

extern "C" uint32_t lvhost_millis() { return mc_test_clock_ms; }

s_meshcom_settings meshcom_settings;
NbrMatrix nbrMatrix;
bool bDisplayCont, bDisplayTrack, bGPSON, bWEBSERVER, bWIFIAP, bMESH = true, bNoMSGtoALL, posinfo_fix, bTDECKDEBUG;
float fposinfo_hdop;
uint32_t posinfo_age, posinfo_satcount;
double posinfo_direction, posinfo_distance, posinfo_last_direction;
unsigned long posinfo_interval, posinfo_timer;
String strOldLine;
uint8_t *decodebuffer;                                                  // tdeck_pro.cpp
GxEPD2_BW<GxEPD2_310_GDEQ031T10, GxEPD2_310_GDEQ031T10::HEIGHT> display;

bool bDisplayOff, bDisplayIsOff;                                         // loop_functions.cpp
unsigned long DisplayOffWait;
void displayBlankFrame() {}                                              // "#C" draws nothing on this board

int g_send_result = 0;
std::string g_sent, g_cmds;
int g_saves;
std::vector<NbrMhView> g_mh;
unsigned long g_unix_clock;

// same text handling as TDeck_pro_lora_disp()
void board_receive(const char *text)
{
    strOldLine = String(text) + "\n" + strOldLine;
    if (strOldLine.length() > 600)
        strOldLine = strOldLine.substring(0, 400);
    ui_lora_disp(strOldLine);
}

int sendLongText(const char *t, size_t n, unsigned int *, uint8_t *)
{
    g_sent.assign(t, n);
    board_receive(g_send_result ? "node QRT NOT SENT" : g_sent.c_str());
    return g_send_result;
}

extern "C" {
void ui_disp_full_refr() {}
int ui_input_get_touch_coord(int *x, int *y) { *x = *y = 0; return 0; }
void ui_input_set_keypay_flag() { keypad_set_flag(); }
void ui_input_set_keypay_layer(int layer) { keypad_set_layer(layer); }
bool ui_battery_27220_get_input() { return false; }
bool ui_battery_27220_get_charge_finish() { return false; }
uint16_t ui_battery_27220_get_status() { return 0; }
uint16_t ui_battery_27220_get_voltage() { return 0; }
int16_t ui_battery_27220_get_current() { return 0; }
uint16_t ui_battery_27220_get_temperature() { return 0; }
uint16_t ui_battery_27220_get_full_capacity() { return 0; }
uint16_t ui_battery_27220_get_remain_capacity() { return 0; }
uint16_t ui_battery_27220_get_percent() { return 50; }
uint16_t ui_battery_27220_get_health() { return 0; }
const char *ui_battert_27220_get_percent_level() { return "x"; }
void ui_gps_task_suspend() {}
void ui_gps_task_resume() {}
void ui_gps_get_coord(double *a, double *b, double *c) { *a = *b = *c = 0; }
void ui_gps_get_data(uint16_t *a, uint8_t *b, uint8_t *c) { *a = *b = *c = 0; }
void ui_gps_get_time(uint8_t *a, uint8_t *b, uint8_t *c) { *a = *b = *c = 0; }
void ui_gps_get_satellites(uint32_t *a, int *b) { *a = 0; *b = 0; }
void ui_gps_get_speed(double *a) { *a = 0; }
#define SETTING_STUB(n)                                \
    void ui_setting_set_##n(bool) {}                   \
    bool ui_setting_get_##n() { return false; }
SETTING_STUB(keypad_light)
SETTING_STUB(motor_status)
SETTING_STUB(gps_status)
SETTING_STUB(lora_status)
SETTING_STUB(gyro_status)
SETTING_STUB(a7682_status)
const char *ui_setting_get_sf_ver() { return "a"; }
const char *ui_setting_get_hd_ver() { return "b"; }
bool ui_wifi_get_scan_info(ui_wifi_scan_info_t *list, int n) { memset(list, 0, n * sizeof *list); return true; }
void ui_wifi_scan_delete() {}
}

unsigned long getUnixClock() { return g_unix_clock; }
String convertUNIXtoString(uint32_t t)
{
    char b[24];
    snprintf(b, sizeof(b), "2026-12-24 %02u:%02u:00", (unsigned)(t / 3600 % 24), (unsigned)(t / 60 % 60));
    return String(b);
}
void setMsgOrigin(MsgOrigin) {}
void commandAction(char *c, bool)
{
    g_cmds += c; g_cmds += "|";
    if (!strncmp(c, "--webserver ", 12))    // as cmdWebserverOn(): needs a WiFi name
        bWEBSERVER = !strcmp(c + 12, "on") && strlen(meshcom_settings.node_ssid) >= 3;
}
void save_settings() { g_saves++; }
bool nodeSetLat(double v) { return nodeLatSplit(v, meshcom_settings.node_lat, meshcom_settings.node_lat_c); }
bool nodeSetLon(double v) { return nodeLonSplit(v, meshcom_settings.node_lon, meshcom_settings.node_lon_c); }
void esp32SetBleEnabled(bool) {}
void tdeckProGpsSkyCreate(lv_obj_t *, lv_obj_t *) {}
void tdeckProGpsSkyRefresh() {}
size_t charset_utf8_safe_truncate(const char *, size_t len, size_t max) { return len < max ? len : max; }
bool nbrMhGet(const NbrMatrix &, int i, uint16_t, NbrMhView *out)
{
    if (i < 0 || i >= (int)g_mh.size() || !g_mh[i].call[0])     // no call: no MHeard row
        return false;
    *out = g_mh[i];
    return true;
}
int nbrMhRows(const NbrMatrix &, uint16_t, uint16_t, uint8_t *idx, int max)
{
    for (int i = 0; i < (int)g_mh.size() && i < max; i++)
        idx[i] = (uint8_t)i;
    return (int)g_mh.size();
}
const char *nbrPayloadTypeName(char plt) { return plt == ':' ? "TXT" : "???"; }
const char *nbrHardwareName(uint8_t hw) { return hw ? "TBEAM" : ""; }
