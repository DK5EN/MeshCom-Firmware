// What the frozen handlers call and the firmware no longer has (LOG-FORMAT-01). Comes before
// src/setlog_lines.h in the include path of env:native_udp_frame_diff, so the frozen copies stay
// byte for byte.
#pragma once

#include_next <setlog_lines.h>

#include <stdio.h>

#include <Arduino.h>
#include <loop_functions.h>

// the gateway line the server ingress wrote under --setlog on
inline int setlogFormatGwi(char *buf, size_t n, uint32_t msg_id, char typ,
                           uint8_t hop, const char *from_call, uint32_t t_ms)
{
    return snprintf(buf, n, "GWI x%08lX %c H%02X from=%s t=%lu", (unsigned long)msg_id, typ, (unsigned)hop,
                    from_call, (unsigned long)t_ms);
}
inline void setlogPrint(const char *body) { Serial.printf("[LOG] %s\n", body); }

// the old signature of the packet line; only the RX-UDP debug print used it
inline void printBuffer_aprs(char *, struct aprsMessage &aprsMessage) { printBuffer_aprs(PKT_RX, "udp", aprsMessage); }
