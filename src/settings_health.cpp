#include "settings_health.h"

char g_cfgLoadText[56] = "";
uint16_t g_cfgSaveFails = 0;

void cmdRefuse(const char *fmt, ...);   // cmd_shared.cpp: console, and the phone when the command came from there

void settingsSaveResult(bool ok)
{
    if (ok)
    {
        g_cfgSaveFails = 0;
        return;
    }
    if (g_cfgSaveFails < 0xFFFF)
        g_cfgSaveFails++;
#if !defined(MC_SAFEBOOT)   // no commands there
    cmdRefuse("SETTINGS NOT SAVED, the change is lost at the next restart. Restart the node and set it again\n");
#endif
}
