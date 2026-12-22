#pragma once
#include <Arduino.h>
#include <rig_log.h>
enum { WL_IDLE_STATUS = 0, WL_CONNECTED = 3 };
struct WiFiClass { int status(); };
extern WiFiClass WiFi;
class WiFiUDP { public: void stop() { rigEvent("Udp.stop()"); } };
