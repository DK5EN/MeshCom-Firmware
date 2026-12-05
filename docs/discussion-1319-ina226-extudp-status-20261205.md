# Upstream discussion #1319: INA226 telemetry and EXTUDP delivery status

Harvest of [icssw-org/MeshCom-Firmware discussion #1319](https://github.com/icssw-org/MeshCom-Firmware/discussions/1319)
(opened 2026-11-23, category Ideas), the operator reply of 2026-12-05 and our own code check. Backlog row
`DISC-1319`. Work planned for the dev phase over Christmas 2026.

## 1. Bottom line

- The reporter's code reading is correct on every point (checked against `upstream/dev` `ba53387a` and `fork-dev`
  `10850593`).
- Two real items come out of it: **INA226 values push the weather values out of the position frame**, and **EXTUDP
  senders get only a fraction of the delivery status**, and cannot even match it to their own message (section 4.3).
- WebUI display of the INA226 values already exists; nothing to do there.
- Operator position (reply 2026-12-05): no code drops or PRs from outside in these areas for now; the input is taken
  into the Christmas dev phase.

## 2. Source

**Reporter:** GitHub `sq9appea5kdh-ui`. Runs a customized 4.40a build and wants to cut it down to a minimal diff
against upstream.

| Item            | Value                                                                   |
| --------------- | ----------------------------------------------------------------------- |
| Board           | LilyGO LoRa32 T3 V1.6.1, `TLORA_V2_1_1p6` (env `ttgo-lora32-v21`)       |
| Sensors         | INA226 (current/voltage), BME680 (environment incl. gas)                |
| EXTUDP use      | Raspberry Pi, port 1799, automatic messages, among them weather alerts  |
| Own fork delta  | Local echo of EXTUDP messages into the WebUI (now upstream, PR #1244)   |
| INA226 on board | Yes: `ENABLE_INA226` is the default (`src/configuration_default.h:160`) |

**Requested behaviour (his table, kept as the requirement list):**

| Function                     | Wanted                             |
| ---------------------------- | ---------------------------------- |
| INA226 measurements          | Local WebUI only                   |
| INA226 position-frame fields | Not transmitted                    |
| INA226 external telemetry    | Not transmitted                    |
| BME680 measurements          | Continue to be transmitted         |
| EXTUDP local echo            | Visible in WebUI message history   |
| EXTUDP queue acceptance      | Reported separately                |
| Actual RF transmission       | Reported separately, if detectable |
| Direct RF Node ACK           | Forwarded to EXTUDP                |
| Peer ACK                     | Forwarded to EXTUDP                |
| Gateway/Server ACK           | Forwarded to EXTUDP                |
| HELD / FAILED                | Forwarded where applicable         |
| ESP32 / nRF52                | Consistent behaviour               |

His principle, worth keeping: the stages are **not** equivalent. "Queued" does not prove RF transmission, a
gateway/server ACK does not prove the destination heard it over RF.

## 3. Operator reply (2026-12-05, summary)

[Comment](https://github.com/icssw-org/MeshCom-Firmware/discussions/1319#discussioncomment-20157301):

- INA226 / position frame: external length limits from the APRS format; many sensors cannot all go over LoRa.
  Trade-offs needed, direction open. Breaking the measurements out of the position message has been discussed and
  would give more room.
- WebUI display: already done.
- EXTUDP ACK: the fork's dev branch is further along; his input is taken as extension. ACK over EXTUDP was built to grow;
  he is the first to report back on it.
- INA226 was disabled until recently (Heltec boards enabled 2026-11-13, `INA226-HELTEC-01`) and is in active
  development.
- No code drops or PRs in these areas for now.

## 4. Verified findings

### 4.1 INA226 replaces the weather fields

`PositionToAPRS()` in `src/loop_functions.cpp:5665-5760` (fork), same code upstream:

- `if(bINA226ON)` sends `/V=5`, `/A=`, `/B=`, `/U=<vbus>`, `/I=<current>`; the `else` branch with
  `/P /H /T /O /F /Q /G` (and the rest of the weather fields) is skipped entirely.
- The comment above says "send INA226 Werte abwechselnd zu normal Pos" (alternate with the normal position). The
  alternation exists only as commented-out TEST lines. **Unfinished design, not a deliberate trade-off.**
- A set `--parm` (`node_parm`) switches all automatic fields off (`loop_functions.cpp:5673`); the telemetry string
  can carry `vbus` and `vcurrent` (`loop_functions.cpp:6785-6795`). That is today's workaround.
- `/V=5` probably marks the frame type for the server; check what the server and map do with it before changing it.

### 4.2 INA226 in the WebUI

Already present: info page `web_functions.cpp:4006` (vBUS, vSHUNT, vCURRENT, vPOWER), weather JSON `TYP:"W"`
keys `VBUS VSHUNT VAMP VPOW` (`command_functions.cpp:8358`), WX sensor table row (`WEB-WX-01`, `35ae3418`).

### 4.3 EXTUDP delivery status

| Status (ack_attribution.h) | Where it arises                                  | BLE / WebUI | EXTUDP       |
| -------------------------- | ------------------------------------------------ | ----------- | ------------ |
| 0x00 Node ACK (heard)      | `lora_functions.cpp`, first heard repeat only    | yes         | **no**       |
| 0x01 Gateway / Server      | `udp_frame.cpp:474` (UDP gateway frame)          | yes         | yes, `"udp"` |
| 0x02 Peer ACK via UDP      | same call site                                   | yes         | yes, `"udp"` |
| 0x02 Peer ACK via LoRa     | `lora_functions.cpp`                             | yes         | **no**       |
| 0x03 Failed                | `lora_functions.cpp:3596` (retry ladder gave up) | yes         | **no**       |
| 0x04 Held (store node)     | `lora_functions.cpp:2022`                        | yes         | **no**       |
| accepted / queued          | does not exist as an event                       | -           | -            |
| transmitted over RF        | does not exist as an event                       | -           | -            |

- `queueExternAck()` (`extudp_functions.cpp:1128`) has one caller. It sends directly (`sendExternJson()`), not via the
  two-slot extern ring (advisor finding W6b: race between tasks).
- Refusals already go back: back-pressure notices (QRS/QRT/QTA/QRV) for `ORIGIN_EXTUDP` go to the sender via
  `sendExternNotice()` (`loop_functions.cpp:4783`, BP-01), framed as a `msg` datagram so McApp shows them.
- **Correlation gap (not in his post, found in the check):** `getExtern()` (`extudp_functions.cpp:590-610`) hands the
  text to `sendMessage()` and returns nothing to the sender. The EXTUDP peer never learns the `msg_id` the node
  assigned, so it cannot match any ACK datagram to its own message. Every status beyond today's needs this first.
- McApp `udp_handler.normalize_extudp_ack` accepts `status` 0..2 only; anything else is dropped. New status values
  need a McApp change and a note for other clients.

### 4.4 ESP32 / nRF52

- Upstream: the gateway ACK block exists twice (`src/esp32/udp_frame_esp32.cpp:485`,
  `src/nrf52/udp_frame_nrf52.cpp:436`), identical call. Fork: unified in `src/udp_frame.cpp`.
- The missing statuses (0x00, LoRa 0x02, 0x03, 0x04) all arise in shared `lora_functions.cpp`, so no platform split.
- Any upstream PR must touch both upstream copies (review rule R1).

## 5. Design notes for the dev phase

### 5.1 INA226 and the position frame

| Option                                      | Effect                                                           | Note                                               |
| ------------------------------------------- | ---------------------------------------------------------------- | -------------------------------------------------- |
| A. Alternate INA226 frame and weather frame | Both data sets reach the server, half the rate each              | What the code comment intended; smallest change    |
| B. Separate switch "transmit INA226"        | Off: INA226 local only, weather stays; on: today's behaviour     | Covers the reporter's wish without breaking users  |
| C. Measurements out of the position message | Position stays short, sensors get their own frame with more room | Operator direction; wire-format change, server too |
| D. INA226 always local only                 | Breaks every station that uses `/U` `/I` on server and map       | Rejected as default                                |

- B is compatible with A and C and could come first. C is the larger concept and belongs with the telemetry frame
  work (`ext_udp_telemetry.md`, WX-01).
- Byte budget: every option has to be checked against the APRS/LoRa frame length (review rule R4).

### 5.2 EXTUDP status

Order of work:

1. **Correlation first.** On accepting an EXTUDP message, send an "accepted" datagram with the assigned `msg_id`
   (optionally echo a client-supplied reference id from the incoming JSON). Without it no later status is usable.
2. **Wire the existing statuses** 0x00, LoRa 0x02 (`via:"lora"`), 0x03, 0x04 through `queueExternAck()`; keep the
   status numbers identical to `ack_attribution.h` and to the BLE ack frame.
3. **"Transmitted over RF"**: define first (first TX-done of the ring slot? every retry?), then decide whether it is
   worth a datagram.
4. McApp: extend `normalize_extudp_ack` to the new values in the same step; document the datagram for clients
   (`ext_udp_telemetry.md` or a client-integration note like `client-integration-extudp-originator-keys.md`).

Open questions for the operator:

- Is "accepted" a status value in the `ack` datagram or its own `type`?
- Status only for EXTUDP-originated messages, or for every own message (WebUI, BLE, serial) as well?
- INA226: B first, or straight to C together with the telemetry frame?

## 6. Next steps

- Christmas dev phase: decide the open questions in 5.2, then implement 5.2 steps 1-2 and option B on `fork-dev`.
- Report back in #1319 when the fork has it; upstream PR afterwards via `/submit-pr`.
