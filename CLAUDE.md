# MeshCom Firmware - Development Guidelines

## Project Context

Open-source MeshCom Firmware. We contribute via PRs against the **upstream DEV branch** of icssw-org/MeshCom-Firmware.

## Start Here

- `docs/RESUME.md`: current state, last release, open items. Read it first in a fresh session.
- `docs/BACKLOG.md`: open work and operator decisions. `docs/architecture/08-defect-catalogue.md`: defect IDs.
- Campaign docs (`docs/campaign-*.md`) are the resume points of multi-wave work; keep them and `RESUME.md` current per wave.
- Reviews (own PRs, wave verdicts, foreign upstream PRs): `REVIEW.md` is upstream's standard (R1-R4: complete across platforms, every env builds, checked against every surface and sanitizer, LoRa byte budget); do not change it here. Fork-only rules live in `docs/review-fork.md`.

## Branch Model

- `2027-dev` is the only working branch and the default branch of the fork: `upstream/dev`, our firmware that is not upstream yet, and one layer of our tools, tests, docs, specs and GitHub Pages sources. New firmware lands here first; upstream PRs are cut from `upstream/dev`.
- Keep the branch small: only what is true and needed today. A finished campaign leaves its lasting rules in the matching reference doc and its open points in `docs/BACKLOG.md`; the campaign file is deleted. Run results stay out of git (`tools/bench/runs/` is ignored).
- `fork-dev` is a locked archive with the history up to 2026-12-25 (tag `archive/fork-dev-20261225`). Look things up there, never build on it. `fork-main`, `fork-neo`, `fork-neo-test` and `master` are retired as well.
- Sync upstream by merge after one of our PRs lands, by `cherry-pick -x` for single foreign commits; never rebase, never merge fork history into upstream.
- Fork debug code goes into the instrumentation files (`src/instrument.*`, `src/test_inject.*`, `src/t-deck/tdeck_debug.*`) with one-line hooks in the regular sources.
- Examples, demos and datasheets under `lib/` that no build uses are deleted on this branch only, not upstream. If a sync brings them back, delete them again.
- License: the fork is GPL-3.0 (`LICENSE`), MeshCom itself MIT (`LICENSE-MIT`); parts by others in `THIRD-PARTY-LICENSES.md`. An upstream PR never carries these files or the README license section, and only code DK5EN may give away under MIT. On an upstream sync keep our `LICENSE`. A new library gets a row in the list.
- All PRs target upstream `dev`, with the description in German. DK5EN never merges upstream himself; the maintainers review and merge.

## Releases

- `/release-firmware` is the recipe. `MeshCom CI` (`.github/workflows/meshcom-ci.yml`) builds and publishes on `v*` tags (release, Latest) and `ci-proof-*` tags (draft; delete draft and tag afterwards).
- Never a same-day `.N` release (the auto-update tag parser rejects it). Local fork builds need `export MC_AU_DEV_CHANNEL=1`.
- Every `gh` call needs `-R DK5EN/MeshCom-Firmware` (no `gh` default repo is set; with two remotes it may pick upstream).

## PR Workflow

`/submit-pr` walks it: sync upstream first, branch from `upstream/dev` (not `2027-dev`), port the minimum, no rewrites or large refactors, detailed German PR body (which code changed and why), target upstream `dev`. `/sync-upstream` brings upstream into `2027-dev` (merge or cherry-pick, never rebase).

## Testing and Gates

- Host gate: `tools/regression.sh --stage 1,2` (all `[env:native*]` Unity envs in one `pio` call, golden selftest, three ESP32 and three nRF52 board builds, pytest and tool suites; about 3 min warm, 6 min when the ESP32 boards rebuild).
- Wave commits: `tools/regression.sh --changed` runs only the steps the uncommitted changes can turn red (`tools/regression_select.py`; an unknown path means the full gate). The full host gate stays mandatory before a release, an upstream PR, after an upstream sync and at the end of a campaign.
- With bench hardware: `tools/regression.sh --stage all` (adds stage 3, `tools/bench/bench_suite.py`; `--flash`, `--extudp`, `--deepsleep` are opt-in, passed after `--`).
- `/full-regression` wraps the runner (`.claude/commands/`, local and gitignored).
- **Never run bare `pio test`**: it walks the board envs and flashes attached hardware.
- **One `pio` process at a time** (shared build cache and global package store; `test/golden/selftest.sh` shells out to `pio project config`). Parallel writers route every `pio` call through a mkdir-lock wrapper (`piolock.sh` in the scratchpad).
- A suite reads repository files only through `test/support/repo_file.h` (`repo_slurp`, `repo_fopen`).
- Line coverage of `src/` by the native envs, opt-in: `tools/coverage_native.sh` (about 4 min, builds into `.pio/build-cov`).
- Suite inventory: `docs/test-suite-map.md`; the per-suite table is generated (`docs/test-suite-inventory.md`, `python3 tools/suite_map.py --write` after adding a suite, env or case).

## Toolchain Pitfalls

- nRF52 builds fail with make "Error 126" / "Bad CPU type": the pinned gcc-arm is x86_64 and Rosetta is missing. Run `softwareupdate --install-rosetta --agree-to-license`; do not bump the toolchain.
- Harness and bench logs go to `tools/bench/runs/harness/`, never the repo root.
- `tools/bench/runs/` is gitignored as a whole. A result that a doc cites goes into the doc as numbers with date and board.
- ESP32 app builds are not byte-reproducible; compare RAM/flash regions, not image hashes.

## Hardware and Flashing

Bench fleet, USB serials, DHCP addresses, the 2323 console login and per-board flashing are in the local `/bench` command (`tools/bench/fleet.json` has the fleet); `/flash-rak` flashes the RAK4631. Load `/bench` before any flash, serial session or bench test.

## Bench Rules (hard)

- DK5EN-98 is the production gateway, not a bench node: no work on it without an explicit OK.
- Test traffic only to group `9999` or as a direct message to an own node. Never broadcast. (`::{TEST}` is a personal message to a station named TEST, not a group.)
- Never use a foreign callsign (never OE1XAR, never XX0XXX). Every callsign SSID is unique.
- Bench TX power at most 2 dBm.
- Run `tools/bench/identity_guard.py` before any test.
- Run `lsof <port>` before opening a port; no port open while `serial_capture.py` holds it (also Chrome Web Serial).
- Opening a serial port reboots every ESP32. The RAK4631 needs DTR to talk.
- To take a node off the air without powering it down, use `--airgap on` (INSTRUMENT builds, `docs/bench-airgap.md`).
