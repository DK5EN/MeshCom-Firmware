> [!IMPORTANT]
> **This is not the official MeshCom firmware.** The official firmware is developed and released by the ICSSW team at [icssw-org/MeshCom-Firmware](https://github.com/icssw-org/MeshCom-Firmware) — please use that for normal operation. This fork carries fixes that are on their way upstream.

## What this release is

**`v4.41a.12.25` is a test release: power saving with one switch per consumer, a firmware that refuses wrong input instead of storing it, and many fixes for radio, clock and factory reset. Nodes with `--lowpower on`, T-Beam and T-LoRa V2.1 need a look after the update.**

Your configuration survives the update.

### Action needed

> [!WARNING]
> **Nodes with `--lowpower on`: WiFi, display and GPS come back on** (POWER-SAVE-01).
>
> - `--lowpower` now only lowers the CPU clock and allows light sleep. Positions are no longer limited to one per hour.
> - Switch off what you do not need: `--wifi off` (ESP32), `--ble off`, `--gps off`, `--display off`.
> - RAK4631 with Ethernet: also `--gateway off`, `--webserver off` and `--extudp off`, depending on use.

> [!WARNING]
> **T-Beam, T-LoRa V2.1 and other boards with an SX127x: at most 17 dBm** (TXP-SX127-01).
>
> - Nodes on the old default of 20 dBm transmit 3 dB weaker. Settings of 18 and 19 dBm restarted the node forever.

> [!WARNING]
> **`--cleanflash` now deletes everything:** WiFi, passwords, blocked callsigns, message store settings and Bluetooth pairings. Set the node up again on site afterwards.

> [!WARNING]
> **T-Deck, T-Deck Plus and T-Deck Pro installed with the official web flasher before 2026-12-20:** updating from the node's web page does not work, the update area is too small (AU-SLOT-01).
>
> - Flash once with the web flasher, without "erase". Later updates work from the web page.

> [!WARNING]
> **Log lines have a new format** (LOG-FORMAT-01). If you read logs with your own tools, adapt them. MCProxy reads old and new lines since `v2.2.4`. Background: [`docs/log-format.md`](https://github.com/DK5EN/MeshCom-Firmware/blob/fork-dev/docs/log-format.md).

> [!NOTE]
> **Fork firmware expires 90 days after it was built** (IDEE-08). This release was built on 2026-12-25: without an update the node stops LoRa transmission and reception on 2027-03-25. Updating still works after that.

### Key facts

- **Base:** the official `v4.41a.12.24`, plus the fork-only work below. The images are not byte-identical to the official ones.
- **Test release:** if your node has to be reliable, for example at a remote site, use the official release.
- **How to tell builds apart:** `--info` prints `...AU env=<board> tag=v4.41a.12.25` and `FLASH_VERSION 20261225`; `--id` ends in `:v4.41a.12.25`.
- **Second transmission:** as in `v4.41a.12.21`, every transmission is followed by a short one that other firmware ignores. The T-ETH Elite does not send it.
- **Configuration:** `FLASH_STRUCT_VERSION` stays at `20260724`, so settings are kept.
- **Safeboot** stays at capability v3.
- **Auto Update channels:** `prod` reads the latest icssw-org release, `dev` (`--updchan dev`) the Latest release of this fork. Mode always `notify`.
- **Assets (75):** 29 ESP32 application `.bin` plus 29 `.autoupdate` files, the four nRF52 boards as `.uf2` and DFU `.zip`, and nine support files. New: bootloader and partition table for 16 MB boards.

## New in `v4.41a.12.25`: what it adds to the official `v4.41a.12.24`

**This release has everything that the official `v4.41a.12.24` has, and additionally it has the following.** Items marked (12.21) were already in our `v4.41a.12.21`.

### Enhancements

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

### Fixes

**Radio and messages**

- **Long messages reach the server whole** (WIRE-07): a gateway cut every upload at 255 bytes, and the server dropped the message. Now up to 291 bytes go out.
- **A busy channel no longer blocks your own messages:** a node accepted no new message after 16 unanswered ones until it was restarted.
- **A gateway without a server** stops acknowledging and relays like a normal node (P-0516).
- **SX127x boards:** at most 17 dBm; 18 and 19 dBm restarted the node forever (TXP-SX127-01). Frequency changes on 868 and 915 MHz work at once.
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

The complete list is in the [release journal](https://github.com/DK5EN/MeshCom-Firmware/blob/fork-dev/docs/release-journal.md) (German).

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

- **Track mode:** more airtime, one additional position in the mesh at least every 5 minutes.
- **Gateway whose server is silent:** relays like any other node, up to about 32 % more relayed frames (calculated from four days of logs).
- **SX127x boards:** up to 3 dB less power, see above.
- The MeshCom frames are unchanged.

## Supported hardware

- **Bench-tested for this release:** Heltec V3, T-Beam, RAK4631, T-Deck Plus and in parts T-LoRa V2.1 (2026-12-24).
- **Built and shipped, not on our bench for this release:** every other board, among them T-Deck Pro, T5 e-paper, Heltec V4, Wireless Stick V3, Wireless Paper, the E22 boards, T-ETH Elite, T114 and T-Echo.

## Verification for this release

- **Host tests:** 6,353 cases, all passed, plus 5,941 tool tests.
- **Bench:**
  - **Light sleep, two hours (2026-12-25):** with WiFi, Bluetooth and GPS off, the Heltec V3 slept 85 % and the T-Beam 90 % of the time. All 24 direct messages arrived while they slept, no restart.
  - **Bluetooth off:** Heltec V3, T-Beam and RAK4631 disappear from a scan 5 minutes after the restart and come back with `--ble on`.
  - **Update and back on the Heltec V3 (2026-12-24):** `v4.41a.12.21`, then the new state. Settings, web page, console, Bluetooth and remote control passed.
  - **Long uploads:** 230 and 249 bytes arrived at the server uncut.
- **Free memory on the T-Beam at idle:** 56,408 and 58,584 bytes in two runs, at most 2,248 less than `v4.41a.12.21` and within our limit of 3,072 (2026-12-25).

### Still pending

- **Power consumption:** no current has been measured on any board.
- **Auto Update from `v4.41a.12.21` to this release:** not run before publishing.

## Known gaps, stated plainly

**Can cost you messages or a working node**

- **T-LoRa V2.1 restarts by itself** according to a report (P-0551). Cause unknown; our node ran for 5 hours without a restart, which is too short to tell.
- **A message that arrives while the node sends its second transmission is missed.** The mesh usually repeats it.
- **Three separate address commands with a wrong gateway in the middle** restart the node with a mixed configuration. The refusal is reported, USB and Bluetooth still work.

**Not on the bench**

- **Light sleep** on Wireless Stick V3, Wireless Paper, E22, T-LoRa V2.1 and the T-Beams with SX126x.
- **The amplifier pins of the Heltec V4.3.**
- **All changes on T-Deck Pro and T5 e-paper.**

**Open defects**

- **T-ETH Elite:** the LoRa chip is not found according to a report (P-0469); one possible cause is removed, untested. External UDP does not start there without WiFi (ETH-EXTUDP-01).
- **Expired firmware:** phone app, T-Deck, console and external UDP do not say that nothing goes out over LoRa (EXPIRY-SEND-01).
- **The T-Deck gets slow** while its web pages are used (TDECK-LAG-01).
- **Auto Update can be refused under heavy web load** because the free memory is split (P-0548). Try again without an open web page.

**Accepted behaviour**

- **Classic ESP32 boards are close to the Auto Update size limit** (T-Beam, T-Beam SX1262 and SX1268, E22_XML).
- **Going back to an official build** removes the fork fixes, the second transmission and the 90-day limit. Flash it by hand.

Everything else is the official `v4.41a.12.24`: its open points are in the [issue list](https://github.com/icssw-org/MeshCom-Firmware/issues) there.

## Installing

- **[Web flasher](https://dk5en.github.io/MeshCom-Firmware/flash/)** (recommended): flash over USB from the browser, board detection built in, includes Safeboot v3 and the bootloader.
- **ESP32, manual:** the `.bin` for your board over USB, or over WiFi with `tools/webflash.py` (application only, Safeboot unchanged).
- **nRF52** (`wiscore_rak4631`, `heltec_t114`, `t_echo`, `faketec_v4`): `.uf2` (double-tap reset, copy the file to the volume that appears) or the DFU `.zip` with `adafruit-nrfutil` over serial.
- **`<board>.autoupdate`** files are for Auto Update; no manual handling.

## Upstream

- **In the official `v4.41a.12.24`:** 101 pull requests of this fork, the last one [#1440](https://github.com/icssw-org/MeshCom-Firmware/pull/1440).
- **Not upstream yet:** the work of this release and of `v4.41a.12.21`.
- **Fork-only by design:** the `dev` Auto Update channel (built only with `MC_AU_DEV_CHANNEL`), the 90-day limit tied to it, and the INSTRUMENT bench diagnostics (not in release images).

## Earlier fork releases

The notes of `v4.41a.12.21` and every older fork release are in [`docs/release-notes-archive.md`](https://github.com/DK5EN/MeshCom-Firmware/blob/fork-dev/docs/release-notes-archive.md).
