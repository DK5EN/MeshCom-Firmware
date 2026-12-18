#pragma once

// GWACK-01: the gateway's double ACK (0x41) for a heard group or "*" text
// (OnRxDone, if(bGATEWAY) -> bSendAckGateway, ring tags rx_dm_ack_gw and
// rx_dm_ack_new). Pure functions, no globals, so the pair is native-testable
// (test/test_gw_ack_frame) and callable from the nRF52 LORA task.
//
// Wire (12 bytes, same layout as before):
//   [0]      0x41
//   [1..4]   ACK frame id, little endian
//   [5]      0x80 (server) | max_hop_text
//   [6..9]   msg id of the acked text, little endian (the originator matches on this)
//   [10]     0x01 ack from a gateway
//   [11]     0x00 no appendix
//
// Measurement and decision: docs/campaign-gwack01-20261024.md.

#include <stdint.h>
#include <string.h>

#include "fnv1a.h"

#ifndef MC5_ENABLED
#define MC5_ENABLED 0
#endif
// 1: gwAckBuildPair() takes the ACK id from the acked id (gwAckIdOf) and not from the clock. Default: MC5_ENABLED builds only; the
// release images keep the clock id. A host test may define it before the include.
#ifndef GW_ACK_ID_FNV
#define GW_ACK_ID_FNV MC5_ENABLED
#endif

#define GW_ACK_FRAME_LEN 12

typedef uint32_t (*GwAckClock)(void);

struct GwAckPair
{
    uint8_t first[GW_ACK_FRAME_LEN];
    uint8_t second[GW_ACK_FRAME_LEN];
    uint32_t firstId;
    uint32_t secondId;
};

static inline void gwAckFrame(uint8_t *out, uint32_t ackId, uint32_t origId, uint8_t maxHopText)
{
    out[0] = 0x41;
    out[1] = ackId & 0xFF;
    out[2] = (ackId >> 8) & 0xFF;
    out[3] = (ackId >> 16) & 0xFF;
    out[4] = (ackId >> 24) & 0xFF;
    out[5] = 0x80 | maxHopText;
    out[6] = origId & 0xFF;
    out[7] = (origId >> 8) & 0xFF;
    out[8] = (origId >> 16) & 0xFF;
    out[9] = (origId >> 24) & 0xFF;
    out[10] = 0x01;
    out[11] = 0x00;
}

// MeshCom 5 (MC5-PIGGY-01 wave 5): a node that listens for MeshCom 5 rebuilds the gateway ACK from the six byte MeshCom 5 ACK, which
// carries the acked id only. The rebuilt ACK has this id, fnv1a over the four little endian bytes of the acked id: the same on every
// node, so the nodes' duplicate check sees the gateway's own ACK and the rebuilt one as one frame. Used by src/mc4_from_mc5.cpp and,
// in MC5_ENABLED builds (GW_ACK_ID_FNV, default = MC5_ENABLED), by gwAckBuildPair() for the id of the gateway's own ACK.
static inline uint32_t gwAckIdOf(uint32_t origId)
{
    const uint8_t b[4] = {(uint8_t)origId, (uint8_t)(origId >> 8), (uint8_t)(origId >> 16), (uint8_t)(origId >> 24)};
    return fnv1aBuf(FNV1A_INIT, b, sizeof b);
}

// The second copy is a repeat of the first, byte for byte: the clock is read
// once (GW_ACK_ID_FNV: not at all). Two reads gave two ids whenever the millisecond ticked in between
// (DisplayInfo on: 25 of 28 pairs on the bench), and every relay then
// forwarded both copies as separate frames.
static inline void gwAckBuildPair(GwAckPair *p, GwAckClock now, uint32_t origId, uint8_t maxHopText)
{
#if GW_ACK_ID_FNV
    (void)now;
    p->firstId = gwAckIdOf(origId);   // MeshCom 5 listeners rebuild this ACK with the same id: one frame for the duplicate check
#else
    p->firstId = now();
#endif
    gwAckFrame(p->first, p->firstId, origId, maxHopText);
    p->secondId = p->firstId;
    memcpy(p->second, p->first, GW_ACK_FRAME_LEN);
}
