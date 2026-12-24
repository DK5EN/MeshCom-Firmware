#pragma once
#include <Arduino.h>
#include <rig_log.h>
enum { WL_IDLE_STATUS = 0, WL_CONNECTED = 3 };
enum { WIFI_OFF = 0, WIFI_STA = 1 };
struct WiFiClass { int status(); int getMode(); };
extern WiFiClass WiFi;
class WiFiUDP { public: void stop() { rigEvent("Udp.stop()"); } };
