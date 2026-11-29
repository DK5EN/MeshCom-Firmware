# Experiment 05a: MC5 structure, everything except chat text

Campaign LORA-BYTES-01, wave 2, reworked after the advisor review. Code:
`tools/lora_corpus/encoders/structure.py` (encoder, decoder, projection), `run_structure.py` (corpus driver),
tests `tools/tests/test_lora_encoders_structure.py`. Aggregates: `tools/lora_corpus/out/structure_summary.json`.
Run: `python3 -I tools/lora_corpus/encoders/run_structure.py` from the repository root (about 6 min; V6 needs the
trained text models of 05b, `--models`). Corpus and airtime model as in `02-corpus-stats.md` (613,495 heard frames, 119,985 distinct messages, SF11 BW250 CR 4/6, preamble 8). No message text and no
call sign is in this document or in the JSON.

Populations. Every table below names the one it uses; they are never mixed in a table.

- **Heard events, full corpus** (613,495): every MH frame, duplicates included. The default.
- **Distinct messages** (119,985): first heard frame per origin, message id and type.
- **Test senders** (97,197 heard events, 21,091 distinct): the quarter of senders (crc32 of the base call) that the
  V6 text models were not trained on. V6 exists only here. A gateway ack belongs to the sender of the message it
  acks (call of the node part of the acked id).

## 1. Result

All figures in this section: heard events, full corpus.

- A binary MC5 frame that keeps the text of chat and control frames and the comment text of positions as UTF-8
  and replaces everything else with typed fields (V5, 2-byte path hashes) is **55.8% smaller in bytes
  and 44.5% shorter on air** than the MC4 frame (35.33 against 79.94 B, 502.5 against 905.5 ms).
- During the transition every message goes out twice. MC4 plus MC5 together cost **1.555 times** the MC4
  airtime (1.493 with MC5 at CR 4/5). Without any MC5 saving the ratio would be 2.0; the MC5 frame is on
  average 55.5% of the airtime of the MC4 frame it duplicates.
- V6 (V5 plus the trained text codec of 05b) is measured on the test senders only. Reweighted to the full-corpus
  mix of kinds it gives **1.527** (1.470 at CR 4/5), 2.8 points of airtime better than V5 (section 3a).
  CR 4/5 alone, without V6, is already 1.493: the CR 4/5 gain is not V6's.
- The gateway ack is **5 B**, not 3: it carries a 16 bit hash of the originator call besides the 12 bit counter,
  because MC4 matches an ack on the full 32 bit id. 3 and 5 B are the same one block of 6 symbols,
  215.0 ms; the identity costs 2 B and no airtime (section 5.5).
- Round trip: **0 failures in 613,479 encoded V5 frames** (V1 to V4: 523,386; V6: 97,195 test-sender
  frames); the decoder output equals the projection of the original frame. 16 of the 613,495 frames (HEY whose
  hardware, firmware or sub-version field is unusable) cannot carry device info and go as passthrough, counted in
  section 7. Criterion Q5: every V5 frame decodes alone, in random order, with 30% of the frames dropped
  (section 7).
- Largest single gains: callsigns plus the dropped trailer (V1, V2: 26.8% of bytes), the path (V3: 7 to 12
  points), POS as typed fields (V4: 12 points of the overall bytes, 47.0% of airtime on POS frames), HEY
  reports and ack (V5: 9.7 points of bytes).
- Chat text is the biggest block that is **not** touched here: 37.53 of the 79.94 mean MC4 bytes are payload text;
  after V5 12.42 of 35.33 bytes are still text (35%). Gains on text come from 05b.

## 2. Variants

Cumulative; each row adds one technique to the row before.

| Variant | What it adds                                                                                                                                               |
| ------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------- |
| V0      | MC4 bytes as logged (also "MC5 = MC4 bytes" anchor: transition ratio exactly 2.0)                                                                          |
| V1      | binary envelope: 1 byte version/type, 12 bit id, 4 flag bits (server, track, mesh, app_offline) + 3 bit hop, ASCII callsigns with 5 bit length, no trailer |
| V2      | V1 + base-37 callsigns (6 characters, 32 bit) + 7 bit SSID, 1 bit escape to ASCII                                                                          |
| V3a     | V2 + path replaced by originator + relay count (4 bit)                                                                                                     |
| V3b     | V2 + originator + 1 byte hash per relay                                                                                                                    |
| V3c     | V2 + originator + 2 byte hash per relay                                                                                                                    |
| V4      | V3c + POS as typed binary (22/23 bit position, 17 bit presence bitmap, typed sensor fields, comment text as UTF-8)                                         |
| V5      | V4 + HEY reports as typed fields, text ack as `ack/rej` bit + 10 bit number, DM ack request flag, gateway ack 12 to 5 B (with originator hash)             |

V3 and V4/V5 are chained on 2-byte hashes (V3c). Sensitivity with the other path forms is in section 5.
Two more V5 sensitivities: V5-nodev (no device info in HEY) and V5-keepmod (MOD and LASTHW kept in every
frame, 2 B), section 5.1.
Frames the layout cannot represent go as passthrough (MC4 length plus 1 byte); the count is in section 7.

Framing rules shared by all variants: bit-packed, no alignment, one pad at the end of the frame; a text
payload is the rest of the frame, its length comes from the LoRa PHY header, so it needs no length field,
no `0x00` terminator and no `0x7E`. Binary POS/HEY bodies fall back to raw text behind a 1 bit form flag
when a payload does not render back byte-identically (counts in section 7).

