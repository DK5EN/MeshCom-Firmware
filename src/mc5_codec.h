// MeshCom 5 frame encoder and decoder (campaign MC5-CODEC-01). Format: docs/architecture/13-mc5-frame-format.md.
// Pure C++: no Arduino, no heap, no static RAM. Nothing in the firmware calls it yet and nothing is transmitted.
#pragma once

#include <stddef.h>
#include <stdint.h>

#define MC5_VERSION 4
#define MC5_FRAME_MAX 255
#define MC5_RELAYS_MAX 15
#define MC5_GROUPS_MAX 6
#define MC5_REPORTS_MAX 15
#define MC5_HN_MAX 8
#define MC5_TEXT_MAX 195   // coded text or extension body: 15 relay hashes always still fit
#define MC5_EXT_FIRST 16   // types 16..31: relay, do not display; the body is in text/textLen, may be empty

enum Mc5Type : uint8_t { MC5_TEXT = 0, MC5_POS = 1, MC5_HEY = 2, MC5_HN = 3, MC5_TEXT_ACK = 4, MC5_ACK = 5, MC5_ACK_WIDE = 6 };
enum Mc5DestKind : uint8_t { MC5_TO_ALL = 0, MC5_TO_GROUP, MC5_TO_CALL, MC5_TO_TAG, MC5_TO_SERVICE };
enum Mc5TextKind : uint8_t { MC5_TXT_PLAIN = 0, MC5_TXT_TABLE1 = 1 }; // 2 and 3: relay, do not display

// Optional position fields: bit numbers in Mc5Frame::present (field 0 = bit 0; on the air field 0 is the HIGHEST of the
// 19 bits) and indices into Mc5Frame::val.
enum Mc5Field : uint8_t
{
    MC5_F_BATT = 0, MC5_F_ALT, MC5_F_NCNT, MC5_F_QFE, MC5_F_HUM, MC5_F_TEMP, MC5_F_TEMP2, MC5_F_PALT, MC5_F_QNH,
    MC5_F_GAS, MC5_F_CO2, MC5_F_GROUPS, MC5_F_VER, MC5_F_VBUS, MC5_F_CURR, MC5_F_DIN, MC5_F_Y, MC5_F_UV, MC5_F_MOVE,
    MC5_F_COUNT
};

// Results below 0 of both functions.
enum Mc5Err : int
{
    MC5_E_TYPE = -1,   // unknown version or type: drop, do not relay
    MC5_E_RANGE = -2,  // a value or combination the format does not allow
    MC5_E_LENGTH = -3  // output buffer too small, or frame too short / too long
};

struct Mc5Report { bool cntKnown; uint8_t cnt; uint8_t rssi; int8_t snr; };
struct Mc5Heard { uint16_t hash; int8_t snr; bool collision; };

// Only the fields of the frame's type are read (encode) or meaningful (decode; the rest is zero).
struct Mc5Frame
{
    uint8_t type;        // Mc5Type, or 16..31

    // header, types 0 to 4 and 16 to 31 (hop and id also types 5 and 6)
    char call[10];       // sender base callsign, NUL-terminated, no SSID
    uint8_t ssid;        // SSID code 0..110
    uint32_t id;         // 12 bit, or 32 bit when (id & 0x3FF) > 999
    bool server, track, mesh, offline, targeted;
    uint8_t hop;
    uint8_t relayCount;
    uint16_t relay[MC5_RELAYS_MAX];

    // destination, types 0 and 4
    uint8_t destKind;    // Mc5DestKind
    uint32_t destGroup;
    char destName[16];   // base callsign, hashtag without '#', or service name
    uint8_t destSsid;    // SSID code, personal only (a service name carries its SSID in destName)

    // text, type 0: bytes as on the air. Decoding sets `text` into the input buffer.
    bool ackRequest;     // personal and service only, not with a wide id
    uint8_t textKind;    // 0..3
    const uint8_t *text;
    uint8_t textLen;     // 0..MC5_TEXT_MAX

    // text ACK (type 4) and gateway ACK (type 5)
    bool rej;
    uint16_t ackNo;      // 0..999
    uint16_t ackHash;    // hash of the sender of the acknowledged frame, salt 0

    // position, type 1. Units as in the format sheet, without the transmitted offset.
    int32_t lat, lon;    // 0.01 minutes
    char symTable, symbol;
    uint32_t present;    // bit MC5_F_x
    int32_t val[MC5_F_COUNT]; // MC5_F_GROUPS: count 1..6; MC5_F_MOVE: course * 1024 + speed; MC5_F_VER: code 1..3; MC5_F_Y: ignored, decoded as 0
    uint32_t group[MC5_GROUPS_MAX];
    const uint8_t *comment; // decoding: into the input buffer
    const uint8_t *name;
    uint8_t commentLen, nameLen; // 0..31

    // HEY, type 2
    bool gateway;
    uint8_t hw, fw;
    char fwSub;
    uint8_t salt;        // 0..15
    bool ncntKnown;
    uint8_t ncnt;        // 0..127; also "heard" of type 3
    uint8_t reportCount;
    Mc5Report report[MC5_REPORTS_MAX];

    // HN, type 3
    bool truncated;
    uint8_t heardCount;
    Mc5Heard heard[MC5_HN_MAX];
};

// Returns the frame length or Mc5Err. Never writes past out[cap - 1]. `out` must not overlap the buffer
// f.text, f.comment and f.name point into (a relay encodes into a second buffer). Values that do not fit are an error,
// never changed; fields of other types are ignored.
int mc5Encode(const Mc5Frame &f, uint8_t *out, size_t cap);

// Returns 0 or Mc5Err. Clears f first. `f` points into `in` for text, comment and name.
int mc5Decode(const uint8_t *in, size_t len, Mc5Frame &f);

// "DK5EN-98" -> base "DK5EN", SSID code 98. false for anything else: lower case, "DK5EN-", "DK5EN--1",
// "DK5EN-100", "DK5EN-000", an empty base or one above 9 characters.
bool mc5CallParse(const char *s, char base[10], uint8_t &ssid);
// Reverse; false when ssid is invalid or cap is too small (14 always fits).
bool mc5CallFormat(const char *base, uint8_t ssid, char *out, size_t cap);
// 16-bit relay hash, salt 0..15.
uint16_t mc5CallHash(const char *base, uint8_t ssid, uint8_t salt);
