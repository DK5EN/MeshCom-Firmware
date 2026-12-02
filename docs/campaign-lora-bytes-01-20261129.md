# Campaign LORA-BYTES-01: fewer bytes on the LoRa side

Started 2026-11-29. Research only, no firmware change. Output folder: `docs/research/lora-bytes/`.

## Question

Understand the MeshCom 4 (MC4) on-air protocol (HEY, ACK, TXT, POS) and find out how MeshCom 5
(MC5) can carry the same messages in fewer bytes (bit packing, binary fields, Protobuf, code
tables, compression).

## Operator decisions

- 2026-11-29: MC4 and MC5 frames are transmitted one after the other for a transition time of
  12 to 18 months; both must be on the air. Every MC5 byte is airtime on top of the MC4 frame
  during that time.
- 2026-11-29: documents in English, the measured prototype experiment (wave 2) is in scope.

## Waves

| Wave | Content                                                                                              | Status |
| ---- | ---------------------------------------------------------------------------------------------------- | ------ |
| 1    | A protocol baseline (01), B corpus parser and stats (02), C literature (04)                          | done   |
| 2    | Problem, goal, criteria (00, orchestrator); D prototype encoders on corpus (05)                      | done   |
| 3    | Opus advisor review, rework (ack identity, V6 reweighting, Q5), gate, commit                         | done   |
| 4a   | Frame-count review on corpus: E1 gateway (ACK aggregation, time sync), E2 beacons (POS repeats, HEY) | done   |
| 4c   | MC5 architecture document, German (schreibstil), open decisions as execbriefs                        | done   |

## File ownership

| Owner        | Files                                                                                                                                                                                                                                                                |
| ------------ | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| A            | `docs/research/lora-bytes/01-protocol-baseline.md`                                                                                                                                                                                                                   |
| B            | `tools/lora_corpus/` (except `encoders/`), `tools/tests/test_lora_corpus.py`, `docs/research/lora-bytes/02-corpus-stats.md`                                                                                                                                          |
| C            | `docs/research/lora-bytes/04-research.md`                                                                                                                                                                                                                            |
| D1 (wave 2)  | `tools/lora_corpus/encoders/{__init__,structure,run_structure}.py`, `tools/tests/test_lora_encoders_structure.py`, `05a-experiment-structure.md`, `out/structure_summary.json`                                                                                       |
| D2 (wave 2)  | `tools/lora_corpus/encoders/{text,run_text}.py`, `tools/tests/test_lora_encoders_text.py`, `05b-experiment-text.md`, `out/text_summary.json`                                                                                                                         |
| E1 (wave 4a) | `tools/lora_corpus/framecount/{gateway,run_gateway}.py`, `tools/tests/test_lora_framecount_gateway.py`, `06a-framecount-gateway.md`, `out/framecount_gateway.json`                                                                                                   |
| E2 (wave 4a) | `tools/lora_corpus/framecount/{beacons,run_beacons}.py`, `tools/tests/test_lora_framecount_beacons.py`, `06b-framecount-beacons.md`, `out/framecount_beacons.json`                                                                                                   |
| W (wave 4c)  | `docs/architecture/12-mc5-protokoll.md` (German, for the ICSSW team in Vienna)                                                                                                                                                                                       |
| Orchestrator | this file, `tools/lora_corpus/framecount/__init__.py`, `06-frame-count.md` (merge of 06a/06b), `docs/architecture/README.md`, `docs/research/lora-bytes/README.md`, `00-problem-goal-criteria.md` (written), `05-experiment.md` (merge of 05a/05b), `docs/RESUME.md` |

## Rules for every document

Logs in `logs/` and `~/meshlog` hold message texts and call signs of other operators; the repo
is public. Committed documents carry aggregate numbers and invented example frames only, never
real message texts, and never the name of the own server.

## Resume

