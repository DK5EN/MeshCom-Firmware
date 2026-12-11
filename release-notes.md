> [!IMPORTANT]
> **This is not the official MeshCom firmware.** The official firmware is developed and released by the ICSSW team at [icssw-org/MeshCom-Firmware](https://github.com/icssw-org/MeshCom-Firmware) — please look there first, and support the project there.

## What this release is

**`v4.41a.12.11` lets the T-Deck update again: the audio driver no longer holds 37 KB of RAM, a connected phone is disconnected for the update, and "Bluetooth off" frees the Bluetooth memory.** It also adds `--tempswap` for outdoor DHT/BME sensors and the EBYTE EoRa-S3-400TB board. Your configuration survives the update.

Update as usual: web flasher, `.bin` over USB, `tools/webflash.py`, or Auto Update on the `dev` channel. A T-Deck that refuses the Auto Update with "Not enough free memory" needs one manual update (web flasher or `.bin`), or `--mute on` and a reboot before the Auto Update; after that, Auto Update works with sound on too.

### Key facts

- **Base:** the official `v4.41a` (upstream `dev` up to #1399 and #1394), plus the fork-only firmware below, so the images are not byte-identical to the official ones.
- **Fork-only firmware:** the T-Deck update fixes (offered upstream as #1403), `--tempswap` (offered as #1401), the Auto Update fix for ESP32 without PSRAM from `v4.41a.12.07` (in #1403 too), the AppLink serial log (`--applinkdebug`) and the `dev` Auto Update channel.
- **How to tell builds apart:** `--info` prints `...AU env=<board> tag=v4.41a.12.11` and `FLASH_VERSION 20261211`; `--id` ends in `:v4.41a.12.11`.
- **Configuration:** `FLASH_STRUCT_VERSION` stays at `20260724`, so settings are kept. The new setting `--tempswap` defaults to `off`. Safeboot stays at capability v3.
- **Auto Update channels:** `prod` reads the latest icssw-org release, `dev` (`--updchan dev`) the Latest release of this fork. Mode always `notify`.
- **Assets (73):** 29 ESP32 application `.bin` plus 29 `.autoupdate` files, the four nRF52 boards as `.uf2` and DFU `.zip`, and seven support files. New: `EoRa-S3-400TB.bin` and its `.autoupdate`.

## New in `v4.41a.12.11`

**T-Deck: Auto Update has enough memory again** (upstream issue #1402)

- **The audio driver holds its RAM only while a sound plays** (AU-33).
  - Cause: with sound on (`--mute off`) the I2S audio driver stayed installed after boot, 8 DMA buffers of 1024 frames, 33-37 KB of internal RAM. A field T-Deck sat at 19.8 KB free and the update needs 24 KB. Muted nodes released the driver at boot, so not every T-Deck showed it.
  - Now: the driver is installed before a sound and removed 3 s after the last one. A T-Deck Plus with sound on ends its boot with 62.9 KB free instead of about 24 KB (DK5EN-14, 2026-12-11). If the driver cannot be installed, that sound is skipped.
  - Side effect: CW tones played after an MP3 have the right pitch again (the sample rate is set fresh with each install).
- **The update pauses Bluetooth on the T-Deck too** (AU-32).
  - Cause: the Bluetooth stack (about 45 KB) was stopped for the update only on the classic ESP32 and on ESP32-S3 boards without PSRAM.
  - Now: every board stops an idle Bluetooth stack for the update and starts it again afterwards.
- **A connected phone is disconnected for the update** (AU-33).
  - Cause: on an ESP32-S3, stopping the Bluetooth stack with a link up crashes, so the update kept Bluetooth on whenever a phone was connected and then ran out of memory.
  - Now: the node ends the link cleanly (no new advertising, disconnect, wait up to 3 s), stops the stack, runs the check or download and starts Bluetooth again. The phone can reconnect afterwards (tested with a BLE test client, not with the MeshCom app). If the phone does not let go, the stack stays up and advertising is restored.
  - An App Link session over LAN does not count as a Bluetooth link and keeps running.
- **"Bluetooth off" frees the memory** (AU-33).
  - Cause: the switch in the T-Deck header (and `--ble off`) only stopped advertising and disconnected the phone; the stack stayed loaded.
  - Now: it stops the stack, +48 KB on a T-Deck Plus. A node that boots with Bluetooth off starts no stack, and an update does not switch a stack back on that the user turned off. "Bluetooth on" during an update is carried out after it.
- **The web hint "A connected phone may block the update"** now appears only on the classic ESP32, where it is still true.
- Background: [`docs/campaign-au33-tdeck-heap-20261211.md`](https://github.com/DK5EN/MeshCom-Firmware/blob/v4.41a.12.11/docs/campaign-au33-tdeck-heap-20261211.md).

**Sensors**

- **`--tempswap on` sends the main sensor as outdoor temperature** (TEMP-SWAP-01, upstream issue #1400).
  - Cause: a DHT11/DHT22, BME280, AHT20 or SHT21 always went out as indoor `/T=`; only a DS18B20 reached outdoor `/O=`. A sensor mounted outdoors showed up as indoor on map and app.
  - Now: with `--tempswap on` the main sensor goes out as `/O=` and the DS18B20 (or second sensor) as `/T=`. Default `off`, as before. Console, web setup ("External Hardware Settings"), info page, `--info` and the JSON export know it.

**Web setup**

- **External Hardware Settings line up again** (upstream #1401).
  - Cause: the three beeper switches sat in the block for input fields, so from the beeper on every button moved left and every field right. In since `v4.40a.12.05`, on every ESP32 board except the T-Decks.
  - Now: beeper fields with their buttons, the switches below in the switch block.
- **App Link says why it cannot be switched on** (upstream #1401).
  - Cause: without a node password the web page answered only "Value could not be set.".
  - Now: "AppLink needs a password: set it first (Remote Admin, Password, or --passwd)". The Remote Admin card says that its password is also the App Link password.

**New board**

- **EBYTE EoRa-S3-400TB** (ESP32-S3 with SX1268, hardware ID 63, upstream #1394 by sq9appea5kdh-ui): built and shipped, in the web flasher as "Ebyte EoRa-S3-400TB".

## What changes on the air

**With `--tempswap off` (the default) nothing changes on the air.** With `--tempswap on` the two temperature tags swap their values; tags and lengths stay the same.

## Supported hardware

- **Bench-tested for this release:** T-Deck Plus (DK5EN-14).
- **Built and shipped, not on our bench for this release:** every other board, including the T-Deck, the T-Deck Pro and the new EoRa-S3-400TB.

## Verification for this release

- **Host suite:** `tools/regression.sh --stage 1,2` PASS on the release tree (2026-12-11): 5,053 Unity test cases passed (1 skipped) in 174 native environments, the golden selftest, the board link builds of Heltec V3, T-Beam, RAK4631, T114 and T-Echo, 2,388 pytest cases. Every fix has tests that fail on the old code.
- **Build:** CI builds all 35 shipped environments from the tagged tree; the 29 `.autoupdate` files are re-inflated byte-exact after download.
- **Bench:** T-Deck Plus DK5EN-14 (2026-12-11), on an INSTRUMENT build of the same firmware, sound on:
  - Boot ends at 62.9 KB internal RAM free. A sound installs the driver (-33.7 KB), 3 s later it is gone again.
  - Phone connected plus update check: phone disconnected after 50 ms, check passed at 93 KB free, Bluetooth back on. The same with RAM eaten down to field level, and with a message sound during the TLS connection.
  - Check, download (1.66 MB in 18 s) and install of a newer image: passed (AU-32 stage).
  - "Bluetooth off" +48 KB, "on" starts the stack again. Ten Bluetooth on/off cycles left the heap flat. No crash in any run.
- **Field confirmation (2026-12-11):** the owner of the T-Deck that reported the problem checked the update with this release; the sound was the cause.
- **Web setup:** the External Hardware Settings layout was checked on a Heltec V3 (DK5EN-98).
- **Idle heap on the T-Beam (DK5EN-92):** not measured for this release (the T-Beam was not flashed).

### Still pending

- **`--tempswap` with a real DHT11 outdoors.**

## Known gaps, stated plainly

**New in this release**

- **Sounds during an update:** a sound that plays while an update runs still costs 33 KB for 3 s. The bench run with a sound during the TLS connection passed, but the margin is smaller.
- **The web setup fixes are checked by tests (grid cells, refusal text) and on one Heltec V3; other boards not looked at.**
- **Not on the bench:** the T-Deck (without Plus) and the T-Deck Pro, only built; `--tempswap` on hardware; the EoRa-S3-400TB.
- **The app has no `--tempswap` switch yet**; use the console or the web setup.

**From earlier releases, still open**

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

- **Merged upstream since the last release:** the console, Spectrum and App Link fixes of `v4.41a.12.10` (#1399) and the EoRa-S3-400TB board (#1394), both in upstream `dev`, not yet in an official release.
- **Offered upstream, open:** the T-Deck update fixes together with AU-31 as PR [#1403](https://github.com/icssw-org/MeshCom-Firmware/pull/1403) (closes #1402), and `--tempswap` as PR [#1401](https://github.com/icssw-org/MeshCom-Firmware/pull/1401) (issue #1400).
- **Fork-only by design:** the AppLink serial log, the `dev` Auto Update channel (built only with `MC_AU_DEV_CHANNEL`) and the INSTRUMENT bench diagnostics (not in release images).

## Earlier fork releases

The notes of `v4.41a.12.10` and every older fork release are in [`docs/release-notes-archive.md`](https://github.com/DK5EN/MeshCom-Firmware/blob/fork-dev/docs/release-notes-archive.md).
