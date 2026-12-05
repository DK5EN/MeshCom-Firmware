# Failure-pattern research, 2026-12-05

**What this is:** the evidence base behind the December 2026 extension of the audit checklist
(`../software-audit.md`, kept outside the repository). 6,572 defect rows mined from the fork's
recorded history, clustered into 687 failure patterns with checklist text, grep lines and
compiler or tool hints.

- **Use it for:** planning an audit, finding every recorded instance of a defect class, writing a
  review brief, checking whether a class already has a test or a gate.
- **Live-code issues found on the way:** [`../../code-audit-20261205-live-hazards.md`](../../code-audit-20261205-live-hazards.md)
  (BACKLOG row `LIVE-HAZ-01`).
- **Snapshot:** `fork-dev` at `f09c1263`. File and line references move; re-verify before fixing.

## Layout

| Path                      | Content                                                                                          |
| ------------------------- | ------------------------------------------------------------------------------------------------ |
| `highest-yield-N1-N33.md` | The 33 highest-yield checks distilled from all patterns. Start here.                             |
| `patterns/`               | 19 topic files, 687 patterns. Each pattern: home section, evidence ids, draft text, grep, flags. |
| `rows/`                   | 45 files, one line per defect or finding, with id, place, mechanism, how found, fix, source.     |
| `rows/census-*.md`        | Seven read-only passes over the live `src/` tree. Observations, not confirmed defects.           |
| `macro-never-defined.txt` | Guard macros tested in `src/` and defined nowhere in the repository (40 candidates).             |
| `BRIEF.md`, `BRIEF-W2.md` | The briefs the gatherers (wave 1) and condensers (wave 2) worked from. Row and pattern formats.  |
| `tools/`                  | The scripts as they ran: partition rows by topic, parse patterns, placement spec, merge, verify. |

## Pattern files by topic

| File                      | Topic                                                  | Patterns |
| ------------------------- | ------------------------------------------------------ | -------- |
| `A1-memory-safety.md`     | Out-of-bounds, lifetime, uninitialised data, stack     | 38       |
| `A2-heap.md`              | Leaks, fragmentation, allocation failure, static RAM   | 28       |
| `B1-concurrency.md`       | Races, locks, ISR and callback context                 | 37       |
| `B2-timing.md`            | Delays, blocking calls, watchdog, clock and timers     | 45       |
| `C1-types-language.md`    | Narrowing, signedness, float, enum, language traps     | 29       |
| `C2-silent-failure.md`    | Swallowed errors, ignored results, false success       | 29       |
| `C3-input-validation.md`  | Parsers, ranges, encodings, decimal comma, exponents   | 26       |
| `D1-mesh-protocol.md`     | ACK, dedup, relay, loops, hop count, store and forward | 43       |
| `D2-wire-security.md`     | Frame layout, byte budgets, authentication, replay     | 39       |
| `E1-structure-dry.md`     | Duplication, file and function size, testability       | 33       |
| `E2-build.md`             | Compiler flags, per-board guards, libraries, patches   | 44       |
| `F1-hardware-platform.md` | I2C, SPI, UART, sensors, GPS, power, nRF52 and ESP32   | 56       |
| `F2-net-ble-ota.md`       | WiFi, Ethernet, UDP, TLS, BLE, firmware update         | 50       |
| `G1-test-suite.md`        | Tests that cannot fail, twin tests, harness faults     | 48       |
| `G2-gate-release.md`      | Gates, CI, release and update process                  | 30       |
| `S-state-config.md`       | Settings, persistence, migration, state machines       | 37       |
| `U-ui.md`                 | Display, touch, web UI, operator feedback              | 23       |
| `W-workflow.md`           | Audit, agent and bench workflow traps                  | 33       |
| `X-intoverflow-time.md`   | Integer overflow, wrap, promotion, time arithmetic     | 19       |

## How it was produced

1. **Gather (wave 1):** about 45 read-only passes, one per slice of the sources (test suites, defect
   catalogue, backlog and journal, campaign docs, RCAs, formal reviews, changelogs, commit history,
   upstream issues and pull requests, tools and gates), plus seven censuses of the live source.
2. **Condense (wave 2):** rows partitioned by tag into 19 topics (`tools/partition.py`), each
   clustered into patterns with draft checklist text.
3. **Merge (wave 3):** `tools/parse.py`, `spec.py`, `merge.py` and `hy.py` placed every pattern in
   the checklist: 34 new subsections, four new sections (silent failures, structural health,
   verification gates and release process, display and operator feedback), an appendix on workflow
   traps and the N-series.
4. **Verify (wave 4):** `tools/verify.py` resolved every cited commit, path and issue number; the
   ids were checked against the rows and the repository.

## Limits

- Rows and pattern text were written by gatherer and condenser agents and placed by script. The
  N-series, the placement and samples of each topic were proofread; the rest was not read line by
  line.
- Census counts are regex counts. A census row is a lead until someone opens the code.
- Rows from different sources contradict each other in places (hop handling on the server leg is
  one). Each pattern file lists such rows under "Unassigned".
- The scripts carry the absolute paths of the working directory they ran in. `merge.py` needs the
  checklist baseline of 2026-07-12, which is not in this repository.
- One wave-1 row file (172 rows from local working notes) is not included; its patterns are in
  `patterns/W-workflow.md`.
