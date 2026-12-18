# Campaign MC5-CODEC-01 - a lean MeshCom 5 frame encoder and decoder

Status: **done 2026-12-18, encoder, decoder and text compression on fork-dev. Nothing calls them and nothing is transmitted.** Base: fork-dev `760bebac`.
Format source: [architecture/12-mc5-protokoll.md](architecture/12-mc5-protokoll.md) (sections 3, 4.2-4.6, 4.9, 4.10, 7, appendix A-C).

## Result

- **In place:** format sheet [13-mc5-frame-format.md](architecture/13-mc5-frame-format.md), `src/mc5_codec.h/.cpp` (frames),
  `src/mc5_text.h/.cpp` with `src/mc5_text_table.h` (text compression), Python counterpart `tools/lora_corpus/mc5_frame.py` and
  `mc5_text_table.py`, vectors in `test/golden/mc5/`, envs `native_mc5_codec` and `native_mc5_text`.
- **Checked:** C++ and Python were written apart from each other from the same sheet. 434,216 distinct frames from the local captures: 0
  differences in either direction. 600,000 damaged frames: the same verdict each time. 84,343 real texts packed and unpacked
  without an error. Opus review approved; its findings are worked in.
- **Mean frame size on the captures, without text compression (MC4 to MC5, bytes):** text 103.5 to 68.6, position 120.6 to 55.5,
  HEY 76.6 to 27.8, HN 90.9 to 28.3, gateway ACK 12.0 to 5.0, all 80.4 to 36.8.
- **Text compression:** table 5,065 bytes. Saving on senders not used in training, texts over 20 bytes: DE 40.6 %, IT 41.0 %,
  PL 41.3 %, FR 39.1 %, NL 42.1 %, ES 42.5 %. A byte statistic is only in the table when at least 5 senders produced it.
- **Flash once something calls it, measured with a forced link:** RAK4631 +9,864 B (92.7 to 93.9 %), T-Beam +10,516 B, Heltec V3
  +10,400 B; 0 B static RAM.
  Run time on a board is estimated (about 4 ms, worst case 11 ms for 195 bytes on the nRF52), not measured.
- **Gate 2026-12-18:** full host gate PASS, 5,607 Unity cases in 189 envs, 0 failed; the images of the six gate boards are unchanged
  because nothing calls the codec.
- **Over target:** the codec object is 3.4 KB instead of 3 KB; the total stays below the 12 KB limit.
- **Added to the format, not in the operator decisions:** types 16 to 31 are relayed unread; text is at most 195 bytes, plain or
  compressed.
- **Not converted from MC4 (0.5 % of the valid frames):** HEY in an unusual form (3,119), positions that do not parse (765).

## Before MC5 goes on air

1. **Bench, own nodes, group 9999, 2 dBm:** sync word on all radio chips, SF10 against SF11 on weak links, switching time of the
   receiver (33 ms preamble), v4.40a, v4.35p and v4.41a ignore MC5 frames.
2. **Official firmware:** after a received frame a node whose own frame has waited over 60 s holds only 100 ms plus jitter; the
   longest MC5 frame takes 1,127 ms. The official 4.41a ships this (`CSMA_AGE_STAGE2_MS`). Settle with Kurt early.
3. **Firmware:** receive first, then send after the MC4 twin; conversion from `struct aprsMessage` (positions cannot tell missing
   from zero today); one duplicate key over both formats; a relay that heard only the MC4 copy builds the MC5 copy.
4. **Server and apps:** which message id a gateway reports; `#NAME` in server and apps, rule for MC4 nodes.
5. **Open decisions:** readiness threshold for the switch; rules on 868 and 915 MHz.

## Goal

One small C++ module that turns a frame description into MC5 bytes and back, for text, position, HEY/HG/HN, text ACK
and gateway ACK. No transmission, no radio change, no effect on a release image until something calls it.

## What exists (checked 2026-12-18)

- Python prototype `tools/lora_corpus/encoders/structure.py` (class `Codec`, 1,053 lines): encoder and decoder, 382 tests
  pass; documented run V5 on 613,479 captured frames without a round-trip failure. Mean bytes MC4 to MC5: text 103.5 to
  67.0, position 120.7 to 54.3, HEY 76.7 to 26.2, ACK 12 to 5, all frames 79.9 to 35.3.
