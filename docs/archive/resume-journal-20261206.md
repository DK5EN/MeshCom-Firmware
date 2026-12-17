# RESUME journal 2026-12-05 .. 2026-12-06

Moved out of [RESUME.md](../RESUME.md) on 2026-12-06 (housekeeping). Verbatim; links are relative to `docs/`, so read them one level up.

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
- **Bench run done (2026-12-06, evening)** on fork-dev `65fcfc44` (firmware = `v4.41a.12.06` plus the #1390 version
  string), flashed over USB to DK5EN-1, DK5EN-92 and DK5EN-90; identity guard ok on all, 2 dBm.
  - **UK spectrum scan (SPECTRUM-RANGE-01):** DK5EN-14 (T-Deck Plus, official `v4.41a`) set to UK (439.9125 MHz):
    the console scan starts at 438.900 MHz, centred on the channel (before the fix: 432-434 MHz). Country restored
    to EU8, `--info` unchanged apart from counters. The capture ended before `SCAN END`.
  - **AppLink log (APPLINK-LOG-01):** DK5EN-1 (WiFi) and DK5EN-90 (Ethernet) print `login ok`, `session closed`,
    five `login failed (wrong password)`, `lockout ... for 60 s (5 failures)` and `login refused ... locked`; a
    second refusal within 10 s is coalesced. LAN takeover on DK5EN-1: old client gets `bye` takeover/4409, log
    `session ... taken over by LAN`. DK5EN-90 refuses a second client at TCP level while a session runs, as
    documented (`docs/applink-api-contract.md`). AppLink on DK5EN-1 is off again; on DK5EN-90 it is left on.
  - **T-Beam idle heap (DK5EN-92):** 62,204 B after a fresh reboot, baseline 64,016 B, delta -1,812 B, pass
    (`tools/bench/runs/harness/heap-idle-forkdev-65fcfc44-20261206.json`). 12.05: 61,724 B.
  - BLE takeover: checked by Rainer (done, operator 2026-12-17).
