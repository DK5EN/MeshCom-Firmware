// Stubs of the command golden rig. The generated part logs every call; this file holds what needs behaviour.
#include "rig.h"

#include <cstdarg>
#include <ctime>
#include <vector>

#include <configuration.h>
#include <loop_functions.h>
#include <loop_functions_extern.h>
#include <printfdeb_functions.h>
#include <clock.h>
#include <TinyGPSPlus.h>
#include <U8g2lib.h>
#include <mc_board_id.h>
#include <rtc_functions.h>
#include <extudp_functions.h>
#include <nbr_views.h>
#include <batt_charge.h>
#include <ntp_async.h>
extern BattChargeInfo global_batt_charge;
#if defined(ESP32)
#include <esp32/fw_update_net.h>
#endif
#if defined(ESP32)
#include <net_console.h>
#endif

// ------------------------------------------------------------------ event log

static std::string s_log, s_chan;

const std::string &rigLog() { return s_log; }
void rigLogClear() { s_log.clear(); s_chan.clear(); }

static void endText()
{
    if (!s_chan.empty() && !s_log.empty() && s_log.back() != '\n')
        s_log += "\\\n";   // text without a line end
    s_chan.clear();
}

void rigText(const char *channel, const char *text, size_t len)
{
    if (s_chan != channel)
    {
        endText();
        s_chan = channel;
    }
    for (size_t i = 0; i < len; i++)
    {
        if (s_log.empty() || s_log.back() == '\n')
            s_log += std::string("  ") + channel + "| ";
        const unsigned char c = (unsigned char)text[i];
        if (c == '\n' || c >= 0x20)
            s_log += (char)c;
        else
        {
            char b[8];
            snprintf(b, sizeof(b), "\\x%02x", c);
            s_log += b;
        }
    }
}

void rigEvent(const char *fmt, ...)
{
    endText();
    char b[2048];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof(b), fmt, ap);
    va_end(ap);
    s_log += std::string("  ") + b + "\n";
}

// -------------------------------------------------------------- return values

bool g_rigBoolDefault = false;
std::map<std::string, double> g_rigReturns;

// ------------------------------------------------------------------- printing

static void out(const char *s) { rigText("out", s ? s : "", s ? strlen(s) : 0); }
int printdeb(const char *b) { out(b); return 0; }
int printlndeb(const char *b) { out(b); out("\n"); return 0; }
int printdeb(int v) { return printdeb(std::to_string(v).c_str()); }
int printlndeb(int v) { return printlndeb(std::to_string(v).c_str()); }
int printdeb(unsigned int v) { return printdeb(std::to_string(v).c_str()); }
int printdeb(short v) { return printdeb((int)v); }
int printdeb(unsigned char v) { return printdeb((int)v); }
int printdeb(char c) { char b[2] = {c, 0}; return printdeb(b); }
int printdeb(float v) { char b[32]; snprintf(b, sizeof(b), "%.2f", (double)v); return printdeb(b); }
int printdeb(String s) { return printdeb(s.c_str()); }
int printlndeb(String s) { return printlndeb(s.c_str()); }
int printfdeb(const char *fmt, ...)
{
    char b[4096];
    va_list ap;
    va_start(ap, fmt);
    const int n = vsnprintf(b, sizeof(b), fmt, ap);
    va_end(ap);
    out(b);
    return n;
}

size_t Print::printf(const char *fmt, ...)
{
    char b[4096];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof(b), fmt, ap);
    va_end(ap);
    return print(b);
}

#if defined(ESP32) && !defined(DISABLE_NET_CONSOLE)
MeshSerialClass MSerial;
size_t MeshSerialClass::write(uint8_t c) { rigText("ser", (const char *)&c, 1); return 1; }
size_t MeshSerialClass::write(const uint8_t *b, size_t n) { rigText("ser", (const char *)b, n); return n; }
int MeshSerialClass::available() { return 0; }
int MeshSerialClass::read() { return -1; }
int MeshSerialClass::peek() { return -1; }
void MeshSerialClass::flush() {}
void MeshSerialClass::begin(unsigned long) {}
MeshSerialClass::operator bool() { return true; }
#endif

#if defined(NRF52_SERIES)
RigSerial rigSerial;
#endif

// --------------------------------------------------------------- phone replies

void addBLECommandBack(char *text) { rigText("phone", text, strlen(text)); endText(); }
void addBLEComToOutBuffer(uint8_t *b, uint16_t len) { rigText("json", (const char *)b, len); endText(); }

