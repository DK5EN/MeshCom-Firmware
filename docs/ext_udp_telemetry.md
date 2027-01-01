# Extern-UDP interface extension: external sensor values in the position beacon

Extends the existing JSON UDP interface (port `1799`, `src/extudp_functions.cpp`)
with a new incoming message type `"tele"`, which lets an external client
supply sensor values the node has **no physical sensor of its own** for
(see §3). The values are written directly into the node's
sensor variables (`meshcom_settings.node_temp`, `node_hum`, `node_press`, ...)
and therefore flow automatically into the next position beacon — exactly like
a node with real sensor hardware (e.g. `/T=23.9/H=34.3/Q=1013.6` in the APRS
comment). To any receiving station (and any monitor/dashboard), they are
indistinguishable from genuine sensor data.

Implemented in `src/extudp_functions.cpp`, function `handleExternTelemetry()`
(called from `getExtern()`).

> **History note:** An earlier version of this extension sent the values as a
> separate APRS telemetry packet (`T#...`, destination address `100001`). That
> was dropped because common monitors/dashboards (demonstrably including the
> MeshCom firmware itself via `sendExtern()`) only ever evaluate the sensor
> fields embedded in the position beacon, never standalone `T#` packets. This
> version therefore writes directly into the sensor variables instead.

---

## 1. Message format (client → node)

UDP packet to the node, port `1799`, JSON payload — all fields optional, only
the fields present are applied:

```json
{
  "type": "tele",
  "temp": 23.3,
  "hum": 60,
  "press": 1018.5,
  "temp2": 0,
  "qnh": 1018.5,
  "gasres": 0,
  "co2": 0,
  "wind": 12.5,
  "gust": 21,
  "wdir": 270,
  "rain1h": 0.4,
  "rain24h": 6.2
}
```

| Field    | Target variable                   | APRS comment field in `PositionToAPRS()` |
| -------- | --------------------------------- | ---------------------------------------- |
| `temp`   | `meshcom_settings.node_temp`      | `/T=`                                    |
| `hum`    | `meshcom_settings.node_hum`       | `/H=`                                    |
| `press`  | `meshcom_settings.node_press`     | `/P=`                                    |
| `temp2`  | `meshcom_settings.node_temp2`     | `/O=`                                    |
| `qnh`    | `meshcom_settings.node_press_asl` | `/Q=`                                    |
| `gasres` | `meshcom_settings.node_gas_res`   | `/G=`                                    |
| `co2`    | `meshcom_settings.node_co2`       | `/C=`                                    |

`/G=` and `/C=` go out for a value greater than 0 from outside, also with the node's own BME680 /
MCU811 switched off (`--811 on` is not needed).

### Wind and rain

These five are **not** part of the position beacon and send none.

| Field     | Content                       | Range   |
| --------- | ----------------------------- | ------- |
| `wind`    | wind speed, km/h              | 0..400  |
| `gust`    | wind gust, km/h               | 0..400  |
| `wdir`    | wind direction, degrees       | 0..360  |
| `rain1h`  | rain in the last hour, mm     | 0..500  |
| `rain24h` | rain in the last 24 hours, mm | 0..2000 |

- They are used by the telemetry channels (`--values wind,gust,wdir,rain1h,rain24h`) and by the
  APRS-IS weather report (`docs/aprs_is_wx.md`).
- A value expires 2 hours after it was last received. `0` is a reading. `"wind": null` removes the
  value at once; a field that is left out stays as it is.
- Only JSON numbers inside the range are taken; anything else is refused and the old value stays.
- `wind` and `gust` are refused while the node's own anemometer measures.

There is no channel-name/unit field anymore — the meaning of each value is
fixed by its APRS comment field (identical to real sensor hardware).

### Example

```json
{ "type": "tele", "temp": 23.3, "hum": 60, "press": 1018.5 }
```

Sets `node_temp=23.3`, `node_hum=60`, `node_press=1018.5`. `temp2`/`qnh`/`gasres`/`co2`
remain unchanged (no value in the JSON = no change to that variable).

---

## 2. What the node does afterwards

