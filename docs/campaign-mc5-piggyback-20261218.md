# MC5-PIGGY-01: bench nodes send a MeshCom 5 copy after every MeshCom 4 frame

Status: plan reviewed by an independent critic and decided by the operator (2026-12-18). Waves 1 and 2 built and host-tested, not on a radio yet.
Base: `8a8de526`. The MeshCom 5 send phase is not part of the formal models (`specs/tla/rxflags.tla`).

## Goal

Bench nodes keep listening and sending in MeshCom 4. After a MeshCom 4 transmission, own frame or relayed frame, the node sends the
same content as a MeshCom 5 frame in the MeshCom 5 radio profile. One bench node listens in that profile and proves that the
frames arrive and say the same.

## Key design point

- Own frames, retries, ACKs, HEY, HN, positions and relayed frames all leave through `doTX()` (`src/lora_functions.cpp:3072`). The
  conversion hooks in there, after the transmission has started. A relay that heard only the MeshCom 4 copy needs no second
  code path: hop count and own callsign are already in the frame it sends.
- Loops: full 32 bit message id, the same key for both formats. A frame is relayed once, whichever format it was heard in.

## Sequence on air

1. MeshCom 4 frame as today, with channel check (EU8: 433.175 MHz, 250 kHz, SF11, CR 4/6, sync word 0x2B).
2. While it is on air: convert into one static 255 byte buffer. Time 4 to 11 ms, estimate.
3. Send done: switch to SF10, CR 4/5, sync word 0x56 (works on all three chip families, `docs/syncword-onair-20261121.md`). Guard
   gap, start value 30 ms, measured in wave 4.
4. MeshCom 5 frame, no channel check, same power. Mean 247 ms (35 bytes), longest 1,127 ms.
5. Back to the MeshCom 4 profile, then receive.

## Rules for the radio part (from the critic, checked in the code)

- One flag "MeshCom 5 phase active" blocks the MeshCom 4 send gate, the receive-timeout restart and the spectral scan. Without it the ESP32
  starts the next MeshCom 4 send in the wrong profile during the gap, because the send-done branch clears `bEnableInterruptTransmit` first.
- The phase has its own deadline of 2.5 s on every board. Deadline, error and watchdog all restore the MeshCom 4 profile and clear `tx_is_active`.
  nRF52 has no send watchdog today; the ESP32 watchdog restores no profile.
- nRF52: not through `lora_setchip_*` (chip reset with 30 ms fixed delay). Only `SetTxConfig` plus sync word, explicit restore before receive.
  `OnTxDone` runs in the radio task and only sets "due"; the loop switches and sends when the SPI bus is free of Ethernet. Nothing after a send timeout.
- Units differ: CR 4/5 is 1 on nRF52 and 5 on ESP32; 250 kHz is 1 and 250.0.
- Late by more than 100 ms or not convertible: no MeshCom 5 frame, counted per reason. Send-done time is stamped in the interrupt.
- Track frames (`<`) are skipped. The existing send guards cover both frames. MeshCom 5 airtime is booked separately.
- Listening version MeshCom 5: see operator decision 2. MeshCom 5 frames are diverted at the top of `OnRxDone`; the mode survives a profile
  reload by other commands.
- All switches live in RAM only: a reboot returns the node to plain MeshCom 4.

## Waves

