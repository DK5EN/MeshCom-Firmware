# Corpus statistics: what MeshCom 4 puts on the air

Campaign LORA-BYTES-01, wave 1, part B. Parser and counters: `tools/lora_corpus/`, aggregate output:
`tools/lora_corpus/out/corpus_summary.json`. Run: `python3 -I tools/lora_corpus` from the repository
root (about 40 s for the whole corpus). Tests: `tools/tests/test_lora_corpus.py`.

This document carries aggregate numbers only. The logs hold texts and call signs of other
operators; none of them is reproduced here.

## 1. Headline numbers

All values are from the heard-frame population (`MH-LoRa`, every logged frame, duplicates included)
unless marked otherwise. Frame bytes are the logged on-air length.

| #   | Finding                                   | Value                                                                                                                                               |
| --- | ----------------------------------------- | --------------------------------------------------------------------------------------------------------------------------------------------------- |
| 1   | Median chat text frame (heard / distinct) | 95 B / 91 B, of which payload median 43 B                                                                                                           |
| 2   | Bytes that are not payload                | 53.1% of all bytes; path + dest + trailer 40.6%; the fixed 17 B alone 21.4%                                                                         |
| 3   | Airtime per capture node and day          | heard 9363 s (10.8% channel busy), sent 1703 s (2.0%)                                                                                               |
| 4   | HEY and binary ACK together               | 51.7% of frames, 40.8% of heard airtime; the 12 B ACK is 14.7% of frames but 5.1% of airtime                                                        |
| 5   | POS comment tail (`/X=` keys)             | 53.3% of the POS payload, mean 40.4 B; 50% of POS payload characters are digits; 33% of POS messages repeat the previous payload of the same sender |
| 6   | Callsign cost per hop                     | 9.4 B per relay (call + comma); HEY adds about 18.5 B per hop (call + signal report)                                                                |

## 2. Corpus

| Item                                                                      | Value                                              |
| ------------------------------------------------------------------------- | -------------------------------------------------- |
| Log files and zip members scanned                                         | 115 (23 zip members, streamed, not unpacked)       |
| Capture streams with frames                                               | 70 (68 dated, 2 dated only by time of day)         |
| Candidate frame lines                                                     | 1604538                                            |
| Dropped as repeats of the same capture                                    | 472391                                             |
| Frame events kept (TX + MH)                                               | 721054 (TX 107484, MH 613570)                      |
| Distinct messages (origin, msg id, type)                                  | TX 75943, MH 119986                                |
| Distinct call signs seen in paths and DM destinations                     | 1437                                               |
| Receive error lines (`[LOG] ERR`, not decoded)                            | 198192                                             |
| Time span (dated streams)                                                 | 2026-08-23T00:22Z to 2026-11-15T11:52Z (84.5 days) |
| Active capture hours (hours with at least one frame, summed over streams) | 1424                                               |
| Share of events in the largest / three largest streams                    | 20% / 33%                                          |

How the corpus is read:

- `TX-LoRa` is a frame the capturing node sent (own frames and relays), `MH-LoRa` a frame it heard
  from another node. `RX-LoRa2` repeats `MH-LoRa` after the duplicate check and is ignored.
- Older captures print heard frames as `[LOG] <len> ...`. Those lines count as heard only when
  the file has no `MH-LoRa` line, except binary ACKs, which `MH-LoRa` never prints.
- Many files hold the same capture (combined log next to daily logs, a 24 h cut of a 14 day log,
  overlapping parts, raw and time-corrected copies). A line is dropped when an earlier file
  already contributed the identical line at least as often.
- Two populations per direction. "Events" are all logged frames: transmissions as logged, a frame
  heard by several nodes counts several times. "Distinct messages" keep the first frame per
  (origin call, msg id, type); the payload studies in sections 5 and 6 use them.
- Frames that fail the call sign check or the trailer parse are counted apart (MH 3435,
  TX 504) and excluded from every figure below.

## 3. Frame sizes and airtime per type

Airtime model: SF11, BW 250 kHz, CR 4/6, preamble 8
symbols (EU8 country profile, `src/country_profile.cpp:90`; the field logs print `PREAMBLE: 8`),
explicit header, CRC on, symbol time 8.192 ms. 255 B gives 2.476 s. The firmware comment
"255 B about 2.7 s" (`src/configuration_global.h:461`) is for preamble 32, the fallback
`DEFAULT_PREAMPLE_LENGTH` for out-of-range country codes; section 7a shows the preamble 32 values.