1. **Immediate position beacon** (only for the seven beacon values of section 1): The node immediately triggers a position
   beacon (`sendPosition(0x9999, ...)`, the same mechanism as the `--sendpos`
   console command), instead of waiting for the next scheduled beacon
   (default every 30 minutes, `POSINFO_INTERVAL`).
2. **On-air format:** The values appear as part of the normal `!` position
   packet, e.g.
   `DH1FR-2>*!5051.09N/00906.45E#.../B=100/A=000827/P=1018.5/H=60.0/T=23.3/N5/R=...`
   — no separate telemetry packet, no `PARM.`/`UNIT.` header lines needed.
3. **Persistent, not one-shot:** Unlike the earlier `"T:"` version, the values
   are **not** reset after being sent — they stay set and flow into **every**
   subsequent position beacon (including the regular ones every 30 minutes)
   until overwritten by a new `"tele"` message or the node restarts.

---

## 3. Limitations (please note in client implementations)

- **Protects real sensor hardware, value by value.** A value that one of the node's own
  detected sensors measures is refused; every other value of the same datagram is accepted.
  Refused names are logged in one line (`ext.fail what=tele why=real_sensor text="temp,hum"`).
  If nothing is accepted, no position beacon is sent.
  - "Measures" means: the own sensor delivered a good reading of that quantity within the last
    3 minutes. A sensor that is switched on but missing blocks nothing. The SHTC3 (RAK4631) is the
    exception: once detected it always blocks `temp2` and `hum`.
  - `qnh` is also refused when an own sensor measures pressure (the node derives QNH from it).
  - Right after the start, before a sensor's first reading, its values are still accepted; the
    sensor overwrites them with its first reading.
- **Only plausible values.** A number, also as text (`"23.5"`), inside the range of the field is
  taken: `temp` and `temp2` -55..125, `hum` 0..100, `press` 300..1100, `qnh` 850..1100, `gasres`
  0..9999.9, `co2` 0..8192. `0` removes a value, except for a temperature, where it is a reading.
  Anything else is refused and logged (`why=bad_value`), the old value stays.
- **No acknowledgement for `tele`.** A `tele` datagram is "fire and forget" —
  there is no response on port 1799. Success or rejection is only visible in
  the node's serial log (`ext.tele temp=23.3 hum=60.0 …` resp.
  `ext.fail what=tele why=real_sensor text="…"` / `ext.fail what=tele why=no_field`).
  A `msg` datagram, in contrast, is answered since `v4.40a.12.05`: one
  `msgid` datagram on acceptance, then `ack` datagrams with the delivery
  status 0..4 (EXTUDP-STATUS-01, see §7 and
  `docs/client-integration-extudp-delivery-status.md`).
- **No sender validation.** Like the existing `dst`/`msg` message, this
  channel is reachable by any device on the same LAN (no IP allowlist). No
  new security risk compared to the status quo, but no additional protection
  either.
- **No free-form channel-name field anymore.** Only the fixed fields of section 1 are read; other
  keys are ignored.

---

## 4. Error cases (log messages on the node)

| Log message                                      | Cause                                                                    |
| ------------------------------------------------ | ------------------------------------------------------------------------ |
| `ext.fail what=tele why=real_sensor text="temp"` | Own sensors measure the named values; the other values are still applied |
| `ext.fail what=tele why=bad_value text="wind"`   | Wind / rain value that is no number or out of range; the old value stays |
| `ext.fail what=tele why=no_field`                | None of the known fields were present in the JSON                        |

Accepted wind / rain values are logged as `ext.tele wind=... gust=... wdir=... rain1h=... rain24h=...`
(`-` = no value).

---

## 5. Unchanged behavior

- The existing `{"type":"msg","dst":"...","msg":"..."}` message keeps working
  unchanged (separate code path, untouched).
- The outgoing `sendExtern()` telemetry (`"type":"tele"` from the node to the
  client, on received position packets) is a separate, unchanged mechanism.
  After a successful injection it will automatically reflect the new values
  (since it now reads the real `node_temp`/`node_hum`/... variables).
