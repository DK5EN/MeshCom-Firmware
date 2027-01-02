# RESUME: pick up here

State 2027-01-01. One page; finished work is not kept here. History up to this date: branch `fork-dev` (read-only).

**`2027-dev` is the active branch:** `upstream/dev` up to `b6bdc6744` (the official `v4.42a`), the MeshCom 5 firmware and one layer of tools, tests, docs and specs.

## Releases

- **Current:** `v4.42a.01.01`, with web flasher and Pages. Contents: [release notes](../release-notes.md), [journal](release-journal.md).
- **Content:** the official `v4.42a` merged; the firmware code is that of `v4.41a.12.28` apart from the version number.
- **Servers:** the operator confirmed on 2026-12-31 that they accept 4.42. On 2027-01-01 the mesh map shows at least six gateways of other operators with 4.42a as active. DK5EN-98 logs in with our image (2027-01-01).
- **Runs on:** the production gateway DK5EN-98 (Heltec V3), by online update from `v4.41a.12.28` on 2027-01-01.
- **Before:** `v4.41a.12.28` (2026-12-28), `v4.41a.12.27` (2026-12-27).
- **Skipped for both releases:** the idle-heap check on the T-Beam and any bench test of the neighbour reports with RSSI.
- **Fork firmware expires 90 days after the build.**

## On `2027-dev`, not released yet

- **Firmware fixes F1 to F21** of the [documentation audit](doc-audit-20261231.md): all 20 defects fixed, one commit each. Tested on the host and built; on
  hardware so far F1, F3, F17 and F21, 2027-01-01. Bench cases: [BACKLOG.md](BACKLOG.md), "Bench checks open", D. Manual and wiki change with the release, list in the same file.
  Most visible: `--postime` applies with GPS on while track is off; the T-Deck keeps messages on the SD card; a silent sensor loses its values after 3 minutes.
- **Hardware IDs 65 DJ0CHE-SoftNode, 66 DK5EN-SoftNode** (2027-01-02, agreed with Kurt): upstream PR #1472, and makrohard/MeshCom-Firmware PR #6 (`linux-node`,
  one line). After the merges: remove the worktrees `../MeshCom-PR-next` and `../MeshCom-PR-linux` and their `pr/` branches. Open: the names in mcmap and the app.
- **RAK4631 after the two v4.42a reports (RAK-442, 2027-01-02):** failed saves and kept settings visible in `--info` and on the Info page, Ethernet starts with a
  restart after gateway or web server on, incomplete fixed IP is named, `--cleanflash` removes old files, `--dumpsettings` shows the blocks in use,
  `--watchdog on|off` (120 s, off by default). Not a proven fix for the reports. Upstream with the next PR. The RAK4631 flash limit of the gate is 96 %.
- **Five reports from the support desk checked** (2027-01-01). Fixed here (`0d7a38c8a`, `5fb8123f0`, on all nodes, pushed; release and upstream PRs later, still collecting): INA226 on 0x40 to 0x4F (P-0659), GPIO 19/20 on Heltec V3 and Wireless Stick V3 and a
  refused pin answers the phone (P-0660), a refused `--gateway srv` answers the phone and an unknown stored server is named (P-0657), Bluetooth comes back after a failed
  restart following an update check (BLE-RESUME-01). App side of P-0657 and P-0660: APP-GWSRV-01. P-0658 is fixed in app 4.31. P-0655 is open.
- **DK5EN-98 is on the test server TT with 2 dBm since 2027-01-01** (operator decision, so that all test traffic stays there). Before:
  server OE, 22 dBm. Back with `--txpower 22` and `--gateway srv OE`. Since 18:17 that day DK5EN-98 and all five bench nodes run `0d7a38c8a`.
- **"Send weather report now" says why nothing is sent** (APRSWX-NOW-01, 2027-01-01): with weather reports off the page names the reason, an accepted press is
  confirmed and the result is read again after 16 s. The message stays
  for at least 60 s across the page redraw (`63dac2588`). Tested on DK5EN-1.
- **Map positions:** nodes without GPS stand apart on a line, about 130 m per step (operator decision): DK5EN-98 at 48.406 / 11.737, soft node DK5EN-8 at 48.413 / 11.744.
  Nodes with GPS keep their real position.
- **DK5EN-1 sends weather reports as DK5EN-55** to APRS-IS every 10 minutes, and it stays that way (operator decision). aprs.fi showed wind, gusts, direction and rain
  from made-up values, CO2 as telemetry; these values are removed again. Details: [BACKLOG.md](BACKLOG.md), D.
