> [!IMPORTANT]
> **This is not the official MeshCom firmware.** The official firmware is developed and released by the ICSSW team at [icssw-org/MeshCom-Firmware](https://github.com/icssw-org/MeshCom-Firmware) — please look there first, and support the project there.

## What this release is

**`v4.40a.12.05` brings a beeper with alarm for every board, delivery status for EXTUDP clients, a rate limit for KISS clients, a relay hold that grows with the node's own receiver noise and a weather page on the E290, and closes 19 input and clock hazards found in a source review. Phone apps over Bluetooth, KISS clients and EXTUDP clients should read the boxes below.** Your configuration survives the update.

### Action needed

> [!WARNING]
> **Bluetooth: a phone or script must send the hello before any command** (LIVE-HAZ-01).
>
> - Frames that arrive before the app's hello are dropped; the node logs `[BLE] Frame dropped: no authenticated hello yet` once per connection.
> - The MeshCom app sends the hello first and is not affected. A script that writes commands straight after connecting must send the hello first.

> [!WARNING]
> **KISS clients: injected frames are rate-limited and can be refused** (KISS-RATE-01).
>
> - At most one message or position frame per 10 s and 15 s of own airtime per 5 minutes; refused while an own user message waits or 5 or more frames are queued. Client retries are capped at 3 per 10 minutes. KISS ACKs are exempt.
> - A refused frame gets a new result code on KISS port 15 (busy, budget, retry cap) with an optional retry-after in seconds. `--kiss` shows the counters.

> [!WARNING]
> **EXTUDP clients: new delivery states and a message id answer** (EXTUDP-STATUS-01).
>
> - Every own message reports the five states known from Bluetooth: 0 node heard, 1 gateway or server, 2 destination, 3 given up, 4 held. Before, only some states reached EXTUDP.
> - On a `msg` datagram the node answers once with `{"type":"msgid","msg_id":"..."}`; an optional client `ref` and `dst` are echoed. Clients should ignore types they do not know.

> [!WARNING]
> **Console: some values that were accepted before are now refused** (LIVE-HAZ-01).
>
> - Every number read from the console, the serial line and APRS payloads is checked for count and range. A malformed value answers with an error and changes nothing.
> - `--utcoff` takes -12 to +14 only; `--btcode` needs six digits; `--maxv` takes 0 to 20; `--touch tap` and `down` need coordinates.

> [!WARNING]
> **Coming from before `v4.40a.12.03`: the web guard is gone: set a web password if anything you do not trust can reach the node's web page** (WEB-GUARD-OFF-01).
>
> - The node no longer checks the host name, the origin of a request or the `X-MC` header. DynDNS names, reverse proxies and scripts work without extra settings.
> - Without a web password (`--webpwd`), any device in the LAN or behind a port forward, and any web page open in a browser there, can change settings and start an update.
> - With a web password set, the login protects the pages as before.
> - `--webhost` and the "Public web host" field are removed; a stored name is ignored.

> [!WARNING]
> **Coming from before `v4.40a.12.03`, T-Beam 1W: deep sleep on a flat 2S battery, power amplifier drive capped by the supply** (TBEAM1W-UVLO-01, TBEAM1W-PWR-02).
>
> - After 60 s below 6.9 V on battery the node goes into deep sleep and checks the battery every 10 minutes. It boots again at 7.2 V or on a button press. On USB it never sleeps. Switch it off with `--lowbattsleep off`.
> - The TX power setting is capped at 16 on USB, 18 on a battery below 7.2 V and 19 at 7.2 V and above, the points where the amplifier is still efficient. Your stored setting is kept; `--info` and the web info page show the effective setting and the estimated output.
> - Fan and GPS are switched off in every deep sleep of the 1W.

> [!WARNING]
> **Coming from before `v4.40a.12.02`: country EU becomes EU8: 8 preamble symbols instead of 32** (RF-EU-RETIRE-01).
>
> - A node set to EU (`--setctry 0`) switches to EU8 at the first boot after the update; frequency, bandwidth, spreading factor and coding rate stay.
> - Only the preamble gets shorter, so every frame is about 0.2 s shorter on air at SF11. EU8 nodes and EU nodes already share this channel today.
> - `--setctry 0` is still accepted and stores EU8. Fresh ESP32 settings, unknown country codes and the manual mode use 8 symbols too.
> - EA gets its own profile with 8 symbols as well (RF-EA-PRE-01); before, it fell back to the EU default with 32.

> [!WARNING]
> **Coming from before `v4.40a.12.02`: UK and UK8 on RAK4631, T114 and T-Echo send coding rate 4/6 like the ESP32 boards** (RF-UK-CR-01). Before, the nRF52 boards sent 4/5. Update every UK nRF52 node of a route together.

> [!WARNING]
> **Coming from before `v4.40a.11.27`: scripts and tools that call the node's web API get clear error codes** (web server B1-B11).
>
> - An unknown path answers `404`, a wrong method `405` with an `Allow` header. Before, both got the start page.
> - A malformed request line or `Content-Length` answers `400`, a stalled request `408`.
> - `/setparam/` without `=`, with a second command in the value (`--`, `&&`, look-alike dashes) or with a value over 200 bytes answers `422`. Numbers at the nine numeric settings must be valid and in range.
> - The web GUI and the phone apps send correct requests and are not affected.

> [!WARNING]
> **Coming from before `v4.40a.11.25`, RAK4631, T114 and T-Echo:** the LoRa sync word is `0x24B4` since 11.25 (SYNC-NRF-01, upstream #1320). Update all nRF52 nodes of a route that runs only over nRF52 boards together.

> [!WARNING]
> **Coming from before `v4.40a.11.20`, T-Beam: holding the user button for 3 s puts the node into deep sleep** (TBEAM-SLEEP-01). A short press still toggles the display.

> [!WARNING]
> **T-Beam 1W and T-Deck Pro:** run the [web flasher](https://dk5en.github.io/MeshCom-Firmware/flash/) once if you skipped it with `v4.40a.10.20` (1W) or `v4.40a.10.21` (Pro). Details: "Known gaps" below.

**Everyone else:** update as usual (web flasher, `.bin` over USB, `tools/webflash.py`, or Auto Update on the `dev` channel).

### Key facts

- **Base:** the official `v4.40a.11.22` plus upstream `dev` up to #1355 (2026-12-05, `ea60d082`). That includes our PRs [#1328](https://github.com/icssw-org/MeshCom-Firmware/pull/1328), [#1329](https://github.com/icssw-org/MeshCom-Firmware/pull/1329), [#1346](https://github.com/icssw-org/MeshCom-Firmware/pull/1346), [#1349](https://github.com/icssw-org/MeshCom-Firmware/pull/1349) and [#1355](https://github.com/icssw-org/MeshCom-Firmware/pull/1355), DH1FR's T114 work (#1322, #1347, #1350, #1352) and OE1KBC's #1354. Upstream has released none of them yet.
- **Fork-only firmware:** the new features and fixes of this release (issues #1372 to #1378 and #1380 to #1385, all planned for one upstream PR), AppLink, the fork-only items of earlier fork releases and the `dev` Auto Update channel. Not byte-identical to any official release.
- **How to tell builds apart:** `--info` prints `...AU env=<board> tag=v4.40a.12.05` and `FLASH_VERSION 20261205`; `--id` ends in `:v4.40a.12.05`.
- **Configuration:** `FLASH_STRUCT_VERSION` stays at `20260724`, so settings are kept. New settings, all with today's behaviour as default: `--beep` on every board (off), `--ina226 tx` (on), `--relaynoise` (on, changes relay timing, see "What changes on the air").
- **Safeboot** stays at capability v3.
- **Auto Update channels:** `prod` reads the latest icssw-org release, `dev` (`--updchan dev`) the Latest release of this fork. Mode always `notify`.
- **Bench status:** the EXTUDP states, the `--beep` commands, the KISS limit, the relay hold, AppLink and the LIVE-HAZ-01 fixes ran on our bench nodes (Heltec V3, T-Deck Plus, RAK4631, T-Beam) on 2026-12-05 with pre-release builds. The E290 page and the beeper sound did not. "Verification" says what was checked.
- **Assets (69):** 28 ESP32 application `.bin` plus 28 `.autoupdate` files, the three nRF52 boards as `.uf2` and DFU `.zip`, and seven support files.

## New in `v4.40a.12.05`

**Beeper and alarm** (#1377, builds on DH1FR's T114 beeper #1347)

- **One `--beep` for every board** (NOTIFY-01).
  - ESP32 boards drive a buzzer on a free GPIO (`--beep pin <gpio>`, `--beep pol high|low`) and an optional LED that follows the tone (`--beep led <gpio>`); the T114 keeps its piezo. Off by default.
  - `--beep alarm on` turns a direct message to the own call into the sender's call in Morse code, repeated, and a message to the emergency group (`--beep emgrp <n>`) into a fast triple tone. The alarm stops after `--beep time` seconds (default 60) or with one click on the main button. `--beep test` plays one alarm cycle.
  - The T-Deck keeps its speaker and answers "use --mute"; the web setup page has the same fields.
  - Background: [`docs/plan-notify-01-dm-alert-buzzer-20261205.md`](docs/plan-notify-01-dm-alert-buzzer-20261205.md).

**Radio and mesh**

- **A relay with a noisy receiver waits longer before it relays** (RELAY-ORDER-01, #1376).
  - Cause: a noisy node hears neighbours poorly and relayed as early as a quiet one, producing duplicates.
  - Now: the noise is estimated from received frames (median of 16); above -118 dBm the relay hold grows by 1.5 s per full 10 dB, at most 4.5 s. ACKs are never held longer. `--relaynoise off` turns it off.
- **KISS clients are rate-limited and go on air last** (KISS-RATE-01, #1374; see "Action needed").
- **A position frame without valid latitude or longitude is no longer read as 0/0** (LIVE-HAZ-01). The node drops it instead of showing or forwarding a position at 0/0.

**EXTUDP, Bluetooth and AppLink**

- **EXTUDP clients get every delivery state and the assigned message id** (EXTUDP-STATUS-01, #1373; see "Action needed").
- **Switch "transmit INA226"** (#1372): `--ina226 tx off` keeps INA226 values local and the weather fields in the position frame. Default on, as before.
- **New Bluetooth register `SN2`** (BLE-SN-01, #1375): carries the keys that no longer fit into `SN`/`SN1` (LED modes, gateway, net console, KISS, beeper), at most 111 bytes. The keys stay in `SN`/`SN1` until the app reads `SN2`.
- **Bluetooth commands only after the hello** (LIVE-HAZ-01, #1382; see "Action needed").
- **AppLink, the app connection over LAN, gets contract v1.1** (APPLINK-01, #1385): status fields, a reason in every `bye`, a lockout per IP address, an mDNS service, TCP keepalive and a resume that replays missed messages from the phone history. Several texts sent at once all go on air, and two clients share the link fairly.

**Clock and input checks** (LIVE-HAZ-01, #1380 to #1384)

- **The clock counts as set only from the firmware's build year on**, and the start date in `--info` comes only from a real time source; without one the source shows `CPU`.
  - Cause: a fixed year threshold and the CPU counter could produce a plausible but wrong date.
- **Date and time stamps from the soft-serial line, the RTC and the T-Deck are parsed with checks**; the RTC is written only with a valid date.
- **Every number from the console, the serial line and APRS payloads is checked** (20 places; see "Action needed").
- **Several texts from the app in one burst all go on air.** Before, only the last one was sent. Sending from the web page no longer drops a text the app is waiting to send.
- **Driver results are checked:** a failed settings write prints `[SETST];save;fail;<reason>`; the T-Deck Pro and T5 battery status and "charge finished" icon read 0 after a bus error instead of random data; T5 touch init, W5100S UDP writes and the BME680 altitude report failures; the soft-serial input is bounded to 256 bytes.
- **Net console and KISS logins are refused when the random source fails.**

**Displays**

- **E290: the BOOT button shows a weather page for 30 s** (WXPAGE-01, #1378), with "no sensor" when none is active. Values are a snapshot at the press.
- **T114** (upstream code by DH1FR, #1350, #1352): unread direct messages are kept until paged to, the backlight dims in the second half of the display-off timer, a weather page for the active sensors; DS18B20 values update again on nRF52; `--info` shows the nRF52 heap; leaving Track with the triple click keeps a GPS that was on before.
- **T-Deck and T-Deck Plus: no status LED** (upstream #1354).

**Web GUI and WiFi**

- **"Scan now" on the spectrum page repeats up to 10 scans back to back** until stopped (SPECTRUM-AUTO-01), and the level axis scales to the measured values (SPECTRUM-AUTOSCALE-01).
- **Console `--spectrum` uses the same guarded scan as the web page** (SPECTRUM-CONSOLE-01): it no longer interrupts a transmission and switches receive back on. Output is now the web format (`SCAN <MHz> <levels>`); nRF52 and T-Deck Pro answer `SCAN ERR unsupported`.
- **Readable disabled buttons; the neighbour matrix scrolls sideways only when it overflows** (WEB-A11Y-02, WEB-NBR-SCROLL-01).
- **WiFi TX power default 60 is applied correctly** (#1353, upstream #1355). Before, ESP-IDF got -16.
- **`--gateway lab` exists only in bench images.** A node that already stores it keeps using it; `--gateway srv OE` restores the default.

## Earlier fork releases

The notes of `v4.40a.12.03` and every older fork release, their bench results and the on-air changes shared with older official releases are in [`docs/release-notes-archive.md`](https://github.com/DK5EN/MeshCom-Firmware/blob/fork-dev/docs/release-notes-archive.md).

## What changes on the air

With default settings, compared with the official `v4.40a.11.22`:

- **A relay with a noisy receiver waits up to 4.5 s longer before it relays** (RELAY-ORDER-01). Quiet relays and every ACK keep their timing. `--relaynoise off` restores the old timing.
- **Frames injected by KISS clients go on air last and less often** (KISS-RATE-01). Frame format and length are unchanged.
- **A node with `--ina226 tx off` sends a shorter position frame** without the INA226 fields. Default on: unchanged.
- **A T-Beam 1W sends with at most chip setting 16 on USB, 18 on a battery below 7.2 V and 19 above** (TBEAM1W-PWR-02): about 29, 31 and 32 dBm. A 1W set higher sends a little less than before, at the same frequency and timing. A 1W asleep on a flat battery sends nothing.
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

- **Host suite:** `tools/regression.sh --stage 1,2` PASS on the release tree (2026-12-05): 4,990 Unity test cases in 172 native environments, the golden selftest (48 commands), the board link builds, 2,376 pytest cases (three skipped) plus the formal self-test. Every LIVE-HAZ-01 fix and every new feature has tests that fail on the old code.
- **Build:** CI builds all 33 shipped environments from the tagged tree; the 28 `.autoupdate` files are re-inflated byte-exact after download. Locally, the gate builds Heltec V3, T-Beam, RAK4631, T114 and T-Echo; T-Deck Pro and T5 e-paper built after the last battery fix (2026-12-05).
- **Bench, 2026-12-05, pre-release builds:**
  - EXTUDP with a listener on DK5EN-1 and DK5EN-90: message id answer and state 2 arrive; 4 of 20 refused under overload. State 3 not reachable, both nodes are gateways.
  - The whole `--beep` command family over the serial console on DK5EN-1 (Heltec V3); the T-Deck Plus DK5EN-14 answers "use --mute".
  - KISS: all six checks of the rate limit pass, user messages go first.
  - Relay hold: a forced noise penalty lengthens relays only, ACKs unchanged.
  - Bluetooth: frames before the hello dropped on DK5EN-1, DK5EN-90 and DK5EN-92; the hello-first app path works. The old firmware accepted `--utcoff` without a hello (checked on DK5EN-92).
  - Net console: 20 of 20 logins. AppLink resume replays byte-identical. The start date matches the reboot time.
- **Idle heap on the T-Beam release image:** measured after the tag on the CI image (2026-12-05, `DK5EN-92`, fresh boot): 61,724 B, 2,292 B below the baseline, inside the 3,072 B tolerance. 1,532 B less than `v4.40a.11.28`.
- **Still pending:** the E290 weather page (SP2ONG tests it on this release), the beeper sound, sleep current and active-low cold boot on a real buzzer, the T114 alarm, everything on the T-Beam 1W (DD7MH), and from `v4.40a.12.02` the EU to EU8 switch against an old-firmware EU node, the new Bluetooth keys in the phone app and the WIRE-FIX-01 relay parts on the air.

### Built and shipped, not on our bench

- **Heltec V4 GNSS (GPSV4-01):** no Heltec V4 on our bench. Pins, power lines and the I2C move are checked by the build and a failing-before test only.
- **RAK4631 L76K detection:** no L76K module on our bench. The probe and the saved module choice are source-pin tests and builds only.
- **Pins page, pin policy and free GPIO control (GPIO-01 to GPIO-04):** host tests and builds only, no jumper tests; the pages load in the browser on RAK4631 and Heltec V3 (2026-11-19). OMs test the pins in the field after the release (GPIO-07).
- **T-Deck Pro pins and sky plot (GPIO-06, GPIO-08, GPIO-09, GPS screen 3):** no T-Deck Pro on our bench; keyboard, SD card, touch pins and the sky plot are not tried on the device.
- **T114 pages, buttons, position list, beeper, DM list, backlight and weather page** (#1322, #1347, #1350, #1352): upstream code of DH1FR, merged and built here; no T114 on our bench.
- **E290 weather page on the BOOT button** (WXPAGE-01): built and host-tested; no E290 on our bench.
- **ESP32 buzzer and alarm sound** (NOTIFY-01): commands checked on the console; no buzzer was heard, sleep current and cold boot with an active-low module are not measured.
- **CCS811** (SENS-06): host tests and builds only, no CCS811 on our bench.
- **INA226 on Heltec V3, Wireless Stick and Wireless Tracker** (INA226-HELTEC-01): build only, no INA226 module on our bench.
- **T-Beam deep-sleep press (TBEAM-SLEEP-01):** benched on the T-Beam v1.2 only; AXP192, T-Beam Supreme and 1W variants are built and host-tested.
- **Spectral scan and `BOARD_COUNTRY` default** (upstream #1268, #1273): built; not run.
- **T-Beam 1W:** none on our bench. The power cap and the low-battery sleep are host-tested and built; DD7MH measures output, sleep current and the wake on `v4.40a.12.03`. A field operator confirmed on 2026-10-19 that a 1W with the QIO bootloader completed an Auto Update. Marker and flash read not tried on a 1W.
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

**From `v4.40a.12.05`**

- **Bluetooth scripts that send commands without the hello stop working** (see "Action needed").
- **KISS clients that do not understand the new refusal codes** see their frames refused without a reason. Older clients keep working within the limits.
- **EXTUDP clients** must accept states 3 and 4 and the `msgid` datagram; McApp is not updated yet.
- **The phone app does not read `SN2` yet**; the moved keys stay in `SN`/`SN1` meanwhile.
- **Relay hold:** the effect on duplicates shows only in the field; hidden nodes cannot be rebuilt on our bench.
- **RAK4631:** AppLink or EXTUDP, not both (four sockets on the W5100S).
- **I2C bus errors** are still not handled centrally (LIVE-I2C-01, open): a stuck bus can stall a sensor read.

**From `v4.40a.12.03`**

- **Without a web password the web pages are open** to every device and every browser page that reaches the node (WEB-GUARD-OFF-01). The web GUI still runs over plain HTTP.
- **T-Beam 1W power cap and low-battery sleep are not measured on hardware here.** The output figures come from DD7MH's bench on 2026-12-02; the 18 band is interpolated. Sleep current, the 10-minute wake and the recovery at 7.2 V wait for his run on this release. A recovery shows only in the log, not on the display.
- **CCS811 and the T114 beeper and position list** are built and host-tested only.

**From `v4.40a.12.02`**

- **The EU retirement was not run against nodes on older firmware set to EU** on the bench: the frame of an EU8 node with 8 preamble symbols has to be heard by an old EU node. EU and EU8 nodes share the channel in the field today.
- **The phone app does not show the new Bluetooth keys yet** (BLE-FB-01). `BLEDS` is left out in one extreme case: via call sign, web password and time zone all near their maximum length. The `SN` register can exceed the Bluetooth frame in its worst case and then drops `GWS` (BLE-SN-01, older than this release).
- **The `{CET}` restamp on the air** ran on our bench nodes on 2026-12-01 (INSTRUMENT images), not on release images in the field. GPS time uses the 90 ms latency of one T-Beam GPS module.
- **WIRE-FIX-01 relay parts** (254-byte frame relayed whole, `toolong` skip) are covered by host tests only.
- **nRF52 boards** do not send the callsign as manufacturer data (BLE-IOS-NAME-01 is ESP32 only).
- **`--wind on` without `--windpin`** answers "no pin set" on the console but still stores the switch as on, so `S1` reports `WIND:true` while nothing is measured (seen on the bench 2026-12-02, older than this release).

**From `v4.40a.11.27`**

- **The spectrum scan did not complete on our SX1262 boards** (SPECTRUM-TDECKPLUS-01): on the T-Deck Plus and, checked after the release on 2026-11-28, on a Heltec V3 the chip never finishes a scan step, not even with a 10 s limit in a test build. Fixed in `v4.40a.11.28` (see "New in"). The console `--spectrum` still takes the radio without the busy check of the web path (SPECTRUM-CONSOLE-01).
- **Web API:** the `400` and `408` answers are checked in host tests and against the recorded request corpus, not with real broken clients.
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

- **Next upstream PR:** one large PR with everything on this fork that upstream lacks, one commit per issue (#1311, #1356 to #1378, #1380 to #1385), AppLink included.
- **In upstream `dev`, not in an official release yet:** our PRs [#1355](https://github.com/icssw-org/MeshCom-Firmware/pull/1355) (WiFi TX power, merged 2026-12-05), [#1349](https://github.com/icssw-org/MeshCom-Firmware/pull/1349) (library patches, Safeboot, DNS, frame length, country profiles, `{CET}`, Bluetooth, web GUI; merged 2026-12-03), [#1346](https://github.com/icssw-org/MeshCom-Firmware/pull/1346) (small fixes: APRS, UDP/EXTUDP, net console, TLS date, `--postime`, deep sleep; merged 2026-12-02), [#1328](https://github.com/icssw-org/MeshCom-Firmware/pull/1328) (Auto Update memory work, gateway hold, register query, remote-management node side, INA226, T-Deck TD-35 and TD-36, small fixes; merged 2026-11-26), [#1329](https://github.com/icssw-org/MeshCom-Firmware/pull/1329) (server flag only while the server answers, #1324; merged 2026-11-26) and [#1316](https://github.com/icssw-org/MeshCom-Firmware/pull/1316) (wave 3, merged 2026-11-22); #1320 (nRF52 sync word), #1321 (T114 display dark on ping and pong), #1345 (OE1KBC, `TT` server row), DH1FR's #1322, #1347, #1350 and #1352 (T114), and OE1KBC's #1354. This release carries all of upstream `dev` as of 2026-12-05.
- **Official `v4.40a.11.22`** (upstream tag on `5db0a4f5`) shares only its name with our `v4.40a.11.22`; the two are different builds.
- **Not byte-identical:** this release adds the fork-only firmware to the official `v4.40a.11.22`. The flash stamp in `--info` (`FLASH_VERSION 20261205`, `tag=v4.40a.12.05`) is the distinguishing mark.
- **Fork-only until the next PR:** everything listed under "New in" apart from the upstream T114 and T-Deck items, the T-Beam 1W power cap and low-battery sleep, the CCS811 fix, remote channel switch (`upd chan`), E290 refresh default.
- **Fork-only by design:** the `dev` Auto Update channel (built only with `MC_AU_DEV_CHANNEL`) and the INSTRUMENT bench diagnostics (not in release images).
- Please report bugs that also exist in the official firmware to [icssw-org/MeshCom-Firmware](https://github.com/icssw-org/MeshCom-Firmware) directly.
