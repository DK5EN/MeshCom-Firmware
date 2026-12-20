// Which MeshCom 5 parts an image has. No Arduino.
//
// MC5_APP_PHONE 0: the classic ESP32 boards. They speak the whole protocol: copy, receive, relay of every type (also the frames of
// transfers between other nodes), paths, time. They have no own transfers and no 0x4D frames for the phone app: with them the image
// and its compressed download no longer fit together into the update slot (fwStageLayout(), fw_update.h: image at most 2,031,616 B),
// and 4 kB of static RAM would be missing.
#pragma once

#if defined(ESP32)
#include <sdkconfig.h>
#endif

#ifndef MC5_APP_PHONE
#if defined(ESP32) && defined(CONFIG_IDF_TARGET_ESP32)
#define MC5_APP_PHONE 0
#else
#define MC5_APP_PHONE 1
#endif
#endif

// Classic ESP32: its internal heap is the scarcest of all boards, and a download check needs two free blocks of 17 kB in it. The tables
// of this code go to the RTC slow memory instead (8 kB, nothing else uses it but a few words). Loop task only, no DMA, no atomic
// compare-and-set there. It keeps its content in deep sleep, so each owner clears its table at boot.
#if defined(ESP32) && defined(CONFIG_IDF_TARGET_ESP32)
#define MC5_SLOW_RAM __attribute__((section(".rtc.bss")))
#else
#define MC5_SLOW_RAM
#endif