- **Values from outside over UDP:** new fields `wind`, `gust`, `wdir`, `rain1h`, `rain24h` for telemetry and the APRS-IS weather report; CO2 without `--811 on`;
  every value is checked for its range. Helper scripts: `tools/extudp_send.py` and `.ps1`, guide: [ext_udp_telemetry_guide.md](ext_udp_telemetry_guide.md).
- **Setup page, position:** latitude, longitude and altitude are real values in the fields and can be edited. An unedited latitude or longitude is not sent, because
  the page shows 4 decimals and the node may store more. Not seen on a device yet.
- **Setup page, NTP:** without an own server the field names the server in use, for example `pool.ntp.org (default)`, as the Info page does. Before it
  showed the example `192.168.2.1`.
- **Translations**, made with AI and not checked by native speakers:
  - User manual and handbook in `docs/i18n/` (it, fr, pl, es, pt, el, ja). Check: `uv run tools/manual_i18n_check.py`.
  - The 19 user pages of the wiki in eight languages (the same and German), protocol pages in English only.
    `uv run tools/wiki_i18n.py stale` lists pages whose English source changed; after an update run `check` and `link`.
- **GitHub Pages:** the start page shows pull requests, web flasher and the current release; `releases.html` holds the full
  release history (add each new release there and, folded, in its round in `pr-history.html`). The two talks, the main loop analysis and the neighbour matrix page are
  in `docs/archive/presentation/` and no longer on the site.
- **Updating over Ethernet only** is not possible on T-Connect Pro and T-ETH-Elite: download and update page need WiFi
  (`startJob()` in `src/esp32/fw_update_net.cpp`, Safeboot). The wiki says so now.
- **Display library of the T-Connect Pro stays at 1.6.0.** 1.6.1, 1.6.9 and 1.7.0 do not build with Arduino core 2.0.17 (tried 2027-01-01); 1.6.9 and
  1.7.0 need core 3. The author supports the Arduino IDE only.

## New in `v4.41a.12.28`

- **Neighbour reports (`HN`) carry RSSI and SNR** (`CALL,rssi,snr`). Firmware up to `v4.41a.12.27` drops such a report as a whole.
- **Gateways upload received `HN` reports** (DEF-HN). The servers accept them since icssw-org/MeshCom-Reflector#44 (merged 2026-12-28, installed).
- **The planned install is hidden while Auto Update is on "notify"**, on the Setup page and the Info page.

## New in `v4.41a.12.27`

- **Auto Update finds releases again on boards without PSRAM (AU-CA-01).** `api.github.com` moved from Sectigo to Let's Encrypt
  on 2026-12-26; the check ended in `tls -9984` on DK5EN-1 (Heltec V3). Both roots are now in the first try. Every release up to
  `v4.41a.12.26` and upstream `v4.41a.12.24` has the defect; affected nodes need this update by hand. Upstream since #1460.
- **EoRa-S3-400TB detects its radio oscillator** at every start, crystal or TCXO (EORA-TX-01). `--radioosc` shows the result and
  switches the mode until the next restart. On the board of IW1QNQ it picks crystal mode, but long packets still
  arrive damaged: most likely a hardware fault there. The test on the board of SQ9APP is open
  ([RCA](rca-eora-tx-01-20261226.md)).
- **`--ina226 off` survives a restart** (INA226-01). Whoever switched it off before has to do it once more after the update. A chip that was only detected stays on.
- **T-Deck:** saved positions are kept after an incomplete load (TD-POSDAT-01), the symbol menu shows "Car" (TD-SYM-01).
- **Gateway:** own telemetry goes out over LoRa while the server is silent (GW-TELE-01).
- **Neighbours:** an old report stays expired after 45 days (NBR-WRAP-01).
- **Long texts from a store node** show as one text again on the web page and the T-Deck (LT-STORE-01). The receiver keeps the `{NNN` counter (`src/dm_counter.h`), which also works with old store nodes; a store node now puts it into the id of its delivery (`src/msgstore_msgid.h`). Upstream has the same defect; a PR is planned for later.
- **MeshCom 5:** a node learns no path from a store node delivery (MC5-ROUTE-02).
- **`--stor` is removed.** The announcement of mailbox calls to the server was never used by the server. `node_stor` stays in the saved settings without a function; the store node (`--store`) is unchanged. Upstream still has it; a PR is open work.
- **Held back in this release:** the upload of received `HN` neighbour reports to the server (DEF-HN); on since `v4.41a.12.28`.
- **Neighbour page:** the own row follows the settings; "Mesh" no longer shows the flag of a relay (NBR-OWNROW-01).
- **EXTUDP** rounds positions to 4 decimals (EXTUDP-ROUND-01); `tools/loganalyse.sh` uses the real airtime (LOGAIR-01).

## Upstream

