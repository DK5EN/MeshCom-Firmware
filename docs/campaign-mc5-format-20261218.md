# MC5-FORMAT-01: priority bits, long text, more sensors, remote management, files

Operator request of 2026-12-18. The MeshCom 5 format is not released, so it changes in place (version stays 4); all
bench nodes are flashed together. Sheet: `docs/architecture/13-mc5-frame-format.md`.

## Operator decisions (2026-12-18)

- EMCOM priority: two bits in the header. Yes.
- An EMCOM message gets priority without a signature too, with a cap per sender. This replaces the earlier rule in
  `docs/mesh-evolution-concept-20261021.md` 4.8 (unsigned = not prioritised).
- Long text: one text is split into several frames and put together in the right order by the receiver.
- RM1: commands get fixed numbers, with room for new ones.
- Position: check for missing sensor values.
- Voice: at most 60 s. Images: at most 25 kB (25,000 bytes).
- EMCOM signature: no legal question, because signing does not encrypt. Item closed.

## Format

### Priority (header, types 0 to 4, 6 and 16 to 31)

Two bits directly after `hop`: 0 normal, 1 EMCOM, 2 EMCOM urgent, 3 reserved (decoded and relayed, treated as 0). A
relay never changes them. The gateway ACK has none. In MeshCom 4 the text starts with `[EMCOM] ` or `[EMCOM!] `.

### Long text (type 6)

Body as type 0 (destination, ACK request, text kind), then `part - 1` (4 bit) and `total - 1` (4 bit), then padding and
the text. `total` is 2 to 16, `part` at most `total`, the text is never empty.

- **No extra number:** the sender gives all parts consecutive counters (low 10 bits of the message id, 0 to 999,
  wrapping). Key of a long text = sender, destination, total and `(counter - part index) mod 1000`.
- **MeshCom 4 twin:** an ordinary text that starts with `(2/3) `. The prefix is exactly the type 6 information, so the
  conversion loses nothing in either direction. Old nodes show numbered messages.
- **Each part stands alone:** compressed separately, cut at a space or at a character boundary, never inside one.
- **Direct message:** every part has its own ACK and its own repeats, as today.
- **Receiver:** the node keeps the parts as single messages and needs no buffer for them. Web GUI and T-Deck join them for
  display and name a missing part. The phone app shows numbered messages until it joins them too.

### Position: further values

The 19 flags get a 20th: "further values follow". The block comes after the fixed values: count (4 bit, 1 to 15), then
per value the number (6 bit), the width (2 bit: 1, 2, 3 or 4 bytes) and the signed value. Numbers ascend, the width is
the smallest that fits. An unknown number is skipped by its width and relayed.

| No.      | Value                           | Unit              |
| -------- | ------------------------------- | ----------------- |
| 1, 2, 3  | wind mean, gust, direction      | 0.1 km/h, degree  |
| 4, 5     | rain last hour, last 24 h       | 0.1 mm            |
| 6        | illuminance                     | lux               |
| 7, 8     | power, shunt voltage            | mW, 0.01 mV       |
| 9, 10    | NTC temperature, analog input   | 0.1 degree, 0.001 |
| 11       | air quality index               | 1                 |
| 12, 13   | particulates PM2.5, PM10        | 0.1 ug/m3         |
| 14, 15   | soil temperature, soil moisture | 0.1 degree, 0.1 % |
| 16       | dose rate                       | nSv/h             |
| 17, 18   | second supply: voltage, current | 0.01 V, 0.1 mA    |
| 19, 20   | water level, snow depth         | mm                |
| 21 to 63 | free                            |                   |

The firmware measures only 1, 2 and 7 to 10 today. MeshCom 4 has no tag for any of these values.

### Remote management (type 24)

Header, padding, destination (station), reply (1), counter (32), command number (8), result (2: ok, error), text kind
(2), padding, tag (8 bytes), then arguments or result. The tag covers the same canonical string as RM1 today.
Numbers: 1 to 28 in the order of `RM_COMMAND_LIST` (`src/rm_commands.h`); new commands are appended, a number is never
reused. 0 is invalid, 29 to 254 are free, 255 is kept for a later extension.

### Files (types 19 to 21)

At most 25,000 bytes for an image and 60 s for voice (9,000 bytes with Codec2 at 1200 bit/s).

## Waves

