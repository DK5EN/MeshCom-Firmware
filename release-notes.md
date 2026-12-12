> [!IMPORTANT]
> **This is not the official MeshCom firmware.** The official firmware is developed and released by the ICSSW team at [icssw-org/MeshCom-Firmware](https://github.com/icssw-org/MeshCom-Firmware) — please look there first, and support the project there.

## What this release is

**`v4.41a.12.12` tells the app why a value was refused, keeps the WiFi transmit power within 2 to 20 dBm after a config import, and shows the real App Link state after the node password was cleared.** No action needed. Your configuration survives the update.

Update as usual: web flasher, `.bin` over USB, `tools/webflash.py`, or Auto Update on the `dev` channel.

### Key facts

- **Base:** the official `v4.41a` (upstream `dev` up to #1399 and #1394), plus the fork-only firmware below, so the images are not byte-identical to the official ones.
- **Fork-only firmware:** the fixes of this release and the AppLink serial log (`--applinkdebug`, offered upstream as #1404), the T-Deck update fixes (#1403), `--tempswap` and the web setup fixes (#1401), the Auto Update fix for ESP32 without PSRAM from `v4.41a.12.07` (in #1403 too) and the `dev` Auto Update channel.
- **How to tell builds apart:** `--info` prints `...AU env=<board> tag=v4.41a.12.12` and `FLASH_VERSION 20261212`; `--id` ends in `:v4.41a.12.12`.
- **Configuration:** `FLASH_STRUCT_VERSION` stays at `20260724`, so settings are kept. No new setting. Safeboot stays at capability v3.
- **Auto Update channels:** `prod` reads the latest icssw-org release, `dev` (`--updchan dev`) the Latest release of this fork. Mode always `notify`.
- **Assets (73):** 29 ESP32 application `.bin` plus 29 `.autoupdate` files, the four nRF52 boards as `.uf2` and DFU `.zip`, and seven support files. Same list as `v4.41a.12.11`.

## New in `v4.41a.12.12`

**App and console**

- **A refused value now reaches the app** (CMD-REFUSE-01, upstream #1404).
  - Cause: a command with a value out of range or not a number (for example `--wifitxpower 25`, `--maxhop 99`, `--txpower abc`) was refused only on the serial port and the net console. Over Bluetooth or App Link the app could not tell a refused value from an accepted one.
  - Now: the same text goes back to the app as a "response" message, for all 16 range and number checks plus `--storetime` and `--storeslots`. Console output is unchanged.
  - Unchanged: `--setlat`, `--setlon` and `--setalt` still echo the command on a refusal.

**WiFi transmit power**

- **A config import keeps the WiFi transmit power within 2 to 20 dBm** (WIFI-TXP-02, upstream #1404).
  - Cause: the web config import accepts `node_wifip` from 0 to 100 so that backups from before upstream #1355 (stored in quarter dBm, for example 60) still restore. Until the reboot that value stood as it was and was reported to the app.
  - Now: the import converts it before saving (60 becomes 15 dBm). The value handed to the WiFi driver is capped at 20 dBm like the command (it allowed 21).

**App Link**

- **A cleared node password shows as "on, stopped: no password"** (APPLINK-STATE-01, fork issue #4, upstream #1404).
  - Cause: clearing the password stops App Link but keeps its "on" setting on purpose, so it starts again by itself once a password is set. The web Info page showed "AppLink: on", `--applink` said "AppLink off (no password)".
  - Now: both say "on, stopped: no password" (RAK with ext UDP on: "on, stopped: ext UDP on"). The behaviour is unchanged; `--applink off` still switches it off for good.

## What changes on the air

**Nothing.** All changes are local: console, app link and web.

## Supported hardware

- **Bench-tested for this release:** T-Deck Plus (DK5EN-14).
- **Built and shipped, not on our bench for this release:** every other board.

## Verification for this release

- **Host suite:** `tools/regression.sh --stage 1,2` PASS on the release tree (2026-12-12): 5,055 Unity test cases passed (1 skipped) in 174 native environments, the golden selftest, the board link builds of Heltec V3, T-Beam, RAK4631, T114 and T-Echo, 2,397 pytest cases. Every fix has tests that fail on the old code.
- **Build:** CI builds all 35 shipped environments from the tagged tree; the 29 `.autoupdate` files are re-inflated byte-exact after download.
- **Bench:** T-Deck Plus DK5EN-14 (2026-12-12), same firmware as this release, over the net console and App Link:
  - Over App Link the app receives "wifitxpower 25 not between 2dBm and max 20 dBm", "wifitxpower: <abc> is not a number" and "maxhop 99 not between 1 and 6".
  - Config import with `node_wifip` 60: 15 after the reboot, the app reports 15.
  - Password cleared: Info and `--applink` show "on, stopped: no password"; with a new password App Link runs again without `--applink on`.
- **Idle heap on the T-Beam (DK5EN-92):** not measured for this release (the T-Beam was not flashed).

### Still pending

- **The refusal texts in the MeshCom app itself** (the bench used a test client).
- **`--tempswap` with a real DHT11 outdoors.**

## Known gaps, stated plainly

**New in this release**

- **The about 2 s between a config import and the reboot** are checked by a host test only (the bench node had no serial log).
- **App Link on the RAK4631** with this release is not on the bench.

**From earlier releases, still open**

- **Sounds during an update:** a sound that plays while an update runs still costs 33 KB for 3 s.
- **The web setup fixes** (grid, App Link refusal reason) are checked by tests and on one Heltec V3; other boards not looked at.
- **Not on the bench:** the T-Deck (without Plus), the T-Deck Pro, the EoRa-S3-400TB; `--tempswap` on hardware.
- **The app has no `--tempswap` switch yet**; use the console or the web setup.
- **Classic ESP32 with a connected phone:** the update uses the forced Bluetooth pause as before; the web page still asks to disconnect the phone when memory is short.
- **Going back to an official build** removes the fork fixes. Auto Update does not offer the official `v4.41a` to this release; flash it by hand.
- **A console line that arrives during a LoRa transmission** must still be sent again.
- Everything else is the official `v4.41a`: report its issues to [icssw-org/MeshCom-Firmware](https://github.com/icssw-org/MeshCom-Firmware).

## Installing

- **[Web flasher](https://dk5en.github.io/MeshCom-Firmware/flash/)** (recommended): flash over USB from the browser, board detection built in, includes Safeboot v3 and the bootloader.
- **ESP32, manual:** the `.bin` for your board over USB, or over WiFi with `tools/webflash.py` (application only, Safeboot unchanged).
- **nRF52** (`wiscore_rak4631`, `heltec_t114`, `t_echo`, `faketec_v4`): `.uf2` (double-tap reset, copy the file to the volume that appears) or the DFU `.zip` with `adafruit-nrfutil` over serial.
- **`<board>.autoupdate`** files are for Auto Update; no manual handling.

## Upstream

- **Offered upstream, open:** the fixes of this release together with the AppLink serial log as PR [#1404](https://github.com/icssw-org/MeshCom-Firmware/pull/1404); the T-Deck update fixes as PR [#1403](https://github.com/icssw-org/MeshCom-Firmware/pull/1403) (closes #1402); `--tempswap` and the web setup fixes as PR [#1401](https://github.com/icssw-org/MeshCom-Firmware/pull/1401) (issue #1400).
- **Merged upstream, not yet in an official release:** the console, Spectrum and App Link fixes of `v4.41a.12.10` (#1399) and the EoRa-S3-400TB board (#1394).
- **Fork-only by design:** the `dev` Auto Update channel (built only with `MC_AU_DEV_CHANNEL`) and the INSTRUMENT bench diagnostics (not in release images).

## Earlier fork releases

The notes of `v4.41a.12.11` and every older fork release are in [`docs/release-notes-archive.md`](https://github.com/DK5EN/MeshCom-Firmware/blob/fork-dev/docs/release-notes-archive.md).