// EXTUDP register query: set extRegSinkActive()=1 in the corpus line to take this path
bool extRegSinkActive(void)
{
    auto it = g_rigReturns.find("extRegSinkActive");
    return it != g_rigReturns.end() && it->second != 0;
}
void extRegSinkFrame(const uint8_t *b, uint16_t len) { rigText("extudp", (const char *)b, len); endText(); }

// ------------------------------------------------------------------- hardware

void delay(unsigned long ms) { rigEvent("delay(%lu)", ms); }
#if RIG_HAS_U8G2
U8G2 *u8g2 = new U8G2;
#endif
Clock::Clock() {}
#if defined(ESP32)
EspClass ESP;
int64_t esp_timer_get_time(void) { return 1000000000LL; }
const esp_partition_t *esp_partition_find_first(esp_partition_type_t, esp_partition_subtype_t, const char *l)
{
    static esp_partition_t p = {};
    rigEvent("esp_partition_find_first(\"%s\")", l ? l : "");
    return g_rigBoolDefault ? &p : nullptr;
}
#endif

// ---------------------------------------------------------------- fixed values

const mc_board_id_t mc_board_id = [] {
    mc_board_id_t id = {};
    snprintf(id.env, sizeof(id.env), "rig");
    return id;
}();

static const uint32_t RIG_UNIX = 1766401200u;   // fixed "now"
DateTime getRTCNow() { return DateTime(RIG_UNIX); }
String getStringRTCNow() { return "2025.12.22 11:00:00"; }

String convertUNIXtoString(uint32_t t)
{
    time_t tt = (time_t)t;
    struct tm tm_;
    gmtime_r(&tt, &tm_);
    char b[32];
    strftime(b, sizeof(b), "%Y-%m-%d %H:%M:%S", &tm_);
    return b;
}

void (*g_rigEnd)() = nullptr;
// A restart ends the run, as on the device.
void rigRestart(const char *how)
{
    rigEvent("%s", how);
    if (g_rigEnd)
        g_rigEnd();
}

#if defined(NRF52_SERIES)
void NVIC_SystemReset(void) { rigRestart("NVIC_SystemReset()"); }
#else
void EspClass::restart() { rigRestart("ESP.restart()"); }
void esp_restart(void) { rigRestart("esp_restart()"); }
#if defined(WP_DISP)
void esp_deep_sleep_start(void) { rigRestart("esp_deep_sleep_start()"); }
#endif
#endif

static double ret(const char *name, double dflt)
{
    auto it = g_rigReturns.find(name);
    return it != g_rigReturns.end() ? it->second : dflt;
}

// copies of src/loop_functions.cpp, which does not build on the host
bool is_equ(const char *a, const char *b) { return strcmp(a, b) == 0; }
String convertCallToShort(char callsign[10])
{
    std::string c(callsign, strnlen(callsign, 10));
    c = c.substr(0, c.find('-'));
    String s = c.size() >= 3 ? (c.substr(c.size() - 3) + "40").c_str() : "XXX";
    s.toUpperCase();
    return s;
}

// countries: 0 = EU8, 1 = US, anything else unknown
String getCountry(int i) { return i == 0 ? "EU8" : i == 1 ? "US" : "none"; }
int getCountryID(String s) { return s == "EU8" ? 0 : s == "US" ? 1 : -1; }

