// The firmware's own MeshCom 4 encoder (encodeAPRS, src/aprs_functions.cpp) for the converter tests.
// Compiled into this suite by real_encoder.cpp because the env native_mc5_from_mc4 builds no other src file.
#pragma once

#include <stddef.h>
#include <stdint.h>

#define REAL_FRAME_MAX 255 // UDP_TX_BUF_SIZE of the firmware, checked in real_encoder.cpp

struct RealMsg
{
    char type; // ':' '!' '@'
    uint32_t id;
    uint8_t maxHop; // flags nibble
    bool srv, trk, mesh;
    uint8_t hw, mod, fw, lastHw;
    char fwSub;
    const char *src; // path "ORIGIN,RELAY,..."
    const char *dst; // destination path, may carry "VIA,"
    const char *payload;
};

// encodeAPRS() of the message; returns the frame length (0 on error).
size_t realEncode(const RealMsg &m, uint8_t *buf, size_t cap);

// One relay step as lora_functions.cpp does it (long path, no gateway); returns the new length.
size_t realRelay(uint8_t *buf, size_t len, const char *relayCall);
