#include "configuration.h"
#include "wdt_nrf52.h"

#if HAS_NRF_WATCHDOG
#include <Arduino.h>
#include <mesh_log.h>

uint32_t readResetReason(void);   // core: RESETREAS, saved at the start

#if INSTRUMENT_ENABLED
static bool s_hang = false;
void wdtHangNextLoop() { s_hang = true; }
#endif

void wdtFeed()
{
#if INSTRUMENT_ENABLED
    while (s_hang)
        delay(1000);
#endif
    NRF_WDT->RR[0] = WDT_RR_RR_Reload;
}

bool wdtCausedReset() { return (readResetReason() & POWER_RESETREAS_DOG_Msk) != 0; }

bool wdtRunning() { return NRF_WDT->RUNSTATUS != 0; }

void wdtBoot()
{
    if (wdtCausedReset())
    {
        wdtCountSave(wdtCountLoad() + 1);
        mlog('I', "sys.boot why=watchdog");
    }

    // It runs on through a restart by software and cannot be stopped or changed, only fed.
    if (!wdtStoredOn() || NRF_WDT->RUNSTATUS)
        return;
    NRF_WDT->CONFIG = WDT_CONFIG_SLEEP_Run << WDT_CONFIG_SLEEP_Pos;   // counts on while the CPU idles, stops under a debugger
    NRF_WDT->CRV = WDT_TIMEOUT_S * 32768UL - 1;
    NRF_WDT->RREN = WDT_RREN_RR0_Msk;
    NRF_WDT->TASKS_START = 1;
    mlog('I', "sys.ready what=watchdog");
}
#endif
