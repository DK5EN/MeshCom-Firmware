> [!IMPORTANT]
> **This is not the official MeshCom firmware.** The official firmware is developed and released by the ICSSW team at [icssw-org/MeshCom-Firmware](https://github.com/icssw-org/MeshCom-Firmware) — please look there first, and support the project there.

## What this release is

**`v4.41a.12.10` is the official `v4.41a` plus the fork fixes: the console says when and why the node reboots, the Spectrum page explains its 234 kHz filter, and the app's LAN search now finds every ESP32 node with a network.** Your configuration survives the update.

Update as usual: web flasher, `.bin` over USB, `tools/webflash.py`, or Auto Update on the `dev` channel.

### Key facts

- **Base:** the official `v4.41a` (upstream `dev` up to #1391), plus the fork-only firmware below, so the images are not byte-identical to the official ones.
- **Fork-only firmware:** the four fixes below (offered upstream as #1399), the Auto Update fix for ESP32 without PSRAM from `v4.41a.12.07` (AU-31), the AppLink serial log (`--applinkdebug`) and the `dev` Auto Update channel.
- **How to tell builds apart:** `--info` prints `...AU env=<board> tag=v4.41a.12.10` and `FLASH_VERSION 20261210`; `--id` ends in `:v4.41a.12.10`.
- **Configuration:** `FLASH_STRUCT_VERSION` stays at `20260724`, so settings are kept. Safeboot stays at capability v3.
- **Auto Update channels:** `prod` reads the latest icssw-org release, `dev` (`--updchan dev`) the Latest release of this fork. Mode always `notify`.
- **Assets (71):** 28 ESP32 application `.bin` plus 28 `.autoupdate` files, the four nRF52 boards as `.uf2` and DFU `.zip`, and seven support files.

## New in `v4.41a.12.10`

**Console: reboots you can see**

- **The reboot text states the real delay and appears once per line** (upstream #1395).
  - Cause: `--wifiap on` printed "Auto. Reboot after 15 sec." but rebooted after 5 s; `--setssid X --setpwd Y` printed the text twice. Users who paste a configuration line by line saw a reboot every 15-30 s and took it for a boot loop.
  - Now: every command that schedules a reboot prints "Auto. Reboot after N sec." with the delay it really arms, at most once per line. Commands that rebooted silently stay silent.
- **`--info` shows a pending reboot:** `...REBOOT pending in N s`, while one is scheduled.
- **A command lost during a LoRa transmission says so** (upstream #1396).
  - Cause: on ESP32 the console drops a line that arrives while the node transmits (protection against UART noise on 1-2 W boards). The old notice only counted bytes.
  - Now: `...command dropped while LoRa was transmitting (N byte(s)), please send it again`. The drop itself stays.

**Spectrum page**

- **The text names the step and the 234 kHz receive filter** (upstream #1397).
  - Cause: the page called the 25 kHz step a "scan bandwith". Every step is measured with the fixed 234 kHz filter of the scan patch, so neighbouring columns overlap and a narrow signal looks about 234 kHz wide.
  - Now: "... in steps of 0.025 MHz. Each step is measured with a fixed 234 kHz receive filter, so neighbouring columns overlap ...". The measurement is unchanged.

**App Link LAN search**

- **ESP32 nodes advertise `_meshcom._tcp` whenever they have a network, with the App Link state in TXT `al`** (upstream #1398).
  - Cause: the service existed only with App Link on, a password set and the listener running. The app's LAN search found nothing on other nodes and could not say why.
  - Now: `al` = `on` (login possible), `nopw` (App Link on, no password), `off` (App Link off) or `down` (on, listener not up). Only `on` accepts a login. A change of `al` is updated in place within a few seconds.
  - Background: [`docs/applink-api-contract.md`](https://github.com/DK5EN/MeshCom-Firmware/blob/v4.41a.12.10/docs/applink-api-contract.md), section Discovery.

## What changes on the air

**Compared with the official `v4.41a`, nothing changes on the air.**

## Verification for this release

- **Host suite:** `tools/regression.sh --stage 1,2` PASS on the release tree (2026-12-10): 5,023 Unity test cases in 173 native environments, the golden selftest, the board link builds of Heltec V3, T-Beam, RAK4631, T114 and T-Echo, 2,377 pytest cases. Every fix has tests that fail on the old code.
- **Build:** CI builds all 34 shipped environments from the tagged tree; the 28 `.autoupdate` files are re-inflated byte-exact after download.
- **Bench:** Heltec V3 DK5EN-1 (2026-12-10, 2 dBm):
  - Reboot text printed once, `--info` showed `...REBOOT pending in 11 s`, reboot 16 s after the command. `--wifiap on` said 5 s and rebooted after about 6 s.
  - The drop notice appeared for a command sent during a group 9999 transmission.
  - The Spectrum page served by the node shows the new text.
  - `dns-sd` from a Mac: `al` went `off`, `on`, `nopw`, `on`, `off` with the commands, each within 2-4 s.
  - Idle heap with web server and App Link both off: about 6.3 KB lower than `v4.41a.12.07` (mDNS now runs). With the web server on, unchanged.
- **Field report checked:** a Heltec V3 "rebooting every 30 seconds" after 4.41a was replayed on DK5EN-1 with the official `v4.41a` and with `v4.41a.12.07` after an erase. No boot loop: every reboot came from a command or from opening the serial port (`RESET_REASON=1 POWERON` on the CP2102 boards).
- **Idle heap on the T-Beam (DK5EN-92):** not measured for this release (operator decision, the T-Beam was not flashed). The Heltec V3 figure above is the only heap measurement.

## Known gaps, stated plainly

**New in this release**

- **More memory in use when the web server and App Link are both off:** mDNS now always runs with a network, about 6.3 KB on a Heltec V3. With the web server on (the default) nothing changes.
- **Older app versions** do not know `al` and now list nodes they cannot log in to.
- **Not on the bench:** `al=down`, Ethernet boards, mDNS in AP-only mode.
- **Still dropped:** a console line that arrives during a LoRa transmission must be sent again.

**From `v4.41a.12.07`, still open**

- **A connected phone blocks the Bluetooth pause on an ESP32-S3:** without PSRAM the Auto Update can still stop with `nomem`. Disconnect the phone and check again.
- **The Auto Update fix was measured on two boards only:** Heltec V3 and one T-Beam Supreme.
- **Going back to an official build** removes the fork fixes. Auto Update does not offer the official `v4.41a` to this release; flash it by hand.
- Everything else is the official `v4.41a`: report its issues to [icssw-org/MeshCom-Firmware](https://github.com/icssw-org/MeshCom-Firmware).

## Installing

- **[Web flasher](https://dk5en.github.io/MeshCom-Firmware/flash/)** (recommended): flash over USB from the browser, board detection built in, includes Safeboot v3 and the bootloader.
- **ESP32, manual:** the `.bin` for your board over USB, or over WiFi with `tools/webflash.py` (application only, Safeboot unchanged).
- **nRF52** (`wiscore_rak4631`, `heltec_t114`, `t_echo`, `faketec_v4`): `.uf2` (double-tap reset, copy the file to the volume that appears) or the DFU `.zip` with `adafruit-nrfutil` over serial.
- **`<board>.autoupdate`** files are for Auto Update; no manual handling.

## Upstream

- **Offered upstream:** the four fixes of this release as PR [#1399](https://github.com/icssw-org/MeshCom-Firmware/pull/1399) (issues #1395 to #1398), open.
- **Not offered upstream yet:** the Auto Update fix for ESP32 without PSRAM (AU-31).
- **Fork-only by design:** the AppLink serial log, the `dev` Auto Update channel (built only with `MC_AU_DEV_CHANNEL`) and the INSTRUMENT bench diagnostics (not in release images).

## Earlier fork releases

The notes of `v4.41a.12.07` and every older fork release are in [`docs/release-notes-archive.md`](https://github.com/DK5EN/MeshCom-Firmware/blob/fork-dev/docs/release-notes-archive.md).
