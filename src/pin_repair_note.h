// Boot repair notice: the stored pins the loader dropped this boot (RAM only), for --info and the web page.
// Pure, header-only: the loaders (esp32_flash.cpp, nrf52_flash.cpp) write it.
#pragma once
#include <stddef.h>
#include <stdio.h>
#include <string.h>

constexpr size_t PIN_REPAIR_NOTE_MAX = 128;

// one buffer in the whole image (static local of an inline function)
inline char *pinRepairBuf()
{
    static char buf[PIN_REPAIR_NOTE_MAX] = "";
    return buf;
}

// appends "<name> gpio <n>"; an entry that does not fit is left out as a whole
inline void pinRepairNote(const char *name, int gpio)
{
    char *buf = pinRepairBuf();
    const size_t used = strlen(buf);
    const int n = snprintf(buf + used, PIN_REPAIR_NOTE_MAX - used, "%s%s gpio %i", used ? ", " : "", name, gpio);
    if (n < 0 || (size_t)n >= PIN_REPAIR_NOTE_MAX - used)
        buf[used] = '\0';
}

// false = nothing was dropped; else copies the note, cut to n
inline bool pinRepairText(char *out, size_t n)
{
    const char *buf = pinRepairBuf();
    if (!buf[0])
        return false;
    if (out && n)
        snprintf(out, n, "%s", buf);
    return true;
}
