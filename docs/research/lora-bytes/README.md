# LORA-BYTES-01: fewer bytes on the LoRa side

Research campaign, 2026-11-29 to 2026-11-30: how MeshCom 5 can carry HEY, ACK, TXT and POS in
less airtime than MeshCom 4. Campaign state: [campaign doc](../../campaign-lora-bytes-01-20261129.md).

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
The logs themselves are not in the repository; committed outputs carry aggregates only.