| Wave | Content                                                                                 | State                                                                          |
| ---- | --------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------ |
| 1    | Codec in C++ and Python, vectors, sheet: priority bits, type 6, further position values | done, `395efa2b` on branch `mc5-format`                                        |
| 2    | Long text: split on sending, both converters, reassembly, web GUI limit, phone          | done, bench 2026-12-19: `38c71d27` `d66a2124` `29405416` `963cb7da` `c3cda1a1` |
| 3    | Priority in the send queue, cap per sender, visible marker in MeshCom 4                 | done, bench 2026-12-19: `7ec6689c`                                             |
| 4    | Wind, gust, power, NTC, analog from the sensors into the MeshCom 5 position             | code done, not testable on air (no such sensor on a bench node): `d39b20f1`    |
| 5    | Remote management as type 24, both directions                                           | done, bench 2026-12-19: `9e886fa5`                                             |
| 6    | Bench: all types again, long text over a relay and with a lost part; full gate          | done 2026-12-19, see below                                                     |
| 7    | Files (types 19 to 21), after MeshCom 5 routing                                         | open                                                                           |

## Open points after waves 2 to 5 (2026-12-18)

- T-Deck: after a reboot the parts of an older long text show as single messages (the message id is not in the stored file).
- NTC and analog input: exactly 0.0 is not sent, because the firmware has no "measured" flag for them.
- Received further values are only in the log, not in the web GUI. A relay that rebuilds from MeshCom 4 loses them.
- RAK4631 test build: about 27 kB flash left before waves 6 and 7. Files and routing need room there first.
- `encodeAPRS` overflow (`2026f77e`): fixed; whether a received frame could trigger it on another path is not checked. No upstream issue.

## Bench results, wave 6 (2026-12-19, sync word 0x67)

Runs in `tools/bench/runs/harness/mc5-format-20261218/`: `F-*` before the receiver fix, `U-*` after it.

- **Long text:** 0 wrong bytes, 0 wrong order in all runs. Over a relay and as direct message too; every part was acknowledged.
- **Web GUI on DK5EN-14:** parts joined, EMCOM badge shown, missing parts named in the text (checked in the browser).
- **EMCOM:** send order and the cap of 5 messages per 10 minutes passed.
- **Remote management (type 24):** 4 of 4 with `U-rm`. The 4 failures of `F-rm` came from `--remotemgmt off` on the targets.
- **Further position values:** no bench node has such a sensor active, so not tested on air.
- **DK5EN-90 shows group 9999 only when the group is set.** The script now sets group and remote management and restores both.

### RX-SINGLE-01: boards with an SX127x stopped receiving (fixed)

- Cause: `radio.startReceive()` got the SX126x value for "endless" (0xFFFFFF). An SX127x reads it as a limit of 1023
  symbols and switches the receiver off: after 4.2 s at SF10 (MeshCom 5), after 8.4 s at SF11 (MeshCom 4).
- Boards: T-Beam with SX1276, LoRa32 V2.1, Heltec V2, RA-01. The same code is in `upstream/dev`.
- Proof: the lost frames began 4.2 to 5.7 s after the last receiver restart; a register trace never showed the
  continuous mode before the fix and always after it.
- MeshCom 5 at DK5EN-92, all runs before the fix: 47 of 464 frames lost. Repeat of run `S67-rep` with the fixed image
  (`FIX67`, 80 messages): 2 of 101 lost, all 90 copies of the two senders received.
- Frames that began more than 3 s after the last receiver restart: 58 of 93 received before, 20 of 21 after.
- Fix: `LORA_RX_ENDLESS` per chip in `src/esp32/esp32_main.cpp`, test `native_rf_pa`.

### T-Beam and MeshCom 4 (no effect of the fix proven)

- Test messages received directly at DK5EN-92, all nodes on MeshCom 4: 120 of 125 before the fix (`A0`, `A0b`), 81 of 84
  after it (`FIX-MC4`). Both 96 %. DK5EN-90 also had 120 of 125 in `A0` and `A0b`.
- All MeshCom 4 frames in the same runs: 29 of 395 lost before, 5 of 105 after. DK5EN-14 lost 2 of 396 before, 0 of 68 after.
- The loss was higher when many frames followed each other: 11 of 28 in `F-emcom`, 9 of 35 in `F-gap`. Not repeated
  as a like-for-like run with the fix.
- DK5EN-92 reported 20 receive errors in `FIX-MC4`, the other nodes none. 19 of them are frames at the edge of reception
  (-126 to -130 dBm, SNR -18 to -21 dB) that the other nodes do not hear. A strong frame that arrives during such a weak
  one can be lost. This is the likely reason for the rest, not proven.
