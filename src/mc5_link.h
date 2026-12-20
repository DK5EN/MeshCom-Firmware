// MC5-APP-01: frames of type 0x4D between the node and the apps (BLE and AppLink). Contract: docs/mc5-app-api.md.
// Codec only: no queue, no state, no Arduino, no heap, no static RAM. Integers little endian.
//   app -> node: [length][0x4D][op][fields]    node -> app: [0x4D][length][op][fields]    length = whole frame
// Vectors both codecs (this one and McApp's) must pass: test/golden/mc5_link/vectors.txt.
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "mc5_frames.h"

#define MC5_LINK_TYPE 0x4D
#define MC5_LINK_API 1
#define MC5_LINK_MAX 244       // longest frame in either direction
#define MC5_LINK_MIN_MTU 247   // ATT MTU a BLE app needs for proof, image, voice and file

enum Mc5LinkOp : uint8_t
{
    MC5_OP_QUERY = 0x01, MC5_OP_SEND_TEXT, MC5_OP_TX_START, MC5_OP_TX_DATA, MC5_OP_CANCEL, MC5_OP_RX_ACK, MC5_OP_RX_DONE,
    MC5_OP_PROOF_TX, MC5_OP_KEY_TX, MC5_OP_RX_HAVE,
    MC5_OP_STATE = 0x81, MC5_OP_SENT, MC5_OP_TX_NEED, MC5_OP_TX_STATE, MC5_OP_RX_OFFER, MC5_OP_RX_DATA, MC5_OP_RX_STATE,
    MC5_OP_PROOF_RX, MC5_OP_KEY_RX, MC5_OP_ERROR
};
enum Mc5LinkFeature : uint32_t { MC5_FEAT_PRIO = 1, MC5_FEAT_PROOF = 2, MC5_FEAT_IMAGE = 4, MC5_FEAT_VOICE = 8, MC5_FEAT_FILE = 16 };
// Reasons of ERROR: Mc5XferReason, and
enum Mc5LinkReason : uint8_t { MC5_LR_BAD_FRAME = 10, MC5_LR_UNKNOWN_XID = 11, MC5_LR_TOO_OFTEN = 12 };

struct Mc5LinkStr { const char *s; uint8_t len; };   // into the input buffer, not NUL-terminated

// One frame of the app. Only the fields of its operation are set, the rest is zero.
struct Mc5LinkIn
{
    uint8_t op;
    uint16_t ref;                 // reference or transfer number (the first u16 of every operation but QUERY)
    uint8_t prio;                 // SEND_TEXT 0..2
    bool more;                    // SEND_TEXT: bit 0 of the piece byte
    uint8_t piece;                // SEND_TEXT: number of the piece from 0, the upper 7 bits
    Mc5LinkStr dest;              // SEND_TEXT 1..15 bytes, TX_START 1..12 bytes
    const uint8_t *data;          // SEND_TEXT text, TX_DATA block, PROOF_TX / KEY_TX body, RX_HAVE map
    uint8_t dataLen;
    uint8_t kind, format;         // TX_START; kind 1..3
    uint32_t size;                // TX_START, at least 1 (the limit of the kind is checked by the transfer, not here)
    uint8_t digest[8];            // TX_START
    Mc5LinkStr name;              // TX_START 0..MC5_NAME_MAX bytes
    uint8_t index;                // TX_DATA, RX_ACK 0..254
    uint8_t dir;                  // CANCEL 0 outgoing, 1 incoming
    uint8_t result;               // RX_DONE 0, 1
};

// 0, or MC5_E_LENGTH (shorter than a field needs, longer than the frame may be, length byte above len), MC5_E_RANGE (a value out of
// range), MC5_E_TYPE (not 0x4D, or an unknown operation; v.op and, if there, v.ref are set then for the ERROR answer).
// Bytes behind the given length are ignored, bytes left over inside it too: later versions may append fields. Transfer number 0 is
// refused; ref of SEND_TEXT, PROOF_TX and KEY_TX may be 0. TX_DATA needs 1..180 bytes, SEND_TEXT may be empty only with more = 0.
int mc5LinkParse(const uint8_t *in, size_t len, Mc5LinkIn &v);

struct Mc5LinkState { uint8_t listen; uint32_t features; uint16_t textMax, txXid, rxXid; const char *call; };

// Builders of the node's frames: frame length, or Mc5Err. Nothing is written past out[cap - 1]. Strings are NUL-terminated.
int mc5LinkState(const Mc5LinkState &v, uint8_t *out, size_t cap);   // version, block length and the three limits are constants
int mc5LinkSent(uint16_t ref, uint8_t result, uint8_t parts, uint32_t id, uint8_t *out, size_t cap);
int mc5LinkTxNeed(uint16_t xid, uint8_t index, uint8_t count, uint8_t *out, size_t cap);
int mc5LinkTxState(uint16_t xid, uint8_t state, uint8_t reason, uint8_t done, uint8_t total, uint8_t *out, size_t cap);
int mc5LinkRxOffer(const char *from, const Mc5Offer &o, uint8_t *out, size_t cap);
int mc5LinkRxData(uint16_t xid, uint8_t index, const uint8_t *data, size_t n, uint8_t *out, size_t cap);
int mc5LinkRxState(uint16_t xid, uint8_t state, uint8_t reason, uint8_t done, uint8_t total, uint8_t *out, size_t cap);
int mc5LinkProofRx(const char *from, const uint8_t *body, size_t n, uint8_t *out, size_t cap);
int mc5LinkKeyRx(const char *from, const uint8_t *body, size_t n, uint8_t *out, size_t cap);
int mc5LinkError(uint8_t op, uint16_t ref, uint8_t reason, uint8_t *out, size_t cap);