| Frame length (bytes) |     0 |    12 |    30 |    60 |    100 |    150 |    200 |    255 |
| -------------------- | ----: | ----: | ----: | ----: | -----: | -----: | -----: | -----: |
| Time on air (ms)     | 165.9 | 313.3 | 460.8 | 706.6 | 1099.8 | 1542.1 | 1984.5 | 2476.0 |

- Fixed cost: a frame with an empty payload block still takes 165.9 ms (preamble 8 plus 4.25
  symbols plus 8 payload symbols). The mean heard frame takes 0.91 s, so about
  18% of the mean airtime is independent of the length.
- Step cost: airtime grows in blocks of 6 symbols (49.15 ms), one block per 44 payload bits
  (5.5 B). Saving a byte only pays when it moves the frame across a block boundary; on average a
  byte is worth 8.9 ms.
- The 12 B binary ACK costs 313.3 ms, as much as about 35 B of extra payload on a long frame.

### Heard frames (MH events)

| Kind         | Frames | Share of frames | p50 | p90 | p99 | max | Share of bytes | Share of airtime | Mean ToA (s) |
| ------------ | -----: | --------------: | --: | --: | --: | --: | -------------: | ---------------: | -----------: |
| TXT chat     |  56532 |            9.2% |  95 | 160 | 216 | 229 |          11.9% |            11.3% |        1.113 |
| TXT text-ack |   2992 |            0.5% |  74 |  89 |  98 | 100 |           0.4% |             0.4% |        0.842 |
| TXT control  |  80684 |           13.1% |  70 |  80 |  81 | 177 |          11.5% |            11.8% |        0.815 |
| POS          | 156017 |           25.4% | 121 | 151 | 163 | 173 |          38.4% |            35.6% |        1.267 |
| HEY          | 227159 |           37.0% |  82 | 105 | 111 | 169 |          35.5% |            35.7% |        0.874 |
| ACK binary   |  90093 |           14.7% |  12 |  12 |  12 |  12 |           2.2% |             5.1% |        0.313 |
| all kinds    | 613570 |          100.0% |  81 | 133 | 164 | 229 |           100% |             100% |        0.905 |

### Sent frames (TX events, own frames and relays)

| Kind         | Frames | Share of frames | p50 | p90 | p99 | max | Share of bytes | Share of airtime | Mean ToA (s) |
| ------------ | -----: | --------------: | --: | --: | --: | --: | -------------: | ---------------: | -----------: |
| TXT chat     |  10311 |            9.6% |  95 | 163 | 216 | 229 |          11.8% |            11.3% |        1.110 |
| TXT text-ack |    540 |            0.5% |  77 |  89 |  91 |  97 |           0.4% |             0.4% |        0.848 |
| TXT control  |  13849 |           12.9% |  71 |  80 |  81 | 154 |          10.4% |            10.9% |        0.794 |
| POS          |  25131 |           23.4% | 121 | 150 | 163 | 166 |          33.5% |            31.4% |        1.262 |
| HEY          |  50114 |           46.6% |  83 | 105 | 110 | 166 |          42.9% |            43.5% |        0.878 |
| ACK binary   |   7457 |            6.9% |  12 |  12 |  12 |  12 |           1.0% |             2.3% |        0.313 |
| all kinds    | 107484 |          100.0% |  84 | 133 | 165 | 229 |           100% |             100% |        0.940 |

### Distinct messages (first frame per origin and msg id)

| Kind         | Frames | Share of frames | p50 | p90 | p99 | max | Share of bytes | Share of airtime | Mean ToA (s) |
| ------------ | -----: | --------------: | --: | --: | --: | --: | -------------: | ---------------: | -----------: |
| TXT chat     |   9328 |            7.8% |  91 | 155 | 208 | 228 |           9.3% |             9.0% |        1.081 |
| TXT text-ack |    644 |            0.5% |  77 |  88 |  96 |  99 |           0.5% |             0.5% |        0.847 |
| TXT control  |  12325 |           10.3% |  69 |  79 |  81 | 167 |           8.3% |             8.7% |        0.788 |
| POS          |  41886 |           34.9% | 114 | 144 | 163 | 173 |          48.3% |            45.5% |        1.218 |
| HEY          |  48411 |           40.3% |  67 | 104 | 109 | 166 |          32.7% |            34.2% |        0.792 |
| ACK binary   |   7373 |            6.1% |  12 |  12 |  12 |  12 |           0.9% |             2.1% |        0.313 |
| all kinds    | 119986 |          100.0% |  83 | 133 | 163 | 228 |           100% |             100% |        0.934 |

Notes:

