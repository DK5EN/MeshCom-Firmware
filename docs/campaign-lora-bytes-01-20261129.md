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

| Wave | Content                                                                         | Status  |
| ---- | ------------------------------------------------------------------------------- | ------- |
| 1    | A protocol baseline (01), B corpus parser and stats (02), C literature (04)     | done    |
| 2    | Problem, goal, criteria (00, orchestrator); D prototype encoders on corpus (05) | running |
| 3    | Opus advisor review, gate, commit                                               | open    |

## File ownership

| Owner        | Files                                                                                                                       |
| ------------ | --------------------------------------------------------------------------------------------------------------------------- |
| A            | `docs/research/lora-bytes/01-protocol-baseline.md`                                                                          |
| B            | `tools/lora_corpus/` (except `encoders/`), `tools/tests/test_lora_corpus.py`, `docs/research/lora-bytes/02-corpus-stats.md` |
| C            | `docs/research/lora-bytes/04-research.md`                                                                                   |
| D (wave 2)   | `tools/lora_corpus/encoders/`, `tools/tests/test_lora_encoders.py`, `docs/research/lora-bytes/05-experiment.md`             |
| Orchestrator | this file, `docs/research/lora-bytes/README.md`, `00-problem-goal-criteria.md`, `docs/RESUME.md`                            |

## Rules for every document

Logs in `logs/` and `~/meshlog` hold message texts and call signs of other operators; the repo
is public. Committed documents carry aggregate numbers and invented example frames only, never
real message texts, and never the name of the own server.
