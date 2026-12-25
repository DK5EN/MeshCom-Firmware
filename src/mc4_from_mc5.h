// MeshCom 5 frame -> MeshCom 4 frame (campaign MC5-PIGGY-01, wave 5): the inverse of mc5_from_mc4.h.
// A node that listens for MeshCom 5 decodes the frame (mc5_codec.h), rebuilds the MeshCom 4 frame that carries the same message
// and hands it to the normal receive path of OnRxDone(): duplicate check, display, ACK, node list, upload, relay. Everything
// the MeshCom 4 parsers read comes out as the MeshCom 4 encoder would have written it; what MeshCom 5 does not carry is
// filled from the neighbour matrix or with fixed values (see "Not carried" below).
// Pure C++: no Arduino, no heap, no static RAM. The input is radio data (decoded by mc5Decode()), every length is safe.
//
// Not carried by MeshCom 5, and what the rebuilt frame has instead:
//   relay callsigns  hashes (salt 0) are looked up in the neighbour matrix (rows and distant list), the own callsign and the
//                    blocklist (Mc4Env::blocked: a blocked relay must stay in the path, the receive path drops the frame on it).
//                    Two different callsigns with one hash, or none: that relay is left out of the path and counted; the caller
//                    then must not read the path as "who heard whom" (Mc4Info::unknownRelays, lastUnknown, mc4PathGap()).
//   sender hw, fw    of a HEY: from the frame. Else the neighbour matrix row of the sender, else hardware 0, firmware 41, sub '#'.
//   MOD              Mc4Env::mod, the value of this node's own profile.
//   LASTHW           hardware of the last hop | 0x80 (the encoder's "last hop is the sender of this transmission" bit); 0x00 when
//                    the last relay of the frame is unknown, because then nobody knows who sent it.
//   gateway ACK id   bytes 1 to 4 of the MeshCom 4 ACK: gwAckIdOf(), fnv1a of the acked id, the same on every node. A gateway of an
//                    MC5_ENABLED build gives its own ACK this id too (gw_ack_frame.h), so both are one frame for the duplicate check.
//   FCS              the byte sum of the MeshCom 4 frame, as encodeAPRS() writes it.
// Remote management (type 24) is rebuilt as the RM1 text of mc5_rm.h, exactly the text mc5FromMc4() read it from; the tag is only
// carried, never computed. The header priority of a type 24 frame is left out like that of the other types.
// Priority and long text (types 0 and 6) have a MeshCom 4 form, a prefix of the text in this order, each optional: "[EMCOM] " (priority 1)
// or "[EMCOM!] " (2), then "(part/total) " for type 6; priority 0 and 3 write no marker. A native type 0 frame with priority 0 whose
// text itself starts with "(2/3) " renders to the same MeshCom 4 text as the type 6 frame: harmless, because both show the same
// text and mc5FromMc4() reads the MeshCom 4 text back as type 6 either way, so nothing is lost or invented. A rebuilt text that
// does not fit the frame is dropped (MC4_DROP_LONG), never cut.
// Not representable in MeshCom 4 and left out: the priority of every type but 0 and 6, the further position values (Mc5Frame::extra),
// the position field "course and speed" (K), the HEY salt, the relay hash form of the path. Hop counts above 7 do not exist in MeshCom 5.
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "mc5_codec.h"
#include "nbr_matrix.h"

#define MC4_FRAME_MAX 254   // longest frame encodeAPRS() writes (UDP_TX_BUF_SIZE - 1)
#define MC4_CALL_MAX 14     // callsign with SSID and NUL, as mc5CallFormat() writes it

