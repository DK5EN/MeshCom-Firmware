# RESUME: pick up here

State 2026-12-25. One page; finished work is not kept here. History up to this date: branch `fork-dev` (read-only).

**`2027-dev` is the active branch:** `upstream/dev` (`24d63304b`), the MeshCom 5 firmware and one layer of tools, tests, docs and specs.

## Releases

- **Current:** `v4.41a.12.26`, published 2026-12-25, the first release from `2027-dev`. Contents: [release notes](../release-notes.md), [journal](release-journal.md).
- **Runs on:** DK5EN-1, -14, -90, -92 and the production gateway DK5EN-98 since 2026-12-25. DK5EN-91 still runs `v4.41a.12.25` until its long run ends.
- **Before:** `v4.41a.12.25` (test release, power saving with one switch per consumer).
- **Fork firmware expires 90 days after the build.**

## Upstream

- **No PR of ours is open.** #1454 was merged on 2026-12-25 and is in the official `v4.41a.12.24`, which was rebuilt that day under the same name. To remove: worktree `../MeshCom-PR-sammel2`, its branch and the PR text next to it.
- **Issue #1451** stays open until the reporter confirms.
- **MeshCom 5 has no PR** until the MeshCom team has agreed.

## Running and next

- **DK5EN-91 (T-LoRa V2.1), long run for P-0551:** logged since 2026-12-25 08:25, until 2026-12-26 around noon. Do not touch the node before.
- **2026-12-26, 12:00:** MeshCom 4 reception with and without the MeshCom 5 copy in alternating blocks, then a 24-hour run with copies on (`tools/bench/mc5_piggyback.py`). Heltec V3, T-Beam, T-LoRa and T-Deck Plus on external power over the network console, RAK4631 on USB.
- **Testers wanted:** light sleep on Heltec V4.3, Stick V3, Wireless Paper and E22; the pin fix of the T-ETH Elite.
- **Power draw** is measured by field testers, not on the bench.
- **Update mode (Safeboot):** upload from a phone with the new version and Android are not checked ([campaign](campaign-rm-port.md)).
- **App side** of the phone gateway ([for the app maintainer](phone-gateway-app.md)) and of `--getset` ([app registers](app-registers.md)) is open.

Everything else that is open: [BACKLOG.md](BACKLOG.md).
