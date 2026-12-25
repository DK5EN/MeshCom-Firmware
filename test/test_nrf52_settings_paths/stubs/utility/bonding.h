// Stand-in for Bluefruit52Lib's utility/bonding.h: bond_clear_all() empties both bond directories of
// the fake filesystem (the real one does rmdir_r() + mkdir() on the same two paths).
#pragma once
#include "../Adafruit_LittleFS.h"

inline bool g_settings_at_bond_clear = false;   // was the keyed settings file still there?

inline void bond_clear_all(void)
{
    g_settings_at_bond_clear = g_fake_fs.exists("/MeshCom-Settings-Store");
    for (auto it = g_fake_fs.files.begin(); it != g_fake_fs.files.end();)
    {
        if (it->first.rfind("/adafruit/bond_", 0) == 0)
            it = g_fake_fs.files.erase(it);
        else
            ++it;
    }
}