| Wave | Content                                                                                                                                                                                | Files                                                                                                                                          | Who                                                   | Acceptance                                                                                                          |
| ---- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------- | ----------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------- |
| 1    | Conversion on the host, input is a plain field struct. Positions from the payload text (missing and zero stay different) with reverse check; gateway ACK from raw bytes                | new `src/mc5_from_mc4.h/.cpp`, `test/test_mc5_from_mc4/`, golden pairs with invented callsigns                                                 | 1 implementer, Opus advisor                           | same bytes and same refusals as Python over the captured frames (local run, stays outside the repo)                 |
| 2    | ESP32: profile switch, send sequence, listen mode, commands `--listen 4/5`, web selection "Listen for", test command `--mc5tx on/off`, counters                                        | new `src/mc5_radio.h/.cpp`, hooks in `lora_functions.cpp`, `esp32_main.cpp`, `command_functions.cpp`, `lora_setchip.cpp`, `src/web_functions/` | 1 implementer, Opus advisor                           | host test of every path incl. late, error, deadline; Heltec V3 to T-Deck: first MeshCom 5 frame on the bench        |
| 3    | RAK4631: the same sequence                                                                                                                                                             | `nrf52_main.cpp`, `nrf52_radio.cpp`                                                                                                            | 1 implementer, Opus advisor                           | RAK frame decoded by the T-Deck; Ethernet traffic running at the same time                                          |
| 4    | Bench, own frames: guard gap on the slowest pair, then every pair once, listener on each of the four nodes in turn                                                                     | `tools/bench/mc5_piggyback.py`, report                                                                                                         | orchestrator                                          | below                                                                                                               |
| 5    | MeshCom 5 reception as a full node: rebuild the MeshCom 4 frame from the MeshCom 5 frame and hand it to the existing receive path (duplicates, display, ACK, node list, upload, relay) | new `src/mc4_from_mc5.h/.cpp`, hook at the top of `OnRxDone`                                                                                   | 1 implementer, Opus advisor with a hostile-input lens | host: MeshCom 4 to 5 to 4 keeps id, path, payload for the captured frames; damaged frames harmless; bench in wave 6 |
| 6    | Bench, relay: origin sends only MeshCom 4, relays send both                                                                                                                            | same script                                                                                                                                    | orchestrator                                          | below                                                                                                               |
| 7    | Full gate, docs. No 24 h run (operator, 2026-12-18: fast implementation and testing); it comes later as its own step                                                                   | docs                                                                                                                                           | orchestrator                                          | gate green                                                                                                          |

The orchestrator owns `platformio.ini`, `variant-ini-effective.json`, `regression_select.py`, suite map and all hook lines. One implementer at
a time, `pio` is serial. Release images without the bench flag must keep their size in every wave.

## Test matrix

Nodes: V3 = DK5EN-1 Heltec V3, TD = DK5EN-14 T-Deck Plus, RAK = DK5EN-90 RAK4631 (all SX1262, the RAK with another radio library),
TB = DK5EN-92 T-Beam (SX127x). "L4"/"L5" = listens for MeshCom 4/5. Test messages: group 9999 or direct to own nodes, 2 dBm. 20 frames per
case, about 12 s apart. Pass, unless stated: at least 19 of 20, content and id equal, skipped copies count as missing.

**A. Radio, every board to every board (wave 4).** One node is L5, the three others send in turn and are L4.

| Run | L5               | Senders (MeshCom 4 + copy) | Checked at the L5 node              | Checked at the L4 nodes                                  |
| --- | ---------------- | -------------------------- | ----------------------------------- | -------------------------------------------------------- |
| A0  | none, copies off | all four                   | -                                   | baseline MeshCom 4 delivery                              |
| A1  | TD               | V3, TB, RAK                | copy decoded, equal to the original | MeshCom 4 delivery as in A0, no MeshCom 5 frame reported |
| A2  | V3               | TD, TB, RAK                | same                                | same                                                     |
| A3  | TB               | V3, TD, RAK                | same                                | same                                                     |
| A4  | RAK              | V3, TD, TB                 | same                                | same                                                     |

Before A1: shortest safe gap on TB and RAK, in steps of 10 ms.

**B. Every frame type (wave 4, direct; wave 6, relayed).** Sender V3 and RAK, L5 at TD, 3 frames each, all must arrive: group text, `*` text only if the
node sends it by itself, direct message with ACK request, text ACK, gateway ACK, position with and without sensor values, HEY, neighbour
report, shortest text, 149 byte text, umlauts and emoji, text that does not compress.

**C. Relay (wave 6).** Sender S, relay R, receiver T. Each row runs with every board as R. Copies of S and of R are told apart by path and hop count in
the log before the duplicate check, because all nodes on the bench also hear S directly.

