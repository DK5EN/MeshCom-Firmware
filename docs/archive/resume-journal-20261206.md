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
