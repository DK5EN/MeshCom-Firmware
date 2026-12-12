> [!IMPORTANT]
> **This is not the official MeshCom firmware.** The official firmware is developed and released by the ICSSW team at [icssw-org/MeshCom-Firmware](https://github.com/icssw-org/MeshCom-Firmware) — please look there first, and support the project there.

## What this release is

**`v4.41a.12.13` reworks the web interface: one place per setting, the settings next to the values they change, and a barometer that reports QNH again on a weak GPS fix.** Stations with an INA226 that send its values must check one switch. Your configuration survives the update.

Update as usual: web flasher, `.bin` over USB, `tools/webflash.py`, or Auto Update on the `dev` channel.

### Action needed

> [!WARNING]
> **INA226 stations: "INA226 transmit" is now off by default** (operator decision 2026-12-12).
>
> - A station that never set `--ina226 tx` now sends the weather tags instead of `/U /I /V=5` in the position frame.
> - To keep sending the INA226 values: `--ina226 tx on`, or the switch "INA226 transmit" under Settings, Sensors.
> - A station that set the switch before keeps its setting.

Everyone else: update as usual.

### Key facts

- **Base:** the official `v4.41a` (upstream `dev` up to #1399 and #1394), plus the fork-only firmware of `v4.41a.12.12` and the work below, so the images are not byte-identical to the official ones.
- **How to tell builds apart:** `--info` prints `...AU env=<board> tag=v4.41a.12.13` and `FLASH_VERSION 20261213`; `--id` ends in `:v4.41a.12.13`.
- **Configuration:** `FLASH_STRUCT_VERSION` stays at `20260724`, so settings are kept. New settings: position precision (`--posprec`, default exact) and "only own DMs" (`--nopmother`, default off). Changed default: INA226 transmit (above).
- **Safeboot** stays at capability v3.
- **Auto Update channels:** `prod` reads the latest icssw-org release, `dev` (`--updchan dev`) the Latest release of this fork. Mode always `notify`.
- **Assets (73):** 29 ESP32 application `.bin` plus 29 `.autoupdate` files, the four nRF52 boards as `.uf2` and DFU `.zip`, and seven support files. Same list as `v4.41a.12.12`.

## New in `v4.41a.12.13`

**Web interface: one place per setting** (WEB-UI-02)

- **The Settings page has 18 cards in one order**, Station first and open; every setting appears once.
  - GPIO numbers and the charge LED are on the GPIO page, the analog input card too. The MCP23017 page is part of the GPIO page.
  - Position settings are on the Position page, the group settings on the Messages page, temperature swap and offsets on the WX page.
  - The WX and Position pages no longer reload while you type in one of their fields.
- **The Info page mirrors the Settings order** and shows what goes out now: the position frame with its size, and the next telemetry frame.
- **Clearer labels:** "LoRa TX power", "Gateway (HamNet/Internet gateway)", "Max batt. voltage", "Enable remote management", "Enable external UDP". The temperature card names each sensor and asks which one is sent as indoor (`/T=`) and which as outdoor (`/O=`); the offsets stay with the sensor.
- **Less repetition:** the Position page drops the GPS and Track rows and the "(now x)" labels; the MTU drops the MSS readout; the WX page shows a value only when a sensor that delivers it is on; lat/lon show 4 decimals.
- **New cards:**
  - APRS-IS weather on Settings (ESP32): on/off, interval 5 to 1440 min, WX call, server, port, a write-only passcode that shows only "set" or "not set", and "Send weather report now".
  - Analog input on the GPIO page: attenuation, filter alpha and filter on/off can now be set from the web, plus a value table. Boards without an analog pin say so.
- **Look:** visible keyboard focus, a disabled look, collapsed cards not reachable by Tab, no orange or brown colours. Switches keep their colours while focused; open cards no longer cut the focus ring.

**Telemetry** (TELE-WEB-01, TELE-WEB-02)

- **APRS PARM, UNIT, VALUES and the interval can be set on the Settings page.** Drag or tap values into five channels; one save stores all of it or nothing.

**Reboot into OTA updater** (OTA-BTN-01, field report P-0434)

- **The button now follows the node into the OTA updater.**
  - Cause: the page reloaded after a fixed 10 s, so a refusal and a successful restart looked the same.
  - Now: a refusal shows its reason at once (bootloader in DIO mode, no updater partition, updater image not valid). After a restart the page waits for the updater and opens it, or says that the normal firmware came back or that nothing answered within 60 s.
  - Serial log: two new lines `[ERR];safeboot;nopart` and `[ERR];safeboot;bootset`.

**Barometer**

- **QNH is no longer equal to QFE on a weak GPS fix.**
  - Cause: the barometer waited for the GPS altitude filter, which is fed only with more than 5 satellites and HDOP below 6. With 3 or 4 satellites it waited for ever, so QNH equalled QFE and "Altitude asl" read 0 m.
  - Now: it waits only while the filter is running and not yet settled. Seen on DK5EN-1 (Heltec V3, BME280, 4 satellites, no fix): QFE 964.1 hPa, QNH 1015.7 hPa, 453 m.
  - The altitude is also right in the first cycle after the reference is set, not one minute later.

**Battery**

- **A T-Beam without a battery no longer reports 5.2 V and 100 %** (DK5EN-92, AXP2101).
  - Cause: without a cell the power chip's USB voltage went out as battery voltage with 100 %: `/B=100` in the beacon, 5.2 V and 100 % to the app, "5.205V (100%)" on the web.
  - Now: like every other board without a cell, no `/B=` tag, "USB (no battery)" on the web and display. A cell plugged in later is reported again.

**Radio, position and privacy**

- **`--txfreq 869.525` at 250 kHz is accepted again** (also 869.5875 at 125 kHz).
  - Cause: a float was compared with double band edges, and the same check at boot reset such a value to the default.
  - Now: one band check with a 40 Hz tolerance at `--txfreq`, `--specstart`, `--specend` and at boot.
- **Position precision** (`--posprec exact|0.01|0.1|1|10`, minutes): rounds the own position in the beacon, the track and the APRS-IS weather report. Default exact: beacons in the field are unchanged.
- **Only own DMs** (`--nopmother on`): direct messages that are neither to nor from this node stay off external UDP and KISS. Relay and upload are unchanged.
- **KISS authentication** can only be switched on with a node password set; clearing the password switches it off.

**Spectrum Scan**

- **Opening the page starts a scan series.** A click stops it, another click starts it again.

## What changes on the air

- **INA226 stations** that never set the switch send weather tags instead of INA226 values (see Action needed).
- **T-Beam (AXP2101) without a battery** no longer sends `/B=100`.
- **Position precision** changes the beacon only when someone sets it; the default is exact.
- Everything else is local: web, console and app link.

## Supported hardware

- **Bench-tested for this release:** Heltec V3 (DK5EN-98, DK5EN-1), RAK4631 (DK5EN-90), T-Beam (DK5EN-92).
- **Built and shipped, not on our bench for this release:** every other board.

## Verification for this release

- **Host suite:** `tools/regression.sh --stage 1,2` PASS on the release tree (2026-12-12): 5,126 Unity test cases passed in 174 native environments, the golden selftest, the board link builds of Heltec V3, T-Beam, RAK4631, T114 and T-Echo, 2,441 pytest cases (3 skipped). Every fix has a test that fails on the old code.
- **Build:** CI builds all 35 shipped environments from the tagged tree; RAK4631 flash use 87.8 % (limit 90 %), Heltec V3 54.7 %.
- **Bench, 2026-12-12, same firmware apart from the tag string:**
  - Chrome on DK5EN-98 and DK5EN-1 (Heltec V3): Settings, Info, WX, Position, GPIO, Mailbox and Messages at 380 to 1280 px and in the dark theme.
  - DK5EN-1 with BME280 and a weak GPS fix: QNH and altitude as above.
  - DK5EN-90 (RAK4631 over Ethernet): Settings labels and cards.
  - DK5EN-92 (T-Beam, analog pin GPIO 36): the analog input card and its value table.
  - DK5EN-92 on USB without a battery: Info "USB (no battery)", position frame without `/B=` (was `/B=100`).
- **Idle heap on the T-Beam (DK5EN-92):** 60,696 B free at idle after a fresh boot (2026-12-12), 844 B more than the previous release `v4.41a.12.12` on the same board (59,852 B). Both sit 3.3 to 4.2 KB below the November baseline (64,016 B, v4.40a, tolerance 3 KB), so the check fails. The gap opened between 2026-11-06 and 2026-12-12 and is not caused by this release; the cause is still open (see Known gaps).

### Still pending

- **The OTA button on hardware:** the refusal path needs a board with a DIO bootloader; host and browser tests cover it.
- **APRS-IS weather reports** sent from the new card (no WX call set on the bench).

## Known gaps, stated plainly

**New in this release**

- **The analog intervals** have no command of their own; they are packed into the filter alpha (`SSMM.aaa`), and the card explains the format.
- **"Send weather report now"** shows no result on the page; the serial console says whether it was sent.
- **Other boards' web pages** were not looked at; the checks ran on Heltec V3, RAK4631 and T-Beam.
- **Idle heap on the T-Beam is 3.3 KB below the November baseline.**
  - The previous release shows the same gap; this release has 844 B more free.
  - The cause sits in a release between 2026-11-06 and 2026-12-12 and is not found yet.
- **Telemetry PARM removes battery, altitude and neighbour count from the position frame**, and a sensor reading that is not a number (NaN) suppresses the whole position beacon. Both are older and planned for a later release.

**From earlier releases, still open**

- **Sounds during an update:** a sound that plays while an update runs still costs 33 KB for 3 s.
- **Not on the bench:** the T-Deck (without Plus), the T-Deck Pro, the EoRa-S3-400TB; `--tempswap` with a real outdoor sensor.
- **The app has no `--tempswap` switch yet**; use the console or the web.
- **Classic ESP32 with a connected phone:** the update uses the forced Bluetooth pause; the web page still asks to disconnect the phone when memory is short.
- **Going back to an official build** removes the fork fixes. Auto Update does not offer the official `v4.41a` to this release; flash it by hand.
- **A console line that arrives during a LoRa transmission** must still be sent again.
- Everything else is the official `v4.41a`: report its issues to [icssw-org/MeshCom-Firmware](https://github.com/icssw-org/MeshCom-Firmware).

## Installing

- **[Web flasher](https://dk5en.github.io/MeshCom-Firmware/flash/)** (recommended): flash over USB from the browser, board detection built in, includes Safeboot v3 and the bootloader.
- **ESP32, manual:** the `.bin` for your board over USB, or over WiFi with `tools/webflash.py` (application only, Safeboot unchanged).
- **nRF52** (`wiscore_rak4631`, `heltec_t114`, `t_echo`, `faketec_v4`): `.uf2` (double-tap reset, copy the file to the volume that appears) or the DFU `.zip` with `adafruit-nrfutil` over serial.
- **`<board>.autoupdate`** files are for Auto Update; no manual handling.

## Upstream

- **Offered upstream, open:** the fixes of `v4.41a.12.12` with the AppLink serial log as PR [#1404](https://github.com/icssw-org/MeshCom-Firmware/pull/1404); the T-Deck update fixes as PR [#1403](https://github.com/icssw-org/MeshCom-Firmware/pull/1403); `--tempswap` and the web setup fixes as PR [#1401](https://github.com/icssw-org/MeshCom-Firmware/pull/1401).
- **Not yet offered upstream:** the web rework, the telemetry setter, the OTA button, the barometer fix, the band check, position precision, only own DMs and the KISS authentication guard of this release.
- **Merged upstream, not yet in an official release:** the console, Spectrum and App Link fixes of `v4.41a.12.10` (#1399) and the EoRa-S3-400TB board (#1394).
- **Fork-only by design:** the `dev` Auto Update channel (built only with `MC_AU_DEV_CHANNEL`) and the INSTRUMENT bench diagnostics (not in release images).

## Earlier fork releases

The notes of `v4.41a.12.12` and every older fork release are in [`docs/release-notes-archive.md`](https://github.com/DK5EN/MeshCom-Firmware/blob/fork-dev/docs/release-notes-archive.md).