| Run | S sends        | R listens | T listens | Proves                                                             |
| --- | -------------- | --------- | --------- | ------------------------------------------------------------------ |
| C1  | MeshCom 4 only | L4        | L5        | relay builds the copy by itself                                    |
| C2  | MeshCom 4 only | L4        | L4        | MeshCom 4 relay unchanged                                          |
| C3  | both           | L5        | L4        | backwards compatible: rebuilt MeshCom 4 frame, same id, shown once |
| C4  | both           | L5        | L5        | MeshCom 5 all the way                                              |

Also in C: R sends each id once, hop count one lower, own callsign or hash in the path once, a second relay in the chain does not send it back.

**D. Direct messages and ACK (wave 6).** 10 messages per case, direct and through a relay. Pass: shown once, ACK seen by the sender, no repeat after the ACK.

| Run | Sender | Recipient |
| --- | ------ | --------- |
| D1  | L4     | L4        |
| D2  | L4     | L5        |
| D3  | L5     | L4        |
| D4  | L5     | L5        |

D4 runs in both directions for V3-RAK and TD-TB, so every board is sender and recipient.

**E. Gateway (wave 6, RAK as gateway).** L4 and L5, test messages to **group 9** (operator, 2026-12-18): radio only, the server hands them to no other
gateway. The gateway itself uploads group 9 like every group, so the upload path is tested. Pass: gateway ACK reaches the sender in both formats;
one upload per message with unchanged id, also when the RAK hears both copies. The gateway role is on only during this block. All other blocks use
group 9999.

**Server (operator, 2026-12-18):** every bench node uses the test server TT, also with the gateway role off; `identity_guard.py` refuses a gateway on
any other server. Runs A1 to A4 of that evening had DK5EN-1 on the live server OE.

**Results, 2026-12-18 evening** (firmware `8f3d219e`, gap 30 ms, 2 dBm; scripts `tools/bench/mc5_piggyback.py` and `tools/bench/mc5_mesh.py`):

- **C, relay:** every board was the relay once. 43 of 48 messages heard, all 43 relayed once in both formats. Via the relay 43 of 43 arrived at the
  MeshCom 5 listener and 41 of 43 at the MeshCom 4 listener. Path, hop count and duplicate check right everywhere.
- **D, direct messages:** 60 of 60 delivered and acknowledged in all four combinations, two of them on the retry.
- **E, gateway:** 19 of 20 heard, all 19 uploaded once with unchanged id, gateway ACK back at the sender, in both formats.
- **Sync word, RAK4631 and T-Beam listening:** 0x73 RAK 49 of 49, T-Beam 39 of 49; 0x55 47 and 42 of 49, with 20 receive errors at the RAK, 18 of them
  during a MeshCom 4 frame: ruled out; 0x56 47 and 41 of 47. 0x67 (operator, 2026-12-18) has the largest distance to 0x12, 0x34 and 0x2B (3 steps per
  digit) and is being measured.
- **T-Beam (SX127x):** misses about one copy in six with every sync word, without an error in the log. Open.
- **MeshCom 4 reception:** 291 of 330 direct with copies, 244 of 252 without; gateway roles differed, comparison is repeated.

**F. Old firmware next to it (wave 6).** One board (V3) with the released v4.41a.12.19: receives A-type traffic and the rebuilt frames of C3, shows each
message once, answers direct messages, reports no damaged or unknown frames beyond the baseline.

**G. Disturbances (waves 4 and 6).** Each 5 times on every board: "Listen for" changed while sending; web page loading while sending; RAK with Ethernet
traffic; two nodes sending at once; frame queued during the copy; reboot in L5 comes back in L4; power, frequency or spreading factor command in L5. Pass: node
receives again within 5 s in the selected version, no reboot, no send in the wrong profile.

**H. Host, without radio (every wave).** Converter MeshCom 4 to 5 to 4 over the captured frames, damaged frames, send sequence with late, failed and
missing send-done, full gate.

Not covered: T-Beam to T-Beam (one board), range and weak signals (all nodes within a metre), more than one real hop, v4.35p and v4.40a, long run.

Air time: A 70 min, B 15 min, C 65 min, D 30 min, E and F 30 min, G 30 min (estimates from 12 s spacing).

