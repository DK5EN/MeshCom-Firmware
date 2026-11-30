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

| Wave | Content                                                                         | Status |
| ---- | ------------------------------------------------------------------------------- | ------ |
| 1    | A protocol baseline (01), B corpus parser and stats (02), C literature (04)     | done   |
| 2    | Problem, goal, criteria (00, orchestrator); D prototype encoders on corpus (05) | done   |
| 3    | Opus advisor review, rework (ack identity, V6 reweighting, Q5), gate, commit    | done   |

## File ownership

| Owner        | Files                                                                                                                                                                          |
| ------------ | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| A            | `docs/research/lora-bytes/01-protocol-baseline.md`                                                                                                                             |
| B            | `tools/lora_corpus/` (except `encoders/`), `tools/tests/test_lora_corpus.py`, `docs/research/lora-bytes/02-corpus-stats.md`                                                    |
| C            | `docs/research/lora-bytes/04-research.md`                                                                                                                                      |
| D1 (wave 2)  | `tools/lora_corpus/encoders/{__init__,structure,run_structure}.py`, `tools/tests/test_lora_encoders_structure.py`, `05a-experiment-structure.md`, `out/structure_summary.json` |
| D2 (wave 2)  | `tools/lora_corpus/encoders/{text,run_text}.py`, `tools/tests/test_lora_encoders_text.py`, `05b-experiment-text.md`, `out/text_summary.json`                                   |
| Orchestrator | this file, `docs/research/lora-bytes/README.md`, `00-problem-goal-criteria.md` (written), `05-experiment.md` (merge of 05a/05b), `docs/RESUME.md`                              |

## Rules for every document

Logs in `logs/` and `~/meshlog` hold message texts and call signs of other operators; the repo
is public. Committed documents carry aggregate numbers and invented example frames only, never
real message texts, and never the name of the own server.

## Resume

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