- Length is the logged on-air length. The maximum seen is 229 B; no frame reaches 255 B.
- HEY plus POS plus binary ACK are about 77% of heard frames: most traffic is machine
  traffic, not chat.
- The control row is mostly time sync (92% of control messages, mean 68.7 B per frame), then ping/pong
  (8%, 47.4 B) and remote management (0.3%, 106.4 B).
- Text-level acks (`:ackNNN`) are small in count; the payload is the 9 character padded
  call plus `:ackNNN`, 16.0 B, inside a 73.6 B frame.

## 4. Byte breakdown of a frame

Reconstruction of a data frame: 17 fixed bytes (type 1, msg id 4, flags 1, `>` 1, destination
terminator 1, payload NUL 1, HW 1, MOD 1, FCS 2, FW 1, last-hop HW 1, FW sub 1, end marker 1) plus
path (calls joined by commas) plus destination plus payload. The logged length equals this
reconstruction for 98.7% of heard and 98.1% of sent frames. The
rest are mostly chat frames whose payload looks shorter than the logged length (most likely
the logger prints non-printable bytes as `.` or drops them); they are excluded from the breakdown but kept in the size tables.

Mean bytes per frame, heard events (header = type + msg id + flags; separators = `>`, destination
terminator, payload NUL, end marker; trailer = HW, MOD, FCS, FW, last-hop HW, FW sub):

| Kind            | Mean frame bytes | Header 6 | Separators 4 | Trailer 7 |        Path | Dest |     Payload | Not payload | Path + dest + trailer |
| --------------- | ---------------: | -------: | -----------: | --------: | ----------: | ---: | ----------: | ----------: | --------------------: |
| TXT chat        |           102.52 |        6 |            4 |         7 |  32.6 (32%) | 2.97 | 49.95 (49%) |       51.3% |                 41.5% |
| TXT text-ack    |            72.91 |        6 |            4 |         7 | 31.47 (43%) | 8.45 |  16.0 (22%) |       78.1% |                 64.3% |
| TXT control     |            69.97 |        6 |            4 |         7 | 29.57 (42%) | 1.33 | 22.06 (32%) |       68.5% |                 54.2% |
| POS             |           120.98 |        6 |            4 |         7 | 22.92 (19%) |  1.0 | 80.05 (66%) |       33.8% |                 25.6% |
| HEY             |            76.65 |        6 |            4 |         7 | 32.18 (42%) | 1.53 | 25.94 (34%) |       66.2% |                 53.1% |
| all data frames |            79.59 |        6 |            4 |         7 | 24.72 (31%) |  1.3 | 37.32 (47%) |       53.1% |                 40.6% |

The binary ACK has no path, no trailer and no FCS: 12 B, all of it protocol.

Distinct messages (the first frame per message, shorter paths than the events):

| Kind            | Mean frame bytes | Header 6 | Separators 4 | Trailer 7 |        Path | Dest |     Payload | Not payload | Path + dest + trailer |
| --------------- | ---------------: | -------: | -----------: | --------: | ----------: | ---: | ----------: | ----------: | --------------------: |
| TXT chat        |            95.45 |        6 |            4 |         7 | 26.79 (28%) |  3.3 | 48.37 (51%) |       49.3% |                 38.9% |
| TXT text-ack    |             73.6 |        6 |            4 |         7 | 32.27 (44%) | 8.32 |  16.0 (22%) |       78.3% |                 64.7% |
| TXT control     |            67.17 |        6 |            4 |         7 | 26.26 (39%) | 1.26 | 22.65 (34%) |       66.3% |                 51.4% |
| POS             |           115.62 |        6 |            4 |         7 | 21.64 (19%) |  1.0 | 75.98 (66%) |       34.3% |                 25.6% |
| HEY             |            67.55 |        6 |            4 |         7 | 27.31 (40%) |  1.6 | 21.64 (32%) |       68.0% |                 53.2% |
| all data frames |            82.73 |        6 |            4 |         7 | 23.48 (28%) | 1.39 | 41.17 (50%) |       50.2% |                 38.1% |

## 5. Addressing

| Kind        | Path calls p50 / p90 / max | Path bytes p50 / p90 | Bytes added per hop | Mean frame bytes at 1 / 2 / 3 / 4 / 5 path calls |
| ----------- | -------------------------- | -------------------- | ------------------: | ------------------------------------------------ |
| TXT chat    | 3 / 5 / 6                  | 26 / 46              |                9.35 | 85.8 / 86.8 / 98.8 / 114.0 / 124.1               |
| TXT control | 3 / 4 / 5                  | 27 / 37              |                9.58 | 36.0 / 58.9 / 69.0 / 78.9 / 107.6                |
| POS         | 3 / 3 / 5                  | 25 / 28              |                9.38 | 104.1 / 111.8 / 120.2 / 138.8 / 94.0             |
| HEY         | 3 / 5 / 8                  | 27 / 46              |                9.37 | 30.0 / 48.9 / 67.2 / 85.5 / 104.2                |

