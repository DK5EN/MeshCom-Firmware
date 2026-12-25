# LORA-BYTES-01 / 05: experiment result and recommendation

Synthesis of [05a structure experiment](05a-experiment-structure.md) and [05b text
experiment](05b-experiment-text.md), checked against the targets and criteria in
[00](00-problem-goal-criteria.md). Measured with `tools/lora_corpus/encoders/` over the corpus of
[02](02-corpus-stats.md); radio profile EU8 (SF11, BW 250 kHz, CR 4/6, preamble 8), symbol-rounded
time on air. Aggregate output: `tools/lora_corpus/out/structure_summary.json`,
`text_summary.json`.

Unless a row says otherwise, every figure is on **heard events of the full corpus** (613,495
frames, the traffic mix a node actually hears).

## 1. Bottom line

- A binary MC5 frame carries the same information in **55.5% of the MC4 airtime** (V5). Round
  trip: 0 failures over 523,386 frames for V1 to V4 and 613,479 frames for V5.
- Adding text compression (V6) brings it to **52.7%**; CR 4/5 for MC5 frames on top gives
  **47.0%** (V5 alone at CR 4/5: 49.3%).
- **The per-frame target of 40% (00 section 2) is not reached by encoding alone.** The fixed
  cost of a frame (preamble, header, minimum payload block: 166 ms) is already 33% of the mean
  MC5 frame (503 ms); a frame with zero payload would still be 18% of the mean MC4 frame
  (906 ms). Below roughly 50% the remaining lever is **fewer frames**, not fewer bytes.
- **Transition load: 1.53 times today's MC4 airtime with V6** (V5 1.56; V6 with CR 4/5 1.47).
  The 1.4 target needs fewer frames (section 4) or sending MC5 only where an MC5 neighbour
  exists (04 rank 5).
- Text compression is worth having but small: the recommended 1,024-context model saves 44 to
  50% on chat text above 20 B, yet chat is about 11% of airtime, so it moves the network total by
  about 3 points.

## 2. Measured result per technique (cumulative)

| Variant                                  | Mean bytes | Mean ToA (ms) | Bytes saved | Airtime saved | MC5 / MC4 airtime | (MC4 + MC5) / MC4 |
| ---------------------------------------- | ---------: | ------------: | ----------: | ------------: | ----------------: | ----------------: |
| V0 MC4 as logged                         |       79.9 |           906 |           - |             - |              1.00 |              2.00 |
| V1 binary envelope, no FCS               |       69.2 |           808 |       13.5% |         10.7% |              0.89 |              1.89 |
| V2 + base-37 call signs                  |       58.5 |           712 |       26.8% |         21.3% |              0.79 |              1.79 |
| V3c + 2-byte hash per relay hop          |       52.9 |           664 |       33.8% |         26.6% |              0.73 |              1.73 |
| V4 + typed POS fields                    |       43.1 |           576 |       46.1% |         36.4% |              0.64 |              1.64 |
| V5 + compact HEY and 5-byte ACK          |       35.3 |           503 |       55.8% |         44.5% |             0.555 |             1.555 |
| V6 + text codec (reweighted to full mix) |       32.4 |           478 |       59.5% |         47.3% |             0.527 |             1.527 |
| V6 at CR 4/5 (reweighted to full mix)    |       32.4 |           426 |       59.5% |         53.0% |             0.470 |             1.470 |

V6 method: the text model is evaluated only on held-out test senders (it never sees its
evaluation data). That subset has a different mix, so the per-kind V6/V5 ratio from the subset is
applied to the full-corpus V5 airtime of each kind and summed with full-corpus weights (05a
section 3a). Kinds with fewer than 100 test events (control, 39) keep the V5 figure.

Path variants of V5 (MC5/MC4 airtime): full call signs 0.607, 2-byte hashes 0.555, 1-byte hashes
0.535, hop count only 0.518 (05a section 5.3).

Per kind (MC5/MC4 airtime, V6 reweighted; V5 where the text codec does not apply):

| Kind        | MC5 / MC4 airtime | Note                                 |
| ----------- | ----------------: | ------------------------------------ |
| TXT chat    |              0.54 | V5 0.71 x text codec ratio 0.76      |
| text-ack    |              0.44 | V5                                   |
| control     |              0.63 | V5 (too few test events for V6)      |
| POS         |              0.51 | V5 0.53 x text codec ratio 0.96      |
| HEY         |              0.49 | V5; grows 4.7 B per hop (MC4 18.4 B) |
| gateway ACK |              0.69 | V5, 5 B (originator hash + counter)  |

## 3. Targets and criteria check

