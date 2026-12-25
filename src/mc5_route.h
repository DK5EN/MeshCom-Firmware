// MC5-ROUTE-01: personal messages over a learned path. Rules: docs/campaign-mc5-routing-20261218.md. Decisions and tables only:
// no Arduino, no heap, no radio, no log, no static RAM; the caller owns the state and the lock.
//
// Tasks (RAK4631): mc5RouteOnRx() runs in the radio task, mc5RouteOnCopy() in the loop. The caller puts a short critical section
// around each call. Both only copy and compare; mc5RouteOnCopy() also writes one body of at most MC5_TEXT_MAX bytes.
//
// A MeshCom 4 frame cannot carry a path. So everything a relay must hand on (raw hashes, hop, targeted, the body of types 16 and 17) is
// kept here by message id from the reception until the MeshCom 5 copy of the relayed MeshCom 4 frame is made.
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "mc5_frames.h"

#define MC5_ROUTE_PEERS 16                    // longest unused out first
#define MC5_ROUTE_CARRY 8                     // relayed frames waiting for their copy, oldest out first
#define MC5_ROUTE_SENT 32                     // ids this node has transmitted for others ("already forwarded")
#define MC5_ROUTE_LIFE_MS (48u * 3600000u)    // a path not confirmed for this long is gone; refreshed by each targeted ACK
#define MC5_ROUTE_FAILS 2                     // targeted attempts without ACK in a row, then
#define MC5_ROUTE_PAUSE_MS (60u * 60000u)     // flood for this long
#define MC5_ROUTE_NO_ACK 0xFFFFu
#define MC5_ROUTE_WAITS 8                     // own messages whose ACK may still come, oldest out first
#define MC5_ROUTE_WAIT_MS (10u * 60000u)
#define MC5_ROUTE_CARRY_MS (3u * 60000u)      // a carry entry whose copy never came

struct Mc5RoutePeer
{
    Mc5Station peer;
    uint8_t flags;        // private to mc5_route.cpp; 0 = free
    uint8_t fails;
    uint16_t fromNo;      // counter (id & 0x3FF) of the message `from` belongs to, MC5_ROUTE_NO_ACK = none
    Mc5Path to;           // learned: this node -> peer
    Mc5Path from;         // as travelled: peer -> this node
    uint32_t usedMs, toMs, pauseMs;
    uint32_t lastId;      // last message of the peer: the first copy of an id counts
};
struct Mc5RouteCarry { uint32_t id, ms; uint8_t type, hop; bool used, targeted; Mc5Path path; Mc5Path extra; };   // path = list to send, own hash in it
// An own message to a station: only its ACK clears failures, and only for it a path ACK (type 16) is believed. hash = station, salt 0.
struct Mc5RouteWait { uint32_t id, ms; uint16_t hash; bool used, targeted; };
struct Mc5RouteStats { uint32_t learned, targeted, pathAck, withBack, relayed, silent, failed, paused; };

struct Mc5RouteState
{
    Mc5RoutePeer peer[MC5_ROUTE_PEERS];
    Mc5RouteCarry carry[MC5_ROUTE_CARRY];
    Mc5RouteWait wait[MC5_ROUTE_WAITS];
    uint32_t sent[MC5_ROUTE_SENT];
    uint8_t sentNext;
    Mc5RouteStats st;
};

enum Mc5RouteVerdict : uint8_t
{
    MC5_RR_NORMAL = 0,   // flooded: duplicate check and relay decision as today
    MC5_RR_SILENT,       // targeted, not this node's turn, for this node, or already forwarded: never repeat on the radio. Display, ACK and upload as today
    MC5_RR_FORWARD       // targeted, this node's turn, not forwarded yet: transmit, also when the id is known. Never cancel or hold it
};

// True for the frames this module handles: type 0 to a station, 4, 16, 17. All others: not its business, the calls below return at once.
bool mc5RouteHandles(const Mc5Frame &f);

// A frame as received and decoded, not changed. Learns (types 16 and 17, also when the id is known), notes the way of a message for the
// path ACK, counts an ACK, stores the carry entry. known = the id is in the duplicate table already. relayOn = --mesh on; false: never
// MC5_RR_FORWARD, no carry entry. The caller has checked the block list before.
// - Own frame (sender = own): SILENT when targeted, else NORMAL, nothing stored.
// - The server flag does not stop learning: every gateway sets it when it relays ("uploaded already"). A path that only existed over the
//   server fails twice and is paused. From a station with the track flag nothing is learned.
// - The delivery of a store node (flooded, hop 0, one relay) teaches nothing: its only relay is the store node, not the way of the sender.
// - Flooded and known: no carry entry, the MeshCom 4 relay drops it as a duplicate.
// - Targeted, this node's turn: FORWARD, recorded as forwarded at once, also when a flooded copy of the id was heard before and not relayed.
//   While a flooded relay of the same id waits for its copy: SILENT, that one goes out.
// - A targeted frame with hop > relayCount, a body that does not decode, relayCount at the limit (flooded): nothing stored; targeted: SILENT.
Mc5RouteVerdict mc5RouteOnRx(Mc5RouteState &s, const Mc5Frame &f, const Mc5Station &own, bool known, bool relayOn, uint32_t now);

// The frame with this id does not go out after all: a relay that was dropped (ring full, loop, suppressed by the neighbour rules, ...), or the
// own MeshCom 5 copy was not sent. Takes back the carry entry and "forwarded"; for an own message: the attempt does not count.
void mc5RouteDropped(Mc5RouteState &s, uint32_t id);

// Turns a handled frame into the plain form mc4FromMc5() knows: 16 -> 4, 17 -> 0, targeted off, the relay list cut to the relays passed
// (relayCount - hop when targeted). f.text stays in the receive buffer. 0, or Mc5Err (f may be changed then: drop it).
int mc5RoutePlain(Mc5Frame &f);

// The MeshCom 5 copy of the MeshCom 4 frame going out now, decoded, before it is encoded again. gwId = _GW_ID (pn_retry.h). Returns true
// when f was changed; a new body is written to body[MC5_TEXT_MAX]. If the changed frame cannot be encoded, the caller sends the copy unchanged.
// - Sender is another station: its id is recorded as forwarded; with a carry entry the raw path, hop, targeted flag and type 16 / 17 body
//   are put back.
// - Own text ACK (type 4) to a station, `enabled`: the acknowledged message came targeted and the way to the station is usable -> targeted;
//   else the way of that message is known -> type 16, flooded (so a sender that floods learns the path, also after its restart).
// - Own message (type 0, to a station, ACK wanted, priority 0, plain or table-1 text), `enabled`: first attempt over a usable path ->
//   targeted, as type 17 while the peer does not know its way back and it fits. A repeat -> flooded, and the targeted attempt has failed.
// - Anything else: unchanged. Long text parts, EMCOM, RM1 and groups always flood.
bool mc5RouteOnCopy(Mc5RouteState &s, Mc5Frame &f, const Mc5Station &own, uint32_t gwId, bool enabled, uint32_t now, uint8_t *body);

// For the state line: n-th used peer, false = no more.
struct Mc5RouteView { Mc5Station peer; bool known, paused, backKnown; uint8_t relays, fails; uint32_t ageS; };
bool mc5RouteList(const Mc5RouteState &s, uint8_t n, uint32_t now, Mc5RouteView &v);