- A path call costs call length + 1 B. Calls are 5 to 9 characters, median 8, mean 8.4; the base call
  (without SSID) has 4 to 6 characters, median 6. 99.8% of path calls carry an SSID.
- Path length is mostly 2 to 4 calls (originator plus relays); a path of 5 or more calls is 9% of the frames.
- The frame grows with the path: for HEY about 18.5 B per path call (9.4 B call + about 9 B signal
  report), for chat text about 9.4 B plus rounding effects.
- Destination kinds, chat text: group number 69%, broadcast `*` 23%, direct message 8%.
  Control text is 92% broadcast; POS is always `*`; HEY goes to `H` (40%) or `HG` (60%).
- Distinct call signs in the corpus: 1437 (count only).

## 6. Payload

### Chat text (distinct messages, 9328 frames)

| Item                                | Value                                                                                  |
| ----------------------------------- | -------------------------------------------------------------------------------------- |
| Payload bytes p50 / p90 / p99 / max | 43 / 100 / 147 / 152 (mean 50.66)                                                      |
| Frames that are pure ASCII          | 66.5%                                                                                  |
| Frames with any non-ASCII byte      | 33.5% (bytes >= 0x80 are 4.1% of text bytes)                                           |
| Frames with an emoji or pictograph  | 8.1% (0.71% of characters)                                                             |
| Frames that are not valid UTF-8     | 14.3% (single-byte Latin-1 style umlauts; decoded as Latin-1 for the character table)  |
| Character classes                   | letters 62.3%, space 13.4%, digits 13.0%, other ASCII 9.5%, non-ASCII 1.1%, emoji 0.7% |
| Distinct characters                 | 262; the top 32 cover 80.6%, the top 64 96.3%, the top 96 99.5%                        |
| Order-0 entropy                     | 5.507 bit per character (5.62 bit per byte) against 8 bit on the air                   |
| Most frequent characters            | space 13.4%, e 6.9%, n 4.8%, a 4.0%, i 3.7%                                            |
| Direct messages                     | 7.9% of chat frames; 99.6% of them end in the `{NNN` ack request (4 B)                 |
| Repeated chat payloads              | 14.0% seen before anywhere, 4.0% equal to the sender's previous message                |

### Position (distinct messages, 41886 frames)

Layout: `ddmm.mmN` + table char + `dddmm.mmE` + symbol (a fixed 19 B head), then optional comment
text, `#name`, and the `/X=` tail. Parse success: 100.0%.

| Part                           | Mean bytes | Share of POS payload |
| ------------------------------ | ---------: | -------------------: |
| Lat, lon, symbol table, symbol |       19.0 |                25.1% |
| Comment text                   |        9.5 |                12.6% |
| `#name` (with `#`)             |        6.8 |                 9.0% |
| `/X=` tail                     |       40.4 |                53.3% |

- POS payload mean 75.8 B. 100% of POS frames carry a tail (p50 40 B, p90 68 B, max 99 B); 67% carry comment text, 66% a name.
- Digits are 50% of POS payload characters and 58% of the tail.
- Tail keys by size (R = group list, A = altitude in feet as 6 digits, B = battery, N = neighbour count):

| Key   | Share of POS frames | Mean bytes incl. `/X=` | Share of POS payload |
| ----- | ------------------: | ---------------------: | -------------------: |
| `/R=` |                 74% |                   20.3 |                19.8% |
| `/A=` |                 97% |                    9.0 |                11.5% |
| `/B=` |                 77% |                    6.0 |                 6.1% |
| `/T=` |                 31% |                    6.9 |                 2.8% |
| `/P=` |                 25% |                    8.3 |                 2.8% |
| `/H=` |                 27% |                    7.0 |                 2.5% |
| `/Q=` |                 21% |                    9.0 |                 2.5% |
| `/N`  |                 56% |                    3.2 |                 2.4% |
| `/F=` |                 14% |                    5.9 |                 1.1% |
| `/O=` |                 10% |                    6.8 |                 0.9% |

### HEY (distinct messages, 48411 frames)

- Payload `R<n>;` plus one signal report per hop: median 22 B, p90 39 B, max 70 B,
  median 2 reports per frame. 57% of the payload characters are digits.
