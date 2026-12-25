# LORA-BYTES-01: fewer bytes on the LoRa side

Research campaign, 2026-11-29 to 2026-11-30: how MeshCom 5 can carry HEY, ACK, TXT and POS in
less airtime than MeshCom 4. Research only, no firmware change. The result is the concept
[12-mc5-protokoll.md](../../architecture/12-mc5-protokoll.md) and the format sheet
[13-mc5-frame-format.md](../../architecture/13-mc5-frame-format.md).

| Doc                                | Content                                                                |
| ---------------------------------- | ---------------------------------------------------------------------- |
| [00](00-problem-goal-criteria.md)  | Problem, goal, numeric targets, qualitative success criteria Q1 to Q12 |
| [01](01-protocol-baseline.md)      | MC4 on-air format byte by byte, with source references                 |
| [02](02-corpus-stats.md)           | What MC4 puts on the air: 721k frame events over 84.5 days             |
| [04](04-research.md)               | Outside research: serialization, packing, compression, peer protocols  |
| [05](05-experiment.md)             | Result, target check, recommendation, operator decisions               |
| [05a](05a-experiment-structure.md) | Measured: binary envelope, call signs, path, POS, HEY, ACK (V1 to V6)  |
| [05b](05b-experiment-text.md)      | Measured: short-text compression on chat, POS comment and control text |
| [06](06-frame-count.md)            | Fewer frames: levers ranked, combination rules, costs                  |
| [06a](06a-framecount-gateway.md)   | Measured: ACK aggregation and time-sync beacons                        |
| [06b](06b-framecount-beacons.md)   | Measured: POS repeat suppression, HEY interval and relay cap           |

Tools: `tools/lora_corpus/` (parser, stats, encoders); tests in `tools/tests/test_lora_*.py`.
The logs themselves are not in the repository; committed outputs carry aggregates only. Run scripts, result files and
working documents that 05a, 05b, 06a and 06b name and that are not here are on branch fork-dev.

## Operator decisions (2026-11-29)

- MeshCom 4 and MeshCom 5 frames are transmitted one after the other for a transition of 12 to 18 months; both must be
  on the air. Every MeshCom 5 byte is airtime on top of the MeshCom 4 frame during that time.
- Documents in English; the prototype experiment on the captures is in scope.

## Open from the research

- Official releases up to v4.40a end a pending MeshCom 4 repeat when they receive any frame whose bytes 1 to 4 equal the
  id of that message (read in the code, not tested). MeshCom 5 bytes 1 to 4 should not reproduce MeshCom 4 ids.
- Bench step still open: the lower spreading factor (SF10) against SF11 on weak links.