// Why a MeshCom 5 frame has no MeshCom 4 form. mc4FromMc5() returns -reason; counters: uint32_t n[MC4_DROP_COUNT], n[-r]++.
enum Mc4Drop : int
{
    MC4_DROP_TEXT_KIND = 1,   // text kind 2 or 3: this version cannot read the text
    MC4_DROP_TEXT_DATA,       // compressed text that does not decode, or an ACK request on a counter above 999
    MC4_DROP_NUL,             // a text, comment or name with a NUL byte: MeshCom 4 would cut it
    MC4_DROP_LONG,            // the rebuilt frame is over the MeshCom 4 size limit
    MC4_DROP_PATH,            // the path is longer than a MeshCom 4 receiver decodes
    MC4_DROP_SENDER,          // sender callsign of one character: no MeshCom 4 form
    MC4_DROP_DEST,            // destination without a MeshCom 4 form (hashtag, one character, all digits, name too long)
    MC4_DROP_TYPE,            // a type this converter does not build (only reachable with a hand made Mc5Frame)
    MC4_DROP_HEY_PATH,        // a HEY with an unknown relay: its signal reports belong to the relays by position
    MC4_DROP_RM,              // type 24 with an unknown command number, a counter 0 on a command but sync, or a text off the RM1 grammar
    MC4_DROP_COUNT            // array size for counters (index 0 unused)
};

struct Mc4Env
{
    const NbrMatrix *nbr;   // neighbour matrix, may be null (then only the own callsign resolves)
    const char *ownCall;    // this node, "DK5EN-90", may be null
    uint8_t mod;            // MOD byte of this node's profile: (getMOD() & 0xF) | (country << 4)
    const char *blocked = nullptr;   // the blocklist as blockListGet() writes it ("DL1AB,DK5EN-1"), may be null
};

struct Mc4Info
{
    uint8_t relays;          // relay hashes in the MeshCom 5 frame
    uint8_t unknownRelays;   // of them left out of the path (unknown, or two callsigns with this hash)
    uint8_t hnDropped;       // neighbour report entries left out for the same reason (or marked as collision)
    bool lastUnknown;        // the LAST relay is unknown: the last hop of the rebuilt path is not the station that sent the frame
    bool senderKnown;        // hardware and firmware come from the frame or from the neighbour matrix
};

// One of these relay hashes is a callsign of the blocklist (text as in Mc4Env::blocked).
bool mc4RelayBlocked(const uint16_t *hash, uint8_t n, const char *blocked);

// What the rebuilt path may be used for (bit set = not): the path is shorter than the real one when a relay is unknown.
#define MC4_GAP_EDGES 1   // any relay unknown: no "who heard whom" edge from the path, no relay need from the path, not "heard from the sender"
#define MC4_GAP_LAST  2   // the last relay unknown: the last hop is wrong, so nobody was heard directly from it
inline uint8_t mc4PathGap(const Mc4Info &i) { return (uint8_t)((i.unknownRelays ? MC4_GAP_EDGES : 0) | (i.lastUnknown ? MC4_GAP_LAST : 0)); }

// What OnRxDone() does with a decoded MeshCom 5 frame, decided before the duplicate check.
enum Mc5Route : uint8_t
{
    MC5_ROUTE_DELIVER = 0,   // rebuild the MeshCom 4 frame and hand it to the normal receive path
    MC5_ROUTE_EXTENSION,     // types 16 to 31 but 24: valid, not known to this version: count, do not rebuild, do not hand on
    MC5_ROUTE_TARGETED       // f.targeted: the hashes are the relays still ahead; flooding it would be wrong: count, do not hand on
};

// The one place for later work: types 16 and 17, and a targeted frame (f.targeted: only the listed relays forward; the first
// relay hash that is the own hash decides whether this node may relay it). Until MC5-ROUTE-01 a targeted frame has its own result
// (MC5_ROUTE_TARGETED) and is neither rebuilt nor handed on: its hashes are the relays still ahead, not the ones behind, and
// rebuilt as a path they would flood a frame that was meant for a route.
Mc5Route mc5RouteDecide(const Mc5Frame &f);

// Rebuild into out[0..cap). Returns the MeshCom 4 length (> 0) or -Mc4Drop. `out` must not overlap the buffers f points into.
// Stack: 15 callsigns of resolver state (about 250 bytes) and 196 bytes for compressed text.
int mc4FromMc5(const Mc5Frame &f, const Mc4Env &env, uint8_t *out, size_t cap, Mc4Info &info);

// Short fixed word for a result of mc4FromMc5() (the negative value, or the Mc4Drop); "?" for anything else.
const char *mc4DropName(int reason);
