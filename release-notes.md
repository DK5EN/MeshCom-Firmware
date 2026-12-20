> [!IMPORTANT]
> **This is not the official MeshCom firmware.** The official firmware is developed and released by the ICSSW team at [icssw-org/MeshCom-Firmware](https://github.com/icssw-org/MeshCom-Firmware) — please use that for normal operation. This fork carries fixes that are on their way upstream.

## What this release is

**`v4.41a.12.21` is an early engineering build. It prepares the next MeshCom advances for testing and is not meant for everyday use.** Install it if you want to help testing and can watch your node.

A node with this release works in the same network as before, with the same messages, app and settings. Your configuration survives the update.

### Action needed

> [!WARNING]
> **Every transmission is now followed by a second, short one** that other nodes ignore. What we need to know is whether this disturbs normal operation.
>
> - Use your node as always and leave the settings as they are.
> - Watch for missed messages, missing acknowledgements, a busier channel, and restarts.
> - Report what you see as an [issue in this fork](https://github.com/DK5EN/MeshCom-Firmware/issues), with callsign, board, time and, if you have one, a log.
> - If your node has to be reliable, for example at a remote site, stay on `v4.41a.12.19` or the official release.

> [!NOTE]
> **Fork firmware expires 90 days after it was built** (IDEE-08). This release was built on 2026-12-20: without an update the node stops LoRa transmission and reception on 2027-03-20. Updating still works after that.

### Key facts

- **Base:** the official `v4.41a.12.20`, plus the fork-only work below. The images are not byte-identical to the official ones.
- **How to tell builds apart:** `--info` prints `...AU env=<board> tag=v4.41a.12.21` and `FLASH_VERSION 20261221`; `--id` ends in `:v4.41a.12.21`.
- **Date in the name:** built and published on 2026-12-20, dated to the next day so that the name does not clash with the official release of the 20th.
- **More inside than described here:** the image contains further experimental parts. They are not finished, may change or disappear, and will be described when they are ready.
- **Configuration:** `FLASH_STRUCT_VERSION` stays at `20260724`, so settings are kept.
- **Safeboot** stays at capability v3.
- **Auto Update channels:** `prod` reads the latest icssw-org release, `dev` (`--updchan dev`) the Latest release of this fork. Mode always `notify`.
- **Assets (73):** 29 ESP32 application `.bin` plus 29 `.autoupdate` files, the four nRF52 boards as `.uf2` and DFU `.zip`, and seven support files. Same list as `v4.41a.12.19`.

## New in `v4.41a.12.21`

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

## What changes on the air

- **More airtime:** every transmission, also a relayed one, is followed by the second one.
- **A short deaf time:** a node cannot receive while it sends the second transmission, for about 0.25 to 1.1 s depending on the length of the message.
- The normal MeshCom frames are unchanged.

## Supported hardware

- **Bench-tested for this release:** Heltec V3, T-Beam and RAK4631 with the images of this release, next to a T-Deck Plus with `v4.41a.12.19` (2026-12-20).
- **Built and shipped, not on our bench for this release:** every other board. On T114, T-Echo and FakeTec the second transmission has never run on real hardware.

## Verification for this release

- **Host tests:** 6,153 cases, 6,152 passed, 1 skipped, plus 3,939 tool tests.
- **Build:** all 35 boards build, and every `.autoupdate` file fits into the update area.
- **Bench (2026-12-20):** four nodes, one of them with `v4.41a.12.19`, relaying through the RAK4631.
  - Between Heltec V3, T-Beam and T-Deck Plus, 12 of 12 direct messages arrived.
  - From and to the RAK4631, 10 of 12 arrived, one of them only after 94 s. Its Ethernet cable was unplugged during the test, which makes it pause for about 3 s at a time.
  - Of four group messages, two reached every node. One missed the RAK4631, and one was still waiting to be sent when the test ended.
- **Update check on the T-Beam:** passed 2 of 2 times.
- **Free memory on the T-Beam at idle:** 58,656 bytes, stable over 15 minutes. That is 5.4 KB below our reference of 2026-11-06.

### Still pending

- **The effect on a busy network:** this is what the release is for.
- **Auto Update from `v4.41a.12.19` to this release** on a classic ESP32 board: calculated from the image sizes, not run before publishing.

## Known gaps, stated plainly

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

## Installing

- **[Web flasher](https://dk5en.github.io/MeshCom-Firmware/flash/)** (recommended): flash over USB from the browser, board detection built in, includes Safeboot v3 and the bootloader.
- **ESP32, manual:** the `.bin` for your board over USB, or over WiFi with `tools/webflash.py` (application only, Safeboot unchanged).
- **nRF52** (`wiscore_rak4631`, `heltec_t114`, `t_echo`, `faketec_v4`): `.uf2` (double-tap reset, copy the file to the volume that appears) or the DFU `.zip` with `adafruit-nrfutil` over serial.
- **`<board>.autoupdate`** files are for Auto Update; no manual handling.

## Upstream

- **In the official `v4.41a.12.20`:** [#1440](https://github.com/icssw-org/MeshCom-Firmware/pull/1440) with the content of `v4.41a.12.19` (issues #1421 to #1434).
- **Not upstream yet:** the work of this release.
- **Fork-only by design:** the `dev` Auto Update channel (built only with `MC_AU_DEV_CHANNEL`), the 90-day limit tied to it, and the INSTRUMENT bench diagnostics (not in release images).

## Earlier fork releases

The notes of `v4.41a.12.19` and every older fork release are in [`docs/release-notes-archive.md`](https://github.com/DK5EN/MeshCom-Firmware/blob/fork-dev/docs/release-notes-archive.md).