## 3. Overall result

Population: heard events, full corpus (613,495; every MH frame, duplicates included). Symbols are all symbols on
air including preamble. ToA at CR 4/6, preamble 8; "CR 4/5" gives the MC5 frame at CR 4/5 against the MC4 frame at CR 4/6.

| Variant | Mean bytes | Symbols | ToA (ms) | Text bytes left | Bytes saved | ToA saved | ToA saved, MC5 at CR 4/5 | Transition (MC4+MC5)/MC4 | Transition, CR 4/5 |
| ------- | ---------: | ------: | -------: | --------------: | ----------: | --------: | -----------------------: | -----------------------: | -----------------: |
| V0      |       79.9 |   110.5 |    905.5 |            37.5 |           - |         - |                    13.6% |                    2.000 |              1.864 |
| V1      |       69.2 |    98.7 |    808.2 |            37.5 |       13.5% |     10.7% |                    22.6% |                    1.893 |              1.774 |
| V2      |       58.5 |    86.9 |    712.2 |            37.5 |       26.8% |     21.3% |                    31.4% |                    1.787 |              1.686 |
| V3a     |       49.2 |    77.2 |    632.6 |            37.5 |       38.5% |     30.1% |                    38.7% |                    1.699 |              1.613 |
| V3b     |       51.0 |    78.9 |    646.6 |            37.5 |       36.2% |     28.6% |                    37.4% |                    1.714 |              1.626 |
| V3c     |       52.9 |    81.1 |    664.2 |            37.5 |       33.8% |     26.6% |                    35.8% |                    1.734 |              1.642 |
| V4      |       43.1 |    70.3 |    575.8 |            22.0 |       46.1% |     36.4% |                    44.0% |                    1.636 |              1.560 |
| V5      |       35.3 |    61.3 |    502.5 |            12.4 |       55.8% |     44.5% |                    50.7% |                    1.555 |              1.493 |

Distinct messages (119,985; first heard frame per origin, message id, type): same ordering, V5 36.82 B, 517.1 ms,
55.8% of bytes, 44.6% of airtime, transition 1.554 (1.491 at CR 4/5). Per-variant rows for both
populations are in the JSON (`populations.heard_events.ALL`, `populations.distinct.ALL`).

Airtime saves less than bytes because ToA grows in blocks of 6 symbols (one block per 5.5 B, 04 section 1)
and the fixed 166 ms floor (preamble, header) stays.

The V1 to V4 rows moved by 0.05 to 0.6 B against the first run of this table: the 1 bit `app_offline` flag
(section 5.1) lands on frames that sat exactly on a byte boundary (HEY and POS text frames, bit counts that are
multiples of 8) and pushes them over by one byte. In V5 those frames carry typed fields and the same bit costs
about 0.04 B; the V5 row moved by 0.33 B, of which 0.29 B is the 2 B larger ack (the ack's own airtime did not
move) and 1.5 ms is the flag bit.

## 3a. V6: V5 plus the trained text codec (05b)

V6 = V5 with the text that V5 leaves (chat text, control text, POS comment text `atxt`) put through the
order-2 context model of 05b (`cm_o2_1024ctx`, arithmetic coded, 1 byte stored fallback). One model per
domain, trained on the **train senders** of the sender split (crc32 of the base call, one in four is test).
Tables stay outside the repository; flash per model: chat 22.3 kB, control 3.6 kB, POS comment 8.4 kB, 34.3 kB
together. A 1 bit domain flag (chat or control) is added to text frames. The POS length field carries the
compressed length; `#name` stays raw.

V6 only runs on the test senders, whose kind mix differs from the full corpus (below), so there are two views:
V5 and V6 compared on the same subset, and V6 reweighted to the full-corpus mix.

**Population: test senders, heard events** (97,197; 21,091 distinct messages). Bytes and airtime saved
against MC4, airtime at CR 4/6 unless marked; "post" is the MC5-only ratio MC5/MC4 after the transition. Kind mix of
this subset: chat 16%, text-ack 2%, control 0.04%, POS 43%, HEY 38%, gateway ack 2%; the full corpus has
chat 9%, control 13%, HEY 37%, gateway ack 15%.

| Kind                            | Events | V5 bytes | V5 airtime | V6 bytes | V6 airtime | V6 airtime, CR 4/5 | V5 transition | V6 transition | V6 transition, CR 4/5 | V6 post | V6 post, CR 4/5 |
| ------------------------------- | -----: | -------: | ---------: | -------: | ---------: | -----------------: | ------------: | ------------: | --------------------: | ------: | --------------: |
| TXT chat                        | 15,081 |    36.0% |      29.7% |    56.5% |      46.5% |              52.9% |         1.703 |         1.535 |                 1.471 |   0.535 |           0.471 |
| text-ack                        |  1,743 |    71.2% |      54.9% |    71.2% |      54.9% |              59.0% |         1.451 |         1.451 |                 1.410 |   0.451 |           0.410 |
| control (unreliable, 39 events) |     39 |    33.2% |      28.6% |    32.8% |      27.4% |              37.3% |         1.714 |         1.726 |                 1.627 |   0.726 |           0.627 |
| POS                             | 41,789 |    53.7% |      46.2% |    57.0% |      48.6% |              55.1% |         1.538 |         1.514 |                 1.449 |   0.514 |           0.449 |
| HEY                             | 36,757 |    65.9% |      50.6% |    65.9% |      50.6% |              55.6% |         1.494 |         1.494 |                 1.444 |   0.494 |           0.444 |
| ACK                             |  1,788 |    58.3% |      31.4% |    58.3% |      31.4% |              34.0% |         1.686 |         1.686 |                 1.660 |   0.686 |           0.660 |
| **All**                         | 97,197 |    54.6% |      45.0% |    59.5% |      48.8% |              54.8% |         1.550 |         1.512 |                 1.452 |   0.512 |           0.452 |