- Nodes that never receive a `"tele"` message behave exactly as before — the
  new code only becomes active when a matching UDP message actually arrives.
- `--gateway`/`--track` settings are **not** relevant to this mechanism
  (unlike the earlier `"T:"` version) — the position-beacon code path
  (`sendPosition()`) always places packets in the local LoRa TX buffer
  regardless of those settings.

---

## 6. Outgoing `tele` datagram (node → client)

For every position frame the node forwards to the Extern-UDP peer it also sends a
`{"type":"tele",...}` datagram, built in `src/extern_tele_json.h`. Both shapes carry the
same keys with the same physical meaning:

| Key            | `src_type:"node"` (own sensor)    | `src_type:"lora"` (relayed node) | Unit / Q-group                                    |
| -------------- | --------------------------------- | -------------------------------- | ------------------------------------------------- |
| `qfe`          | `meshcom_settings.node_press`     | APRS `/P=`                       | hPa, station pressure (QFE)                       |
| `qnh`          | `meshcom_settings.node_press_asl` | APRS `/Q=`                       | hPa, reduced to MSL per ISA (QNH)                 |
| `pressure_alt` | not present                       | APRS `/F=`                       | m, pressure altitude vs 1013.25                   |
| `din`          | own MCP23017 port A               | APRS `/D=`                       | 8-char bit string GPA0..GPA7, '0' for output pins |

`din` is omitted entirely (no key, not an empty string) when the sender has no MCP23017.

**Fixed 2026-09-05 (TLM-04):** firmware up to and including 4.35p wrote the `/F=` value under
`qfe` for `src_type:"lora"`, so a relayed BME680 node (which always sends `/F=` and suppresses
`/Q=`) showed its pressure altitude in metres as "hPa" on a dashboard, e.g. `"qfe":191`. A client
that talks to a gateway on older firmware can recognise the case by `src_type:"lora"`,
`qnh` = 0 and a `qfe` below about 850. Since the fix `qfe` is the `/P=` pressure and the altitude
moved to its own key.

---

## 7. Outbound datagram type contract (node → client)

Sections 1–6 above document only the **inbound** direction (`"msg"`, `"tele"`). Everything the
node sends back out on port `1799` also carries a `"type"` key, but until now that outbound
contract had no single written answer — this section is it (DR-18,
`docs/testplan/drift-matrix.csv`).

| `type`    | Built in                                                                 | Sent from                                                                                                                                                                                                  | Trigger                                                                                             |
| --------- | ------------------------------------------------------------------------ | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | --------------------------------------------------------------------------------------------------- |
| `"pos"`   | `sendExtern()` (`src/extudp_functions.cpp`, 0x21 branch)                 | `sendExtern()` directly, or deferred via `queueExtern()`                                                                                                                                                   | A GATE frame carrying a position (`msg_type_b`/`msg_type_b_lora` 0x21) reaches EXTUDP               |
| `"msg"`   | `sendExtern()` (0x3A branch)                                             | same                                                                                                                                                                                                       | A GATE frame carrying text (0x3A) reaches EXTUDP                                                    |
| `"tele"`  | `externTeleJsonNode()`/`externTeleJsonLora()` (`src/extern_tele_json.h`) | `sendExtern()`, alongside a `"pos"` datagram, for `src_type "node"`/`"lora"`                                                                                                                               | See §6 above                                                                                        |
| `"ack"`   | `buildExternAckJson()` (`src/udp_frame.h`)                               | `queueExternAck()` sends directly (server `:ack`/`:rej`); every other site goes through `externAckMirror()` and two 4-slot rings drained in `flushExternQueue()`; NOT through `sendExtern()`'s type switch | Every site that builds the BLE 0x41 status frame for an own message, status 0..4 (EXTUDP-STATUS-01) |
| `"msgid"` | `buildExternMsgIdJson()` (`src/udp_frame.h`)                             | `getExtern()` (`src/extudp_functions.cpp`), directly, before any ack of the same id                                                                                                                        | An inbound `msg` datagram accepted by `sendMessage()` (`BP_SEND_OK`), once                          |

`"ack"` is the DR-18 part 2 addition (implemented 2026-09-17, wave W6):

