> [!IMPORTANT]
> **This is not the official MeshCom firmware.** The official firmware is developed and released by the ICSSW team at [icssw-org/MeshCom-Firmware](https://github.com/icssw-org/MeshCom-Firmware) — please look there first, and support the project there.

## What this release is

**`v4.41a.12.07` is the official `v4.41a` plus one fix: Auto Update finishes on ESP32 boards without PSRAM, such as a T-Beam Supreme whose PSRAM is not found and the Heltec V3. On an ESP32-S3, disconnect the phone app before an Auto Update.** Your configuration survives the update.

Update as usual: web flasher, `.bin` over USB, `tools/webflash.py`, or Auto Update on the `dev` channel.

### Key facts

- **Base:** the official `v4.41a` (upstream `dev` up to #1390, `e3907be8`), plus the fork-only firmware below, so the images are not byte-identical to the official ones.
- **Fork-only firmware:** the Auto Update fix for ESP32 without PSRAM with its boot and memory log lines (AU-31). Also fork-only, as before: the AppLink serial log (`--applinkdebug`) and the `dev` Auto Update channel.
- **How to tell builds apart:** `--info` prints `...AU env=<board> tag=v4.41a.12.07` and `FLASH_VERSION 20261207`; `--id` ends in `:v4.41a.12.07`.
- **Configuration:** `FLASH_STRUCT_VERSION` stays at `20260724`, so settings are kept. Safeboot stays at capability v3.
- **Auto Update channels:** `prod` reads the latest icssw-org release, `dev` (`--updchan dev`) the Latest release of this fork. Mode always `notify`.
- **Assets (71):** 28 ESP32 application `.bin` plus 28 `.autoupdate` files, the four nRF52 boards as `.uf2` and DFU `.zip`, and seven support files.

## New in `v4.41a.12.07`

**Auto Update on ESP32-S3 without PSRAM**

- **Auto Update finishes on ESP32-S3 boards that run without PSRAM** (AU-31).
  - Cause: after the download, the check of the compressed image needs about 11.4 KB in one piece. On an S3 without PSRAM that block was missing while Bluetooth held its memory, the update stopped with `nomem`, The Bluetooth pause and the check after a restart existed only on the classic ESP32. Seen on a T-Beam Supreme whose 8 MB PSRAM is not found at boot.
  - Now: during the check and the download, Bluetooth pauses on every ESP32-S3 without PSRAM while no phone is connected, which frees about 45 KB. If the memory is still short, the image is kept and checked at the next restart, before WiFi and Bluetooth start. This applies to every ESP32 without PSRAM.
  - With a phone connected, Bluetooth does not pause on an S3. The web page then says "A connected phone uses the memory the update needs -- disconnect it, then check again" instead of offering a pause button.
  - Measured: Heltec V3 (DK5EN-1, 2026-12-06/07), 20 checks with pause and resume, an image check moved to the restart, then Safeboot installed it. T-Beam Supreme in the field (2026-12-07): the pause freed 45,272 B, the check fit, the node updated to `v4.41a.12.06`.
  - Background: [`docs/campaign-au31-s3-nopsram-20261206.md`](https://github.com/DK5EN/MeshCom-Firmware/blob/v4.41a.12.07/docs/campaign-au31-s3-nopsram-20261206.md).

**Diagnostics in the serial log**

- **Two boot lines name the chip and whether PSRAM was found:** `[BOOT];psram;found;<0|1>;size;<bytes>` and `[BOOT];chip;<model>;rev;<n>;pkg;<n>;flash;<bytes>`, on every ESP32 board.
- **Auto Update prints a memory map at each step** (`[AU];hm;<step>;...`): free memory, largest free block, lowest value since boot and block counts for internal and DMA memory, at the start of a check or install, after each HTTP answer, after the download and before the image check. `[AU];hm;ble;...` shows what the Bluetooth pause freed. Each map takes about 0.6 ms.

**Version**

- **Boot screens, the TFT splash and the web logo show "MeshCom 4.41"**, like the official `v4.41a` (upstream #1390).

## What changes on the air

**Compared with the official `v4.41a`, nothing changes on the air.**

## Verification for this release

- **Host suite:** `tools/regression.sh --stage 1,2` PASS on the release tree (2026-12-07): 5,006 Unity test cases in 172 native environments, the golden selftest, the board link builds of Heltec V3, T-Beam, RAK4631, T114 and T-Echo, 2,377 pytest cases. The fix has tests that fail on the old code.
- **Build:** CI builds all 34 shipped environments from the tagged tree; the 28 `.autoupdate` files are re-inflated byte-exact after download.
- **Bench:** Heltec V3 DK5EN-1 (2026-12-06/07): 100 forced Bluetooth pauses, 20 checks with pause and resume, an image check moved to the restart and installed by Safeboot. Field: a T-Beam Supreme (2026-12-07), pause freed 45,272 B, update installed. Summary: [`w3.summary`](https://github.com/DK5EN/MeshCom-Firmware/blob/v4.41a.12.07/tools/bench/runs/harness/au31-20261206/w3.summary).

## Known gaps, stated plainly

- **A connected phone blocks the Bluetooth pause on an ESP32-S3:** without PSRAM the update can still stop with `nomem`. Disconnect the phone and check again; the web page says so.
- **Measured on two boards only:** Heltec V3 and one T-Beam Supreme. Wireless Tracker, T3-S3, Heltec V4 and the other S3 boards without PSRAM run the same code untested.
- **Gateways on an ESP32-S3 without PSRAM pause Bluetooth for each update check** (a few seconds). A connected phone keeps its link, because the pause then does not happen.
- **T-Beam Supreme without PSRAM:** a field unit reports `[BOOT];psram;found;0` although the board is sold with 8 MB PSRAM. Whether the chip is missing or does not start is open.
- **Going back to an official build** removes the fix; its next Auto Update can stop with `nomem` again. Auto Update does not offer the official `v4.41a` to this release; flash it by hand.
- Everything else is the official `v4.41a`: report its issues to [icssw-org/MeshCom-Firmware](https://github.com/icssw-org/MeshCom-Firmware).

## Installing

- **[Web flasher](https://dk5en.github.io/MeshCom-Firmware/flash/)** (recommended): flash over USB from the browser, board detection built in, includes Safeboot v3 and the bootloader.
- **ESP32, manual:** the `.bin` for your board over USB, or over WiFi with `tools/webflash.py` (application only, Safeboot unchanged).
- **nRF52** (`wiscore_rak4631`, `heltec_t114`, `t_echo`, `faketec_v4`): `.uf2` (double-tap reset, copy the file to the volume that appears) or the DFU `.zip` with `adafruit-nrfutil` over serial.
- **`<board>.autoupdate`** files are for Auto Update; no manual handling.

## Upstream

- **Not offered upstream yet:** the Auto Update fix for ESP32 without PSRAM (AU-31).
- **Fork-only by design:** the AppLink serial log, the `dev` Auto Update channel (built only with `MC_AU_DEV_CHANNEL`) and the INSTRUMENT bench diagnostics (not in release images).

## Earlier fork releases

The notes of `v4.41a.12.06` and every older fork release are in [`docs/release-notes-archive.md`](https://github.com/DK5EN/MeshCom-Firmware/blob/fork-dev/docs/release-notes-archive.md).
