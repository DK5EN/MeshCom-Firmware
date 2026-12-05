# EXTUDP-STATUS-01: EXTUDP delivery status and the INA226 transmit switch - implementation plan

**Status:** planned 2026-12-05, not started. Run with `/orchestrate-waves`. Backlog row `DISC-1319`.
**Source:** [upstream discussion #1319](https://github.com/icssw-org/MeshCom-Firmware/discussions/1319), harvest in
`docs/discussion-1319-ina226-extudp-status-20261205.md`, operator decisions 4 and 8 in
`docs/campaign-bulk-pr-01-20261205.md`. Code facts checked against `fork-dev` `83a251c0` and `upstream/dev`
`ea60d082`.

**Operator decisions 2026-12-05 (campaign BULK-PR-01, row 17):** D1-D7 confirmed as written.

## 1. Goal

- **EXTUDP status (decision 8).** The EXTUDP peer gets the same five delivery states the phone gets over BLE, for
  every own message (web, BLE, console, EXTUDP), not only 1 and 2 over UDP as today. When the node accepts an EXTUDP
  `msg` datagram it answers once with the assigned `msg_id`, so the peer can match every later status to its message.
- **INA226 switch (decision 4, option B).** A setting "transmit INA226". Off: INA226 values stay local and the weather
  fields stay in the position frame. On: today's frame.
- Both on ESP32 and nRF52 (REVIEW.md R1), within the LoRa byte budget (R4).

## 2. Decisions

Settled by the operator (2026-12-05, not reopened here):

| Id  | Decision                                                                                                                                                                                                        |
| --- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| S1  | No new status values. EXTUDP gets 0 node heard, 1 gateway/server, 2 destination, 3 given up, 4 held by a store node, exactly as `ack_attribution.h` and the BLE 0x41 frame.                                     |
| S2  | Status for every own message (web, BLE, console, EXTUDP).                                                                                                                                                       |
| S3  | On accepting an EXTUDP `msg` datagram the node answers once with the assigned `msg_id` as its own datagram type `{"type":"msgid","msg_id":"..."}`. Not a status value. No "accepted", no "transmitted over RF". |
| S4  | McApp (separate project) accepts status 3 and 4 and the `msgid` datagram.                                                                                                                                       |
| S5  | INA226 option B: switch "transmit INA226". Off: INA226 local only, weather fields stay in the frame. On: today's behaviour.                                                                                     |

Defaults set by the plan; the operator confirms or changes them before wave 1:

| Id  | Question                                                  | Default                                                                                                                                                                                                                                                                             |
| --- | --------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| D1  | **Default of "transmit INA226" (glance at this)**         | **On** = today's frame, no field change for any existing station on server or map. Consequence: the reporter of #1319 has to switch it off himself (`--ina226 tx off`). Off would give every INA226 station the weather fields back but drop `/U` `/I` `/V=5` from the map at once. |
| D2  | Command                                                   | `--ina226 tx on` / `--ina226 tx off` (exact-token match since D2-10, no clash with `--ina226 on/off`)                                                                                                                                                                               |
| D3  | Persistence                                               | New bool member `node_inatx` (default `true`), exported in the settings backup (`CFG_FIELD_LIST`, `CFG_BOOL`). No free bit left in `node_sset`..`node_sset4` (section 3).                                                                                                           |
| D4  | BLE                                                       | Key `226TX` in register `S1` next to `226`/`226F`; not in the planned SN2 register (decision 6, plan-ble-sn2-01 is for SN/SN1 overflow keys, this is a sensor key and S1 has room).                                                                                                 |
| D5  | Client reference id (proposal)                            | Optional `"ref"` string in the incoming `msg` datagram, echoed in the `msgid` reply; only `[A-Za-z0-9_-]`, at most 16 characters, otherwise left out. Plus `"dst"` echoed. Both are proposals beyond S3.                                                                            |
| D6  | Gateway "sent to server" 0x01 (`loop_functions.cpp:5427`) | Phone frame unchanged (`hasMsgFromPhone` only); the EXTUDP mirror fires for every local origin (`bp_origin != ORIGIN_NONE`), so S2 holds for web, console and EXTUDP sends too.                                                                                                     |
| D7  | Deferred ack queue                                        | Two single-producer rings of 4 slots (radio side, loop side), drained in `flushExternQueue()`. A full ring drops and counts with a console line, never silently.                                                                                                                    |

## 3. Code facts

### 3.1 EXTUDP status

| Fact                                                                                                                                                                                                      | Where                                                                             |
| --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | --------------------------------------------------------------------------------- |
| Status values 0x00..0x04 and the BLE frame layout; `ACK_STATUS_FAILED 0x03`, `ACK_STATUS_HELD 0x04`                                                                                                       | `src/ack_attribution.h:17-25`, `:33`, `:39`                                       |
| Pure JSON builder `buildExternAckJson()` (hand-rolled, no ArduinoJson; `from` gated by `ackAttrCallLen()`, `via` by its own `[A-Za-z0-9_-]{1,12}` gate); pinned by `test_udp_frame_twin`                  | `src/udp_frame.h:106-160`, `test/test_udp_frame_twin/...cpp:3138-3180`            |
| The comment above the declaration still says "queued through the SAME ring buffer"; wrong since W6b                                                                                                       | `src/udp_frame.h:79-90`                                                           |
| `queueExternAck()` sends **directly** (`sendExternJson()`), not via `externQueue[]`: W6b found a cross-task race on the 2-slot ring (producer `queueExtern()` runs in `OnRxDone`, on nRF52 the LoRa task) | `src/extudp_functions.cpp:1128-1159`, `:1168-1190`                                |
| Extern ring: `MAX_EXTERN_QUEUE 2`, writer `extQueueWrite()` (check `used` first, count drops; TLA+ `extqueue.tla`), reader `flushExternQueue()`                                                           | `src/extudp_functions.cpp:94`, `:1093`, `:1366`; `src/ext_queue_core.h:25`        |
| `flushExternQueue()` runs right after `getExternUDP()` on both platforms; on nRF52 inside the Ethernet SPI guard (`bSPI_ETH_Active`)                                                                      | `src/esp32/esp32_main.cpp:5735-5739`, `src/nrf52/nrf52_main.cpp:2889-2899`        |
| Only caller today: gateway text frame `:ack`/`:rej` from the server, status 0x01/0x02, `via "udp"`, gated on `bEXTUDP`; **not** gated on `bForNode` (the BLE frame beside it is)                          | `src/udp_frame.cpp:460`, `:473-474`                                               |
| `getExtern()` validates `dst`/`msg`, builds `:{dst}msg`, tags `ORIGIN_EXTUDP`, calls `(void)sendMessage(val, strlen(val))`; the result and the id are dropped                                             | `src/extudp_functions.cpp:492`, `:561-608`                                        |
| `sendMessage(..., unsigned int *out_msg_id)` already exists (KISS, RM); `msg_id = (_GW_ID << 10) \| node_msgid` at `:5227`; `*out_msg_id` written only on `BP_SEND_OK` at `:5503`                         | `src/loop_functions.h:141`, `src/loop_functions.cpp:4939`, `:5227`, `:5503`       |
| `sendMessage()` runs in the loop task on nRF52 (BSS buffers, N-22) and in `esp32loop()` on ESP32, same task as `getExtern()` and `flushExternQueue()`: the id comes back synchronously, no race           | `src/loop_functions.cpp:4972-4978`                                                |
| Return codes `BP_SEND_OK 0`, `REFUSED -1`, `DROPPED -2`, `INVALID -3`; refusals already reach the EXTUDP peer as a notice (`sendExternNotice()`, BP-01)                                                   | `src/backpressure.h:118-124`, `src/loop_functions.cpp:4784`                       |
| Origins `ORIGIN_NONE, SERIAL, BLE, EXTUDP, WEB, GUI`                                                                                                                                                      | `src/backpressure.h:131-136`                                                      |
| `OnRxDone()` runs in the LoRa task on nRF52 and in `esp32loop()` on ESP32 (also via the external-radio glue, main-loop context)                                                                           | `src/lora_functions.cpp:417-419`, `:875`; `src/esp32/external_radio_glue.cpp:158` |
| `updateRetransmissionStatus()` runs from the loop scheduler on both platforms (nRF52 `mcloop` task, outside the SPI guard)                                                                                | `src/nrf52/loop_actions_nrf52.cpp:51-53`, `src/esp32/loop_actions_esp32.cpp:74`   |

Every site that builds a BLE status frame (`buildAckPhoneFrame()`), its context and today's EXTUDP coverage:

| #   | Status | Event                                                    | Where                         | Context (nRF52)             | Gate of the phone frame                                                 | EXTUDP today   | `via`  |
| --- | ------ | -------------------------------------------------------- | ----------------------------- | --------------------------- | ----------------------------------------------------------------------- | -------------- | ------ |
| A1  | 0x01   | binary 0x41 ACK from a gateway over LoRa (`handleACK()`) | `src/lora_functions.cpp:645`  | LoRa task                   | `itxcheck >= 0 && v.phoneStatus && v.phoneFrame`                        | no             | `lora` |
| A2  | 0x00   | own text heard back from a relay                         | `src/lora_functions.cpp:1747` | LoRa task                   | `MSG_TYPE_TEXT && (bAckInfo \|\| status == 0x00) && ackMsgIdFromNode()` | no             | `lora` |
| A3  | 0x02   | `:ack`/`:rej` of the destination over LoRa               | `src/lora_functions.cpp:1965` | LoRa task                   | always (`addBLEOutBuffer` at `:2003`)                                   | no             | `lora` |
| A4  | 0x04   | `:stoNNN` notice of a store node over LoRa               | `src/lora_functions.cpp:2022` | LoRa task                   | `iStoCheck >= 0 && status in {0,1,4} && stoHolderNote()`                | no             | `lora` |
| A5  | 0x01   | gateway hears its own broadcast back                     | `src/lora_functions.cpp:2324` | LoRa task                   | `bGATEWAY && bSendAckGateway && checkOwnTx >= 0 && dst "*"`             | no             | `lora` |
| A6  | 0x03   | retry ladder gave up on an own DM                        | `src/lora_functions.cpp:3596` | loop (`mcloop`)             | not held, not acked                                                     | no             | `lora` |
| A7  | 0x01/2 | server `:ack`/`:rej` text frame                          | `src/udp_frame.cpp:455`       | loop, SPI guard             | `bForNode`                                                              | **yes** `:474` | `udp`  |
| A8  | 0x04   | `:stoNNN` notice via the server                          | `src/udp_frame.cpp:499`       | loop, SPI guard             | `iStoCheck >= 0 && status in {0,1,4} && stoHolderNote()`                | no             | `udp`  |
| A9  | 0x01   | gateway with live server took an own group/`*` text      | `src/loop_functions.cpp:5427` | loop (inside `sendMessage`) | `hasMsgFromPhone && gwLinkServerAlive && !bDM`                          | no             | `udp`  |

### 3.2 INA226 in the position frame

| Fact                                                                                                                                                                                                           | Where                                                                                                |
| -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ---------------------------------------------------------------------------------------------------- |
| `PositionToAPRS()`: a set `--parm` switches all automatic tags off; `if(bINA226ON)` sends `/V=5 /A /B /U /I`; the `else` branch carries `/B /A /P /H /T /O /F /Q /G /C /V=3 /V=2` and the neighbour count `/N` | `src/loop_functions.cpp:5572`, `:5673-5676`, `:5678-5701`, `:5703-5795`                              |
| INA226 mode also drops `/N` (MeshCom 5 neighbour count), not only the weather tags                                                                                                                             | `src/loop_functions.cpp:5793`                                                                        |
| The INA branch tests `bINA226ON` only, not `ina226_found`: "on" without a chip sends `/U=0.00 /I=0.0`                                                                                                          | `src/loop_functions.cpp:5678`, `src/ina226_functions.cpp:30`                                         |
| Tags are concatenated into `strconcat[100]` with room-bounded `strncat` (C02); tags + comment + name are held to `POS_TEXT_BUDGET 100` (comment dropped first, then name, with marker)                         | `src/loop_functions.cpp:5830-5853`, `:5855-5864`; `src/pos_text_budget.h:15`                         |
| Telemetry string can carry `vbus`/`vcurrent` only when the operator lists them in `--parm` (user choice, unchanged)                                                                                            | `src/loop_functions.cpp:6785-6795`                                                                   |
| `bINA226ON` lives in `node_sset3` bit `0x0800`, toggle rows `--ina226 on/off` in the toggle table                                                                                                              | `src/command_functions.cpp:741-742`, `src/esp32/esp32_main.cpp:1825`                                 |
| Toggle rows take a `bool *flag` and an optional `int *sset` (`nullptr` allowed); matching is exact-token                                                                                                       | `src/command_toggles.h:95-105`                                                                       |
| All 16 bits of `node_sset`, `node_sset2`, `node_sset3`, `node_sset4` have owners; bits above 15 do not survive the config JSON import (clamped to 65535)                                                       | `src/applink.h:28-31`, `src/config_json.h:271`, `:281`, `:317`, `:356`                               |
| Settings are persisted by key on both platforms (ESP32 NVS, nRF52 keyed file); member order is free, names are the contract; a missing key keeps the struct default                                            | `src/meshcom_settings.h:8-18`, `src/esp32/esp32_flash.cpp:575-600`, `src/config_json.h:121`          |
| Precedent for a new bool member: `node_beep` (persist-only row, `[PERSIST]` read-back, lint alias)                                                                                                             | `src/meshcom_settings.h:180`, `src/settings_schema.h:120`, `test/golden/persist_readback_lint.py:77` |
| `CFG_BOOL` export/import exists in `config_json.cpp` but no exported row uses it yet                                                                                                                           | `src/config_json.cpp:149`, `:193`, `:594`                                                            |
| Adding a key does not change `FLASH_STRUCT_VERSION` (`20260724`): import keeps missing keys, ignores unknown ones; layout check compares the generation only                                                   | `src/configuration_global.h:160`, `src/config_json.h:112-122`                                        |
| nRF52 BLE settings characteristic ships the frozen `s_ble_settings_v1` image, translated member by member; a new member is simply not in it                                                                    | `src/nrf52/ble_settings_v1.cpp:184`, `:389`                                                          |
| BLE register `S1` carries `INA226 SHUNT IMAX SAMP SHT SHTF 226 226F` (+ UV/wind on ESP32); worst case 219 of `BLE_JSON_PAYLOAD_MAX` 244 bytes, recomputed by `test_command_setters`                            | `src/command_functions.cpp:9058-9090`                                                                |
| Web setup: `WSP_ONOFF("ina226", "ina226", bINA226ON)` (API row, command after `--`), switch element `_create_setup_switch_element("ina226", ...)`                                                              | `src/web_functions/web_setup.cpp:152-156`, `src/web_functions/web_functions.cpp:3418-3420`           |
| Info output: sensor line `...INA226: on/off`, value block when on                                                                                                                                              | `src/command_functions.cpp:8422-8423`, `:8828`                                                       |

### 3.3 Tests and tools

| Fact                                                                                                                                                                      | Where                                                            |
| ------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ---------------------------------------------------------------- |
| `native_udp_frame_twin` (no ArduinoJson) pins `buildExternAckJson()`; `native_ext_queue` pins `extQueueWrite()` (header-only, `test_build_src = no`)                      | `platformio.ini:1857`, `:3463`                                   |
| `native_extern` runs `test_getextern` with a recording `sendMessage()` stub that already takes `out_msg_id`                                                               | `platformio.ini:509`, `test/test_getextern/...cpp:52-72`         |
| `test_udp_frame_diff` compares the live handler against frozen pre-consolidation copies; frozen copies call `queueExternAck` at the same spot                             | `test/test_udp_frame_diff/frozen/udp_frame_esp32.frozen.cpp:482` |
| EXTUDP host peer: binds 1799, sends one datagram, listens, `--record` JSON lines. Its docstring example uses `dst "TEST"` (a PN to a station named TEST): do not copy it. | `tools/bench/extudp_peer.py:1-45`, `:343-356`                    |
| Bench fleet: DK5EN-1 (Heltec V3, ESP32, `192.168.68.70`), DK5EN-90 (RAK4631 with Ethernet, `192.168.68.69`); `max_txpower_dbm` 2                                          | `tools/bench/fleet.json`                                         |

## 4. Design

### 4.1 `msgid` reply (correlation first)

- `getExtern()` passes `&msg_id` to `sendMessage()`. On `BP_SEND_OK` and `msg_id != 0` it sends one datagram, before
  it returns, via a new `sendExternMsgId(msg_id, dst, ref)` in `extudp_functions.cpp` (direct send like
  `queueExternAck()`; same task, inside the SPI guard on nRF52). Refused or invalid: no `msgid`, the existing notice
  stays the answer.
- Pure builder in `udp_frame.h` next to `buildExternAckJson()`:
  `size_t buildExternMsgIdJson(char *out, size_t out_len, uint32_t msg_id, const char *dst, const char *ref)` →
  `{"type":"msgid","msg_id":"1A2B3C4D","dst":"9999","ref":"b1"}`. `msg_id` formatted `%08X` exactly like the ack
  datagram. `dst` and `ref` pass a gate (`[A-Za-z0-9_*-]`, 9 / 16 chars) or are left out (D5, proposal).
- **Order guarantee:** the `msgid` datagram for an id leaves before any `ack` datagram for that id. Holds because all
  new status producers go through the deferred rings (4.2), drained in `flushExternQueue()` after `getExternUDP()`
  returned (fact 3.1, flush order). A9 is produced inside `sendMessage()`, i.e. before the `msgid` reply; it must go
  through the loop ring, never direct.

### 4.2 Status for all five states

- **One mirror rule:** wherever the BLE status frame is built (table 3.1, A1-A9), the EXTUDP datagram is produced
  under the same gate, with the same `msg_id`, status and callsign, plus `bEXTUDP`. Exceptions, both deliberate: A9
  widened per D6; A7 stays as it is (not gated on `bForNode`, unchanged behaviour).
- **No socket work outside the loop task / SPI guard.** New header `src/extern_ack_queue.h` (pure, host-tested):
  slot `{std::atomic<bool> used; uint32_t msg_id; uint8_t status; char from[ACK_ATTR_CALL_MAX+1]; char via[8];}`, a
  writer `externAckEnqueue(ring, n, wr, drops, msg_id, status, from, via)` on top of `extQueueWrite()` (the proven
  single-producer core) and a drain step. Two instances in `extudp_functions.cpp`, one per producer task:
  - `ackRingRadio[4]`: A1-A5 (`OnRxDone`, LoRa task on nRF52);
  - `ackRingLoop[4]`: A6, A8, A9 (loop task).
    One producer per ring, one consumer (`flushExternQueue()`), so the W6b race cannot recur. A7 keeps its direct send.
- Producer call: `externAckMirror(bool fromRadio, msg_id, status, from, via)`, declared in `udp_frame.h` beside
  `queueExternAck()`, one-line hook at each site. A full ring: drop, count, one console line
  `[EXT] ack ring full, dropped (total N)`.
- `flushExternQueue()` drains both rings (implemented in A3a before the existing frame ring; the msgid reply goes out inline in `getExtern()`, so it still precedes a drained ack), building with `buildExternAckJson()` and
  sending via `sendExternJson()`.
- `via` per table 3.1: `lora` for A1-A6, `udp` for A7-A9. `from` empty where the phone frame has none (A1), so the
  builder omits it.
- Comments fixed in the same wave: `udp_frame.h:79-90` and `docs/ack-wer-hat-quittiert.md` 6.3 describe the shared
  ring with `is_json` flag that W6b removed.

### 4.3 INA226 transmit switch

- Pure predicate in `src/pos_ina226_tx.h`: `enum PosTagSet { POS_TAGS_NONE, POS_TAGS_INA226, POS_TAGS_WEATHER };`
  `posTagSet(bool parmSet, bool ina226On, bool ina226Tx)`. `PositionToAPRS()` switches on it instead of
  `if(bINA226ON)`; the two branches stay byte-identical.
- Setting `node_inatx` (bool, default `true`, D1/D3) in `meshcom_settings.h`; row
  `X("node_inatx", CFG_BOOL, node_inatx, CFG_NORANGE, CFG_NOESC)` in `CFG_FIELD_LIST` (`config_json.h`), so it is
  persisted on both platforms and carried in the settings backup. Key name 10 characters (ESP32 NVS limit 15).
- Command: two toggle rows `--ina226 tx on|off`, `flag = &meshcom_settings.node_inatx`, `sset = nullptr`,
  `TG_DIRTY_SENS` (refreshes `S1` over BLE), `TG_SAVE | TG_BRETURN`. Help line in `--help` (`:1906`).
- `--info`: the sensor line becomes `...INA226: on (tx on)` / `(tx off)`.
- Web: `WSP_ONOFF("ina226tx", "ina226 tx", meshcom_settings.node_inatx)` and a switch element "transmit INA226 values
  in the position beacon", both inside `#if defined(ENABLE_INA226)`; one line in `Web-API_documentation.txt`.
- BLE: `sensdoc1["226TX"] = meshcom_settings.node_inatx` inside the existing `ENABLE_INA226` block (D4); +14 bytes,
  S1 worst case 233 of 244.
- Remote management and the BLE settings v1 image: not exposed (same as `node_beep`).

### 4.4 Byte budget (R4)

- The switch adds no tag and no new frame shape: "on" sends today's INA226 tag set, "off" sends today's weather tag
  set that every non-INA226 station already sends. Both run through the same bounds: `strconcat[100]` (C02),
  `POS_TEXT_BUDGET 100` (`posTextFit()`, comment then name dropped with marker), and the frame check
  `aprsFrameFits()` against `UDP_TX_BUF_SIZE` 255.
- INA226 tags, worst case: `/B=100` 6, `/A=` 9 (feet), `/R=` 39 (6 groups), `/V=5` 4, `/U=` 8, `/I=` 11, `/D=` 11,
  `/Y=1` 4 = **92 bytes** ≤ 100.
- Weather tags, worst case (all sensors, 6 groups): above 100. Not new: every weather station runs this path today;
  `strncat` cuts the tail (`/V=`, `/D=`, `/Y=`) silently. An INA226 station switched to "off" enters that path.
  Out of scope here; listed under risks.
- The EXTUDP datagrams do not go on air. Ack datagram ≤ 95 bytes, `msgid` ≤ 80 bytes (buffer 160).

### 4.5 Client contract (McApp and other EXTUDP clients)

To be written into `docs/client-integration-extudp-delivery-status.md` (new, W4) and referenced from
`docs/ext_udp_telemetry.md` (its "No acknowledgement over UDP" bullet at `:93` becomes wrong).

- `{"type":"msgid","msg_id":"1A2B3C4D"[,"dst":"9999"][,"ref":"b1"]}`: once per accepted `msg` datagram. Absent on
  older firmware and on a refused message (the refusal arrives as a `msg` notice QRS/QRT/QTA/QRV, unchanged).
- `{"type":"ack","msg_id":"...","status":0..4[,"from":"CALL"],"via":"lora"|"udp"}`, statuses as BLE:
  - 0 heard by a relay (repeats only with `--ackinfo on`), 1 gateway/server took it, 2 destination acked (final),
    3 retry ladder gave up, DMs only (final unless a late 2 arrives), 4 a store node holds it (`from` = holder;
    may be followed by 2).
- Statuses arrive for every own message, also those sent from web, phone or console; a client matches by `msg_id`
  and ignores ids it does not know.
- UDP, no retransmit: any datagram may be lost. Order: `msgid` before any `ack` of the same id.
- **External follow-up (McApp, owner of that project):** `udp_handler.normalize_extudp_ack` accepts `status` 0..4
  (today 0..2, else dropped); handle the `msgid` type (today a datagram without `msg` lands in a DEBUG log); send
  `ref` if wanted. Not part of this repo.

### 4.6 Upstream port (R1)

- Upstream (`ea60d082`) still has two gateway handlers. The A7 call exists in both
  (`src/esp32/udp_frame_esp32.cpp:485`, `src/nrf52/udp_frame_nrf52.cpp:436`); the A8 mirror must be added to both
  (`:510` / `:461`). The fork touches one file (`src/udp_frame.cpp`).
- Upstream counterparts of the other sites: `lora_functions.cpp:640, 1742, 1960, 2017, 2319, 3566`,
  `loop_functions.cpp:5370` (A9), `extudp_functions.cpp:588` (`getExtern` → `sendMessage`), `loop_functions.cpp:5621`
  (`if(bINA226ON)`), `command_functions.cpp:733` (toggle row). `sendMessage(..., out_msg_id)`, `queueExternAck()`
  with direct send and `node_beep` exist upstream already.
- Upstream has almost no `test/` tree; the PR ports `src/` and docs, the suites stay fork-only.

## 5. Waves

File ownership is exclusive per wave. One `pio` process at a time (`piolock.sh`). Every new suite reads repository
files only through `test/support/repo_file.h`. Gate per wave: `tools/regression.sh --changed`; full host gate
`tools/regression.sh --stage 1,2` at the end (W4).

### W0 - operator, before coding

- Confirm or change D1-D7 (D1 is the one that changes what stations send).

### W1 - pure logic and tests (two writers in parallel)

| Owner | Files                                                                                                                                                                                                                                                        |
| ----- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| W1-A  | `src/udp_frame.h`, `src/extern_ack_queue.h` (new), `test/test_udp_frame_twin/test_udp_frame_twin.cpp`, `test/test_ext_queue/test_ext_queue.cpp`                                                                                                              |
| W1-B  | `src/pos_ina226_tx.h` (new), `test/test_pos_ina226_tx/test_main.cpp` (new), `platformio.ini` (new env `native_pos_ina226_tx` only), `test/golden/native/variant-ini-effective.json` (regenerated, `python3 test/golden/variant_ini_effective.py --generate`) |

W1-A brief: `buildExternMsgIdJson()` and the `externAckMirror()` declaration in `udp_frame.h` (fix the stale ring
comment); `extern_ack_queue.h` per 4.2. Tests: msgid JSON exact bytes for id `0x11223344`, `dst`/`ref` included when
valid, left out when they carry `"`, `\`, a control byte, are too long or NULL; buffer too small returns 0; same
`%08X` as the ack builder for one id. `buildExternAckJson()` emits status 3 and 4 and `via "lora"` unchanged (new
cases). Ack ring: FIFO order over 4 slots, fifth enqueue drops and counts, `from` truncation never splits beyond
`ACK_ATTR_CALL_MAX`, drain clears `used`, a slot is reused after drain.

W1-B brief: `posTagSet()` truth table (8 rows): `parmSet` wins; `ina226On && ina226Tx` → INA226; every other row →
WEATHER. Red before: the header does not exist.

Gate: the touched envs through the lock (`native_udp_frame_twin`, `native_ext_queue`, `native_pos_ina226_tx`), then
`tools/regression.sh --changed`.

### W2 - EXTUDP wiring (one writer, after W1 is committed)

| Owner | Files                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                             |
| ----- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| W2-A  | `src/extudp_functions.cpp`, `src/extudp_functions.h`, `src/lora_functions.cpp`, `src/udp_frame.cpp`, `src/loop_functions.cpp` (A9 site only), `test/test_getextern/test_getextern.cpp` (+ its `stubs/`), `test/test_extudp_ack_mirror/test_main.cpp` (new), `platformio.ini` (new env `native_extudp_ack_mirror` only), `test/golden/native/variant-ini-effective.json`, `test/test_udp_frame_twin/test_udp_frame_twin.cpp` (stub for `externAckMirror()`), `test/test_udp_frame_diff/` (only if the A8 hook needs a stub or a whitelisted class) |

Brief: sections 4.1 and 4.2. Hooks are one line each; logic stays in the W1 headers. Tests:

- `test_getextern`: a valid `msg` datagram produces exactly one `msgid` record with the stub's `out_msg_id`; `ref`
  echoed; refused (`BP_SEND_REFUSED`) and invalid datagrams produce none; `tele` and `reg` produce none. Red before:
  no `msgid` is sent today.
- `test_extudp_ack_mirror` (source pin via `repo_slurp`): every `buildAckPhoneFrame(` call in `lora_functions.cpp`,
  `udp_frame.cpp`, `loop_functions.cpp` has an `externAckMirror(` or `queueExternAck(` within its block, with the
  status and `via` of table 3.1; no `queueExternAck(`/`sendExternJson(` inside `OnRxDone()`'s span; the A9 mirror is
  not gated on `hasMsgFromPhone`. Red before: 8 of 9 sites have no mirror.
- `test_udp_frame_twin`: A8 now records one mirror with status 4 and `via "udp"`.
- Ordering: a twin or getextern case that runs `getExtern()` with a stub that enqueues an A9 event inside
  `sendMessage()` and asserts the `msgid` record precedes the drained ack.

Gate: `pio run -e heltec_wifi_lora_32_V3`, `-e ttgo_tbeam`, `-e wiscore_rak4631` (logs to
`tools/bench/runs/harness/`, RAM/flash against the previous commit), then `tools/regression.sh --changed`. Advisor
review of the diff (`/fable-review`): task context of each hook, SPI guard on nRF52, no direct send from the LoRa
task, ring sizing.

### W3 - INA226 switch (one writer, after W2 is committed: shares `loop_functions.cpp`, `platformio.ini`)

| Owner | Files                                                                                                                                                                                                                                                                                                                                                                                                                   |
| ----- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| W3-A  | `src/meshcom_settings.h`, `src/config_json.h`, `src/loop_functions.cpp` (`PositionToAPRS()` only), `src/command_functions.cpp`, `src/web_functions/web_setup.cpp`, `src/web_functions/web_functions.cpp`, `src/web_functions/Web-API_documentation.txt`, `test/test_command_toggles/`, `test/test_config_json/`, `test/test_command_setters/`, `test/test_settings_roundtrip/`, `test/test_pos_ina226_tx/test_main.cpp` |

Brief: section 4.3. Tests:

- `test_command_toggles`: `ina226 tx on|off` set/clear `node_inatx`, leave `node_sset3` and `bINA226ON` untouched;
  `ina226 on` still does not match `ina226 tx on` and vice versa.
- `test_config_json`: export carries `"node_inatx":true` by default; import of a file without the key keeps `true`;
  import of `false` applies; layout stays `FLASH_STRUCT_VERSION`.
- `test_settings_roundtrip` (or `test_esp32_settings_nvs`): a store without the key decodes to `true` on both
  platforms (an upgraded node keeps today's frame).
- `test_command_setters`: S1 worst case recomputed with `226TX`, still ≤ `BLE_JSON_PAYLOAD_MAX`.
- `test_pos_ina226_tx` (source pin added): `PositionToAPRS()` selects its branch through `posTagSet(` with
  `meshcom_settings.node_inatx`, and the INA226 branch text (`/V=5`, `/U=`, `/I=`) is unchanged. Red before: the
  function tests `bINA226ON` directly.
- `test_settings_members` must stay green (the new member has a schema row).

Gate: the three board builds as in W2, `tools/regression.sh --changed`.

### W4 - docs, contract, full gate (orchestrator)

- `docs/client-integration-extudp-delivery-status.md` (new, section 4.5), `docs/ext_udp_telemetry.md` (`:93`
  bullet), `docs/ack-wer-hat-quittiert.md` 6.3 (direct send, all sites, status 0..4), the `README`/web docs line for
  `--ina226 tx`.
- `python3 tools/suite_map.py --write` (two new suites), `docs/test-suite-map.md` if the envs need a line.
- BACKLOG `DISC-1319`, `docs/RESUME.md`, campaign doc row, this plan's status line. Prettier on every `.md`.
- Full host gate `tools/regression.sh --stage 1,2`.
- External follow-up recorded (McApp, section 4.5), not done here.

### W5 - bench (after W4, flash DK5EN-1 and DK5EN-90; never DK5EN-98)

Before: `tools/bench/identity_guard.py`; `lsof` on each serial port; `--txpower 2` on both; `--extudp on` and
`--extudpip <Mac>` (`python3 tools/bench/extudp_peer.py --host-ip`) on the node under test; peer:
`python3 tools/bench/extudp_peer.py --node-ip <node> --send '<json>' --listen 120 --record
tools/bench/runs/harness/extudp-status-<node>.jsonl`. Traffic only to group `9999` or as a DM between the two own
nodes.

| Case | On DK5EN-90 (nRF52, Ethernet), repeated with roles swapped on DK5EN-1 (ESP32)      | Expected at the peer                                                                        |
| ---- | ---------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------- |
| B1   | `{"type":"msg","dst":"9999","msg":"st b1","ref":"b1"}`, DK5EN-1 relays (mesh on)   | `msgid` with `ref "b1"`, then `ack` status 0 `via lora`                                     |
| B2   | `{"type":"msg","dst":"DK5EN-1","msg":"st b2"}`                                     | `msgid`, then status 2 `via lora` with `from "DK5EN-1"`                                     |
| B3   | DK5EN-1 `--airgap on` (INSTRUMENT build), DM as B2; wait for the ladder to give up | `msgid`, then status 3; `--airgap off` afterwards                                           |
| B4   | DM to DK5EN-1 sent from the web page and from the console (`::{DK5EN-1}...`)       | no `msgid` (not EXTUDP), status 2 for each                                                  |
| B5   | 20 datagrams to `9999` in 10 s                                                     | 20 `msgid`; no `[EXT] ack ring full` or counted drops reported                              |
| B6   | `--ina226 on`, then `--ina226 tx off`; next regular beacon (no `--sendpos`)        | receiving node's `pos` datagram: weather/`/N` tags, no `/V=5 /U /I`; `tx on`: today's frame |

Status 4 (held) needs a store node; covered by the native tests unless a store-node build is on the bench. Summaries
(`.jsonl`) committed, raw logs deleted.

## 6. Acceptance

- New and changed suites green; red-before shown for each (W1-W3 briefs); full host gate green; advisor finds no
  blocking issue in W2 and W3.
- Every BLE status frame site has an EXTUDP mirror under the same gate (except D6), proved by the source pin and B1-B4.
- `msgid` precedes every `ack` of the same id (native ordering case, B1-B2 records).
- No socket call from the LoRa task on nRF52 (source pin); DK5EN-90 runs B1-B5 without reset (`RESETREAS` in the log).
- A node upgraded without touching the setting sends the same position frame as before (`node_inatx` default true,
  native test, B6 "tx on").
- Byte budget: INA226 tags ≤ 92 bytes worst case; no new frame shape (section 4.4).
- Client contract document written; McApp change listed as an external follow-up.

## 7. Risks

| Risk                                                                                                      | Handling                                                                         |
| --------------------------------------------------------------------------------------------------------- | -------------------------------------------------------------------------------- |
| A hook in `OnRxDone()` sends on the socket from the LoRa task (W6b race again, SPI clash with the W5100S) | Radio-side ring only; source pin forbids direct sends in `OnRxDone()`            |
| Ring of 4 overflows under a burst of status 0 with `--ackinfo on`                                         | Drop is counted and printed; B5 measures it; size is one constant                |
| Old McApp drops status 3/4 and logs `msgid` as DEBUG                                                      | Harmless; McApp follow-up (4.5)                                                  |
| `test_udp_frame_diff` flags the A8 mirror as a difference against the frozen copies                       | Stubbed like `queueExternAck`; if counted, add a whitelisted class with a reason |
| A7 sends acks to EXTUDP that the phone does not get (`bForNode` false)                                    | Unchanged on purpose; noted here for a later decision                            |
| An INA226 station switched to "off" hits the silent `strncat` tail cut of a fully equipped weather frame  | Existing behaviour of weather stations; separate backlog row, not this plan      |
| "on" without a found chip sends `/U=0.00 /I=0.0` and no weather (today's behaviour, kept by S5)           | Noted; a later change could require `ina226_found`                               |
| First exported `CFG_BOOL` row: export/import path never exercised by a real field                         | `test_config_json` cases in W3                                                   |
| Server and map behaviour for frames without `/V=5` from a station that sent it before                     | Same as any weather station; check the map after B6                              |