- It is older than the spec: version 1 instead of 4 (position byte 0x21 collides with MC4), sender base 37 instead of
  clear text plus SSID byte, 22/23 instead of 21/22 position bits, no "targeted" bit, no HN, no salt.
- Firmware: no MC5 code, no bit reader/writer. Reusable: `struct aprsMessage`, `decodeAPRS`/`encodeAPRS`,
  `decodeAPRSPOS` into `struct aprsPosition` (`src/aprs_functions.cpp`), native test env pattern (`native_stor_announce`).
- FNV-1a is written out in eight source files; hash test vectors for MC5 are in spec 4.9 (DK5EN-98, salt 0: 0x9B5C). Consolidation: wave H below.
- Flash fill: RAK4631 92.7 % of 815,104 B (about 59 KB free), all other gate boards below 60 %.

## Design (lean by construction)

- One walk function per frame type for both directions: `uint32_t Mc5Bits::f(uint32_t v, uint8_t n)` writes `v` when
  encoding and returns the read value when decoding. Layout exists once, so encoder and decoder cannot drift apart.
- 18 optional position fields (with UV index, decision 6) from one const table (width, offset), one loop.
- `src/mc5_codec.h/.cpp`: no Arduino, no heap, no String, no static RAM; caller owns buffers. API:
  `int mc5Encode(const Mc5Frame &f, uint8_t *out, size_t cap)` and `bool mc5Decode(const uint8_t *in, size_t n, Mc5Frame &f)`.
- Decoder rejects unknown version, unknown type, values out of range, non-zero padding and, for bodies of fixed shape,
  truncated or surplus bytes (text has no length field, its end is the end of the frame).
- Left out: file transfer, voice,
  routing table, any MC4/MC5 send sequence, radio profile.
- Budget (estimate, not measured): codec at most 3 KB flash, text decoder about 2 KB, table about 5 KB, 0 B static RAM, stack for one frame struct at most 400 B.
  Over 12 KB in total on the RAK4631: stop and report.

## Operator decisions (2026-12-18)

1. Relay path: 16-bit hash per relay.
2. Position: 21/22 bit as a whole number of 0.01 minutes (18.5 m steps, exactly the MC4 raster, no floating point; the 9.55 m
   in spec 7.2 belongs to another coding). Plus an optional speed and course field, the useful part of Mic-E; Mic-E itself
   needs 11 bytes for position and symbol against 5.5 to 7.5 here, at the same precision.
3. Trailer bytes MOD and LASTHW: dropped. (Firmware expiry exists only in fork `v4.41a.12.19` so far; HEY carries the hardware.)
4. Targeted forwarding and neighbour report HN: in the format. 1 bit per frame, plus 1 hop bit only in targeted frames.
5. Text compression: now, message text only, one order-1 table of about 5 KB, balanced over the languages. Text kind is 2 bits:
   plain, table 1, two reserved. A node that does not know a kind relays the frame and does not display it. A text that would
   grow goes out plain.
6. UV index as 18th optional position field: 1 bit per position.
7. Addresses: `*` broadcast, number = group, `#NAME` = hashtag, callsign-SSID = personal message. Hashtag: A-Z, 0-9, `-`, up to
   15 characters in the format; one marker bit in this form covers service names such as `APRS2SOTA`.
8. Log text rework (FLASH-STR-01): separate step after the codec. Measured on the RAK4631: about 21 KB of debug and log text.

Table source: messages of the meshmap and rpizero databases (operator), copies in `~/.mc5-text` outside the repo. 29,451
messages of about 1,600 senders after removing repeats and a cap of 60 per sender. Held-out senders, messages over 20 bytes:
5 KB 38 %, 10 KB 40 %, 25 KB 42 %. The table holds only how often one byte follows another.

## Format sheet to freeze first (W0, orchestrator)

Settled in the sheet by the author, listed there for objection: version 4; hash input normalises `-01` to `-1` (spec 4.9 and
4.3 disagree, 0x9DC9 against 0x85F5); gateway ACK hash always with salt 0; sender A-Z/0-9 with SSID 0-99, anything else is
rejected; flooded hop 0-7, higher is rejected, not clamped; one valid encoding per frame (wide id only above 999); text
starts on a byte boundary (0 extra bytes); HN entries signed dB, at most 8; gateway ACK with path only as a reserved type
number; MC4 via lists are not carried.

