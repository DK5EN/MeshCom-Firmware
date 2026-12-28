// MeshCom 4 frame (raw on-air bytes) -> MeshCom 5 frame (campaign MC5-PIGGY-01, wave 1).
// Port of convert() in tools/lora_corpus/mc5_vectors.py. Pure C++: no Arduino, no heap, no static RAM.
// Nothing in the firmware calls it yet and nothing is transmitted. The input is radio data: every length is safe.
#pragma once

#include <stddef.h>
#include <stdint.h>

// Why a frame gets no MeshCom 5 copy. mc5FromMc4() returns -reason; counters: uint32_t n[MC5_SKIP_COUNT], n[-r]++.
enum Mc5Skip : int
{
    MC5_SKIP_FRAME = 1,   // not a MeshCom 4 frame this code knows: structure, callsign or address form, unknown type
    MC5_SKIP_APRS,        // LoRa APRS track frame ('<')
    MC5_SKIP_ACK_LEGACY,  // 7 byte ack without the acked id
    MC5_SKIP_HOP,         // gateway ack with hop above 7 (not a frame handleACK() accepts)
    MC5_SKIP_SENDER,      // sender callsign has no MeshCom 5 form
    MC5_SKIP_RELAYS,      // more than 15 relays
    MC5_SKIP_RELAY_CALL,  // relay callsign has no MeshCom 5 form
    MC5_SKIP_DEST,        // destination has no MeshCom 5 form
    MC5_SKIP_GROUP,       // group number outside 1..131071 or with leading zeros
    MC5_SKIP_TEXT_LEN,    // text longer than 195 bytes
    MC5_SKIP_POS_DEST,    // position frame not addressed to '*'
    MC5_SKIP_POS_FORM,    // position payload outside the strict layout (head, tail keys, values, leftovers)
    MC5_SKIP_POS_SYMBOL,  // symbol table or symbol outside 0x21..0x7E
    MC5_SKIP_POS_TEXT,    // comment or name longer than 31 bytes
    MC5_SKIP_POS_REV,     // "#" with an empty name: MeshCom 5 cannot tell it from no name
    MC5_SKIP_HEY_FORM,    // HEY payload not exactly "R[n;]{[cnt,]rssi,snr;}", canonical numbers, in range
    MC5_SKIP_HEY_DEV,     // HEY without trailer or with a firmware sub-version outside 0x21..0x7E
    MC5_SKIP_HN_FORM,     // neighbour report not "R<heard>;N<n>[+];{call,[rssi,]snr;}", counts do not agree, over 8 entries
    MC5_SKIP_HN_RELAYED,  // neighbour report with hop above 0 or relays
    MC5_SKIP_HN_CALL,     // callsign in a neighbour report has no MeshCom 5 form
    MC5_SKIP_AT_OTHER,    // '@' frame that is not HEY, HG or HN
    MC5_SKIP_ENCODE,      // a value does not fit the MeshCom 5 field, or the output buffer is too small
    MC5_SKIP_COUNT        // array size for counters (index 0 unused)
};

// MeshCom 4 frame exactly as sent -> MeshCom 5 frame. Returns the MeshCom 5 length (> 0) or -Mc5Skip. The message id is
// carried unchanged, the hop count of a data frame is clamped to 7 like a relay does, "VIA,DEST" is read as DEST.
// A text frame carries two optional prefixes of its MeshCom 4 text, in this order: "[EMCOM] " (priority 1) or "[EMCOM!] " (2), then
// "(part/total) " (type 6: total 2..16, part 1..total, no leading zeros, counter at most 999). Each is cut off only when at least one
// byte of text is left behind it (an ACK request tail "{NNN" does not count); anything else stays text of a type 0 frame, byte for byte.
// compress: text kind 1 via mc5TextPack when it is shorter. `out` must not overlap `mc4`. Stack: one Mc5Frame plus 195 bytes.
int mc5FromMc4(const uint8_t *mc4, size_t len, bool compress, uint8_t *out, size_t cap);

// Short fixed word for a result of mc5FromMc4() (the negative value, or the Mc5Skip); "?" for anything else.
const char *mc5SkipName(int reason);