- Concept review (2026-12-02, operator): `12-mc5-protokoll.md` reworked so it stands without further documents. SF9 dropped,
  SF10 recommended with its price: link budget from the HEY relay reports (`tools/lora_corpus/linkbudget.py`, appendix F),
  SF10 loses 11.6 to 24.1% of today's links, SF9 24.1 to 39.2%. Transition stays 12 to 18 months, cutover by measured
  deployment rate; the MC5 copy is field proof, not interoperability. No MC5 frame without an MC4 twin, file transfer after
  the cutover. Found: upstream `dev` shortens the post-RX hold for aged frames to 0.1 to 1.5 s (commit 561c3fc6), below the
  longest MC5 frame. Loads in sections 7.4 to 7.10 recomputed for the SF10 profile.
  Source routing for personal messages added as section 4.9 and decision 12 (one header bit, relay rule in every MC5
  firmware, sender side after the cutover; personal messages are 0.80% of heard events today, the case is file transfer).
  Next: operator answers to section 7, then 4b bench (SF10 against SF11 on weak links, send order with guard gap).
- Wave 4 (2026-11-30, operator): 4a frame-count research without waiting for D1-D5; then 4c, the
  architecture document in German with every open decision written as an execbrief. 4b (bench CR 4/5,
  MC4 receive of unknown types) not started.
- Wave 4c result: `docs/architecture/12-mc5-protokoll.md` (German, 649 lines, two Opus advisor rounds). Headline uses
  V5 (0.555 / 1.555) because text compression is recommended for MC5.1. Found: prototype first byte 0x21 = MC4 `!`;
  every official release up to v4.40a releases a pending MC4 retransmission on any frame whose bytes 1-4 equal its ID (before decoding), so MC5
  bytes 1-4 need a host test against MC4 IDs; images before v4.35s relay any 0x41 frame as ACK.
  Next: operator answers to section 7, then 4b bench on official v4.40a (78% of the field), v4.35p (12%) and fork-dev.
- Wave 4a result (`research/lora-bytes/06-frame-count.md`, two Opus advisor rounds): frame count beats
  encoding. HEY relay cap at most 1 is the biggest lever (transition 1.384 MC5 only, 1.080 both, upper
  bound: the trickle counts relay copies, `src/lora_functions.cpp:1815-1817`); strong mix plus 30 min
  time beacon about 0.70 to 0.79 of today's MC4 airtime, only with MC4 senders and relays updated.
  Firmware findings, not fixed: `HEYINFO_INTERVAL` unused (`configuration_global.h:309`),
  `NBR_GW_HOLD_MIN` literal (`nbr_matrix.h:98`), retry comment says 20 ticks, code 21
  (`lora_functions.cpp:3383`), MC4 relays forward only 12 (+appendix) bytes of an ack (`ack_rx_core.h:91`).

- Wave 1 committed `13bc7ea3`. Preamble 8 is the field profile (EU8, logs print `PREAMBLE: 8`).
- Waves 2 and 3: structure and text prototypes, advisor rework (5-byte ACK with originator hash,
  V6 reweighted to the full mix, Q5 random-order check), synthesis in `research/lora-bytes/05-experiment.md`.
- Result: MC5/MC4 airtime 0.555 (V5), 0.527 (V6), 0.470 (V6 at CR 4/5); transition 1.53.
- Open: operator decisions D1 to D5 (05 section 6); follow-up topics: frame-count review (ACK
  aggregation, POS repeat suppression, HEY interval, time sync), bench CR 4/5 and MC4 receive of
  unknown frame types, specification in `docs/architecture/`.
- Escalations from 01 (firmware, not fixed here): relay clamp 253 drops the end marker of a
  254-byte frame; growing path pushes the encoder clamp into the payload tail; CR comment in
  `configuration_default.h:86`; 10 contradictions in `11-wire-format.md` (01 section 7).
  Done in campaign WIRE-FIX-01 (`campaign-wire-fix-01-20261130.md`, 2026-11-30): relay forwards 254 bytes unchanged
  (WIRE-01); relays and the gateway skip a frame instead of cutting it, the sender refuses texts over a 10-byte-per-hop
  reserve with a visible error (WIRE-02); doc 11 fixed (WIRE-03); CR comment fixed (WIRE-04). Escalated there: WIRE-06,
  WIRE-07.