Population: test senders, distinct messages: V6 59.5% of bytes, 48.0% of airtime (V5 55.5% and 44.9%), transition
1.520 (V5 1.551), post 0.520.

- Text compression adds 4.9 points of bytes and 3.8 points of airtime over V5 on this subset: 20.5 points of
  bytes on chat, 3.3 points on POS. Mean text left drops from 17.47 to 12.49 B per frame.
- **Control: unreliable.** 39 events; the model is 0.4 point of bytes worse there (and 1.2 points of airtime),
  which says nothing about control text in general. The reweighting below leaves control at V5.
- Round trip: 0 failures in 97,195 encoded frames (V6 decodes through the trained models); 2 frames passthrough.
- The stored fallback means no message grows by more than one byte.

**V6 reweighted to the full-corpus mix** (population: heard events, full corpus, 613,495). Per kind, the V6/V5 ratio
measured on the test senders is applied to the full-corpus V5 total of that kind, and the kinds are summed with
the full-corpus weights. A kind with fewer than 100 test events (control: 39; HN reports: 0) keeps ratio 1.0, which
is V5. Control is 13% of the heard events with 22.06 B of text each, so this is the conservative side: any gain
on control text is not in the figure.

| Kind                   | Events, full corpus | Events, test senders | V6/V5 bytes | V6/V5 airtime | V6/V5 airtime, CR 4/5 | Ratio                                          |
| ---------------------- | ------------------: | -------------------: | ----------: | ------------: | --------------------: | ---------------------------------------------- |
| TXT chat               |              56,532 |               15,081 |       0.680 |         0.760 |                 0.770 | measured on the test senders                   |
| TXT text-ack (`:ack`)  |               2,992 |                1,743 |       1.000 |         1.000 |                 1.000 | measured on the test senders                   |
| TXT control            |              80,684 |                   39 |       1.000 |         1.000 |                 1.000 | 1.000 assumed (V5), fewer than 100 test events |
| POS                    |             156,017 |               41,789 |       0.928 |         0.956 |                 0.958 | measured on the test senders                   |
| HEY                    |             227,159 |               36,757 |       1.000 |         1.000 |                 1.000 | measured on the test senders                   |
| ACK (binary, gateway)  |              90,093 |                1,788 |       1.000 |         1.000 |                 1.000 | measured on the test senders                   |
| `@` other (HN reports) |                  18 |                    0 |       1.000 |         1.000 |                 1.000 | 1.000 assumed (V5), fewer than 100 test events |

| Population: heard events, full corpus | Mean bytes | ToA (ms) | Bytes saved | ToA saved | ToA saved, CR 4/5 | MC5/MC4 | Transition | MC5/MC4, CR 4/5 | Transition, CR 4/5 |
| ------------------------------------- | ---------: | -------: | ----------: | --------: | ----------------: | ------: | ---------: | --------------: | -----------------: |
| V5 (measured)                         |      35.33 |    502.5 |       55.8% |     44.5% |             50.7% |   0.555 |      1.555 |           0.493 |              1.493 |
| **V6 reweighted**                     |      32.36 |    477.5 |       59.5% |     47.3% |             53.0% |   0.527 |      1.527 |           0.470 |              1.470 |

V6 adds 0.028 to the MC5/MC4 ratio at CR 4/6 (2.8 points of airtime; 3.7 points of bytes) and
0.023 at CR 4/5. **V5 alone at CR 4/5 on the full corpus is 0.493 / 1.493**
(MC5/MC4 / transition), so the CR 4/5 gains of the tables above are the CR change, not the text codec. The
test-subset V6 figures of the table before (0.512 / 0.452 post) are not comparable with the full-corpus V5
ratio of section 3.

## 4. Per kind

Population: heard events, full corpus (613,495), V0 against V5 (best variant for every kind). "Text left" is the mean
payload bytes still sent as text in V5; this is what 05b has to compress.