## Wave H first: one FNV-1a (HASH-DRY-01, operator 2026-12-18)

**Done 2026-12-18.** All eight places use `src/fnv1a.h`, no hash value changed. Host: 5,585 cases, 0 failed; six gate boards, T114,
T-Deck Plus, T-Deck Pro and a heap-watch bench image (Heltec V3) build. Flash is unchanged within 4 bytes, so the gain is one
copy instead of eight, not space. Not run on hardware. Only read, not tested: `hashRows()` and `hw_site_hash()`.

The same step `h = (h ^ v) * 16777619` with the start value 2166136261 is written out in eight files:

| File                                                                   | Used for                                 | Fed with                                |
| ---------------------------------------------------------------------- | ---------------------------------------- | --------------------------------------- |
| `src/kiss_rate.h` `kissRateKey()`                                      | KISS retry limit                         | bytes, separators 0xFF and 0xFE         |
| `src/remote_cmd.cpp` `cmdArgsHash()`                                   | remote management, repeated guesses      | bytes, bounded by field size            |
| `src/stor_announce.h` `storSetHash()`                                  | storage announcement, change detection   | bytes, separator `;`                    |
| `src/rm_queue.h` `rmqTextHash()`                                       | remote management, duplicate texts       | bytes                                   |
| `src/nrf52/t114_wx_page.cpp` `hashRows()`                              | T114 weather page, redraw only on change | bytes, then XOR with the row count      |
| `src/t-deck/tdeck_gps_sky.cpp`, `src/t-deck-pro/tdeck_pro_gps_sky.cpp` | satellite view, redraw only on change    | whole values; both blocks are identical |
| `src/instrument_heap.cpp` `hw_site_hash()`                             | bench heap statistics                    | 32-bit addresses                        |

- **New:** `src/fnv1a.h`, header-only like `src/crc32_util.h`: `FNV1A_INIT`; `uint32_t fnv1aAdd(uint32_t h, uint32_t v)` takes
  the whole 32-bit value; `uint32_t fnv1aStr(uint32_t h, const char *s)` reads bytes as unsigned and accepts nullptr;
  `uint32_t fnv1aBuf(uint32_t h, const void *p, size_t n)`. The MC5 path hash uses `fnv1aBuf` and folds in the codec.
- **Satellite view:** one `gpsSkyHash()` in `src/gps_skyplot.h/.cpp` replaces both blocks.
- **No value changes.** Casts, separators and final folds stay at the call sites. `cmdArgsHash()` keeps its bounded length
  and uses `fnv1aBuf`, its fields may be unterminated.
- **Pinned on the host before the change:** KISS key, storage set, text hash directly; `cmdArgsHash()` through the recorded
  reject entry; satellite view against the old loop kept in the test. **Not callable on the host:** `hashRows()` (T114) and
  `hw_site_hash()` (bench heap statistics): diff review plus a host test of the same pattern.
- **Vectors:** published FNV-1a values ("" 0x811C9DC5, "a" 0xE40C292C, "foobar" 0xBF9CF968) and the four MC5 values of spec 4.9,
  in the existing `test/test_gps_skyplot`, no new suite or env.
- **Guard:** a pytest lint fails when the prime or the start value (decimal or hex, any case, suffix or leading zeros) appears
  in `src/` outside `src/fnv1a.h`; entered in `PYTEST_FIRMWARE` of `tools/regression_select.py`, so `--changed` runs it too.
- **Builds besides the six gate boards:** T-Deck Plus, T-Deck Pro, and one ESP32 board with `INSTRUMENT_ENABLED=1`,
  `INSTR_HEAPWATCH=1` and the heap wrap linker flags through `PLATFORMIO_BUILD_FLAGS` (no own env exists).
- **Not touched:** the satellite redraw hash in `src/nrf52/t114_gps_page.cpp` (another function, times 31, other inputs), the
  64-bit variant in `test/test_udp_frame_diff`, the Python prototype.
- **Size:** flash of the six gate boards before and after; expected equal or smaller, not measured.

## Waves

