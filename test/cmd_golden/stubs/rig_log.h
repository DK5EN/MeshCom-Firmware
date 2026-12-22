// Ordered event log of the command golden rig. Text of one channel is joined until another event comes in between.
#pragma once
#include <cstddef>
void rigText(const char *channel, const char *text, size_t len);
void rigEvent(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
