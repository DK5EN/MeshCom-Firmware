// What the last settings load and save did: shown by --info and the web Info page.
#pragma once
#include <stddef.h>
#include <stdint.h>

extern char g_cfgLoadText[56];      // "kept from 4.41a: 126 fields", set once per boot
extern uint16_t g_cfgSaveFails;     // failed saves since the last good one, 0 = all settings are stored

void settingsSaveResult(bool ok);   // called by save_settings()
