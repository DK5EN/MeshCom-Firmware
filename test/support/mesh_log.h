// mesh_log.h for the native test build: shadows src/mesh_log.h for includes with
// angle brackets (-I test/support comes before -I src), like printfdeb_functions.h.
// The real function needs FreeRTOS; here the real formatter writes into the
// Serial stub, so a suite can read the line. Uptime is millis().
#pragma once

#ifndef NATIVE_BUILD
#error "test/support/mesh_log.h is for the native test build only"
#endif

#include <Arduino.h>

#include "mesh_log_format.h"

inline void mlog(char level, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
inline void mlog(char level, const char *fmt, ...)
{
    static uint16_t number = 0;
    char line[MLOG_LINE_MAX + 1];
    va_list ap;
    va_start(ap, fmt);
    line[mlogFormatLine(line, MLOG_LINE_MAX, millis(), number++, level, fmt, ap)] = 0;
    va_end(ap);
    Serial.printf("%s", line);
}
inline void mlogSysClock(int, int, int, int, int, int, const char *) {}