Stop rule for waves 4 to 6: DK5EN-98 is not touched, but its existing log is compared before and after (read only). Clearly fewer received frames: stop.

## Message id: full 32 bits in every MeshCom 5 frame (operator, 2026-12-18)

The message id numbering stays. Until now a MeshCom 5 frame carried 12 of the 32 bits, the rest (node id from the MAC address) could not be
recovered from the callsign. Change to format, codec, Python counterpart, converter and test vectors:

- Every frame carries the id unchanged, the "wide" flag and its special rules go away.
- One gateway ACK form: hop and id, 6 bytes. The callsign hash, the type with the hash and the id-to-hash cache go away.
- Cost: 2.5 bytes per frame, about 10 ms at SF10 (calculated); gateway ACK 6 instead of 5 bytes, same airtime.
- Gain: one duplicate key, ACK matching and server matching as in MeshCom 4, less code.

This replaces the choice in the concept, section 4.2, which had rejected 32 bits for the size.

## Cost

- Flash RAK4631: codec 9.9 KB (measured) plus conversion and radio part, estimate 7 to 10 KB, about 50 KB free after the codec. Bench build only; measured in
  waves 1 and 3.
- RAM: about 500 B static (estimate). Loop stack headroom on nRF52 is checked in wave 3.

## Known side effects

- Each send makes the node deaf for gap plus 247 to 1,127 ms more.
- Nodes whose own frame waited over 60 s hold only 100 to 275 ms and can send into the MeshCom 5 frame. Counted, not a fault here.
- MeshCom 4 nodes cannot detect the MeshCom 5 frame with their channel check; near the bench it can cost them weak frames.
- Live relays in range, possibly DK5EN-98, repeat group 9999 test frames in MeshCom 4, as with every bench test today.

## Follow-ups

- While a node listens for MeshCom 5, the hold time for frames that waited long is computed from the MeshCom 5 airtime, about half of what it
  should be (`lora_time_on_air_ms()`).
- The gateway ACK of MeshCom 5 does not carry the ACK's own id (MeshCom 4 bytes 1 to 4). Wave 5 needs a rule for it when it rebuilds the frame.
- The 2.5 s deadline (RAK: 2.0 s send timeout) cuts the longest copies at SF12, and at SF11 with 125 kHz. Only manual settings reach this, no
  country profile. The node recovers, the copy is lost.
- RAK: low-power sleep (`nrf52_sleep.cpp`) knows nothing of MeshCom 5. Loop stack: `--mc5` prints the lowest free value; load the messages page
  while sending before trusting it.
- RAK: the send-done time is taken in the radio task. If the loop is busy, the logged wait is shorter than the real gap.
- A text or position with an unknown relay is relayed and uploaded with the shorter path. MeshCom 4 nodes then see the relaying node as if it had
  heard the sender directly, and the hop limit of a gateway can let one hop more through.
- Narrow profiles (SF10 with 250 kHz, SF11 with 500 kHz): the MeshCom 4 scan is shorter than the guard gap, so the check before a send can miss the
  copy. A longer MeshCom 5 scan would close it.
- T-Beam (SX127x) missed 10 of 75 copies on 2026-12-18, nine of them without a send of its own or an error in the log. Cause unknown; compared with the
  sync words 0x73 and 0x55.
- `relayOnce()` and `parseLine()` in two test suites should move to `test/support/`.

## Not in this campaign

Receive window after each MeshCom 4 frame, older
firmware v4.35p and v4.40a next to MeshCom 5, upstream.

## Operator decisions (2026-12-18)

1. **Scope: everything gets a copy**, own frames, positions and status frames, and all relayed frames including those of other stations.
   Test messages we send ourselves stay in group 9999 or go to own nodes.
2. **Receiving: one dedicated node at a time, on all four boards** (RAK4631, T-Beam, T-Deck Plus, Heltec V3). The web interface gets the selection
   "Listen for: MeshCom 4 / MeshCom 5", default MeshCom 4. Sending does not depend on it: bench firmware always sends MeshCom 4 plus the
   MeshCom 5 copy. Only the test command `--mc5tx off` suppresses the copy, for comparison runs and the relay test.
