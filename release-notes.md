> [!IMPORTANT]
> **This is not the official MeshCom firmware.** The official firmware is developed and released by the ICSSW team at [icssw-org/MeshCom-Firmware](https://github.com/icssw-org/MeshCom-Firmware) — please look there first, and support the project there.

## What this release is

**`v4.40a.12.02` retires the country setting EU (it now runs as EU8 with an 8-symbol preamble), stamps `{CET}` time beacons with the sender's own NTP or GPS time, and stops relays from cutting long frames. Nodes set to EU change their preamble at the first boot: read the first box.** Your configuration survives the update; only the country code EU is replaced by EU8.

### Action needed

> [!WARNING]
> **Country EU becomes EU8: 8 preamble symbols instead of 32** (RF-EU-RETIRE-01).
>
> - A node set to EU (`--setctry 0`) switches to EU8 at the first boot after the update; frequency, bandwidth, spreading factor and coding rate stay.
> - Only the preamble gets shorter, so every frame is about 0.2 s shorter on air at SF11. EU8 nodes and EU nodes already share this channel today.
> - `--setctry 0` is still accepted and stores EU8. Fresh ESP32 settings, unknown country codes and the manual mode use 8 symbols too.
> - EA gets its own profile with 8 symbols as well (RF-EA-PRE-01); before, it fell back to the EU default with 32.

> [!WARNING]
> **UK and UK8 on RAK4631, T114 and T-Echo send coding rate 4/6 like the ESP32 boards** (RF-UK-CR-01). Before, the nRF52 boards sent 4/5. Update every UK nRF52 node of a route together.

> [!WARNING]
> **Coming from before `v4.40a.11.27`: scripts and tools that call the node's web API get clear error codes** (web server B1-B11).
>
> - An unknown path answers `404`, a wrong method `405` with an `Allow` header. Before, both got the start page.
> - A malformed request line or `Content-Length` answers `400`, a stalled request `408`.
> - `/setparam/` without `=`, with a second command in the value (`--`, `&&`, look-alike dashes) or with a value over 200 bytes answers `422`. Numbers at the nine numeric settings must be valid and in range.
> - The web GUI and the phone apps send correct requests and are not affected.

> [!WARNING]
> **Coming from before `v4.40a.11.27`, node behind a port forward, reached by a DynDNS name:** set that name once with `--webhost <name>` (#1323). Without it the web guard answers `403 forbidden` to any host name that is not an IP address, a single-label name or a LAN name, as before.

> [!WARNING]
> **Coming from before `v4.40a.11.25`, RAK4631, T114 and T-Echo:** the LoRa sync word is `0x24B4` since 11.25 (SYNC-NRF-01, upstream #1320). Update all nRF52 nodes of a route that runs only over nRF52 boards together.

> [!WARNING]
> **Coming from before `v4.40a.11.20`, T-Beam: holding the user button for 3 s puts the node into deep sleep** (TBEAM-SLEEP-01). A short press still toggles the display.

> [!WARNING]
> **T-Beam 1W and T-Deck Pro:** run the [web flasher](https://dk5en.github.io/MeshCom-Firmware/flash/) once if you skipped it with `v4.40a.10.20` (1W) or `v4.40a.10.21` (Pro). Details: "Known gaps" below.

**Everyone else:** update as usual (web flasher, `.bin` over USB, `tools/webflash.py`, or Auto Update on the `dev` channel).

### Key facts

- **Base:** the official `v4.40a.11.22` plus upstream `dev` up to #1345 (2026-11-27, `99111908`), unchanged since `v4.40a.11.28`. That includes our combined PR [#1328](https://github.com/icssw-org/MeshCom-Firmware/pull/1328) and [#1329](https://github.com/icssw-org/MeshCom-Firmware/pull/1329), both merged 2026-11-26. Upstream has released none of them yet.
- **Fork-only firmware:** everything under "New in", the fork-only items of earlier fork releases, the library patches (FORMAL-01) and the `dev` Auto Update channel. The two fixes of our open upstream PR #1346 (`--postime` without GPS, deep sleep wake pull-up) are in here first. Not byte-identical to any official release.
- **How to tell builds apart:** `--info` prints `...AU env=<board> tag=v4.40a.12.02` and `FLASH_VERSION 20261202`; `--id` ends in `:v4.40a.12.02`.
- **Configuration:** `FLASH_STRUCT_VERSION` stays at `20260724`, so settings are kept. The stored country EU is mapped to EU8 at boot.
- **Safeboot** stays at capability v3.
- **Auto Update channels:** `prod` reads the latest icssw-org release, `dev` (`--updchan dev`) the Latest release of this fork. Mode always `notify`.
- **Bench status:** the Bluetooth read-back ran on a Heltec V3 with the release image on 2026-12-02, the `{CET}` restamp on four bench nodes with test images on 2026-12-01. The country profile and relay changes are covered by host tests only. "Verification" says what was checked.
- **Assets (69):** 28 ESP32 application `.bin` plus 28 `.autoupdate` files, the three nRF52 boards as `.uf2` and DFU `.zip`, and seven support files.

## New in `v4.40a.12.02`

**Radio: country profiles**

- **EU is retired and runs as EU8** (RF-EU-RETIRE-01).
  - Cause: EU was the only profile with a 32-symbol preamble; it also served as the default row for unknown codes, the manual mode and fresh ESP32 settings.
  - Now: `countryCanonical()` maps EU to EU8 in the country setup and in `--setctry`, and the default preamble is 8 symbols. Country settings are applied at every boot, so existing nodes switch after the update.
- **EA has its own profile with an 8-symbol preamble** (RF-EA-PRE-01) instead of falling to the EU default with 32.
- **UK and UK8 send coding rate 4/6 on nRF52** (RF-UK-CR-01), as the ESP32 boards always did.
  - Cause: the nRF52 table used index 1 (4/5).
  - Background: [`docs/architecture/12-mc5-protokoll.md`](docs/architecture/12-mc5-protokoll.md).

**Clock**

- **A node with NTP or a GPS fix stamps its own time into `{CET}` beacons it sends** (CET-RESTAMP-01, upstream issue #1340).
  - Cause: a relayed `{CET}` beacon carried the time of its first sender, often 20 s to two minutes old by the time it went out again.
  - Now: right before the LoRa transmission the node writes its UTC time, rounded to the second and corrected for the air time, into the copy it sends, and recomputes the checksum. Message id, length and dedup are unchanged; nodes without NTP or a GPS fix send the beacon as received. Log `[CET];restamp;...`.
  - GPS time is corrected by 90 ms of NMEA latency, measured on `DK5EN-92` (T-Beam) against NTP on 2026-12-01.

**Messages and relays**

- **A relay no longer cuts a frame** (WIRE-FIX-01: WIRE-01, WIRE-02, WIRE-05).
  - Cause: the relay copy and the HEY upload were clamped to 253 bytes, so a 254-byte frame lost its end marker; a relay could also cut a payload that grew on the way.
  - Now: a 254-byte frame is relayed whole. A frame that would not fit is skipped with the log reason `toolong`, and a gateway does not queue a server frame that is too long for LoRa.
- **The sender refuses a text that would become too long on the way** (WIRE-FIX-01 wave 2): the frame plus 10 bytes per allowed hop (plus 4 for a DM) must fit. The refusal shows on the console and as a notice in the app or web page that sent the text.
- **The gateway's Bluetooth copy of a server text carries the "app offline" mark only while no phone is connected** (WIRE-05), as for texts from LoRa.

**Bluetooth and the phone app**

- **The phone app reads back the board LED mode, the anemometer calibration and the UV and wind values** (BLE-FB-01).
  - Cause: the app got `BLED` on/off only, no value after `--windcal`, and no UV or wind readings.
  - Now: `BLEDS` in `SN1` (true = steady, false = flash), `WINDC` in `S1`, and `UVI`, `WSPD`, `WGST` in `W`. All new keys are additive. Brief for the app: [`docs/app-handoff-ble-led-wind-20261202.md`](docs/app-handoff-ble-led-wind-20261202.md).
- **The iOS app shows the right callsign in the device list** (BLE-IOS-NAME-01).
  - Cause: iOS caches the name of an earlier connection, and the short advert (the default) carried no MeshCom manufacturer data, so the app showed a stale callsign.
  - Now: the short advert carries `MC-xxxx-CALL` as manufacturer data in the scan response. nRF52 boards still do not send it.
- **Eight board builds outside the common ESP32 settings get the Bluetooth prepare-write limits** (NIMBLE-PREP-VARIANTS-01, upstream #1330): T-Deck Pro, Vision Master E213 and E290, Wireless Paper, and two builds that are not shipped. This closes the gap listed with `v4.40a.11.27`.

**Web GUI**

- **The Settings cards stay open across reloads** (WEB-CARD-01).
  - Cause: a card kept its open state only in the page; every reload of the Settings page closed them all, and a refused or refreshing setting reloads the page.
  - Now: the open cards are kept per browser and reopened after every load.
- **The pin fields on the Pins page have a checkmark button next to the input**, as on the Settings page (WEB-PINS-01). Before, a "set" text button slipped under the field.
- **Larger navigation icons, no wide empty strip on the left** (WEB-NAV-03).
  - Cause: since WEB-NAV-02 the buttons were 75 % of the bar with a colour border, so the icon was 19 px (13.6 px in windows up to 800 px) and 15 px of the bar stayed empty on the left.
  - Now: the button fills the bar up to a 6 px inset, the icon is 24 px (20 px on phones), the narrow bar is used only up to 600 px. The hidden scrollbar of WEB-NAV-01 stays.

**Position and deep sleep** (our open upstream PR #1346)

- **`--postime` applies when GPS is on but has no position** (#1327). Before, the node fell back to 30 minutes.
- **Deep sleep with `--button off` wakes on the button again** (#1341): the wake pin gets its pull-up before the wake source is armed, except on boards with an external pull-up.

## Earlier fork releases

The notes of `v4.40a.11.28` and every older fork release, their bench results and the on-air changes shared with older official releases are in [`docs/release-notes-archive.md`](https://github.com/DK5EN/MeshCom-Firmware/blob/fork-dev/docs/release-notes-archive.md).

## What changes on the air

With default settings, compared with the official `v4.40a.11.22`:

- **Country EU sends an 8-symbol preamble instead of 32** (RF-EU-RETIRE-01): it runs as EU8. Every frame of a former EU node is about 0.2 s shorter at SF11. EA also moves from 32 to 8 symbols (RF-EA-PRE-01).
- **UK and UK8 on nRF52 send coding rate 4/6 instead of 4/5** (RF-UK-CR-01), like the ESP32 boards.
- **`{CET}` beacons from a node with NTP or a GPS fix carry that node's time** (CET-RESTAMP-01). Length and message id are unchanged.
- **A relay forwards a 254-byte frame whole and skips a frame it would have to cut** (WIRE-FIX-01). The sender refuses a text that would not fit after its allowed hops.
- **A gateway marks a relayed frame as "already on the server" only while the server answers** (#1324, upstream #1329): with WiFi up but the Internet down, the flag (byte 5, `0x80`) is no longer set, so a neighbouring gateway uploads the frame instead. Nothing else from `v4.40a.11.27` changes what goes on LoRa.
- **RAK4631, T114 and T-Echo send sync word `0x24B4`** (SYNC-NRF-01, upstream #1320): the second sync symbol now sits where every ESP32 SX1262 board puts it. In TRACK mode the APRS sync word is unchanged.
- **Track frames carry up to 25 bytes of comment** instead of 16, without a `#name` (APRS-TXT-01, #1293).
- **Automatic position beacons go out on time**, at least 60 s apart; manual beacons keep 30 s (POSINFO-LAG-01, #1315).

Since the official `v4.40a.11.14`, unchanged from the previous fork release:

- **Pong ids with the top bit set go out unsigned** (PONG-SIGN-01): `{pong}{3867557991}` instead of `{pong}{-427409305}`. Ids below 2^31 are unchanged.
- **A RAK4631 gateway keeps sending after an Ethernet chip reset** (ETH-06) instead of falling silent until a reboot.
- **TRACK turn beacons west of Greenwich or south of the equator carry W and S again** (upstream #1284). Nodes in the north-east send what they sent before.
- **APRS-IS weather goes over Wi-Fi, not LoRa** (upstream #1269), and only after `--aprswx on`.
- **Relayed ACKs leave after 6 s of waiting instead of 20 s** (ACK-AGE-01). Expect shorter ACK delays at a busy relay. Frame format and length are unchanged. Seen on one gateway in a quiet night only.
- **An RM1 reply on a full TX ring may evict the oldest queued ACK** (RM-LOSTREPLY-01). One ACK is lost for the reply; nothing changes while the ring has room.
- **A higher-priority frame shortens a CSMA wait that is already running** (CSMA-01). Expect a reply to a received frame to go out earlier at a busy node. Benched on a mock server only.
- **nRF52 nodes check the channel with a shorter blind window** (CSMA-03, CSMA-05; CSMA-03 is in upstream #1280): the loop polls every 1 ms while a CAD is pending. Frame format and length are unchanged.
- **A relay clamps a hop counter of 8 to 15 to 7 before it decrements** (IDEE-04): frames of old firmware with such a counter stop circling.
- **nRF52 nodes ping only after `--ping start`** and stop at `--pingmax` (upstream #1280): fewer pings than before on RAK4631, T114 and T-Echo.
- **The neighbour report is automatic** (BL-01): sent only when neither `--mesh` nor `--gateway` is on; the `--nbrreport` setting is gone.
- **Auto Update `dev` channel:** fork builds can follow this fork's releases (`--updchan dev`, also by remote management); official builds know `prod` only.
- **Nothing else new on LoRa by default.** The clock ranking (a node with NTP or GPS ignores `{CET}`), the ping display, the T-Deck and T114 pages and the Pins page are local. Free GPIO control is off until the master switch is turned on at the console or on the Pins page.

## Supported Hardware

### Verification for this release

- **Host suite:** `tools/regression.sh --stage 1,2` PASS on the release tree (2026-12-02): 4,548 Unity test cases in 147 native environments, the golden selftest (48 commands), five board link builds, 2,346 pytest cases (three skipped) plus the Node, nbrlog and tool self-test suites. The country profile fixes, the `{CET}` restamp, WIRE-FIX-01, the scan response, `--postime`, the deep sleep pull-up and the new Bluetooth keys each have tests that fail on the old code.
- **Build:** all 33 shipped environments built locally from the release tree on 2026-12-02 (33 of 33); CI builds them again from the tagged tree, and the 28 `.autoupdate` files are re-inflated byte-exact after download.
- **Bluetooth read-back on the release image, 2026-12-02, `DK5EN-1` (Heltec V3, flashed over USB, identity guard passed):** the Mac connected as the phone app does (`tools/bench/ble_golden.py`).
  - `--board led steady` answered `SN` `BLED:true` and `SN1` `BLEDS:true`; `--board led on` answered `BLEDS:false`; `--board led off` `BLED:false`.
  - `--windcal 3.1` and `--windcal 2.4` answered `S1` with `WINDC` 3.1 and 2.4; `--windcal 500` (out of range) got no answer, as documented for the app.
  - With `--windpin 7` and `--wind on` but no anemometer connected, `--wx` answered `W` with `WSPD:0` and `WGST:0` (154 bytes); without a pin set the keys were absent. All settings were restored afterwards.
- **Idle heap on the T-Beam release image: not run.** `DK5EN-92` was not reachable on the LAN on 2026-12-02.
- **Still pending:** the EU to EU8 switch against an old-firmware EU node, the new Bluetooth keys in the phone app, WIRE-FIX-01 relay parts on the air, the idle heap of the T-Beam release image.

### Built and shipped, not on our bench

- **Heltec V4 GNSS (GPSV4-01):** no Heltec V4 on our bench. Pins, power lines and the I2C move are checked by the build and a failing-before test only.
- **RAK4631 L76K detection:** no L76K module on our bench. The probe and the saved module choice are source-pin tests and builds only.
- **Pins page, pin policy and free GPIO control (GPIO-01 to GPIO-04):** host tests and builds only, no jumper tests; the pages load in the browser on RAK4631 and Heltec V3 (2026-11-19). OMs test the pins in the field after the release (GPIO-07).
- **T-Deck Pro pins and sky plot (GPIO-06, GPIO-08, GPIO-09, GPS screen 3):** no T-Deck Pro on our bench; keyboard, SD card, touch pins and the sky plot are not tried on the device.
- **T114 pages and buttons** (status page, GPS page, 10 ms button polling, deep-sleep screen, bootloader skip): upstream code of DH1FR, merged and built here; no T114 on our bench.
- **INA226 on Heltec V3, Wireless Stick and Wireless Tracker** (INA226-HELTEC-01): build only, no INA226 module on our bench.
- **T-Beam deep-sleep press (TBEAM-SLEEP-01):** benched on the T-Beam v1.2 only; AXP192, T-Beam Supreme and 1W variants are built and host-tested.
- **Spectral scan and `BOARD_COUNTRY` default** (upstream #1268, #1273): built; not run.
- **T-Beam 1W:** none on our bench. A field operator confirmed on 2026-10-19 that a 1W with the QIO bootloader completed an Auto Update. Marker and flash read not tried on a 1W.
- **T-Deck Pro (partition table):** none on our bench. The new partition table is checked by the build only (Safeboot at 0x10000, application at 0xC0000, NVS unchanged at 0x9000).
- **New LED pins** on T-Echo, T114, T-ETH-Elite, Heltec V4 and the S3 DevKitC come from board documentation; no LED was watched blinking.
- **GPS filter:** benched stationary on one board only; T-Beam, T-Beam Supreme, T-Deck and other GPS boards run the same code untested.
- **Web firmware column:** host tests only.
- **All other boards:** E22 family, Heltec V2/V4/Wireless Stick/Tracker, T-Beam Supreme and SX1262/SX1268 variants, T-Deck, T-Deck Plus and Pro, T3-S3, T-Connect Pro, lora32 v2.1, E213, E290 (both images), Wireless Paper, LoRa-APRS boards, T-ETH-Elite (Ethernet), T114 and T-Echo, including network mode and server table.
- `t5_epaper` is not shipped.

## Known gaps, stated plainly

**Could cost you settings or a working node**

- **T-Beam 1W in the field** keeps its DIO bootloader and blocked Auto Update until its owner runs the web flasher once (no erase needed). Do not update it over the air before that: older firmware hands over to Safeboot and the node loses its settings. A 1W already stuck in Safeboot needs the web flasher too.
- **T-Deck Pro not web-flashed since `v4.40a.10.21`** still has the old partition table without a Safeboot slot. Run the web flasher once (no erase needed); the SPIFFS area moves and is formatted once on first boot.
- **A failed image after the flash erase** leaves the node in Safeboot until a web-flasher upload (single app slot).
- **Locked settings are reset at boot without asking.** INSTRUMENT bench builds keep them changeable. `--stor on` is refused, so store-and-forward (#1188) is effectively off.

**From `v4.40a.12.02`**

- **The EU retirement was not run against nodes on older firmware set to EU** on the bench: the frame of an EU8 node with 8 preamble symbols has to be heard by an old EU node. EU and EU8 nodes share the channel in the field today.
- **The phone app does not show the new Bluetooth keys yet** (BLE-FB-01). `BLEDS` is left out in one extreme case: via call sign, web password and time zone all near their maximum length. The `SN` register can exceed the Bluetooth frame in its worst case and then drops `GWS` (BLE-SN-01, older than this release).
- **The `{CET}` restamp on the air** ran on our bench nodes on 2026-12-01 (INSTRUMENT images), not on release images in the field. GPS time uses the 90 ms latency of one T-Beam GPS module.
- **WIRE-FIX-01 relay parts** (254-byte frame relayed whole, `toolong` skip) are covered by host tests only.
- **nRF52 boards** do not send the callsign as manufacturer data (BLE-IOS-NAME-01 is ESP32 only).
- **`--wind on` without `--windpin`** answers "no pin set" on the console but still stores the switch as on, so `S1` reports `WIND:true` while nothing is measured (seen on the bench 2026-12-02, older than this release).

**From `v4.40a.11.27`**

- **The spectrum scan did not complete on our SX1262 boards** (SPECTRUM-TDECKPLUS-01): on the T-Deck Plus and, checked after the release on 2026-11-28, on a Heltec V3 the chip never finishes a scan step, not even with a 10 s limit in a test build. Fixed in `v4.40a.11.28` (see "New in"). The console `--spectrum` still takes the radio without the busy check of the web path (SPECTRUM-CONSOLE-01).
- **Web API:** the `400` and `408` answers are checked in host tests and against the recorded request corpus, not with real broken clients. `--webhost` was not tried through a real port forward.
- **Gateway hold:** a text captured before the first gateway pass after boot, or right after `--gateway on` at runtime, is not held (one loop pass). No real server outage on the bench with the new memory handling.
- **Bluetooth:** eight board builds that link NimBLE without the common ESP32 settings lacked the prepare-write limits of `v4.40a.11.25` (NIMBLE-PREP-VARIANTS-01); fixed in `v4.40a.12.02`. The mobile app cuts texts of 254 bytes or more before sending them (APP-TEXTLEN-01, app issue [#1343](https://github.com/icssw-org/MeshCom-Firmware/issues/1343)); the firmware is not involved.
- **nRF52 gateways** now show server DMs and group texts on their display and phone; the RAK4631 ran all night as a gateway, but the display and phone side of this change were not watched.
- **Web request buffer:** the 2.4 KB the web server keeps for the request head is heap, not measured on a running node.

**From `v4.40a.11.25`**

- **Library patches (FORMAL-01) were not benched one by one.** They ran on the bench nodes the whole day (WiFi, web, BLE advertising, Auto Update download over TLS, Ethernet on the RAK), but no patch has a targeted test on hardware. One of them broke the Auto Update download on 2026-11-23 (AU-28, fixed before this release). Report anything new around BLE, mDNS, the access point, Ethernet or downloads.
- **Sync word:** an nRF52 node with the old value against one with the new value is not measured (one RAK on our bench), and the margin near the sensitivity limit is not testable on our bench table. See "Action needed".
- **Auto Update not measured on** T-Beam Supreme, Wireless Tracker, the E22 boards and Heltec V4. The T-Beam stays tight: the largest free block at the start of a run was between 34.8 KB and 57.3 KB on our board, for a 33.4 KB buffer.
- **A node can miss the frame that makes its own channel check busy** (CAD-RXLOSS-01, open, found during the sync-word test): a node with frames queued runs CAD before sending; if a frame starts during that check, the node does not decode it and gets it only as a relay copy. Seen mostly on a RAK4631 gateway with ACKs from the server queued. Not new in this release.
- **Wave-3 fixes not on our bench:** phone path of the gateway rule (GW-DM-01), the `/` hint (GW-CALL-01), the OTA warning on an old Safeboot (OTA-SAFEBOOT-01), the user-button switch (BTN-OFF-01), Wireless Paper paging (DISP-PAGE-03), APRS frames on air, DHT probe, GPS autosymbol in motion, T-Beam 1W PA. Host tests and builds only.
- **INA226 calibration and the WX table:** host tests only, no sensor on the bench.
- **Upstream #1321 (T114 ping and pong, `MWAKE`):** no T114 on our bench; builds and host gate only. The PR author tested it on a T114.
- **T-Deck tabs (TD-35):** the fix has a host test but was not forced on the bench, because the memory must fall below the floor first. Old messages are still trimmed at the current floor; re-tuning it is open (TD-37).
- **Remote management Queues card:** the three requests of its Read buttons were answered over LoRa; the button click itself was not tried in a browser.

**AppLink (new in `v4.40a.11.22`)**

- **A node can start with AppLink on by accident** if it ever had both `--gpsdebug on` (removed in 2026-04) and `--checkmesh on` (v4.35p, May to June 2026) set, and has a console password. The boot log then says `[APPLINK] on (port 8002)`; `--applink off` ends it. Accepted by the operator; the login still needs the password.
- **No encryption:** like the web GUI, AppLink runs over plain TCP. The password never travels, but the session content does.
- **A session that dies with the RAK's Ethernet chip sends no close:** the app learns it from its own heartbeat timeout.
- **RAK4631:** after `--extudp off`, AppLink stays off until `--applink on` or a reboot, although the saved setting says on.
- **T-Deck Plus** names itself `TDECK+` in the login, not `TDECK_PLUS` (short-name table of the T-Deck builds).
- **Not measured:** heap use of an AppLink session on ESP32, and a frame-by-frame comparison with a Bluetooth capture.

**Not on the bench in this release**

- **Dash commands, unsigned pong id and the 75 % navigation buttons:** host tests and builds only; the button size was measured in Chrome on a saved node page.

**Web login (since `v4.40a.10.30`)**

- **No encryption:** the web GUI still runs over plain HTTP. Someone who can sniff the network can take over an open session cookie, and settings changed after login travel in plain text.
- **Use a long random web password:** a sniffed login challenge can be attacked offline.
- **Any device on the LAN can lock the login for a minute** with five wrong guesses; open sessions stay valid.
- **A login page cached by the browser from older firmware** sends the old plain-text login and gets an error; reload the page.

**New in this release (not benched, or limits found)**

- **APRS-IS weather** (upstream #1269) is host-tested and built, not run on our bench. The passcode is stored on the node in plain form; it is never printed or exported.
- **`--aprswx on/off` carries a temporary fork fix** for the reply to a phone over BLE; it is reverted when upstream fixes it.
- **W/S fixes, not done yet:** setting a negative position from the T-Deck position entry or a config import, and lowercase hemisphere letters from the T-Deck setup.
- **Auto Update downgrade fix** helps from this release on; the downgrade itself was not repeated on a node.
- **Heltec V4 GNSS, RAK4631 L76K, Pins page, T-Deck Pro pins and sky plot, T114 pages, INA226 on Heltec** are built and host-tested only: see "Built and shipped, not on our bench".
- **ACK-AGE-01:** the 14.2 h night on `DK5EN-98` was quiet (1.9 % channel use), so the shorter ACK wait is not proven under load. Four long waits came from one burst of four ACKs queued behind each other.
  - **ACK-CANCEL-01 (open):** a queued relay ACK is not cancelled when a neighbour forwards the same ACK first. Needs a concept; deferred by the operator.
- **Clock sources:** `{CET}` can no longer step a clock that NTP or GPS has set, but a node with neither still follows LoRa beacons that can differ by seconds; part A holds those within about 1.7 s on the bench.
  - **CET-RESTAMP-01 (concept only):** a gateway with NTP would write its own time into the `{CET}` beacon right before transmit, so receivers lose the server and queue delay. That changes what goes on air; no code exists.
- **CSMA-01, CSMA-05 and the relay hop clamp (IDEE-04):** CSMA-01 ran against a mock server (14 of 14), CSMA-05 and the clamp are host tests only; the shorter CSMA wait was not repeated on air.
  - **CSMA-03 threshold:** `CSMA_CAD_MAX_AGE_US` stays at 5 ms; CAD age was measured at 1-2 ms on `DK5EN-90`.
- **RM1 `pins` and `gpio`, RM Queues card (RM-Q-01):** benched over LoRa on 2026-11-24 (see "Verification"); a real pin change with a jumper and the card's button click were not tried.
- **DHT22 (SENS-04):** no DHT22 on our bench; the pin and type handling is host-tested.
- **Safeboot (SB-06-DESC):** benched on one T-Beam. Nodes that never took a web-flasher install keep an older Safeboot without these checks.
- **Clock every second:** measured on Heltec V3 and T-Beam OLEDs. No separate record for the T-Deck, e-paper, T114 and T-Echo displays, which run the same logic.
- **T-Deck:** the sky plot and SKY/TEXT tabs were checked by screenshot; the tap path of the header GPS icon has no separate record.
  - **TD-34 (open, cosmetic):** switching WLAN off or on at the console may not repaint the header icon.
  - **TD-NAV-01 nits:** the hidden GPS button leaves a stub of about 3 px in the tab bar; while the GPS page is active no tab is highlighted; the 8 px click area of the GPS icon overlaps the WLAN icon.
- **TRACK display:** after the 10 s hold the track page stays frozen until the ping time ends (no countdown, no clock); widening the gate would break the 30 s text-message hold (TRACK-PING-01 follow-up).
- **Web contrast:** the light-theme label on green is 5.08:1, below the 7:1 body-text target (operator informed).
- **RAM-WSP-01:** measured at build, not on a running node.

**Open since `v4.40a.11.06`**

- **Less memory on classic ESP32:** T-Beam idle heap 64.0 KB against 68.7 KB on `v4.40a.11.01` (measured 2026-11-06). After 150 web requests the T-Beam holds 53.3 KB (TBEAM-HEAP-01); the `v4.40a.11.08` release image shows the same, so this is no regression since then.
  - About 2.5 KB are new static buffers (hold ring, web settings table, register query); the rest is not itemised. Measured with about 1 KB of the drop possibly caused by the first web request after boot.
  - Check now passed 20 of 20 on a T-Beam. Accepted by the operator.
  - Seen again in the `v4.40a.11.27` soak: about 57 KB after 20 web requests right after boot, against 64.1 KB at idle without web traffic on the release image.
- **Web password:** no prompt for the current one, so an open session can change or clear it. It crosses the network in plain text.
- **Auto Update restart on a split heap with a phone held:** the phone path works, but this run may not have hit a split heap (AU-23).
- **Message hold:** one simulated outage on the bench, no real server failure. A single lost `BEAT` may replay the few held frames (about 1 per 4 h, measured), by decision.
- **MCP23017 pins on the Pins page:** host tests only, no expander on our bench.
- **AU-24 and AU-25 are resolved in `v4.40a.11.25`:** both were the low-memory failure (OTA-LOWHEAP-01) and the T-Beam erase watchdog (AU-29); see "New in".
- **Mailbox echo fix (SNF-ECHO-01):** benched on one Heltec V3 with injected copies, not with a real second gateway and the server, and not on nRF52 (built only). The counters of the node from the field report were not read, so the link to that report rests on timing and code.
  - **Still open:** two mailbox nodes serving the same call can re-open a slot after it expires, about one run per hold time and node. A node that keeps hearing the recipient without an ack can therefore start over.
  - **Accepted:** after the first pause a message gets one frame per pause instead of nine. This differs from the concept but keeps airtime down (about 30 instead of up to 216 frames in 24 hours).
- **UV and wind sensors, charge state over BLE:** see the upstream PRs; not repeated on the bench since `v4.40a.11.06`.
- **Display fixes on E290, Wireless Paper, E213, T-Echo and T114:** no such board on our bench unless listed under "Verification".

**Not benched (host tests or builds only)**

- **Vision Master E290 OTP image:** no E290 on our bench; built only. Its display behaviour, including the new default without periodic full refresh, is the upstream author's test; ghosting after long partial-only runs is not ruled out.
- **Own beacons at priority 2:** host tests only; no field capture yet shows the effect on a busy node. Own beacons now share priority 2 with own group texts.
- **Ping target clean-up at boot:** host tests only; a stored `255.` or group value was not loaded on hardware.
- **Receive-silence logging:** the chip-state fields were read on a quiet channel only; a real deaf phase (OE3XIA-12 type) has not been caught with it yet. The cause of those silences stays open until it is.
- **Remote channel switch:** benched between two nodes; not tried with McApp, which still needs its own command.
- **`--gateway lab`:** host tests and a build check; not run against a lab server on hardware.
- **HEY path cap and relay `pathfull` skip:** host tests only; a 119-character path was not produced on air.

- **Remote-management repeat stop for client commands:** host tests and builds only; not yet run over the air between two nodes.
- **Wireless Tracker memory fix (AU-21):** no tracker on our bench; display-buffer release and re-acquire are host tests and builds only until the first field report. Still open: the ESP32-S3 memory floor for TLS and a Bluetooth pause before the check on S3 boards.
- **Mailbox double delivery (SNF-ACK-01):** host tests and builds only; not run over the air. Classic ESP32 boards have no mailbox and are not affected.
- **WiFi watchdog:** benched on one T-Deck Plus only. The network reset and reboot stages ran in host tests only. After a heavy memory shortage the link can also drop completely; then the older watchdog reconnects after its 180 s grace time (seen on the bench, not shortened).
- **T-Deck memory fixes:** no 24 h soak after the fixes yet; the message tabs were checked by eye (operator, 2026-11-15).
- **Transmit queue in the field:** the 24 h capture on the gateway `DK5EN-98` (2026-10-24/25) found the own-text bug fixed in `v4.40a.10.25`; a 93 h soak of `v4.40a.10.25` on the same gateway (2026-10-25 to 10-29) then showed 0 queue drops and every frame sent well within its expiry time; the expiry times (300/120/90 s) are not re-tuned yet. In a small older sample (27 relayed frames, 2026-10-18) the slowest 10 % waited longer than 300 s and would now be dropped. The relay-side time-beacon gate was not seen on air (host tests only).
- **Call blocklist:** taking over the DM3KS build's stored list was not benched on hardware.
- **Queue work of `v4.40a.10.19`:** host tests (including the golden corpus) and builds only. The locked `--nbrrelay on` rests on one gateway's field data. The age-escalated hold is counted only since boot (`[MC-HWM]`), not per 5-minute window.
- **Auto Update:** the BLE guard runs on classic ESP32 only (a forced NimBLE restart crashed an ESP32-S3) and was tested with a BLE client script, not the McApp phone app. Stale-click and stuck-in-Safeboot handling in the web row is host-tested only.
- **RM1 `upd go`:** the download path is host-tested only. `upd go` installs even with `--autoupdate off`; remote management itself stays off by default and needs the password.
- **RAK4631 static IP:** cable pull and a real UDP error streak not benched; ESP32 Ethernet boards not benched with the new table.
- **LEDs:** deep-sleep LED, remote `chgled` over the air and the phone app view not benched.
- **Net console:** the AP-mode start and the keepalive drop of a half-open peer not benched. In pure AP mode the 5-minute offline recovery drops the console session (will not be fixed).
- **GPS filter:** no drive test. A 30-45 m multipath step held for 15 s can still look like motion and move the position by one cell (at most 9 per day in host tests). Smart beaconing with `--track on` still calls a still node stationary on speed alone.
- **Web flasher:** not tested on Windows, nor with a CP210x bridge for the restart path. The Safeboot v3 hint is covered by unit tests and a script harness only.

**Open defects**

- **Remember-password failure on an E22** (RM-NVS-01): only instrumented; waits for the reporter's `--info` and log.
- **One T-Beam reboot during an Auto Update download** (AU-14, `TASK_WDT` 13 s in, classic ESP32); the retry passed. Open.
- **No marker check in CI:** only the web flasher publish step refuses an image without a marker.
- **Heltec V4 Vext in deep sleep** (HV4-VEXT-01): the pad hold should keep it off; no current measurement yet.

**Accepted behaviour**

- **Ping id repeats after reboots** (DEDUP-LAP-01, won't fix, operator 2026-11-15): the message id grows by 100 per boot, so frequent reboots can repeat an id inside a neighbour's duplicate ring. One bench ping was dropped as a duplicate.
- **A `{CET}` beacon never corrects a clock that NTP or GPS has set:** the clock follows those sources until a reboot.
- **T-Deck under memory pressure:** the oldest messages of an inactive tab disappear from the display, and a 17th conversation closes the least recently used tab.
- **WiFi round trip of 80-100 ms** on ESP32 nodes with Bluetooth on: WiFi modem sleep, not a memory problem (WIFI-PS-01). Switching modem sleep off needs Bluetooth off.
- **T-Beams first booted on V4.21 or later keep TRACK on** if the old default set it. Not migrated: a TRACK the owner wanted cannot be told apart. Use `--track off` / `--gps on`.
- **The message page shows no clock line:** it is frozen by design and redrawn when the page changes (CLK-01).
- **Wireless Tracker:** a message page held on the display returns to the main page after an update check.
- **Slow browser links get truncated pages** (2 s without progress or 15 s total; at 1.2 s reply delay the 94 kB main page is cut at about 73-87 kB). Not checked in Chrome on the bench. On the RAK4631 the send library can still wait without a timeout for a chip acknowledgement; no hang seen.
- **Web message history is empty** after each update check on classic ESP32 (phone rings freed during the BLE pause).
- **Server frames with the own call** are no longer queued for LoRa; the phone copy is lost too when the node does not follow that group.
- **Status line for IT with Hamnet forced** says `in use: hamnet` while the Italian server is reached over the Internet; `[GW];srv` shows the real path.
- **nRF52 uses literal server addresses** (no DNS); the HB address follows a dynamic-DNS name upstream and can go stale.
- **NTP with a GPS fix:** ESP32 asks NTP only without a GPS fix (unchanged).
- **Firmware column after store-and-forward** can show the store node's version until the sender's next own frame.
- **T-Beam Supreme:** its 8 MB PSRAM is not enabled by the build, so Auto Update uses internal RAM only (as before).
- **Safeboot v3 only via web flasher:** nodes updated over the air keep v2 and stay unnamed in Safeboot; harmless.
- **Web flasher offers only this release:** images up to `v4.40a.10.20` carry no marker and cannot be published there.

**Downgrade and migration**

- A configuration exported with network mode 2 or 3 cannot be imported into older firmware; a downgrade with mode 2 stored behaves like Internet (ESP32, nRF52 DHCP) or Hamnet (static nRF52).
- A bad `--via` value stored before the update survives it (re-enter it); a JSON import does not validate `node_via`.

<details>
<summary>Carried over from <code>v4.40a.10.11</code></summary>

- Auto Update on classic ESP32 has a thin heap margin.
- The `prod` channel had nothing to install until the official `v4.40a.10.28`; installing from it is not tried by us yet.
- Auto Update needs the new Safeboot.
- RM sync limiter and duplicate ring not benched on hardware; gateways upload RM1 command messages to the public server.
- BLE queued messages go to the next phone.
- ETH-04 field confirmation pending.
- Relays on older firmware strip the ZWJ in compound emoji.

</details>

**Not in this release:** `t5_epaper`, France and USA servers (no addresses yet).

## Installing

- **[Web flasher](https://dk5en.github.io/MeshCom-Firmware/flash/)** (recommended): flash over USB from the browser, board detection built in, includes Safeboot v3 and the bootloader. For a silent ESP32 board use "Aus dem Flash lesen". Only the latest release is offered.
  - **Required once for T-Beam 1W** (if not web-flashed with `v4.40a.10.20`) and **T-Deck Pro** (if not web-flashed with `v4.40a.10.21`).
- **ESP32, manual:** the `.bin` for your board over USB, or over WiFi with `tools/webflash.py` (application only, Safeboot unchanged).
- **nRF52** (`wiscore_rak4631`, `heltec_t114`, `t_echo`): `.uf2` (double-tap reset, copy the file to the volume that appears) or the DFU `.zip` with `adafruit-nrfutil` over serial.
- **`<board>.autoupdate`** files are for Auto Update; no manual handling.

## Upstream

- **Open upstream:** our PR [#1346](https://github.com/icssw-org/MeshCom-Firmware/pull/1346) (small fixes: APRS, UDP/EXTUDP, net console, TLS date, `--postime`, deep sleep). WIRE-FIX-01 and the callsign in the scan response go with the next PR below.
- **In upstream `dev`, not in an official release yet:** our combined PR [#1328](https://github.com/icssw-org/MeshCom-Firmware/pull/1328) (Auto Update memory work, gateway hold, register query, remote-management node side, `--webhost`, INA226, T-Deck TD-35 and TD-36, small fixes; merged 2026-11-26) and [#1329](https://github.com/icssw-org/MeshCom-Firmware/pull/1329) (server flag only while the server answers, #1324; merged 2026-11-26); our wave-3 PR [#1316](https://github.com/icssw-org/MeshCom-Firmware/pull/1316) (21 issues, merged 2026-11-22), #1320 (nRF52 sync word, merged 2026-11-23), #1321 (T114 display dark on ping and pong, merged 2026-11-25) and #1345 (OE1KBC, `TT` server row, merged 2026-11-27, merged here as `dc9dbc6d`). This release carries all of upstream `dev` as of 2026-11-27.
- **Official `v4.40a.11.22`** (upstream tag on `5db0a4f5`) shares only its name with our `v4.40a.11.22`; the two are different builds.
- **Next upstream PR (planned, built locally, not opened):** library patches, W5100S, NimBLE, mDNS/DHCP/MTU, Safeboot, the DNS resolver, WIRE-FIX-01 and the callsign in the scan response; it follows once #1346 is merged.
- **Not byte-identical:** this release adds the fork-only firmware listed under "New in" to the official `v4.40a.11.22`. The flash stamp in `--info` (`FLASH_VERSION 20261202`, `tag=v4.40a.12.02`) is the distinguishing mark.
- **Open upstream:** our [#1286](https://github.com/icssw-org/MeshCom-Firmware/pull/1286) (navigation buttons WEB-NAV-02 and unsigned pong id PONG-SIGN-01, since 2026-11-21). The Ethernet fix ETH-06, the dash commands CMD-DASH-01 and AppLink have no PR yet. The Auto Update downgrade fix (AU-27) goes with the Auto Update wave. The next waves (remote management and mesh, gateway, Auto Update and Safeboot, channel access) follow; RAM-WSP-01 goes with the next web PR.
- **Fork-only, no PR yet:** the radio profile fixes, the `{CET}` restamp and the Bluetooth read-back for the app (BLE-FB-01) of this release, remote channel switch (`upd chan`), `--gateway lab`, E290 refresh default.
- **Fork-only by design:** the `dev` Auto Update channel (built only with `MC_AU_DEV_CHANNEL`) and the INSTRUMENT bench diagnostics (not in release images).
- Please report bugs that also exist in the official firmware to [icssw-org/MeshCom-Firmware](https://github.com/icssw-org/MeshCom-Firmware) directly.