| Kind                   |  Events | MC4 bytes |  V5 bytes | V5 symbols | MC4 ToA (ms) | V5 ToA (ms) | Bytes saved | ToA saved | Text left (B) | Transition | Transition, CR 4/5 |
| ---------------------- | ------: | --------: | --------: | ---------: | -----------: | ----------: | ----------: | --------: | ------------: | ---------: | -----------------: |
| TXT chat               |  56,532 |    103.47 |     66.95 |       96.1 |       1112.9 |       786.9 |       35.3% |     29.3% |         50.18 |      1.707 |              1.614 |
| TXT text-ack (`:ack`)  |   2,992 |     72.91 |     20.89 |       45.5 |        841.6 |       372.9 |       71.3% |     55.7% |           0.0 |      1.443 |              1.402 |
| TXT control            |  80,684 |     69.97 |     36.69 |       62.8 |        814.7 |       514.6 |       47.6% |     36.8% |         22.06 |      1.632 |              1.560 |
| POS                    | 156,017 |    120.72 |     54.28 |       82.0 |       1266.6 |       671.7 |       55.0% |     47.0% |          18.8 |      1.530 |              1.464 |
| HEY                    | 227,159 |     76.66 |     26.17 |       52.1 |        873.7 |       426.8 |       65.9% |     51.1% |          0.29 |      1.489 |              1.439 |
| ACK (binary, gateway)  |  90,093 |      12.0 |       5.0 |       26.2 |        313.3 |       215.0 |       58.3% |     31.4% |           0.0 |      1.686 |              1.660 |
| `@` other (HN reports) |      18 |    107.22 |     91.83 |      122.3 |       1146.2 |      1001.5 |       14.4% |     12.6% |         79.83 |      1.874 |              1.752 |
| **All**                | 613,495 | **79.94** | **35.33** |   **61.3** |    **905.5** |   **502.5** |   **55.8%** | **44.5%** |     **12.42** |  **1.555** |          **1.493** |

Population: distinct messages (bytes saved / airtime saved): TXT chat 33.7% / 27.8%, text-ack 71.4% / 56.1%,
control 45.6% / 35.1%, POS 55.4% / 47.0%, HEY 65.0% / 49.0%, ACK 58.3% / 31.4% (the
ack is 12 B in MC4 and 5 B in V5 in every population).

Which variant does the work, per kind (population: heard events, full corpus; bytes saved / airtime saved, %):

| Kind     |        V1 |        V2 |       V3c |        V4 |        V5 |
| -------- | --------: | --------: | --------: | --------: | --------: |
| TXT chat | 13.8/11.5 | 27.6/22.9 | 35.1/29.1 | 35.1/29.1 | 35.3/29.3 |
| text-ack | 16.4/12.6 | 40.8/31.0 | 50.8/39.6 | 50.8/39.6 | 71.3/55.7 |
| control  | 19.3/15.4 | 38.1/30.6 | 47.6/36.8 | 47.6/36.8 | 47.6/36.8 |
| POS      |  11.3/9.6 | 19.2/16.4 | 23.0/19.5 | 55.0/47.0 | 55.0/47.0 |
| HEY      | 14.8/11.6 | 32.6/25.6 | 42.6/33.2 | 42.6/33.2 | 65.9/51.1 |
| ACK      |   0.0/0.0 |   0.0/0.0 |   0.0/0.0 |   0.0/0.0 | 58.3/31.4 |

The kill criterion of 04 section 11 (less than one block of 5.5 B average saving on a type) is met by no type
except the 18 HN frames in this corpus (still 15 B). The ack row shows why bytes alone mislead: 7 B saved,
but the 166 ms floor stays, so 31.4% of its airtime.

## 5. Findings by technique

### 5.1 Envelope and dropped fields (V1)

Dropped from every frame, with the reason from `01-protocol-baseline.md`:

| Field                                   | Why it can go                                                                                                                                                                                                                                            | Cost of dropping                                                                                                                                                  |
| --------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| FCS (2 B)                               | byte sum on top of the 16 bit PHY CRC (01 section 3.6, 5.9); relays recompute it anyway                                                                                                                                                                  | none                                                                                                                                                              |
| `>`, dest terminator, NUL, `0x7E` (4 B) | delimiters of an envelope without length fields (01 section 3.5, 5.8)                                                                                                                                                                                    | none, the PHY length and the bit layout replace them                                                                                                              |
| MOD (1 B)                               | a relay overwrites it with its own profile, so it describes the last hop (01 3.4); 99.8% of heard frames carry one value, 2 values in total                                                                                                              | receivers lose a per-frame view of the sender's modulation; on a single-profile network nothing. Keeping MOD and LASTHW costs 1.7 B and 13.5 ms per frame (below) |
| LASTHW (1 B)                            | always "the sender itself" for a direct frame (100% of direct frames), the relay's own board for a relayed one; 18% of relayed frames equal the sender's HW                                                                                              | the server view of "which board relayed" is lost (kept together with MOD: below)                                                                                  |
| HW, FW, FW sub (3 B)                    | the originator's board is unchanged by relays (matches the first value seen for the originator in 98.3 to 99.2% of frames); firmware changes over 84 days (hardware, firmware and sub-version all equal in only 52% of direct and 68% of relayed frames) | moved to HEY as 24 bits (below); other frame types lose the info until a HEY is heard                                                                             |

Message id: the counter is 10 bits (0 to 999) plus 2 retry bits (bits 10 and 11 of the MC4 id) = **12 bits**, 1
escape bit adds the full 32 bit form for the 0.28% of events whose counter exceeds 999. The other 20 bits are
the node part. They equal the first value seen for the originator in 98.0% of non-control events and in 13.5%
of control events (time sync from a few origins with a different id scheme; 44 of 1,383 origins show more than
one node part). **Open:** MC5 dedup key becomes (originator call, 12 bits); the node part is not on air. A receiver
that wants the MC4 id back needs a table; control frames cannot be restored this way.

Flags: server, track, mesh = 1 bit each (the mesh bit is 1 in 99.4% of frames), app_offline 1 bit (see below),
hop 3 bits (observed 0 to 7).
`hop + relays` equals the modal sum for only 78 to 95% of frames per kind, so the hop field cannot be derived from
the relay count.

