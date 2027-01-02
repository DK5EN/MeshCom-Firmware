// Hardware watchdog of the RAK4631, off by default (--watchdog on|off, takes effect after the restart).
// The W5100S answers ping by itself, so a node whose firmware hangs still looks alive.
#pragma once
#include <stdint.h>

// Storage, nrf52_flash.cpp
uint32_t wdtCountLoad();          // restarts by the watchdog so far
bool wdtCountSave(uint32_t v);
bool wdtStoredOn();               // the stored switch
bool wdtStoreOn(bool on);

// T-Echo, T114 and FakeTec define BOARD_RAK4630 too: other bootloaders, not tested with a running watchdog
#if defined(BOARD_RAK4630) && !defined(BOARD_T_ECHO) && !defined(BOARD_HELTEC_T114) && !defined(BOARD_FAKETEC_V4)
#define HAS_NRF_WATCHDOG 1
#else
#define HAS_NRF_WATCHDOG 0
#endif

#if HAS_NRF_WATCHDOG
// Longer than any start seen so far (62 s, first start after a migration): setup() needs no feed points of its own.
#define WDT_TIMEOUT_S 120

// Only the main loop and the start of setup() feed. No effect while the watchdog is off.
void wdtFeed();

bool wdtCausedReset();            // this start came from the watchdog
bool wdtRunning();                // the hardware: stays true after --watchdog off until the next power cut or watchdog restart
void wdtHangNextLoop();           // INSTRUMENT builds: --wdthang
void wdtBoot();                   // in setup() before the Ethernet start: counts such a start, starts the watchdog if switched on
#else
static inline void wdtFeed() {}
static inline void wdtBoot() {}
#endif
