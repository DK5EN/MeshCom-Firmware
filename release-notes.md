> [!IMPORTANT]
> **This is not the official MeshCom firmware.** The official firmware is developed and released by the ICSSW team at [icssw-org/MeshCom-Firmware](https://github.com/icssw-org/MeshCom-Firmware) — please use that for normal operation. This fork carries fixes that are on their way upstream.

## What this release is

**`v4.42a.01.01` moves this fork to the new official version 4.42a. The firmware works as in `v4.41a.12.28`; only the version number and the manuals are new.** Update as usual, nothing to set.

Your configuration survives the update.

### Action needed

> [!NOTE]
> **Gateways: check the server connection after the update.** If the node shows "no response yet" for more than 10 minutes, its server may not accept version 4.42 yet. Tell the MeshCom team, or go back to `v4.41a.12.28` until then. The LoRa side keeps working.

**Only if you come from a version before `v4.41a.12.28`:**

> [!NOTE]
> **Neighbour reports need `v4.41a.12.28` or newer on both sides** (DEF-HN). An older node ignores the new reports, so its neighbour page misses what the updated nodes hear. Messages, positions and relaying are not affected.

**Only if you come from a version before `v4.41a.12.27`:**

> [!WARNING]
> **"No connection to GitHub [tls -9984]" on the info page: update once by hand** (AU-CA-01).
>
> - It affects ESP32 boards without PSRAM, for example the Heltec V3. Every release up to `v4.41a.12.26` has the fault, also the official `v4.41a.12.24`.
> - Use the web flasher or "Reboot into OTA Updater". A restart does not help. Later updates come over Auto Update again.

> [!NOTE]
> **EoRa-S3-400TB: the radio may start in a different mode** (EORA-TX-01). `--radioosc` shows what was detected, `--radioosc tcxo` brings back the old mode until the next restart.

> [!NOTE]
> **You had switched off an INA226 with `--ina226 off`?** Send the command once more after the update. From now on it survives a restart (INA226-01).

**Only if you come from a version before `v4.41a.12.25`:**

> [!WARNING]
> **Nodes with `--lowpower on`: WiFi, display and GPS come back on** (POWER-SAVE-01).
>
> - `--lowpower` now only lowers the CPU clock and allows light sleep. Positions are no longer limited to one per hour.
> - Switch off what you do not need: `--wifi off` (ESP32), `--ble off`, `--gps off`, `--display off`.
> - RAK4631 with Ethernet: also `--gateway off`, `--webserver off` and `--extudp off`, depending on use.

> [!WARNING]
> **`--cleanflash` now deletes everything:** WiFi, passwords, blocked callsigns, message store settings and Bluetooth pairings. Set the node up again on site afterwards.

> [!WARNING]
> **T-Deck, T-Deck Plus and T-Deck Pro installed with the official web flasher before 2026-12-20:** updating from the node's web page does not work, the update area is too small (AU-SLOT-01).
>
> - Flash once with the web flasher, without "erase". Later updates work from the web page.

> [!WARNING]
> **Log lines have a new format since `v4.41a.12.25`** (LOG-FORMAT-01). If you read logs with your own tools, adapt them. MCProxy reads old and new lines since `v2.2.4`. Background: [`docs/log-format.md`](https://github.com/DK5EN/MeshCom-Firmware/blob/2027-dev/docs/log-format.md).

> [!NOTE]
> **Fork firmware expires 90 days after it was built** (IDEE-08). This release was built around midnight on New Year's Eve: without an update the node stops LoRa transmission and reception on 2027-03-31 or 2027-04-01, depending on the board. Updating still works after that.

### Key facts

- **Base:** the official `v4.42a` of 2026-12-31. This fork adds the second transmission, the `dev` update channel, the 90-day limit, long texts in up to 5 numbered messages and priority for texts that start with `[EMCOM]`. The images are not byte-identical to the official ones.
- **Test release:** if your node has to be reliable, for example at a remote site, use the official release.
- **How to tell builds apart:** `--info` prints `...AU env=<board> tag=v4.42a.01.01` and `FLASH_VERSION 20270101`; `--id` ends in `:v4.42a.01.01`.
- **Second transmission:** as in `v4.41a.12.21`, every transmission is followed by a short one that other firmware ignores. The T-ETH Elite does not send it.
- **Configuration:** `FLASH_STRUCT_VERSION` stays at `20260724`, so settings are kept.
- **Safeboot** stays at capability v3.
- **Auto Update channels:** `prod` reads the latest icssw-org release, `dev` (`--updchan dev`) the Latest release of this fork. Mode always `notify`.
- **Assets (75):** 29 ESP32 application `.bin` plus 29 `.autoupdate` files, the four nRF52 boards as `.uf2` and DFU `.zip`, and nine support files.

## New in `v4.42a.01.01`

**Version**

- **The node reports 4.42a** on the start screen, on the web page and over the air. Auto Update ranks it above every 4.41 release.

**Manuals**

- **The user manual is corrected against the code and answers the questions asked most** ([#1467](https://github.com/icssw-org/MeshCom-Firmware/pull/1467)). Read it in [English](https://github.com/DK5EN/MeshCom-Firmware/blob/2027-dev/docs/USER_MANUAL.md) or [German](https://github.com/DK5EN/MeshCom-Firmware/blob/2027-dev/docs/BENUTZERHANDBUCH.md).
- **The in-depth chapters are now also in English:** [`docs/handbook`](https://github.com/DK5EN/MeshCom-Firmware/blob/2027-dev/docs/handbook/README.md).

**Build**

- **The Safeboot images are built with every release** instead of being stored in the source code. Their function is unchanged.

<details>
<summary><b>New in <code>v4.41a.12.28</code></b>: neighbour reports with signal strength, passed on to the server</summary>

**Neighbour reports**

- **A node reports RSSI and SNR of the stations it hears directly** (DEF-HN, fork).
  - Before: the report, sent every 15 minutes, held only the SNR.
  - Now: each entry holds both values. Reports in the old form are still read.
- **A gateway passes received neighbour reports on to the server** (DEF-HN, fork). MeshMap can then show who hears whom and how well. The gateway's own report goes out over LoRa only.

**Web page**

- **The planned installation is hidden while Auto Update is on "notify"** (fork), on the setup page and the info page. Nothing is installed in this mode.

**Second transmission**

- **It leaves out the RSSI of a neighbour report** (fork), its format has no field for it.

</details>

<details>
<summary><b>New in <code>v4.41a.12.27</code></b>: Auto Update accepts GitHub's new certificate, oscillator detection on the EoRa-S3-400TB</summary>

**Auto Update**

- **The update check accepts GitHub's new certificate** (AU-CA-01).
  - Cause: `api.github.com` changed its certificate issuer on 2026-12-26. Boards without PSRAM could not recover from the failed first try.
  - Now: both issuers are accepted in the first try.

**Radio**

- **EoRa-S3-400TB: the node finds out at every start whether its radio module has a plain crystal or a temperature-compensated oscillator (TCXO)** (EORA-TX-01, fork).
  - Cause: the radio always started in TCXO mode, but Ebyte lists a crystal module for this board. One owner reports that the packets of the node arrive damaged. It is not proven that the mode is the cause.
  - Now: the node tries both modes, picks one and logs the reason. `--radioosc xtal|tcxo|tcxo22|auto` switches until the next restart.
  - Background: [`docs/rca-eora-tx-01-20261226.md`](https://github.com/DK5EN/MeshCom-Firmware/blob/2027-dev/docs/rca-eora-tx-01-20261226.md).

**Messages**

- **Long texts from a store node show as one text again** on the web page and the T-Deck (LT-STORE-01, fork). Before, the parts stood alone with "[part n missing]".
- **A gateway sends a personal message that the server repeats on LoRa,** also when the message came from the gateway's own operator (fork).
- **`--stor` is removed** (fork). The server never used the announcement of mailbox calls. The store node (`--store`) is unchanged.
- **The second transmission learns no wrong path** from a message that a store node delivered (MC5-ROUTE-02, fork).

**Gateway and neighbours**

- **Own telemetry goes out over LoRa while the server is silent** (GW-TELE-01).
- **Dutch server:** the Internet setting now has addresses; before, that entry was empty (#1459).
- **An expired neighbour report stays expired** after 45 days of uptime (NBR-WRAP-01).
- **The own row on the neighbour page follows the settings** (NBR-OWNROW-01).

**Display and boards**

- **`--rotate 0/90/180/270` turns the OLED** on the T-Beam Supreme, the other T-Beams except the 1W, and the T3-S3 (#1458, #1461). Not checked on a device.
- **T-Deck:** saved positions are kept after an incomplete load (TD-POSDAT-01), and the symbol menu shows "Car" again (TD-SYM-01).
- **`--ina226 off` survives a restart** (INA226-01).

**External UDP**

- **Positions are rounded to 4 decimals** instead of cut, which moved them by up to 11 m (EXTUDP-ROUND-01).

</details>

<details>
<summary><b>New in <code>v4.41a.12.26</code></b>: 20 dBm on T-Beam and T-LoRa V2.1, gateway through a phone, message state on the OLED</summary>

**Radio**

- **T-Beam, T-LoRa V2.1 and other boards with an SX127x send with up to 20 dBm again** (TXP-SX127-02).
  - Cause: `v4.41a.12.25` limited them to 17 dBm, because 18 and 19 dBm restarted the node forever.
  - Now: 2 to 17 and 20 dBm are accepted, 18 and 19 are refused. The default is 20 dBm again, a stored 18 or 19 becomes 17. Checked on a T-Beam at 2, 17 and 20 dBm (2026-12-25).

**Gateway**

- **A phone can be the network of a gateway** (`--gwphone on`, off by default). The phone passes the server traffic of a node that has no network of its own.
  - On every ESP32 board, T114, T-Echo and FakeTec; not on the RAK4631, its memory is full.
  - The phone app does not support it yet, so leave the switch off for now.

**Display and beeper**

- **The OLED shows the state of your own message:** heard, acknowledged, failed. A dark display stays dark. Not on the RAK4631.
- **Direct message, group and alarm each have their own switch and melody** (`--beep dm|group|alarm`). Without a change everything sounds as before.

**GPS**

- **A GPS receiver with a wrong date delivers its position again** (#1451). Its date and time are still ignored.

**Update mode**

- **An upload over the node's own network is no longer slowed down.**
  - Cause: the node kept searching for the home network, an upload from a phone took 202 s instead of 19 s (Heltec V3, 2026-12-25).
  - Now: the search pauses during the upload, and a phone opens the update page by itself.
  - The new update mode reaches a node only with the web flasher or over USB, not with Auto Update.

**Phone app and web page**

- **`--getset <topic>` sends the settings as JSON** for the phone app, ten topics. Background: [`docs/app-registers.md`](https://github.com/DK5EN/MeshCom-Firmware/blob/2027-dev/docs/app-registers.md).
- **E22 boards explain on the setup page** that the transmit power drives the radio chip, not the antenna.

**Size**

- **ESP32 images are about 28 KB smaller and leave 6 KB more memory free.** T-Beam SX1262 and SX1268 have more room for Auto Update again.

</details>

<details>
<summary><b>New in <code>v4.41a.12.25</code></b>: power saving, refused wrong input, many fixes</summary>

What it added to the official `v4.41a.12.24`. Items marked (12.21) were already in our `v4.41a.12.21`.

#### Enhancements

**Power saving** (POWER-SAVE-01, settings per board: [How to save power](#how-to-save-power))

- **One switch per consumer:** WiFi, Bluetooth, GPS and display are switched one by one, by command and on the setup page, and stay that way after a restart.
- **`--lowpower on` on every ESP32 board:** it lowers the CPU clock and, on nine board types, allows light sleep between packets. It no longer switches off anything else and no longer limits positions to one per hour.
- **Protection against locking yourself out:** if no way in would remain, `--ble off` and `--wifi off` refuse and name the command that confirms. After each restart Bluetooth stays on for 5 minutes.
- **The node says what keeps it awake** on the web page and with `--lowpower`.
- **Heltec V4.3:** `--rxamp off` bypasses the receive amplifier.
- **RAK4631, T114, T-Echo and FakeTec** use the more efficient voltage converter and the economical sleep mode of their processor.

**Radio**

- **A second, short transmission after every normal one** (12.21), part of a test. Other firmware ignores it. The T-ETH Elite does not send it.
- **Track mode:** a normal position goes into the mesh at least every 5 minutes, and a tracking node answers pings (P-0546).
- **A lost own message is reported** when the send buffer was full.

**Web pages**

- **Country server of a gateway as a dropdown** (12.21).
- **Long texts go out as several numbered messages** instead of being refused (12.21).
- **Setup and position page fit on a phone** (12.21).
- **The export of the settings names every password in the file.**

**Commands and phone app**

- **Refusals come with a reason and also reach the phone.** The official app does not show them yet.
- **External UDP:** names as target on ESP32, up to 39 characters (#1252).
- **T-Deck Pro:** `--mute on|off` as on the other T-Decks.

**Logs and tools**

- **One structured format for every log line** (LOG-FORMAT-01), without passwords.
- **Console commands are a table with one handler each,** and code that existed twice for ESP32 and nRF52 or for the T-Decks is now one.

**Only in this fork, by design**

- **Auto Update channel `dev`** with the releases of this fork, and the 90-day limit tied to it.

#### Fixes

**Radio and messages**

- **Long messages reach the server whole** (WIRE-07): a gateway cut every upload at 255 bytes, and the server dropped the message. Now up to 291 bytes go out.
- **A busy channel no longer blocks your own messages:** a node accepted no new message after 16 unanswered ones until it was restarted.
- **A gateway without a server** stops acknowledging and relays like a normal node (P-0516).
- **SX127x boards:** 18 and 19 dBm restarted the node forever (TXP-SX127-01). Frequency changes on 868 and 915 MHz work at once.
- **At least 1 dBm on every board** (TXP-MIN-01).
- **After a failed or stuck transmission** the node returns to the mesh frequency and relays again.
- **Empty messages are refused,** and a message that only quotes `:ack` stays a message.
- **Remote switch `{mcp}`:** only the addressed node switches, and the password must match in order.
- **Heltec V4.3:** the pin that switches between its two amplifiers is now set.

**Bluetooth and network**

- **nRF52 boards appear under their callsign on an iPhone** instead of "AdaDFU" (12.21).
- **A connection without app login is dropped after 60 s,** so it no longer blocks the phone (P-0404).
- **Wrong IP addresses, masks and gateways are refused** and cancel the pending restart.
- **WiFi for the update check only:** the node takes its IP address and gets the time (P-0489).
- **External UDP on nRF52** opens at once instead of after up to 15 minutes.

**Clock**

- **Only answers to the node's own NTP request count,** and a jump of more than 10 minutes over the mesh needs two matching beacons.
- **A clock chip without a valid time** no longer blocks the time from the mesh.

**Commands and settings**

- **Wrong input is refused** instead of being stored or cut: numbers, callsigns, passwords, lines that are too long.
- **`--cleanflash` really deletes everything.** Before, some settings and passwords stayed.
- **`off` behind `--cleanflash`, `--reboot`, `--deepsleep` or `--ota-update`** no longer triggers the command.
- **A password that contains `--`** is no longer cut.
- **`--sendpos`, `--sendtele`, `--sendtrack` and `--sendhey`** send at most every 30 s and say when nothing was sent.

**Display and boards**

- **A display that is off really sleeps.** OLED displays only showed a black picture and kept running.
- **nRF52:** a rare hang when storing the message counter, missed short button clicks, a OneWire pin above 7 that was lost after a restart, and long log lines that were cut (the last one 12.21).
- **T-Deck Pro:** crashes around the keyboard, a memory leak, the key I, and a GPS setting that was lost at every start.
- **All T-Decks:** saving without a change no longer rounds time zone and position.
- **T5 e-paper:** the radio test screen no longer sends by itself.
- **The first setup page after a start** no longer holds up LoRa for 0.4 to 0.7 s (TDECK-LAG-01).
- **Sensors:** values outside the measuring range of BMP280, BME280, BME680 and BMP390 count as not measured (P-0547).
- **T-ETH Elite:** Ethernet no longer uses a line of the LoRa chip (P-0469), untested.

**New for users of our `v4.41a.12.21`, taken over from the official release:** display sleep on T-Connect Pro and Wireless Tracker, and a stored rotation on the E290 (#1447, #1448, #1449). The E290 picture is turned by 180° compared with older firmware: whoever set `--rotate 180` to correct it sets it back to 0.

The complete list is in the [release journal](https://github.com/DK5EN/MeshCom-Firmware/blob/2027-dev/docs/release-journal.md) (German).

</details>

## How to save power

**For the largest effect on a solar node, switch off display, GPS, Bluetooth and WiFi, and switch `--lowpower` on.** The node keeps relaying, and LoRa wakes it. No current has been measured yet, so we name no numbers.

### What each switch does

| Command         | Effect                                                               | Price                                                                         |
| --------------- | -------------------------------------------------------------------- | ----------------------------------------------------------------------------- |
| `--lowpower on` | CPU at 80 MHz, light sleep between packets where the board can       | none in daily use                                                             |
| `--wifi off`    | WiFi radio off; needed for light sleep on every ESP32 board          | no gateway, web page, network console or update over WiFi                     |
| `--ble off`     | Bluetooth off from 5 minutes after each restart                      | app only in these 5 minutes                                                   |
| `--gps off`     | GPS module off or asleep where the board can; needed for light sleep | the node sends its stored position; enter it once with `--setlat`, `--setlon` |
| `--display off` | display sleeps, a button press wakes it for 30 s                     | none                                                                          |
| `--rxamp off`   | Heltec V4.3 only: receive amplifier bypassed                         | weak stations are heard less well                                             |

### What to set on which board

| Board                                                                                                    | Set                                                                      | Light sleep                                                |
| -------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------ | ---------------------------------------------------------- |
| Heltec V3, Wireless Stick V3, Wireless Paper, E22 with ESP32-S3                                          | `--lowpower on`, `--gps off`, `--display off`, `--ble off`, `--wifi off` | yes, once WiFi and GPS are off                             |
| T-Beam (all but Supreme and 1W), T-LoRa V2.1                                                             | the same, then restart once                                              | yes, once WiFi, GPS **and Bluetooth** are off              |
| Heltec V4                                                                                                | the same; V4.3 also `--rxamp off`                                        | no, its USB console would drop                             |
| T-Beam Supreme, T-Deck Pro, T3-S3, Wireless Tracker, E213, E290, T5, T-Connect Pro, T-ETH Elite, EoRa-S3 | the same                                                                 | no, its USB console would drop                             |
| T-Deck, T-Deck Plus                                                                                      | `--display off`, `--gps off`, `--ble off`, `--wifi off`                  | no; `--lowpower` changes nothing, the CPU stays at 160 MHz |
| Heltec V2, T-Beam 1W, E22 and RA-01 with a classic ESP32                                                 | the same; restart once on a classic ESP32                                | not yet, not checked on these boards                       |
| RAK4631, T114, T-Echo, FakeTec                                                                           | `--display off`, `--gps off`, `--ble off`                                | always on, `--lowpower` has nothing to switch              |
| RAK4631 with Ethernet                                                                                    | also `--gateway off`, `--webserver off`, `--extudp off` if not needed    | as above                                                   |

**Step by step, the way back into the node, and why a node does not sleep:** [Saving power](https://github.com/DK5EN/MeshCom-Firmware/wiki/Saving-Power) in our wiki.

## What changes on the air

- **Nothing changes against `v4.41a.12.28`,** apart from the version number that every frame carries.
- **Coming from an older version:** see the sections "New in" above. A neighbour report is 3 to 4 bytes longer per station since `v4.41a.12.28`, at most 32 bytes per report. Track mode sends one additional position at least every 5 minutes since `v4.41a.12.25`, and a gateway whose server is silent sends its own telemetry over LoRa since `v4.41a.12.27`.

## Supported hardware

- **Bench-tested:** nothing new on a device for this release. The full set ran with `v4.41a.12.26` and `v4.41a.12.25` (2026-12-24, 2026-12-25), parts with the code of `v4.41a.12.27`.
- **Tested by an owner:** the oscillator detection of the EoRa-S3-400TB with `v4.41a.12.27` (2026-12-27).
- **Built and shipped, not on our bench:** among others T-Deck Pro, T5 e-paper, Heltec V4, Wireless Stick V3, Wireless Paper, the E22 boards, T-ETH Elite, T114 and T-Echo.

## Verification for this release

- **Host tests:** 6,516 cases, all passed, plus 5,540 tool tests.
- **Build:** all 35 release boards, with the size and memory checks of our build server.
- **T-Connect Pro:** the display library, version 1.6.0, now comes from its author's GitHub repository, because the PlatformIO registry no longer has this version. The library source is the same.
- **Bench, with the code of `v4.41a.12.27`:**
  - **Update check:** on a Heltec V3 the old firmware fails, also after a restart, and the new one finds the release (2026-12-26).
  - **Store node delivery and the second transmission:** Heltec V3 to T-Deck Plus, no wrong path any more (2026-12-25).
- **Bench, with `v4.41a.12.26` (2026-12-25):**
  - **Transmit power:** T-Beam at 2, 17 and 20 dBm.
  - **`--getset`:** over Bluetooth on a Heltec V3.
  - **Update over the home network with the new update mode:** Heltec V3 37 s, T-Beam 43 s. The update page opens on an iPhone.
- **Bench, with `v4.41a.12.25`:**
  - **Light sleep, two hours (2026-12-25):** with WiFi, Bluetooth and GPS off, the Heltec V3 slept 85 % and the T-Beam 90 % of the time. All 24 direct messages arrived while they slept, no restart.
  - **Bluetooth off:** Heltec V3, T-Beam and RAK4631 disappear from a scan 5 minutes after the restart and come back with `--ble on`.
  - **Update and back on the Heltec V3 (2026-12-24):** `v4.41a.12.21`, then the new state. Settings, web page, console, Bluetooth and remote control passed.
  - **Long uploads:** 230 and 249 bytes arrived at the server uncut.
- **Free memory on the T-Beam at idle with `v4.41a.12.25`:** 56,408 and 58,584 bytes in two runs, at most 2,248 less than `v4.41a.12.21` and within our limit of 3,072 (2026-12-25).

### Still pending

- **Neighbour reports with RSSI and their way to the server:** not run on our bench, only in host tests.
- **Free memory at idle:** our check on the T-Beam was skipped for this release and for `v4.41a.12.28`.
- **Power consumption:** no current has been measured on any board.
- **Gateway login with version 4.42a:** not run on our bench. On 2027-01-01 the mesh map showed at least six gateways of other operators with 4.42a as active at the server.
- **Auto Update from `v4.41a.12.28` to this release:** not run before publishing. The step from `v4.41a.12.21` to `v4.41a.12.25` worked on a T-LoRa V2.1 (2026-12-25).
- **Update mode:** upload from a phone with the new version, and Android.
- **Phone gateway:** waits for the app.

## Known gaps, stated plainly

**Can cost you messages or a working node**

- **T-LoRa V2.1 restarts by itself** according to a report (P-0551). Cause unknown; our node ran for 5 hours without a restart, which is too short to tell.
- **A message that arrives while the node sends its second transmission is missed.** The mesh usually repeats it.
- **Three separate address commands with a wrong gateway in the middle** restart the node with a mixed configuration. The refusal is reported, USB and Bluetooth still work.

**Not on the bench**

- **Neighbour reports with RSSI,** the upload by a gateway, and the setup and info page on "notify".
- **`--rotate` on the OLED boards.** These boards now also write to the display more slowly, 100 instead of 400 kHz.
- **The Internet addresses of the Dutch server:** whether they answer from a line without HAMNET.
- **Light sleep** on Wireless Stick V3, Wireless Paper, E22, T-LoRa V2.1 and the T-Beams with SX126x.
- **The amplifier pins of the Heltec V4.3.**
- **All changes on T-Deck Pro and T5 e-paper.**

**Open defects**

- **EoRa-S3-400TB:** long packets of one node still arrive damaged, although the crystal is detected correctly (EORA-TX-01). Another board of this type works, so a defect of that one board is likely. Still under investigation.
- **T-ETH Elite:** the LoRa chip is not found according to a report (P-0469); one possible cause is removed, untested. External UDP does not start there without WiFi (ETH-EXTUDP-01).
- **Expired firmware:** phone app, T-Deck, console and external UDP do not say that nothing goes out over LoRa (EXPIRY-SEND-01).
- **The T-Deck gets slow** while its web pages are used (TDECK-LAG-01).
- **Auto Update can be refused under heavy web load** because the free memory is split (P-0548). Try again without an open web page.

**Accepted behaviour**

- **Classic ESP32 boards are close to the Auto Update size limit** (T-Beam, T-Beam SX1262 and SX1268, E22_XML).
- **Going back to an official build** removes the fork fixes, the second transmission and the 90-day limit. Flash it by hand.

For everything else: the open points of the official firmware are in its [issue list](https://github.com/icssw-org/MeshCom-Firmware/issues).

## Installing

- **[Web flasher](https://dk5en.github.io/MeshCom-Firmware/flash/)** (recommended): flash over USB from the browser, board detection built in, includes Safeboot v3 and the bootloader.
- **ESP32, manual:** the `.bin` for your board over USB, or over WiFi with `tools/webflash.py` (application only, Safeboot unchanged).
- **nRF52** (`wiscore_rak4631`, `heltec_t114`, `t_echo`, `faketec_v4`): `.uf2` (double-tap reset, copy the file to the volume that appears) or the DFU `.zip` with `adafruit-nrfutil` over serial.
- **`<board>.autoupdate`** files are for Auto Update; no manual handling.

## Upstream

- **In the official `v4.42a`:** all 107 merged pull requests of this fork. New since `v4.41a.12.24` are [#1460](https://github.com/icssw-org/MeshCom-Firmware/pull/1460) with the update check and small fixes, [#1462](https://github.com/icssw-org/MeshCom-Firmware/pull/1462) with the neighbour reports, [#1467](https://github.com/icssw-org/MeshCom-Firmware/pull/1467) with the manuals, and [#1470](https://github.com/icssw-org/MeshCom-Firmware/pull/1470) with the library source for the T-Connect Pro.
- **Not submitted:** the second transmission, long texts in numbered messages with their display as one text, and the priority for `[EMCOM]` texts.
- **All pull requests:** [history of our pull requests](https://dk5en.github.io/MeshCom-Firmware/pr-history.html) (German).
- **Fork-only by design:** the second transmission, the `dev` Auto Update channel (built only with `MC_AU_DEV_CHANNEL`), the 90-day limit tied to it, and the INSTRUMENT bench diagnostics (not in release images).

## Earlier fork releases

The notes of every older fork release are on the [release page](https://github.com/DK5EN/MeshCom-Firmware/releases).