**Kept, not in the corpus: flag byte bit 5 `msg_app_offline`** (`src/aprs_functions.cpp:1027-1028`: the app was
offline, the message is never announced to it). `parse.py` reads only the server, track and mesh bits (`flag_s`,
`flag_t`, `flag_m`), so the corpus cannot see this bit and every frame here carries it as 0. MC5 keeps it as 1 bit
in the flags (server, track, mesh, app_offline, hop 3 bits); the test suite covers it with a frame that sets it.
The corpus cannot say how often it is set. Cost: 1 bit per frame; on this corpus V5 mean bytes rose by 0.04 B and
airtime by 1.5 ms (0.2 points) from it, in V2 to V4 up to 0.6 B (section 3).

**HEY carries the device info** (HW 8, FW 8, FW sub 8 bits = 3 B). The cost is of the device info in HEY, **not**
of keeping MOD and LASTHW: V5 without it (V5-nodev) is 34.2 B instead of 35.33 B over all kinds, 23.17 B instead of
26.17 B for HEY alone, 1.5 points of airtime overall. Cheaper options (every n-th HEY, or only on change) were not measured.

**MOD and LASTHW kept in every frame** (V5-keepmod: 4 bit modulation, 4 bit country, 8 bit LASTHW = 2 B). Heard
events, full corpus: 37.03 B against 35.33 B (+1.7), 516.0 ms against 502.5 ms (+13.5), airtime saved
43.0% against 44.5% (1.5 points), transition 1.570 against 1.555. Distinct messages: +1.88 B,
+13.6 ms, 1.4 points. That is the price of the per-frame view of the last hop's modulation and board; it
is as large as the device info in HEY (1.5 points) although it is a different field.

### 5.2 Callsigns (V2)

| Item                                                | Value                                                                                                                                    |
| --------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------- |
| Distinct call signs / occurrences (paths + DM dest) | 1,437 (one of them the pseudo destination `HN`) / 1,984,066                                                                              |
| Base call length (occurrences)                      | 2: 0.005%, 4: 0.001%, 5: 26.0%, 6: 74.0%; 7 or more: none                                                                                |
| Characters                                          | upper case 82.6%, digits 17.4%, no lower case, nothing outside A-Z 0-9 in the base call                                                  |
| SSID                                                | present 99.8%, 0 to 99; **leading zero form (`-01` style) 0.84% of occurrences, 19 distinct calls**                                      |
| Packing                                             | base-37 x 6 characters = 32 bits + 7 bit SSID + 1 escape bit = **40 bits** against 75.8 bits ASCII with separator (V1 form: 5 + 8n bits) |
| Escape share                                        | 0.84% of occurrences (1.3% of distinct calls), all of them the leading zero SSID; 5,133 of 529,981 call fields in V3 to V5               |
| Mean with escape                                    | 40.3 bits                                                                                                                                |

No call needs the escape for its characters or length; the escape is only the zero-padded SSID. A canonical SSID
(no leading zero) or one extra bit in the SSID field removes it. V2 alone saves 13.3 points of bytes over V1.

### 5.3 Path (V3)

Relay count per frame (heard events): mean 2.17, median 2, p90 4, p99 5, max 7. Path forms against V2:

| Form (heard events, full corpus) | Mean bytes, all kinds | Bytes saved vs V0 | ToA saved vs V0 | Loses                                                  |
| -------------------------------- | --------------------: | ----------------: | --------------: | ------------------------------------------------------ |
| full ASCII/packed (V5-full)      |                 40.97 |             48.7% |           39.3% | nothing                                                |
| 2 byte hashes (V5 / V3c)         |                 35.33 |             55.8% |           44.5% | relay names; resolvable only through a neighbour table |
| 1 byte hashes (V5-h8)            |                 33.47 |             58.1% |           46.5% | as above, collisions common                            |
| originator + relay count         |                 31.62 |             60.4% |           48.2% | all relay identities                                   |

(V5 chain with the path form swapped; the V3a/b/c rows in section 3 are the same forms without V4/V5.)

Collision measurement against the real call set (1,437 distinct calls, FNV-1a folded to the width):

| Hash   | Calls sharing their hash with another | Colliding pairs (birthday expectation) | Paths with two equal hashes | False loop hit for one more relay |
| ------ | ------------------------------------: | -------------------------------------: | --------------------------: | --------------------------------: |
| 8 bit  |                                 99.4% |                          4,108 (4,030) |                        1.7% |                              1.3% |
| 16 bit |                                  2.0% |                              14 (15.7) |                      0.000% |                            0.003% |

The measured pair counts match the birthday arithmetic of 04 section 3.3. At 8 bits nearly every call
collides with another; a hashed path cannot name a relay, and a relay that drops a frame whose path "contains
itself" would drop 1.3% of foreign frames. At 16 bits the loop check is safe (0.003%), but the hash does not name
the relay without a table, and **the HEY report of 5.5 below pairs every signal report with the relay that
produced it**: with "count only" the topology information of the HEY is orphaned (the number of reports equals the
relay count in 99.65% of HEY frames). Path forms for TXT and POS are a display and diagnostics question; for HEY they decide
whether the neighbour matrix can be fed from a relayed frame.

### 5.4 Position (V4)