| 00 target or criterion                | Result                                                                                                                                                         | Status                       |
| ------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------- | ---------------------------- |
| MC5 airtime at most 40% of MC4        | 52.7% (V6), 47.0% with CR 4/5                                                                                                                                  | missed by encoding alone     |
| Transition load at most 1.4           | 1.53 (V6), 1.47 with CR 4/5                                                                                                                                    | missed by encoding alone     |
| HEY, POS, ACK each at most 40%        | HEY 49%, POS 51%, gateway ACK 69%                                                                                                                              | missed                       |
| Chat frame at most 60%                | 54% (V6)                                                                                                                                                       | met                          |
| Path cost per hop at most 2 bytes     | data frames 2 B (16-bit hash); a relayed HEY adds 4.7 B per hop (hash plus 22-bit signal report, 15 without count)                                             | met for data frames, HEY not |
| Q1 no user-visible information lost   | lossless round trip on every kept field; dropped by design: FCS (PHY CRC is on), msg-id node part, MOD and LASTHW per frame, HW/FW move to HEY (05a section 6) | needs operator acceptance    |
| Q2 airtime in symbols on the real mix | all figures symbol-rounded on heard events of the full corpus                                                                                                  | met                          |
| Q5 stateless reception                | all 613,479 V5 frames decoded in random order with 30% dropped, 0 failures, fresh and shared decoder (05a)                                                     | met in the prototype         |
| Q6 every call sign and character      | 0.84% of call fields escape (zero-padded SSIDs only); Latin-1 and emoji round-trip                                                                             | met                          |
| Q8 mesh functions (ack part)          | ACK carries a 16-bit originator hash with the 12-bit counter: corpus-wide counter clashes for 71.5% of acked ids with the counter alone, 0.0% with the hash    | met for ack matching         |
| Q3, Q4, Q7, Q8 rest, Q9 to Q12        | need a specification, firmware code, builds or bench tests                                                                                                     | open (out of this campaign)  |

Known gap: flag bit 5 (`msg_app_offline`, src/aprs_functions.cpp:1027) is carried as one bit, but
the log format does not print it, so the corpus cannot show its real use.

## 4. How to get below 50%: fewer frames

Bytes can no longer move the result much: the mean MC5 frame is 35 B, of which only about 12 B
are text. The measurements point at frame count:

- **Gateway ACK aggregation:** one ack frame per originator per 60 s window saves 51% of ack
  airtime against single 5-byte acks (10 s window: 25%) (05a section 5.5).
- **Repeated POS beacons:** 33% of POS payloads repeat the sender's previous one byte for byte
  and 87% sit at the identical position (05a section 5.4). Suppressing or stretching unchanged
  beacons removes frames; a delta encoding would save only about 7% of POS airtime.
- **HEY:** 37% of heard frames. Its interval and relay rule decide more airtime than its
  encoding.
- **Time sync control frames** (92% of control texts) are a candidate for a typed field or for
  riding on HEY.

These are protocol behaviour changes, not encoding, and need their own evaluation (00 section 4
keeps routing out of scope; beacon policy is a neighbouring topic).

## 5. Recommendation

1. **Adopt the V5 structure as the basis of the MC5 format:** version/type byte, 12-bit msg-id
   counter, packed flags and hop, base-37 call signs with SSID and escape, 16-bit hash per relay
   hop, typed POS fields with a presence bitmap, rule-style HEY, 5-byte ACK with originator hash,
   no FCS.
2. **Add the text codec as an optional, flagged payload encoding** (order-2 context model with a
   1-byte stored fallback; about 22 kB of tables for chat, 34 kB with the control and POS comment
   models). Train the shipped tables on public or synthetic text, not on the logs of this
   campaign: the tables would end up in public firmware.
3. **Pair the format change with a frame-count review** (section 4) before fixing the targets;
   it is the only way to reach the 40% per-message and 1.4 transition targets.
4. **Evaluate CR 4/5 and capability-gated MC5 transmission on the bench** before the transition
   plan is set: together they decide whether the transition costs 1.5 or close to 1.2 times
   today's airtime on mixed links.

## 6. Operator decisions this needs

| #   | Decision            | Options and consequence                                                                                                                                      |
| --- | ------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| D1  | Path form           | 2-byte hash per hop (2% call collisions, keeps per-relay HEY reports) / hop count only (3.7 points less airtime, loses relay detail for topology)            |
| D2  | Trailer fields      | Drop MOD and LASTHW per frame (server and web show them today) / keep them (+1.7 B, 1.5 points more airtime). Separately: HW/FW only in HEY costs 1.5 points |
| D3  | Position resolution | 21/22 bit (identical to today's MC4 grid) / 22/23 bit (max error 2.8 m) / 24/25 bit (max error 0.7 m), +0.4 or +0.8 B per POS                                |
| D4  | Targets             | Keep 40% and 1.4 and add frame-count work / relax to about 53% and 1.53 for an encoding-only MC5                                                             |
| D5  | Text codec          | Ship with MC5 (22 to 34 kB flash, about 3 points network-wide) / defer to MC5.1                                                                              |

## 7. Limits of this evidence

- Python prototypes only; flash, RAM and CPU on ESP32 and nRF52 are not measured (Q7).
- Heard events overlap across 70 capture streams; the largest stream is 20% of the corpus.
- The text model was trained and tested on a split by sender; a deployment trained on public
  text will likely compress somewhat less.
- The ack originator is reconstructed through a per-run table from the msg-id node part (18.8% of
  node parts have no data frame, 7.5% map to more than one call; 05a section 5.5).
- CR 4/5 is a formula figure; the packet error rate on marginal links is unmeasured.