3. **Firmware: local bench builds only.**

4. **Order:** relay, ACK and gateway tests on the bench (wave 6) first, then MC5-ROUTE-01
   ([campaign-mc5-routing-20261218.md](campaign-mc5-routing-20261218.md)), starting with its wave 1.

### What "Listen for: MeshCom 5" means for the radio

- Idle profile is MeshCom 5. To send: switch to MeshCom 4, channel check there, MeshCom 4 frame, gap, MeshCom 5 copy, back to MeshCom 5 receive.
- The node is a full participant in MeshCom 5. A frame it hears is checked for duplicates, shown, acknowledged and relayed:
  - **Text messages** appear as normal messages on display, web page and app.
  - **Relay:** in MeshCom 4 plus the MeshCom 5 copy, like every transmission (operator, 2026-12-18: must be backwards compatible). The
    message id is unchanged, so MeshCom 4 nodes that have the message already recognise it.
  - **Path of the rebuilt frame:** relay hashes are resolved from the neighbour matrix (operator, 2026-12-18): its rows plus its list of
    distant callsigns (`call[]`, `hz_call[]` in `src/nbr_matrix.h`), kept for 12 h. No extra table: hash every stored callsign and compare.
    Two stored callsigns with the same hash count as unknown. Unknown relays stay possible shortly after a reboot and when the
    matrix is full; they are left out of the path and counted. Expected in wave 6: none after one status interval.
  - **Hardware and firmware of the sender** (only HEY carries them in MeshCom 5): taken from the neighbour matrix when the sender is known
    there. Otherwise (operator, 2026-12-18, corrected the same day): firmware 41 with sub-version `#`, hardware 0. Never the values of the
    node that rebuilds the frame. **Not firmware 0:** the server drops frames below its minimum firmware version, so the message would be
    lost there. 41 is the first version that can speak MeshCom 5. It applies to every rebuilt frame, not only to uploads: relays keep the
    sender's version, and another gateway may upload the frame. `nbrNoteFw()` stores 41 without a letter, also over a known "41a", until the
    next frame with the real value. Wave 5 must make sure that hardware 0 does not overwrite a known value, and test the released
    v4.41a.12.19 with such a frame (block F).
  - **ACK received:** the MeshCom 5 copies of text ACK (type 4) and gateway ACK (types 5, 6) end the repeats of own messages, matched by the full id as today, or by the `{NNN}` number.
  - **ACK sent:** a direct message to this node heard in MeshCom 5 is answered as usual, MeshCom 4 ACK plus MeshCom 5 copy; it needs only the number.
  - **Positions, HEY, HN:** update node list and neighbour table as in MeshCom 4. The sender is in clear. A relay is a hash and is
    looked up among the stations the node knows; an unknown relay creates no entry.
  - **Gateway:** uploads with the unchanged message id and sends the gateway ACK. The server recognises the MeshCom 4 and the MeshCom 5
    copy as one message by the id. Open for the design of wave 5: the path of a frame whose relay is unknown to the gateway. Uploads on the bench use group 9, see block E.
- It cannot hold after MeshCom 4 frames it does not hear. Before every send it checks the channel in both profiles.
- The selection is RAM only: a reboot returns to MeshCom 4.

## Frame format: additions requested on 2026-12-18 (not built)

Drawn bit by bit as drafts in `~/Desktop/meshcom5-frames.html`; type numbers are proposals.

- **RM1 in its own binary frame** (operator): no longer as text in MeshCom 5. Draft type 24: counter 32 bit, command number 6 bit, 8-byte tag over the same canonical string as today, arguments or result after it.
- **EMCOM proof frame** (operator): the 64-byte signature travels binary. Draft type 22: one frame for several messages (concept 4.9.3, 4.9.4). Type 23 for the key is open.
- **EMCOM priority** is not in the format. Proposal: two bits in the header, to be decided before the format is frozen.
- **Other drafts:** time (type 18), file transfer (types 19 to 21).
