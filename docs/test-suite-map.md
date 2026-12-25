# Test suite map

Every automated test of this fork, by kind and by gate. It is the reference behind
`tools/regression.sh` (the end-to-end regression in three stages) and the `/full-regression` skill.
How many suites, cases and envs there are stands in the generated inventory,
[test-suite-inventory.md](test-suite-inventory.md); `tools/regression.sh` also prints the live numbers
on every run.

## 1. Kinds of tests

### Unity suites under `test/` (host, `pio test -e native*`)

The per-suite table (cases, envs, production files a suite compiles or includes, whether it reads
source files as text, ASan/UBSan) is [test-suite-inventory.md](test-suite-inventory.md). It is written
by `tools/suite_map.py --write` and checked by the host gate; run it after adding a suite, env or case.

| Kind          | What it is                                                        |
| ------------- | ----------------------------------------------------------------- |
| Unit          | one function or class, no fixture                                 |
| Regression    | pins one past incident or bug id                                  |
| Contract      | wire formats and schemas (BLE settings, EXTUDP JSON keys, config) |
| Twin          | the ESP32 and nRF52 paths side by side                            |
| Integration   | several modules on a fake platform                                |
| Oracle/Replay | field captures replayed through the real code                     |
| Fuzz          | the APRS decoder against frames the radio rejected on air         |

The web request, UDP receive and neighbour matrix suites that used to compare against frozen copies
of older code state fixed expected values instead.

### Everything else

| Kind                        | What it is                                                                         | Runs in                                |
| --------------------------- | ---------------------------------------------------------------------------------- | -------------------------------------- |
| Golden lints                | static gates on `src/` and the variants (toggle table, help parity, settings etc.) | `test/golden/selftest.sh` (stage 1)    |
| Mock server suite           | the UDP 1990 protocol (`tools/mock`)                                               | stage 2 pytest                         |
| Tool and bench suites       | parsers and logic of `tools/` and `tools/bench/` (pytest)                          | stage 2                                |
| Web GUI, Safeboot and pages | node and jsdom tests (`tools/webgui_*_test.js`, `tools/tests/*.mjs`)               | stage 2; the live-node tests are not   |
| Neighbour log tools         | the scripts in `test/test_nbrlog`                                                  | stage 2                                |
| Tool self-tests             | `--self-test` of the tools                                                         | stage 1 (`selftest.sh`) and stage 2    |
| Hardware bench regressions  | harnesses per board, OTA, EXTUDP, deep sleep                                       | stage 3 (`tools/bench/bench_suite.py`) |
| Soak and field runs         | long captures, `tools/soakstatus.py`                                               | manual                                 |

The bench run by hand is described in [automation-runner-runbook.md](automation-runner-runbook.md).

## 2. Gates

| Gate                            | What it runs                                                                                                         |
| ------------------------------- | -------------------------------------------------------------------------------------------------------------------- |
| CI `meshcom-ci.yml`             | tags only: build of all envs, packaging, release publish; no tests                                                   |
| Release (`/release-firmware`)   | every `[env:native*]` plus `selftest.sh`, plus the pages and flasher tests                                           |
| `tools/regression.sh` stage 1   | every native env in one `pio test` call, `selftest.sh`, the board links listed in `BOARD_LINK_ENVS` and `..._ESP32`  |
| `tools/regression.sh` stage 2   | ruff, pytest over `tools/`, the neighbour log scripts, node and page tests, self-tests, inventory check              |
| `tools/regression.sh --changed` | the steps of stages 1 and 2 that the changed files can affect (`tools/regression_select.py`); gate for a wave commit |
| `tools/regression.sh` stage 3   | the bench fleet: identity guard, per-board harness, OTA; `--flash`, `--extudp`, `--deepsleep` are opt-in             |

`tools/regression.sh --formal` adds the model checks; they run only on explicit request.

Every `pio` step runs in the sequential part of the gate. `pio` must never run twice at once (shared
build cache), and `selftest.sh` itself calls `pio project config`. Never run a bare `pio test`: it
walks the board envs and flashes whatever is attached.

## 3. Inert and special files

- `test/test_invariant_TinyGsmClientSequansMonarch.h` comes from icssw-org/dev and is never compiled.
  Kept to avoid a permanent difference to upstream.
- `test/support/parser_stubs/` is the link-stub set for the parser envs.
- `TEST_IGNORE` in `test_nbr_matrix` and `test_nbr_views` sits in `#else` branches of size guards;
  every configured env takes the `#if` branch, so none of them fires.
- Row DR-16 of `docs/testplan/drift-matrix.csv` (nRF52 `bAllStarted` gating) is closed as
  `both-valid` and pinned by `test_drift_dr16_gates`.
