# MeshCom fork release notes: archive

Release notes of the fork releases before `v4.41a.12.25`, moved out of `release-notes.md` (first on 2026-12-02) (GitHub limits a release body to 125,000 characters). Newest first.

## Earlier fork releases

Everything below is already in `v4.41a.12.21` and older, and therefore in this release too. Open a section for details.

<details>
<summary><strong><code>v4.41a.12.21</code></strong> — early engineering build: a second, short transmission after every normal one, nRF52 names on the iPhone, sensor fixes</summary>

**What this release is**

**`v4.41a.12.21` is an early engineering build. It prepares the next MeshCom advances for testing and is not meant for everyday use.** Install it if you want to help testing and can watch your node.

A node with this release works in the same network as before, with the same messages, app and settings. Your configuration survives the update.

**Action needed**

> [!WARNING]
> **Every transmission is now followed by a second, short one** that other nodes ignore. What we need to know is whether this disturbs normal operation.
>
> - Use your node as always and leave the settings as they are.
> - Watch for missed messages, missing acknowledgements, a busier channel, and restarts.
> - Report what you see as an [issue in this fork](https://github.com/DK5EN/MeshCom-Firmware/issues), with callsign, board, time and, if you have one, a log.
> - If your node has to be reliable, for example at a remote site, stay on `v4.41a.12.19` or the official release.

> [!NOTE]
> **Fork firmware expires 90 days after it was built** (IDEE-08). This release was built on 2026-12-20: without an update the node stops LoRa transmission and reception on 2027-03-20. Updating still works after that.

**Key facts**

- **Base:** the official `v4.41a.12.20`, plus the fork-only work below. The images are not byte-identical to the official ones.
- **How to tell builds apart:** `--info` prints `...AU env=<board> tag=v4.41a.12.21` and `FLASH_VERSION 20261221`; `--id` ends in `:v4.41a.12.21`.
- **Date in the name:** built and published on 2026-12-20, dated to the next day so that the name does not clash with the official release of the 20th.
- **More inside than described here:** the image contains further experimental parts. They are not finished, may change or disappear, and will be described when they are ready.
- **Configuration:** `FLASH_STRUCT_VERSION` stays at `20260724`, so settings are kept.
- **Safeboot** stays at capability v3.
- **Auto Update channels:** `prod` reads the latest icssw-org release, `dev` (`--updchan dev`) the Latest release of this fork. Mode always `notify`.
- **Assets (73):** 29 ESP32 application `.bin` plus 29 `.autoupdate` files, the four nRF52 boards as `.uf2` and DFU `.zip`, and seven support files. Same list as `v4.41a.12.19`.

**New in `v4.41a.12.21`**

**Radio**

- **A second, short transmission follows every normal one.** It carries the same content in a form that is being tested. Nodes with other firmware do not see it.
- **The T-ETH Elite does not send it:** its channel scan hangs with it.
- **Boards with an SX127x stay in continuous receive** (#1437, #1438). Before, they could miss frames. This is also in the official `v4.41a.12.19.PA`.
- **An ESP32 receives again at once after `--txpower`.**

**Bluetooth**

- **nRF52 boards appear under their callsign on an iPhone** (BLE-IOS-RAK-01): RAK4631, T114, T-Echo and FakeTec.
  - Cause: the iPhone remembers a name per device. After a firmware update over Bluetooth that was the updater's name "AdaDFU", so the MeshCom app did not list the node.
  - Now: the node also sends its callsign in a second field that the app reads first.

**Sensors and phone app**

- **A failed sensor read no longer overwrites a good value** (APP-SENS-01). The app is told which values are valid.
- **CCS811, BMP280 and BMP390:** a successful CCS811 read is no longer treated as an error, the BMP280 keeps the humidity of a DHT, and the BMP390 is set up on nRF52 boards.

**Web pages**

- **The country server of a gateway is a dropdown** in the setup page (WEB-GWSRV-01), including the HAMNET server `PA` for the Netherlands (#1439).
- **Setup and position page fit on a phone:** dropdowns no longer push buttons over the edge.
- **A long text from the message page goes out as several numbered messages** instead of being refused.
- **An expired node says so** when you send from the web page, instead of answering `ok` (IDEE-08).

**Memory and size**

- **ESP32 boards with 4 MB flash can still update themselves:** their images use less library code, and the `.autoupdate` files are packed about 1.6 % tighter. On classic ESP32 boards a failed secure connection now shows as a number in the log, not as a sentence.
- **nRF52 logs print long lines completely** (NRF-PRINTF-01).

**What changes on the air**

- **More airtime:** every transmission, also a relayed one, is followed by the second one.
- **A short deaf time:** a node cannot receive while it sends the second transmission, for about 0.25 to 1.1 s depending on the length of the message.
- The normal MeshCom frames are unchanged.

**Supported hardware**

- **Bench-tested for this release:** Heltec V3, T-Beam and RAK4631 with the images of this release, next to a T-Deck Plus with `v4.41a.12.19` (2026-12-20).
- **Built and shipped, not on our bench for this release:** every other board. On T114, T-Echo and FakeTec the second transmission has never run on real hardware.

**Verification for this release**

- **Host tests:** 6,153 cases, 6,152 passed, 1 skipped, plus 3,939 tool tests.
- **Build:** all 35 boards build, and every `.autoupdate` file fits into the update area.
- **Bench (2026-12-20):** four nodes, one of them with `v4.41a.12.19`, relaying through the RAK4631.
  - Between Heltec V3, T-Beam and T-Deck Plus, 12 of 12 direct messages arrived.
  - From and to the RAK4631, 10 of 12 arrived, one of them only after 94 s. Its Ethernet cable was unplugged during the test, which makes it pause for about 3 s at a time.
  - Of four group messages, two reached every node. One missed the RAK4631, and one was still waiting to be sent when the test ended.
- **Update check on the T-Beam:** passed 2 of 2 times.
- **Free memory on the T-Beam at idle:** 58,656 bytes, stable over 15 minutes. That is 5.4 KB below our reference of 2026-11-06.

**Still pending**

- **The effect on a busy network:** this is what the release is for.
- **Auto Update from `v4.41a.12.19` to this release** on a classic ESP32 board: calculated from the image sizes, not run before publishing.

**Known gaps, stated plainly**

**Can cost you messages**

- **A message that arrives while the node sends its second transmission is missed.** The mesh usually repeats it.
- **On a busy channel** the additional airtime can delay messages.

**Open defects**

- **LoRa service during a slow web page still has gaps:** up to 596 ms on the T-Deck Plus setup page.
- **The T-Deck Plus web pages are slow** on a weak WiFi signal (6 to 20 s per page at -84 dBm).
- **UV index `/S=` is not sent:** the reflector, the map server and the official firmware do not know the tag.
- **Sounds during an update:** a sound that plays while an update runs still costs 33 KB for 3 s.

**Accepted behaviour**

- **Classic ESP32 boards are close to the Auto Update size limit** (T-Beam, T-Beam SX1262 and SX1268, E22_XML).
- **A node in low-power mode has no WiFi.** Switch it back over Bluetooth or serial.
- **Going back to an official build** removes the fork fixes, the second transmission and the 90-day limit. Flash it by hand.

Everything else is the official `v4.41a.12.20`: its open points are in the [issue list](https://github.com/icssw-org/MeshCom-Firmware/issues) there.

</details>

<details>
<summary><strong><code>v4.41a.12.19</code></strong> — firmware expiry after 90 days, low-power relay for Heltec V3 and RAK4631, fresh sensor values in weather views, T-Deck map keeps its zoom</summary>

**What this release is**

**`v4.41a.12.19` adds a low-power relay mode for the Heltec V3 and the RAK4631, fresh sensor values in every weather view, and a T-Deck map that keeps its zoom. From this release on, fork firmware expires: 90 days after its build date a node stops sending and receiving on LoRa until it is updated.**

Update as usual: web flasher, `.bin` over USB, `tools/webflash.py`, or Auto Update on the `dev` channel. Your configuration survives the update.

**Action needed**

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

**Key facts**

- **Base:** the official `v4.41a.12.18`, plus the fork-only firmware of earlier releases and the work below, so the images are not byte-identical to the official ones.
- **How to tell builds apart:** `--info` prints `...AU env=<board> tag=v4.41a.12.19` and `FLASH_VERSION 20261219`; `--id` ends in `:v4.41a.12.19`.
- **Date in the name:** built and published on 2026-12-18. The official release of that day already uses the name `v4.41a.12.18`.
- **Configuration:** `FLASH_STRUCT_VERSION` stays at `20260724`, so settings are kept. One new setting: `--lowpower`, off by default.
- **Safeboot** stays at capability v3.
- **Auto Update channels:** `prod` reads the latest icssw-org release, `dev` (`--updchan dev`) the Latest release of this fork. Mode always `notify`.
- **Assets (73):** 29 ESP32 application `.bin` plus 29 `.autoupdate` files, the four nRF52 boards as `.uf2` and DFU `.zip`, and seven support files. Same list as `v4.41a.12.17`.

**New in `v4.41a.12.19`**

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

**What changes on the air**

- **Expired nodes fall silent:** no transmission, no relaying, no reception.
- **Nodes with `--lowpower on`** send their position once an hour. Neighbour traffic stays as it was.
- **DHT11, DHT22 and LPS22 nodes** with a temperature offset now send the corrected temperature.
- The frame formats are unchanged.

**Supported hardware**

- **Bench-tested for this release:** Heltec V3 (DK5EN-1), RAK4631 (DK5EN-90), T-Beam v1.2 (DK5EN-92), T-Deck Plus (DK5EN-14).
- **Built and shipped, not on our bench for this release:** every other board.

**Verification for this release**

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

**Still pending**

- **The app's Info page on a phone:** the data it receives was checked, the app itself was not.
- **T-Deck map and SD card:** host tests and builds only.
- **Current draw in low-power mode:** not measured.
- **Temperature offset** with a real DHT or LPS22.
- **APRS-IS upload and beeper sound** after the memory change: host tests only.
- **The expiry banner on a display:** read in `--info` only.

**Known gaps, stated plainly**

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

**Upstream**

- **In the official `v4.41a.12.18`:** [#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417) with the content of `v4.41a.12.17`, and the temperature fixes #1419 and #1420.
- **Not upstream yet:** the work of this release. Issues #1421 to #1434 describe it; one pull request follows.
- **Fork-only by design:** the `dev` Auto Update channel (built only with `MC_AU_DEV_CHANNEL`), the 90-day limit tied to it, and the INSTRUMENT bench diagnostics (not in release images).

</details>

<details>
<summary><strong><code>v4.41a.12.17</code></strong> — <code>/V=</code> back in the position beacon, neighbour reports from every node, gateway sign-off and NAT reconnect, GPS power-off on five boards</summary>

**What this release is**

**`v4.41a.12.17` brings `/V=` back into the position beacon, so INA226 and gas-sensor telemetry reach APRS-IS again, and makes nodes measure their neighbourhood better: every node sends its neighbour report, gateways say when their server is gone, and group 9 is relayed past gateways. Gateways behind a router with a stuck NAT mapping reconnect by themselves, and `--gps off` cuts the GPS power on five more boards.**

Update as usual: web flasher, `.bin` over USB, `tools/webflash.py`, or Auto Update on the `dev` channel. Your configuration survives the update.

Nobody needs to act. Everyone else: update as usual.

**Key facts**

- **Base:** the official `v4.41a` (upstream `dev` up to #1407), plus the fork-only firmware of `v4.41a.12.14` and the work below, so the images are not byte-identical to the official ones.
- **How to tell builds apart:** `--info` prints `...AU env=<board> tag=v4.41a.12.17` and `FLASH_VERSION 20261217`; `--id` ends in `:v4.41a.12.17`.
- **Configuration:** `FLASH_STRUCT_VERSION` stays at `20260724`, so settings are kept. No new settings.
- **Safeboot** stays at capability v3.
- **Auto Update channels:** `prod` reads the latest icssw-org release, `dev` (`--updchan dev`) the Latest release of this fork. Mode always `notify`.
- **Upstream:** everything new in this release is offered upstream as one pull request, [#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417).
- **Assets (73):** 29 ESP32 application `.bin` plus 29 `.autoupdate` files, the four nRF52 boards as `.uf2` and DFU `.zip`, and seven support files. Same list as `v4.41a.12.14`.

**New in `v4.41a.12.17`**

**Position frame** (POS-VKEY-01)

- **`/V=` is sent again.** `v4.41a.12.14` dropped it on the premise that nobody used it. That was wrong: the MeshCom server picks the APRS-IS telemetry set by `/V=`.
  - Cause: without `/V=5` the server forwards no INA226 values to APRS-IS; BME680 and CCS811 nodes lose their gas or CO2 channel without `/V=3` or `/V=2`.
  - Now: the classic frame is byte-identical to the frame before `v4.41a.12.14`. A frame from a value list derives the key from the values it actually carries (`/U` or `/I` gives `/V=5`, else `/C` gives `/V=2`, else `/G` gives `/V=3`), and the 100-byte budget counts it.

**Neighbourhood and relay** (G9-01, HN-RELAY-01, TRICKLE-30, GWUP-01)

- **Group 9 is relayed past gateways** (#1413).
  - Cause: a neighbouring gateway counted as served for every message, because the server hands it every frame. Group 9 is radio only and never comes from the server, so a relay could skip a message the gateway only gets through it.
  - Now: for text messages to group 9 a gateway stays in the list of neighbours that still need the frame.
- **Every node sends its neighbour report HN** (#1414), relays and gateways included, every 15 minutes, the first 5 minutes after boot. HN lists whom a node hears directly, with SNR, at most 8 entries; it travels one hop and is never relayed.
  - Before, only nodes without relaying and without gateway sent HN, so exactly the relays the relay brake is about measured nothing.
  - A report cut to 8 entries now counts as evidence too: if the sender hears us at least as well as the weakest neighbour it lists and we are missing, the relay brake no longer assumes the link is symmetric, and the node relays.
- **HEY at most every 30 minutes** instead of 15 (`TRICKLE_IMAX_S`, #1414). After a change in the neighbourhood a node still sends fast, from 30 s. HN stays at 15 minutes.
  - A gateway still sends `HG` at least every 30 minutes. Without that rule a gateway stayed silent for 58 minutes on our bench after a topology change, and nodes on older firmware (45-minute hold) dropped its gateway flag for 13 minutes.
  - A node keeps a neighbour's gateway flag for 90 minutes instead of 45.
- **A gateway without its server signs off** (#1415). After 65 s without any server frame it sends a HEY to `H` instead of `HG`, so neighbours stop counting it as served; when the server answers again it sends `HG`. The announcement changes at most every 5 minutes. A WiFi reconnect, a UDP restart or a server change alone does not count as an outage.
- Background: [`docs/antwort-hb9cu-relay-vorschlaege-20261217.md`](https://github.com/DK5EN/MeshCom-Firmware/blob/v4.41a.12.17/docs/antwort-hb9cu-relay-vorschlaege-20261217.md) (German, with all bench measurements), [`docs/campaign-g9-hn-20261217.md`](https://github.com/DK5EN/MeshCom-Firmware/blob/v4.41a.12.17/docs/campaign-g9-hn-20261217.md).

**Gateway behind a router with a stuck NAT mapping** (#1416)

- **The gateway reconnects by itself instead of waiting for a reboot.**
  - Cause: some home routers keep a dead NAT mapping for the gateway's fixed local port after a change on the WAN side. The gateway kept sending keepalives, the server never answered.
  - Now: after 3 minutes without any server frame the gateway reopens its UDP socket on a random local port 40000 to 48999 and sends a heartbeat at once. Further tries after 6, 12, 24 and 30 minutes. Every server frame resets the timer, so a healthy link never changes its port. ESP32 over WiFi and the RAK4631 over Ethernet.
  - The server accepts the new port once the old entry expires: about 90 s after the last keepalive it took on the old port. Server frames sent in that window are lost; nothing arrives twice.
  - Log: `[GW];port;<port>;ms;<ms>`.

**GPS power-off** (generalises upstream #1406 by Christian Ammer)

- **`--gps off` cuts the GPS power on the T-Beam v1.x, T-Beam 1W, Heltec V4, Heltec T114 and FakeTec v4**, as each board's variant describes it: a power pin, the L76K standby pin of the T114 (from #1406), or the GPS rail of the T-Beam's power chip (AXP192 LDO3, AXP2101 ALDO3).
  - A boot with GPS off switches it off once at start. `--gps on` powers it back on, also on the FakeTec. The Heltec V4 keeps its previous reset sequence exactly.
  - Boards whose GPS shares its supply with other parts (RAK4631, T-Deck, Wireless Tracker) or whose switch-off is unconfirmed (T-Echo, T-Beam Supreme) are left as they were; `--gps off` only logs there.
  - Log: `[GPS];power;off;<standby|pin|pmu|none>`; on the T-Beam also `[GPS];rail;<LDO3|ALDO3>;<0|1>`, read back from the power chip.

**Heltec T114**

- **The display wakes on ping and pong again** (a merge had dropped the three calls that upstream still has).
- **The POS and DM pages follow `--theme dark`** (upstream #1407).

**What changes on the air**

- **`/V=` is back** in every position frame that has a telemetry set (see Position frame).
- **HN from every node,** every 15 minutes, one hop, never relayed: about 0.8 s of airtime per report with four neighbours (SF11, 250 kHz, CR 4/6).
- **HEY every 30 minutes** at most instead of 15; gateways send `HG` at least every 30 minutes and `H` while their server is gone.
- **Airtime per node, measured on our four-node bench (17.12.2026, 75 minutes):** 4.8 s per hour for HEY and HN on the new firmware, 3.7 s per hour on `v4.41a.12.14`. Across the fleet our estimate is roughly even, because each HEY is flooded and HN is not; that estimate is not measured.
- **Group 9 messages** are relayed in neighbourhoods where a gateway would have stopped the relay before.
- Nodes on older firmware read the new HN and the `H`/`HG` change without trouble (bench, both directions).

**Supported hardware**

- **Bench-tested for this release:** Heltec V3 (DK5EN-1), RAK4631 (DK5EN-90), T-Beam v1.2 (DK5EN-92), T-Deck Plus (DK5EN-14).
- **Built and shipped, not on our bench for this release:** every other board, including the GPS power-off on the Heltec V4, T-Beam 1W, T114 and FakeTec v4.

**Verification for this release**

- **Host suite:** `tools/regression.sh --stage 1,2` PASS on the release tree (2026-12-17): 5,381 Unity test cases passed in 178 native environments (1 skipped), the golden selftest, the board link builds of Heltec V3, T-Beam, T-Beam-1W, RAK4631, T114 and T-Echo, 2,480 pytest cases (3 skipped). Every fix has a test that fails on the old code.
- **Build:** CI builds all 35 shipped environments from the tagged tree. A local build of the tightest classic ESP32 boards passes the Auto Update stage check: room to grow 19 KB on the T-Beam, 9 KB on the T-Beam SX1262 and SX1268, 17 KB on the E22_XML.
- **Bench, 2026-12-17, same firmware apart from the tag string and bench diagnostics:**
  - Neighbourhood on DK5EN-1, -14, -90 and -92: HN from relays and gateways, read across old and new firmware; a one-way link and a cut report both make the node relay; group 9 relayed past a gateway; HEY at 30 minutes.
  - Gateway HEY over 93 minutes with all four nodes on the new firmware: longest gap 30.0 minutes, no node lost a gateway flag.
  - Gateway sign-off: `H` 65 s after the last server frame, `HG` again after the 5-minute lock; a reconnect alone sent nothing; DK5EN-90 and DK5EN-14 (older firmware) followed within 1 s.
  - NAT reconnect on DK5EN-1 (WiFi) and DK5EN-90 (Ethernet) against the official server: port change exactly 3 minutes after the last server frame and again 6 minutes later; replies within seconds once the server was reachable again; a forced change on a healthy link answered again after 68 and 84 s; no duplicates.
  - GPS power-off on DK5EN-92 (T-Beam, AXP2101): `--gps off` cut the rail, a reboot with GPS off cut it again at start, `--gps on` brought it back with a fix on 7 satellites within a minute.
- **Idle heap on the T-Beam (DK5EN-92):** 60,552 B free after a fresh boot of the release image (2026-12-17, 6 samples, no browser open). That is 3,464 B below the November baseline (64,016 B, tolerance 3,072 B), so the check fails as it did for `v4.41a.12.14` (60,404 B): no new loss in this release (HEAP-TBEAM-01).

**Still pending**

- **GPS power-off on the Heltec V4, T-Beam 1W, T114 and FakeTec v4:** builds and source checks only.
- **NAT reconnect behind a router that really keeps a dead mapping:** the bench forced the condition with an unreachable server address and a forced port change.

**Known gaps, stated plainly**

**New in this release**

- **During a NAT port change the server keeps sending to the old port for about 90 s:** messages from the server to the gateway in that window are lost.
- **The neighbour report costs airtime on each node:** about 1 s per hour more than before on our bench (see What changes on the air).
- **Older firmware still drops a gateway flag after 45 minutes** if it misses one `HG`; the new firmware holds it for 90 minutes.

**From earlier releases, still open**

- **Classic ESP32 boards are at the Auto Update limit** (T-Beam, T-Beam SX1262 and SX1268, E22_XML): the image may grow by 19, 9, 9 and 17 KB before nodes refuse the update. The next feature on them needs room found elsewhere first.
- **Idle heap on the T-Beam** sits about 4 KB below the November baseline (HEAP-TBEAM-01).
- **The T-Deck Plus web pages are slow** on a weak WiFi signal (6 to 20 s per page at -84 dBm).
- **UV index `/S=` is not sent:** the reflector, the map server and the official firmware do not know the tag.
- **Sounds during an update:** a sound that plays while an update runs still costs 33 KB for 3 s.
- **Not on the bench:** the T-Deck (without Plus), the T-Deck Pro, the EoRa-S3-400TB; `--tempswap` with a real outdoor sensor.
- **Classic ESP32 with a connected phone:** the update uses the forced Bluetooth pause; the web page still asks to disconnect the phone when memory is short.
- **Going back to an official build** removes the fork fixes. Auto Update does not offer the official `v4.41a` to this release; flash it by hand.
- **A console line that arrives during a LoRa transmission** must still be sent again.
- Everything else is the official `v4.41a`: report its issues to [icssw-org/MeshCom-Firmware](https://github.com/icssw-org/MeshCom-Firmware).

**Installing**

- **[Web flasher](https://dk5en.github.io/MeshCom-Firmware/flash/)** (recommended): flash over USB from the browser, board detection built in, includes Safeboot v3 and the bootloader.
- **ESP32, manual:** the `.bin` for your board over USB, or over WiFi with `tools/webflash.py` (application only, Safeboot unchanged).
- **nRF52** (`wiscore_rak4631`, `heltec_t114`, `t_echo`, `faketec_v4`): `.uf2` (double-tap reset, copy the file to the volume that appears) or the DFU `.zip` with `adafruit-nrfutil` over serial.
- **`<board>.autoupdate`** files are for Auto Update; no manual handling.

**Upstream**

- **Offered upstream in one pull request, [#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417):** everything since #1405, that is the work of `v4.41a.12.13`, `v4.41a.12.14` and this release. It closes the issues #1408 to #1416.
- **Merged upstream, not yet in an official release:** #1405, #1399, #1394, #1401, #1403, #1404 and the T114 theme fix #1407.
- **Fork-only by design:** the `dev` Auto Update channel (built only with `MC_AU_DEV_CHANNEL`) and the INSTRUMENT bench diagnostics (not in release images).

</details>

<details>
<summary><strong><code>v4.41a.12.14</code></strong> — the position frame builder, one altitude for QNH and every sensor, 0.0 °C as a reading, APRS-IS weather fields</summary>

**What this release is**

**`v4.41a.12.14` lets you choose which values the position beacon carries and in which order, and makes altitude and QNH agree on every sensor and board. Stations without GPS whose altitude was never set must enter it.** Your configuration survives the update.

Update as usual: web flasher, `.bin` over USB, `tools/webflash.py`, or Auto Update on the `dev` channel.

**Action needed**

> [!WARNING]
> **Stations without GPS: enter your altitude** (ALT-QNH).
>
> - A stored altitude of 0 now means "not set": older firmware stored 0 when nobody had entered an altitude. The update converts it once.
> - Without an altitude the node sends no `/A=` and reports no QNH (`/Q=`, `/F=`, APRS-IS `b`). Before, it sent QNH equal to the station pressure.
> - Enter the altitude on the Position page, or `--setalt <metres>`. A station really at 0 m enters 0 again; it is kept from then on.
> - With GPS the altitude is taken over automatically once the fix has settled.

Everyone else: update as usual.

**Key facts**

- **Base:** the official `v4.41a` (upstream `dev` up to #1404 and #1392), plus the fork-only firmware of `v4.41a.12.13` and the work below, so the images are not byte-identical to the official ones.
- **How to tell builds apart:** `--info` prints `...AU env=<board> tag=v4.41a.12.14` and `FLASH_VERSION 20261214`; `--id` ends in `:v4.41a.12.14`.
- **Configuration:** `FLASH_STRUCT_VERSION` stays at `20260724`, so settings are kept. New settings: the position value list (`--posvalues`, default empty: the frame stays as it was) and the APRS-IS report fields (`--aprswxfields`, default: the report stays byte-identical). Changed meaning: altitude 0 (see Action needed).
- **Safeboot** stays at capability v3.
- **Auto Update channels:** `prod` reads the latest icssw-org release, `dev` (`--updchan dev`) the Latest release of this fork. Mode always `notify`.
- **Assets (73):** 29 ESP32 application `.bin` plus 29 `.autoupdate` files, the four nRF52 boards as `.uf2` and DFU `.zip`, and seven support files. Same list as `v4.41a.12.13`.

**New in `v4.41a.12.14`**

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

**What changes on the air**

- **`/V=` is no longer sent** from any position frame. The map server stores it but uses it nowhere we could find; if you rely on it, please report it.
- **Stations without GPS and without an entered altitude** send no `/A=`, `/Q=` or `/F=` (see Action needed).
- **0.0 °C** is sent as `/T=0.0` or `/O=0.0` instead of being left out.
- **With a value list set** (`--posvalues`), the beacon carries the chosen values in the chosen order. Without one it is the classic frame.
- Everything else is local: web, console and app link.

**Supported hardware**

- **Bench-tested for this release:** Heltec V3 (DK5EN-1), RAK4631 (DK5EN-90), T-Beam (DK5EN-92), T-Deck Plus (DK5EN-14).
- **Built and shipped, not on our bench for this release:** every other board.

**Verification for this release**

- **Host suite:** `tools/regression.sh --stage 1,2` PASS on the release tree (2026-12-13): 5,311 Unity test cases passed in 177 native environments, the golden selftest, the board link builds of Heltec V3, T-Beam, T-Beam-1W, RAK4631, T114 and T-Echo, 2,480 pytest cases (3 skipped). Every fix has a test that fails on the old code.
- **Build:** CI builds all 35 shipped environments from the tagged tree; RAK4631 flash use 91.7 % of the 95 % limit (local link build), Heltec V3 56.0 %.
- **Bench, 2026-12-13, same firmware apart from the tag string:**
  - DK5EN-1 (Heltec V3) in Chrome: the builder (over budget 116/100 refused, reset, "also in telemetry", no `/V=` in the preview), the symbol picker (94 symbols), the Via warning, the altitude field (493 m, matching `/A=001617`).
  - DK5EN-92 (T-Beam), DK5EN-90 (RAK4631) and DK5EN-14 (T-Deck Plus) in Chrome: Position builder and Telemetry card, altitude from GPS (471, 484 and 483 m), symbol picker and the RAK text fields (the T-Beam showed the picker on that build; the release gives classic ESP32 boards the text fields, checked in the image), "Keep display off", Mailbox order, the WX warning hidden while reports are off.
  - The final symbol picker on all four nodes (DK5EN-1, -14, -92, -90): each serves the 32-symbol image (3,253 B, byte-identical to the source) and the name table.
  - Dialogs on DK5EN-92: dark theme at font M, light at L and dark at S, red and normal; Escape cancels and nothing runs. The real Reboot dialog on all three nodes; the empty via call dialog on DK5EN-14.
- **Idle heap on the T-Beam (DK5EN-92), 2026-12-13:** 60,404 B free at 15 and 20 minutes uptime, no browser open (10 minutes after the flash, not a fresh boot capture). That is 3,612 B below the November baseline (64,016 B, tolerance 3,072 B), so the check fails, in the same range as `v4.41a.12.13` (59,948 to 60,728 B): no new loss in this release (HEAP-TBEAM-01).

**Still pending**

- **Beacons from a saved value list on the air:** host tests cover the frame; the bench nodes kept the classic frame.
- **An APRS-IS weather report with chosen fields** (no WX call on the bench).
- **A station with a stored altitude of 0 after the update** (the conversion runs once; host tests cover it).

**Known gaps, stated plainly**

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

**Installing**

- **[Web flasher](https://dk5en.github.io/MeshCom-Firmware/flash/)** (recommended): flash over USB from the browser, board detection built in, includes Safeboot v3 and the bootloader.
- **ESP32, manual:** the `.bin` for your board over USB, or over WiFi with `tools/webflash.py` (application only, Safeboot unchanged).
- **nRF52** (`wiscore_rak4631`, `heltec_t114`, `t_echo`, `faketec_v4`): `.uf2` (double-tap reset, copy the file to the volume that appears) or the DFU `.zip` with `adafruit-nrfutil` over serial.
- **`<board>.autoupdate`** files are for Auto Update; no manual handling.

**Upstream**

- **Merged upstream, not yet in an official release:** the e-paper OTA fix and the E290 OTP build flags (#1405), the console, Spectrum and App Link fixes (#1399), the EoRa-S3-400TB board (#1394), temperature swap (#1401), the T-Deck update RAM fixes (#1403), the App Link refusals and WiFi TX power (#1404).
- **Not yet offered upstream:** the position frame builder, the altitude and QNH work, the 0.0 °C fix, the APRS-IS field choice, and the web work of this release and of `v4.41a.12.13`.
- **Fork-only by design:** the `dev` Auto Update channel (built only with `MC_AU_DEV_CHANNEL`) and the INSTRUMENT bench diagnostics (not in release images).

</details>

<details>
<summary><strong><code>v4.41a.12.13</code></strong> — the web interface with one place per setting, the "Position frame" card, NaN sensor readings no longer suppress the beacon</summary>

**What this release is**

**`v4.41a.12.13` reworks the web interface: one place per setting, and a new "Position frame" card that shows what the beacon carries. A sensor reading that is not a number no longer suppresses the position beacon, and the barometer reports QNH again on a weak GPS fix.** Stations with an INA226 that send its values must check one switch. Your configuration survives the update.

Update as usual: web flasher, `.bin` over USB, `tools/webflash.py`, or Auto Update on the `dev` channel.

**Action needed**

> [!WARNING]
> **INA226 stations: "INA226 transmit" is now off by default** (operator decision 2026-12-12).
>
> - A station that never set `--ina226 tx` now sends the weather tags instead of `/U /I /V=5` in the position frame.
> - To keep sending the INA226 values: `--ina226 tx on`, or the switch "INA226 transmit" under Settings, Sensors.
> - A station that set the switch before keeps its setting.

Everyone else: update as usual.

**Key facts**

- **Base:** the official `v4.41a` (upstream `dev` up to #1404 and #1392), plus the fork-only firmware of `v4.41a.12.12` and the work below, so the images are not byte-identical to the official ones.
- **How to tell builds apart:** `--info` prints `...AU env=<board> tag=v4.41a.12.13` and `FLASH_VERSION 20261213`; `--id` ends in `:v4.41a.12.13`.
- **Configuration:** `FLASH_STRUCT_VERSION` stays at `20260724`, so settings are kept. New settings: position precision (`--posprec`, default exact), "only own DMs" (`--nopmother`, default off), "keep battery, altitude, neighbours with telemetry" (`--posparmkeep`, default off) and "send UV index" (`--uvtag`, default off). Changed default: INA226 transmit (above).
- **Safeboot** stays at capability v3.
- **Auto Update channels:** `prod` reads the latest icssw-org release, `dev` (`--updchan dev`) the Latest release of this fork. Mode always `notify`.
- **Assets (73):** 29 ESP32 application `.bin` plus 29 `.autoupdate` files, the four nRF52 boards as `.uf2` and DFU `.zip`, and seven support files. Same list as `v4.41a.12.12`.

**New in `v4.41a.12.13`**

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

**What changes on the air**

- **INA226 stations** that never set the switch send weather tags instead of INA226 values (see Action needed).
- **T-Beam (AXP2101) without a battery** no longer sends `/B=100`.
- **Position precision** changes the beacon only when someone sets it; the default is exact.
- **A NaN sensor reading** no longer suppresses the beacon; only its tag is missing.
- **With default settings the position frame is otherwise unchanged:** `--posparmkeep` and `--uvtag` are off.
- **APRS-IS weather reports** of stations with a wind sensor carry wind and gusts (internet side only).
- Everything else is local: web, console and app link.

**Supported hardware**

- **Bench-tested for this release:** Heltec V3 (DK5EN-98, DK5EN-1), RAK4631 (DK5EN-90), T-Beam (DK5EN-92).
- **Built and shipped, not on our bench for this release:** every other board.

**Verification for this release**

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

**Still pending**

- **The OTA button on hardware:** the refusal path needs a board with a DIO bootloader; host and browser tests cover it.
- **APRS-IS weather reports** sent from the new card (no WX call set on the bench), and wind in them (no wind sensor on the bench).
- **`--posparmkeep on` with APRS PARM set**, and the clamp log line at boot, on hardware; host tests cover both.

**Known gaps, stated plainly**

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

**Installing**

- **[Web flasher](https://dk5en.github.io/MeshCom-Firmware/flash/)** (recommended): flash over USB from the browser, board detection built in, includes Safeboot v3 and the bootloader.
- **ESP32, manual:** the `.bin` for your board over USB, or over WiFi with `tools/webflash.py` (application only, Safeboot unchanged).
- **nRF52** (`wiscore_rak4631`, `heltec_t114`, `t_echo`, `faketec_v4`): `.uf2` (double-tap reset, copy the file to the volume that appears) or the DFU `.zip` with `adafruit-nrfutil` over serial.
- **`<board>.autoupdate`** files are for Auto Update; no manual handling.

**Upstream**

- **Merged upstream after this release was tagged:** the e-paper OTA fix and the E290 OTP build flags as PR [#1405](https://github.com/icssw-org/MeshCom-Firmware/pull/1405) (2026-12-12, in `dev`, not yet in an official release).
- **Not yet offered upstream:** the web rework, the telemetry setter, the OTA button, the barometer fix, the band check, position precision, only own DMs and the KISS authentication guard of this release.
- **Merged upstream, not yet in an official release:** the console, Spectrum and App Link fixes of `v4.41a.12.10` (#1399), the EoRa-S3-400TB board (#1394), temperature swap (#1401), the T-Deck update RAM fixes (#1403), the App Link refusals and WiFi TX power (#1404).
- **Fork-only by design:** the `dev` Auto Update channel (built only with `MC_AU_DEV_CHANNEL`) and the INSTRUMENT bench diagnostics (not in release images).

</details>

<details>
<summary><strong><code>v4.41a.12.12</code></strong> — refused values reach the app, WiFi transmit power after a config import, App Link state without a password</summary>

**`v4.41a.12.12` tells the app why a value was refused, keeps the WiFi transmit power within 2 to 20 dBm after a config import, and shows the real App Link state after the node password was cleared.** No action needed. Your configuration survives the update.

Update as usual: web flasher, `.bin` over USB, `tools/webflash.py`, or Auto Update on the `dev` channel.

**Key facts**

- **Base:** the official `v4.41a` (upstream `dev` up to #1399 and #1394), plus the fork-only firmware below, so the images are not byte-identical to the official ones.
- **Fork-only firmware:** the fixes of this release and the AppLink serial log (`--applinkdebug`, offered upstream as #1404), the T-Deck update fixes (#1403), `--tempswap` and the web setup fixes (#1401), the Auto Update fix for ESP32 without PSRAM from `v4.41a.12.07` (in #1403 too) and the `dev` Auto Update channel.
- **How to tell builds apart:** `--info` prints `...AU env=<board> tag=v4.41a.12.12` and `FLASH_VERSION 20261212`; `--id` ends in `:v4.41a.12.12`.
- **Configuration:** `FLASH_STRUCT_VERSION` stays at `20260724`, so settings are kept. No new setting. Safeboot stays at capability v3.
- **Auto Update channels:** `prod` reads the latest icssw-org release, `dev` (`--updchan dev`) the Latest release of this fork. Mode always `notify`.
- **Assets (73):** 29 ESP32 application `.bin` plus 29 `.autoupdate` files, the four nRF52 boards as `.uf2` and DFU `.zip`, and seven support files. Same list as `v4.41a.12.11`.

**New in `v4.41a.12.12`**

**App and console**

- **A refused value now reaches the app** (CMD-REFUSE-01, upstream #1404).
  - Cause: a command with a value out of range or not a number (for example `--wifitxpower 25`, `--maxhop 99`, `--txpower abc`) was refused only on the serial port and the net console. Over Bluetooth or App Link the app could not tell a refused value from an accepted one.
  - Now: the same text goes back to the app as a "response" message, for all 16 range and number checks plus `--storetime` and `--storeslots`. Console output is unchanged.
  - Unchanged: `--setlat`, `--setlon` and `--setalt` still echo the command on a refusal.

**WiFi transmit power**

- **A config import keeps the WiFi transmit power within 2 to 20 dBm** (WIFI-TXP-02, upstream #1404).
  - Cause: the web config import accepts `node_wifip` from 0 to 100 so that backups from before upstream #1355 (stored in quarter dBm, for example 60) still restore. Until the reboot that value stood as it was and was reported to the app.
  - Now: the import converts it before saving (60 becomes 15 dBm). The value handed to the WiFi driver is capped at 20 dBm like the command (it allowed 21).

**App Link**

- **A cleared node password shows as "on, stopped: no password"** (APPLINK-STATE-01, fork issue #4, upstream #1404).
  - Cause: clearing the password stops App Link but keeps its "on" setting on purpose, so it starts again by itself once a password is set. The web Info page showed "AppLink: on", `--applink` said "AppLink off (no password)".
  - Now: both say "on, stopped: no password" (RAK with ext UDP on: "on, stopped: ext UDP on"). The behaviour is unchanged; `--applink off` still switches it off for good.

**What changes on the air**

**Nothing.** All changes are local: console, app link and web.

**Supported hardware**

- **Bench-tested for this release:** T-Deck Plus (DK5EN-14).
- **Built and shipped, not on our bench for this release:** every other board.

**Verification for this release**

- **Host suite:** `tools/regression.sh --stage 1,2` PASS on the release tree (2026-12-12): 5,055 Unity test cases passed (1 skipped) in 174 native environments, the golden selftest, the board link builds of Heltec V3, T-Beam, RAK4631, T114 and T-Echo, 2,397 pytest cases. Every fix has tests that fail on the old code.
- **Build:** CI builds all 35 shipped environments from the tagged tree; the 29 `.autoupdate` files are re-inflated byte-exact after download.
- **Bench:** T-Deck Plus DK5EN-14 (2026-12-12), same firmware as this release, over the net console and App Link:
  - Over App Link the app receives "wifitxpower 25 not between 2dBm and max 20 dBm", "wifitxpower: <abc> is not a number" and "maxhop 99 not between 1 and 6".
  - Config import with `node_wifip` 60: 15 after the reboot, the app reports 15.
  - Password cleared: Info and `--applink` show "on, stopped: no password"; with a new password App Link runs again without `--applink on`.
- **Idle heap on the T-Beam (DK5EN-92):** not measured for this release (the T-Beam was not flashed).

**Still pending**

- **The refusal texts in the MeshCom app itself** (the bench used a test client).
- **`--tempswap` with a real DHT11 outdoors.**

**Known gaps, stated plainly**

**New in this release**

- **The about 2 s between a config import and the reboot** are checked by a host test only (the bench node had no serial log).
- **App Link on the RAK4631** with this release is not on the bench.

**From earlier releases, still open**

- **Sounds during an update:** a sound that plays while an update runs still costs 33 KB for 3 s.
- **The web setup fixes** (grid, App Link refusal reason) are checked by tests and on one Heltec V3; other boards not looked at.
- **Not on the bench:** the T-Deck (without Plus), the T-Deck Pro, the EoRa-S3-400TB; `--tempswap` on hardware.
- **The app has no `--tempswap` switch yet**; use the console or the web setup.
- **Classic ESP32 with a connected phone:** the update uses the forced Bluetooth pause as before; the web page still asks to disconnect the phone when memory is short.
- **Going back to an official build** removes the fork fixes. Auto Update does not offer the official `v4.41a` to this release; flash it by hand.
- **A console line that arrives during a LoRa transmission** must still be sent again.
- Everything else is the official `v4.41a`: report its issues to [icssw-org/MeshCom-Firmware](https://github.com/icssw-org/MeshCom-Firmware).

**Installing**

- **[Web flasher](https://dk5en.github.io/MeshCom-Firmware/flash/)** (recommended): flash over USB from the browser, board detection built in, includes Safeboot v3 and the bootloader.
- **ESP32, manual:** the `.bin` for your board over USB, or over WiFi with `tools/webflash.py` (application only, Safeboot unchanged).
- **nRF52** (`wiscore_rak4631`, `heltec_t114`, `t_echo`, `faketec_v4`): `.uf2` (double-tap reset, copy the file to the volume that appears) or the DFU `.zip` with `adafruit-nrfutil` over serial.
- **`<board>.autoupdate`** files are for Auto Update; no manual handling.

**Upstream**

- **Offered upstream, open:** the fixes of this release together with the AppLink serial log as PR [#1404](https://github.com/icssw-org/MeshCom-Firmware/pull/1404); the T-Deck update fixes as PR [#1403](https://github.com/icssw-org/MeshCom-Firmware/pull/1403) (closes #1402); `--tempswap` and the web setup fixes as PR [#1401](https://github.com/icssw-org/MeshCom-Firmware/pull/1401) (issue #1400).
- **Merged upstream, not yet in an official release:** the console, Spectrum and App Link fixes of `v4.41a.12.10` (#1399) and the EoRa-S3-400TB board (#1394).
- **Fork-only by design:** the `dev` Auto Update channel (built only with `MC_AU_DEV_CHANNEL`) and the INSTRUMENT bench diagnostics (not in release images).

</details>

<details>
<summary><strong><code>v4.41a.12.11</code></strong> — T-Deck Auto Update has enough memory again, <code>--tempswap</code>, web setup grid, EoRa-S3-400TB</summary>

**`v4.41a.12.11` let the T-Deck update again: the audio driver no longer held 37 KB of RAM, a connected phone was disconnected for the update, and "Bluetooth off" freed the Bluetooth memory.** It also added `--tempswap` for outdoor DHT/BME sensors and the EBYTE EoRa-S3-400TB board.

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

**Verification of `v4.41a.12.11`**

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

</details>

<details>
<summary><strong><code>v4.41a.12.10</code></strong> — console reboot text, Spectrum filter text, App Link LAN search on every ESP32 node</summary>

**`v4.41a.12.10` was the official `v4.41a` plus the fork fixes: the console says when and why the node reboots, the Spectrum page explains its 234 kHz filter, and the app's LAN search now finds every ESP32 node with a network.** Your configuration survives the update.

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

**Verification**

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

**Known gaps at release**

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

</details>

<details>
<summary><strong><code>v4.41a.12.07</code></strong> — Auto Update on ESP32 without PSRAM, boot lines for chip and PSRAM, Auto Update memory map, title "MeshCom 4.41"</summary>

**`v4.41a.12.07` was the official `v4.41a` plus one fix: Auto Update finished on ESP32 boards without PSRAM, such as a T-Beam Supreme whose PSRAM is not found and the Heltec V3.**

**Auto Update on ESP32-S3 without PSRAM**

- **Auto Update finishes on ESP32-S3 boards that run without PSRAM** (AU-31).
  - Cause: after the download, the check of the compressed image needs about 11.4 KB in one piece. On an S3 without PSRAM that block was missing while Bluetooth held its memory, the update stopped with `nomem`, The Bluetooth pause and the check after a restart existed only on the classic ESP32. Seen on a T-Beam Supreme whose 8 MB PSRAM is not found at boot.
  - Now: during the check and the download, Bluetooth pauses on every ESP32-S3 without PSRAM while no phone is connected, which frees about 45 KB. If the memory is still short, the image is kept and checked at the next restart, before WiFi and Bluetooth start. This applies to every ESP32 without PSRAM.
  - With a phone connected, Bluetooth does not pause on an S3. The web page then says "A connected phone uses the memory the update needs -- disconnect it, then check again" instead of offering a pause button.
  - Measured: Heltec V3 (DK5EN-1, 2026-12-06/07), 20 checks with pause and resume, an image check moved to the restart, then Safeboot installed it. T-Beam Supreme in the field (2026-12-07): the pause freed 45,272 B, the check fit, the node updated to `v4.41a.12.06`.
  - Background: [`docs/campaign-au31-s3-nopsram-20261206.md`](https://github.com/DK5EN/MeshCom-Firmware/blob/v4.41a.12.07/docs/campaign-au31-s3-nopsram-20261206.md).

**Diagnostics in the serial log**

- **Two boot lines name the chip and whether PSRAM was found:** `[BOOT];psram;found;<0|1>;size;<bytes>` and `[BOOT];chip;<model>;rev;<n>;pkg;<n>;flash;<bytes>`, on every ESP32 board.
- **Auto Update prints a memory map at each step** (`[AU];hm;<step>;...`): free memory, largest free block, lowest value since boot and block counts for internal and DMA memory, at the start of a check or install, after each HTTP answer, after the download and before the image check. `[AU];hm;ble;...` shows what the Bluetooth pause freed. Each map takes about 0.6 ms.

**Version**

- **Boot screens, the TFT splash and the web logo show "MeshCom 4.41"**, like the official `v4.41a` (upstream #1390).

</details>

<details>
<summary><strong><code>v4.41a.12.06</code></strong> — version 4.41a, FakeTec v4, spectrum scan follows the channel, hardware IDs 62-64, AppLink serial log</summary>

**`v4.41a.12.06` brought the fork to version 4.41a, like the official `v4.41a` released the same day: it added the FakeTec v4 board, the spectrum scan for UK and other countries swept the node's own channel again, three new hardware IDs became known, and AppLink could log logins and takeovers on the serial console.**

**Version**

- **The fork reports 4.41a**, the same version as the official `v4.41a` (upstream #1390, 2026-12-06). Only the boot and web title differ: this release still shows "MeshCom 4.4", the official image "MeshCom 4.41". The next fork release takes the title over.

**Spectrum scan**

- **The scan sweeps the node's own channel in every country** (SPECTRUM-RANGE-01, upstream #1388).
  - Cause: the scan window was fixed at 432 to 434 MHz, so a node set to UK swept a band it does not use.
  - Now: where the fixed window does not hold the node's channel (UK, UK8, VR2, 435, 436, 442, 915 and the manual mode), the window follows the channel.

**Boards and hardware IDs**

- **New board: FakeTec v4** (nRF52840 with HT-RA62, SP6TSE, upstream #1351). Shipped as `faketec_v4.uf2` and `faketec_v4.zip` and offered in the web flasher; it reports hardware ID 62.
- **Three new hardware IDs** (upstream #1388): 62 FakeTec v4, 63 Ebyte EoRa-S3, 64 KFR-LR2012-V1. Nodes show the names in the neighbour lists and the web GUI. Only the FakeTec v4 image sends its ID so far.
  - Background: [`docs/hardware-ids-62-64.md`](https://github.com/DK5EN/MeshCom-Firmware/blob/v4.41a.12.06/docs/hardware-ids-62-64.md).

**AppLink**

- **`--applinkdebug on` logs AppLink logins and sessions on the serial console** (APPLINK-LOG-01). Off by default and not stored.
  - One `[APPLINK]` line per event: login ok, wrong password, start of a lockout for one address or for all, a refused login while locked or without a password, a session taken over by another LAN client or by Bluetooth, and the closed session with its close code.
  - Refusals during a lockout are merged: the first is printed, further ones within 10 s are counted into the next line.
  - A LAN hello prints `[APPLINK] hello from phone` instead of the Bluetooth hello text.
  - RAK4631: the former `[APPLINK] session up` and `session closed` lines now appear only with the switch on.

</details>

<details>
<summary><strong><code>v4.40a.12.05</code></strong> — beeper and alarm on every board, EXTUDP delivery states, KISS rate limit, relay hold by receiver noise, E290 weather page, 19 input and clock hazards closed</summary>

**`v4.40a.12.05` brings a beeper with alarm for every board, delivery status for EXTUDP clients, a rate limit for KISS clients, a relay hold that grows with the node's own receiver noise and a weather page on the E290, and closes 19 input and clock hazards found in a source review. Phone apps over Bluetooth, KISS clients and EXTUDP clients should read the boxes below.** Your configuration survives the update.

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

</details>

<details>
<summary><strong><code>v4.40a.12.03</code></strong> — web request guard removed, T-Beam 1W power cap and low-battery sleep, CCS811 no longer stalls, T114 position list and beeper</summary>

**`v4.40a.12.03` removes the web request guard, caps the T-Beam 1W power amplifier by its supply, sends a T-Beam 1W with a flat battery into deep sleep, and brings the T114 position list and beeper from upstream. Without a web password, any device that reaches the node's web page can now change settings: read the first box.** Your configuration survives the update; only the `--webhost` setting is gone.

**Web GUI**

- **The web request guard is removed** (WEB-GUARD-OFF-01).
  - Cause: the guard refused DynDNS names, reverse proxies and scripts too often, even with `--webhost` set.
  - Now: no host allowlist, no cross-site rules, no `X-MC` header check on settings and updates. The login with a web password stays, and a `--gpiocontrol` chained into a setting value is still refused. `--webhost` and the "Public web host" field are gone.
- **The setup cog in the navigation bar has the same size as the other icons again** (WEB-NAV-04). In `v4.40a.12.02` it filled the whole button.

**T-Beam 1W** (measurements by DD7MH, 2026-12-02)

- **The power amplifier drive is capped by the supply voltage** (TBEAM1W-PWR-02).
  - Cause: beyond chip setting 15 on USB and about 18 to 19 on battery the amplifier is in compression: more drive adds current and heat but little output, and from 21 to 22 the output even drops by 0.2 dB.
  - Now: setting 16 at most on USB (about 29 dBm), 18 below 7.2 V (about 31 dBm, interpolated), 19 at 7.2 V and above (about 32 dBm), with 100 mV hysteresis. The stored setting stays as entered. One log line per change: `[LoRa]...TX power capped`.
  - Background: [`docs/tbeam1w-pa-calibration-20261202.md`](docs/tbeam1w-pa-calibration-20261202.md).
- **A flat 2S battery sends the node into deep sleep** (TBEAM1W-UVLO-01).
  - Cause: no board has had a low-voltage guard since upstream #1053, so a 1W drained its pack below 6.6 V.
  - Now: 60 s below 6.9 V on battery, then deep sleep with a timer wake every 10 minutes; the node boots again at 7.2 V or on a button press. Never on USB, never during a transmission. The guard only arms after the pack has shown 7.2 V once, and stays armed across resets. `--lowbattsleep on|off`, on by default on the 1W; other boards answer "not supported".
- **Fan and GPS are off in deep sleep** (TBEAM1W-UVLO-01). Before, a running fan stayed on through the sleep.

**Sensors**

- **A CCS811 air-quality sensor no longer stalls the node** (SENS-06).
  - Cause: every read without new data waited 500 ms, and the start waited up to 5 s, also on `--811 on` at runtime.
  - Now: the node polls without waiting; a sensor that does not answer within 5 s is reported as not found.

**Heltec T114** (upstream code by DH1FR)

- **List of the last heard positions, paged with the button** (#1322): distance in m or km, course, battery and weather values of each station. A received position does not wake a dark display.
- **Optional piezo beeper** (#1347): `--beep on` gives a tone for a text, two for a group text, a short one for a position, and the sender's callsign in Morse code for a direct message; also tones at start, wake and sleep. Off by default. The piezo goes between header pins 45 and 47 with a 330 ohm resistor. `--beeptest <Hz> [ms]` plays a test tone. Background: [`docs/t114-beeper.md`](docs/t114-beeper.md).
- **`--persiststat` shows the beeper setting** (`[PERSIST];sound;beep`), so an update check can read it back.

</details>

<details>
<summary><strong><code>v4.40a.12.02</code></strong> — EU runs as EU8, <code>{CET}</code> restamp, relays no longer cut frames, Bluetooth read-back for the app</summary>

**`v4.40a.12.02` retires the country setting EU (it now runs as EU8 with an 8-symbol preamble), stamps `{CET}` time beacons with the sender's own NTP or GPS time, and stops relays from cutting long frames. Nodes set to EU change their preamble at the first boot: read the first box.** Your configuration survives the update; only the country code EU is replaced by EU8.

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

</details>

<details>
<summary><strong><code>v4.40a.11.28</code></strong> — spectrum scan on SX1262 boards</summary>

**`v4.40a.11.28` made the spectrum scan work on SX1262 boards; everything else was `v4.40a.11.27`.**

**Action needed when coming from before `v4.40a.11.27`** (still valid):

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

**Spectrum scan**

- **The spectrum scan completes on SX1262 boards** (SPECTRUM-TDECKPLUS-01).
  - Cause: the scan asked the radio chip for its status immediately after starting each step. That early read stalls the chip's scan patch, so every step timed out and the page said "The scan timed out" (Heltec V3 and T-Deck Plus, also in `v4.40a.11.27`).
  - Now: the scan waits 10 ms before every status read. A full sweep of 81 steps takes about 1.9 s. The console `--spectrum` uses the same step and works too.
  - Bench 2026-11-28: three scans on DK5EN-1 (Heltec V3) and two on DK5EN-14 (T-Deck Plus); afterwards DK5EN-1 sent and received LoRa as before.

</details>

<details>
<summary><strong><code>v4.40a.11.27</code></strong> — web server, Bluetooth and UDP receive hardened, hold memory only on gateways, <code>--webhost</code>, server flag only while the server answers, <code>TT</code> server row</summary>

**Web server**

- **The web server answers malformed requests with a clear code** (web server B1-B7, B10, B11). See "Action needed" for the codes.
  - Cause: the old request handling matched paths loosely, answered unknown paths with the start page and read numbers leniently.
  - Now: one request parser and an exact route table decide every request before a handler runs; numbers are parsed strictly; `send_message` reads `tocall` by name, so a hand-made URL with `&message=` first reaches the named station.
  - Every response head ends its status line in CRLF (D14); before, the shared header writer ended it with a space and a bare LF.
  - The request path was checked against a recorded corpus of 1,247 requests in four login states; every difference is listed and pinned by a test.
- **A look-alike dash no longer slips past the web guard** (WEB-GUARD-DASH-01). An em dash or similar in `/setparam/?manualcommand=` could run a command such as `update install` without the `X-MC` header. Now the guard treats it like `--`. The GUI always sends `X-MC` and is not affected.
- **The spectrum page scans only when you press "Scan now"** (B8, SPECTRUM-RESTORE-01).
  - Cause: opening the page started a blocking scan of 70-80 steps; afterwards the radio lost board settings such as the TCXO voltage, RX boost and current limit until a reboot, and RX was not re-armed. Each page view also leaked about 5 KB (WEB-SPECTRUM-LEAK-01).
  - Now: the page shows the last result; the scan runs once on request with a 1 s limit per step, refuses while the radio is busy, and restores the radio as setup left it. The shading of the dots works.
  - T-Deck Pro and boards without an SX126x chip say "not supported".
- **A config import reboots from the main loop** (B9): the node answers, then restarts 2 s later without blocking inside the request.
- **The web host name for port forwards** (`--webhost`, #1323): see "Action needed". Exact, case-insensitive match of the whole name; no wildcards.

**Gateway and UDP**

- **A gateway sets the "server has this frame" flag only while the server answers** (#1324, upstream #1329).
  - Cause: with WiFi up but the Internet down, the gateway still marked its relays as uploaded, so neighbouring gateways skipped them, and the phone got a false "server reached" ACK.
  - Now: the flag needs a frame from the server within the last 65 s.
- **The outage hold uses memory only on gateways** (wave 9). The ring of 6,144 bytes (1,024 on classic ESP32) is allocated on the first gateway pass after boot instead of at build time. Every node that is not a gateway has 6,136 bytes more free memory on ESP32-S3 boards and the RAK4631, 1,016 bytes on classic ESP32.
  - T114 and T-Echo have no network and reserve no hold memory at all (HOLD-NONET-01).
  - A gateway that cannot get the memory logs it once and retries every 60 s.
- **One UDP receive handler for ESP32 and nRF52.**
  - nRF52 gateways now show server DMs and group texts and answer `{pong}` and `{MCP}` like ESP32 gateways.
  - A server position enters the duplicate ring at once, so its LoRa echo is not uploaded again.
  - Fixed: a datagram of `GAT` plus one stale byte crashed an nRF52 gateway (negative copy length).

**Bluetooth**

- **Lost phone frames are counted, and old frames never reach a new connection** (BLE-QDROP-01, BLE-STALE-01).
  - Cause: a full phone queue dropped a frame silently, and a frame queued during one connection could be applied in the next one.
  - Now: drops are counted and shown by `--bledebug`; every frame carries its connection number and is dropped if it is stale.
- **NimBLE edge cases on ESP32** (F1, F2, F6, F10): a failed copy in the write callback could read a null pointer; the node's TX characteristic no longer offers WRITE (the app only subscribes to it); nRF52 counts a full Bluetooth receive buffer.
- **Attribute values are pre-allocated at 300 bytes on all ESP32 boards** (F3), so a long write from the phone needs no growth inside the Bluetooth stack.

**Console and parsers**

- **Phone frames are read only up to the received length.** A frame whose header claims more bytes than arrived is dropped with a log line; before, the node read past the buffer. Every frame the mobile app builds decodes as before.
- **An ACK frame of length 0 is ignored** instead of reading one byte past it.
- **Settings with `nan` or `inf` are rejected on load**, so a broken coordinate cannot reach the APRS encoder. Records of all 25 releases since 2026-10-01 load as before.
- **APRS positions with an exponent, `nan` or `inf`** (`1e99`) are rejected (APRS-POS-RANGE-01, upstream issue #1342).
- **Serial console:** lines with control bytes or invalid UTF-8 are dropped, and UART input during the node's own LoRa transmission is discarded (SER-JUNK-01). The net console hands over its slot correctly (#1339).

**From upstream #1345** (OE1KBC, merged 2026-11-27)

- **Server table:** new entry `TT` (MeshCom TT, test server), Internet and Hamnet.

**Code structure** (no behaviour change)

- Web server modules moved out of `web_functions.cpp` (Ethernet MSS, pin rows, Auto Update status, mailbox actions, config import and export), one hex and URL decoder, one hardware random fill, the shared duplicate-ring lookups. Checked by differential tests against frozen copies of the old code and by bounded proofs.
  - Background: [`docs/campaign-formal-02-20261127.md`](docs/campaign-formal-02-20261127.md), [`docs/web-server-seams-20261127.md`](docs/web-server-seams-20261127.md).

</details>

<details>
<summary><strong><code>v4.40a.11.25</code></strong> — Auto Update without low-memory failures on ESP32 boards without PSRAM, T-Beam download without reboot, nRF52 sync word <code>0x24B4</code>, wave-3 fixes, T-Deck tabs</summary>

**Auto Update**

- **Auto Update no longer fails with "Not enough free memory" after long uptime** on ESP32 boards without PSRAM (OTA-LOWHEAP-01, fork issue #3).
  - Cause: the download needs 66-69 KB of internal memory at its peak; half of it are two TLS buffers of 16,717 bytes that must exist at the same time. After hours of uptime the memory is split into pieces and the update failed, sometimes after the check had let it pass.
  - Now: the check before the download measures what the run needs; while a run is active the web server only serves the update page; a lean TLS client of its own; one buffer of 33,440 bytes taken at the start of each run holds both TLS buffers and then serves the image check.
  - No vendored library code: the TLS library is the framework's own (an earlier fork build carried a copy of 23,000 lines, removed before this release).
- **The T-Beam no longer reboots while the update is written** (AU-29). Erasing the staging area held one CPU core for up to 900 ms per block and tripped the watchdog. Also in the official 11.21 and 11.22.
- **The T-Beam installs reliably from the web page** (AU-30): the image check runs in a separate start before WiFi when memory is short.
- **Bench 2026-11-24:** check and download with staging on DK5EN-1 (Heltec V3, 1,180,497 bytes in 11.2 s), DK5EN-92 (T-Beam, 1,240,686 bytes in 13.4 s, lowest free memory 11,332 bytes) and DK5EN-14 (T-Deck Plus, 1,617,579 bytes in 20.7 s). Night 2026-11-24/25, three runs per board three hours apart, up to 6.5 hours of uptime: 9 of 9 staged, no restart.
  - Background: [`docs/campaign-ota-lowheap-01-20261122.md`](docs/campaign-ota-lowheap-01-20261122.md).

**Radio**

- **nRF52 sync word `0x24B4`** (SYNC-NRF-01, upstream #1320): see "Action needed". Background: [`docs/syncword-ab-bench-20261124.md`](docs/syncword-ab-bench-20261124.md).
- **Position beacons go out on time** (POSINFO-LAG-01, #1315). Cause: a beacon was sent about 30 s late. Now: on time, with a 60 s floor between automatic beacons; manual beacons keep 30 s.

**Fixes from the official wave-3 PR #1316** (merged upstream, released here first)

- **nRF52 `--dumpsettings` no longer prints passwords and the BLE PIN** (SEC-DUMP-01, #1291).
- **RAK4631 Ethernet uses the configured DNS server, and `--info` shows the real network mode** (RAK-ETH-DNS-01, RAK-NETMODE-01, #1289).
- **A gateway no longer hands server texts for foreign groups, third-party DMs, or `*` texts under `--nomsgall on` to its display and phone** (GW-GROUP-01, GW-DM-01, #1290); relay, dedup and the gateway ACK are unchanged. `--setcall`, `--setudpcall` and `--setlog` explain why a call with `/` is refused (GW-CALL-01).
- **Web setup reads `tempoffsetoutdoor`** (WEB-TEMPOFF-01, #1296).
- **T-Beam 1W sets the PA the same way at boot and at runtime** (TBEAM1W-PWR-01, #1301).
- **GPS autosymbol and the NEXT position counter** (#1295): nRF52 restores the autosymbol setting at boot (GPS-AUTOSYM-01), a stationary node still updates its symbol (GPS-AUTOSYM-02), the first two minutes after boot no longer count as car speed (GPS-AUTOSYM-03), and the NEXT countdown no longer wraps to a huge number (POSINFO-NEXT-01).
- **Manual OTA onto an old Safeboot warns and proceeds** (OTA-SAFEBOOT-01, #1300).
- **DHT is reported "found" only after the sensor answered a probe** (DHT-PROBE-01, #1302).
- **APRS text** (#1293): the track frame keeps 25 bytes of comment instead of 16; text is cut once and never inside a UTF-8 character; `--atxt` tells you when the text is longer than what goes on air (APRS-TXT-01..03).
- **T-Deck header battery label follows `--volt`** (TDECK-VOLT-01, #1312).
- **Display paging and the user button** (#1294): OLED and web show the same messages (DISP-PAGE-01), a browse click is no longer lost when the display turns off right after it (DISP-PAGE-02), the Wireless Paper's first press no longer redraws the newest message (DISP-PAGE-03), and a user button switched off in the web UI stops working at once, not after a reboot (BTN-OFF-01).
- **Heltec T114 dark theme; `--msgwake` keeps a switched-off display dark** (T114-DARK-01, #1314).

**From upstream #1321** (DH1FR, merged 2026-11-25)

- **Heltec T114: with `--display off` and `--msgwake off`, sending a ping and receiving a pong or a failed pong keep the display dark.** Ping and pong are still sent and received. Every button click restarts the 30 s off-timer while the display is stored off.
- **The phone app sees `--msgwake`:** the second node-settings frame (`SN1`) carries the new key `MWAKE` (true = a message wakes a switched-off display), and `--msgwake on|off` sends the node settings to the phone. Apps that do not know the key ignore it.
- **`--aprswx on|off` real fix** for the settings reply to the phone (#1288; replaces the temporary fork fix).

**Sensors and web**

- **INA226: the calibration is written for common shunt values** (INA226-CAL-01).
  - Cause: the library refuses a shunt and maximum current pair above 81.9 mV full scale and then writes no calibration; with 0.1 Ohm and the default 20 A the sensor read 0 mA.
  - Now: `--shunt` lowers the maximum current to fit, `--imax` refuses a pair that does not fit, a stored pair is clamped at boot.
- **The INA226 bus-voltage label lost its stray `<`** (WEB-INA-01).
- **The WX table lists AHT20, SHT21, BMP390 and INA226** (WEB-WX-01, ticket P-0394).

**T-Deck and T-Deck Plus**

- **Conversation tabs no longer disappear while messages arrive** (TD-35, from a user report on 11.22).
  - Cause: with WiFi on the T-Deck runs at 25-41 KB free internal memory (DK5EN-14, 2026-11-22 to 25), below the 40 KB floor of the memory trim. Each new message trimmed old bubbles and then deleted the tab it had emptied, so the public tab vanished while the last DM tab stayed.
  - Now: the trim removes bubbles only. Tabs are removed only by the 16-tab limit and by the user.
- **Light theme: no grey edges on buttons** (TD-36). The default LVGL light theme drew a grey shadow under the segment options in the settings and the MESH and `No * MSG` buttons. The shadow is off; the dark theme is unchanged. Bench 2026-11-25: screenshots on DK5EN-14.

**Library patches** (FORMAL-01, fork-only)

- **Patched copies of library code fix findings of a code review:** NimBLE (NB-01..07), W5100S Ethernet (ETH-07), the arduino-esp32 HTTP client (AE-01..03), mDNS and the DHCP server of the access point, an lwIP MTU guard, a certificate date check and TLS 1.2 as minimum for Auto Update, DNS through the network thread, and fixes in the UDP drain, the Extern-UDP queue, the net console slot and APRS. See "Known gaps": these were not benched one by one.
  - Background: [`docs/campaign-formal-01-20261123.md`](docs/campaign-formal-01-20261123.md).

</details>

<details>
<summary><strong><code>v4.40a.11.22</code></strong> — RAK4631 Ethernet gateway no longer goes silent after a chip reset, AppLink (phone app over the LAN), dash commands, unsigned pong id</summary>

**Ethernet gateway (RAK4631 with RAK13800)**

- **A RAK4631 gateway no longer goes silent after a hardware reset of its Ethernet chip** (ETH-06, fork-only).
  - Cause: after two failed DHCP attempts the firmware resets the W5100S Ethernet chip, which deletes every network socket in it. The socket to an Extern-UDP peer (for example MeshDash) stayed marked as open; the next datagram waited forever for the chip, and the main loop stopped. The node kept receiving but sent nothing, not on LoRa and not to the server. Field log DB0AIS-12 (DG3FBL): 52 hours silent from 2026-11-14 05:43; the map server shows the same window offline.
  - Now: before the chip reset the firmware drops the Extern-UDP and AppLink sockets without touching the chip and opens them again once the node has an address. On top of that, the library's wait for a sent datagram ends after 3 s (build script `tools/w5100s_patch.py`; the chip's own timeout is 1.6 s).
  - New log lines: `[EXT];event;chip_reset;socket;dropped` and `[EXT];event;reopened_after_chip_reset`.
  - Bench 2026-11-21, DK5EN-90: the forced chip reset (bench command `--ethdrop hw`, INSTRUMENT builds only) ran three times; keepalives continued every 30 s, and Extern-UDP datagrams arrived before and after the reset.
  - Background: [`docs/architecture/08-defect-catalogue.md`](docs/architecture/08-defect-catalogue.md), section 2n.

**AppLink: the phone app over the LAN** (APPLINK-01, fork-only)

- **The MeshCom phone protocol now also runs over a WebSocket on TCP port 8002**, for apps on the same network as the node. Off by default.
  - `--applink on` needs a console password (`--passwd`) first: the login is an HMAC challenge keyed with it. `--applink off` and `--applink` (status) round it off; the web setup page has a switch.
  - ESP32 boards over WiFi or W5500 Ethernet, RAK4631 with RAK13800. On the RAK, AppLink and Extern-UDP exclude each other (the W5100S has four sockets).
  - One session at a time; the newest login wins, also against a Bluetooth phone.
  - Heltec T114 and T-Echo have no network: `--applink` answers "AppLink not available on this board".
  - Bench 2026-11-21: login and configuration frames on DK5EN-1 (Heltec V3, WiFi) and DK5EN-90 (RAK4631, Ethernet), and a chip reset on the RAK with a session up.
  - No app speaks AppLink yet; the interface is agreed with an app maintainer. Background: [`docs/applink-api-contract.md`](docs/applink-api-contract.md).

**Console, ping and web**

- **Commands written with a minus sign or a dash work** (CMD-DASH-01, discussion #1042).
  - Cause: the command web page showed `−−` (minus signs) and phone keyboards turn `--` into an en or em dash; the node answered "wrong command".
  - Now: one or two such dashes at the start of a command are read as `--`. Dashes in names and text stay.
- **The pong id is printed unsigned** (PONG-SIGN-01).
  - Cause: ids with the top bit set went on air as a negative number, for example `{pong}{-427409305}`, and the display showed nothing useful.
  - Now: the id is unsigned and the display shows its last three digits.
  - On air: ids below 2^31 are unchanged.
- **The web navigation buttons take 75 % of the bar on every system** (WEB-NAV-02). Since `v4.40a.11.20` they filled the whole bar on Linux with a classic scrollbar; the reporter chose the smaller look.

</details>

<details>
<summary><strong><code>v4.40a.11.21</code></strong> — Auto Update after a downgrade, W/S hemisphere in TRACK beacons, APRS-IS weather over Wi-Fi</summary>

**Auto Update**

- **A node downgraded by hand is offered the newer release again** (AU-27, fork-only).
  - Cause: Auto Update stores the tag it last installed and never offers that tag again. After an Auto Update to `v4.40a.11.20` and a downgrade to `v4.40a.11.08` with an OTA flasher, the node said "current" and hid 11.20 for good (field report, Heltec V3).
  - Now: the block applies only to an image without a date in its version (a local build without `MC_BUILD_TAG`), where it stops a reinstall loop. A release image reports its own date and cannot loop.
  - Nothing installs on its own: automatic install is not built into this firmware line, every download and install needs a click or a command.
  - Takes effect on nodes that run this release or later. A node on `v4.40a.11.08` that hides 11.20 sees `v4.40a.11.21` as new, because the tag differs.

**GPS and TRACK** (upstream #1284, merged 2026-11-21, closes upstream issues #1279 and #1278)

- **The TRACK turn beacon keeps W and S** (#1279).
  - Cause: the turn beacon got the position as magnitudes, so a node west of Greenwich sent E and one south of the equator sent N.
  - Now: signed coordinates reach the smart-beaconing code on ESP32 and the T-Deck Pro; the TRACK line on the OLED prints the magnitude with its letter.
- **Own position as signed degrees for course, distance and map** (found while fixing #1279).
  - RAK4631 stored the own GPS position signed where everything else stores magnitude with a letter; now it stores the magnitude too.
  - Eight readers of the own position (display course and distance, `--mheard`, web, app distance, neighbour row 0) and five T-Deck map fallbacks now compare signed with signed.
- **`compile_commands.json` is ignored by git upstream as well** (#1278); no firmware change.

**APRS-IS weather over Wi-Fi** (upstream #1269 by Mateusz-Krajewski, merged 2026-11-20)

- **A node with a weather sensor can report to APRS-IS directly over Wi-Fi.** Off by default.
  - `--aprswx on/off`, `--aprswxint <5..1440 min>`, `--aprswxcall <CALL-SSID>`, `--aprsis server <host> <port>`, `--aprsis pass <n>`; `--aprswx` alone prints the state.
  - The WX call must be set and must differ from the node call, because the MeshCom server already reports the node call to APRS-IS.
  - The client does not block the loop and makes one attempt per interval.
- **Fork fix on top, temporary:** upstream's `--aprswx on` and `--aprswx off` answered with the status line and skipped the settings reply, so a phone over BLE did not see the new state. The fork answers like `--via on` (`632aa9b3`); it goes when upstream fixes it (reported on #1269).

**Known and accepted with this release**

- **Wider navigation buttons on Linux** (WEB-NAV-01, since `v4.40a.11.20`): browsers with a classic scrollbar showed the left button bar 15 px narrower than designed. Since 11.20 the scrollbar is hidden and the buttons have their design size of 60 px, which looks almost twice as large to anyone used to the narrow bar. The bar still scrolls with the mouse wheel.

</details>

<details>
<summary><strong><code>v4.40a.11.20</code></strong> — clock ranks NTP and GPS before LoRa beacons, ping display and nRF52 budget, web GUI with Pins page, faster relay ACKs, T-Beam deep-sleep press, Safeboot checks</summary>

Items marked "upstream #1280" or "upstream #1281" are merged in icssw-org `dev` but not released there. Items marked "official `v4.40a.11.14`" are in that release and reach fork users here for the first time since `v4.40a.11.08`.

**Clock**

- **A `{CET}` beacon over LoRa may only step the clock forward** (CET-SCATTER-01 Part A).
  - Cause: beacons of one origin arrive with different ages, so a node that took its time only from `{CET}` was stepped 2-6 s both ways (night run 2026-11-16: T-Beam 8 of 11 beacons).
  - Now: a beacon steps the clock forward by 1 s or more; one 0-5 s behind is held; a step back needs 3 stale beacons in a row within 30 min. The first beacon after boot sets the clock. Gateways with NTP are unchanged. Log `[CET];apply`, `hold` and `skip`.
  - Bench on `DK5EN-1` (no WLAN, GPS off, `--timesrc cet`, 60 min, 2026-11-16): one initial set, 4 beacons held, the clock stayed 1.38-1.71 s behind the host. Replay of the night run: the old rule stepped the T-Beam 10 of 11 times, the new one 3 times.
  - Background: [`docs/concept-cet-scatter-01-20261116.md`](https://github.com/DK5EN/MeshCom-Firmware/blob/v4.40a.11.20/docs/concept-cet-scatter-01-20261116.md).
- **Time sources rank NTP, GPS, phone or command, RTC, then `{CET}`** (CET-SCATTER-01 Part B).
  - Once NTP or GPS has set the clock since boot, `{CET}` never steps it again until a reboot. A phone holds `{CET}` off for 1 h, the RTC for 6 h. GPS module time without a fix blocks it too.
  - A payload whose date does not convert is skipped (`[CET];skip;why;bad_payload`); a held beacon logs `[CET];hold;why;rank;by;<source>`.
  - Bench on `DK5EN-92` (WLAN on, GPS off, `--timesrc all`, 60 min, 2026-11-16): NTP set the clock at +7 s, 6 of 6 beacons were held by rank, no `{CET}` set.
- **GPS time without a fix no longer overrides valid NTP time** (`a3a2e69e`, `f515aaa1`). Official `v4.40a.11.14` has it.
  - Cause: both set the clock; the GPS module clock can be a second off, so the per-second clock line flickered (T-Beam `DK5EN-92` after boot, :12 :13 :12).
  - Now: GPS with a fix, then NTP, then GPS without a fix. Bench 2026-11-14: before, NTP set 12 and GPS set 13 within 50 ms every few seconds.
- **The shown time never runs back by up to 10 s** (`5616c8a1`, `f515aaa1`). Official `v4.40a.11.14` has it.
  - Now: the clock line, the page main line and the e-paper status line hold the second they already showed. A larger step back (summer/winter time, a real correction) shows at once. The clock itself, logs and frames keep the real time.
- **A dropped stale `{CET}` frame logs a correct age** (CET-AGE-LOG-01): `RING_DROP_STALE reason=cet` printed a wrapped `age_s` (4294448 seen on `DK5EN-98`).

**Ping** (upstream #1280)

- **The last ping of a `--ping start` run gets its PONG FAILED** (LAST-PONG-01), on ESP32 and nRF52.
  - Cause: the fail check ran only at the next send tick, and the budget had closed by then. Found on `DK5EN-90` on 2026-11-15.
  - Now: one interval after the send, only for a queued send; no verdict after stop, pong or a cleared target.
- **One fail verdict per unanswered ping** (PING-FAIL-REPEAT-01): after a send that queued no new ping (refused ring, TRACK, invalid target) the stale flag is cleared, so the verdict is not repeated on every tick. The clear sits after `sendPing()` so the PONG FAILED frame stays on OLED boards.
- **TRACK display: the track page replaces a ping frame after 10 s** (TRACK-PING-01). Bench on `DK5EN-1` (2026-11-15): pong image at +1.7 s and +8.0 s, track page at +12.1 s.
- **Benched since `v4.40a.11.08`, code unchanged:** the nRF52 ping budget (PING-NRF-01) on `DK5EN-90`: 5 pings 60 s apart, then none for 3 min; `--ping stop` held for 140 s. Also PING-STOP-01, PING-HOLD-02 and a `{ping}` DM answered by `{pong}`.

**Radio and channel access**

- **Relayed ACKs leave sooner at a busy node** (ACK-AGE-01).
  - Cause: every received frame restarts the 3.0-3.35 s CSMA wait, and only the 20 s age floor ended it. Relay ACKs waited a median of 6.1 s and up to 24.8 s (SOAK-1108 on `DK5EN-98`).
  - Now: ACK frames reach the first age stage after 6 s (`CSMA_AGE_STAGE1_ACK_MS`); personal DMs keep 20 s. The `CSMA_AGED` log line gains `ack=0|1`; the age statistic uses the same stage.
  - Bench on `DK5EN-98`, 14.2 h from 2026-11-14 21:45: 17 relay ACKs, median 3.3 s, maximum 13.6 s. It was a quiet night (1.9 % channel use), so this is no proof under load.
  - Background: [`docs/ackage-auswertung-20261115.md`](https://github.com/DK5EN/MeshCom-Firmware/blob/v4.40a.11.20/docs/ackage-auswertung-20261115.md).
- **Repeated `RX_DEDUP_NEW` with `OWN:e` in a log are echoes of own beacons and HEY** (DEDUP-OWN-01): a rule in the log guide, no code change.
- **Benched since `v4.40a.11.08`, code unchanged:** the CSMA-01 shortened wait on a mock server, 14 of 14 replies with the first CAD at 3035-3350 ms.

**Remote management**

- **An RM reply on a full TX ring is no longer lost** (RM-LOSTREPLY-01).
  - Cause: an own RM1 reply on a ring full of priority-1 frames was dropped for good (`RING_DROP_NEW`); the sender saw `noanswer` after 171 s.
  - Now: the reply may take the slot of the oldest queued ACK, text or binary, only when nothing of lower priority can be evicted. A KISS client's frame never gets this. One `RING_DROP_PRIO` line per eviction; no retry.
  - Bench 2026-11-16 on a local mock, ring 20 of 20 with priority-1 ACKs: the reply evicted the oldest ACK, the sender got `ok` after 15.2 s (before: `noanswer` after 171 s).
  - Cost: one queued ACK is dropped for the reply. Background: [`docs/concept-rm-lostreply-01-20261116.md`](https://github.com/DK5EN/MeshCom-Firmware/blob/v4.40a.11.20/docs/concept-rm-lostreply-01-20261116.md).

**T-Deck and T-Deck Pro**

- **Position page with SKY and TEXT side tabs** (TD-SKYTAB-01); the sky plot itself is in the official `v4.40a.11.14`.
  - The sky plot shows horizon and 30/60 degree rings, up to 40 satellites coloured by signal, the satellite count and the fix age. After boot the sky view is shown.
  - SKY and TEXT sit on the right edge of the card like tabs; SEND POS moved to the bottom with a two-line label, clear of the tabs.
  - Checked on `DK5EN-14` by screenshot on 2026-11-16: light and dark, sky and text view.
- **The GPS page text fits** (TD-29): 12 px table font, 9 lines in a 196 x 163 field, SEND POS right of the text. Official `v4.40a.11.14` has it; the operator checked the page by eye on 2026-11-15.
- **The header GPS icon opens the GPS tab** (TD-NAV-01); the GPS tab button is hidden and the icon stays visible, grey with GPS off.
  - The operator saw the icons on `DK5EN-14` (2026-11-15); the tap path has no separate record.
- **The key-lock glyph sits inside the keyboard button** (TD-LOCK-01) and no longer covers the Bluetooth icon. Bench on `DK5EN-14` 2026-11-16: light and dark, locked and unlocked.
- **WLAN and BLE header icons show their state:** white when the link is up, yellow when on without a link, grey and struck through when off. Official `v4.40a.11.14` has it.
  - Cause: the BLE icon stayed white after a phone disconnected; the WLAN icon vanished when WLAN was off.
- **T-Deck Pro: GPS sky plot on screen 3, and the GPS screen no longer freezes.**
  - Cause: the loop suspended the GPS task every 3 s on the Pro, because the GPS flag is forced off at boot.
  - Not tested: no T-Deck Pro on our bench.
- **`--disptest` in INSTRUMENT builds** (TD-34): `--disptest square 8` ran 20 steps in 1.4 s on `DK5EN-14` (2026-11-16) with no reset and the console session kept.

**T114 and GPS** (official `v4.40a.11.14`, upstream #1264 to #1267, DH1FR)

- **The T114 status page shows GPS, time source and radio:** fix state, satellites and HDOP, the time source, RSSI and SNR of the last frame, and the neighbour count. A clock stuck at 00:00:00 is now explainable at a glance.
- **A graphic GPS page with sky plot follows the status page,** with fix state, satellites used and in view, HDOP, altitude, speed, course, fix age and position. Signal colours turn green from 35 dB-Hz and orange from 20; AGE shows `--` without a fix.
- **T114 button:** the loop polls it every 10 ms so double and triple clicks register; a click wakes a dark display, also in track mode; a long press shows "DEEP SLEEP" for 1.5 s first; waking from deep sleep with the button no longer starts the bootloader.
- **One sky-plot core for T114, T-Deck and T-Deck Pro:** the GSV parser, satellite table, signal levels, projection and AGE formatter live in one file with 26 host cases.
  - Not on our bench: no T114.

**Boards and builds**

- **T-Beam: hold the user button 3 s for deep sleep** (TBEAM-SLEEP-01). The display toggle of that press is undone first; the task watchdog is fed while the button is held. Bench on `DK5EN-92` (operator, 2026-11-15): 3 s press, deep sleep, wake by button.
- **INA226 is enabled on Heltec V3, Wireless Stick and Wireless Tracker** (INA226-HELTEC-01, upstream #1272, official `v4.40a.11.14`). It had been off since V4.34c with the note "I2C fault"; the cause is not documented. Built only, no field test yet.
- **`BOARD_COUNTRY` is a default, not an override** (upstream #1273): a stored country survives on boards that define one. Official `v4.40a.11.14` has it.
- **Spectral scan:** the frequency split is at 500 MHz, and the task watchdog is fed during the scan (upstream #1268). The web Info page says "Gateway:" instead of "Server:" (upstream #1258). Both in the official `v4.40a.11.14`.
- **The `--info` battery line shows the value the board really uses:** `factor` on `USE_NEW_BATT` boards, `multiplier` on the Heltec switched family, no number elsewhere (was a misleading `factor 0.0000`).
- **nRF52: the empty BLE service F0A0 is gone** (BLE-SET-01 leftover). Its UUID stays in the advertising packet so scan filters still find the node. Bench on `DK5EN-90` (2026-11-16): the scan shows F0A0 only in the advertising; GATT holds DFU, Device Information and Nordic UART.
- **Smaller ESP32 images and T-Deck builds** (since `v4.40a.11.06`, in the official `v4.40a.11.14`): `-fno-exceptions`, `CORE_DEBUG_LEVEL=0` and NimBLE peripheral-only give images 125-175 KB smaller per environment; unused T-Deck LVGL widgets and TFT_eSPI fonts are off, about 60 KB less flash.

**Safeboot**

- **Safeboot refuses an image that is no application** (SB-06-DESC).
  - Cause: `Update.end()` had already moved the boot pointer to the application slot when the identity check ran, so a structurally valid non-app image (the release `bootloader.bin`) was activated.
  - Now: the image head is checked first. On refusal the pointer goes back to Safeboot, the first sector of the slot is erased and `app_valid` is cleared. Every route to the slot re-checks the image.
  - Bench on `DK5EN-92` (2026-11-15, Safeboot rewritten over USB): `bootloader.bin` refused with `why;desc` and HTTP 400 `not_bootable`, Safeboot web stayed up; a wrong-chip image was refused too.
  - Reach: only the web flasher installs the new Safeboot. `DK5EN-92` still carried a Safeboot without any SB-06 check before the bench.

**Web GUI** (upstream #1281 carries the first two)

- **The web page loads completely on the RAK4631** (WEB-LOAD-01).
  - Cause: the W5100S has 4 sockets; it refused part of the parallel asset requests of a cold page load (2 of 4 per round), so the page lacked `mc.js`: no theme switch, card toggles or queue chart. Present since the gzip asset split of `v4.40a.11.06`.
  - Now: every asset tag retries after 250 ms times the attempt, at most 8 times, and catches up the clock tick and the Auto Update row.
  - Bench 2026-11-19 on `DK5EN-90` and `DK5EN-1` (operator, Safari and Chrome, cold cache, wide and narrow): PASS. Test `tools/webgui_load_test.js` has 18 checks, 5 failed before.
- **The nav bar hides its scrollbar** (WEB-NAV-01): a shown bar took up to 15 of its 42-60 px and squeezed the icons to dots. Operator PASS 2026-11-19.
- **The setup parameter table moved from RAM to flash** (RAM-WSP-01).
  - Cause: the table used captureless lambdas as getters; on nRF52 (`-std=gnu++11`) that is no constant expression, so the table sat in RAM on every board.
  - Now: type-tagged addresses and a `constexpr` table; a lint refuses a table that is not `constexpr`. Measured at build: RAM -880 B on RAK4631, -1,008 B on Heltec V3.
  - This is the unintended part of the +3.6 KB RAK RAM growth of #1281; 2.7 KB are two deliberate static JSON buffers.
- **The Auto Update card installs the tag it shows** (AU-26): it re-reads `/austatus` at the click and cancels a pending retry poll, so a second click cannot send a second `updapply`. JS test only.
- **Smaller:** the T-Deck brightness value is centred with its slider; `src/web_functions/web/README.md` explains how to regenerate `web_assets.h`; the setlat/setlon read-back is a host-testable helper (P-0124).

**Tools and tests**

- **`clock_drift.py` records `[CET]` lines** and an offline boot marker (4 new pytest cases).
- **New host tests:** the time-source rank (`native_cet_age`, 36 cases), the T-Deck sky geometry (`native_gps_sky_layout`), the RM reply eviction (7 cases, 3 failed before), the shared sky core, and the `wsParams` lint with a self-test.

**Compared with the official `v4.40a.11.14`**

- **Ping display and budget** (upstream #1280, merged 2026-11-19): frames held 10 s, message page back after a ping frame, nRF52 honours `--ping start`, `--ping stop` and `--pingmax`, the nRF52 loop polls every 1 ms while a channel check runs (CSMA-03), one fail verdict per ping. The official release has none of it.
- **Web GUI, Pins page, GPIO control and board LED** (upstream #1281, merged 2026-11-19): gzip assets, dark mode, pin assignments, pin policy, `--gpiocontrol`, `--gpio`, LED off, flash or steady.
  - The Remote page of #1281 already has cards for commands that upstream nodes do not know yet (`pins`, `gpio`); such a node refuses them.
- **Fork-only, no PR yet:** the CET rank and filter, ACK age, RM reply eviction, CSMA-01 and CSMA-05, hop clamp, Safeboot checks, `--nbrreport` removal, T-Deck side tabs and GPS icon, T-Beam deep-sleep press, and the `dev` Auto Update channel.

</details>

<details>
<summary><strong><code>v4.40a.11.08</code></strong> — display clock fix, ping display and nRF52 ping budget, T-Deck light and dark theme, Pins page with GPIO control, Heltec V4 GNSS, RAK4631 L76K probe, DHT22</summary>

**`v4.40a.11.08` kept the display clock right and stopped ping frames from hiding it, gave the T-Deck a light and dark theme with a readable light mode, added a GPIO section to the Pins page, and built on the official `v4.40a.11.07`.** Your configuration survived the update. nRF52 users who ping, and Heltec V4 owners with sensors on GPIO 41/42, had to act (see the warning above).

Base: the official `v4.40a.11.07` (2026-11-08, `upstream/dev` 5d76238b). Configuration: `FLASH_STRUCT_VERSION` stayed at `20260724`; `--nbrreport` was removed (BL-01).
**Clock**

- **The display clock no longer jumps back by 1-2 minutes** (CET-AGE-01, CLK-01).
  - Cause: a second server stream delivers `{CET}` time beacons that are 20-115 s old, and each one stepped the clock back. Seen before the fix on three bench nodes, up to -116 s.
  - Now: a beacon more than 5 s behind, within 30 min of the last accepted one, is ignored (log `[CET];skip;back_s`). Forward steps, small steps and the first beacon after boot are accepted as before.
  - Bench: stale steps of up to 116 s seen on three nodes before the fix; with the guard every `{CET}` set over 1 h stayed within 0.8 s (Heltec V3 and T-Beam).
  - Background: [`docs/rca-cet-age-01-20261108.md`](https://github.com/DK5EN/MeshCom-Firmware/blob/v4.40a.11.08/docs/rca-cet-age-01-20261108.md).
- **The clock is drawn every second** on all clock pages, including the track page (CLK-01).
  - Cause: the free-running clock lost ticks (CLK-01 F3), and the OLED clock line stayed frozen on pages other than the main page (F1).
  - Measured 2026-11-08 on DK5EN-1 and DK5EN-92: the clock is drawn every second, a free-running clock drifted +0.1 s over 2 h, one OLED frame takes 37.6 ms, 3.8 % of loop time.
  - By decision the message page keeps its sender header: the clock is frozen there and redrawn when the page changes.
- **A configured ping no longer freezes the head-page clock** on ESP32 (CLK-PING-01).

**Ping display and ping budget**

- **Ping and pong frames stay for 10 s, then the clock returns** (PING-HOLD-01). DK5EN-1 bench: longest clock gap 16 s, was 158 s.
- **The message page is redrawn after a ping frame** (PING-HOLD-02).
- **`--ping start` and `--ping stop` no longer cause a false PONG FAILED** (PING-STOP-01).
- **nRF52 honours the ping budget** (PING-NRF-01). See the warning above.

**T-Deck display and theme**

- **Theme: Auto, Dark or Light** (TD-THEME-01), console `--theme auto|dark|light`, kept across reboots.
  - Auto follows the day and night period of the backlight. Header icons, tab bar, bubbles, toggles and the boot logo follow the theme live.
  - A keyboard-lock glyph shows in the header while the lock is on. Map colours are unchanged.
  - Bench: theme dark, light and auto switched from the web page and seen on the device (DK5EN-14).
- **Readable light mode** (TD-CHAT-01, DISP-PAT-01): black text and outline, 3 px outlined bubbles, distinct fills.
  - Cause: on the T-Deck panel the light bubbles vanished (operator photos, 2026-11-08).
  - The sent bubble is green, and was seen with its ACK on the device. Header red is unchanged.
  - The palette comes from operator photos of the panel, with host tests on the RGB565 steps between fills.
- **Setup page: font size, theme, display mode and brightness** on the device (WEB-TD-01).
  - Chat text S, M or L (`--chatfont s|m|l`), also applied to the compose box.
  - Display: Auto (day and night switching), Light (fixed day level) or Dark (fixed night level), `--bl mode auto|day|night`. The slider edits the level the mode selects.
- **Test pattern for panel photos** `--tdpattern` in INSTRUMENT builds only.

**Web GUI**

- **Setup page: label and control share one line,** with automatic light and dark mode and a green selection and slider.
  - The T-Deck theme, font size, display and brightness are also set on this page (WEB-TD-01). Toggles keep their outline; T-Deck labels are shorter. Operator reviewed the page in Chrome on 2026-11-08.
- **The web GUI has its own theme and text size,** kept in the browser. It shows a ticking clock, synced at page load and again after a laptop sleep.
- **Contrast lifted to stray-light targets** for panels in sunlight: two colours changed (light `--mcok`, dark `--mcredbtn`); body text 7:1, secondary 5.5:1, controls 3:1.
- **Board LED control lives on the Pins page only;** the Setup page keeps the charge LED switch.
- **Menu order:** Pins right after Weather, Remote right after Position.

**Pins and GPIO**

- **Pin assignments on the Pins page** (GPIO-01): see which pin has which function, and set it where the board allows.
  - A pin policy refuses radio, flash, display, GPS and similar pins in the four pin setters (1-Wire, button, analog, wind) and at load, with the reason.
  - A button on GPIO 0 (Heltec V3 PRG) is shown as a pin, not "none". `--button gpio` takes effect after a restart (GPIO-02).
- **Free GPIO control, off by default** (GPIO-01 Part B): `--gpiocontrol on|off` (console and a switch on the Pins page) and `--gpio list|<n> on|off|in|release`.
  - Only reviewed boards offer free pins: T-Beam (13, 25) and Heltec V3 (2, 4, 5, 6). Others refuse, nRF52 answers "not on this board".
  - A pin used by an enabled function is not offered. A config import or remote management cannot switch the master on.
  - Over web, `/pinassign` and `/gpiostatus` report the state; a write needs the `X-MC` header.
- **Remote management reads and sets pins** (RM1 `pins` and `gpio`, RM page). The button pin is read-only over RM: a remote move needs a restart and a pin held low could strand the node.
- **T-Deck Pro pins** (GPIO-06, GPIO-04, GPIO-08, GPIO-09): keyboard IRQ moved from 46 to 15, radio power enable 46 reserved, SD CS 48 and touch INT 12 set, eight T-Deck copies removed from the Pro variant.
  - Not tested: no T-Deck Pro on our bench.
- **T5 and RAK4631 radio pins are reserved** (GPIO-03).

**Heltec V4 GNSS**

- **GNSS pins, power and I2C corrected** (GPSV4-01): RX/TX were swapped; the kit gets its enable (GPIO 34, active low), wake and reset lines. Deep sleep and `--gps off` release the TX and reset lines and keep the kit off.
  - I2C moved to SDA 4 and SCL 3 (see the warning). R2 PSRAM only: no runtime guard against an R8 module.
  - Not tested on hardware: no Heltec V4 on our bench. A regression block in `pin_board.cpp` fails on the old pins.

**RAK4631 GPS**

- **L76K detection works at 38400 and falls back to u-blox** (OE1KBC #1259, improved here).
  - Now: the baud loop closes the port before the next try so the 38400 probe runs; with no answer the u-blox setup at 9600 runs as before; `--setublox` and `--setl76k` survive a reboot on nRF52.
  - Not tested: no L76K module on our bench. Four source-pin tests fail before and pass after.

**nRF52 and radio**

- **The nRF52 loop polls every 1 ms while a channel check (CAD) is pending** (CSMA-03).
  - Cause: the loop paused 100 ms per pass, so every free CAD result was 60-97 ms old when used.
  - Now: the loop polls at 1 ms while a CAD runs or its result waits. A stale result is rechecked once before sending (threshold 5 ms until the re-bench).
  - Bench on `DK5EN-90`: the CAD result is now 1-2 ms old when the send uses it (was 60-97 ms); CAD to send 2-3 ms (was 63.5 ms). The 5 ms recheck threshold stays as a safety net and did not fire.
  - Background: [`docs/rca-csma03-cad-age-20261108.md`](https://github.com/DK5EN/MeshCom-Firmware/blob/v4.40a.11.08/docs/rca-csma03-cad-age-20261108.md).
- **A higher-priority frame shortens a running CSMA wait** (CSMA-01), and the idle re-anchor, relay jitter, busy back-off timeout and ACK retry were tightened (CSMA-05). Host tests only.
- **A relay clamps a hop counter of 8 to 15 to the maximum before it decrements** (IDEE-04), so frames of old firmware stop circling. Host test only.

**Settings, sensors and safeboot**

- **DHT22 works** (SENS-04, SENS-05): `--dht 11|22`, kept across reboots, default 11. The sensor now uses the pin set with `--owgpio`; before it ran on the compile-time pin. A bad stored type decodes to 11.
- **Safeboot checks an update image more strictly** (SB-06): header, chip id, segment count and app-descriptor magic after the image check. No SHA-256 and no project name check, by decision. A dead boot-partition path was removed (SB-07).
- **The dead nRF52 BLE settings characteristic `0xF0A1` is gone** (BLE-SET-01, BLE-SET-01-FU). It never appeared on the air.

**Mesh and remote management**

- **A mailbox node no longer re-sends a direct message for hours** (SNF-ECHO-01, upstream #1257). Already in `v4.40a.11.06`; it arrives here again through the official `v4.40a.11.07`.
- **The RM page Queues card reads per row** (RM-Q-01): each row (TX queue, mailbox, max hop) has its own Read, and the next command goes out only after the previous answer arrived (report from DB0AAT-3). Tests only.
- **RM page texts match the real timeout:** no answer after 171 s, waiting text "up to 3 minutes" (RM-NOANS-01, RM-TXT-02).

**Tools and diagnostics**

- **INSTRUMENT builds log the clock** (`[CLOCK]`, `[DISPCLK]`, `--timesrc all|cet|none`, `--clockstat`, `--oledshot`, `--tdshot`). Release images are unchanged.
- **Bench scripts:** `clock_drift.py` (clock drift over time), `--offline-ok` for `identity_guard` and `clock_drift` on a node without server link, and a corrected fake in the OTA abort test (TEST-OTA-01).

</details>

<details>
<summary><strong><code>v4.40a.11.06</code></strong> — national characters, UV and wind, web password, live Pins page, message hold, T-Beam update gate, RAK pin guard</summary>

**`v4.40a.11.06` brings national characters on every display, UV and wind sensors, the battery charge state, a web password you can manage on the page, a live Pins page, a message hold during server outages, and fixes that stop a T-Beam refusing updates and a RAK being bricked by a pin setting.** Your configuration survives the update. Only scripts that reboot a node over HTTP must act (below).

**Action needed**

> [!WARNING]
> **Scripts that call `/callfunction/?otaupdate` or `?reboot` must send the header `X-MC: 1`** (web guard).
>
> - Without the header the node answers 403 and does nothing. The web GUI and `tools/webflash.py` already send it.
> - The web guard is now on by default, and cross-origin headers are gone, so pages on other sites can no longer drive a node.

> [!WARNING]
> **Coming from before `v4.40a.11.01`:** a stored ping target that is not a callsign is cleared at boot. Coming from before `v4.40a.10.30`: `/?nodepassword=<password>` logins answer 403, use the three-step login in [`Web-API_documentation.txt`](https://github.com/DK5EN/MeshCom-Firmware/blob/v4.40a.11.06/src/web_functions/Web-API_documentation.txt), section "Login".

> [!WARNING]
> **T-Beam 1W and T-Deck Pro:** run the [web flasher](https://dk5en.github.io/MeshCom-Firmware/flash/) once if you skipped it with `v4.40a.10.20` (1W) or `v4.40a.10.21` (Pro). Details: "Known gaps" below.

**Everyone else:** update as usual (web flasher, `.bin` over USB, `tools/webflash.py`, or Auto Update on the `dev` channel).

**Key facts**

- **Base:** the official `v4.40a.10.28` (2026-10-28) plus upstream `dev` up to our merged [#1251](https://github.com/icssw-org/MeshCom-Firmware/pull/1251) (4f60051c, 2026-11-02). National characters, the charge state and UV and wind sensors are upstream through #1249, #1250 and #1251.
- **Fork-only firmware:** everything else below and the `dev` Auto Update channel. The release is **not** byte-identical to any official release.
- **Configuration:** `FLASH_STRUCT_VERSION` stays at `20260724`, so settings from `4.40a`/`4.35v` are kept. New settings start at their defaults.
- **How to tell builds apart:** the version on the air still reads `4.40a`.
  - `--info` prints `...AU env=<board> tag=v4.40a.11.06` and `FLASH_VERSION 20261106`.
  - `--id` prints `MCBOARD:v1:<hwid>:<hwid>:<board>:v4.40a.11.06`.
- **Safeboot** stays at capability v3 with a refreshed image (smaller page, stale stage dropped on a web upload). It reaches a node only through the web flasher.
- **Auto Update channels:** `prod` reads the latest icssw-org release, `dev` (`--updchan dev`) the **Latest** release of this fork, which is this one. The mode is always `notify`: nothing installs by itself.
- **T-Beam idle memory is lower:** 64.0 KB against 68.7 KB on `v4.40a.11.01`, accepted by the operator. It holds flat, so this is a lower level and not a leak. Details: "Known gaps".
- **Assets (68):** 28 ESP32 application `.bin` plus 28 `.autoupdate` files, the three nRF52 boards as `.uf2` and DFU `.zip`, and six support files.

**New in `v4.40a.11.06`**

**Displays and characters**

- **National characters on every display** (CHARS-01, upstream #1249, idea by sp2ong in #1221).
  - E290, Wireless Paper and E213 fonts carry Polish and German letters; E290 also French, Spanish and Portuguese. T-Deck has Latin fonts.
  - A display that lacks a letter folds it (`ä` to `ae`, `ł` to `l`, `€` to `EUR`, emoji to `?`); nothing printable is dropped any more.
  - T-Deck input now caps the message in bytes, so a long UTF-8 text is no longer cut in the middle of a letter (TD-25). Latin-2 on the OLED fonts stays folded by decision (CHARS-02).
- **Boot screens and the web logo show MeshCom 4.4** (BOOT-01).

**Sensors, battery and telemetry**

- **UV and wind sensors on ESP32** (WX-01, upstream #1251): optional LTR390 and reed anemometer, as telemetry values `uvindex`, `wind` and `gust`, off by default.
- **Battery charge state on PMU boards** (BAT-04, upstream #1250): charging, full, discharging or absent, plus current where the PMU measures it (AXP192 only). Over BLE in a new `IS2` register.
- **Own `T#` telemetry goes on air again** without the soft-serial app (TLM-03).
  - Cause: since upstream `v4.34x.05.16` the periodic timer asked for the soft-serial app only.

**Web GUI**

- **Web password on the page** (WEB-PWD-01): set, change and clear it on Setup. A forgotten password still needs `--webpwd none` on the console.
- **Live Pins page:** board LED, charge LED and MCP23017 pins, refreshed every 5 s while open. An input pin or bad port now answers 422 instead of a false success (WEB-PIN-01).
- **Board LED off, flash or steady,** kept across reboots (WEB-LED-01).
- **Auto Update install plan** on Setup and Info: delay, weekday, time. It is a notice only; automatic install stays off.
- **Smaller and tidier:** CSS and JS are served compressed, dark mode and accessibility fixes (WEB-DARK-01, WEB-DARK-02, WEB-A11Y-01), Firmware Update card aligned (WEB-GRID-01), unique field ids (WEB-DUP-01).

**Auto Update**

- **T-Beam no longer refuses Check now and Download after web use** (AU-23).
  - Cause: closed web sockets held memory for two minutes, and the job's own stack could split the big memory block.
  - Now: on a refusal the job clears those sockets, reads the gate again and, on a split heap, restarts once.
- **The update image is checked more strictly before handover,** with a battery floor on apply and a staging gate.
- **Check time stamps use the node clock** (AU-22). The update button reads Download, not Install.

**Network and gateway**

- **EXTUDP peer changes take effect at once** on console and web (EXT-PEER-01). Accepted: a RAK cannot resolve hostnames, so a hostname peer now leaves EXTUDP off in both directions, with one log line. Before, it still received but sent to the old address. Set `--extudpip` to a dotted IP.
- **EXTUDP can answer register queries** (`{"type":"reg","q":"SN"}`): read-only, secrets filtered, only to the configured peer, one per second.
- **Messages are held during a server outage:** up to 20 minutes, text only, 1 KB on classic ESP32, 6 KB on S3 and RAK, replayed with the same id (`--udphold`).
- **Gateway stability:** UDP drain, server name resolved again, EXTUDP name lookup no longer blocks.
- **Net console:** handshake deadline and rate-limited accept errors.

**RAK4631 and nRF52**

- **A pin setting can no longer brick a RAK** (RAK-PIN-01).
  - Cause: `--button gpio 1` took the 32 kHz crystal pin, the node hung in its first delay, and a reflash kept it.
  - Now: crystal and reset pins are refused at the console and repaired at load.
- **Ethernet is a build flag per board,** off on T114 and T-Echo, where `--gateway on` is refused.
- **Secrets are masked in the BLE settings path** (QA-NET-02). See "Known gaps": that path does not exist on the air (BLE-SET-01).

**T-Deck**

- **BLE and WiFi header icons toggle the radio,** stay across reboots and follow the switch (TD-30, TD-33). The Path column wraps long paths, Setup field padding fixed (TD-31).
- **T-Deck Pro:** a destination of 1 to 9 characters is a DM, an invalid one is refused and never sent as a broadcast (TD-26). Also TD-27 to TD-29 and TD-32.

**Stability and mesh**

- **A mailbox node no longer keeps re-sending a direct message for hours** (SNF-ECHO-01, ESP32-S3 and nRF52 nodes with a mailbox switched on, upstream PR [#1257](https://github.com/icssw-org/MeshCom-Firmware/pull/1257)).
  - Cause: the node's own delivery came back through another gateway and looked like a new message. That restarted the hold time and skipped the pause, so the message never expired.
  - Now: a copy that arrives after delivery began changes nothing, the delivery's id enters the duplicate check, and a frame whose path holds the node's own call is not stored.
  - Unchanged: the limits themselves. A message nobody acknowledges still goes out up to 9 times, then at most once per hour until the 24-hour hold ends.
- **Mesh:** the echo scan runs only after decoding, `{SET}` saves are rate limited, special calls are handled as source (QA-RX-03).
- **Stability:** BLE callbacks no longer log on the host task, less `String` churn on hot paths, safe argument copies in commands, cleared RX copy tail (BL-02).
- **Smaller builds:** no exceptions, debug level 0, unused T-Deck widgets and fonts dropped, table-driven web settings, shared code for hashing and clock sync.
- **Also:** BMP390 guard fixed, battery and queue details (BAT-05, TXP-02), time zone and sensor fixes (TZ-02, SENS-03), CAD timing log (CSMA-04), OLED and T-Deck bench screenshots.

</details>

<details>
<summary><strong><code>v4.40a.11.01</code></strong> — remote Auto Update channel switch, ping target lock, own beacons at priority 2, receive-silence logging</summary>

- **Remote management can switch the Auto Update channel** (fork, flag builds only, RM-UPDCHAN, RM1 `upd chan prod|dev`).
  - Use: an authenticated `RM1` DM `upd chan dev` or `upd chan prod` sets the channel; answers are `ok chan <x>`, `err aubusy` (a check or download runs, or a remote `upd go` is armed) and `err unsupported`.
  - Console `--updchan`, `/setparam updchan` and the remote web page use the same setter. A switch clears the last check result, keeps a staged image and starts no check.
  - Fixed on the way: after a console or web switch the stale "update available" line stayed; a console switch during a check now answers `[ERR];updchan;busy`.
  - The remote web page shows the active channel as selected (it looked unavailable before) and asks for confirmation before a switch.
  - Builds without the `dev` channel refuse the command with `err blocked`; remote management itself stays off unless enabled with a password.
  - Background: [`docs/campaign-rm1-updchan.md`](https://github.com/DK5EN/MeshCom-Firmware/blob/v4.40a.11.01/docs/campaign-rm1-updchan.md).
- **The ping target must be a callsign** (fork, LRF item 1, every board).
  - Cause: a group, `*`, junk or a malformed value could be stored by a JSON import, a BLE settings write or an older build, and then pinged every interval. A group ping drew ACKs from every gateway: in the 2026-10-31 log analysis 97.9 % of all ACK forwards in one cluster belonged to such pings.
  - Now: groups, special targets, the node's own call and leading-zero SSIDs are refused by the console setter (with the reason), the nRF52 BLE write, boot-time clean-up, the ping timer and a manual `{ping}` text. A refused ping does not use up `pingcount`.
  - Background: [`docs/campaign-logreport-fixes-20261101.md`](https://github.com/DK5EN/MeshCom-Firmware/blob/v4.40a.11.01/docs/campaign-logreport-fixes-20261101.md).
- **A node's own position, weather and HEY reports go out with the priority of an own group message** (fork, LRF item 2, every board).
  - Cause: own beacons had the low priority of relayed beacons and starved at busy nodes.
  - Now: own beacons are priority 2; relayed beacons stay at 4/5. Expiry times by frame type are unchanged (own position 120 s, own HEY 180 s).
- **Receive-silence logging for field diagnosis** (fork, LRF item 5, ESP32 and nRF52; no change in radio behaviour).
  - `--loradebug on` prints `RX_SILENCE` snapshots (chip mode, IRQ flags, device errors, instantaneous RSSI) after 60 s without a reception, and `RX_SILENCE_END` with what ended it and the ages of the last CAD, own TX and RX restart.
  - The RX restart line gains `mode_before=`; `--info` shows `RXSIL` counters (silences, longest, total). Counters run always; chip reads and prints only under `--loradebug`.
  - Purpose: tell a stuck receiver chip from a quiet channel on nodes that go deaf (OE3XIA-12 in the 24-h analysis).
- **`--gateway lab <host[:port]>` for a lab server** (fork, developers).
  - A gateway can register at a lab hub (code `LB`, new setting `node_gwlab`) instead of the public server. ESP32 takes a host name or IPv4, nRF52 IPv4 only; an unusable lab falls back to `OE` with a logged reason.
  - It is not offered in the web dropdown, the BLE list or `--gateway srv`. `--gateway srv OE` restores the normal server. The setting reboots the node.
- **Vision Master E290 OTP image: no periodic full refresh by default** (fork, `vision-master-e290-otp`).
  - Testing on panels marked `FPC-7519revb` showed no ghosting with partial refresh alone, so the full refresh every 10 updates is off (`E290_FULL_EVERY=0`). `-D E290_FULL_EVERY=N` brings it back.

</details>

Fork releases `v4.40a.10.11` to `v4.40a.10.30`: [`docs/archive/release-notes-fork-202610.md`](https://github.com/DK5EN/MeshCom-Firmware/blob/v4.40a.11.25/docs/archive/release-notes-fork-202610.md).

Full list of differences from upstream: [`docs/fork-dev-vs-upstream-20261018.md`](https://github.com/DK5EN/MeshCom-Firmware/blob/v4.40a.11.22/docs/fork-dev-vs-upstream-20261018.md) (state of 2026-10-18).

## What changed on the air: shared with older official releases

<details>
<summary>Shared with the official <code>v4.40a.11.07</code>: fork behaviour merged upstream in #1247 and #1257</summary>

- **Own position, weather and HEY reports leave the queue sooner** at a busy node: priority 2 instead of 4/5. Expect these beacons to win against relayed traffic; expiry times are unchanged.
- **No more pings to groups or special targets:** a stored non-callsign ping target is cleared at boot. Fewer ACK floods from gateways answering group pings.
- **Receive-silence logging** reads the radio chip only under `--loradebug`.
- **Since `v4.40a.10.30`:** gateways upload HEY reports with their own call (server side, not LoRa), and a relay skips a frame whose path is already too long for its own call (more than 119 characters, log `pathfull`).
- **Mailbox nodes send less** (mailbox switched on, off by default): the node's own returning delivery no longer restarts its delivery. Frame format and length are unchanged.

</details>

<details>
<summary>Shared with the official <code>v4.40a.10.28</code>: fork behaviour merged upstream in #1238 (compared with <code>v4.40a.spserver</code>)</summary>

- **Nothing new on LoRa by default.** STOR and remote management are off. Auto Update is a daily Internet check over WiFi, never on LoRa.
- **Every release node relays with `--nbrrelay on`** and cannot switch it off. Relays are cancelled when every neighbour is served; expect fewer redundant copies and shorter queues. Field evidence so far: one gateway (`DK5EN-98`).
- **Own group texts go out at least once:** another gateway's server copy no longer cancels an own text before its first transmission. Expect more own texts on air from gateways near other gateways.
- **ESP32 nodes on WiFi ping their WiFi gateway** (3 echoes every 30 s, local network only, never on LoRa).
- **Fewer own retries and copies:** echoed group texts cancel their queued copy once it was sent, heard or acknowledged texts stop retrying, no retries during QRT, and a gateway no longer re-sends its own message when the server reflects it.
- **Stale frames leave the queue:** relayed frames after 300 s, positions after 120 s, ACKs after 90 s; time beacons older than 150 s are not sent or relayed at all. A newer HEY, position or time beacon replaces its queued twin.
- **Gateways send fewer server copies:** a server frame already heard on LoRa is not transmitted again.
- **Old frames wait less:** a priority 1-3 frame queued for 20 s (60 s) goes out after a short (rapid) hold, so a busy node no longer stalls for minutes.
- **QRT ends earlier** (queue below 16, one QRV); a full queue answers with a refusal at any depth.
- **`{SET}` over LoRa sets the text hop only** (1..6). Changed `--pingtime`/`--pingmax`, `--nbrreport` or `--shortpath` go back to the fixed value.
- **Gateways with server code SP** connect to `sp.meshcom.pl` (same address as before).
- **A factory-fresh T-Beam** runs GPS and no TRACK beaconing; configured T-Beams are unchanged.
- **ESP32 boards with GPS send a filtered position:** a still node stays on one grid cell; a moving node follows a smoothed track.
- **Remote management** (if enabled with a password): a LoRa DM to the own call starting with `RM1 ` is a command; a gateway uploads its own HEY echoes and RM1 messages to the server.

</details>

## Bench results of earlier releases

<details>
<summary>Bench results of earlier releases (unchanged code since)</summary>

**`v4.40a.11.28`:**

- **Host suite:** `tools/regression.sh --stage 1,2` PASS on the release tree (2026-11-28): 4,486 Unity test cases in 143 native environments (one skipped), the golden selftest (48 commands), five board link builds, 1,857 pytest cases plus the Node, nbrlog and tool self-test suites. The scan fix has a test that fails on the old code.
- **Build:** CI builds all shipped environments from the tagged tree; the 28 `.autoupdate` files are re-inflated byte-exact after download. The T-Beam release image was built locally from the same tree.
- **Idle heap on the T-Beam release image (`DK5EN-92`), 2026-11-28:** 63,256 B free at idle, -760 B against the baseline of 64,016 B (limit 3,072 B below): pass.
- **Spectrum scan, 2026-11-28:** `DK5EN-1` (Heltec V3) three scans in a row, each about 1.9 s with the spectrum drawn; `DK5EN-14` (T-Deck Plus) two. Afterwards `DK5EN-1` sent a group 9999 text at 2 dBm (heard by `DK5EN-98` at -36 dBm) and kept receiving `DK5EN-90` and `DK5EN-98`.
- **Everything else** is unchanged from `v4.40a.11.27`; its soak and web checks are under "Bench results of earlier releases".
- **Still pending:** `--webhost` through a real port forward, a real server outage with the new hold memory, heap of the web request buffer on a running node.

**`v4.40a.11.27`:**

- **Host suite:** `tools/regression.sh --stage 1,2` PASS on the release tree (2026-11-28): 4,485 Unity test cases in 143 native environments (one skipped), the golden selftest (48 commands), five board link builds, 1,857 pytest cases plus the Node, nbrlog and tool self-test suites. The new web, UDP, Bluetooth and parser code is checked by differential tests against frozen copies of the old code (1,247 recorded web requests in four login states, 111,884 UDP frame pairs, 93,781 ACK frames) and by bounded proofs run on 2026-11-27.
- **Build:** CI builds all shipped environments from the tagged tree; the 28 `.autoupdate` files are re-inflated byte-exact after download. The T-Beam release image was built locally from the same tree.
- **Idle heap on the T-Beam release image (`DK5EN-92`), 2026-11-28:** 64,076 B free at idle, 60 B above the baseline of 64,016 B (limit 3,072 B below): pass.
- **Soak, 2026-11-27 23:47 to 2026-11-28 09:10 (9.4 hours)** on the images of `3a60b512` (the release without the `TT` server row and the version stamp): production gateway `DK5EN-98` (Heltec V3), `DK5EN-90` (RAK4631, gateway over Ethernet), `DK5EN-14` (T-Deck Plus), `DK5EN-92` (T-Beam).
  - No restart on any node, no failed transmission, no queue drop; the gateway hold never lacked memory.
  - The operator's phone stayed connected to `DK5EN-98` over Bluetooth all night: no disconnect, no error counter.
  - The nightly Auto Update check ran once on each ESP32 node without a memory failure or restart.
  - Greetings typed on the phone went over Bluetooth into `DK5EN-98`, at once to the server over UDP and out on LoRa; the three other nodes heard them, and all four DMs were acknowledged within 0.9-1.6 s.
  - Free memory flat on `DK5EN-98` (96-100 KB) and `DK5EN-90`; on the T-Deck Plus it followed the number of chat messages on screen.
- **Web checks, 2026-11-27,** on `DK5EN-14`, `DK5EN-92` and `DK5EN-90`: every page 200 (the mailbox page 404 on the T-Beam, where it is not built), unknown path and unknown page 404, POST to `/getparam/` 405, scan without `X-MC` 403. A config import on `DK5EN-14` answered after 0.27 s, rebooted, and kept call, frequency and power.
- **Spectrum scan, 2026-11-27, `DK5EN-14` (T-Deck Plus):** the scan ends cleanly with "The scan timed out" and RX and TX work afterwards; the chip never finishes a scan step on this board (see "Known gaps").
- **Production gateway:** `DK5EN-98` runs the image of `3a60b512` since 2026-11-27 (OTA), settings unchanged.
- **Still pending:** `--webhost` through a real port forward, a real server outage with the new hold memory, heap of the web request buffer on a running node.

**`v4.40a.11.25`:**

- **Host suite:** `tools/regression.sh --stage 1,2` PASS on the tagged tree (2026-11-25): 4,237 Unity test cases in 129 native environments (one skipped), the golden selftest (48 commands), five board link builds, 1,842 pytest cases plus the Node, nbrlog and tool self-test suites. The new Auto Update buffer size, the `hmac_connect.py` fixes and the INA226 calibration each have tests that fail on the old code.
- **Build:** all 36 board environments built from the release candidate on 2026-11-24 (35 green; `esp32-external-radio` needs its own build overlay and is not shipped); all 33 shipped environments again on 2026-11-25 before the #1321 merge, and after it the five board builds of the host gate. CI builds all shipped environments from the tagged tree; the 28 `.autoupdate` files are re-inflated byte-exact after download.
- **Auto Update, bench 2026-11-24** (release-candidate images, check and download with staging, never installed): DK5EN-1 Heltec V3, DK5EN-92 T-Beam v1.2, DK5EN-14 T-Deck Plus, numbers under "New in". Night 2026-11-24/25, three runs per board three hours apart (19:26 to 01:49, uptime up to 6.5 hours): 9 of 9 downloads staged, no restart, no refusal. DK5EN-1 10.9 to 11.4 s, lowest free memory after a run 21,260 bytes; DK5EN-92 13.6 to 13.7 s, 11,700 bytes, the image check ran in place on the first run and was moved to the check start at install on runs two and three (AU-30, memory short after the download); DK5EN-14 20.6 to 22.0 s, 23,444 bytes. Production gateway DK5EN-98 on the release candidate: no restart for 15.8 hours (2026-11-24 15:38 to 2026-11-25 07:28), free memory steady at 100 to 104 KB, no failed transmission.
- **Idle heap on the T-Beam release image (`DK5EN-92`), 2026-11-25:** 64,440 B free at idle, 424 B above the baseline of 64,016 B (limit 3,072 B below): pass.
- **Sync word, bench 2026-11-24:** RAK4631 with the old and the new value against Heltec V3, T-Deck Plus and T-Beam, both directions, at 2 and -9 dBm; TRACK on and off. Result: [`docs/syncword-ab-bench-20261124.md`](docs/syncword-ab-bench-20261124.md).
- **Gateway and remote management, bench 2026-11-24:** message hold in a simulated server outage on DK5EN-1 (held, replayed once with the same id); Extern-UDP register query on DK5EN-92 (16 registers, no secret, rate limit); RM1 `pins`, `gpio`, `txq`, `mbox`, `maxhop` over LoRa from DK5EN-92 to DK5EN-1, refusals for the button pin and without the GPIO master switch.
- **Production gateway:** `DK5EN-98` runs the release candidate since 2026-11-24 15:38 (OTA), settings unchanged.
- **Not on a node:** INA226 calibration and the WX table (no sensor on the bench), and most wave-3 fixes listed under "Not on our bench" below.

**`v4.40a.11.22`:**

- **Host suite:** `tools/regression.sh --stage 1,2` PASS on the tagged tree: 4012 Unity test cases in 116 native environments, plus the golden selftest and 1632 host tool tests. The Ethernet fix, the AppLink socket rules and the AppLink memory rule each have tests that fail on the old code.
- **Build:** all 36 board environments built from the AppLink merge on 2026-11-21 (35 green; `esp32-external-radio` needs its own build overlay and is not shipped); after the last code change T-Beam, Heltec V3 and RAK4631. CI builds all shipped environments from the tagged tree; the 28 `.autoupdate` files are re-inflated byte-exact after download.
- **Review:** the AppLink merge, its socket fix and the memory change each passed an independent review before commit.
- **Idle heap on the T-Beam release image (`DK5EN-92`), 2026-11-21:** 65,860 B free at idle with BLE up, 1,844 B above the baseline of 64,016 B. The first image of this release failed this check (3,360 B below): AppLink held 5.4 kB of static RAM even when off. Since then AppLink takes its memory from the heap only while it is on; its static share on the T-Beam is 112 B.
- **Bench 2026-11-21:** Ethernet chip reset on `DK5EN-90` (RAK4631, INSTRUMENT image) three times; AppLink on `DK5EN-1` (Heltec V3, WiFi) and `DK5EN-90`, including a chip reset with a session up. Identity guard ok, 2 dBm.
- **Production gateway:** `DK5EN-98` runs `v4.40a.11.20`; it does not run this release yet.
- **Smoke test after the memory change, 2026-11-21:** release-candidate images on `DK5EN-1` and `DK5EN-90`; AppLink on, login, off, on, login again on both.
- **Not on a node:** the dash commands, the unsigned pong id and the navigation buttons.

**`v4.40a.11.21`:**

- **Host suite:** `tools/regression.sh --stage 1,2` PASS on the tagged tree: 3900 Unity test cases in 111 native environments, plus the golden selftest and the host tool suites. The Auto Update fix has a test that failed on the old code; the W/S fix has eight pins that fail on the old source.
- **Build:** CI builds all environments from the tagged tree; the 28 `.autoupdate` files are re-inflated byte-exact after download. Heltec V3 built locally after the last code change.
- **Review:** the Auto Update fix and the W/S fix each passed an independent review before commit.
- **Idle heap on the T-Beam release image (`DK5EN-92`):** not run, waived by the operator. The APRS-IS client allocates nothing while it is off.
- **Production gateway:** `DK5EN-98` runs `v4.40a.11.20` since 2026-11-21 by Auto Update from the web page, operator OK; the gateway reconnected after the reboot. It does not run this release yet.
- **Not on a node:** the downgrade case, a TRACK beacon from west or south, and APRS-IS weather.

**`v4.40a.11.20`:**

- **Host suite:** `tools/regression.sh --stage 1,2` PASS on `fork-dev` `938f0031`: 3871 Unity test cases in 110 native environments, plus the golden selftest and the host tool suites. Most fixes of this release have a test that failed on the old code.
- **Build:** RAK4631, Heltec V3, T114, T-Echo, T-Deck and T-Beam build green on `938f0031`. CI builds all environments from the tagged tree; the 28 `.autoupdate` files are re-inflated byte-exact after download.
- **Idle heap on the T-Beam release image (`DK5EN-92`):** not run for this release. The T-Beam was not reachable on the bench, and the operator waived the check. The `wsParams` table moved to flash in this release, which frees about 1 KB on every ESP32 board.
- **F-2 bench 2026-11-16** on `DK5EN-1`, `DK5EN-90` and `DK5EN-92` with an INSTRUMENT image of `dc08974f`, identity guard ok, 2 dBm:
  - **RM reply on a full ring:** the reply evicted the oldest ACK, sender `ok` after 15.2 s (was `noanswer` after 171 s).
  - **Clock:** `DK5EN-1` held 4 beacons and stayed within 1.71 s for 60 min; `DK5EN-92` held 6 of 6 beacons by NTP rank.
  - **BLE:** the scan on `DK5EN-90` shows F0A0 only in the advertising packet.
  - **Web assets, second browser:** Firefox 160 with a fresh profile on the RAK; an ESP32 confirmed by the operator.
- **B-1 bench 2026-11-15** on bulk images of `f64ea131` and `afaa2f40` (`DK5EN-1`, `DK5EN-14`, `DK5EN-90`, `DK5EN-92`, 2 dBm):
  - **Safeboot:** `bootloader.bin` refused with `why;desc` after the SB-06-DESC fix (`DK5EN-92`).
  - **ping and nRF52 budget:** PING-NRF-01, PING-STOP-01, PING-HOLD-02 and TRACK-PING-01 PASS on `DK5EN-1` and `DK5EN-90`.
  - **Mock server:** RM-DUP-01 PASS (one strike per junk frame), CSMA-01 14 of 14, server path Heltec to RAK.
  - **BLE:** BLE-SET-01 with the phone app and NRF-BLEDFU with nRF Connect on `DK5EN-90`.
  - **Web and T-Deck (operator):** web password set, change and delete, dark mode on every page, chat text sizes, tab cap, backlight, header icons, boot screen.
  - **T-Beam:** 3 s press to deep sleep and wake by button (operator, `DK5EN-92`).
  - **Night clock run** (2 h): the node clock held, no step back below -5 s; the scatter of LoRa beacons led to CET-SCATTER-01.
- **T-Deck bench 2026-11-16** on `DK5EN-14`: TD-THEME-01 on every tab in light and dark by screenshot, TD-34 `--disptest square 8` and TD-LOCK-01 PASS, SKY/TEXT tabs by screenshot.
- **Web PR bench 2026-11-19** on `DK5EN-1` and `DK5EN-90`: WEB-LOAD-01 and WEB-NAV-01 found and fixed, then cold-cache PASS in Safari and Chrome (operator).
- **Production gateway:** `DK5EN-98` runs `029eb2f5` (this release without RAM-WSP-01) since 2026-11-19 15:35 CET by OTA, operator OK; the gateway reconnected after the flash. Earlier, `aa8e1b45` ran 14.2 h there for ACK-AGE-01.
- **Still pending, to be filled in after the tag:**
  - **Release image smoke test** on the bench nodes and the CI asset check (68 assets, 28 `.autoupdate`).
  - **RAM-WSP-01** has only build measurements and the host gate; no node runs it yet.

**`v4.40a.11.08`:**

- **Host suite:** 3765 Unity test cases in 107 host envs and 1593 pytest cases, all green, plus the golden selftest, nRF52 board links and the host tool suites.
- **Bench 2026-11-08** on INSTRUMENT builds of that day (not the release images), on `DK5EN-1`, `DK5EN-92`, `DK5EN-14` and `DK5EN-90`:
  - **Clock:** drawn every second; a free-running clock held +0.1 s over 2 h; one OLED frame takes 3.8 % of loop time (limit 5 %).
  - **Stale `{CET}` beacons:** backward steps up to -116 s on three nodes before the fix; with the guard every set over 1 h stayed within 0.8 s (Heltec V3 and T-Beam).
  - **Ping frames:** held 10 s; longest clock gap 16 s on `DK5EN-1`, was 158 s.
  - **nRF52 CAD age:** 60-97 ms before the fix, 1-2 ms after (`DK5EN-90`); CAD to send 2-3 ms, was 63.5 ms.
  - **T-Deck theme:** dark, light and auto seen on the device; the green sent bubble seen with its ACK. Web setup page reviewed by the operator in Chrome and Safari.
- **Idle heap, T-Beam release image:** 65024 B free at 600 s with BLE up, 1008 B above the baseline of 64016 B (the gate allows 3072 B).

**`v4.40a.11.06`:**

- **Host suite:** 3607 test cases in 101 native environments, all green, plus the golden selftest, nRF52 board links and the host tool suites (pytest 1503, web GUI, web flasher).
- **Build:** CI builds all environments from the tagged tree; the 28 `.autoupdate` files are re-inflated byte-exact after download.
- **Test image:** the bench and soak below ran on the CI build of `44075ef3`. The release adds a one-line Setup layout fix, the mailbox fix (SNF-ECHO-01) and the `FLASH_VERSION` stamp; the release images get a smoke test on the four nodes. The soak did not cover the mailbox fix.
- **Mailbox fix, benched on a Heltec V3 (2026-11-06), before and after, on local builds:** returning copies injected through the real receive path at 2 dBm. Before, a copy counted as a refresh and put the slot back to held. After, the refresh count stays put and the delivery continues.
- **Soak, 1 hour (2026-11-06):** T-Beam, Heltec V3, T-Deck Plus, RAK4631: no reboot. T-Beam flat within 112 B over the last 40 minutes at 64016 B, new baseline; the gate allows 3072 B.
- **Benched on those images (2026-11-06):**
  - Web GUI: every page on RAK4631, T-Beam and T-Deck Plus in Chrome, no console errors. Layout fix seen on a T-Deck Plus.
  - Update safety: six manipulated `.autoupdate` uploads refused on a T-Beam, each with its reason, clean upload recovered the node; Safeboot page in Chrome on a T-Deck Plus.
  - EXTUDP peer change on all four boards, also during a WiFi drop on a T-Deck Plus.
  - Slow client on a T-Beam at 2.5 s reply delay: no reboot.
  - Remote management round trip Heltec V3 to T-Beam, 4 of 4 replies verified, relayed by a gateway over the server.
  - Ethernet on a RAK4631: 20 inbound EXTUDP datagrams at 0.5 s and 1.2 s, no reset.
  - Phone (operator): DM and ACK on T-Beam and RAK4631, reconnect without pairing; with a phone held the T-Beam offers "Pause Bluetooth and check", the check ends well and BLE returns.
- **Benched on earlier images the same day:** reserved RAK pin refused, hold ring with one simulated outage, 60 of 60 T-Beam pages complete, OLED screenshots, 0 % RX loss on a T-Beam under web load.

**`v4.40a.11.01`:**

- **Host suite:** 3262 test cases in 85 native environments, all green, plus the golden selftest (48 commands), nRF52 board links and the host tool suites (pytest 1473, web GUI, web flasher). New: suites for the ping target, the receive-silence tracker, the remote channel switch and the lab gateway.
- **Build:** CI builds all 33 environments from the tagged tree; the 28 `.autoupdate` files are re-inflated byte-exact after download (checked on the published assets).
- **Idle heap on T-Beam v1.2 (`DK5EN-92`):** 68688 B against the 69332 B baseline (-644 B, the gate allows 3072 B), measured 2026-11-01 as the 600 s STAT heap with Bluetooth up on a local build of this commit.
- **Benched for this release (2026-10-31 and 11-01):**
  - Remote channel switch (RM1 `upd chan`): T-Beam `DK5EN-92` to Heltec V3 `DK5EN-1` over LoRa and over the 2323 console, both on the fix commit; the remote web page checked in Chrome on `DK5EN-92`.
  - Ping target: refusals of group, special, own-call and malformed targets at the console setter on `DK5EN-1`.
  - Receive-silence logging: nRF52 on RAK4631 `DK5EN-90`; ESP32 on Heltec V3 `DK5EN-1` for 18 minutes at 2 dBm (six snapshots, six end lines, 178 timed RX restarts all in receive mode, no reset). On the bench a silence is a quiet channel, not a deaf chip.
- **Host-tested only:** own beacons at priority 2 (queue order, expiry), boot-time clean-up of a stored ping target, the lab gateway, the E290 refresh default (built only, no E290 on our bench).

- **`v4.40a.10.30` (2026-10-30):**
  - Web login on Heltec V3 (`DK5EN-1`, USB): 19 of 19 HTTP checks including the login block, plus Chrome (Enter, focus, wrong-password message, logout). On the gateway `DK5EN-98` (over the air): 17 of 17 plus Chrome.
  - Extern-UDP echo on Heltec V3 (`DK5EN-1`): a JSON message to UDP 1799 shows once as an own message in the web chat.
  - HEY upload on the gateway `DK5EN-98` in the field since 2026-10-30 17:22: `DL2JA-2,DK5EN-98` published on the INTERLINK feed, link drawn on the map, publish rate unchanged.
- **`v4.40a.10.25` (2026-10-25):**
  - **Idle heap on T-Beam v1.2 (`DK5EN-92`):** 68728 B against the 69332 B baseline (-604 B, the gate allows 3072 B).
    - A first build of the WiFi watchdog with its own ping task measured 63884 B and failed the gate; the release ships the probe without a task.
  - **Benched for this release (2026-10-25):**
    - Own group text fix on Heltec V3 (`DK5EN-1`) and RAK4631 (`DK5EN-90`), same setup before and after: without the fix 6 of 10 own texts released before their first transmission, with it 0 of 20; 20 of 20 sent, 19 exactly once (one repeat of a text nobody heard, by design).
    - WiFi watchdog on T-Deck Plus (`DK5EN-14`), final probe: internal memory starved until the IP path hung (588 B free), memory released, the path stayed dead; the watchdog reconnected after 3 failed rounds, outage 2 min 0 s, no reboot (before the fix: no recovery in 20 min).
    - The probe gets answers from a real access point: `[WIFI];probe;armed` 60 s after boot on T-Beam v1.2 and T-Deck Plus.
    - T-Deck memory on `DK5EN-14`: 400 messages in one tab plateau at 41.6 KB free (before: hang at about 250). 20 groups round robin hold 16 tabs with 0 lost pings; 500 messages in 5 groups keep 41.0-61.9 KB free, no failed allocation.
  - **Host-tested only:** the app settings from #1237 (builds and the host suite only, not tried with the McApp phone app), the mailbox fix (SNF-ACK-01: 9 new cases, each failing against the unfixed code), the day/night backlight (TD-23: no hardware test yet), the watchdog on any board except the T-Deck Plus, and the watchdog's network reset and reboot stages.
- **`v4.40a.10.24` (2026-10-24):**
  - Auto Update check on Heltec V3 (`DK5EN-1`) with the AU-21 code: the check passes, no allocation failure, `--info` shows the heap line.
  - TRK-03 on T-Beam v1.2 (`DK5EN-92`): erased and reflashed, the bug confirmed (TRACK on, GPS off on first boot); the fix is covered by a regression test that fails on the old value.
  - Host-tested only: the tracker display-buffer release and re-acquire, the TRK-03 fix itself, the remote-management repeat stop. Idle heap gate skipped (operator decision).
- **`v4.40a.10.23` (2026-10-23/24):**
  - Transmit queue on Heltec V3 (`DK5EN-1`), RAK4631 (`DK5EN-90`) and T-Beam v1.2 (`DK5EN-92`): gauge and legend, ACK path, three DM retries in one slot on ESP32 and nRF52, time-beacon age gate and replacement at a gateway fed by a mock server.
  - Call blocklist on `DK5EN-1`, `DK5EN-90`, `DK5EN-92`.
  - AU-19/AU-20: 100 BLE pauses on T-Beam v1.2 without a panic, no leaked timer; AU-18: three update checks on the release build, no allocation failure.
  - WEB-RX-01 on `DK5EN-1`: 0 of 44 packets lost during web stalls (was up to 16). RX-DEAF-01 forced on `DK5EN-92`: flag cleared within 1 s, reception continuous.
  - GWRX-01 on ESP32 and nRF52; GWACK-01 28 of 28 ACK pairs with one id.
  - The release code runs on all five of our nodes, including the production gateway `DK5EN-98`, since 2026-10-24 16:20.
- **`v4.40a.10.22` (2026-10-22):** server-link warning fix on Heltec V3 (`DK5EN-1`): with 13 stray datagrams during 130 s of server silence no warning without the fix; with it the first after 59 s. Idle heap 69068 B.
- **`v4.40a.10.21` (2026-10-19):**
  - `--id` and the marker on T-Deck Plus (`DK5EN-14`), Heltec V3 (`DK5EN-1`), T-Beam v1.2 (`DK5EN-92`, alias 12 resolves to `ttgo_tbeam`) and RAK4631 (`DK5EN-90`). Bench builds of the release code.
  - Safeboot v3 on T-Beam v1.2 (UART) and T-Deck Plus (native USB): marker at boot, `--id` and `--info` answered, settings kept.
  - Web flasher (local copy, Chrome on macOS): detection right on all four boards. "Aus dem Flash lesen" names T-Deck Plus and T-Beam, also silent in ROM mode, and the restart returns to the application. Flash read in 1.0-1.3 s. RAK4631 detected via `--id` (no flash read on nRF52).
- **`v4.40a.10.20` (2026-10-19):**
  - Web send buffer: the `TASK_WDT` reboot reproduced on Heltec V3 without the fix. With it no reboot on Heltec V3, T-Beam v1.2, T-Deck Plus and RAK4631 at 2.5 s and 1.2 s reply delays; pages cut by `stall`/`budget` as designed. Without delay all 14 pages complete (main page 94 kB in 501 ms).
  - "WEBServer stopped" fix and NVS line: host tests and board builds only.
  - T-Beam 1W Safeboot fix reproduced on T-Deck Plus (same chip family, bootloader swapped): DIO showed the field symptoms; QIO came up and returned to the application; the guard refused DIO on every path, settings intact.
- **`v4.40a.10.19` (2026-10-18):**
  - Heap on T-Beam v1.2: idle 69332 B with BLE up; free heap at the update check 86276-86576 B (was 76.3-81.5 KB).
  - Setting lock refused on Heltec V3 and RAK4631; on `DK5EN-98` NBRRELAY is on after the flash.
  - LEDs and `--info` LED lines on `DK5EN-1`, `DK5EN-90`, `DK5EN-92`; T-Deck Plus shows "not fitted".
  - Auto Update web row in Chrome on Heltec V3, T-Deck Plus and T-Beam: every state, a full install through Safeboot and back, a corrupt stream shows "Install failed". BLE guard: 20 forced cycles without a reset.
  - Queue work: host tests and board builds only (operator decision); no field capture evaluated yet. Neighbour-page fix: host-tested only.
- **`v4.40a.10.18` (2026-10-17):**
  - GPS filter on Heltec V3 (indoor, strong multipath): 2 h each with `--track off` and `on`, no reboot. The held cell changed 11 times in 2 h against 119 for the raw fix. No drive test.
  - Net console fixes before/after on Heltec V3.
  - RM1 `net`/`upd` over LoRa at 2 dBm, including a real `upd go` through Safeboot and back.
  - `--via` validation: every reject, accept and clear case.
- **`v4.40a.10.17` (2026-10-16/17):**
  - Auto Update on T-Deck Plus: 10 of 10 checks right after reboot pass (internal heap minimum 55.7 KB, was 2.7 KB); a 1.57 MB image staged in 22 s. Control runs on T-Beam v1.2 and Heltec V3.
  - T-Deck reply button checked by hand.
- **`v4.40a.10.16` (2026-10-15/16):**
  - Network matrix on RAK4631 (Ethernet) and Heltec V3 (WiFi): 45 cases per node (3 networks × `auto`/`inet`/`hamnet` × OE/DL/IT/HC/HB). Server choice right in all 90; KEEP, BEAT and NTP in every case with a return path.
  - RAK4631 static IP: a link drop re-applies the static configuration; a stalled second drop escalates to a W5100S reset and recovers in 1.9 s.
- **Earlier:** remote management (2026-10-06/07), Auto Update end to end (2026-10-11), the `v4.40a.10.05`/`10.06` features.

</details>

## Upstream history

- **In the official release `v4.40a.11.14`** (2026-11-14, `upstream/dev` 70ae124d): our PR [#1277](https://github.com/icssw-org/MeshCom-Firmware/pull/1277) with 20 commits. Merged into this tree as `d4384eac`.
  - **Clock and display:** stale `{CET}` beacons, clock line every second, GPS without a fix against NTP, shown time held.
  - **T-Deck:** theme and readable light mode, setup controls, header icons, GPS layout and sky plot, smaller builds.
  - **Boards:** Heltec V4 GNSS, DHT22, T-Deck Pro pins and sky plot.
  - **From others:** DH1FR's T114 pages (#1264 to #1267), INA226 on Heltec (#1272), and the OE1KBC fixes #1274 and #1275 (`BOARD_COUNTRY` default, spectral scan, Info page label). Merged as `f05ead76`, `ac763f66` and `173b1e3c`.
- **Merged in upstream `dev`, not in an official release:** [#1280](https://github.com/icssw-org/MeshCom-Firmware/pull/1280) (ping, `4cfa2ac2`) and [#1281](https://github.com/icssw-org/MeshCom-Firmware/pull/1281) (web GUI, Pins page, GPIO control, board LED, `45f66dc7`), both by oe1kbc on 2026-11-19; [#1269](https://github.com/icssw-org/MeshCom-Firmware/pull/1269) (APRS-IS weather, Mateusz-Krajewski) on 2026-11-20, merged here as `6731af6c`; our [#1284](https://github.com/icssw-org/MeshCom-Firmware/pull/1284) (W/S hemisphere) on 2026-11-21, synced here as `0110fd3c` with the tree unchanged; our [#1285](https://github.com/icssw-org/MeshCom-Firmware/pull/1285) (`REVIEW.md` only) on 2026-11-21, synced as `29d9d65c`. This release carries all of upstream `dev` as of 2026-11-21.
- **Earlier official releases:** `v4.40a.10.28` (2026-10-28) with all fork firmware up to `v4.40a.10.25` as one commit ([#1238](https://github.com/icssw-org/MeshCom-Firmware/pull/1238)), `.autoupdate` assets in the official CI ([#1239](https://github.com/icssw-org/MeshCom-Firmware/pull/1239)) and the E290 OTP image ([#1240](https://github.com/icssw-org/MeshCom-Firmware/pull/1240), sp2ong). Before it `v4.40a.spserver` (2026-10-22) with the gateway server table, network mode and RAK4631 static IP ([#1213](https://github.com/icssw-org/MeshCom-Firmware/pull/1213)), T-Deck reply button and web firmware column (#1214), web send buffer (#1224) and the gateway server-link warning fix (#1233).
- **In the official release `v4.40a.11.07`** (2026-11-08, `upstream/dev` 5d76238b): our PRs [#1247](https://github.com/icssw-org/MeshCom-Firmware/pull/1247) to #1251 (ping target lock, own beacons at priority 2, receive-silence logging, national characters, charge state, UV and wind) and [#1257](https://github.com/icssw-org/MeshCom-Firmware/pull/1257) (mailbox echo), plus OE1KBC's RAK4631 L76K GPS probe (#1259) and the T-Deck Pro / T3 S3 bootloader mapping in `tools/download_meshcom.py` (#1260 to #1262). Merged into this tree as `da76033b`.
- **Merged upstream 2026-10-31** (shipped here since `v4.40a.10.30`, in the official `v4.40a.11.07`): HEY upload names the gateway and path cap ([#1243](https://github.com/icssw-org/MeshCom-Firmware/pull/1243)), Extern-UDP sends in the web chat ([#1244](https://github.com/icssw-org/MeshCom-Firmware/pull/1244)), web login without plain-text password ([#1245](https://github.com/icssw-org/MeshCom-Firmware/pull/1245)).
