// MC5-APP-01: one outgoing (Mc5XferTx) and one incoming (Mc5XferRx) transfer of an image, a voice message or a file. Pure state
// machines: no radio, no link, no Arduino, no heap; time and airtime come from the caller. States and timeouts: format sheet, "Transfer:
// states and timeouts". The caller feeds events in and calls the step function in every loop until it returns MC5_DO_NOTHING.
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "mc5_frames.h"

#define MC5_WINDOW 16            // blocks between two polls
#define MC5_XFER_TRIES 8         // polls or probes in a row without progress; offers: MC5_OFFER_TRIES
#define MC5_OFFER_TRIES 10       // offers in seek (flooded) and greet (targeted); 3 were too few over 3 or 4 relays
#define MC5_OFFER_HOPS 4         // hop limit of a flooded offer or status
#define MC5_APP_WAIT_MS 3000u    // an app has this long for RX_ACK; a TX_NEED is repeated after it
#define MC5_VERIFY_MS 15000u     // all blocks confirmed, "done" not there yet: probe
#define MC5_IDLE_MS 120000u      // incoming: nothing heard, another sender may take the place
#define MC5_KEEP_MS 600000u      // incoming: how long a finished or silent transfer can be resumed or asked about
#define MC5_MARGIN_MS 2000u

// MC5-TIMING: frames of types 16 to 23 do not wait like a relayed message (4500 ms + 0..10 slots of 35 ms). After every frame heard or
// sent their hold is MC5_HOLD_*_BASE_MS plus 0..MC5_HOLD_*_SLOTS slots of 35 ms. T: frames with a given way (16, 19, 20, 21 targeted);
// F: flooded frames (18, 19, 21, 22, 23; several relays hear the same frame, so more slots). The sender leaves the channel to other
// traffic for MC5_BREATH_MS after every MC5_BREATH_EVERY_MS of sending: longer than the hold of a normal message (3000 ms + 350) and
// of a relay (4850).
#define MC5_HOLD_T_BASE_MS 300u
#define MC5_HOLD_T_SLOTS 10u
#define MC5_HOLD_F_BASE_MS 500u
#define MC5_HOLD_F_SLOTS 40u
#define MC5_HOLD_SLOT_MS 35u
#define MC5_HOLD_T_MAX_MS (MC5_HOLD_T_BASE_MS + MC5_HOLD_T_SLOTS * MC5_HOLD_SLOT_MS)
#define MC5_HOLD_F_MAX_MS (MC5_HOLD_F_BASE_MS + MC5_HOLD_F_SLOTS * MC5_HOLD_SLOT_MS)
#define MC5_BREATH_EVERY_MS 10000u
#define MC5_BREATH_MS 7000u
#define MC5_ECHO_EXTRA_MS 3000u   // over a relay: the next block waits until the first relay was heard to pass the last one on, at most this much longer
#define MC5_TX_SENT_API 1        // mc5TxSent() exists (test/test_mc5_xfer_sim asks for it)
#define MC5_RX_SLOTS 3           // blocks waiting for the app

typedef uint32_t (*Mc5AirFn)(size_t frameLen);   // airtime in ms of a MeshCom 5 frame of that length in the present profile

enum Mc5Do : uint8_t { MC5_DO_NOTHING = 0, MC5_DO_SEND, MC5_DO_NEED, MC5_DO_REPORT, MC5_DO_OFFER, MC5_DO_DATA };

struct Mc5XferOut   // filled according to the returned Mc5Do
{
    uint8_t type;                 // SEND: frame type 19, 20 or 21
    bool targeted;                // SEND: true: way `path`, hop = path.count; false: flooded with hop MC5_OFFER_HOPS
    Mc5Path path;
    uint8_t body[MC5_TEXT_MAX];   // SEND: body; DATA: block for the app
    uint8_t len;
    uint16_t xid;                 // NEED, REPORT, DATA
    uint8_t index, count;         // NEED: first block and number; DATA: index
    uint8_t state, reason, done, total;   // REPORT (TX_STATE or RX_STATE)
};

struct Mc5XferTx
{
    uint8_t phase;                // 0 = idle; others private to mc5_xfer_tx.cpp
    Mc5Offer offer;               // offer.to = receiver
    Mc5Path path;                 // sender -> receiver, valid when havePath
    bool havePath, needAsked, reportDue;
    uint8_t total, tries, offers, floods, state, reason, shrinks;   // shrinks: answers that replaced the map by a smaller one
    uint8_t map[32];              // confirmed by the receiver
    uint8_t cacheIdx[2], cacheLen[2], cache[2][MC5_BLOCK_MAX];   // blocks from the app, cacheLen 0 = empty
    uint8_t winLeft, cursor, pollIdx;
    uint32_t tNext, tDeadline, tAsked;
    uint32_t tQueued;             // the frame of the last SEND was queued now; mc5TxSent() moves tNext and tDeadline to the time it left
    bool sentPending, lastBlock;
    uint32_t lastAir;             // airtime of that frame
    uint32_t tBreath;             // the end of the last breather (or the first block)
    bool breathSet;
    bool sentIsBlock;             // the frame of the last SEND was a block (type 20), also a poll again
    bool waitEcho;                // the first relay was not yet heard with the last block
    uint32_t tEchoEnd;            // until then the next block waits for it
    Mc5AirFn air;
};

