# RESUME -- pick up here

**Resume here (2026-12-25): `v4.41a.12.25` is published from fork-dev as a test release (75 assets, tag at `3322fee78`), the web flasher offers only this version.** Contents: [release notes](../release-notes.md) and [release journal](release-journal.md).

- **Checked:** full host gate (6,353 Unity cases), all 35 boards built, two-hour run with light sleep on Heltec V3 (85 % asleep) and T-Beam (90 %), 24 of 24 direct messages received ([campaign](campaign-power-save.md)).
- **Auto Update** from `v4.41a.12.21` to this release worked on a T-LoRa V2.1 (2026-12-25).
- **Not checked:** current consumption, and the boards that are not on our bench.
- **Tight:** T-Beam SX1262 and SX1268 have 8 KB left in the update area in this release, about 30 KB on fork-dev since 2026-12-25 (AU-SLOT-02 in [BACKLOG](BACKLOG.md)).
- **Next:** testers for Heltec V4.3, Stick V3, Wireless Paper and E22 light sleep; long run for P-0551 on the T-LoRa V2.1 (DK5EN-91), logged until 2027-01-01 08:24, do not touch the node.

**Upstream PR [#1454](https://github.com/icssw-org/MeshCom-Firmware/pull/1454) is open (2026-12-25, branch `pr/sammel-20261225b`, 7 commits).** It carries all firmware since #1453: TX power on SX127x, GPS position with a wrong date (#1451), `--getset`, gateway over the phone, send state on the OLED, beeper per kind, E22 hint, smaller images. All 35 boards build; 4,783 host cases in 199 envs passed against the branch. After the merge: `/sync-upstream`, then remove the worktree `../MeshCom-PR-sammel2`. #1451 stays open until the reporter confirms.

**Sync (2026-12-25): upstream PR [#1453](https://github.com/icssw-org/MeshCom-Firmware/pull/1453) is merged unchanged (`0732adbc`, upstream tag `v4.41a.12.24`) and synced into fork-dev (`647beefd`).** Upstream had nothing else new, the merge changed no file. The PR carried the fork's firmware since #1440: fixes, power saving, log format, command table, shared code. Not in it: the Safeboot images (source only), tests, docs. New on fork-dev, not upstream: the E22 hint on the setup page. Host gate: 6,399 cases, 0 failed; the six E22 boards build.

**App registers and TX power (2026-12-25), on fork-dev, not released:** `--getset <topic>` gives the phone app ten topics of settings as JSON ([app-registers.md](app-registers.md)); live data for the app is not built. SX127x boards take 2 to 17 and 20 dBm again, 18 and 19 are refused (TXP-SX127-02); upstream `dev` has the limit of 17 from PR #1453 until #1454 is merged.

**RM-PORT-01 (2026-12-25), firmware done on fork-dev, not released:** five ideas from another fork, written anew ([campaign](campaign-rm-port.md)): update mode with its own network and a portal page, a hint on E22 power, the gateway over the phone (`--gwphone`, off by default, not on the RAK4631), the send state on the OLED, a switch and melody per kind for the beeper. Open: the app side ([for the app maintainer](phone-gateway-app.md)), T114, T-Echo and FakeTec on a device, wiki text for the new commands. The Safeboot images in the repo are still the old ones.

**GPS date (2026-12-25), issue #1451:** a receiver with a wrong date (week counter overflow) now delivers its position; its date and time are still ignored (operator decision). No answer posted on the issue yet.

**2026-12-24, evening: robustness campaign finished in code, four waves on fork-dev, plus the field reports P-0404, P-0469, P-0489, P-0516, P-0546, P-0547, P-0549 and P-0550.** Everything users notice is in the top section of the [release journal](release-journal.md); open points are in [BACKLOG](BACKLOG.md), section "Reports from the Italian group". Full host gate green (6,259 Unity cases). Not on hardware: T-Deck Pro, T5 e-paper, T-ETH Elite. Shipped in `v4.41a.12.25`; the pages are published. Still open: public FAQ on ping and TRACK mode, `T-ETH Elite` pin fix with a tester. A long run for P-0551 is on DK5EN-91 since 2026-12-24 16:06: do not open its USB port before the result is read.

**LOG-FORMAT-01 (2026-12-23), shipped in `v4.41a.12.25`: one structured log format.** RAK4631 4 KB smaller, ESP32 boards 11 to 17 KB. Our log tools read old and new, MCProxy does since `v2.2.4`. Public description: [log-format.md](log-format.md). State: [campaign](campaign-log-format-20261222.md).

**Command fixes (2026-12-23), shipped in `v4.41a.12.25`, checked on DK5EN-90, -14 and -92; the T5 e-paper test screen and the OneWire default of a new RAK are not.** All bugs found during CMD-TABLE-01 are decided; list and state in the [campaign](campaign-cmd-table-20261222.md). In the release notes: T-Beam, T-LoRa V2.1 and RA-01 send with at most 17 dBm, so a node on the old default of 20 dBm is 3 dB weaker (18 and 19 restarted the node forever); no board accepts less than 1 dBm any more; remote switching needs the first 5 characters of the password in the right order and works only for the addressed node; a password may contain `--`; a RAK keeps a OneWire pin above 7.

**CMD-TABLE-01 (2026-12-22): the console commands are a table now, no longer one 8,800-line if/else chain.** Handlers in `src/commands/`, how it works and how to add a command: [14-command-table.md](architecture/14-command-table.md). Behaviour unchanged, checked by `python3 test/cmd_golden/rig.py check` (4,519 command lines, ten board profiles). State, sizes and the list of old bugs the operator decides on: [campaign](campaign-cmd-table-20261222.md). Fork-only.

**Next (2026-12-22):** the bench checks in [BACKLOG](BACKLOG.md) section 3.3: WiFi switch on DK5EN-1, nRF52 sleep mode on DK5EN-90, Wireless Tracker display by a tester. DK5EN-98 runs the fork-dev build `df2421ca` since 2026-12-22 20:29, WiFi on. Then two upstream PRs and the reply to Christian Ammer on #1440 (draft in the same section).

**WIFI-OFF-01 (2026-12-22):** every ESP32 board has a WiFi switch: `--wifi on/off` and "WiFi" on the setup page. Open: bench check, current measurement, upstream PR ([BACKLOG](BACKLOG.md) row).

**Sync 2026-12-24: `upstream/dev` `c5d27c51` is in fork-dev.** #1449 (Christian Ammer): the LilyGo T-Connect Pro puts its display controller to sleep, not only the backlight; the same change as #1443, which #1444 had reverted. No T-Connect Pro here, so not tested on hardware.

**Sync 2026-12-22: `upstream/dev` `2d81b305` is in fork-dev.** #1447 (Christian Ammer): the Heltec Wireless Tracker now puts its display controller to sleep, not only the backlight. No Wireless Tracker here, so not tested on hardware.

**NRF-IDLE-01, code changed, not tested on a node (2026-12-22):** nRF52 boards no longer switch to the constant latency sleep mode at boot; the chip default LOWPWR applies. Open: bench check on DK5EN-90, upstream PR ([BACKLOG](BACKLOG.md) row).

**AU-SLOT-01, script part done (2026-12-22):** the update size check now also reports T-Deck, T-Deck Plus and T-Deck Pro against the 4 MB partition table that the official web flasher gave them until 2026-12-20. Their update does not fit there; one web flash fixes it. The build stays green for this known case. Open before the next release: bench check on DK5EN-14 and the release note, both in the [BACKLOG](BACKLOG.md) row.

**Sync 2026-12-22: `upstream/dev` `9d3736e3` is in fork-dev.** #1448 (Kurt): the E290 loads the stored `--rotate` value at boot, and its base orientation changes from 270° to 90°. For the next release notes: the E290 picture is turned by 180° compared with older firmware; whoever set `--rotate 180` to correct it sets it back to 0. Kurt's rebuilt `safeboot.bin` differs from ours only in 65 bytes, so the fork's image was kept. Gate PASS: 6,154 Unity cases passed, 1 skipped, in 216 envs, plus both E290 builds, Heltec V3 and RAK4631. Not run on our hardware.

**Sync 2026-12-21: `upstream/dev` `6ab11729` is in fork-dev.** #1445 (Kurt) sets the T-Connect Pro app size limit and monitor speed in its `platformio.ini`; PlatformIO still uses the 12 MB app area of the partition table. His rebuilt `safeboot-s3.bin` differs from ours only in 65 bytes, so the fork's image was kept. #1443 (display sleep for the T-Connect Pro) was reverted by #1444, net zero. Gate PASS: 6,155 Unity cases in 216 envs, plus the T-Connect Pro build. Not run on hardware.

**Sync 2026-12-20 (evening): upstream PR [#1442](https://github.com/icssw-org/MeshCom-Firmware/pull/1442) is in fork-dev** (upstream release `v4.41a.12.20.P`), after `v4.41a.12.21`. T-Connect Pro and T-ETH Elite now build with the 16 MB partition table, and the next release has 75 assets. Nodes flashed before keep the small update area, so `tools/au_stage_check.py` still holds both boards to 3,324 KB. Gate PASS: 6,153 Unity cases in 216 envs, seven board builds. Not run on hardware.

**Resume here (2026-12-20, release): `v4.41a.12.21` is an early engineering build for testers**, cut from fork-dev and dated to Monday ([notes](../release-notes.md), [journal](release-journal.md)). Every transmission is followed by a second, short one; testers watch whether that disturbs normal operation. On classic ESP32 boards the new tables sit in RTC slow memory (`MC5_SLOW_RAM`, `src/mc5_build.h`), because the update check needs a free block of 33 kB. RAM baselines of all boards and the T-Beam heap baseline were reset for this release. Released and checked: 73 assets, web flasher, Auto Update from `v4.41a.12.19` on DK5EN-92; DK5EN-98 runs it. DK5EN-90 runs without Ethernet for now. Open: reports from testers, T114, T-Echo and FakeTec on real hardware.

**Resume here (2026-12-20, sync): upstream PR [#1440](https://github.com/icssw-org/MeshCom-Firmware/pull/1440) is merged unchanged (`10e75ce7`, upstream release `v4.41a.12.20`) and synced into fork-dev.** Nothing else was new upstream. New for fork-dev, until now only on `mc5-format`: APP-SENS-01 (`VOK`/`VBAD`, failed reads no longer overwrite good values), the CCS811/BMP280/BMP390 fixes, receive restart after radio commands (also `--listen` and `--mc5sync`). The golden set `test_app_sens` stays on `mc5-format` (needs its `ble_sens_json.h`) and comes with that merge. The next fork release needs a tag date after 12.20. Gate PASS: 5,761 Unity cases in 196 envs, 35 boards. Next: merge fork-dev into `mc5-format`.

**Before the merge (2026-12-20): upstream PR [#1440](https://github.com/icssw-org/MeshCom-Firmware/pull/1440) was opened**, commits `c1cdf53f` and `c82da00e` (`pr/impl-1217`, worktree `../MeshCom-PR-impl1217`) on `507e5999` = upstream release `v4.41a.12.19.PA`; closes #1421-#1434. Content: campaign IMPL-1217, firmware age limit, RAM savings, TEMP-DISP-01, and from `mc5-format` (not on fork-dev yet): `ed385e25` APP-SENS-01, `8aac5875` sensor fixes, `41ea1466` receive restart after radio commands (without the MC5 part). Checked: 35 boards build, host suites (the six red checks left are fork hooks, the `PA` server count, one fork-only line and the web label below), four bench nodes ran the PR image. Second commit, NRF-PRINTF-01 (fork `44dd0f60`): `printf()` of the Adafruit core damaged every output from 256 characters on, seen in the setup and mailbox page of the RAK4631; checked with the PR image on DK5EN-90, 13 pages five times each, none damaged. Left out: IMAGE-SLIM-01, HASH-DRY-01, all MeshCom 5, and the LPS33/DHT names on the web temperature card (TEMP-OFF-01, missing upstream). After the merge: `/sync-upstream`, then remove worktree and branch.

**Since then on fork-dev, local, not pushed:** WEB-GWSRV-01 (country server as a dropdown, `dd19a84d`), layout fixes of the setup and position page on phones, `tools/bench/web_walk.py` (browser walk over every page, card and dropdown of a node, changes nothing).

**Sync 2026-12-19 (evening): `upstream/dev` `507e5999` is in fork-dev.** #1438 (our receive fix for boards with an SX127x, issue #1437 closed) was already here, the fork side was kept. #1439 (Kurt) adds the gateway server row `PA` (The Netherlands, HAMNET only), taken unchanged. **Open, GW-PA-01:** the Internet side of `PA` is marked as directly reachable but has no address, so a node on the Internet with `PA` selected gets 0.0.0.0 for server and time server. Operator 2026-12-19: the PA server does not work properly yet, leave the row as it is until that is settled, no PR and no fork fix. `test_gw_servers` pins the row as it is, with a named exception. Full host gate PASS.

**Resume here (2026-12-18 evening, MC5-CODEC-01 done): MeshCom 5 encoder, decoder and text compression are on fork-dev; nothing calls them, nothing is transmitted** ([campaign](campaign-mc5-codec-20261218.md): result, sizes, list of what is missing before MC5 goes on air; format sheet [13-mc5-frame-format.md](architecture/13-mc5-frame-format.md)). Also done: one FNV-1a instead of eight copies (`e187b884`). Next: bench measurements for MC5 (switching time, sync word), log text rework FLASH-STR-01 as its own step, the next upstream PR IMPL-1217.

**Resume here (2026-12-18, release): `v4.41a.12.19` is out** (Latest, 73 assets, tag on `86450c67`, CI run 50293031194; dated to the next day because upstream uses `v4.41a.12.18`; web flasher `v4.41a.12.19` only, 33 boards, `check` 0 mismatches, gh-pages `d8a10cd3`, Pages `1d3a1b60`). Content: campaign IMPL-1217, firmware expiry (90 days in fork builds, this release ends 2027-03-18; 365 without `MC_AU_DEV_CHANNEL`), APP-INFO-QNH-01 (register `W` always carries QNH, `40b9f108`). Gate 5,573 Unity / 187 envs, 2,486 pytest; idle heap T-Beam 63,316 B. Bench on DK5EN-92: AppLink login and lockout, EXTUDP register query, `"QNH":0` over App Link. **Upstream PR #1436 is merged** (`bd14b2e2`, QNH only, unchanged) and synced into fork-dev (tree unchanged, full gate PASS). Upstream moved its tag `v4.41a.12.18` to that merge and rebuilt the release (assets 2026-12-18 14:26-14:27 UTC, Latest): copies downloaded earlier still lack the fix. No PR of ours is open; all PR worktrees and `pr/*` branches are removed, locally and on the fork (only `fork-dev` and `gh-pages` remain there). Open: the large upstream PR closing #1421-#1434, TDECK-LAG-01 (remaining gap). A new fork release is due before 2027-03-18. Fleet 2026-12-18: DK5EN-1, -14, -90 and -92 run the GitHub release files (version read back on each node), low power off again on DK5EN-1 and DK5EN-90; DK5EN-98 updated by the operator.

**Resume here (2026-12-18 noon, IMPL-1217 bench step and W4): bench checks PASS for RTC-06, IDEE-08 expiry (banner, TX and RX stopped), PWR-02 on DK5EN-1 and DK5EN-90 (relay while sleeping, power hint, web confirm dialog). Upstream synced after #1417/#1419 (`f0089b5d`); correction PR #1420 is merged and synced (`20504327`), upstream released `v4.41a.12.18` with it, so the fork needs a later tag date. W4 heap: idle 61,500 -> 65,076 B on DK5EN-92 (`1c28990f` web head buffer, `aecd2979` on-demand buffers and beeper).** Open: TDECK-LAG-01 service gap (596 ms vs 20 ms target), TD-38 bench checks, a functional bench check of `aecd2979` (APRS-IS upload, AppLink login and lockout, EXTUDP register query, beeper sound), full gate before the upstream PR (later the same day all closed except TDECK-LAG-01, see the entry above). Resume point: [campaign-impl-1217-20261217.md](campaign-impl-1217-20261217.md).

**Resume here (2026-12-17, TEMP-OFF-01): `--tempoff in` now corrects the DHT11/DHT22 and the RAK4631 LPS22** (upstream issue #1418; plan `~/Desktop/plan-temp-offset-dht-lps22-20261217.md`, BACKLOG row TEMP-OFF-01). Both read sites add `node_tempi_off`, the web temperature card names LPS33 and DHT11/DHT22; test_temp_offset runs the real DHT driver (8 cases), `tools/tests/test_temp_offset_sites.py` scans every temperature read site. Release notes of the next version: the effect text in the BACKLOG row (offset other than 0 changes the reported temperature and, on the RAK, QNH). Upstream PR #1419 (the three driver lines only) merged and synced, worktree removed. Hardware check with a real DHT and LPS22 closed, field feedback instead (operator 2026-12-17); SHTC3 stays unnamed on the web card (operator 2026-12-17). Follow-up TEMP-DISP-01: the four local displays show "--" after a failed read; telemetry, BLE and UDP JSON unchanged (operator).

**Resume here (2026-12-17): release `v4.41a.12.17` is out** (Latest, 73 assets, tag on `a4de49a6`, CI run 50067675825; web flasher `v4.41a.12.17` only, `v4.41a.12.14` pruned there). Content: `/V=` back (POS-VKEY-01), G9-HN campaign (group 9 relay, HN from every node, HEY 30 min, gateway HG bound and sign-off), NAT reconnect, generic GPS power-off, T114 display wake. Gate 5381/5382 Unity, 2480 pytest; idle heap T-Beam 60,552 B (HEAP-TBEAM-01, as 12.14); AU headroom T-Beam SX1262/SX1268 9 KB. Upstream PR #1417 (everything since #1405, closes #1408-#1416) merged and synced, worktree removed. GPS power-off on V4, 1W, T114, FakeTec and a real stuck-NAT router: closed without a hardware test, field feedback instead (operator 2026-12-17). Open: field airtime of HN from every node.

**Resume here (2026-12-15, upstream sync): upstream PR #1407 (Christian Ammer, `fix(t114): POS and DM pages follow --theme dark`) merged into fork-dev**, clean, no conflicts; the merge diff is exactly the upstream change (3 files). Gate: `regression.sh --stage 1,2` PASS, 5,318 Unity / 177 envs, 2,480 pytest; `heltec_wifi_lora_32_V3`, `wiscore_rak4631`, `heltec_t114` build. The prepared catch-up branch `pr/fork-catchup-20261213` still merges cleanly onto the new `upstream/dev`. Tag note: upstream `v4.40a.11.22` points elsewhere than the fork tag of that name (old name, no clash with the next fork tag).

**Resume here (2026-12-13, release): `v4.41a.12.14` is out** (Latest, 73 assets, tag moved on operator OK to `a74869ab`, CI run 49143330231 green after run 49131327742 failed the Auto Update headroom check): position frame builder (`--posvalues`), ALT-QNH, 0.0 °C as a reading, APRS-IS fields, page dialogs, "Keep display off", APRS symbol picker on every board (32 images from the MeshMap census plus names, about 8 KB, `tools/build_sym_assets.py`). Web flasher live with 33 boards (gh-pages `27468383`, 12.13 pruned), Pages synced (`e70f07c4`). Open: classic ESP32 growth room only 11-21 KB (AU-ROOM-01); REVIEW.md R2 "Auto Update room" rule waits for an upstream PR; T-Beam idle heap still 3.6 KB under the baseline (HEAP-TBEAM-01).

**Resume here (2026-12-13, POSFRAME-BUILDER waves 1-3 done): position frame builder on fork-dev** (commits `18f936e2`, `2a4180dd`, `2c3449f1`, `21bf0cb6`; [campaign](campaign-posframe-builder-20261213.md)). `--posvalues`, builder card on the Position page, `/V=` dropped, free tag order, 100-byte budget. Wave 4 open: full gate `--stage 1,2`, RAK build, DK5EN-90 flash only on operator OK. DK5EN-1 runs the wave 3 build (OTA 2026-12-13, Chrome check done: builder, over budget, reset, telemetry marks). Open: MC5 encoder follow-up (BACKLOG MC5-ENC-01).

**Resume here (2026-12-12, release): `v4.41a.12.13` is out** (Latest, 73 assets, tag moved on operator OK to `5fca807f`, CI run 49018426373 green): POS-CFG-01 position frame, WEB-UI-02, OTA-BTN-01, INA226 transmit default off, e-paper OTA fix (OTA-EPD-01) and the E290 OTP size flags. Upstream synced: #1401, #1403, #1404, #1392 (merge `140a680d`) and #1405 (merge `d890abb2`, tree unchanged); no PR of ours open. Gate 5,170 Unity / 175 envs, 2,460 pytest. Web flasher live with 33 boards (gh-pages `c978f71b`, 12.12 folder pruned, `check` 0 mismatches), Pages synced (`a142599b`, start page and PR history: 95 merged, round 15). Concept `~/Desktop/konzept-pos-frames-20261212.html` restructured: open items on top (`/S=` upstream, reflector, MeshMap, phone app, bench checks, heap), done below. HEAP-TBEAM-01: the 30 min re-measurement of the released image on DK5EN-92 (now running v4.41a.12.13) stays at 59,948 B after the Auto Update check; the earlier 52,984 B did not recur. Open is only the known gap of about 4 KB below the November baseline (bisect).

**Resume here (2026-12-12, POS-CFG-01 done): position frame campaign stages 1-2 on fork-dev, release `v4.41a.12.13` ready to tag** (commits `9d37b9d7`, `d81280ef`, `835e7332`, `ad3629a6`; [campaign-pos-frame-20261212.md](campaign-pos-frame-20261212.md)). A NaN drops only its tag; `--posparmkeep`; per-field clamp log; APRS-IS wind and gust; `/S=` UV decoded, sending behind `--uvtag` (off until reflector, MeshMap and upstream know it); web card "Position frame" with locked rows, preview and airtime. Full gate 5,169 Unity / 175 envs, 2,460 pytest. DK5EN-1 and DK5EN-92 run the campaign build (normal, not INSTRUMENT). Release notes and journal updated for 12.13 (never published, name free). Next: operator go for the tag push, then CI, assets, flasher `--keep 1`, pages-sync. Open outside the fork: reflector name/comment/groups and `/S=`, MeshMap UV.

**Resume here (2026-12-12, release aborted): `v4.41a.12.13` was tagged and then deleted, nothing published** (CI run 48991599625 cancelled; the tag commit `1461687b` did not build LilyGo_T-Beam-1W: an include lost in the page split, fixed since, test `test_web_pages_include_the_tbeam1w_header_they_use`; the host gate builds no T-Beam-1W). Operator: build the POS-frame concept into the firmware first, then cut the release. Content ready on fork-dev: WEB-UI-02 campaign (web re-layout, telemetry card, APRS-IS weather card, analog card, temperature card by sensor role, QNH fix), OTA-BTN-01, INA226 transmit default off, T-Beam without battery reports USB instead of 5.2 V/100 %. Gate 5,126 Unity, 2,441 pytest. Idle heap T-Beam 60,696 B, 3.3 KB below the November baseline (same gap on 12.12): released on operator decision, search open (HEAP-TBEAM-01). Next: concept answers for POS-CFG-01 (`~/Desktop/konzept-pos-frames-20261212.html`), fixes POS-PARM-01 and POS-NAN-01.

**Resume here (2026-12-12, WEB-UI-02 planned): one campaign for the web UI cleanup and the telemetry card**, all operator decisions taken: [concept-web-ui-cleanup-20261212.md](concept-web-ui-cleanup-20261212.md) (card order, read-only pages, KISS guard, position precision, DM filter, frame preview) and [concept-tele-web-02-20261212.md](concept-tele-web-02-20261212.md) (drag-and-drop telemetry card, mock in `docs/mockups/`). More items to be added by the operator before the start. Known bug until then: the TELE-WEB-01 rows overwrite the title of the External Hardware card; no `fork-nightly` release from this state without that fix.

**Resume here (2026-12-12, TELE-WEB-01): web setup section "Telemetry (APRS PARM / UNIT)" on fork-dev** (DO1TFS request): `--parm`, `--unit`, `--values` (five slot selects), `--ptime` from the web; setters validate via `src/telemetry_parm.h` and refuse instead of cutting; SOFTSER XML no longer overwrites and wipes the operator's `node_unit`/`node_values`. Host gate green; two Opus advisor passes. Open: browser check of the section on a bench node (OTA flash needs the operator), then an upstream PR. BACKLOG row TELE-WEB-01.

**Resume here (2026-12-12, release): `v4.41a.12.12` is out** (Latest, 73 assets, tag on `f69390ff`, CI run 48951234091): refusals reach the app, WiFi TX power import/clamp, App Link state with a cleared password; web flasher live with 33 boards (gh-pages `e87c8bed`, 12.11 folder pruned). Fork issue #4 closed. Gate 5,056 Unity, 2,397 pytest. Not measured: T-Beam idle heap. DK5EN-14 runs the same firmware from fork-dev (untagged build).

**Resume here (2026-12-12): upstream PR #1404 open** (`pr/applink-refuse-txpower`, worktree `../MeshCom-PR-applink`, head `b8aa3cc2`): `--applinkdebug` (APPLINK-LOG-01, until now fork-only), refused values answer the phone + WiFi TX power import/clamp (CMD-REFUSE-01, WIFI-TXP-02, fork `9f28e7e1`), App Link state with a cleared password (APPLINK-STATE-01, fork issue #4, fork `e27113e2`). Benched on DK5EN-14 (`tools/bench/runs/harness/cmd-refuse-applink-state-20261212.summary`). upstream/dev + #1401 + #1403 + #1404 merge cleanly in that order and equal fork-dev `src` up to comments and order; leftover: `command_functions.h` included twice in `web_functions.cpp` (harmless). Open PRs: #1401, #1403, #1404.

**Resume here (2026-12-11): release `v4.41a.12.11` is out (Latest, 73 assets, tag on `3af7f2f0`; the first tag of that name on `cac33d7d` was deleted unpublished after the web grid bug). Content: T-Deck update RAM (AU-32/33, PR #1403), `--tempswap` (PR #1401), EoRa-S3-400TB (#1394), web setup grid and App Link refusal reason (added to #1401). DK5EN-98 runs an untagged USB build of the same fixes (operator: leave it). AU-33 field-confirmed 2026-12-11 (the sound was the cause), rows AU-32/AU-33 closed; web grid checked on DK5EN-98. The Heltec safeboot abort of two proxied uploads was not reproducible and is not pursued further (`webflash.py` now uses Expect and names the route).**

**Resume here (2026-12-17, G9-HN implemented): group 9 fix, HN from every node, HEY every 30 min, gateway sign-off on fork-dev** (W1 `f8ba2d90`, W2 `927d9143`; [campaign](campaign-g9-hn-20261217.md), input HB9CU / HB9VQQ v1.9, [answer](antwort-hb9cu-relay-vorschlaege-20261217.md)). G9-01, HN-RELAY-01 (HN stays 15 min), TRICKLE-30, GWUP-01, TRUNC-VETO. Full host gate PASS 2026-12-17. W3 bench done the same day; shipped in `v4.41a.12.17`, upstream in PR #1417.

## Next steps, in order

- **Upstream PR #1440 is open** (campaign IMPL-1217 and four more fixes, closes #1421-#1434). Already upstream: #1417, #1419, #1420, #1436, #1438.
- **Checks closed (operator 2026-12-18):** the app's Info page works again on the phone; map and SD card on DK5EN-14 are fine (TD-38). APRS-IS upload, beeper sound and the current draw in low-power mode (PWR-02) are closed without a bench test, field feedback instead.
- **Known defects (re-checked in the code 2026-12-18):** TDECK-LAG-01 is mostly fixed, LoRa is serviced during slow web pages, but one gap of up to 596 ms remains on the large setup page (other pages 2-9 ms). On an expired node the web message form now refuses with a dialog (IDEE-08, fixed 2026-12-18 on fork-dev, not in `v4.41a.12.19`; drop the gap from the next release notes); phone app, T-Deck, serial, EXTUDP, KISS, `/rmsend` and the web's send position still report success there.
- **Deadline 2027-03-18:** nodes on `v4.41a.12.19` stop LoRa RX and TX; release and install a newer fork version before.

- **POS-VKEY-01:** `/V=` restored, released in `v4.41a.12.17`, upstream in PR #1417; bench and aprs.fi checks closed (operator 2026-12-17).

1. **Measure (MC5-RES-01, FLASH-STR-01 step 1):** linker map file and a per-symbol size report per board, flash and
   static RAM budget per board in `tools/regression.sh`. Without it no saving holds.
2. **Free flash and heap**, lever by measured gain: FLASH-STR-01 (log levels on nRF52, tokenized debug log),
   CMD-TABLE-01 (golden tests that pin every command's output first, then one command group at a time), NRF-WEB,
   DRY-TWINS-01; heap: TBEAM-HEAP-01, TD-37, WEB-WIPE-COPIES-01.
3. **Done (2026-12-18): campaign MC5-CODEC-01**, encoder, decoder, text compression and hashtag addresses:
   [campaign-mc5-codec-20261218.md](campaign-mc5-codec-20261218.md).
4. **MC5 decisions (MC5-IMPL-01), format part answered 2026-12-18:** operator answers on the format decisions 1, 2, 3 and 12 of
   [architecture/12-mc5-protokoll.md](architecture/12-mc5-protokoll.md) section 7; SF10 on the bench. Then a firmware
   plan with a flash and heap budget per board.
5. **Running: MC5-PIGGY-01**, MeshCom 5 copy after every MeshCom 4 frame on bench nodes:
   [campaign-mc5-piggyback-20261218.md](campaign-mc5-piggyback-20261218.md).
6. **Next after MC5-PIGGY-01 wave 5: MC5-ROUTE-01**, personal messages over a learned hash path. Plan ready, no code:
   [campaign-mc5-routing-20261218.md](campaign-mc5-routing-20261218.md), start with its wave 1.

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
- **Rows:** [BACKLOG.md](BACKLOG.md) section 3.2, table "Focus: MeshCom 5 and resources" (20 rows). Everything else
  in the backlog is parked behind it unless the field forces a fix.
- **MC5 sources:** concept [architecture/12-mc5-protokoll.md](architecture/12-mc5-protokoll.md) (German, twelve
  decisions in section 7; radio profile and send order approved 2026-12-02), measurements
  [research/lora-bytes/](research/lora-bytes/README.md), campaign
  [campaign-lora-bytes-01-20261129.md](campaign-lora-bytes-01-20261129.md), topology concept `meshcom5-topologie/`.

## State

- **Release `v4.41a.12.10`** (tag on `79879cc7`, 71 assets, Latest, web flasher 32 boards, 0 mismatches, 12.07 pruned from the flasher): the P-0423 small fixes, Spectrum filter text and P-0428 App Link mDNS `al` (below). Gate 5,023 Unity in 173 envs, 2,377 pytest. T-Beam idle heap not measured (operator); Heltec V3 idle heap with web server and App Link off about 6.3 KB lower.
- **P-0423 small fixes, spectrum text, P-0428 App Link discovery (2026-12-10, released in `v4.41a.12.10`):** reboot text equals the armed delay and prints once, `--info` shows a pending reboot, the dropped-line notice asks to resend, the spectrum page names the step and the 234 kHz filter, `_meshcom._tcp` is advertised with TXT `al` whenever an ESP32 node has a network. Bench DK5EN-1 passed; campaign [campaign-p0423-small-fixes-20261210.md](campaign-p0423-small-fixes-20261210.md). The P-0423 boot loop itself was not reproduced (upstream v4.41a and v4.41a.12.07). Upstream: issues #1395-#1398, PR [#1399](https://github.com/icssw-org/MeshCom-Firmware/pull/1399) (branch `pr/console-reboot-spectrum-mdns`, 34 envs built) merged upstream 2026-12-10 and synced into `fork-dev` (tree unchanged; upstream only renumbered comment IDs to #1395/#1398). Local PR worktrees and branches (`MeshCom-PR-p0423`, `MeshCom-PR-next` with `pr/ci-node24`) removed 2026-12-10, together with the four merged `pr/*` branches on origin (#1388, #1389, #1391, #1399).
- **Release `v4.41a.12.07`** (tag on `2e65dfd7`, 71 assets, Latest, web flasher 32 boards, 0 mismatches): AU-31 (campaign [campaign-au31-s3-nopsram-20261206.md](campaign-au31-s3-nopsram-20261206.md)) and the title "MeshCom 4.41" from #1390. Gate 5,006 Unity, 2,377 pytest; T-Beam idle heap not measured (bench T-Beam not flashed, operator). Release notes cut to the delta against the official `v4.41a` (operator: no history, no warning boxes; older notes in `release-notes-archive.md`).
- **Release `v4.41a.12.06`** (tag on `6cd8a4c5`, 71 assets, Latest, web flasher 32 boards): host gate 5,002 Unity,
  2,377 pytest; no bench run. The first tag run failed at the RAM gate (no FakeTec baseline, fixed `6cd8a4c5`, tag
  moved with operator OK before anything was published); the second failed at the asset count (`--total 69`, fixed
  `9088edf4`); the draft was verified locally with the same tool and published by hand. The notes body was corrected
  after upstream's own `v4.41a` (operator choice: publish, then fix).
- **Release `v4.40a.12.05`** (tag on `938dcb07`, 69 assets, Latest, web flasher live): BULK-PR-01 phase A (N1-N7),
  AppLink v1.1, LIVE-HAZ-01. Gate 4,990 Unity, 2,376 pytest; T-Beam idle heap 61,724 B, pass. SP2ONG checks the E290
  weather page on this release (WXPAGE-01); buzzer, sleep current and cold boot stay open as NOTIFY-01.
- **Upstream:** #1386 merged 2026-12-05 23:43 (30 closing issues), #1355 merged the same day. #1388 and #1389
  merged 2026-12-06, #1391 (CI actions on their Node 24 majors) merged 2026-12-07 and synced into `fork-dev` (`c6a16d45`, tree unchanged). #1399 merged 2026-12-10 and synced (tree unchanged). No open PR of ours. Next upstream docs PR: delete `v435p_updates/` (already gone on `fork-dev`). Fork-only code that stays off upstream: instrumentation, AU dev channel, T-Deck debug.
- **Foreign PR #1351 (SP6TSE, FakeTec v4, HW ID 62):** second review passed, our `HAS_NRF_ETH` fix `8a183208` is on
  the PR branch, ready to merge; the maintainers merge. #1388 adds ID 62 with the same lines, so whichever lands
  second has a small conflict in `configuration_global.h` and `nbr_views.cpp`; the frozen table in
  `test/test_nbr_views` already has 62 (FAKETEC-REV-01). Review detail in the archived journal.
- **Foreign PR [#1394](https://github.com/icssw-org/MeshCom-Firmware/pull/1394) (EBYTE EoRa-S3-400TB, HW ID 63,
  ESP32-S3 + SX1268 433 MHz, OLED on Wire1):** reviewed 2026-12-10, approved and commented "ready to be merged"; the
  maintainers merge. All shared-code changes are behind `BOARD_EORA_S3_400TB`; merges cleanly onto `upstream/dev`.
  Contributor tested two-node LoRa, OLED, BLE and web console on hardware; battery scaling, external I2C and
  boot/recovery are unverified. Our follow-up `3cb16973` is on the PR branch: BOM removed from the variant
  `configuration.h`, redundant `LORA_RST` pulse dropped (RadioLib `begin()` resets), `extern gps` guard on
  `ENABLE_GPS_DISABLED`; built EoRa, faketec_v4, wiscore_rak4631, wireless-paper, t5_epaper (5 of 5), not re-flashed.
  Merged upstream 2026-12-11 and synced into `fork-dev`: board added to the fork CI (rename, artifact, counts now
  `--pairs 29 --total 73`), the web flasher (`tools/pages_flasher.py`, 33 boards), `tools/resource_baseline.json`;
  AU needs no mapping (asset name = env name). Not in the bench fleet (no hardware). The next release is the first
  with 73 assets.
  - **RAM baseline completed (2026-12-11):** the EoRa row lacked the ESP32 regions `dram0_0_seg` / `iram0_0_seg`,
    so the CI RAM gate would have failed the next tag. Refreshed from a local build (DRAM 205,080 B, IRAM 89,092 B).
    Full fork-dev build 35 of 35, local `resource_watch.py gate` on it: pass (largest growth +352 B on
    `ttgo-lora32-v21`, budget 1 KB). FakeTec v4 (nRF52, RAM line) was already complete.
  - **Host gate after the sync:** `regression.sh --stage 1,2` PASS, 5,023 Unity in 173 envs, 2,377 pytest.
- **Foreign PR [#1392](https://github.com/icssw-org/MeshCom-Firmware/pull/1392) (ChristianAmmer, T114 ST7789
  panel sleep, shared `displaySleep()` / `displayWake()`):** third review 2026-12-11, commented "can be merged"
  with a replacement PR description (R1-R4). All 34 envs built at `e9e55755`. Our follow-up `84192b98` on the PR
  branch: `displayWake()` on the T114 ping/pong wake paths. Built, not flashed; contributor asked to check one ping.
- **New hardware IDs (Rainer, 2026-12-06):** 62 FakeTec v4 (#1351), 63 Ebyte EoRa-S3 (contributor asked in issue
  #1387, board PR #1394, discussion #1282), 64 KFR-LR2012-V1 (Rainer's LR2012 board, not finished). On fork-dev since
  2026-12-06: defines in `src/configuration_global.h`, both name tables and the legacy map in `src/nbr_views.cpp`,
  `tools/berglog.py`, frozen table in `test/test_nbr_views`. Handover note for server, app and McApp:
  [hardware-ids-62-64.md](hardware-ids-62-64.md), upstream in docs PR #1389 (HW-REQ).
- **Field bug SPECTRUM-RANGE-01 (2026-12-06):** with country UK the spectrum scan swept 432-434 MHz. Fixed on fork-dev:
  the window follows the node's channel where the old fixed window does not hold it (UK, UK8, VR2, 435, 436, 442,
  915, MAN). Upstream in #1388 (merged, official `v4.41a`); benched 2026-12-06 on DK5EN-14 (scan starts at 438.900 MHz).
- **Docs 2026-12-06** (`7a276f91`): EXTUDP client contract
  [client-integration-extudp-delivery-status.md](client-integration-extudp-delivery-status.md), four German reference
  pages in `archive/` (ACK status over EXTUDP, commands since v4.40a, AppLink v1.1, changes since v4.40a). Cleaned
  copies without fork references and with masked callsigns went upstream in docs PR #1389.
- **Housekeeping 2026-12-06:** two backlog rows closed into
  [archive/backlog-closed-20261206.md](archive/backlog-closed-20261206.md); 13 rows no longer say "upstream PR (wave
  3)" (upstream in #1316); the RESUME state of 2026-12-05/06 moved to
  [archive/resume-journal-20261206.md](archive/resume-journal-20261206.md).
- **Upstream sync 2026-12-06:** our PRs #1388 and #1389 merged upstream (merge `763e7376`, `src/` unchanged), then
  SP6TSE's FakeTec v4 #1351 (new nRF52 env `faketec_v4` in `default_envs`, hardware ID 62; CI workflow hand-merged,
  web flasher board list, ini and macro goldens regenerated). PR worktrees `MeshCom-PR-next` and `MeshCom-PR-docs`
  removed with their local branches; the remote `pr/*` branches on origin were deleted 2026-12-10.
- **Version 4.41a (operator 2026-12-06):** `SOURCE_VERSION` 4.41 on fork-dev; upstream released the official `v4.41a` the same day (#1390, also sets the title "MeshCom 4.41"; merged into fork-dev 2026-12-06). Every frame carries
  version byte 41; Auto Update offers neither the official `v4.41a` nor 4.40a releases to a node on a dated fork tag. APRS corpus golden updated.
- **AppLink serial log (APPLINK-LOG-01, 2026-12-06):** `--applinkdebug on/off` (runtime only, off by default) prints
  login, lockout, takeover and session-closed lines for AppLink. On fork-dev, host gate PASS; bench on DK5EN-1 and
  DK5EN-90 open (both offline), BLE takeover checked by the app maintainer (done 2026-12-17); upstream deferred.
- **Closed 2026-12-17 (operator):** `fork-nightly` (NIGHTLY-01) is no longer tracked in the backlog. The remote branch `backup/fork-dev-code-review-xdxqzv-fbb5e966` was deleted 2026-12-17 (operator); all 19 commits are on fork-dev (same subjects, 2026-10-26).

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
