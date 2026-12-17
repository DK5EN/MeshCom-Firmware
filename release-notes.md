> [!IMPORTANT]
> **This is not the official MeshCom firmware.** The official firmware is developed and released by the ICSSW team at [icssw-org/MeshCom-Firmware](https://github.com/icssw-org/MeshCom-Firmware) — please use that for normal operation. This fork carries fixes that are on their way upstream.

## What this release is

**`v4.41a.12.17` brings `/V=` back into the position beacon, so INA226 and gas-sensor telemetry reach APRS-IS again, and makes nodes measure their neighbourhood better: every node sends its neighbour report, gateways say when their server is gone, and group 9 is relayed past gateways. Gateways behind a router with a stuck NAT mapping reconnect by themselves, and `--gps off` cuts the GPS power on five more boards.**

Update as usual: web flasher, `.bin` over USB, `tools/webflash.py`, or Auto Update on the `dev` channel. Your configuration survives the update.

Nobody needs to act. Everyone else: update as usual.

### Key facts

- **Base:** the official `v4.41a` (upstream `dev` up to #1407), plus the fork-only firmware of `v4.41a.12.14` and the work below, so the images are not byte-identical to the official ones.
- **How to tell builds apart:** `--info` prints `...AU env=<board> tag=v4.41a.12.17` and `FLASH_VERSION 20261217`; `--id` ends in `:v4.41a.12.17`.
- **Configuration:** `FLASH_STRUCT_VERSION` stays at `20260724`, so settings are kept. No new settings.
- **Safeboot** stays at capability v3.
- **Auto Update channels:** `prod` reads the latest icssw-org release, `dev` (`--updchan dev`) the Latest release of this fork. Mode always `notify`.
- **Upstream:** everything new in this release is offered upstream as one pull request, [#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417).
- **Assets (73):** 29 ESP32 application `.bin` plus 29 `.autoupdate` files, the four nRF52 boards as `.uf2` and DFU `.zip`, and seven support files. Same list as `v4.41a.12.14`.

## New in `v4.41a.12.17`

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

## What changes on the air

- **`/V=` is back** in every position frame that has a telemetry set (see Position frame).
- **HN from every node,** every 15 minutes, one hop, never relayed: about 0.8 s of airtime per report with four neighbours (SF11, 250 kHz, CR 4/6).
- **HEY every 30 minutes** at most instead of 15; gateways send `HG` at least every 30 minutes and `H` while their server is gone.
- **Airtime per node, measured on our four-node bench (17.12.2026, 75 minutes):** 4.8 s per hour for HEY and HN on the new firmware, 3.7 s per hour on `v4.41a.12.14`. Across the fleet our estimate is roughly even, because each HEY is flooded and HN is not; that estimate is not measured.
- **Group 9 messages** are relayed in neighbourhoods where a gateway would have stopped the relay before.
- Nodes on older firmware read the new HN and the `H`/`HG` change without trouble (bench, both directions).

## Supported hardware

- **Bench-tested for this release:** Heltec V3 (DK5EN-1), RAK4631 (DK5EN-90), T-Beam v1.2 (DK5EN-92), T-Deck Plus (DK5EN-14).
- **Built and shipped, not on our bench for this release:** every other board, including the GPS power-off on the Heltec V4, T-Beam 1W, T114 and FakeTec v4.

## Verification for this release

- **Host suite:** `tools/regression.sh --stage 1,2` PASS on the release tree (2026-12-17): 5,381 Unity test cases passed in 178 native environments (1 skipped), the golden selftest, the board link builds of Heltec V3, T-Beam, T-Beam-1W, RAK4631, T114 and T-Echo, 2,480 pytest cases (3 skipped). Every fix has a test that fails on the old code.
- **Build:** CI builds all 35 shipped environments from the tagged tree. A local build of the tightest classic ESP32 boards passes the Auto Update stage check: room to grow 19 KB on the T-Beam, 9 KB on the T-Beam SX1262 and SX1268, 17 KB on the E22_XML.
- **Bench, 2026-12-17, same firmware apart from the tag string and bench diagnostics:**
  - Neighbourhood on DK5EN-1, -14, -90 and -92: HN from relays and gateways, read across old and new firmware; a one-way link and a cut report both make the node relay; group 9 relayed past a gateway; HEY at 30 minutes.
  - Gateway HEY over 93 minutes with all four nodes on the new firmware: longest gap 30.0 minutes, no node lost a gateway flag.
  - Gateway sign-off: `H` 65 s after the last server frame, `HG` again after the 5-minute lock; a reconnect alone sent nothing; DK5EN-90 and DK5EN-14 (older firmware) followed within 1 s.
  - NAT reconnect on DK5EN-1 (WiFi) and DK5EN-90 (Ethernet) against the official server: port change exactly 3 minutes after the last server frame and again 6 minutes later; replies within seconds once the server was reachable again; a forced change on a healthy link answered again after 68 and 84 s; no duplicates.
  - GPS power-off on DK5EN-92 (T-Beam, AXP2101): `--gps off` cut the rail, a reboot with GPS off cut it again at start, `--gps on` brought it back with a fix on 7 satellites within a minute.
- **Idle heap on the T-Beam (DK5EN-92):** 60,552 B free after a fresh boot of the release image (2026-12-17, 6 samples, no browser open). That is 3,464 B below the November baseline (64,016 B, tolerance 3,072 B), so the check fails as it did for `v4.41a.12.14` (60,404 B): no new loss in this release (HEAP-TBEAM-01).

### Still pending

- **GPS power-off on the Heltec V4, T-Beam 1W, T114 and FakeTec v4:** builds and source checks only.
- **NAT reconnect behind a router that really keeps a dead mapping:** the bench forced the condition with an unreachable server address and a forced port change.

## Known gaps, stated plainly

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

## Installing

- **[Web flasher](https://dk5en.github.io/MeshCom-Firmware/flash/)** (recommended): flash over USB from the browser, board detection built in, includes Safeboot v3 and the bootloader.
- **ESP32, manual:** the `.bin` for your board over USB, or over WiFi with `tools/webflash.py` (application only, Safeboot unchanged).
- **nRF52** (`wiscore_rak4631`, `heltec_t114`, `t_echo`, `faketec_v4`): `.uf2` (double-tap reset, copy the file to the volume that appears) or the DFU `.zip` with `adafruit-nrfutil` over serial.
- **`<board>.autoupdate`** files are for Auto Update; no manual handling.

## Upstream

- **Offered upstream in one pull request, [#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417):** everything since #1405, that is the work of `v4.41a.12.13`, `v4.41a.12.14` and this release. It closes the issues #1408 to #1416.
- **Merged upstream, not yet in an official release:** #1405, #1399, #1394, #1401, #1403, #1404 and the T114 theme fix #1407.
- **Fork-only by design:** the `dev` Auto Update channel (built only with `MC_AU_DEV_CHANNEL`) and the INSTRUMENT bench diagnostics (not in release images).

## Earlier fork releases

The notes of `v4.41a.12.14` and every older fork release are in [`docs/release-notes-archive.md`](https://github.com/DK5EN/MeshCom-Firmware/blob/fork-dev/docs/release-notes-archive.md).