| Wave | Task                                                                                                                           | Agent                             | Exclusive files                                                                                                                                                                                                                                                                    | Acceptance                                                                                             |
| ---- | ------------------------------------------------------------------------------------------------------------------------------ | --------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------ |
| H    | One FNV-1a helper, eight call sites moved, guard lint                                                                          | implementer, Sonnet medium        | new `src/fnv1a.h`, the eight files above, `src/gps_skyplot.h/.cpp`, `test/test_gps_skyplot`, `test/test_kiss_rate`, `test/test_stor_announce`, `test/test_remote_cmd`, new `tools/tests/test_fnv1a_single_source.py`, `tools/regression_select.py`, `docs/test-suite-inventory.md` | recorded values unchanged; lint red on a planted copy; gate and the three extra builds green           |
| W0   | Format sheet, frame header `src/mc5_codec.h`, vector line format, 6 frames computed by hand, test env                          | orchestrator                      | this doc, spec 12, `src/mc5_codec.h`, `platformio.ini`, `test/golden/native/variant-ini-effective.json`                                                                                                                                                                            | every field has width, range and order; hash vectors recomputed (done 2026-12-18, all four match)      |
| W1-A | Prototype: new variant to the sheet (V1-V6 unchanged), vector exporter                                                         | implementer, Sonnet medium        | `tools/lora_corpus/encoders/structure.py`, its run script, new `tools/lora_corpus/mc5_vectors.py`, `tools/tests/test_lora_encoders_structure.py`, new `test/golden/mc5/**`                                                                                                         | hand frames identical; round trip on all local captures; sizes re-measured                             |
| W1-B | C++ codec written from the sheet, not from the Python                                                                          | implementer, Sonnet medium        | `src/mc5_codec.cpp`, new `test/test_mc5_codec/**`                                                                                                                                                                                                                                  | hand frames identical; hostile input (truncated, random bytes) under ASan/UBSan                        |
| W1-C | Text compression: table generator, about 5 KB order-1 table, C++ pack and unpack                                               | implementer, Sonnet medium        | new `tools/lora_corpus/mc5_text_table.py`, `src/mc5_text.cpp`, `src/mc5_text_table.h`, `test/test_mc5_text/**`, `test/golden/mc5/text.txt`, new `tools/tests/test_mc5_text_table.py`                                                                                               | C++ and Python give the same bytes; unseen bytes, hostile input; ratio on held-out senders near 37.6 % |
| Gate | C++ against Python in both directions on the vectors and on all local captures; size on the boards; advisor; full gate; commit | orchestrator, advisor Opus medium | `tools/regression_select.py`, `docs/test-suite-*.md`                                                                                                                                                                                                                               | 0 unexplained mismatches; flash within budget                                                          |

- **W0 result (2026-12-18):** format sheet [13-mc5-frame-format.md](architecture/13-mc5-frame-format.md), API `src/mc5_codec.h` and
  `src/mc5_text.h` (decoded frame 336 bytes), 15 valid and 48 invalid hand frames in `test/golden/mc5/`. Independent review before
  any code: 9 frames and 4 hash values confirmed; altitude, temperatures, gas resistance and current were too narrow for values
  the firmware allows and are wider now.
- **Added in W0, not in the operator decisions:** frame types 16 to 31 are relayed unread. Without them every later frame type
  needs an update of all relays first. Spec 4.6 drops all unknown types.
- W1-A, W1-B and W1-C run in parallel and share only the sheet. `test/golden/mc5/hand.txt` and `reject.txt` are read-only for
  all three; W1-A writes other files there. The test envs `native_mc5_codec` and `native_mc5_text` belong to W0.
- **Training data** stays in `~/.mc5-text` outside the repo. The table holds only byte statistics, no messages or callsigns. The
  directory is deleted when the table is committed. The hand-computed frames catch an error in the sheet itself.
- **Size:** `size` on the codec object file per toolchain, plus a throwaway link that forces both functions in. An
  unchanged release image only proves that the linker dropped unused code.
- **Privacy:** captures and records made from them stay outside the repo; failure output and summaries carry counts and frame
  numbers, never callsigns or text. Vectors use DK5EN-x and Q-prefix callsigns.
- **Machine:** two writers, one pio slot through `tools/piolock.sh`.

## Not part of this campaign, and why

- MC4/MC5 bridge on a bench node (former W2): dropped after the plan review, the captures on the host cover far more frames.
  `struct aprsPosition` cannot tell a missing value from zero, so a bridge needs its own work later.
- Sending MC5: sync word, SF10 and switching time are not measured, send order not bench tested (spec section 8).
- One message id over both formats and the gateway/server mapping: needs the server side.