```json
{
  "type": "ack",
  "msg_id": "1A2B3C4D",
  "status": 1,
  "from": "OE1XYZ-12",
  "via": "udp"
}
```

`status` matches `ack_attribution.h`'s BLE ack status byte verbatim (0 Node ACK, 1
Gateway/Server, 2 Peer ACK, 3 failed, 4 held by a store node). Until `v4.40a.12.05` only 1 and 2
were sent, and only for server-relayed acks. The client contract (`msgid` reply, statuses,
ordering, matching rules): `docs/client-integration-extudp-delivery-status.md`. Why the ack is a
separate sender rather than a widened `sendExtern()` type switch: `docs/architecture/11-wire-format.md`
§6.3.

Every outbound type above is sent unauthenticated to whatever IP `meshcom_settings.node_extern`
resolves to — same "no sender/receiver validation" caveat as §3 for the inbound side.

---

## 8. Register query (client → node, answer node → client)

Read-only access to the BLE config registers (the JSON frames the phone app gets on connect), over
the same EXTUDP socket. Implementation: `src/ext_reg.h` (parse, secret filter, framing, limiter,
host-tested in `test/test_ext_reg`), glue in `src/extudp_functions.cpp`.

Request, one datagram to `<node-IP>:1799`:

```json
{ "type": "reg", "q": "SN" }
```

`q` is one register name, matched exactly and case-insensitively: `TM`, `W`, `IO`, `I`, `IS1`,
`IS2`, `G`, `SE`, `S1`, `SW`, `S2`, `SN`, `SN1`, `AN`, `SA`, `CONFFIN`, or `all`.

Answer: the register frame as the phone gets it, secret members removed, `"type":"reg"` as the first
member (one datagram per register, at most 257 bytes):

```json
{
  "type": "reg",
  "TYP": "SN1",
  "VIA": true,
  "VIACALL": "OE1KFR-12",
  "ASYM": false,
  "TZ": "CET-1CEST,M3.5.0,M10.5.0/3",
  "MHOP": 5,
  "MTU": 1500,
  "VOLT": false,
  "NCON": false
}
```

(on the wire the answer is compact, without spaces). The members are those of the BLE frame; their
meaning is the BLE register documentation. `all` answers with every register this build has, one
datagram each, 100 ms apart, and ends with `{"type":"reg","q":"all","done":true}`.

| Answer                               | Meaning                                                                                 |
| ------------------------------------ | --------------------------------------------------------------------------------------- |
| `{"type":"reg","err":"unknown"}`     | `q` missing or not in the list                                                          |
| `{"type":"reg","err":"unavailable"}` | no such register in this build or state (e.g. `AN` on RAK4631, `IS2` without a charger) |
| nothing                              | not accepted: see the rules below                                                       |

Rules:

- Only when EXTUDP is on (`--extudp on`) and the peer IP is resolved. Otherwise no answer.
- The answer goes only to the configured `node_extern` IP, port `1799`, never to the sender's
  address (no reflection). Nothing is sent over LoRa, no phone needs to be connected, and a
  connected phone does not see these frames.
- The input has no authentication, so at most one query per second is accepted. Queries inside that
  second, and queries while an `all` run is still going (about 2 s), are dropped silently. With
  `INSTRUMENT` builds or `--loradebug` the node logs `[EXT] reg: dropped ...`.
- Secrets never leave: a member is removed when its key, case-insensitive, is `BPIN` or `WSPWD` or
  contains `PWD`, `PASS`, `PW`, `KEY`, `SECRET` or `TOKEN`. This is by name, so it holds for fields
  added later; a new field with a harmless-looking name must be reviewed. The phone frames are not
  changed: the app still gets `BPIN` and `WSPWD`.
- Values are not filtered: free text such as `ATXT`, `NAME`, `PARM` and the WiFi `SSID` is sent as
  stored.

The reply goes to the configured peer. `--extudpip` takes effect at once, without switching EXTUDP off and on. On a RAK the peer must be a dotted IP address: it has no resolver, so a hostname leaves the socket closed and the serial console says why.
