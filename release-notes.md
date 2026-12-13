> [!IMPORTANT]
> **This is not the official MeshCom firmware.** The official firmware is developed and released by the ICSSW team at [icssw-org/MeshCom-Firmware](https://github.com/icssw-org/MeshCom-Firmware) — please look there first, and support the project there.

## What this release is

**`v4.41a.12.13` reworks the web interface: one place per setting, and a new "Position frame" card that shows what the beacon carries. A sensor reading that is not a number no longer suppresses the position beacon, and the barometer reports QNH again on a weak GPS fix.** Stations with an INA226 that send its values must check one switch. Your configuration survives the update.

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

- **Base:** the official `v4.41a` (upstream `dev` up to #1404 and #1392), plus the fork-only firmware of `v4.41a.12.12` and the work below, so the images are not byte-identical to the official ones.
- **How to tell builds apart:** `--info` prints `...AU env=<board> tag=v4.41a.12.13` and `FLASH_VERSION 20261213`; `--id` ends in `:v4.41a.12.13`.
- **Configuration:** `FLASH_STRUCT_VERSION` stays at `20260724`, so settings are kept. New settings: position precision (`--posprec`, default exact), "only own DMs" (`--nopmother`, default off), "keep battery, altitude, neighbours with telemetry" (`--posparmkeep`, default off) and "send UV index" (`--uvtag`, default off). Changed default: INA226 transmit (above).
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

**Position frame** (POS-CFG-01)

- **A sensor reading that is not a number (NaN) drops only its own tag** (POS-NAN-01).
  - Cause: `/T=` and `/O=` were checked with `!= 0`, which is true for NaN, and a NaN made the whole frame builder return an empty beacon. Other tags were dropped silently.
  - Now: every sensor tag with a NaN is left out; the rest of the beacon goes out. Seen on DK5EN-92 (T-Beam) with an injected NaN temperature: the beacon stayed 69 bytes, without `/T=`.
- **No tag is cut in the middle of its value.** Tags that do not fit the frame are left out whole.
- **Keep battery, altitude and neighbours with telemetry** (`--posparmkeep on`, POS-PARM-01). With APRS PARM set the beacon used to drop `/B=`, `/A=` and `/N`; the switch keeps them. Default off: beacons are unchanged.
- **New card "Position frame" on the Position page.**
  - Fixed parts (position, symbol, battery, altitude, neighbours, groups) are shown with their value and size; name, comment and symbol moved here from the Settings page.
  - The beacon interval can be set from the web; values below 300 s are stored as 300 s.
  - A preview of the next beacon with its size and the airtime per send and per hour.
- **The APRS-IS weather report carries wind speed and gusts** when a wind sensor is on (`_.../SSSgGGG`, mph, averaged over the report interval).
- **UV index tag `/S=`:** this firmware reads it from other nodes (0 to 20, else ignored). Sending it (`--uvtag on`) stays off until the reflector and the map server know the tag.
- **Settings raised to their limit at boot** are logged one per line: `[CFG];clamp;<key>;<old>;<new>`.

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

**OTA updater and build fixes**

- **E-paper boards reach the OTA updater again** (OTA-EPD-01, field report Wireless Paper).
  - Cause: "Reboot into OTA updater" drew the OTA screen first (e-paper: several seconds), waited 2 s, and only then switched to the updater. The 5 s watchdog restarted the node before the switch, so it came back in the normal firmware. Auto Update used the same path.
  - Now: the switch comes first, the screen after it, and nothing blocks. Merged upstream as PR [#1405](https://github.com/icssw-org/MeshCom-Firmware/pull/1405) (2026-12-12).
- **Vision Master E290 (OTP panel) image is 160 KB smaller** and fits an Auto Update stage again: four build flags of the base E290 were missing.
- **T114 and other TFT boards put the display to sleep when it is off** (upstream #1392, Christian Ammer).

**Spectrum Scan**

- **Opening the page starts a scan series.** A click stops it, another click starts it again.

## What changes on the air

- **INA226 stations** that never set the switch send weather tags instead of INA226 values (see Action needed).
- **T-Beam (AXP2101) without a battery** no longer sends `/B=100`.
- **Position precision** changes the beacon only when someone sets it; the default is exact.
- **A NaN sensor reading** no longer suppresses the beacon; only its tag is missing.
- **With default settings the position frame is otherwise unchanged:** `--posparmkeep` and `--uvtag` are off.
- **APRS-IS weather reports** of stations with a wind sensor carry wind and gusts (internet side only).
- Everything else is local: web, console and app link.

## Supported hardware

- **Bench-tested for this release:** Heltec V3 (DK5EN-98, DK5EN-1), RAK4631 (DK5EN-90), T-Beam (DK5EN-92).
- **Built and shipped, not on our bench for this release:** every other board.

## Verification for this release

- **Host suite:** `tools/regression.sh --stage 1,2` PASS on the release tree (2026-12-12): 5,170 Unity test cases passed in 175 native environments, the golden selftest, the board link builds of Heltec V3, T-Beam, RAK4631, T114 and T-Echo, 2,460 pytest cases (3 skipped). Every fix has a test that fails on the old code.
- **Build:** CI builds all 35 shipped environments from the tagged tree; RAK4631 flash use 88.4 % (limit 90 %), Heltec V3 54.9 %.
- **Bench, 2026-12-12, same firmware apart from the tag string:**
  - Chrome on DK5EN-98 and DK5EN-1 (Heltec V3): Settings, Info, WX, Position, GPIO, Mailbox and Messages at 380 to 1280 px and in the dark theme.
  - DK5EN-1 with BME280 and a weak GPS fix: QNH and altitude as above.
  - DK5EN-90 (RAK4631 over Ethernet): Settings labels and cards.
  - DK5EN-92 (T-Beam, analog pin GPIO 36): the analog input card and its value table.
  - DK5EN-92 on USB without a battery: Info "USB (no battery)", position frame without `/B=` (was `/B=100`).
  - DK5EN-92 (T-Beam): injected NaN temperature, beacon kept without `/T=`; card "Position frame" in Chrome at desktop width (dark) and 390 px (light); web interval 120 s stored as 300 s.
- **Idle heap on the T-Beam (DK5EN-92), fresh boot, 2026-12-12:** 60,828 B free during the first 10 minutes, the same as before the position frame work (60,696 B). After the first Auto Update check at about 10 minutes it reads 52,984 B, 11 KB below the November baseline (64,016 B, tolerance 3 KB), so the check fails. The Auto Update check is not new in this release; a comparison run of the build before the position frame work was still running when this release was tagged (see Known gaps). Re-measured after the release with the published image, freshly flashed, 30 minutes: 60,728 B and 60,704 B, then 59,948 B after the Auto Update check until the end. The drop to 52,984 B did not recur; the check still fails by 4,068 B, the gap that predates this release.

### Still pending

- **The OTA button on hardware:** the refusal path needs a board with a DIO bootloader; host and browser tests cover it.
- **APRS-IS weather reports** sent from the new card (no WX call set on the bench), and wind in them (no wind sensor on the bench).
- **`--posparmkeep on` with APRS PARM set**, and the clamp log line at boot, on hardware; host tests cover both.

## Known gaps, stated plainly

**New in this release**

- **The analog intervals** have no command of their own; they are packed into the filter alpha (`SSMM.aaa`), and the card explains the format.
- **"Send weather report now"** shows no result on the page; the serial console says whether it was sent.
- **Other boards' web pages** were not looked at; the checks ran on Heltec V3, RAK4631 and T-Beam.
- **Idle heap on the T-Beam drops by about 8 KB after the first Auto Update check** (HEAP-TBEAM-01).
  - Before the check it is 3.2 KB below the November baseline, after it 11 KB.
  - Whether the earlier release behaves the same is being measured; the result goes into the release journal.
- **UV index `/S=` is not sent yet:** the reflector, the map server and the official firmware do not know the tag. The switch stays off until they do.
- **Telemetry PARM still removes battery, altitude and neighbours** unless `--posparmkeep on` is set.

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

- **Merged upstream after this release was tagged:** the e-paper OTA fix and the E290 OTP build flags as PR [#1405](https://github.com/icssw-org/MeshCom-Firmware/pull/1405) (2026-12-12, in `dev`, not yet in an official release).
- **Not yet offered upstream:** the web rework, the telemetry setter, the OTA button, the barometer fix, the band check, position precision, only own DMs and the KISS authentication guard of this release.
- **Merged upstream, not yet in an official release:** the console, Spectrum and App Link fixes of `v4.41a.12.10` (#1399), the EoRa-S3-400TB board (#1394), temperature swap (#1401), the T-Deck update RAM fixes (#1403), the App Link refusals and WiFi TX power (#1404).
- **Fork-only by design:** the `dev` Auto Update channel (built only with `MC_AU_DEV_CHANNEL`) and the INSTRUMENT bench diagnostics (not in release images).

## Earlier fork releases

The notes of `v4.41a.12.12` and every older fork release are in [`docs/release-notes-archive.md`](https://github.com/DK5EN/MeshCom-Firmware/blob/fork-dev/docs/release-notes-archive.md).
