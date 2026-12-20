// MC5-APP-01: what a node does with a received MeshCom 5 frame of type 16 to 31 that has no MeshCom 4 form (16 to 23, 25 to 31;
// type 24 keeps its way through the converters). Decision only: no radio, no queue, no Arduino, no heap. Rules: format sheet,
// "Header" (targeted, flooded) and campaign MC5-ROUTE-01, rules 1 to 3.
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "mc5_frames.h"

#define MC5_SEEN_MAX 48   // own list, so that the 140 ids of an image do not push texts out of the MeshCom 4 one

struct Mc5Seen { uint32_t id[MC5_SEEN_MAX]; uint8_t flags[MC5_SEEN_MAX]; uint8_t next; };   // flags: 1 used, 2 forwarded, 4 delivered

struct Mc5RelayDo
{
    bool deliver;   // for this node (its own station, or a type for everybody: 18, 22, 23), and not delivered before
    bool forward;   // send `f` again as changed by mc5Relay()
};

// `f` is the decoded frame, `own` this node. Changes f only when forward is true: hop lowered by 1, flooded also the own hash (salt 0)
// appended. The text pointer stays in the receive buffer.
// - A frame from the own station: neither. A frame for the own station (types 16, 17, 19, 20, 21): deliver, never forward.
// - Type 18: deliver, never forward. Types 25 to 31: never deliver.
// - Flooded: forward once per id, when hop > 0, relayCount < MC5_RELAYS_MAX and the own hash is not in the list yet.
// - Targeted: forward once per id, only when hop > 0 and the own hash is at index relayCount - hop. Heard before its turn: silent,
//   and the later copy whose turn it is still goes out.
// - A body whose destination cannot be read: neither.
Mc5RelayDo mc5Relay(Mc5Seen &seen, Mc5Frame &f, const Mc5Station &own);
// The own frame was sent: its echo from a relay is nothing new.
void mc5SeenOwn(Mc5Seen &seen, uint32_t id);