| Item                                       | Value                                                                                                     |
| ------------------------------------------ | --------------------------------------------------------------------------------------------------------- |
| POS that parse and render byte-identically | 98.57% of distinct POS; the rest (about 1% of events) stays raw text                                      |
| Default symbol pair (`/` `#`)              | 43.1% (1 bit); other pairs 17 bits                                                                        |
| Comment text (atxt + name) mean            | 15.7 B (the only text left in a binary POS)                                                               |
| Mean bits of a binary POS body             | position 45, symbols 10.1, lengths 10, bitmap 17, typed tail fields 96.1                                  |
| Presence bitmap                            | 94 distinct combinations, top 5 cover 61.9%, top 20 85.3%, top 50 97.4%, entropy 4.3 bits (17 bits spent) |

Position resolution (latitude step, longitude equals it at the equator, x cos(latitude) elsewhere; mean
latitude of the corpus 49.9 degrees):

| Bits lat/lon | Total bits | Lat step (m) | Lon step at the equator (m) | POS mean bytes (V4 chain) | Note                                                     |
| ------------ | ---------: | -----------: | --------------------------: | ------------------------: | -------------------------------------------------------- |
| 21/22        |         43 |         9.55 |                        9.55 |                     53.87 | exact 0.01 arc minute grid of MC4 (18.5 m): **lossless** |
| 22/23        |         45 |         4.78 |                        4.78 |                     54.28 | measured error max 2.82 m, mean 1.54 m on this data      |
| 24/25        |         49 |         1.19 |                        1.19 |                     54.62 | measured error max 0.70 m, mean 0.39 m                   |

MC4 prints positions on a 0.01 arc minute grid (18.5 m north-south). Both finer settings decode to the same
grid value, so the round trip is exact on this corpus; the extra bits only pay off once the sender transmits
finer positions than MC4 does. Mean POS bytes (heard events, full corpus): 53.87 / 54.28 / 54.62; 22/23 costs
0.4 B and 24/25 0.8 B more than the lossless grid. Position resolution is a product decision, not a corpus
finding.

Typed fields: battery 7 bit, altitude 16 bit (feet, exact), neighbour count 7 bit, pressure/QNH 14 bit,
humidity 10 bit, temperatures 12 bit (+40 offset), pressure altitude 14 bit, gas 16 bit, CO2 16 bit, INA226 volts
14 and amps 12 bit, group list 3 + 17 bits per group, MCP bits 8 bit, `/V=` 2 bit (omitted when it follows from
`/G=`, `/C=`, `/U=`), `/Y=` presence only. All are exact decimal-grid encodings of the printed values. Altitude
in 10 ft steps or battery in 5% steps would save about 1 B more and are lossy.

**Delta against the sender's previous beacon.** 97.2% of distinct POS have an earlier POS of the same sender
in the corpus (file order, so approximate). Of those, **87.3% are at the identical position, 87.3% within
5 m, 95.4% within 25 m, 98.8% within 100 m**; 33.2% repeat the whole payload (02 says 33%). The kill criterion
of 04 (below 30% within 25 m) is far from met. The gain is small anyway: with a 2 bit mode and 8 bit offsets
the optimistic estimate (every beacon has an anchor, no loss) is **6.6% of POS airtime on top of V4**,
because the position is 45 of about 430 bits and the comment and tail dominate. It is stateful and costs a
resync on every missed anchor; not recommended before the tail is typed.

### 5.5 HEY and ACK (V5)

HEY on air carries the originator (path), the id, the hop budget, `H`/`HG` (1 bit), the neighbour count `R<n>;`
(present in 72.2% of binary-coded HEY, 7 bits) and one signal report per relay `(count, RSSI, SNR)` of 7, 8 and 6
bits. 99.1% of HEY render back from the typed form (mean 2.5 reports per frame); the rest stay raw. In
this corpus, 36% of HEY payloads do not start with `R<n>;` (no neighbour count) or have a two-value first
report; the typed form covers both with a presence bit and an arity bit. What must stay in a HEY: originator, neighbour
count (when present), one report per relay together with the relay's identity, and the device info moved
from the trailer. What can go: the path as text, the trailer, `H`/`HG` as text (1 bit remains). A HEY
costs 26.17 B in V5 (65.9% fewer bytes, 51.1% less airtime), 23.17 B without device info.

**HEY growth per hop** (population: heard HEY events, 227,159; the number of reports equals the relay count in
99.65% of frames). Every relay adds its 2 B path hash and one signal report: 7 bit count (with a presence bit),
8 bit RSSI, 6 bit SNR, so 38 bits (4.75 B) with the count and 31 bits without. Measured by relay count:

| Relays | HEY events | V5 bytes | V5 ToA (ms) | MC4 bytes | MC4 ToA (ms) |
| -----: | ---------: | -------: | ----------: | --------: | -----------: |
|      0 |     11,977 |    14.03 |       313.7 |     30.12 |        458.9 |
|      1 |     37,821 |    18.98 |       362.8 |     48.84 |        627.8 |
|      2 |     57,111 |    23.96 |       412.2 |     67.13 |        786.5 |
|      3 |     63,007 |    28.15 |       461.3 |     85.39 |        951.4 |
|      4 |     55,227 |    33.26 |       467.0 |    103.69 |       1115.8 |
|      5 |      1,335 |    38.17 |       516.0 |    122.53 |       1283.8 |
|      6 |        458 |     42.4 |       559.1 |     143.0 |       1463.8 |
|      7 |        223 |    46.78 |       608.3 |    161.71 |       1634.7 |