// ---- neighbour matrix: three sample stations in base state B, or with nbrRows()=1
static bool nbrOn() { return ret("nbrRows", g_rigBoolDefault) != 0; }
static const char *const NBR[3] = {"DK5EN-90", "DK5EN-14", "OE1TEST-1"};
int nbrMhRows(const NbrMatrix &, uint16_t, uint16_t, uint8_t *out, int max)
{
    if (!nbrOn())
        return 0;
    for (int i = 0; i < 3 && i < max; i++)
        out[i] = (uint8_t)(i + 1);
    return 3;
}
bool nbrMhGet(const NbrMatrix &, int row, uint16_t, NbrMhView *v)
{
    memset((void *)v, 0, sizeof(*v));
    if (!nbrOn() || row < 1 || row > 3)
        return false;
    snprintf(v->call, sizeof(v->call), "%s", NBR[row - 1]);
    v->age_min = (uint16_t)(row * 7);
    v->sec = row == 3 ? 0xFF : 30;
    v->plt = ":!@"[row - 1];
    v->hw = 43; v->mod = 3;
    v->rssi = (int16_t)(row == 3 ? NBR_MH_RSSI_UNKNOWN : -80 - row);
    v->snr = (int8_t)(row == 3 ? NBR_SNR_UNKNOWN : 5 + row);
    v->lat = row == 3 ? NBR_POS_NONE : 48.1f + row;
    v->lon = row == 3 ? NBR_POS_NONE : 11.5f + row;
    v->alt = (int16_t)(row == 3 ? NBR_MH_ALT_UNKNOWN : 500 + row);
    v->pl = (uint8_t)row; v->mesh = row & 1; v->ncnt = (uint8_t)(row * 2);
    v->hm_snr = (int8_t)(row == 2 ? NBR_SNR_UNKNOWN : -3);
    v->role = "SNR"[row - 1]; v->ex = 1; v->nb = 2; v->gw = row & 1; v->via = row == 2;
    v->fw = 'a'; v->fw_ver = 41; v->fw_sub = 'a';
    return true;
}
bool nbrRowGet(const NbrMatrix &, int row, NbrRowView *v)
{
    memset((void *)v, 0, sizeof(*v));
    if (!nbrOn() || row > 3)
        return false;
    snprintf(v->call, sizeof(v->call), "%s", row ? NBR[row - 1] : "XX0XXX-1");
    v->lat = 48.1f; v->lon = 11.5f; v->last_min = 10; v->rpt_min = 9;
    v->flags = (uint8_t)row; v->hw = 43; v->ncnt = 2; v->fw_ver = 41; v->fw_sub = 'a';
    return true;
}
int nbrRouteCount(const NbrMatrix &, uint16_t) { return nbrOn() ? 2 : 0; }
bool nbrRouteGet(const NbrMatrix &, int i, uint16_t, NbrRouteView *v)
{
    memset((void *)v, 0, sizeof(*v));
    snprintf(v->call, sizeof(v->call), "%s", i ? "DL1TEST-1" : "DL2TEST-2");
    v->hops = (uint8_t)(2 + i); v->gw = (uint8_t)i; v->age_min = 12; v->is_row = i == 0; v->row = i ? 0xFF : 3;
    v->entry.w[0] = 0x6;
    return true;
}
static NbrMask nbrSample() { NbrMask m = {}; if (nbrOn()) m.w[0] = 0x6; return m; }
NbrMask nbrDirectMask(const NbrMatrix &, uint16_t) { NbrMask m = nbrSample(); m.w[0] &= 0x2; return m; }
NbrMask nbrHearersMask(const NbrMatrix &, int, uint16_t) { return nbrSample(); }
bool nbrFresh(uint16_t, uint16_t) { return nbrOn(); }
int nbrFormatRow(const NbrMatrix &, int row, uint16_t, char *out, size_t n) { return snprintf(out, n, "row %d", row); }
int nbrExclusive(const NbrMatrix &, uint16_t, uint8_t *out, uint8_t max)
{
    if (!nbrOn() || max < 1)
        return 0;
    out[0] = 1;
    return 1;
}

#if INSTRUMENT_ENABLED
int oledTextTest(const char *t, int font, int hold_s) { rigCall("oledTextTest", t, font, hold_s); return (int)ret("oledTextTest", 0); }
struct RigUdp : UDP
{
    uint8_t begin(uint16_t) override { return 1; }
    int beginPacket(IPAddress, uint16_t) override { return 1; }
    size_t write(const uint8_t *, size_t n) override { return n; }
    int endPacket() override { return 1; }
};
static RigUdp s_ntpUdp;
extern NtpAsync timeClient;
NtpAsync timeClient(s_ntpUdp);
#if defined(ESP32)
WiFiClass WiFi;
int WiFiClass::status() { return (int)ret("wifiStatus", 0); }
int WiFiClass::getMode() { return (int)ret("wifiMode", WIFI_STA); }
extern WiFiUDP Udp;
WiFiUDP Udp;
#endif
#endif

#if defined(ESP32)
// ---- update status: fw.newer()=1, fw.staged()=1 (same tag), fw.busy()=1, fw.noasset()=1
void fwNetGetStatus(FwNetStatus &s)
{
    memset((void *)&s, 0, sizeof(s));
    if (ret("fw.busy", 0) != 0) s.state = FWS_BUSY;
    if (ret("fw.newer", 0) != 0) { snprintf(s.availTag, sizeof(s.availTag), "v" SOURCE_VERSION SOURCE_VERSION_SUB ".12.30"); s.availNewer = true; s.installable = ret("fw.noasset", 0) == 0; s.ilen = 1900000; s.zlen = 1200000; }
    if (ret("fw.staged", 0) != 0) { snprintf(s.stagedTag, sizeof(s.stagedTag), "v" SOURCE_VERSION SOURCE_VERSION_SUB ".12.30"); s.staged = true; }
}
#endif

