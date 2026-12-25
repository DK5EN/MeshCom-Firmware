# MeshCom Wire Format — LoRa Frames, Server UDP, EXTUDP JSON, BLE Phone Protocol

Status: **descriptive reference**, written 2026-08-21 against firmware 4.35p. It describes what the code
does, with file and function names as anchors, and with byte-level examples from frames captured on
433.175 MHz. It is not an upstream-normative specification: where the wire format is ambiguous, the
decoder in `src/aprs_functions.cpp` decides.

Addendum 2026-12-25: all sections checked against firmware 4.41 and updated; delivery rules, relay and
length rules, time sync and the web login (§7) added.

Purpose: precise enough to implement test doubles for a node, a gateway, a server and a BLE peripheral.
Raw-frame vectors are listed in §6.

Layers covered:

1. [LoRa on-air frame](#1-lora-on-air-frame) — what nodes exchange over radio
2. [Server UDP protocol](#2-server-udp-protocol-port-1990) — gateway ↔ MeshCom server
3. [EXTUDP JSON sideband](#3-extudp-json-sideband-port-1799) — node ↔ local consumer
4. [BLE phone protocol](#4-ble-phone-protocol) — node ↔ app (Nordic UART service)
5. [INTERLINK](#5-adjacent-protocol-interlink-not-spoken-by-the-firmware) — adjacent, not firmware
6. [Reference vectors](#6-reference-vectors)
7. [Web login](#7-web-login) — browser or script ↔ node

---

## 1. LoRa on-air frame

Decoder: `decodeAPRS()`; encoder: `encodeStartAPRS()`/`encodePayloadAPRS()`/`encodeAPRS()` (all in
`src/aprs_functions.cpp`).

Frame limits: the encoder emits at most **254 bytes** — `encodeAPRS()` clamps everything before the
trailer to 245 bytes (`UDP_TX_BUF_SIZE` = 255 minus 10) and then appends the 9-byte trailer `0x00`, HW,
MOD, FCS (2), FW, LASTHW, FW-sub, `0x7E`. The decoder accepts 16 to `MAX_APRS_FRAME_SIZE` = 340 bytes.

### 1.1 Layout

```
offset  size  field
0       1     payload type: 0x3A ':' text | 0x21 '!' position | 0x40 '@' hey / neighbour report
1       4     msg_id, unsigned 32-bit LITTLE-ENDIAN
5       1     flags + hop nibble (see 1.2)
6       var   source path, printable ASCII, terminated by '>'   (max 119 characters)
..      var   destination, printable ASCII, terminated by a REPEAT of the type byte
..      var   payload, ASCII, terminated by 0x00
..      1     HW id of the ORIGINATING node (hardware table, e.g. 9=RAK4631, 43=Heltec V3)
..      1     MOD byte: (modulation & 0x0F) | (country_code << 4) of the LAST hop (rewritten by every relay)
..      2     FCS, BIG-ENDIAN 16-bit (see 1.3)
..      1     FW version of originator (decimal, e.g. 35 = 4.35; values 1..34 are rejected)
..      1     LASTHW: bit7 = "last hop is the sending station itself", bits 0..6 = HW id of the LAST hop
..      1     FW sub-version, ASCII char (e.g. 'p'); 0x00 and 0x7E are read back as '#'
..      1     0x7E end marker
```

The trailer fields after the FCS are parsed "if present": decoders must tolerate their absence (senders
without the end marker are on the air), encoders must always write all of them.

**FW sub-version: `0x7E` is reserved (DR-27).** `encodeAPRS()` replaces `0x00` by `'#'`, but writes
`0x7E` verbatim; the decoder then reads it as `'#'` and takes the next byte as the end marker. The
encoder is deliberately not changed (it would need a fleet-wide agreement for a value no release uses).
A test double must never emit `0x7E` there. `test/test_aprs_epilogue` pins the behaviour.

**msg_id composition.** Nodes build it as `((gw_id & 0x3FFFFF) << 10) | (counter & 0x3FF)`: 22 bits of
the MAC-derived gateway id, low 10 bits a per-node message counter. The counter wraps at **1000, not
1024** (`msgIdAdvance()`, `src/msgid_counter.cpp`), because the ack-request suffix `{NNN` is rendered
`%03i` from the same counter. A test node must reproduce composition and wrap.

### 1.2 Byte 5 — flags + hop

`decodeAPRS()` and `encodeStartAPRS()`:

```
bit 7  0x80  msg_server   frame has passed a gateway/server
bit 6  0x40  msg_track    tracking flag
bit 5  0x20  msg_app_offline  "app was offline" marker, see below
bit 4  0x10  msg_mesh     mesh (relay) enabled — encoder sets it from bMESH
bits 0-3     max_hop      remaining hop budget (decrements on relay)
```

`msg_app_offline` is a catch-up marker for the phone app, not a gateway flag and not a send inhibit. It
is set only on the BLE copy of a received frame while no phone is connected (LoRa and server path alike);
the relayed or re-sent frame keeps the received value. Local notice frames set it too, so the app does
not announce them.

Hop budget defaults: text 4, position 2, ceiling `MAX_HOP_LIMIT` = 7 (`src/configuration_global.h`).
Who sets it and who limits it: §1.10.

### 1.3 FCS

Plain 16-bit **byte sum** (not a CRC): sum of all frame bytes from offset 0 up to and **including** the
HW and MOD bytes, stored big-endian (`aprsFcsSum()`). Frames failing the check are discarded.

### 1.4 Path and destination

- Source path: comma-separated callsign list, **originator first**; each relay appends its own call
  (`appendCallToPath()`, which refuses to grow the path beyond `MC_PATH_MAX_CHARS` = 119, because the
  decoder scans 120 bytes including the `>`). `msg_source_call` = first element, `msg_source_last` =
  last element. Both must pass `checkRegexCall()` (`src/regex_functions.cpp`); other frames are dropped.
- Destination: `*` = broadcast; a numeric group (`9999`, `20`, ...); or a callsign for a direct message
  (DM). Non-group destinations must pass the callsign check too. The field may carry a routing prefix
  `VIA,DEST` (`checkVia()`, `src/via_functions.cpp`); the decoder keeps the whole field as
  `msg_destination_path` and the last comma element as `msg_destination_call`, and checks only the latter.
- Callsign grammar: letters, digits and an optional `-SSID`; no `/`. A country prefix (`SV/OE3WFA`) or
  suffix (`OE3WFA/P`) is refused by `--setcall` and the web setup, and receivers drop such frames. Use
  the home call with an SSID.

#### 1.4.1 HEY beacons and neighbour reports

- HEY: a `0x40` frame with destination `H`, or `HG` while the sending gateway has its server
  (`sendHey()`), payload `R<n>;` with `n` = the sender's neighbour count.
- Each hop that handles a HEY appends `NCNT,RSSI,SNR;` (`appendHeySignalReport()`): its neighbour count,
  the RSSI **as a positive number** (118 means -118 dBm) and the SNR. Mesh relays append before
  re-transmitting, gateways before the server upload. Example `R0;5,118,7;`. The chain carries no
  callsigns (the i-th group belongs to the i-th relay in the path) and ends before the receiver's own
  hop. Nothing is appended beyond `HEY_PATH_PAYLOAD_MAX`.
- A gateway uploads a heard HEY with its own report and its own call appended to the path, also when
  the frame already came through a server. It never uploads its own HEY as sent; it does upload the
  **echo** of its own HEY heard back from a relay, unchanged (`src/hey_echo_upload.h`).
- `HN` is the neighbour report (`sendNbrReport()`): hop budget 0, never relayed, sent by every node
  5 min after boot and then every 15 min (plus jitter). `HN` is only valid on a `0x40` frame.

### 1.5 Acknowledgements

- A DM requests an ack by appending `{NNN` to its payload — **no closing brace** — where `NNN` is the
  sender's 3-digit message counter (`sendMessage()`). One path does emit a closing brace: `{pong}{NNN}`
  replies (`pongFormatPayload()`, `src/pong_format.h`). Parsers accept `{NNN` with an optional `}`.
- The addressed node answers with a normal **text frame** (`0x3A`) with payload `%-9.9s:ack%03i`
  (`SendAckMessage()`): the destination call space-padded or truncated to **exactly 9 characters**, then
  `:ackNNN` (or `:rejNNN`), e.g. `DK5EN-98,DK5EN-91>DK5EN-90:DK5EN-90 :ack063`. The one exception is
  destination `WLNK-1` (`ack%04i`, no padding). Parsers match `:ack[0-9]+` anywhere in the payload.
- Gateways with a live server emit a **compact binary ack** for broadcast, group, WLNK and SOTA
  messages, not for DMs
  (`gwAckBuildPair()`, `src/gw_ack_frame.h`; two byte-identical copies):

  ```
  [0]     0x41  MSG_TYPE_ACK
  [1..4]  this ack frame's own msg_id, LE (from millis())
  [5]     0x80 (server flag) | max_hop (7-bit)
  [6..9]  the ACKED message's msg_id, LE
  [10]    ack level, 0x01 (gateway)
  [11]    appendix length n: 0x00 in every frame this firmware builds
  ```

  Byte 5 is the discriminator: a receiver accepts an ack if it is at least 12 bytes, `[0]` = `0x41`,
  bit 7 of `[5]` is set and `[5] & 0x7F` <= 7 (`isPlausibleAckFrame()`, `src/ack_functions.h`). `[10]`
  and `[11]` are never a reason to reject.

  No path, no FCS, no trailer. `decodeAPRS()` returns `0x41` without filling any field; the processing
  is in `src/lora_functions.cpp` (`ackRxDecide()`, `src/ack_rx_core.h`).

- `0x3C` (`<`, LoRa-APRS) frames are passed through undecoded.

#### 1.5.1 Mixed firmware

A 15-byte form is accepted: `[11]` = 3 followed by a 22-bit gateway hash in `[12..14]`, little-endian
(`ackWireAppendixLen()`, `src/ack_attribution.h`). No sender of it exists in this repository. Rules for
any longer ack:

| Node                        | Behaviour                                                                        |
| --------------------------- | -------------------------------------------------------------------------------- |
| Old relay                   | forwards 12 bytes: the appendix is lost, the ack arrives                         |
| Current relay               | forwards 12 or 15 bytes as accepted                                              |
| Receiver, unknown appendix  | treats the frame as a plain 12-byte ack, never drops it                          |
| Dedup, retry stop, app info | use bytes 1..4 and 6..9 only, so old and new nodes see the same ack              |
| Server                      | not reached by binary acks; on the server path an ack is the text `:ackNNN` (§2) |

#### 1.5.2 DM delivery rules

- **Duplicate detection at the receiver** is by source call and `NNN` (plus payload length and CRC),
  16 entries for 1 h, shared by the LoRa and the server path (`src/dm_dedup.h`). A duplicate is not
  shown or forwarded again, but acked again.
- **Repeated acks** go out at most once per 30 s per sender and number (`src/reack_limiter.h`; the first
  ack counts).
- **`{` in DM text** is replaced by `(` by the sender, because it would break the `{NNN` parse. A leading
  `{ping}` or `{SET}` tag is kept (`src/dm_text_escape.h`).
- **Repeats:** an own DM is sent up to 4 times about 40 s apart until acked. Repeat `k` changes bits
  10-11 of the msg_id (`pnRetryId()`, `src/pn_retry.h`) and keeps `msg_id >> 12` and `{NNN`. `{ping}`,
  `{CET}`, `{MCP}`, `{SET}` and RM1 replies go out once.
- An own text goes out at least once over LoRa, also when its echo arrives from the server first (only
  a text of a KISS client is released by such an echo). An own group text stops repeating once it was
  heard or acked.

### 1.6 Annotated example (captured on air)

Corpus frame `f001` — position beacon, DL2JA-1 relayed by DL2JA-2, received at RSSI -109 dBm:

```
21                                       type '!' position
AB 13 F1 E9                              msg_id = 0xE9F113AB (LE)
91                                       flags: 0x80 server | 0x10 mesh; hop = 1
44 4C 32 4A 41 2D 31 2C                  "DL2JA-1,"
44 4C 32 4A 41 2D 32 3E                  "DL2JA-2>"
2A                                       "*" destination (broadcast)
21                                       '!' destination terminator (= type byte)
34 38 32 35 2E 33 35 4E 5C ...           payload "4825.35N\01147.19E-Marzling#Werner/R=9;"
00                                       payload terminator
2B                                       HW id 0x2B = 43 (Heltec V3)
88                                       MOD: mod 8, country 8 (EU8)
13 2F                                    FCS = 0x132F (big-endian byte sum)
23                                       FW version 0x23 = 35 (4.35)
AB                                       LASTHW: 0x80 (last hop = sender) | hw 0x2B
70                                       FW sub 'p'
7E                                       end marker
```

### 1.7 Control payloads in text frames

Some `0x3A` text payloads are control traffic, not chat. The receiving node consumes them in
`sendDisplayText()` (`src/loop_functions.cpp`):

| Prefix                     | Meaning                                                                                                                                                                                                                                                                                                     |
| -------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `{CET}YYYY-MM-DD HH:MM:SS` | Time beacon, payload in UTC. Sets the clock only if no better source holds it; see §1.7.1.                                                                                                                                                                                                                  |
| `{SET}N;M;`                | Sets the node's text hop budget `max_hop_text` = `N`: production firmware takes 1..6, any other value leaves it unchanged, and ignores the position field `M`. Not authenticated.                                                                                                                           |
| `{MCP}…` / `{mcp}…`        | Remote IO switching: payload carries a 3-digit sequence check derived from the frame's own `msg_id & 0x3FF`, a password checked against `node_passwd`, and `A<n>` or `B<n>` with `ON`/`OFF`. The mapping to `--setout` is inverted: `ON` runs `--setout <pin> off`, anything else runs `--setout <pin> on`. |
| `{ping}` / `{pong}`        | Connectivity test with RSSI/SNR display echo.                                                                                                                                                                                                                                                               |
| `:ackNNN` / `:rejNNN`      | Text-level acknowledgement (§1.5).                                                                                                                                                                                                                                                                          |
| `RM1 <ctr> <cmd> <tag>`    | Authenticated remote-management command DM to the exact own call (§1.9). Never shown, never stored.                                                                                                                                                                                                         |
| `:stoNNN`                  | Store-node custody notice (§2.3.1).                                                                                                                                                                                                                                                                         |

#### 1.7.1 Time sync with `{CET}`

**Source rank** (`src/time_rank.h`): NTP > GPS > manual (phone, `--settime`, serial) > RTC > `{CET}` >
time stored before boot. After NTP or GPS has set the clock, `{CET}` does not set it until reboot; a
manual time holds 1 h, an RTC time 6 h. A currently working NTP, GPS or RTC source blocks `{CET}` too.
On a clock that was never set the first beacon applies.

**Filter for a clock that accepts beacons** (`src/cet_filter.h`):

| Beacon relative to the node clock | Effect                                     |
| --------------------------------- | ------------------------------------------ |
| first reference                   | applied                                    |
| 1 s to 600 s ahead                | applied                                    |
| more than 600 s ahead             | applied after two beacons agree (150 s)    |
| behind by up to 5 s               | ignored                                    |
| behind by more than 5 s           | applied after 3 such beacons within 30 min |

A year below the firmware's build year is rejected (`src/clock_valid.h`).

**Relaying** (`src/cet_age.h`, `src/cet_restamp.h`):

- A node relays or injects a `{CET}` frame only if its own clock is trusted (RTC, GPS fix or NTP) and the
  payload is within ±150 s of it; a queued stale one is dropped, a newer one replaces a queued one.
- A node with valid NTP, or with a GPS fix that delivers time, **rewrites the payload** in the copy it
  transmits: current UTC plus the frame's airtime, rounded to seconds, FCS recomputed, msg_id and length
  unchanged. Never from RTC, phone or manual time.
- Open: whether the server treats a rewritten copy as a duplicate of the original is not verified.

### 1.8 Position comment tail: the `/X=` key space

Encoder: `PositionToAPRS()` (`src/loop_functions.cpp`); decoder: `decodeAPRSPOS()`
(`src/aprs_functions.cpp`). The lat/lon head is covered by §1.1/§1.6.

#### 1.8.1 Grammar

The position payload (frame type `0x21`) is:

```
! ddmm.mm <N|S> <symbol-table-char> dddmm.mm <E|W> <symbol-char> [atxt] [#name] [tail]
```

- `ddmm.mm`/`dddmm.mm`: `%07.2lf`/`%08.2lf` degrees-minutes.
- `atxt`: free-text comment, optional, up to 25 bytes (`APRS_ATXT_WIRE_MAX`, also in the LoRa-APRS track
  frame, there without `#name`), UTF-8-safe truncated (`charset_wire_field()`); the bytes `{ } : ; , /`
  are stripped first because each is structure elsewhere in the wire format (`src/charset_filter.h`).
- `#name`: optional, `#` + `node_name`, only when a name is configured.
- `tail`: the `/X=` key sequence, §1.8.2. It starts right after the symbol char only when `atxt` and
  `#name` are both absent.

**Decode rule** (`decodeAPRSPOS()`, fields `pos_atxt` and `pos_name`): the comment/name region runs from
after the symbol char to the first `/X=`-style token (`/` + uppercase letter + `=`, or `/N` + digit
`1`-`9`), never a bare space or `/`. Within it, the text after the **last** `#` is the name; without a
`#` the whole region is the comment. `--setname` strips `#` from names, spaces are fine.

#### 1.8.2 The keys

One `snprintf` per key. "Set" names the tag set of the classic frame: **weather** (the normal case),
**INA226** (INA226 on and transmitted), **base** (`--parm` set with the base tags kept; `--parm` without
that sends no automatic value), **any** (independent of the set).

| Key   | printf format                 | Unit / meaning                                                                                             | Emit condition                                                           | Set                   |
| ----- | ----------------------------- | ---------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------ | --------------------- |
| `/A=` | `%06i` feet, negative `-%05i` | altitude                                                                                                   | altitude known (0 and negative are real)                                 | weather, INA226, base |
| `/B=` | `%03d`                        | battery percent, sent at 0 % too (absent means "no battery")                                               | battery hardware present                                                 | weather, INA226, base |
| `/P=` | `%.1f`                        | station pressure (QFE), hPa                                                                                | `press > 0`                                                              | weather               |
| `/H=` | `%.1f`                        | humidity, %                                                                                                | `hum > 0`                                                                | weather               |
| `/T=` | `%.1f`                        | temperature, °C                                                                                            | reading present (0.0 is a reading)                                       | weather               |
| `/O=` | `%.1f`                        | second/OneWire temperature, °C                                                                             | reading present                                                          | weather               |
| `/F=` | `%i`                          | **pressure altitude in metres, not a pressure**                                                            | `qfe > 0`                                                                | weather               |
| `/Q=` | `%.1f`                        | QNH, hPa                                                                                                   | `qnh > 0` and neither CCS811 nor BME680 on                               | weather               |
| `/G=` | `%.1f`                        | BME680 gas resistance; also sets `/V=3`                                                                    | value and BME680 on                                                      | weather               |
| `/C=` | `%.0f`                        | CO2, ppm; also sets `/V=2`                                                                                 | value and CCS811 on                                                      | weather               |
| `/S=` | `%.1f`                        | UV index 0.0 to 15.0; the decoder takes 0 to 20. Off by default (`--uvtag on`), needs server support       | `--uvtag`, LTR390 found, reading younger than 3 min (`src/pos_uv_tag.h`) | weather               |
| `/V=` | literal `2`, `3` or `5`       | telemetry layout key: the server picks the APRS-IS telemetry set by it and sends INA226 data only with `5` | INA226 (`5`); gas (`3`); CO2 (`2`, wins over `3`)                        | weather, INA226       |
| `/N`  | `/N%i` — **no `=`**           | neighbours of the last 60 min confirmed to hear this node too (`nbrNcnt()`), capped at 99                  | count > 0                                                                | weather, base         |
| `/R=` | `%i;` repeated, up to 6       | configured group-call list                                                                                 | at least one non-zero group                                              | any                   |
| `/Y=` | literal `1`                   | telemetry-beacon flag                                                                                      | telemetry beacon                                                         | any                   |
| `/D=` | 8 characters `0`/`1`          | MCP23017 port A input bits, GPA0 first ([`mcp23017-digital-field.md`](../mcp23017-digital-field.md) §3)    | MCP23017 answered at boot                                                | any                   |
| `/U=` | `%.2f`                        | INA226 bus voltage, V                                                                                      | INA226 set                                                               | INA226                |
| `/I=` | `%.1f`                        | INA226 current, A                                                                                          | INA226 set                                                               | INA226                |

A NaN reading drops only its own tag.

#### 1.8.3 Order, separator and the 100-byte budget

The leading `/` of each key is the only separator. Scan for `/X=` (or `/N` + digit) tokens, never split
on `/`: `/R=232;2321;` has no trailing `/`.

Order of the **classic frame** (builder not saved):

```
B  A  N  P  H  T  O  F  Q  G  C  R  V  U  I  D  Y  S
```

`/S=` is last so a short budget drops it first. The tag buffer takes 99 bytes; a tag that does not fit
whole is skipped, never cut (`posTagsAssemble()`). Tags plus `atxt` plus `#name` share 100 bytes
(`POS_TEXT_BUDGET`, `src/pos_text_budget.h`): if they exceed it, **`atxt` is dropped first**, then
**`#name`** (`posTextFit()`), with one `pos.invalid marker=txtdrop` log line per change.

**Builder frame** (once the position frame builder is saved, `node_posvals`):

- Comment and name stay in front; the tags follow **in the selected order**. Receivers must parse tags in
  any order.
- `/B /A /N /R` are always sent when the node has a value; `--parm` does not strip them.
- Optional values, with the longest tag (`src/pos_values.h`): `/P` 9 B, `/H` 8, `/T` 8, `/O` 8, `/F` 7,
  `/Q` 9, `/G` 9, `/C` 7, `/U` 8, `/I` 10, `/S` 7, `/D` 11. Values are clamped to their range.
- Comment, name and all tags at their longest must fit in 100 bytes, else saving is refused. A later
  text change that overflows drops the last selected values at send time, never the text.
- `/V=` follows the values left in the frame: `/U` or `/I` gives `5`, else `/C` gives `2`, else `/G`
  gives `3`. It stands after `/R=` and before `/Y=1`.
- Console: `--posvalues <list|none|off>` (`none` = mandatory parts only, `off` = classic frame); bare
  `--posvalues` and `--info` show the selection.

#### 1.8.4 Decoder tolerance

`decodeAPRSPOS()` reads every key above in one pass, in any order; a key occurring twice counts once
(first). A numeric value ends at `/`, a space or the payload end, is cut after 7 characters and counts as
absent if it is not a number. `/S=` outside 0..20 is absent. `/N` needs a digit `1`-`9` right after it
(at most 3 characters). `/R=` yields up to 6 groups (1..99999) and stops at the first invalid one. `/D=`
needs exactly 8 characters of `0`/`1`.

#### 1.8.5 Consumer notes

- **Never `split('/')` the comment**: anchor on the known key letters; older or foreign encoders may put
  `/` into free text.
- `/A=` is feet. The metre form (`%05i`) exists in the encoder but no caller uses it.
- `/Q=` can be absent on a node with a barometer (suppressed with CCS811 or BME680 on).
- `/F=` is metres, not hPa, although it sits between two hPa values.

#### 1.8.6 Spacing of position frames

Automatic position beacons (periodic, track, smart beaconing, turn and distance triggers, `--posshot`,
app position push, EXTUDP telemetry) are at least **60 s** after the last position transmission of any
kind (`POSINFO_AUTO_MIN_MS`; aprs.fi warns on shorter average intervals). Manual sends (`--sendpos`,
button) need **30 s** (`BEACON_SHOT_MIN_MS`, `src/beacon_rate.h`).

### 1.9 RM1 command DM

Authenticated remote management. A normal DM (`0x3A`) to the **exact own call** whose text starts with
`RM1 `. Decision record: [`adr-remote-hmac.md`](../adr-remote-hmac.md). Reference implementation and
vector generator: `tools/remote_cmd.py`; firmware: `src/remote_cmd.{h,cpp}`, `src/rm_runtime.cpp`,
`src/rm_queue.h`.

**Plaintext plus tag.** Command and reply are readable on the air. The tag authenticates, it does not
encrypt (amateur-radio law).

#### 1.9.1 Grammar

```
command  RM1 <ctr> <cmd>[ <args>] <tag>
reply    RM1 <ctr> ok <status> <rtag>
         RM1 <ctr> err <reason> <rtag>
```

- `ctr`: decimal 1..4294967295, no leading zeros, strictly greater than the node's persisted high-water
  mark. `0` is reserved for `sync`.
- `cmd` at most 15 characters, `args` at most 39, printable ASCII, **lower case** (only `RM1` is upper
  case), single spaces, no leading or trailing space.
- `tag` / `rtag`: 16 lower-case hex characters, the **last** token.
- `ok`/`err` as third token identify a reply; no command is called so. A reply text is at most 108
  characters. A command that does not parse is dropped without a reply.

#### 1.9.2 Canonical strings and tag

```
K          = SHA-256(node_passwd with trailing spaces stripped)             32 bytes
canonical  = "RM1|"  + dst + "|" + src + "|" + ctr + "|" + cmd [+ " " + args]
tag        = first 8 bytes of HMAC-SHA256(K, canonical), 16 lower-case hex
reply canonical = "RM1R|" + dst + "|" + src + "|" + ctr + "|" + result      (result = "ok ..." / "err ...")
reply tag  = same construction over the reply canonical
```

`dst` is the managed node's configured call, `src` the sender call from the frame (both with SSID, upper
case). A reply keeps the command roles (managed node, sender). `node_passwd` is at most 14 characters.

#### 1.9.3 Allowlist

Commands, arguments, reply texts and error tokens: [`rm1-commands.md`](../rm1-commands.md). Everything
not listed there is refused. Hard-blocked: `cleanflash`, `ota-update`, `dfu`, `deepsleep`, `setcall`,
`passwd`, `webpwd`, `btcode`, `setssid`, `setpwd`, `wifiset`, `updrepo`, `updchan`, `autoupdate`, `rm`,
`stor`, and any argument containing `--`, `;`, `{` or `%`.

**Refused, not rejected.** The target checks the tag before the allowlist. A validly tagged command that
is off the allowlist, has bad arguments or asks for a `txpower` out of range is answered (`err blocked`,
or `err range <min>..<max>`), counts no strike and consumes the counter like an executed one. A `sync`
with arguments is a silent strike. Check order: disabled, lockout, frame format, tag, then (not for
`sync`) reply cache, replay, rate, allowlist.

`status`: `s=` carries the switches in the order `G T D M W L` (gps, track, display, mesh, gateway, led;
upper case = on; `L` is missing on boards without LED). `p=<cur>/<min>/<max>` is the TX power in dBm,
also in the `radio` reply. The reply ends in `rs=<0|1>` (strict security). The sender learns `<min>` and
`<max>` per target from verified replies and refuses an out-of-range `txpower` itself.

#### 1.9.4 Examples

Vectors from `tools/tests/remote_cmd_vectors.json` (`tools/remote_cmd.py --gen-vectors`). Password
`secret`, managed node `DK5EN-90`, sender `DK5EN-1`:

| ctr | cmd + args     | canonical                                  | DM text                                |
| --- | -------------- | ------------------------------------------ | -------------------------------------- |
| 1   | `reboot`       | `RM1\|DK5EN-90\|DK5EN-1\|1\|reboot`        | `RM1 1 reboot 18f287b79c551022`        |
| 0   | `sync`         | `RM1\|DK5EN-90\|DK5EN-1\|0\|sync`          | `RM1 0 sync 4edaf48f44b63f31`          |
| 43  | `setout a2 on` | `RM1\|DK5EN-90\|DK5EN-1\|43\|setout a2 on` | `RM1 43 setout a2 on b9f9d30f5a4c89ed` |
| 44  | `txpower 2`    | `RM1\|DK5EN-90\|DK5EN-1\|44\|txpower 2`    | `RM1 44 txpower 2 8f627761e4db39ea`    |
| 46  | `display off`  | `RM1\|DK5EN-90\|DK5EN-1\|46\|display off`  | `RM1 46 display off 4d0dac9eaf89d168`  |

Key for `secret`: `2bb80d537b1da3e38bd30361aa855686bde0eacd7162fef6a25fe97bf527a25b`. Reply vectors (first
two: `DK5EN-90` answering `DK5EN-1`; third: password with trailing spaces; last: `DK5EN-92` answering
`DK5EN-14`, password `abcdefghijklmn`):

```
RM1 1 ok rebooting facf04f881d89cde
RM1 44 err range ade99d27f3001d3c
RM1 0 ok ctr=42 v=4.40a c639dacb86c267de
RM1 2 ok v=4.40a up=125 bat=87 heap=212 s=gtdMW p=14/2/22 018c2cf78fc2df3b
```

#### 1.9.5 Behaviour a test double or client must know

- **Silent on failure.** A bad tag or a counter at or below the high-water mark gets no reply.
- **Repeats.** A command (not a reply) goes on air without `{NNN` and repeats like a DM: copy 1 plus up
  to 3 repeats about 42 s apart, msg_id via `pnRetryId()`, payload byte-identical. No gateway, server or
  DM ack ends them; the sender's RM layer stops them when the reply for that `ctr` verifies. For a
  command composed by a client (serial, web, BLE, EXTUDP, KISS) the node has no key and stops on the
  first reply with that `ctr`, unverified (`src/rm_client_cmd.h`); the client verifies it. A copy already
  in flight can still go out. A reply is sent once; a lost one is recovered by the next command copy.
- **No answer.** The sender marks a command "no answer" after 171 s; the unanswered-send window is 276 s.
- **Lost reply.** The same `ctr` with a valid tag within 10 min re-sends the cached reply without
  executing again (at most one per 10 s).
- **Rate limit.** One accepted command or `sync` per 10 s; does not count toward the lockout.
- **Lockout.** Three counted rejects from one sender within 90 s lock that sender for 5 min. An identical
  rejected frame counts once, so repeats of a wrong-key command do not lock. With strict security off
  nothing is counted. Reachable without the key, accepted by design (see the decision record).
- **Counter.** Persisted before execution. `sync` returns it.
- **Accepted only** over LoRa (and on a gateway from the server path), as a DM to the exact own call,
  with `--remotemgmt on` and a non-empty `node_passwd`; else `RM1 ` is ordinary text. `RM1 ` DMs are
  never taken into store-node custody (§2.3).

### 1.10 Hop budget, relaying and length limits

**Who sets the hop budget** (`initAPRS()`):

| Frame                                 | `max_hop`                                                |
| ------------------------------------- | -------------------------------------------------------- |
| text and HEY (`:`, `@` with `H`/`HG`) | `max_hop_text` (default 4; `--maxhop` or remote `{SET}`) |
| position and the rest                 | `max_hop_pos` (fixed at 2 on production firmware)        |
| `HN`, store-node delivery             | 0                                                        |
| binary gateway ack                    | `max_hop_text`                                           |

Production firmware accepts 1..6 for the text budget. There is no per-message hop setting.

**Relay checks** (`src/lora_functions.cpp`):

- hop nibble above 0; values 8..15 are clamped to 7, then decremented (`relayHopNext()`, `src/maxhop.h`);
- own call not already in the path (loop);
- mesh on, and with a `VIA` path only if it names the own call (`checkMesh()`);
- the re-encoded frame still fits (below).

A gateway with a live server does not put on air a frame whose path already holds more calls than the
budget allows (`gwPathCapped()`, `src/gw_rx_role.h`: text `max_hop_text` + 1, position `max_hop_pos` + 1),
nor relay `WLNK-1`, `APRS2SOTA` or `100001` traffic. The **path length is not a hop counter**: a frame
injected by a server keeps its old path, gets the gateway's call appended and keeps its hop nibble. A
gateway uploads a LoRa frame before its own relay decrement.

**`--mesh off`** stops relaying, not the node's own traffic:

| Traffic                                                            | With `--mesh off`               |
| ------------------------------------------------------------------ | ------------------------------- |
| relaying a foreign text, position, HEY or ack                      | not sent                        |
| own messages, positions, HEY, `HN`, ping/pong and DM ack           | sent, header bit `0x10` cleared |
| gateway ack, gateway server downlink to LoRa                       | sent                            |
| gateway upload of a heard HEY with own report, and of own HEY echo | sent                            |
| store-node delivery and custody notice                             | sent                            |

Reason: an ack is not repeated because the frame it confirms was not repeated either; a foreign HEY is
not repeated because this node is not a valid RF path. A gateway reports every heard HEY to the server
with its own report instead.

**Length limits** (`aprsFrameFits()`, 245 bytes before the trailer):

- **A relay never shortens or changes the payload.** If the frame with its own call (and HEY report) no
  longer fits, it is not relayed (reason `toolong`). A gateway does not queue a server frame that is too
  long.
- **The sender reserves the growth:** text is refused above 160 bytes (including `{DEST}`), and if the
  frame plus 10 bytes per hop (`MC_HOP_PATH_RESERVE`), plus 4 for a DM, does not fit. The user gets
  "Text too long, not sent (max N)".

---

## 2. Server UDP protocol (port 1990)

Gateway nodes exchange UDP datagrams with the MeshCom server on `UDP_PORT` = 1990. Send side:
`sendKEEP()`/`addNodeData()` (`src/udp_functions.cpp`, ESP32 and nRF52). Receive side: one handler for
both platforms, `handleUdpFrame()` (`src/udp_frame.cpp`), fed by `getMeshComUDP()` (WiFi) and
`NrfETH::getUDP()` (`src/nrf52/nrf_eth.cpp`).

Upstream has a specification in
[icssw-org/MeshCom-Reflector](https://github.com/icssw-org/MeshCom-Reflector); where it differs from the
firmware (for example the end of the `DATA` header), the firmware wins. Its server-to-reflector side is
not spoken by nodes.

### 2.1 Node → server

**KEEP** (heartbeat, every `HEARTBEAT_INTERVAL` = 30 s): ASCII, NUL-terminated —

```
"KEEP" + %08X gateway_id + %-9.9s callsign + %-4.4s version + %-1.1s sub + <grc_ids> + 0x00
```

`gateway_id` is derived from the MAC, `grc_ids` is the group list as `NNN;NNN;…`. Example:
`KEEP48A4690DDK5EN-90 4.35p20;232;262;9;26244;26244;`.

**DATA** (LoRa frame forwarded to the server): a fixed **36-byte ASCII header**, then the raw frame of §1:

```
"DATA" + %08X gateway_id + %-9.9s callsign + %-4.4s version + %-1.1s sub
       + %4i rssi + %4i snr + "03"          (4+8+9+4+1+4+4+2 = 36 bytes)
<raw LoRa frame bytes>
```

An upload is up to 291 bytes (36 + 255, `UDP_UPLOAD_MAX`). The last two header bytes are **ASCII
modulation digits**, fixed `"03"`, not a length byte; the frame always starts at offset 36. A gateway
also uploads its **own** transmissions this way (rssi and snr 0).

### 2.2 Server → node

The first 4 bytes are an indicator:

- **`GATE`** + raw LoRa frame — a frame the gateway shall transmit. Every `GATE` frame counts as server
  liveness. The node drops duplicates by msg_id, resets the destination path to the destination call,
  appends its own call to the source path, sets `msg_server`, applies `checkVia()` and re-encodes. A DM
  to its own call is not put on air; own-source copies are not queued. `:ackNNN` for an own message goes
  to the app with status `0x02`. Control payloads (§1.7) arrive as `GATE` text frames.
- **`CONF`** + TLV sequence — provisions the node. Accepted only from the gateway server the node
  resolved. The callsign is validated (a call that does not fit is refused, never cut), callsign and
  short name are saved and the node reboots 15 s later. Latitude, longitude and altitude are parsed and
  **not** applied. Anything replaying a `CONF` at real hardware must restore the configuration.

  ```
  0x00 <len> <callsign bytes>     mandatory, first
  0x01 <len> <shortname bytes>    optional (else derived from the callsign)
  0x02 <int32 LE>                 optional latitude
  0x03 <int32 LE>                 optional longitude
  0x04 <int32 LE>                 optional altitude
  ```

  The order is fixed (`parseConfFrame()`, `src/conf_frame.cpp`); it is not a general TLV scanner.

- **`BEAT`** — heartbeat answer. The node only checks the 4-byte indicator and refreshes its link timer;
  after `MAX_HB_RX_TIME` = 65 s without server traffic the gateway reconnects. A test server answers
  every `KEEP` with one `BEAT`; `tools/mock/meshcom_server.py` builds the form
  `"BEAT" 0x00 <len> <callsign> [0x01 <len> <status>]`.

A datagram whose **trailing** run of zero bytes, counted in aligned pairs, exceeds `MAX_ZEROS` = 6 is
discarded (`src/udp_frame_parse.h`). Zero runs in the middle pass. The mock server is stricter (any run).

### 2.3 :sto and the store node / STOR datagram

A store node (`--store own|list|heard`, builds with `ENABLE_MSGSTORE`: ESP32-S3 and RAK4631) holds DMs
for stations it cannot reach and delivers them when the destination is heard directly. Commands:
[`commands-store-node.md`](../commands-store-node.md). Two wire elements belong to it.

#### 2.3.1 The `:sto` custody notice

On taking a DM into custody the store node tells the original sender with an ordinary text frame
(`stoNoticeBuild()`, `src/sto_notice.cpp`), payload `"%-9.9s:sto%03u %s"`:

```
<sender call, space padded to exactly 9>:sto<NNN> <held destination call>
DK5EN-93 :sto017 DK5EN-14
```

`NNN` is the counter of the held DM. No `{`, no `:ack`, no `:rej`: old firmware shows it as a short DM
and nothing acks or stores it. The parser anchors the tag at byte 9 like `:ack` (§1.5). Source is the
store node, destination the original sender, `msg_id` from `millis()`, queued once; the mailbox's own
ladder decides about repeats. A gateway with an IP address also uploads the frame as `DATA` (rssi and snr 0) and remembers its id as own.

A DM that the server delivers to a gateway store node for another call goes through the same store
decision as one heard on LoRa, and a server-side `:ackNNN` purges the held slot. The sender keeps a
16-entry holder table to show `held by <call>`.

#### 2.3.2 The `STOR` datagram

Gateway-to-server announcement of the calls this node holds a mailbox for. Same header as `KEEP`,
NUL-terminated, one chunk per datagram:

```
"STOR" + %08X gateway_id + %-9.9s gateway call + %-4.4s version + %-1.1s sub
       + <hold_h> + ";" + <seq> + "/" + <total> + ";" + CALL1 + ";" + CALL2 + ";" ... + 0x00

STOR48A4690DDK5EN-90 4.40a24;1/1;DK5EN-1;DK5EN-92;DK5EN-98;      (3 calls)
STOR48A4690DDK5EN-90 4.40a24;1/1;                                (empty set: withdraws everything)
```

| Field        | Meaning                                                 |
| ------------ | ------------------------------------------------------- |
| `gateway_id` | node id of the store node, as in `KEEP`/`DATA`          |
| `hold_h`     | `--storetime` in hours (0..999); how long custody lasts |
| `seq/total`  | chunk counter, 1-based                                  |
| `CALLn`      | the announce set, each call followed by `;`             |

- **Announce set:** calls the `--store` mode accepts that were heard directly on LoRa within 12 h
  (`NBR_WINDOW_MIN`). The exact own call is never listed, another SSID of the own base call is. Sorted by
  `strcmp`, de-duplicated, at most 64; a call that is empty, longer than 9 or contains `;` is dropped,
  never cut.
- **Chunking:** at most 255 bytes including the NUL, about 20 calls per datagram.
- **Snapshots:** every send is the full set. The server side expires one not refreshed for 45 min;
  switching the feature off sends no withdrawal.
- **Timer** (`storTick()`, `src/udp_functions.cpp`): with every `KEEP` on a gateway; first send, then every
  15 min, and once when the set changed and stayed stable for 60 s.
- **Off by default** (`--stor on|off`, gateway and `ENABLE_MSGSTORE` builds only). **The server operator
  has not approved the datagram:** nothing may be sent to the real server until they do. Test traffic
  goes to `tools/mock`.
- **Expected server behaviour (not implemented):** a PM for a listed call goes to this gateway in
  addition to the normal delivery, never instead of it.

---

## 3. EXTUDP JSON sideband (port 1799)

A local JSON-over-UDP interface for consumers on the LAN. Port `EXTERN_PORT` = 1799, implementation
`src/extudp_functions.cpp`, enabled with `--extudp on`, peer set with `--extudpip <ip>`. One JSON object
per datagram, no terminator. Nothing is sent without a peer address or in WiFi AP mode.

**Node → peer:**

| `type`  | Content                                                                                                                                     |
| ------- | ------------------------------------------------------------------------------------------------------------------------------------------- |
| `msg`   | `src_type`, `src`, `dst`, `msg`, `msg_id`, `firmware`, `fw_sub`, `rssi`, `snr`, `hw_id`, `lora_mod`, `max_hop`; also used for local notices |
| `pos`   | position frame; longitude fields are **`long`/`long_dir`**, not `lon`                                                                       |
| `tele`  | companion of `pos` with sensor fields, for `src_type` `node` and `lora` only                                                                |
| `msgid` | `{"type":"msgid","msg_id":…,"dst":…,"ref":…}`, once per accepted inbound message; `ref` echoed if 1..16 characters `[A-Za-z0-9_-]`          |
| `ack`   | `{"type":"ack","msg_id":"%08X","status":n,"from":…,"via":"lora"\|"udp"}`, `status` as in §4.3, `from` omitted if unknown                    |
| `reg`   | answer to a register query (read only, secrets filtered)                                                                                    |

```json
{
  "src_type": "node",
  "type": "msg",
  "src": "DK5EN-90",
  "dst": "9999",
  "msg": "…",
  "msg_id": "91A436A5",
  "firmware": "4.41",
  "fw_sub": "a",
  "rssi": 0,
  "snr": 0
}
```

- `src_type` is `node` (own traffic), `lora` (received) or `udp` (from the server). `firmware` is a
  string for `node` and a number otherwise.
- HEY and `HN` (`0x40`) and binary acks (`0x41`) are never forwarded as frames; the `ack` datagram is the
  only way delivery status reaches the peer.
- A text to group `100001` produces no `msg`; with `--nopmother on` neither do DMs between other stations.
- Full client contract for `msgid` and `ack`:
  [`client-integration-extudp-delivery-status.md`](../client-integration-extudp-delivery-status.md);
  originator keys: [`client-integration-extudp-originator-keys.md`](../client-integration-extudp-originator-keys.md).

**Peer → node** (`getExtern()`; strings containing NUL are rejected):

```json
{"type":"msg","dst":"*","msg":"text","ref":"a1"}   dst 1..9, msg 1..150 characters, ref optional
{"type":"tele","temp":23.3,"hum":60}               inject telemetry (only on a node without a real sensor;
                                                    triggers a beacon, spacing §1.8.6)
{"type":"reg","q":"SN"}                            register query, "all" for every register
```

---

## 4. BLE phone protocol

The same frames also travel over AppLink (WebSocket, port 8002): one binary message is one frame
including its trailing zero bytes, the 244-byte limit does not apply and the PIN is not used (AppLink has
its own HMAC login). See [`applink-api-contract.md`](../applink-api-contract.md).

GATT: Nordic UART Service `6E400001-B5A3-F393-E0A9-E50E24DCCA9E`, phone → node writes on `…0002`,
node → phone notifications on `…0003`.

### 4.1 Hello handshake and app-layer PIN

Over BLE the node drops **every frame except hello** until a hello succeeded, and sends nothing before
that (`readPhoneCommand()`, `src/phone_commands.cpp`; decoding in `src/phone_frame.h`).

```
open hello:  04 10 20 30                       (len, type 0x10, magic 0x20 0x30)
PIN hello:   24 10 20 30 <32-byte SHA-256>     (len 0x24 = 36)
```

With a BLE PIN set (`--btcode`, 1..999999) the hello must carry the SHA-256 of the PIN as a zero-padded
6-digit decimal string (`hash_pin()`); a missing or wrong hash drops the connection. A valid hello queues
the config burst (§4.2). The phone should then send its `0x20` timestamp write.

### 4.2 Post-hello config burst

The main loop runs `config_cmds[]` with BLE output:

```
--info --seset --wifiset --nodeset --wx --pos --aprsset --io --tel [--analogset (ESP32 only)]
```

plus the MH list (`mhPhoneListStart()`/`mhPhoneListStep()`, `src/mh_phone.cpp`): one `MH` object per
neighbour of the last 12 h, newest first. After a 3 s settle and once all rings are drained the node
sends `{"TYP":"CONFFIN"}` exactly once (`sendConfigFinish()`). The burst happens once per hello.

`0x44` JSON objects (`src/commands/cmd_replies.cpp` and helpers), `TYP` is the discriminator:

| TYP                | source command  | fields                                                                                                                                                                                         |
| ------------------ | --------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `I`                | `--info`        | FWVER, CALL, ID (gateway id), HWID, MAXV, BLE ("long"/"short"), BATP, BATV, GCB0…GCB5 (groups), CTRY, BOOST, BPIN                                                                              |
| `IS1`, `IS2`       | `--info`        | IS1: BDATE (build date) · IS2: CHG, CHGMA (charger state)                                                                                                                                      |
| `SE` + `S1`        | `--seset`       | SE: BME, BMP, BMP3, BMP3F, AHT, AHTF, BMXF, 680, 680F, 811, 811F, SS, LPS33, OW, OWPIN, OWF, USERPIN · S1: INA226, SHUNT, IMAX, SAMP, SHT, SHTF, 226, 226F, 226TX, UV, UVF, WIND, WINDP, WINDC |
| `SW` + `S2`        | `--wifiset`     | SW: SSID, PW, IP, GW, AP, DNS, SUB, AL, ALPW · S2: OWNIP, OWNGW, OWNMS, OWNDNS, OWNNTP, EUDP, EUDPIP, TXPOW                                                                                    |
| `SN`, `SN1`, `SN2` | `--nodeset`     | node switches and settings; key lists in `sendNodeSetting()`, `SN2` in [`app-registers.md`](../app-registers.md)                                                                               |
| `W`                | `--wx`          | TEMP, TOFFI, TOUT, TOFFO, HUM, PRES, QNH, ALT, GAS, CO2, VBUS, VSHUNT, VAMP, VPOW; optional VOK, VBAD, UVI, WSPD, WGST                                                                         |
| `G`                | `--pos`         | LAT, LON (signed decimal degrees), ALT, SAT, SFIX, HDOP, RATE, NEXT, DIST, DIRn, DIRo, DATE                                                                                                    |
| `SA`               | `--aprsset`     | ATXT, SYMID, SYMCD, NAME                                                                                                                                                                       |
| `IO`               | `--io`          | MCP23017, AxOUT, AxVAL, BxOUT, BxVAL (bit strings)                                                                                                                                             |
| `TM`               | `--tel`         | PARM, UNIT, FORMAT, EQNS, VALES, PTIME                                                                                                                                                         |
| `AN`               | `--analogset`   | ESP32 only: APN, AFC, AK, AFL, ACK, ADC, ADCRAW, ADCE1, ADCE2, ADCSL, ADCOF, ADCAT                                                                                                             |
| `MH`               | neighbour table | CALL, DATE, TIME, PLT, HW, MOD, RSSI, SNR, DIST, PL, MESH, NCNT, then AGE, HM, ROLE, EX, NB, GW, VIA                                                                                           |
| `CONFFIN`          | `--conffin`     | no further fields                                                                                                                                                                              |

Further registers asked for with `--getset` (`ST`, `STL`, `BC`, `TL` and others) and the reconnect
guidance are in [`app-registers.md`](../app-registers.md).

**The `MH` object** (`mhJsonBuild()`, `src/mh_phone.cpp`): at most `BLE_JSON_PAYLOAD_MAX` = 244 bytes; on
overflow the trailing fields from AGE on drop first. `DIST` is rounded to 0.1 km, `-1` if either position
is unknown. `DATE`/`TIME` are local time; without a valid clock no `MH` object is built. It is sent live
(at most once per neighbour and minute, `mhPhoneLive()`) and as the list on connect.

**`PLT` stays a number:** the raw payload-type byte, so a position is `PLT:33`, never `"POS"`. Clients
read it as numeric. Serial, web and T-Deck views show the decoded text (`nbrPayloadTypeName()`); keep
the two different.

### 4.3 Node → phone notifications

Framing (`blePhoneFrame()`, `src/ble_phone_frame.h`; drain in `src/ble_phone_drain.h`):

- **Data frames (text/position):** `0x40` + the raw frame of §1 + a 4-byte **big-endian** unix time added
  by the firmware + **one** pad byte. So `40 3A …` or `40 21 …`, ending `… 7E <time> 00`: `0x7E` at
  offset -6 is a cheap integrity check.
- **Delivery status:**

  ```
  40 41 <msg_id ×4 LE> <status> <n> <callsign, n bytes> <time ×4 BE> <pad>
  ```

  `n` is 0..10, so read the time from the end, not from a fixed offset. Only for the node's own messages.

  | status | meaning                      | callsign                                                    |
  | ------ | ---------------------------- | ----------------------------------------------------------- |
  | `0x00` | heard by another node        | last relay                                                  |
  | `0x01` | gateway or server ack        | own call if the node is the gateway, empty for a binary ack |
  | `0x02` | confirmed by the destination | destination                                                 |
  | `0x03` | failed, repeats used up (DM) |                                                             |
  | `0x04` | held by a store node         | holder                                                      |

  Only the first status per message is sent unless the app sends `--ackinfo on`, a session flag that is
  cleared on every BLE disconnect and never saved.

- **`0x44`:** JSON object (§4.2), sent unprefixed (`44 {…}`) with **two** pad bytes.
- **Command replies** to `--…` commands are full §1 text frames (source `response`, destination `*`) on
  the same `40 3A` path, not bare ASCII.
- `0x91` (binary MHeard) has no producer any more; `MH` JSON replaces it.

**Size limits:** register JSON is clamped to 245 bytes before any MTU, data frames to 251. The ATT MTU
differs by platform (nRF52 pins 250). Nothing is split over several notifications; oversized content is
cut at the source.

**Which frames reach BLE:** from radio, text and position frames. From the server path (gateways) HEY
frames too, so `40 40` occurs on gateways only; there a text not addressed to the node is not forwarded,
except `{SET}` and `{CET}`.

### 4.4 Phone → node writes

`[len][type][payload…]`:

```
0x10  hello (see §4.1)            0x20  timestamp from phone (4B LE unix)
0x50  callsign  (1B len + chars)  0x55  WiFi: 1B len SSID + 1B len PWD
0x70  latitude  (4B float)        0x80  longitude (4B float)
0x90  altitude  (4B int)          0x95  APRS symbols
0xA0  text message                0xF0  save settings to flash (the node reboots)
```

Position frames (`0x70/0x80/0x90`) carry a save flag at offset 6 (`0x0A` persist, `0x0B` don't, used for
periodic app positions). Writes are processed in the main loop, so no reply arrives synchronously.

**Text (`0xA0`):** `{dst}text` for a DM or group, bare `text` for broadcast, **without** a leading colon;
the firmware adds `:` when the text does not start with `--`. `--…` strings run through the same
`commandAction()` as the serial console.

Check before sending:

- More than **160 bytes** including `{dst}`, or too long for the hop budget (§1.10), is refused with a
  visible notice.
- The `}` must be at index 10 or lower (**dst up to 9 characters**). A longer destination is not an
  error: the message goes out as a **broadcast** with the braces in the text.
- `0x95` accepts only symbol table `/` or `\`; anything else is ignored.

**Time zone:** `--settz <POSIX rule>` as a text write (e.g. `--settz CET-1CEST,M3.5.0,M10.5.0/3`);
`--settz none` clears it. A rejected rule changes nothing. On success the node re-sends the node
settings; the rule is the `TZ` key of `SN1`, the derived offset is `UTCOF` of `SN`. While a rule is set
`UTCOF` follows DST by itself, and `--utcoff` clears the rule.

---

## 5. Adjacent protocol: INTERLINK (not spoken by the firmware)

**INTERLINK** is the icssw.org **server-to-server feed** on UDP port 1985, an alternative for consumers
that do not connect to a node. The firmware has no code for it, so none of this is verified against this
repository:

```
register   client → server:  "DNCLOUD" + <code>, NUL-padded to 50 bytes, re-sent about every 70 s
heartbeat  server → client:  "HBMASTER" (8 bytes)
data       server → client:  "DNCDATA" + <JSON string> + 0x00
bye        client → server:  "DNCBYE" + <code>, same framing (ack: "HBGOODBYE")
```

---

## 6. Reference vectors

- `test/test_aprs_corpus/corpus.txt` — captured on-air frames (hex)
- `test/test_aprs_corpus/golden.txt` — frozen `decodeAPRS()` field output
- `test/test_aprs_decode/test_aprs_decode.cpp` — hand-verified interop vectors
- `test/test_aprs_spec/test_aprs_spec.cpp` — vectors built from §1, independent of the encoder
- `test/test_aprs_fuzz/`, `test/test_aprs_reencode/` — larger field corpus (`tools/logharvest.py`) and
  re-encode vectors, env `native_aprs_fuzz`
- After a deliberate decoder change: `APRS_GOLDEN_UPDATE=1 pio test -e native_aprs`, then review the diff
  of `golden.txt`; it _is_ the behaviour change.

The corpus frames were captured 2026-08-21 on 433.175 MHz (EU8, BW 250 kHz, SF 11, CR 4/6) with the
raw-frame capture hook (`src/capture_functions.cpp`); senders include this firmware (RAK4631, Heltec V3),
other MeshCom 4.35 devices and gateway-sent server frames.

---

## 7. Web login

Only with a web password set (`--webpwd` or the web setup). Code: `src/web_functions/web_auth.{h,cpp}`,
`web_functions.cpp`; script example in `src/web_functions/Web-API_documentation.txt`.

| Request                               | Answer                                                                                                                                                   |
| ------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `GET /?loginnonce`                    | 200, 32 hex characters (one-time nonce) · 403 `{"ok":false,"err":"throttled"}`                                                                           |
| `GET /?login=<nonce>.<mac>`           | 200 `{"ok":true}` with `Set-Cookie: mcs=<32 hex>; Path=/; HttpOnly; SameSite=Strict` · 403 with `err` = `format`, `nonce`, `badpw`, `throttled` or `rng` |
| `GET /?logout` (or `/?nodepassword=`) | 200, session dropped, cookie expired                                                                                                                     |
| `GET /?nodepassword=<x>`              | 403 `{"ok":false,"err":"plaintext"}`: the password is never accepted in clear                                                                            |
| anything else without session         | page requests get the login page, others 401                                                                                                             |

`mac` = lower-case hex of `HMAC-SHA256(key = password, message = the 32 nonce characters)`.

| Limit    | Value                                                           |
| -------- | --------------------------------------------------------------- |
| Nonces   | 4 at a time, valid 30 s, single use                             |
| Sessions | 10, idle timeout 4 h, the least recently used one is replaced   |
| Lockout  | 5 failures within 60 s block nonce and login for 60 s           |
| Password | 1..19 printable ASCII, no leading or trailing space, not `none` |
| Change   | a new or cleared password drops all sessions and nonces         |

**Remaining risks** (the node speaks plain HTTP):

- A passive listener on the network can copy the session cookie and use it.
- Everything after login travels in clear text, including settings, passwords typed into the web pages
  and the remote-management password sent by `POST /rmpasswd`.
- A recorded nonce and MAC allow an offline dictionary attack on the password.
- Any client on the network can keep login locked with 5 wrong attempts per minute, or use up the nonces.