A least-squares fit over the mean per relay count gives **4.72 B and 37.7 ms per relay in V5**, against
18.35 B and 163.7 ms in MC4 (call and separator in the path plus the report as text): a relayed HEY grows
26% as fast in bytes and 23% as fast in airtime. The ToA column rises in steps of one
6 symbol block (5.5 B), not evenly. A HEY with 5 or more relays is 0.9% of the events.

Text ack (`DL0ABC-1 :ack042`): the 9 character padded call repeats the frame's own destination; V5 sends a
1 bit `ack/rej` and a 10 bit number. Every text ack in the corpus (3,532 TX and MH) is of that form; 20.89 B against 72.91 B.
DM ack request: in the corpus every DM text that ends in `{NNN` has NNN equal to the id counter; V5 drops the
4 bytes behind a flag bit in 3,506 of 3,587 heard DM texts (97.7%; the rest has no such suffix or a wide id). This changes the text payload that 05b
sees: **chat payload bytes in the V5 row exclude that suffix** (50.18 instead of 50.43 B mean).

**Gateway ack: 12 B become 5 B** (type 8 bit, hop 3 bit, 16 bit hash of the originator call, 12 bit acked
counter plus retry bits; 39 bits). The wide form (acked counter over 999, 0.28% of data frames) sends the full
32 bit id instead of hash and counter: 43 bits, 6 B. Dropped: own id (dedup moves to the acked id and the
originator hash), the `0x80` flag, the level byte (always 1 except 0.3% of events with other values that this firmware
never sends), the appendix length. Attribution of the acking gateway is gone (the read-only 3 byte gateway hash
extension of 01 section 2.4 is not carried).

Why the originator hash. MC4 matches an ack on the full 32 bit id: `ackRxDecide` against the node's own message
id (`src/lora_functions.cpp:571`) and the retransmission slot by `msg_id` (`:656`). The 20 bit node part of that
id is what ties the ack to the originator. A 12 bit counter alone would let a node accept a foreign ack that
carries the counter it is waiting for. In the corpus 71.5% of the 1,861 distinct acked ids
(narrow form, 160 originator node parts) share their 12 bit counter with an ack of another originator; with
counter and hash together 0.0%. A 16 bit hash collides for a pair of originators with probability
1/65,536, and the counter must match as well. The aggregated ack frame carries the hash too (once per frame, below).

Airtime of the ack: 3 B, 4 B and 5 B are all one block of 6 symbols at SF11 BW250 CR 4/6, **215.0 ms for 3 B and 215.0 ms
for 5 B**; the 6 B wide form costs 264.2 ms. The identity is free in airtime. 04 section 1 (block of 5.5 B) gives the same.

Round trip of the ack. The corpus ack carries the acked id only, no originator call. The node part is mapped to a
call per run from the data frames of the same pass (most frequent originator of non-control frames with that
node part); 18.8% of the node parts have no data frame in the corpus and hash a stand-in string built from the node
part, 7.5% map to more than one originator call. The round trip compares counter, hop and the hash of that call. It
tests that the hash is on air and tells originators apart (regression test
`test_gateway_ack_names_the_originator_not_only_the_counter`); it cannot test that the node part to call mapping is
right. A real gateway hashes the call of the message it acks and does not need the table. 0 failures.

Ack aggregation (acked ids per originator node part and time window, all capture streams, 90,093 ack events
for 1,861 distinct acked ids; every ack is heard about 48 times across the captures, so these figures
concern the distinct ids):

| Window | Acks per window and originator | Windows with 2 or more | Frames saved | Ack airtime saved vs V5 single |
| -----: | -----------------------------: | ---------------------: | -----------: | -----------------------------: |
|   10 s |                           1.43 |                  34.7% |        30.1% |                          24.5% |
|   60 s |                           2.38 |                  64.1% |        57.9% |                          51.1% |

Aggregated frame = type, hop, originator hash (16 bit), count (4 bit) and 12 bits per id; one frame per originator
and window, and a window with a single id sends the 5 B single ack (the aggregated frame with one id is 6 B and
costs more). Because the 5 B ack costs the same block as the 3 B one, the saving against the single ack is
smaller than in the first run (28.9% and 53.8%, which assumed a 3 B single ack and an aggregated frame without the hash). Acks already carry no per-frame cost beyond the
166 ms floor, so aggregation is worth more than any further byte trimming, as 04 section 8.2 predicts; the price is
up to a minute of ack latency.

## 6. What changes or is lost, and whether that is acceptable

| Lost or changed                              | Where                | Judgement                                                                                                                                                                 |
| -------------------------------------------- | -------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| FCS, delimiters, `0x7E`                      | all                  | acceptable (PHY CRC, explicit length)                                                                                                                                     |
| MOD (country and modulation of the last hop) | all                  | acceptable on a single-profile network; **decision** for multi-profile operation; MOD and LASTHW kept per frame cost +1.7 B, +13.5 ms, 1.5 points of airtime (V5-keepmod) |
| LASTHW                                       | all                  | server and UI loses "board of the last relay"; **decision** (priced together with MOD above)                                                                              |
| `msg_app_offline` (flag byte bit 5)          | all                  | **kept** as 1 bit; the corpus cannot see it (not in `parse.py`), cost 0.04 B in V5                                                                                        |
| HW/FW/FW sub outside HEY                     | all but HEY          | acceptable if receivers cache it from HEY (HW constant for 98% of frames, FW changes)                                                                                     |
| node part of the msg id (20 bits)            | all                  | acceptable for dedup; breaks restoring MC4 ids for control frames; **decision**                                                                                           |
| relay identity (V3 forms)                    | all                  | hashes: needs a neighbour table; count only: loses HEY topology; **decision**                                                                                             |
| ack own id, level, attribution               | gateway ack          | acceptable except gateway attribution                                                                                                                                     |
| acked node part (20 bit)                     | gateway ack          | replaced by a 16 bit originator hash (5 B instead of 3 B, same airtime); without it a node accepts a foreign ack with its own counter                                     |
| `{NNN` DM suffix                             | DM chat              | derivable from the id counter in all observed cases; kept in the text otherwise                                                                                           |
| leading-zero SSID form                       | 0.84% of call fields | escaped, not lost                                                                                                                                                         |
| position digits beyond 0.01 arc minute       | POS                  | nothing is lost against MC4 (its own grid is 18.5 m)                                                                                                                      |