// false: a transfer is running, or the offer is not valid (kind, size, block length, digest are taken over as given).
bool mc5TxStart(Mc5XferTx &t, const Mc5Offer &o, Mc5AirFn air, uint32_t now);
// TX_DATA of the app. false: not asked for, wrong length for this index, or another transfer.
bool mc5TxData(Mc5XferTx &t, uint16_t xid, uint8_t index, const uint8_t *data, size_t len);
// Type 21 from the radio. Ignored unless sender and xid fit.
void mc5TxStatus(Mc5XferTx &t, const Mc5Station &from, const Mc5Status &s, uint32_t now);
// The way back (receiver -> sender): the relay hashes a flooded status has collected. Goes into the targeted offer.
void mc5TxBackPath(Mc5XferTx &t, const Mc5Path &back);
bool mc5TxCancel(Mc5XferTx &t, uint16_t xid, uint32_t now);
// The frame of the last SEND has left the radio (sent) or was dropped (!sent); `now` = the time its transmission ended. Call it exactly
// once per SEND, in the order of the radio queue. The waits of the sender start there, not when the frame was queued (it may have waited
// its hold): the answer deadline at the end of the transmission, the channel share at its start (gap counted from start to start). After
// MC5_BREATH_EVERY_MS of sending the next block waits MC5_BREATH_MS more (time, not blocks: over several relays a block takes longer).
// Until the call the step returns nothing and mc5TxStart refuses; a SEND never reported is taken as sent after 90 s. A call without a
// frame waiting is ignored.
void mc5TxSent(Mc5XferTx &t, bool sent, uint32_t now);
// Heard: an own block (type 20, targeted) as the first relay passed it on. While that relay still looks for its turn it does not hear the next
// block (bench 2026-12-19: 10 of 58 blocks sent twice), so the sender waits for it. Never a condition: without an echo it goes on by itself.
void mc5TxEcho(Mc5XferTx &t, uint32_t now);
// radioFree: nothing else waits to be sent. SEND is returned only then, and not before the channel share allows it.
Mc5Do mc5TxStep(Mc5XferTx &t, bool radioFree, Mc5XferOut &out, uint32_t now);

struct Mc5RxSlot { uint8_t len, index; bool given; uint32_t t; uint8_t data[MC5_BLOCK_MAX]; };
struct Mc5RxAux   // private to mc5_xfer_rx.cpp: one pending refusal of a second sender, and the report of a transfer that has ended
{
    bool refuseDue, refuseFlood, refuseHasPath;
    uint8_t refuseReason;
    uint16_t refuseXid;
    Mc5Station refuseTo;
    Mc5Path refusePath;           // flooded: the way the offer came on; targeted: the way back
    uint16_t repXid;
    uint8_t repState, repReason, repDone, repTotal;
};
struct Mc5XferRx
{
    uint8_t phase;                // 0 = idle; others private to mc5_xfer_rx.cpp
    Mc5Station from;
    Mc5Offer offer;               // offer.back = way to the sender when offer.hasBack
    Mc5Path travelled;            // way sender -> receiver of the last flooded offer
    uint8_t total, state, reason;
    uint8_t map[32];              // confirmed by the app
    bool offerDue, answerDue, answerFlood, reportDue, haveSeen;
    Mc5RxSlot slot[MC5_RX_SLOTS];
    uint32_t tLast, tAnswer;
    Mc5RxAux aux;
    Mc5AirFn air;
};

// Type 19 from the radio. travelled: the relay hashes of a flooded offer, nullptr for a targeted one. appReady: an app has sent QUERY in
// this session. blocked: the operator has blocked the sender. A refusal is answered too (one SEND), without touching a running transfer.
void mc5RxOffer(Mc5XferRx &r, const Mc5Station &from, const Mc5Offer &o, const Mc5Path *travelled, bool appReady, bool blocked, Mc5AirFn air, uint32_t now);
void mc5RxBlock(Mc5XferRx &r, const Mc5Station &from, const Mc5Block &b, uint32_t now);   // type 20
bool mc5RxAck(Mc5XferRx &r, uint16_t xid, uint8_t index, uint32_t now);                   // RX_ACK; false = unknown transfer
bool mc5RxHave(Mc5XferRx &r, uint16_t xid, const uint8_t map[32], uint32_t now);          // RX_HAVE: replaces the map
bool mc5RxDone(Mc5XferRx &r, uint16_t xid, bool digestRight, uint32_t now);               // RX_DONE
bool mc5RxCancel(Mc5XferRx &r, uint16_t xid, uint32_t now);                               // CANCEL of the own app
void mc5RxStatus(Mc5XferRx &r, const Mc5Station &from, const Mc5Status &s, uint32_t now); // type 21 "cancelled" from the sender
void mc5RxQuery(Mc5XferRx &r);                                                            // an app has sent QUERY: offer again
Mc5Do mc5RxStep(Mc5XferRx &r, bool radioFree, Mc5XferOut &out, uint32_t now);
