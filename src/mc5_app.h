// MC5-APP-01: the MeshCom 5 functions of a node that have no MeshCom 4 form, in one place: transfers of images, voice and files,
// relay of types 16 to 31, EMCOM proof and key, and the 0x4D frames of the apps (docs/mc5-app-api.md). It connects mc5_link, mc5_xfer,
// mc5_relay and the body codecs. No radio, no Bluetooth, no Arduino, no heap: the firmware calls in, and gives the functions of Mc5AppIo.
// Works only while the node listens for MeshCom 5. So a frame from here goes out in the profile the receiver already has: no
// switch of the modem, no MeshCom 4 twin.
//
// Threads: everything runs in the main loop, except mc5AppRadioIn(), which may run in the radio task (RAK4631): it only copies.
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "mc5_build.h"
#include "mc5_link.h"
#include "mc5_relay.h"
#include "mc5_time.h"
#include "mc5_xfer.h"

#define MC5_APP_RADIO_IN 4     // received frames waiting for the loop; full: the new one is dropped and counted
#define MC5_APP_RADIO_OUT 4    // frames waiting for the radio, relays first; full: relay dropped, own frames wait in their state machine
#define MC5_APP_PHONE_OUT 3    // frames waiting for the app; nothing is ever evicted, full = try again
#define MC5_APP_TEXT_MAX 700   // a text from SEND_TEXT, put together (LT_SEND_MAX)
#define MC5_APP_SENT_MEM 4     // texts remembered for that
#define MC5_APP_RESEND_MS 60000u   // the same reference and text within this time is the same message
// send the own key, then replace it: the old one goes out revoked, then the new one
#define MC5_KEYS_PER_HOUR 3
#define MC5_KEY_WINDOW_MS 3600000u
#define MC5_PROOF_PER_10MIN 10

struct Mc5AppIo
{
    bool (*listen5)();                                  // the node listens for MeshCom 5
    void (*own)(Mc5Station &me);
    uint32_t (*newId)();                                // message id with bits 10 and 11 = 0, never one of a MeshCom 4 message
    bool (*blocked)(const char *call);
    Mc5AirFn air;                                       // in the MeshCom 5 profile, also while a MeshCom 4 frame is on air
    bool (*phoneOut)(const uint8_t *frame, size_t len); // one 0x4D frame to the app; false = no room now, call again
    size_t (*phoneMax)();                               // longest frame the app link carries now, 0 = no app logged in
    // Sends a text as if typed in the app (long texts are split); returns Mc5Err or 0, the id of part 1 and the number of parts.
    int (*sendText)(uint8_t prio, const char *dest, const char *text, size_t len, uint32_t &id, uint8_t &parts);
    // --mesh on. false: frames of others are still delivered to the app, but never forwarded, targeted ones too (as MeshCom 4: checkMesh()
    // closes the relay whether or not the path names this node). Own frames are not relays and go on. Not set (null) counts as on.
    bool (*relayOn)();
    // MC5-TIME-01 (mc5_time.h). Both may be null. liveTime: true only while a live NTP or GPS source exists (never a clock set from a received
    // frame); utcMs = the time of the source now, source = MC5_TIME_NTP or MC5_TIME_GPS. timeIn: a valid time frame of another station, only
    // while the function is switched on; call = its callsign with SSID.
    bool (*liveTime)(uint64_t &utcMs, uint8_t &source);
    void (*timeIn)(const Mc5TimeFields &t, const char *call);
};

struct Mc5AppStats { uint32_t rx, rxDropped, relayed, relayDropped, sent, phoneIn, phoneBad; };

void mc5AppInit(const Mc5AppIo &io);

// --- app side ---
void mc5AppPhoneIn(const uint8_t *frame, size_t len, uint32_t now);   // [length][0x4D][op]..., one frame
void mc5AppPhoneGone();          // disconnect or other owner: the app has to send QUERY again
void mc5AppListenChanged();      // after --listen; to 4: transfers end (reason 9), queues are emptied, STATE goes to the app

// --- time frame (type 18, mc5_time.h): off by default. Off: neither sent nor applied. On: first frame within 30 s, then every 8 to 10 min
// unless another node was heard sending the same time. Only with a live source (Mc5AppIo::liveTime), stamped when the radio takes the frame.
void mc5AppTimeSwitch(bool on, uint32_t now, uint32_t rnd);
bool mc5AppTimeOn();

// --- radio side ---
void mc5AppRadioIn(const uint8_t *frame, size_t len);   // a frame whose type is 16 to 31 but not 24, as received; copies only
bool mc5AppTxPending();                                 // something waits for the radio
bool mc5AppTxFirst();                                   // the next frame is a proof that goes before normal messages
bool mc5AppTxTargeted();                                 // the next frame has a way (targeted): the radio needs the class of its hold before it takes it
size_t mc5AppTxTake(uint8_t *out, size_t cap);          // the next frame, encoded; 0 = none. Then call mc5AppTxEnded() once
void mc5AppTxEnded(bool sent, uint32_t now);            // false: not sent (channel busy too long, radio error): it stays first in the queue, 3 times
// now = when the radio finished the send: the answer waits of a transfer frame count from there, not from when it was queued (mc5TxSent)

// --- loop ---
void mc5AppStep(uint32_t now);
const Mc5AppStats &mc5AppStats();
void mc5AppPrint(void (*line)(const char *text));       // state for --mc5 status: counters and transfers, no callsigns, no content
