# MC5-PIGGY-01: a MeshCom 5 copy after every MeshCom 4 frame

Status (2026-12-25): built, part of every firmware image (`tools/mc_build_defines.py` sets `MC5_ENABLED=1`), copies on
by default. The radio part runs on the ESP32 boards with RadioLib (not T5-ePaper, T-ETH-ELITE, external radio) and on
the RAK4631. Bench tests of 2026-12-18 passed for relay, direct message and gateway (below). **Open, planned for
2026-12-26:** bench measurement of MeshCom 4 reception with and without the copy, and a 24 h run.

## Goal

Bench nodes keep listening and sending in MeshCom 4. After a MeshCom 4 transmission, own frame or relayed frame, the node sends the
same content as a MeshCom 5 frame in the MeshCom 5 radio profile. One bench node listens in that profile and proves that the
frames arrive and say the same.

## How it works

- Own frames, retries, ACKs, HEY, HN, positions and relayed frames all leave through `doTX()`
  (`src/lora_functions.cpp`). The conversion hooks in there, after the transmission has started. A relay that heard only
  the MeshCom 4 copy needs no second code path: hop count and own callsign are already in the frame it sends.
- Loops: the full 32 bit message id is the same key for both formats. A frame is relayed once, whichever format it was
  heard in.
- Sequence on air:
  1. MeshCom 4 frame as before, with channel check (EU8: 433.175 MHz, 250 kHz, SF11, CR 4/6, sync word 0x2B).
  2. While it is on air: conversion into one static 255 byte buffer.
  3. Send done: switch to one spreading factor lower (EU8 SF10), CR 4/5, sync word 0x67. Guard gap 30 ms
     (`MC5_GAP_DEFAULT_MS`).
  4. MeshCom 5 frame, no channel check, same power. Mean 247 ms (35 bytes), longest 1,127 ms.
  5. Back to the MeshCom 4 profile, then receive.
- One flag "MeshCom 5 phase active" blocks the MeshCom 4 send gate, the receive-timeout restart and the spectral scan.
  The phase has its own deadline (`MC5_DEADLINE_MS`, 2.5 s, longer if the copy needs more airtime); deadline, error and
  watchdog restore the MeshCom 4 profile.
- A copy that is late or cannot be converted is not sent and is counted per reason. Track frames (`<`) are skipped.
- Switches are RAM only (`src/commands/cmd_bench.cpp`): `--listen 4/5`, `--mc5tx on/off`, `--mc5gap`, `--mc5sync`,
  `--mc5route`, and "Listen for" on the web setup page. A reboot returns to the defaults.

## Bench results (2026-12-18, gap 30 ms, 2 dBm)

Scripts `tools/bench/mc5_piggyback.py` and `tools/bench/mc5_mesh.py`. Nodes: DK5EN-1 Heltec V3, DK5EN-14 T-Deck Plus,
DK5EN-90 RAK4631, DK5EN-92 T-Beam.

- **Relay:** every board was the relay once. 43 of 48 messages heard, all 43 relayed once in both formats. Via the relay
  43 of 43 arrived at the MeshCom 5 listener and 41 of 43 at the MeshCom 4 listener. Path, hop count and duplicate check
  right everywhere.
- **Direct messages:** 60 of 60 delivered and acknowledged in all four format combinations, two of them on the retry.
- **Gateway:** 19 of 20 heard, all 19 uploaded once with unchanged id, gateway ACK back at the sender, in both formats.
- **T-Beam (SX127x):** missed about one copy in six with every sync word. The cause was found later (receiver switched
  off, [campaign-mc5-format](campaign-mc5-format-20261218.md)).
- **MeshCom 4 reception:** 291 of 330 direct with copies, 244 of 252 without; the gateway roles differed, so the
  comparison is repeated (the open measurement above).

Not covered: T-Beam to T-Beam (one board), range and weak signals (all nodes within a metre), more than one real hop,
v4.35p and v4.40a next to MeshCom 5, long run.

Bench rules: test messages to group 9999 or to own nodes (gateway tests use group 9, radio only), 2 dBm, every bench
node on the test server, DK5EN-98 is not touched.

## Message id: full 32 bits in every MeshCom 5 frame (operator, 2026-12-18)

