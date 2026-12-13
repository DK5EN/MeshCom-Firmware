> [!IMPORTANT]
> **This is not the official MeshCom firmware.** The official firmware is developed and released by the ICSSW team at [icssw-org/MeshCom-Firmware](https://github.com/icssw-org/MeshCom-Firmware) — please look there first, and support the project there.

## What this release is

**`v4.41a.12.14` lets you choose which values the position beacon carries and in which order, and makes altitude and QNH agree on every sensor and board. Stations without GPS whose altitude was never set must enter it.** Your configuration survives the update.

Update as usual: web flasher, `.bin` over USB, `tools/webflash.py`, or Auto Update on the `dev` channel.

### Action needed

> [!WARNING]
> **Stations without GPS: enter your altitude** (ALT-QNH).
>
> - A stored altitude of 0 now means "not set": older firmware stored 0 when nobody had entered an altitude. The update converts it once.
> - Without an altitude the node sends no `/A=` and reports no QNH (`/Q=`, `/F=`, APRS-IS `b`). Before, it sent QNH equal to the station pressure.
> - Enter the altitude on the Position page, or `--setalt <metres>`. A station really at 0 m enters 0 again; it is kept from then on.
> - With GPS the altitude is taken over automatically once the fix has settled.

Everyone else: update as usual.

### Key facts

- **Base:** the official `v4.41a` (upstream `dev` up to #1404 and #1392), plus the fork-only firmware of `v4.41a.12.13` and the work below, so the images are not byte-identical to the official ones.
- **How to tell builds apart:** `--info` prints `...AU env=<board> tag=v4.41a.12.14` and `FLASH_VERSION 20261214`; `--id` ends in `:v4.41a.12.14`.
- **Configuration:** `FLASH_STRUCT_VERSION` stays at `20260724`, so settings are kept. New settings: the position value list (`--posvalues`, default empty: the frame stays as it was) and the APRS-IS report fields (`--aprswxfields`, default: the report stays byte-identical). Changed meaning: altitude 0 (see Action needed).
- **Safeboot** stays at capability v3.
- **Auto Update channels:** `prod` reads the latest icssw-org release, `dev` (`--updchan dev`) the Latest release of this fork. Mode always `notify`.
- **Assets (73):** 29 ESP32 application `.bin` plus 29 `.autoupdate` files, the four nRF52 boards as `.uf2` and DFU `.zip`, and seven support files. Same list as `v4.41a.12.13`.

## New in `v4.41a.12.14`

**Position frame builder** (POSFRAME-BUILDER, POSFRAME-01)

- **You choose the values of the position beacon and their order**, within the 100-byte frame.
  - Position page, card "Position frame and Sensor Data": tap or drag values into the frame, reorder them, see every value at its longest and the total against 100 bytes. Saving is refused above 100 bytes, with the reason.
  - Console: `--posvalues <list>` sets the list, `--posvalues none` keeps battery, altitude and neighbours only, `--posvalues off` returns to the classic frame. `--info` names values left out.
  - With a list set, battery, altitude and neighbours stay in the beacon even with APRS PARM set. A value that does not fit is left out whole, never the comment or the name.
- **The classic frame is unchanged, apart from `/V=`**, which is no longer sent from any frame (see What changes on the air).
- **The Telemetry card sits below the builder**, and values sent in both are marked "also in telemetry".
- **A preview shows the next beacon** with its size and airtime per send and per hour.
- Background: [`docs/campaign-posframe-builder-20261213.md`](https://github.com/DK5EN/MeshCom-Firmware/blob/v4.41a.12.14/docs/campaign-posframe-builder-20261213.md).

**Altitude and QNH** (ALT-QNH)

- **One altitude for everything:** the settled GPS altitude, else the stored one. It feeds QNH on BMx280, BME680, BMP390 and the RAK LPS22, the `/A=` tag and every page.
  - Cause: each sensor path computed altitude its own way; the WX page derived altitude backwards from a latched base, and QNH was missing until the second page load after a reboot.
  - Now: the GPS altitude is stored when the fix has settled, then on a change above 5 m, at most once per hour. `/F=` is the barometric altitude anchored at that base on all sensors.
- **Right after boot** the WX page says "waiting for the first reading" instead of QFE 0.0 hPa.
- **The altitude field on the Position page** shows the altitude in use; typing a value stores it, -1 clears it.

**Weather**

- **0.0 °C is a reading:** it goes to APRS-IS as `t032` and on LoRa as `/T=0.0` and `/O=0.0`.
  - Cause: 0.0 doubled as "no temperature", so a station at exactly 0.0 °C sent no temperature.
  - Now: each sensor slot has its own "reading present" flag, cleared on a failed read.
- **APRS-IS weather report: you choose the fields** (`--aprswxfields`: wind, gust, main and second temperature, humidity, QNH or station pressure). The default report is byte-identical to before.
- **A refusal says what is missing** (WX call, passcode, Wi-Fi or a value) on `--aprswx on`, the web switch and "Send now". Nodes already on stay on and warn once per boot.
- **`/aprswxpreview`** returns the exact upload line, never the passcode. The WX page shows it live, with the missing item in red.
- **The cards "Telemetry over LoRa" and "Weather to APRS-IS"** moved from Settings to the WX page. The warning "Not sent: set a WX call first" shows only while reports are on.

**Web interface**

- **External Interfaces card** on Settings: the node password and the interfaces it protects (App Link, Net Console, KISS/TCP, LoRa remote management). A set password shows `*****`. The "RM strict security" switch left the web page; the console command stays.
- **APRS symbol picker** on every board, the RAK4631 included:
  - "Most used" shows the 32 symbols that 98 % of the nodes on the MeshCom map use (MeshMap census, 2026-12-13, 2,065 nodes) as images.
  - Every other symbol is listed by name in the tabs Primary, Alternate and Overlay, and a search finds any symbol by name.
  - It costs about 8 KB of flash. The first cut of this release showed all 190 images (28 KB) and left no room for Auto Update on the classic ESP32 boards.
  - Symbol images: [hessu/aprs-symbols](https://github.com/hessu/aprs-symbols), CC BY-SA 2.0. Names: [hessu/aprs-symbol-index](https://github.com/hessu/aprs-symbol-index), CC BY-SA 4.0.
- **Turning Via on asks first**, in red: a via path costs packet loss and makes your own transmissions less reliable.
- **The page's own dialogs replace the browser's pop-ups** for every warning and confirmation. Severe ones (Via, restore configuration, purge stored messages, clear the MCP23017 pins, store node on, WiFi and IP settings) are red, the rest use the normal text colour. They follow the light and dark theme and the font size S/M/L.
- **"Keep display off"** is the new label of the message wake switch: on means an incoming message does not light an off display.
- **The WiFi password confirmation** no longer shows the typed password.
- **Position page:** the latitude, longitude, altitude and symbol rows left the status table (they are in the card); the old locked-row table above the builder is gone.
- **Mailbox page:** the stored messages in a card, then the counters, then the store node settings.

## What changes on the air

- **`/V=` is no longer sent** from any position frame. The map server stores it but uses it nowhere we could find; if you rely on it, please report it.
- **Stations without GPS and without an entered altitude** send no `/A=`, `/Q=` or `/F=` (see Action needed).
- **0.0 °C** is sent as `/T=0.0` or `/O=0.0` instead of being left out.
- **With a value list set** (`--posvalues`), the beacon carries the chosen values in the chosen order. Without one it is the classic frame.
- Everything else is local: web, console and app link.

## Supported hardware

- **Bench-tested for this release:** Heltec V3 (DK5EN-1), RAK4631 (DK5EN-90), T-Beam (DK5EN-92), T-Deck Plus (DK5EN-14).
- **Built and shipped, not on our bench for this release:** every other board.

## Verification for this release

- **Host suite:** `tools/regression.sh --stage 1,2` PASS on the release tree (2026-12-13): 5,311 Unity test cases passed in 177 native environments, the golden selftest, the board link builds of Heltec V3, T-Beam, T-Beam-1W, RAK4631, T114 and T-Echo, 2,480 pytest cases (3 skipped). Every fix has a test that fails on the old code.
- **Build:** CI builds all 35 shipped environments from the tagged tree; RAK4631 flash use 91.7 % of the 95 % limit (local link build), Heltec V3 56.0 %.
- **Bench, 2026-12-13, same firmware apart from the tag string:**
  - DK5EN-1 (Heltec V3) in Chrome: the builder (over budget 116/100 refused, reset, "also in telemetry", no `/V=` in the preview), the symbol picker (94 symbols), the Via warning, the altitude field (493 m, matching `/A=001617`).
  - DK5EN-92 (T-Beam), DK5EN-90 (RAK4631) and DK5EN-14 (T-Deck Plus) in Chrome: Position builder and Telemetry card, altitude from GPS (471, 484 and 483 m), symbol picker and the RAK text fields (the T-Beam showed the picker on that build; the release gives classic ESP32 boards the text fields, checked in the image), "Keep display off", Mailbox order, the WX warning hidden while reports are off.
  - The final symbol picker on all four nodes (DK5EN-1, -14, -92, -90): each serves the 32-symbol image (3,253 B, byte-identical to the source) and the name table.
  - Dialogs on DK5EN-92: dark theme at font M, light at L and dark at S, red and normal; Escape cancels and nothing runs. The real Reboot dialog on all three nodes; the empty via call dialog on DK5EN-14.
- **Idle heap on the T-Beam (DK5EN-92), 2026-12-13:** 60,404 B free at 15 and 20 minutes uptime, no browser open (10 minutes after the flash, not a fresh boot capture). That is 3,612 B below the November baseline (64,016 B, tolerance 3,072 B), so the check fails, in the same range as `v4.41a.12.13` (59,948 to 60,728 B): no new loss in this release (HEAP-TBEAM-01).

### Still pending

- **Beacons from a saved value list on the air:** host tests cover the frame; the bench nodes kept the classic frame.
- **An APRS-IS weather report with chosen fields** (no WX call on the bench).
- **A station with a stored altitude of 0 after the update** (the conversion runs once; host tests cover it).

## Known gaps, stated plainly

**New in this release**

- **The T-Deck Plus web pages are slow** on a weak WiFi signal (6 to 20 s per page at -84 dBm on DK5EN-14). Once, with the console and the browser loading in parallel, a page arrived cut off and the page said "Node did not answer completely"; a reload fixed it.
- **`/V=` removal** could not be checked against production use: the map server logs carry no raw position frames.
- **Classic ESP32 boards are at the Auto Update limit:** the image may grow by 11 KB on the T-Beam SX1262 and SX1268, 18 KB on the E22_XML and 21 KB on the T-Beam before nodes refuse the update. The first release run of this tag refused three of these boards. The next feature on them needs room found elsewhere first.

**From earlier releases, still open**

- **Idle heap on the T-Beam** sits about 4 KB below the November baseline (HEAP-TBEAM-01), the gap that predates `v4.41a.12.13`.
- **UV index `/S=` is not sent:** the reflector, the map server and the official firmware do not know the tag.
- **Sounds during an update:** a sound that plays while an update runs still costs 33 KB for 3 s.
- **Not on the bench:** the T-Deck (without Plus), the T-Deck Pro, the EoRa-S3-400TB; `--tempswap` with a real outdoor sensor.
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

- **Merged upstream, not yet in an official release:** the e-paper OTA fix and the E290 OTP build flags (#1405), the console, Spectrum and App Link fixes (#1399), the EoRa-S3-400TB board (#1394), temperature swap (#1401), the T-Deck update RAM fixes (#1403), the App Link refusals and WiFi TX power (#1404).
- **Not yet offered upstream:** the position frame builder, the altitude and QNH work, the 0.0 °C fix, the APRS-IS field choice, and the web work of this release and of `v4.41a.12.13`.
- **Fork-only by design:** the `dev` Auto Update channel (built only with `MC_AU_DEV_CHANNEL`) and the INSTRUMENT bench diagnostics (not in release images).

## Earlier fork releases

The notes of `v4.41a.12.13` and every older fork release are in [`docs/release-notes-archive.md`](https://github.com/DK5EN/MeshCom-Firmware/blob/fork-dev/docs/release-notes-archive.md).