- **Synced on 2027-01-01 up to `b6bdc6744`** (#1470, the official `v4.42a`). Skipped on purpose: the deletion of the English manuals (#1469).
- **The official release `v4.42a` is complete** (2027-01-01, tag on `b6bdc6744`): CI green, 75 files, Latest. Two runs before it had failed,
  because the PlatformIO registry no longer has `GFX Library for Arduino` 1.6.0 (T-Connect Pro). Fix: `29905df14` here, #1470 upstream
  (merged 2027-01-01).
- **The fork keeps the English manuals** (operator decision, 2027-01-01). Do not take over that deletion at a sync. The wiki links to our copies, so
  changes to the German manuals have to be translated here.
- **No open upstream PR** (107 merged). #1467 is merged (2026-12-31), documentation only: corrected manuals and chapters, answers to
  common questions, English chapters in `docs/handbook/`. Findings and open firmware points F1 to F21 (all confirmed 2027-01-01, none fixed): `docs/doc-audit-20261231.md`.
- #1460 is merged: AU-CA-01, INA226-01, TD-POSDAT-01, TD-SYM-01, GW-TELE-01, NBR-WRAP-01, EXTUDP-ROUND-01, NBR-OWNROW-01.
- **New from Kurt:** `--rotate` for the T-Beam Supreme (#1458, not seen on a device) and an Internet address for the PA
  server (#1459, closes GW-PA-01). The Internet side uses the HAMNET addresses; that they answer from a line without HAMNET
  is not checked.
- **#1461 brings `--rotate` to T-Beam, T-Beam SX1262/SX1268, T-Beam Supreme and T3-S3**, not seen on a device. The display bus on these boards drops
  from 400 to 100 kHz.
- **Ours on top of #1458 and #1461, upstream since #1462:** the command table still had the old guard, so these boards rejected `--rotate` as
  unknown. Table and `--help` now use `ROTATE_OLED`, and `disp.rotate` follows the log format.
- #1454 was merged on 2026-12-25 and is in the official `v4.41a.12.24`, which was rebuilt that day under the same name.
- **Issue #1451** stays open until the reporter confirms.
- **Upstream PR #1462 is merged (2026-12-28), a rollup of nine items:** HN with RSSI and SNR, HN upload by gateways, oscillator
  detection of the EoRa-S3-400TB, server mailbox repeat (`5715d1f95`), `--rotate`, the store node's message id, planned install hidden on
  notify, removal of `--stor`, deletion of `v435p_updates/`. It replaces the plan to wait for the FakeTec results. The receiving half of
  LT-STORE-01 (joining parts on the web page and the T-Deck) stays here: upstream has no joining, it belongs to MeshCom 5.
- **The servers accept HN:** icssw-org/MeshCom-Reflector#44 is merged (2026-12-28) and installed.
- **Safeboot images are out of git** (2026-12-28): a USB upload builds them when missing or outdated (`tools/ensure_safeboot.py`). Upstream
  still has them, dated 2026-12-22, older than their source. Propose the change upstream after a USB flash from a fresh clone on a bench node.
- **MeshCom 5 has no PR** until the MeshCom team has agreed.

## Running and next

- **EoRa-S3-400TB (EORA-TX-01):** IW1QNQ has tested v4.41a.12.27, no cure (2026-12-27). The MeshCom 5 copy is
  ruled out as the cause (2026-12-28). Waiting for an SDR recording by IW1QNQ and for the test by SQ9APP: `~/Desktop/EoRa-S3-400TB-test-instructions.md`. No firmware work planned.
- **HN upload (DEF-HN):** shipped in `v4.41a.12.28`. Open: bench proof, and the rollout of MeshCom-Reflector and MeshMap with the same format.
- **DK5EN-91 (T-LoRa V2.1), long run for P-0551:** ran on `v4.41a.12.25` from 2026-12-25 08:25 without a restart and was ended after 9.5 h for the update to `v4.41a.12.26` (new start 17:52). The 24 h run from 2026-12-26 on continues the check with the new release.
- **2026-12-26, 12:00:** MeshCom 4 reception with and without the MeshCom 5 copy in alternating blocks, then a 24-hour run with copies on (`tools/bench/mc5_piggyback.py`). Heltec V3, T-Beam, T-LoRa and T-Deck Plus on external power over the network console, RAK4631 on USB.
- **Testers wanted:** light sleep on Heltec V4.3, Stick V3, Wireless Paper and E22; the pin fix of the T-ETH Elite.
- **Power draw** is measured by field testers, not on the bench.
- **Update mode (Safeboot):** upload from a phone with the new version and Android are not checked ([campaign](campaign-rm-port.md)).
- **App side** of the phone gateway ([for the app maintainer](phone-gateway-app.md)) and of `--getset` ([app registers](app-registers.md)) is open.

Everything else that is open: [BACKLOG.md](BACKLOG.md).