// --------------------------------------------------------------- generated part

#if defined(WP_DISP)
namespace Platform { void prepareToSleep(); void loraToSleep(); }
#endif

#if defined(BOARD_T_DECK_PLUS)
#include <SD.h>
SDStub SD;
#endif

#include RIG_STUBS_INC

// ------------------------------------------------------------------------ state

static std::vector<RigState> s_state;
void rigStateAdd(const RigState &s) { s_state.push_back(s); }

static long long intOf(const RigState &s)
{
    unsigned long long v = 0;
    memcpy(&v, s.p, s.size);
    if (s.kind == RigState::SINT && s.size < 8 && ((v >> (s.size * 8 - 1)) & 1))
        v |= ~0ULL << (s.size * 8);
    return (long long)v;
}

static uint64_t fnv(const void *p, size_t n)
{
    uint64_t h = 1469598103934665603ULL;
    for (size_t i = 0; i < n; i++)
        h = (h ^ ((const unsigned char *)p)[i]) * 1099511628211ULL;
    return h;
}

std::map<std::string, std::string> rigStateSnapshot()
{
    std::map<std::string, std::string> m;
    char b[64];
    for (const RigState &s : s_state)
    {
        std::string v;
        switch (s.kind)
        {
            case RigState::BOOL: v = *(unsigned char *)s.p ? "true" : "false"; break;
            case RigState::SINT:
            case RigState::UINT: v = std::to_string(intOf(s)); break;
            case RigState::FLT: snprintf(b, sizeof(b), "%.7g", (double)*(float *)s.p); v = b; break;
            case RigState::DBL: snprintf(b, sizeof(b), "%.9g", *(double *)s.p); v = b; break;
            case RigState::TEXT: v = "\"" + std::string((char *)s.p, strnlen((char *)s.p, s.size)) + "\""; break;
            case RigState::STRING: v = "\"" + std::string(((String *)s.p)->c_str()) + "\""; break;
            case RigState::BYTES:
                if (s.elem && s.size / s.elem <= 32)
                    for (size_t i = 0; i < s.size; i += s.elem)
                    {
                        long long e = 0;
                        memcpy(&e, (char *)s.p + i, s.elem);
                        v += (i ? "," : "") + std::to_string(e);
                    }
                else
                {
                    snprintf(b, sizeof(b), "#%016llx", (unsigned long long)fnv(s.p, s.size));
                    v = b;
                }
                break;
        }
        m[s.name] = v;
    }
    return m;
}

bool rigStateSet(const std::string &name, const std::string &value)
{
    for (const RigState &s : s_state)
    {
        if (s.name != name)
            continue;
        const long long i = strtoll(value.c_str(), nullptr, 0);
        switch (s.kind)
        {
            case RigState::BOOL:
            case RigState::SINT:
            case RigState::UINT: memcpy(s.p, &i, s.size); return true;
            case RigState::FLT: *(float *)s.p = (float)atof(value.c_str()); return true;
            case RigState::DBL: *(double *)s.p = atof(value.c_str()); return true;
            case RigState::TEXT: snprintf((char *)s.p, s.size, "%s", value.c_str()); return true;
            case RigState::STRING: *(String *)s.p = value.c_str(); return true;
            default: return false;
        }
    }
    return false;
}

// Base state B: every flag on, the packed settings words full. Shows what the "off" commands clear.
void rigStateBaseB()
{
    g_rigBoolDefault = true;
    const int all = -1;
    for (const RigState &s : s_state)
        if (s.kind == RigState::BOOL && s.name != "bRxFromPhone")
            *(unsigned char *)s.p = 1;
        else if (s.kind == RigState::SINT && s.name.rfind("node_sset", 0) == 0)
            memcpy(s.p, &all, s.size);
    global_batt_charge = {BCS_CHARGING, true, 250};
}

extern unsigned long rebootAuto;
extern bool bRxFromPhone;

void rigStateRegisterAll()
{
    s_state.clear();
    rigStateGenerated();
    RIG_STATE(rebootAuto);
    RIG_STATE(bRxFromPhone);
#define RIG_M(type, name, dflt) rigStateReg(#name, meshcom_settings.name);
#define RIG_A(type, name, bounds, ...) rigStateReg(#name, meshcom_settings.name);
    MESHCOM_SETTINGS_MEMBERS(RIG_M, RIG_A)
#undef RIG_M
#undef RIG_A
}
