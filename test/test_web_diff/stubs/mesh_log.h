// mlog() for this suite: the real formatter, with uptime and line number 0, because the records are compared byte for byte
// and the rig clock must not be read here. The frozen code printed old text; d14Norm() turns that side into the new line.
#pragma once

#include <Arduino.h>

#include "mesh_log_format.h"

inline void mlog(char level, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
inline void mlog(char level, const char *fmt, ...)
{
    char line[MLOG_LINE_MAX + 1];
    va_list ap;
    va_start(ap, fmt);
    line[mlogFormatLine(line, MLOG_LINE_MAX, 0, 0, level, fmt, ap)] = 0;
    va_end(ap);
    Serial.print(line);
}