## 7. Round trip and escapes

Decoder output equals the projection of the original frame (kept fields only) for every encoded frame of every
variant, **0 failures**: V1 to V4 523,386 frames each, V5 and its path sensitivities 613,479 (V5-nodev 613,495),
POS-only variants 156,017, V6 97,195 (test senders only). The round-trip count is smaller than the frame
count where frames are not encoded: passthrough (counted separately, not failures) are the gateway ack in V1 to V4
(90,093, left unchanged at 12 B) and 16 HEY frames whose hardware, firmware or sub-version field is unusable as device info.
Fallback to raw text inside an encoded frame: POS 1,517 of 156,017 events (odd order, leading zeros, unknown key, over-long
comment), HEY 2,028 of 227,159 (V5), call-field escape 5,133 of 529,981 (V3 to V5 chain). The test suite
(`test_lora_encoders_structure.py`, 367 cases) covers an invented frame per kind in every variant, quantisation
bounds, call packing edge cases (lower case, length, SSID forms, digit-first), hash widths, wide id, odd POS and HEY
shapes, non-UTF-8 text, the gateway ack (5 B, originator identity, wide form, ToA), the `app_offline` bit and
V5-keepmod, and the stateless decode below.

**Q5, stateless reception** (criterion Q5 of `00-problem-goal-criteria.md`). Every V5 frame of the corpus
(613,479) is decoded alone: random order (seed 5), 30.0% of the frames dropped, 429,199 decoded, once
through a fresh decoder per frame and once through one shared decoder. Each decode equals the projection of the
original frame: 0 and 0 failures. A unit test does the same on the invented frames of every kind. What it shows
and what it does not: the V5 decoder holds no state between frames and needs neither the encoder's node table nor
an earlier frame (the ack decodes alone). A hashed path does not name its relays without a neighbour table, but
that costs display, not decoding. The optional state of Q5 (call tables, position deltas) is not implemented in
V5 (the delta was not recommended in 5.4), so "degrades to full information" holds trivially. V6 is not part of
this check; its models are static tables.

## 8. Open decisions

1. **Path form**: 2 byte hashes (35.33 B, 44.5% airtime saved) against count only (31.62 B, 48.2%) against full
   calls (40.97 B, 39.3%). The difference between hashes and full calls is 5.2 points of airtime (7.1 of bytes),
   between count only and full calls 8.9 points (the first run of this document said 9.1 for the first difference; that
   was a slip). HEY needs the relay identity for the neighbour matrix; TXT and POS may not.
2. **Trailer fields MC5 drops**: FCS (safe), MOD and LASTHW (visible to server and UI; keeping both costs
   1.5 points of airtime, +1.7 B per frame), HW/FW (moved to HEY, 3 B, 1.5 points of airtime), msg id node
   part. `msg_app_offline` is kept (1 bit).
3. **Position resolution**: 21/22 bits is lossless for MC4 data; 22/23 and 24/25 cost 0.4 B and 0.8 B per POS.
4. **Ack policy**: gateway ack 5 B single (the originator hash is free in airtime against 3 B), or aggregated per
   originator and window (24.5% to 51.1% of ack airtime).
5. **Presence bitmap**: 17 bits where the entropy is 4.3 bits; a profile id (top 20 profiles cover 85%) would save
   about 1.5 B per POS, not implemented here.

## 9. Caveats

- Heard events count every capture stream that heard a frame; the 70 capture streams overlap in the air, so
  frames and acks are counted several times. The distinct population removes that for non-ack frames.
- The first heard frame of a message stands for the message; its path length is the shortest seen, so the
  distinct population is shorter than the events (02 section 3).
- 1.3% of frames have a logged length that differs from the rebuilt one (02 section 4); V0 uses the logged
  length, MC5 uses the parsed fields.
- Control frames (time sync, ping, remote management; 13% of heard frames, 22 B text) stay raw text here. The
  time-sync payload is a fixed-shape date and time and an obvious next candidate; not measured.
- Position delta, hash collision rates and ack windows use file order and the corpus call set, not a live network.
- The corpus cannot see `msg_app_offline` and has no originator call in a gateway ack; the first is carried as 0, the
  second is recovered from the node part of the acked id through a per-run table (5.5).
- The V6 test subset is a different sender mix than the corpus; only the reweighted figure (3a) speaks for the
  whole corpus, and it leaves control text at V5.
- Flash and RAM of the codec on ESP32 and nRF52 were not measured (04 section 11 rule 5: only after the
  size result is promising).
