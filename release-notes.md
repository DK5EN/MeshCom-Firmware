> [!IMPORTANT]
> **This is not the official MeshCom firmware.** The official firmware is developed and released by the ICSSW team at [icssw-org/MeshCom-Firmware](https://github.com/icssw-org/MeshCom-Firmware) — please use that for normal operation. This fork carries fixes that are on their way upstream.

## What this release is

**`v4.41a.12.19` adds a low-power relay mode for the Heltec V3 and the RAK4631, fresh sensor values in every weather view, and a T-Deck map that keeps its zoom. From this release on, fork firmware expires: 90 days after its build date a node stops sending and receiving on LoRa until it is updated.**

Update as usual: web flasher, `.bin` over USB, `tools/webflash.py`, or Auto Update on the `dev` channel. Your configuration survives the update.

### Action needed

> [!WARNING]
> **Fork firmware now expires 90 days after it was built** (IDEE-08).
>
> - This release was built on 2026-12-18. Without an update the node stops LoRa transmission and reception on 2027-03-18.
> - Fewer than 30 days before that date the display, the web Info page and `--info` show `FW expires in N d - update`, afterwards `FW expired - update`.
> - An expired node can still be updated over WiFi, Bluetooth and USB, and works again after the update.
> - Update every node at least once every 90 days, also nodes at remote sites that nobody looks at.
> - Do not go back to a fork release that has this expiry and is older than 90 days: it stops at once on a node that knows the date.
> - Only this fork's builds use 90 days.

Nobody has to do anything else today.

### Key facts

- **Base:** the official `v4.41a.12.18`, plus the fork-only firmware of earlier releases and the work below, so the images are not byte-identical to the official ones.
- **How to tell builds apart:** `--info` prints `...AU env=<board> tag=v4.41a.12.19` and `FLASH_VERSION 20261219`; `--id` ends in `:v4.41a.12.19`.
- **Date in the name:** built and published on 2026-12-18. The official release of that day already uses the name `v4.41a.12.18`.
- **Configuration:** `FLASH_STRUCT_VERSION` stays at `20260724`, so settings are kept. One new setting: `--lowpower`, off by default.
- **Safeboot** stays at capability v3.
- **Auto Update channels:** `prod` reads the latest icssw-org release, `dev` (`--updchan dev`) the Latest release of this fork. Mode always `notify`.
- **Assets (73):** 29 ESP32 application `.bin` plus 29 `.autoupdate` files, the four nRF52 boards as `.uf2` and DFU `.zip`, and seven support files. Same list as `v4.41a.12.17`.

## New in `v4.41a.12.19`

**Firmware age** (IDEE-08)

- **A node stops LoRa RX and TX 90 days after its build date.** This keeps old development builds off the air.
  - The node trusts only dates from GPS, NTP, or a clock chip that was last set from one of them. Time from LoRa, the phone app or `--setdate` does not count.
  - A node that never gets a trusted date does not expire.
  - The check runs at boot, every hour and at midnight.

**Low-power relay** (PWR-02, #1432, #1433)

- **`--lowpower on` turns a Heltec V3 or RAK4631 into a relay that draws less current.** The setting is saved and takes effect after a reboot; the web setup has a switch with a confirmation.
  - WiFi or Ethernet, display and GPS are off. Bluetooth stays on and is the only way in without a cable. The position goes out once an hour.
  - Heltec V3: 80 MHz CPU clock and light sleep between frames, woken by the radio.
  - RAK4631: the 3.3 V supply of the module slots is cut, but only if no I2C device is found on it.
- **The node says what keeps it awake,** for example `Light sleep held off by radio traffic 32 % (last 15 min, asleep 42 %)`. Shown by `--lowpower`, `--info` and the web Info page.

**Phone app**

- **The app's Info page opens again on nodes without a QNH value** (APP-INFO-QNH-01).
  - Cause: since `v4.41a.12.14` the node left QNH out of its weather data when it was unknown. The app expects the value and crashed, over Bluetooth and App Link. It had to be closed and restarted.
  - Affected: nodes without a pressure sensor, or with one but without a known altitude. The official `v4.41a.12.18` has the same fault.
  - Now: QNH is always sent, 0 for unknown. Other sensor values that are not a valid number are sent as 0 too.
  - Background: [`docs/rca-app-info-qnh-01-20261218.md`](https://github.com/DK5EN/MeshCom-Firmware/blob/v4.41a.12.19/docs/rca-app-info-qnh-01-20261218.md).

**Sensors and weather**

- **Weather views read the sensors when they open** (SENS-07, #1430): web WX page, `--wx`, the T114 weather page and the OLED and E290 weather page. Before, they showed the last periodic reading, which could be minutes old.
- **A failed temperature reading shows `--`** on the displays, the web WX page and `--wx`, instead of the last value (TEMP-DISP-01).
- **`--tempoff in` works on DHT11, DHT22 and the RAK4631's LPS22** (TEMP-OFF-01, upstream #1418).
- **I2C reads are checked** (LIVE-I2C-01, #1421): a missing or failing sensor no longer delivers random values. Covers the sensor drivers, the clock chip, the I2C scan, and keyboard and battery gauge of the T-Deck family (#1428).

**T-Deck**

- **The map keeps its zoom** (TD-38, #1429).
  - Cause: one missing tile overwrote the chosen zoom for good, down to the widest view, and without a GPS fix the map opened at 0°/0°.
  - Now: a missing tile changes the zoom for that one picture only. The map opens around the GPS fix, else the stored position, else the last view. Zoom and view survive a reboot; the first view is about 50 km across.
- **SD card access no longer collides with display and radio** on the shared bus (#1423).

**Radio, web and interfaces**

- **LoRa keeps sending while a web page loads slowly** (TDECK-LAG-01, #1431). Before, a weak WiFi link could hold up transmission for seconds. Received frames are still processed after the page is done.
- **The RAK4631 takes its date from GPS and NTP** also with a clock chip fitted (RTC-06, #1422).
- **The soft-serial reader no longer blocks the main loop** (#1424).
- **JSON replies that do not fit are refused and logged** instead of being sent cut off (#1425).
- **Coordinates with trailing text are refused** in the web setup: `48.1abc` used to be read as 48.1 (#1427).
- **Time texts no longer share one buffer** between web server and main loop (#1426).
- **`[WEB];tx;abort` names the cause** with `;errno;<n>` (#1434).

**Memory**

- **About 2.8 KB more free heap on the T-Beam** (HEAP-TBEAM-01): 63,316 B idle instead of 60,552 B with `v4.41a.12.17`.
  - Web request, APRS-IS upload, App Link lockout and register query take their memory only while they need it, and the beeper melodies take less.
  - Static RAM: T-Beam 1,368 B less, Heltec V3 1,376 B less, RAK4631 912 B less.
  - An App Link lockout after wrong passwords still holds when App Link is switched off and on again.

## What changes on the air

- **Expired nodes fall silent:** no transmission, no relaying, no reception.
- **Nodes with `--lowpower on`** send their position once an hour. Neighbour traffic stays as it was.
- **DHT11, DHT22 and LPS22 nodes** with a temperature offset now send the corrected temperature.
- The frame formats are unchanged.

## Supported hardware

- **Bench-tested for this release:** Heltec V3 (DK5EN-1), RAK4631 (DK5EN-90), T-Beam v1.2 (DK5EN-92), T-Deck Plus (DK5EN-14).
- **Built and shipped, not on our bench for this release:** every other board.

## Verification for this release

- **Host suite:** `tools/regression.sh --stage 1,2` PASS on the release tree (2026-12-18): 5,573 Unity test cases passed in 187 native environments (1 skipped), the golden selftest, the board link builds of Heltec V3, T-Beam, T-Beam-1W, RAK4631, T114 and T-Echo, 2,486 pytest cases (3 skipped).
- **Build:** CI builds all 35 shipped environments from the tagged tree.
- **Bench, 2026-12-17 and 2026-12-18:**
  - Expiry on DK5EN-92 with a build date set to the past: the banner text appears in `--info`, frames are neither sent nor received. The 90 days themselves are covered by host tests and were found in the Heltec V3 and RAK4631 images.
  - Low power on DK5EN-1: relays a group frame while sleeping, asleep 42 % of the first 15 minutes. On DK5EN-90 the slot supply is cut when no device is found.
  - App data on DK5EN-92, a node without a pressure sensor: before the fix QNH was missing, with the release image it arrives as 0 and no other value is missing.
  - App Link on DK5EN-92: login, lock after five wrong passwords, lock still held after App Link off and on, login again after the lock time.
  - Register query over external UDP on DK5EN-92: ten full runs with identical results and steady heap.
  - Clock on DK5EN-90: date from NTP, within 1 s over a night.
  - Slow web client on DK5EN-14: a 28 KB page arrives complete through a 2.5 s stall.
- **Idle heap on the T-Beam (DK5EN-92):** 63,316 B free after 15 minutes on the release image (2026-12-18, no browser open). That is 700 B below the November baseline (64,016 B, tolerance 3,072 B), so the check passes again; `v4.41a.12.17` had 60,552 B.

### Still pending

- **The app's Info page on a phone:** the data it receives was checked, the app itself was not.
- **T-Deck map and SD card:** host tests and builds only.
- **Current draw in low-power mode:** not measured.
- **Temperature offset** with a real DHT or LPS22.
- **APRS-IS upload and beeper sound** after the memory change: host tests only.
- **The expiry banner on a display:** read in `--info` only.

## Known gaps, stated plainly

**Can take a node off the air**

- **An expired node still answers `sendmessage ok` on the web page** and lists the message, although nothing is sent. The banner is the only sign.
- **A node in low-power mode has no WiFi.** Switch it back over Bluetooth or serial.

**Open defects**

- **LoRa service during a slow web page still has gaps:** up to 596 ms on the T-Deck Plus setup page. A transmission inside such a wait has not been seen on the bench yet.
- **The first Auto Update check, about 10 minutes after WiFi comes up, takes about 0.9 KB of heap** that does not come back (T-Beam).
- **The T-Deck Plus web pages are slow** on a weak WiFi signal (6 to 20 s per page at -84 dBm).
- **UV index `/S=` is not sent:** the reflector, the map server and the official firmware do not know the tag.
- **Sounds during an update:** a sound that plays while an update runs still costs 33 KB for 3 s.
- **A console line that arrives during a LoRa transmission** must still be sent again.

**Accepted behaviour**

- **Classic ESP32 boards are close to the Auto Update size limit** (T-Beam, T-Beam SX1262 and SX1268, E22_XML).
- **During a NAT port change the server keeps sending to the old port for about 90 s:** messages from the server to the gateway in that window are lost.
- **Classic ESP32 with a connected phone:** the update uses the forced Bluetooth pause; the web page still asks to disconnect the phone when memory is short.
- **Going back to an official build** removes the fork fixes and the 90-day limit. Auto Update does not offer the official `v4.41a.12.18` to this release; flash it by hand.

**Not on the bench:** the T-Deck (without Plus), the T-Deck Pro, the EoRa-S3-400TB; `--tempswap` with a real outdoor sensor.

Everything else is the official `v4.41a.12.18`: report its issues to [icssw-org/MeshCom-Firmware](https://github.com/icssw-org/MeshCom-Firmware).

## Installing

- **[Web flasher](https://dk5en.github.io/MeshCom-Firmware/flash/)** (recommended): flash over USB from the browser, board detection built in, includes Safeboot v3 and the bootloader.
- **ESP32, manual:** the `.bin` for your board over USB, or over WiFi with `tools/webflash.py` (application only, Safeboot unchanged).
- **nRF52** (`wiscore_rak4631`, `heltec_t114`, `t_echo`, `faketec_v4`): `.uf2` (double-tap reset, copy the file to the volume that appears) or the DFU `.zip` with `adafruit-nrfutil` over serial.
- **`<board>.autoupdate`** files are for Auto Update; no manual handling.

## Upstream

- **In the official `v4.41a.12.18`:** [#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417) with the content of `v4.41a.12.17`, and the temperature fixes #1419 and #1420.
- **Not upstream yet:** the work of this release. Issues #1421 to #1434 describe it; one pull request follows.
- **Fork-only by design:** the `dev` Auto Update channel (built only with `MC_AU_DEV_CHANNEL`), the 90-day limit tied to it, and the INSTRUMENT bench diagnostics (not in release images).

## Earlier fork releases

The notes of `v4.41a.12.17` and every older fork release are in [`docs/release-notes-archive.md`](https://github.com/DK5EN/MeshCom-Firmware/blob/fork-dev/docs/release-notes-archive.md).