- The payload grows by about 9 B per hop (`NCT,RSSI,SNR;`), in addition to the 9.4 B call added to
  the path. A HEY with a 5 call path is 104 B, a HEY from a first hop 30 B.

### Binary ACK

90093 heard and 7457 sent frames, always 12 B (the 7 B legacy form does not occur). They are
14.7% of heard frames but 5.1% of heard airtime (313.3 ms each).

### Repeated payloads (distinct messages)

| Kind         | Messages | Same payload as the sender's previous | Payload seen before (any sender) | Distinct payloads |
| ------------ | -------: | ------------------------------------: | -------------------------------: | ----------------: |
| TXT chat     |     9328 |                                  4.0% |                            14.0% |              8020 |
| TXT text-ack |      644 |                                  9.6% |                            17.4% |               532 |
| TXT control  |    12325 |                                  7.9% |                             8.2% |             11319 |
| POS          |    41886 |                                 32.7% |                            50.4% |             20782 |
| HEY          |    48411 |                                  8.7% |                            21.6% |             37973 |

The order of messages follows file order, not strict time order, so the "previous" figure is
approximate. Static beacons (POS) repeat most; HEY payloads differ almost every time because
they carry signal reports.

## 7. Airtime per capture node and day

Airtime of all frames, summed over capture streams and scaled by active capture hours (hours with
at least one frame). A capture node hears the channel only where it is; the busy share is per
site, not network-wide.

|            | Airtime per capture day | Frames per capture day | Share of time busy | Per stream p10 / p50 / p90 / max                         |
| ---------- | ----------------------: | ---------------------: | -----------------: | -------------------------------------------------------- |
| Heard (MH) |                  9363 s |                  10399 |              10.8% | 5.5% / 12.0% / 15.7% / 24.3% (45 streams of 6 h or more) |
| Sent (TX)  |                  1703 s |                   1820 |               2.0% | 0.0% / 2.1% / 2.8% / 5.0%                                |

Heard airtime by type (share of 9363 s per day): HEY 35.7%, POS 35.6%, chat and control text 23.6%,
binary ACK 5.1%.

## 7a. Sensitivity: preamble 32

If a node ran the fallback preamble of 32 symbols instead of 8, every frame costs 24 symbols
(196.6 ms) more. Same frames, same lengths:

| Frame length (bytes)            |     0 |    12 |    30 |    60 |    100 |    150 |    200 |    255 |
| ------------------------------- | ----: | ----: | ----: | ----: | -----: | -----: | -----: | -----: |
| Time on air at preamble 32 (ms) | 362.5 | 510.0 | 657.4 | 903.2 | 1296.4 | 1738.8 | 2181.1 | 2672.6 |

|                                   | Preamble 8 (primary) |          Preamble 32 |
| --------------------------------- | -------------------: | -------------------: |
| Heard airtime per capture day     |  9363 s (10.8% busy) | 11396 s (13.2% busy) |
| Sent airtime per capture day      |        1703 s (2.0%) |        2059 s (2.4%) |
| HEY + ACK share of heard airtime  |                40.8% |                42.8% |
| Binary ACK share of heard airtime |                 5.1% |                 6.8% |
| 255 B frame                       |              2.476 s |              2.673 s |

## 8. Caveats

- Not a random sample of the network: captures come from a few regions and from gateways and
  relays; the largest stream is 20% of all events. HEY and ACK shares depend on which
  firmware versions were running (older captures lack binary ACK lines and the `MH-LoRa` tag).
- Heard binary ACKs come almost only from captures that print them as `[LOG]` lines (one 24 h set
  of relay nodes holds most of them), so the ACK share of heard frames is a property of those
  sites, not a network constant.
- Heard means decoded: 198192 receive-error lines are not in any frame count or airtime figure.
- Heard events count a frame once per capture node that logged it; "distinct messages" keep the
  first heard copy, so their paths are shorter than the average event.
- Time of day without a date (two streams) is used for rates only. Clocks of the capture nodes are
  not synchronised; the span is a lower bound on calendar coverage.
- Some payload bytes are not printed as sent (most likely non-printable ones); 1.3% of heard frames do not reconstruct to the
  logged length.
- ToA assumes the EU8 profile (preamble 8) for every frame, also for the small number of frames from other country profiles; 99.8% of heard data frames carry MOD:8/8, the rest other modulation values.
- Originator firmware of heard data frames: 4.35 57%, 4.40 29%, server-originated (FW 0) 14%.
- No encoder here: the numbers describe MeshCom 4 as logged. Savings estimates belong to the
  prototype wave.