The message id numbering stays. Every frame carries the id unchanged; the "wide" flag and the callsign-hash gateway ACK
are gone. One gateway ACK form: hop and id, 6 bytes. Cost 2.5 bytes per frame, about 10 ms at SF10 (calculated); gain:
one duplicate key and ACK and server matching as in MeshCom 4.

## Known side effects

- Each send makes the node deaf for gap plus 247 to 1,127 ms more.
- Nodes whose own frame waited over 60 s hold only 100 to 275 ms and can send into the MeshCom 5 frame.
- MeshCom 4 nodes cannot detect the MeshCom 5 frame with their channel check; near by it can cost them weak frames.
- While a node listens for MeshCom 5, the hold time for frames that waited long is computed from the MeshCom 5 airtime,
  about half of what it should be (`lora_time_on_air_ms()`).
- The phase deadline cuts the longest copies at SF12, and at SF11 with 125 kHz. Only manual radio settings reach this.
- A text or position with an unknown relay is relayed and uploaded with the shorter path.
- Narrow profiles (SF10 with 250 kHz, SF11 with 500 kHz): the MeshCom 4 scan is shorter than the guard gap, so the check
  before a send can miss the copy.

## Operator decisions (2026-12-18)

1. **Everything gets a copy:** own frames, positions and status frames, and all relayed frames including those of other
   stations.
2. **Receiving:** "Listen for: MeshCom 4 / MeshCom 5", default MeshCom 4. Sending does not depend on it. `--mc5tx off`
   suppresses the copy, for comparison runs.
3. Routing of personal messages: [campaign-mc5-routing](campaign-mc5-routing-20261218.md).

### What "Listen for: MeshCom 5" means for the radio

- Idle profile is MeshCom 5. To send: switch to MeshCom 4, channel check there, MeshCom 4 frame, gap, MeshCom 5 copy, back to MeshCom 5 receive.
- The node is a full participant in MeshCom 5. A frame it hears is checked for duplicates, shown, acknowledged and relayed:
  - **Text messages** appear as normal messages on display, web page and app.
  - **Relay:** in MeshCom 4 plus the MeshCom 5 copy, like every transmission (operator, 2026-12-18: must be backwards compatible). The
    message id is unchanged, so MeshCom 4 nodes that have the message already recognise it.
  - **Path of the rebuilt frame:** relay hashes are resolved from the neighbour matrix (operator, 2026-12-18): its rows plus its list of
    distant callsigns (`call[]`, `hz_call[]` in `src/nbr_matrix.h`), kept for 12 h. No extra table: hash every stored callsign and compare.
    Two stored callsigns with the same hash count as unknown. Unknown relays stay possible shortly after a reboot and when the
    matrix is full; they are left out of the path and counted. Expected: none after one status interval.
  - **Hardware and firmware of the sender** (only HEY carries them in MeshCom 5): taken from the neighbour matrix when the sender is known
    there. Otherwise (operator, 2026-12-18, corrected the same day): firmware 41 with sub-version `#`, hardware 0. Never the values of the
    node that rebuilds the frame. **Not firmware 0:** the server drops frames below its minimum firmware version, so the message would be
    lost there. 41 is the first version that can speak MeshCom 5. It applies to every rebuilt frame, not only to uploads: relays keep the
    sender's version, and another gateway may upload the frame. `nbrNoteFw()` stores 41 without a letter, also over a known "41a", until the
    next frame with the real value. Make sure that hardware 0 does not overwrite a known value, and test the released
    v4.41a.12.19 with such a frame.
  - **ACK received:** the MeshCom 5 copies of text ACK (type 4) and gateway ACK (types 5, 6) end the repeats of own messages, matched by the full id as today, or by the `{NNN}` number.
  - **ACK sent:** a direct message to this node heard in MeshCom 5 is answered as usual, MeshCom 4 ACK plus MeshCom 5 copy; it needs only the number.
  - **Positions, HEY, HN:** update node list and neighbour table as in MeshCom 4. The sender is in clear. A relay is a hash and is
    looked up among the stations the node knows; an unknown relay creates no entry.
  - **Gateway:** uploads with the unchanged message id and sends the gateway ACK. The server recognises the MeshCom 4 and the MeshCom 5
    copy as one message by the id. Uploads on the bench use group 9.
- It cannot hold after MeshCom 4 frames it does not hear. Before every send it checks the channel in both profiles.
- The selection is RAM only: a reboot returns to MeshCom 4.
