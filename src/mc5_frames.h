// MC5-APP-01: bodies of the MeshCom 5 extension frames, types 16 to 23. Layout: docs/architecture/13-mc5-frame-format.md,
// "Types 16 to 23". One source file per type (src/mc5_tNN.cpp), all with the same two functions:
//   int mc5TnnEncode(const X &v, uint8_t *out, size_t cap)   body length, or Mc5Err. Never writes past out[cap - 1].
//   int mc5TnnDecode(const uint8_t *in, size_t len, X &v)    0, or Mc5Err. Clears v first. Data pointers point into `in`.
// The header (sender, id, hop, relays, priority) is the one of mc5_codec.h: the body travels in Mc5Frame::text / textLen.
// Rules for all: one valid encoding per content, the decoder refuses what the encoder would not write (reserved bits set, trailing
// bytes, values out of range); the encoder refuses values that do not fit, it never changes one. Integers are big endian.
// A wrong value is MC5_E_RANGE, a body too short, too long or an output buffer too small MC5_E_LENGTH; with several faults either.
// Not checked by either side: format against kind, reason against state, text kind (0..3 all valid), UTF-8.
// Pure C++11: no Arduino, no heap, no static RAM. Read and write only through mc5_body.h.
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "mc5_codec.h"

#define MC5_T_PATH_ACK 16
#define MC5_T_TEXT_PATH 17
#define MC5_T_TIME 18
#define MC5_T_OFFER 19
#define MC5_T_BLOCK 20
#define MC5_T_STATUS 21
#define MC5_T_PROOF 22
#define MC5_T_KEY 23

#define MC5_BLOCK_MAX 180      // data bytes of one block; every block but the last has exactly the offered length
#define MC5_BLOCKS_MAX 255     // blocks of one object, index 0..254
#define MC5_IMAGE_MAX 25000u   // operator decision 2026-12-18
#define MC5_VOICE_MAX 9000u    // 60 s of Codec2 at 1200 bit/s
#define MC5_FILE_MAX 25000u
#define MC5_NAME_MAX 40        // file name, UTF-8 bytes
#define MC5_PROOF_MAX 10       // messages in one proof

struct Mc5Station { char call[10]; uint8_t ssid; };                 // base callsign 1..9 characters A-Z 0-9, SSID code 0..110
struct Mc5Path { uint8_t count; uint16_t hash[MC5_RELAYS_MAX]; };   // relays in the order of travel; count 0 = direct

struct Mc5PathAck { Mc5Station to; bool rej; uint16_t ackNo; Mc5Path path; };                       // type 16, ackNo 0..999
struct Mc5TextPath { Mc5Station to; bool ackRequest; uint8_t textKind; Mc5Path back; const uint8_t *text; uint8_t textLen; }; // type 17

enum Mc5TimeSource : uint8_t { MC5_TIME_UNKNOWN = 0, MC5_TIME_NTP, MC5_TIME_GPS, MC5_TIME_RTC };
struct Mc5Time { uint32_t utc; uint8_t source; uint8_t errSec; };   // type 18; errSec 255 = not known

enum Mc5Kind : uint8_t { MC5_K_IMAGE = 1, MC5_K_VOICE, MC5_K_FILE };
enum Mc5Format : uint8_t { MC5_FMT_OTHER = 0, MC5_FMT_JPEG, MC5_FMT_WEBP, MC5_FMT_AVIF, MC5_FMT_PNG, MC5_FMT_CODEC2_1200 = 16, MC5_FMT_CODEC2_700C, MC5_FMT_OPUS };
struct Mc5Offer   // type 19
{
    Mc5Station to;
    uint16_t xid;        // transfer number, chosen by the sending app; unique per sender for 10 minutes
    uint8_t kind, format;
    uint32_t size;       // 1..limit of the kind
    uint8_t blockLen;    // 1..MC5_BLOCK_MAX; size / blockLen rounded up must be at most MC5_BLOCKS_MAX
    uint8_t digest[8];   // first 8 bytes of SHA-256 over the object
    bool hasBack; Mc5Path back;   // way receiver -> sender, once the sender knows it
    char name[MC5_NAME_MAX + 1];  // NUL-terminated, no control characters; empty allowed
};
struct Mc5Block { Mc5Station to; uint16_t xid; uint8_t index; bool poll; const uint8_t *data; uint8_t len; };   // type 20

enum Mc5XferState : uint8_t { MC5_X_ACCEPT = 1, MC5_X_PROGRESS, MC5_X_DONE, MC5_X_REFUSED, MC5_X_CANCELLED, MC5_X_FAILED };
enum Mc5XferReason : uint8_t { MC5_R_NONE = 0, MC5_R_NO_APP, MC5_R_BUSY, MC5_R_TOO_BIG, MC5_R_BLOCKED, MC5_R_DIGEST, MC5_R_TIMEOUT, MC5_R_USER, MC5_R_NO_PATH, MC5_R_NOT_LISTENING };
struct Mc5Status  // type 21
{
    Mc5Station to; uint16_t xid; uint8_t state, reason;
    uint8_t mapLen; uint8_t map[32];       // received blocks, block n = bit (7 - n % 8) of byte n / 8; no trailing zero byte; bit for 255 refused
    bool hasPath; Mc5Path path;            // way sender -> receiver as the offer travelled
};

#define MC5_ID_MASK 0xFFFFF3FFu   // a repeated personal message changes bits 10 and 11 of its id: proofs use id & mask
struct Mc5ProofEntry { uint32_t id;   // bits outside the mask 0, else refused
    uint8_t hash[8]; };
struct Mc5Proof { uint8_t keyId[4]; uint32_t utc; uint8_t count; Mc5ProofEntry entry[MC5_PROOF_MAX]; uint8_t sig[64]; };      // type 22
struct Mc5Key { bool revoke; uint32_t created; uint8_t pub[32]; uint8_t sig[64]; };                              // type 23

int mc5T16Encode(const Mc5PathAck &v, uint8_t *out, size_t cap);   int mc5T16Decode(const uint8_t *in, size_t len, Mc5PathAck &v);
int mc5T17Encode(const Mc5TextPath &v, uint8_t *out, size_t cap);  int mc5T17Decode(const uint8_t *in, size_t len, Mc5TextPath &v);
int mc5T18Encode(const Mc5Time &v, uint8_t *out, size_t cap);      int mc5T18Decode(const uint8_t *in, size_t len, Mc5Time &v);
int mc5T19Encode(const Mc5Offer &v, uint8_t *out, size_t cap);     int mc5T19Decode(const uint8_t *in, size_t len, Mc5Offer &v);
int mc5T20Encode(const Mc5Block &v, uint8_t *out, size_t cap);     int mc5T20Decode(const uint8_t *in, size_t len, Mc5Block &v);
int mc5T21Encode(const Mc5Status &v, uint8_t *out, size_t cap);    int mc5T21Decode(const uint8_t *in, size_t len, Mc5Status &v);
int mc5T22Encode(const Mc5Proof &v, uint8_t *out, size_t cap);     int mc5T22Decode(const uint8_t *in, size_t len, Mc5Proof &v);
int mc5T23Encode(const Mc5Key &v, uint8_t *out, size_t cap);       int mc5T23Decode(const uint8_t *in, size_t len, Mc5Key &v);
