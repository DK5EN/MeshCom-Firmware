# RESUME -- pick up here

**Resume here (2026-12-06): the work concentrates on MeshCom 5 and on freeing flash and heap so the new LoRa protocol fits next to MC4 (operator decision 2026-12-05). Upstream merged both of our open PRs on 2026-12-05: #1386 (bulk PR, all of fork-dev `src/` and `variants/`) and #1355 (WiFi TX power). `fork-dev` is synced (merge `b71c6171`, tree unchanged). Foreign PR #1351 (FakeTec v4) reviewed and marked ready to merge, with our `HAS_NRF_ETH` fix pushed to it. Discussions #1253 and #1319 closed as delivered, #1282 answered and left open. Last release: `v4.40a.12.05`.**

## Next steps, in order

1. **Measure (MC5-RES-01, FLASH-STR-01 step 1):** linker map file and a per-symbol size report per board, flash and
   static RAM budget per board in `tools/regression.sh`. Without it no saving holds.
2. **Free flash and heap**, lever by measured gain: FLASH-STR-01 (log levels on nRF52, tokenized debug log),
   CMD-TABLE-01 (golden tests that pin every command's output first, then one command group at a time), NRF-WEB,
   DRY-TWINS-01; heap: TBEAM-HEAP-01, TD-37, WEB-WIPE-COPIES-01.
3. **MC5 decisions (MC5-IMPL-01):** operator answers on the format decisions 1, 2, 3 and 12 of
   [architecture/12-mc5-protokoll.md](architecture/12-mc5-protokoll.md) section 7; SF10 on the bench. Then a firmware
   plan with a flash and heap budget per board.

## Focus: MeshCom 5 and resources

- **Why:** every MC5 node sends the MC5 frame right after its MC4 twin for the 12 to 18 month transition, so both
  stacks must fit at once. Flash is the limit on nRF52 (RAK4631), heap on ESP32 (T-Beam, T-Deck).
- **Baseline, `v4.40a.12.05`** (local builds of `938dcb07`):

  | Board              | Measure             | Used        | Available   | Fill |
  | ------------------ | ------------------- | ----------- | ----------- | ---- |
  | RAK4631 (nRF52840) | Flash (app region)  | 700,580 B   | 815,104 B   | 86 % |
  | T-Beam (ESP32)     | Flash (`app` slot)  | 1,942,352 B | 3,403,776 B | 57 % |
  | T-Beam (ESP32)     | Idle heap, CI image | 61,724 B    | -           | -    |

- **Where the RAK4631 flash goes** (first look with `nm` and `strings`, step 2 replaces it with map-file figures):
  string literals about 170 KB (~24 %, from about 3,500 print and format calls), `commandAction()` 30 KB (36.7 KB on
  the T-Beam), embedded web GUI 31 KB, display pages and fonts 33 KB, libc float and time formatting about 14 KB,
  drivers (BME68x, crypto, Ethernet, USB) about 25 KB, two overlapping settings tables 11.5 KB.
- **Rows:** [BACKLOG.md](BACKLOG.md) section 3.2, table "Focus: MeshCom 5 and resources" (13 rows). Everything else
  in the backlog is parked behind it unless the field forces a fix.
- **MC5 sources:** concept [architecture/12-mc5-protokoll.md](architecture/12-mc5-protokoll.md) (German, twelve
  decisions in section 7; radio profile and send order approved 2026-12-02), measurements
  [research/lora-bytes/](research/lora-bytes/README.md), campaign
  [campaign-lora-bytes-01-20261129.md](campaign-lora-bytes-01-20261129.md), topology concept `meshcom5-topologie/`.

## State

- **Release `v4.40a.12.05`** (tag on `938dcb07`, 69 assets, Latest, web flasher live): BULK-PR-01 phase A (N1-N7),
  AppLink v1.1, LIVE-HAZ-01. Gate 4,990 Unity, 2,376 pytest; T-Beam idle heap 61,724 B, pass. SP2ONG checks the E290
  weather page on this release (WXPAGE-01); buzzer, sleep current and cold boot stay open as NOTIFY-01.
- **Upstream:** #1386 merged 2026-12-05 23:43 (30 closing issues), #1355 merged the same day. No open upstream PR of
  ours. Fork-only code that stays off upstream: instrumentation, AU dev channel, T-Deck debug.
- **Foreign PR #1351 (SP6TSE, FakeTec v4, HW ID 62), 2026-12-06:** second review passed, every point of the first
  review fixed. Since #1386 every nRF52 env must set `HAS_NRF_ETH`, so we pushed the one-line fix `8a183208`
  (`-D HAS_NRF_ETH=0` in `variants/faketec_v4/platformio.ini`) to the PR branch. Merged locally with `upstream/dev`
  `bb261670`: merges cleanly and `faketec_v4`, `wiscore_rak4631`, `t_echo`, `heltec_t114` build (FakeTec flash 461,908 B,
  56.7 %). Our comment says "ready to merge" and lists six non-blocking follow-ups; the maintainers merge. Once it lands
  and we sync: extend the frozen hardware-name table in `test/test_nbr_views` by ID 62 `FAKETEC_V4`, otherwise
  `test_name_helpers_match_old_tables` fails.
- **Upstream discussions, 2026-12-06:** #1253 (E290 weather page, WXPAGE-01) and #1319 (INA226 TX switch, EXTUDP
  status and `msgid`, DISC-1319) answered with what landed in #1386 and closed as resolved; both point to
  `v4.40a.12.05` for early testing. Field feedback stays open in the backlog rows. #1282 (EoRa-S3-400TB board request)
  answered with the variant how-to (#1351 as template) and left open until the contributor's PR (HW-REQ).
- **Upstream sync 2026-12-06:** merge `b71c6171` takes `upstream/dev` `bb261670` (#1386 merged without review
  changes); every path keeps fork-dev, the merge tree equals the pre-merge tree, so no gate rerun (the tree is the
  gated `v4.40a.12.05` tree plus docs). Worktrees `../MeshCom-pr-bulk`, `../MeshCom-PR-next` and the branches
  `pr/bulk-20261205`, `pr/wifi-txpower` removed, local and on origin. No `v4.40a.12.*` tag upstream.
- **Campaigns closed today:** BULK-PR-01 ([campaign-bulk-pr-01-20261205.md](campaign-bulk-pr-01-20261205.md), field
  feedback only), LIVE-HAZ-01, AppLink wishlist. Leftovers are backlog rows (LIVE-I2C-01, LIVE-FU-03, APPLINK-01).
- **Housekeeping 2026-12-05:** 25 backlog rows closed (shipped, merged upstream or superseded) into
  [archive/backlog-closed-20261205.md](archive/backlog-closed-20261205.md); the RESUME day log 2026-11-22 to
  2026-12-05 moved to [archive/resume-journal-20261122-20261205.md](archive/resume-journal-20261122-20261205.md).
- **Operator open:** contract v1.1 to the app maintainer (APPLINK-01); `fork-nightly` (NIGHTLY-01); remote branch
  `origin/backup/fork-dev-code-review-xdxqzv-fbb5e966` kept until decided.

## Fleet

- Nodes, ports, images and flashing: the local `/bench` skill and `tools/bench/fleet.json`. Last recorded images are in
  the archived journal.
- **DK5EN-98** is the production gateway: any work on it needs an explicit OK each time.

## Rules and recipes

- Branch model, gates, toolchain traps, bench rules: [CLAUDE.md](../CLAUDE.md).
- Every local fork build: `export MC_AU_DEV_CHANNEL=1`.
- Releases: `/release-firmware`; never a same-day `.N` release. Size and heap figures go into the release journal.

## Where things are

- Open work: [BACKLOG.md](BACKLOG.md) 3.2. Closed rows: `archive/backlog-closed-*.md`, full row history
  [archive/backlog-rows-20261107.md](archive/backlog-rows-20261107.md).
- Older session journals: `archive/resume-journal-*.md`.
- Defect IDs: [architecture/08-defect-catalogue.md](architecture/08-defect-catalogue.md). Tests:
  [test-suite-map.md](test-suite-map.md).
- Releases: [release-journal.md](release-journal.md), [release-notes.md](../release-notes.md).
- Fork vs upstream feature list: [features-vs-upstream-20261114.md](features-vs-upstream-20261114.md) (predates the
  #1386 merge; most fork features are upstream now).
