# MC4 on-air protocol baseline (LORA-BYTES-01, document 01)

Date: 2026-11-29. Firmware state: `fork-dev` at `f31241ed` (4.40a). Scope: the bytes that leave the
antenna today (MeshCom 4, "MC4"). Research only, no firmware change.

Method: every layout below was read from the encoder and decoder in `src/` and cross-checked against
`docs/architecture/11-wire-format.md` ("doc 11"). Where the two disagree, the source wins and the
difference is listed in section 7. The only measured anchor is the corpus frame `f001` of doc 11 section 1.6:
re-adding its bytes gives FCS 0x132F, the value the doc prints (checked by hand-sum of the listed bytes,
see 3.6). Example frames in this document are invented (fake callsigns `DL0ABC-1`, `DL0REL-5`, ...);
no log text is used. Anything not traced to source is marked **unverified**.

Reading aid: "A:line" is `src/aprs_functions.cpp:line`, "L:line" is `src/lora_functions.cpp:line`,
"P:line" is `src/loop_functions.cpp:line`, "G:line" is `src/configuration_global.h:line`.

## 1. The common envelope

Every MC4 frame of type `:` (text), `!` (position) and `@` (HEY / neighbour report) is built by
one encoder, `encodeAPRS()` (A:1080-1139), from `encodeStartAPRS()` (A:1007-1055), the payload copy
`encodePayloadAPRS()` (A:1057-1078) and a fixed trailer. Relays do not forward the received bytes: they
decode, patch fields, and run the same encoder again (L:2592), so hop byte, path, MOD, LASTHW, bit 4 of
byte 5 and the FCS change at every hop (3.4, 3.6).

```
off  len  field                  encoding / value
0    1    type                   0x3A ':'  0x21 '!'  0x40 '@'            A:1013, decode A:204
1    4    msg_id                 uint32 little endian                    A:1015-1018
5    1    flags + hop            bit7 server, bit6 track, bit5 app-off,
                                 bit4 mesh (sender's bMESH), bits0-3 hop A:1020-1032
6    n    source path            ASCII, "CALL0[,CALL1[,...]]"            A:1034
6+n  1    '>'                    separator                               A:1034
..   m    destination            ASCII, "DEST" or "VIA,DEST"             A:1034
..   1    type byte repeated     0x3A / 0x21 / 0x40, ends destination    A:1034
..   p    payload                ASCII/UTF-8, printable                  A:1057-1077
..   1    0x00                   payload terminator                      A:1095
..   1    HW                     originator hardware id (1 byte)         A:1098, 152
..   1    MOD                    (modulation & 0x0F) | country << 4      A:1101, 154
..   2    FCS                    byte sum of all bytes before it, BE     A:1104-1115
..   1    FW version             decimal as one byte (40 = 4.40)         A:1119, 156
..   1    LASTHW                 bit7 | last-hop hardware id             A:1122, 159
..   1    FW sub-version         ASCII letter ('a'); 0x00 sent as '#'    A:1125-1129
..   1    0x7E                   end marker                              A:1131
```

Fixed cost without callsigns and payload: type 1 + msg_id 4 + flags 1 + '>' 1 + type repeat 1 + 0x00 1 +
HW 1 + MOD 1 + FCS 2 + FW 1 + LASTHW 1 + sub 1 + 0x7E 1 = **17 bytes** per frame. On top of that come
the source callsign, destination, and per relay hop `,CALL`.

### 1.1 Frame length

- Encoder ceiling: `UDP_TX_BUF_SIZE` = 255 (G:303). `encodeAPRS()` clamps "header + path + destination +
  payload" to 245 bytes (`if((inext + 10) >= UDP_TX_BUF_SIZE) inext = UDP_TX_BUF_SIZE - 10`, A:1092-1093)
  and then appends 9 bytes (0x00 plus the 8 trailer bytes, A:1095-1131). **The longest frame the encoder
  can emit is therefore 254 bytes**, not 255. The clamp cuts the payload tail, not the path; a growing path
  eats payload bytes of a long frame at every hop (section 8, finding E2).
- Payload budget for a given frame: `245 - 6 - len(path) - 1 - len(dest) - 1`, i.e. `237 - len(path) - len(dest)`
  bytes (derived from A:1034-1036 and A:1092).
- Source path field: at most 119 characters after `appendCallToPath()` (`MC_PATH_MAX_CHARS` = `MC_PATH_LEN - 2`,
  `src/aprs_structures.h:55-56`; check at A:1174-1185). Hop budgets are small (3.3), so this limit is not
  reached in normal operation.
- Receiver: rejects frames under 16 bytes (A:186) and over `MAX_APRS_FRAME_SIZE` = 340 (A:12, A:199), but all
  buffers are 255 bytes (`aprs_structures.h:38-47`, `txring_functions.cpp:38`), so 255 is the real receive limit.
- User text limit: 160 bytes after `%XX` decoding (P:5021); a DM adds `{NNN` = 4 bytes (P:5203-5204).
- Radio side: the PHY payload length is one byte, 255 maximum (explicit header, 6).

### 1.2 Frame types that exist on the air

| first byte | name                                                  | built by                                        | decoded as                    |
| ---------- | ----------------------------------------------------- | ----------------------------------------------- | ----------------------------- |
| 0x3A `:`   | TXT                                                   | `sendMessage` P:4874, `SendAckMessage` P:6163   | envelope (A:204)              |
| 0x21 `!`   | POS                                                   | `sendPosition` P:5783, `sendAPPPosition` P:6112 | envelope                      |
| 0x40 `@`   | HEY (dest `H`/`HG`)                                   | `sendHey` P:6267                                | envelope                      |
| 0x40 `@`   | HN neighbour report                                   | `sendNbrReport` P:6354                          | envelope (dest `HN`)          |
| 0x41       | binary ACK, 12 B                                      | `gwAckFrame` `src/gw_ack_frame.h:34-47`         | own layout (2.4), A:180       |
| 0x3C `<`   | LoRa-APRS passthrough (other network, sync word 0x12) | `encodeLoRaAPRS*` A:1229+                       | not decoded, A:183-184, G:657 |

Not found as a sender anywhere in `src/`: `@` frames with a destination other than `H`, `HG`, `HN`
(doc 11 section 1.4 mentions weather frames; `initAPRS(..., '@')` has exactly two call sites, P:6276 and
P:6387). **Unverified** whether third-party firmware sends them.

## 2. Frame types in detail

### 2.1 TXT (0x3A)

Layout: envelope of section 1. Specifics:

| part        | detail                                                                                                                                                                                 |
| ----------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| source      | `meshcom_settings.node_call` (or override), 4 to 9 typical, up to `MAX_CALL_LEN` 20 (G:294), P:5167                                                                                    |
| destination | `*` (broadcast), group number as decimal text (e.g. `262`, `9999`), or a callsign for a DM, P:5169; optional `VIA,` prefix when `bVIA` and `node_via` set, `via_functions.cpp:143-153` |
| hop         | `max_hop_text`, default 4 (G:406, A:139-141), at most 7 (G:408)                                                                                                                        |
| payload     | text, UTF-8, 1..160 bytes (P:5021); control and DM suffixes below                                                                                                                      |

**Group / broadcast text**: payload is the text only. No ack request. A gateway that hears it answers with
the binary ACK of 2.4.

**DM**: `bDM` is set when the destination is not `*`, `WLNK-1`, `APRS2SOTA` or a group (P:5049). The node
appends `{NNN` (open brace, 3-digit counter `%03i`, no closing brace) to the text (P:5203-5204). `NNN` is
`node_msgid`, the same counter whose low 10 bits are in msg_id (P:5157), see 5.1. Any `{` inside the user text is
replaced by `(` first (P:5185-5190). Retransmission: a PN is re-sent up to three times with msg_id bits 10-11
flipped (`src/pn_retry.h:10-12`), i.e. each retry is a complete new frame.

**Text ACK for a DM** (the "ack" a node sends back): a TXT frame from the recipient to the original sender,
payload `"%-9.9s:ack%03i"` = destination callsign padded or cut to exactly 9 characters, then `:ack` and the
3-digit counter (P:6191); for destination `WLNK-1` the payload is `ack%04i` (P:6189). The id comes from the `{NNN`
of the received DM (L:2033-2063). Payload length is always 16 bytes (non-WLNK). The ack travels as a normal TXT
frame: it is flooded like any text (no reverse routing; it is addressed to the original sender's call, L:2063)
and is not re-sent by the recipient (ring status DONE, `addTxRingEntryOnce`, P:6227).

Other payload shapes carried in TXT (consumed by the receiver, doc 11 section 1.7): `{CET}`, `{SET}`, `{MCP}`,
`{ping}`/`{pong}`, `:rejNNN`, `:stoNNN`, and the authenticated `RM1 <ctr> <cmd> <16 hex tag>` command DM
(doc 11 section 1.9; tag is 16 hex characters = 8 bytes of HMAC written as 16 bytes).

Back-pressure notices and acks (`docs/backpressure-protocol.md:248-266`) are TXT frames too, but go to
BLE/web only (flag 0x20 set, `bp_notice_frame.h:50`); not on the LoRa side as far as traced.

### 2.2 POS (0x21)

Envelope with destination `*` (P:5985, P:6037, P:6124), hop = `max_hop_pos`, default 2 (G:407,
A:139), `msg_track` (bit 6) set unless the send is the periodic one (P:5975-5976, 6033-6034).
Default period `POSINFO_INTERVAL` = 30 * 60 s (G:308).

Payload (`PositionToAPRS`, P:5481-5781, final `snprintf` P:5778):

```
off  len  field                      encoding
0    7    latitude                   "%07.2lf" ddmm.mm, ASCII digits and '.'
7    1    N/S                        ASCII
8    1    symbol table              node_symid (default '/', meshcom_settings.h:77)
9    8    longitude                  "%08.2lf" dddmm.mm
17   1    E/W                        ASCII
18   1    symbol                     node_symcd (default '#', meshcom_settings.h:78)
19   0-25 atxt (free text)           UTF-8, cut at 25 bytes (APRS_ATXT_WIRE_MAX, aprs_structures.h:61)
..   0-?  "#" + name                 node_name, optional
..   0-?  tail "/X=value" keys       fixed order B A N P H T O F Q G C R V U I D Y (P:5741-5762)
```

The head is **19 bytes fixed**. atxt + name + tail share a 100-byte budget (`strconcat[100]` P:5739,
`POS_TEXT_BUDGET` 100 `pos_text_budget.h:15`); when over budget the encoder drops atxt first, then name
(P:5764-5775). Largest POS payload is therefore 19 + 100 = 119 bytes (derived).

Tail keys with their on-air size (from the `snprintf` formats, P:5571-5735; doc 11 section 1.8.2 has the full table):

| key         | format         | bytes (typ)     | meaning                          |
| ----------- | -------------- | --------------- | -------------------------------- |
| `/B=`       | `%03d`         | 6               | battery percent                  |
| `/A=`       | `%06i`         | 9               | altitude in feet                 |
| `/N`        | `%i` (no `=`)  | 3-4             | neighbour count (MC5 definition) |
| `/P=`       | `%.1f`         | 9               | pressure hPa                     |
| `/H=`       | `%.1f`         | 7               | humidity                         |
| `/T=`       | `%.1f`         | 7-8             | temperature                      |
| `/O=`       | `%.1f`         | 7-8             | second temperature               |
| `/F=`       | `%i`           | 6-7             | pressure altitude (m)            |
| `/Q=`       | `%.1f`         | 9               | QNH hPa                          |
| `/G=`       | `%.1f`         | 7+              | gas resistance (+ `/V=3`)        |
| `/C=`       | `%.0f`         | 7+              | CO2 (+ `/V=2`)                   |
| `/R=`       | `%i;` repeated | 3 + 4 per group | configured group list, up to 6   |
| `/V=`       | literal 2/3/5  | 4               | sensor-block version             |
| `/U=` `/I=` | `%.2f` `%.1f`  | 7 + 6           | INA226 volts and amps            |
| `/D=`       | 8 x `0`/`1`    | 11              | MCP23017 port A bits             |
| `/Y=`       | literal `1`    | 4               | telemetry flag                   |

A plain tracker with battery, altitude, neighbours and one group: `/B=087/A=001640/N3/R=262;` = 25 bytes.

### 2.3 HEY (0x40, destination `H` / `HG`) and HN report

**What a HEY is on air.** A normal envelope with type `@`, destination `H` (node) or `HG` (gateway), hop =
`max_hop_text` (default 4, because `initAPRS` treats `'@'` like text, A:139-141), payload `R<n>;` where `n` is
`nbrNcntAir()`, the neighbour count capped at 99 (P:6298, `nbr_matrix.h`/G:603). Minimal frame: 29 bytes.
Source: P:6267-6320.

**Period.** Trickle timer (RFC 6206 style): first interval 30 s after a neighbour-count change
(`TRICKLE_IMIN_S`, G:537), doubling up to 15 min (`TRICKLE_IMAX_S`, G:538; `esp32_main.cpp:5326, 5351`); own HEY
suppressed when at least `TRICKLE_K` = 2 consistent HEYs were heard in the interval (G:539,
`esp32_main.cpp:5336`). In steady state: one HEY per node per 15 min unless suppressed. **Unverified**: the nRF52
scheduler is assumed to run the same logic (`nrf52_main.cpp` not read).

**HEY grows per hop.** A HEY is relayed (hop budget 4). Each relay (and a gateway before the UDP upload)
appends one signal group `"%d,%.0f,%d;"` = neighbour count, RSSI as positive number, SNR (A:1146-1171, max
`HEY_REPORT_GROUP_MAX` = 14 chars, G:419) and its own callsign to the path (L:2578, long path default,
`bSHORTPATH` false at P:500). Typical growth per relay: callsign 6-9 + comma 1 + group 8-9 = about 17 bytes.
A HEY that crossed four relays is 97 bytes in the worked example of 4.

**HN neighbour report** (new in the MC5 topology work): envelope type `@`, destination `HN`, **hop 0** so it is never
relayed (P:6390, L-side intercept documented at P:6342-6347). Payload `R<heard>;N<k>[+];` followed by up to
`NBR_REPORT_MAX_ENTRIES` = 8 entries `CALL,SNR;` (`nbr_matrix.cpp:2597-2666`, `nbr_matrix.h:196`). Sent every 15 min
plus 0 to 30 s jitter (G:610-612), and only by nodes that neither relay nor are gateways (`bSend = (!bMESH &&
!bGATEWAY)`, P:6435). 71 bytes with 3 entries, 130 bytes with 8 (4).

### 2.4 ACK (binary, 0x41)

Only **gateways** emit it, for broadcast, group, `WLNK-1` and `APRS2SOTA` texts they heard (L:2336-2352). It has no
envelope: no path, no FCS, no trailer.

```
off  len  field             value
0    1    type              0x41                                    gw_ack_frame.h:35
1    4    ack frame id      uint32 LE, = millis() at build time     gw_ack_frame.h:36-39, L:2342
5    1    flags + hop       0x80 | max_hop_text                     gw_ack_frame.h:40
6    4    acked msg_id      uint32 LE, the id of the heard text     gw_ack_frame.h:41-44
10   1    level             0x01 always                             gw_ack_frame.h:45
11   1    appendix length   0x00                                    gw_ack_frame.h:46
```

12 bytes. Two identical copies are queued (`rx_dm_ack_gw`, `rx_dm_ack_new`, L:2342-2352; same id, GWACK-01
`gw_ack_frame.h:53-62`). Relays forward an ACK once per id and decrement byte 5 (L:667, plausibility
`ack_functions.h:60-82`: bit 7 must be set, hop <= `MAX_HOP_LIMIT` 7). The receiver's dedup runs on bytes 1-4 only
(`ack-wer-hat-quittiert.md:67-73`).

**Read-only extension**: byte 11 = 3 means "3 bytes of gateway hash follow" (15 bytes total,
`ack_attribution.h:40-42, 56-68`). No code path in `src/` writes it (the only builder is `gwAckFrame()` with
`out[11] = 0x00`); it is parsed but never sent. **Unverified** whether any gateway firmware outside this repo sends it.

Level byte: the source only ever writes `0x01`; the "0x00 node" value of doc 11 section 1.5 has no sender
(section 7, C3).

**Text ack versus binary ack, side by side.** A DM is acknowledged by the recipient with the 49 to 58 byte
TXT frame of 2.1 (worked example 4: 58 bytes with one relay in the path). A group text is acknowledged by a
gateway with 2 x 12 bytes. These are two unrelated mechanisms with different sizes for the same job.

### 2.5 Other things that look like frame types but are not on the air

- `0x44` JSON and `0x40`-prefixed BLE frames are phone-side (BLE) formats (doc 11 section 4, `ack-wer-hat-quittiert.md:33-52`).
- Server UDP datagrams (doc 11 section 2) re-use the envelope, with the gateway adding its own call to the HEY path
  (`appendUploaderToPath`, A:1189-1208).
- The MHeard and path tables (`mheard_functions.cpp`) no longer exist; the topology store replaces them
  (`CHANGELOG-meshcom5.md:19-21`). The brief's pointer to that file is obsolete.

## 3. Field-by-field reference

### 3.1 msg_id (bytes 1-4)

`msg_id = ((gw_id & 0x3FFFFF) << 10) | (counter & 0x3FF)` (P:5157 and nine sibling sites, e.g. P:4398, 6172,
6285, 6393). `gw_id` is the MAC-derived node id, 22 bits and constant per node; the counter is `node_msgid`
folded into 0..999 (`kMsgIdMax` = 999, `src/msgid_counter.h:49`; advanced once per frame by
`finalizeAndSendAPRS`, P:4337). Effective entropy per frame: log2(1000) = about 10 bits; the other 22 bits are
a per-node constant. Used for dedup (relay, gateway, ring), DM retry matching (`pn_retry.h`, bits 10-11) and
acks (binary ACK bytes 6-9).

ACKs carry two ids: its own (millis, dedup only) and the acked one.

### 3.2 Byte 5: flags and hop

Encode A:1020-1032, decode A:208-221.

| bit    | name            | set by (source)                                                                                                                                                        |
| ------ | --------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| 7 0x80 | msg_server      | a relay sets it when the server link is alive (L:2517-2519); ACKs set it always                                                                                        |
| 6 0x40 | msg_track       | non-periodic position sends (P:5975, 6033)                                                                                                                             |
| 5 0x20 | msg_app_offline | BLE copy when no phone (L:2253-2271), node feedback frames (P:1090), BP notices (`bp_notice_frame.h:50`); the relayed frame gets the received value back (L:2257-2260) |
| 4 0x10 | msg_mesh        | **the transmitting node's own `bMESH`**, not the message's (A:1031-1032); so every relay rewrites it                                                                   |
| 0-3    | hop             | initial `max_hop_text` (TXT, HEY) or `max_hop_pos` (POS) (A:139-141); relay: clamp to 7 then minus 1 (`maxhop.h:91-101`, L:2523)                                       |

### 3.3 Path, destination, via

- Source path is `CALL0[,CALL1[,...]]`, originator first. On relay the encoder appends `,<own call>` (long path,
  default, L:2578; `appendCallToPath` A:1174-1185) or, with `--shortpath`, rewrites it to `<originator>,<relay>`
  (L:2571-2575). A relay that finds its own call in the path drops the frame (L:2531). Each relay can only add; nothing
  is ever removed. Hop budget bounds growth: TXT 4, POS 2, HEY 4 relays.
- The path does not route anything: relaying is flooding plus dedup. The text ACK is addressed to the origin call
  and floods back (L:2063).
- Destination: `*`, group digits, callsign, `H`, `HG`, `HN`. `VIA,DEST` is allowed (`checkVia`, via_functions.cpp:143-153;
  decode keeps the whole field as `msg_destination_path`, the last comma element as `msg_destination_call`,
  A:291-297). Relays reset it to the plain destination, then apply their own via (L:2545-2547).
- Terminator of the destination field is the type byte (A:1034, decode A:291), so a callsign can never contain `:`,
  `!` or `@` and the decoder needs no length byte.

### 3.4 HW, MOD, LASTHW, FW version, FW sub

- HW (A:152): `BOARD_HARDWARE`, id of the **originating** board; unchanged by relays.
- MOD (A:154): `(getMOD() & 0x0F) | (node_country << 4)`. `getMOD()` maps (SF, CR, BW) to a profile id; SF11/CR 4/6/BW250
  gives 8 (`lora_setchip.cpp:183-205`). **A relay overwrites MOD with its own value** (L:2526), so MOD in a relayed
  frame describes the last hop, not the originator. Example 0x88 = modulation 8, country 8 (EU8).
- LASTHW (A:159, L:2525): `0x80 | hardware id`, written by every transmitter for itself. Bit 7 means "the last hop is
  the sending station itself" (`L:722-731`), not "gateway". In frames from this firmware it is always set.
- FW version (A:156): one byte, `SOURCE_VERSION` digits 2-3 as a number (A:31-38); receivers drop frames with a value
  1..34 (A:482). FW sub (A:157): one letter; 0x00 is sent as `#` (A:1125-1129); a literal 0x7E is not escaped
  (doc 11 section 1.1, DR-27).

### 3.5 Terminators and separators

`>` ends the source path, the type byte ends the destination, `0x00` ends the payload, `0x7E` ends the frame
(optional on receive, A:453-480). There are no length fields anywhere in the envelope, so every field must be
scanned for its terminator (`aprs_path_scan.h`).

### 3.6 FCS

16-bit sum of all bytes from offset 0 up to and including MOD (A:1104-1115, check A:417-421), stored big-endian.
Not a CRC. It does not cover FW, LASTHW, FW sub or 0x7E, and relays recompute it (re-encode). It is a second
integrity check on top of the radio's own 16-bit CRC (6), whose bytes never reach the software.
Check on doc 11's corpus frame `f001`: sum of the 0x2B + 0x88 + frame bytes = 0x132F, equal to the value printed there.

Annotated invented example (group text, no relay, 36 bytes; FCS computed over the first 30 bytes):

```
3A                       type ':'
03 2C 1B 0A              msg_id 0x0A1B2C03
14                       flags 0x10 mesh | hop 4
44 4C 30 41 42 43 2D 31  "DL0ABC-1"
3E                       '>'
32 36 32                 "262" (group)
3A                       ':' (destination terminator)
51 52 56 20 37 30 63 6D  "QRV 70cm"
00                       payload terminator
2B 88                    HW 43, MOD 0x88
06 9B                    FCS 0x069B
28                       FW 40
AB                       LASTHW 0x80 | 0x2B
61                       FW sub 'a'
7E                       end
```

The 12-byte gateway ACK for it, ack id 0x00019C40:
`41 40 9C 01 00 84 03 2C 1B 0A 01 00`.

## 4. Bytes per frame, by class

Classes: **addressing** = originator call + destination field; **path** = relay callsigns with their commas;
**payload** = bytes after the type-repeat up to the 0x00; **metadata** = msg_id 4, flags 1, HW, MOD, FCS 2, FW,
LASTHW, sub (12 bytes in every envelope frame); **framing** = type byte, `>`, type repeat, 0x00, 0x7E (5 bytes).
All frames below were built by hand from the layouts of section 1 and 2 and re-added by script; ToA at SF11/BW250/CR 4/6
explicit header, CRC on (section 6) with preamble 8 / 32.

| example frame                       | total | addr | path | payload | meta | frame | payload share |  ToA p8 | ToA p32 |
| ----------------------------------- | ----: | ---: | ---: | ------: | ---: | ----: | ------------: | ------: | ------: |
| TXT group, no relay, 40 B text      |    68 |   11 |    0 |      40 |   12 |     5 |           59% |  805 ms | 1001 ms |
| TXT group, 2 relays, 40 B text      |    86 |   11 |   18 |      40 |   12 |     5 |           47% |  952 ms | 1149 ms |
| TXT DM, 1 relay, 30 B text + `{042` |    76 |   16 |    9 |      34 |   12 |     5 |           45% |  854 ms | 1051 ms |
| TXT ack of a DM, 1 relay            |    58 |   16 |    9 |      16 |   12 |     5 |           28% |  707 ms |  903 ms |
| POS head only (no tail)             |    45 |    9 |    0 |      19 |   12 |     5 |           42% |  608 ms |  805 ms |
| POS typical (name, tail 25 B)       |    76 |    9 |    0 |      50 |   12 |     5 |           66% |  854 ms | 1051 ms |
| POS typical, 1 relay                |    85 |    9 |    9 |      50 |   12 |     5 |           59% |  952 ms | 1149 ms |
| HEY at origin (`R3;`)               |    29 |    9 |    0 |       3 |   12 |     5 |           10% |  461 ms |  657 ms |
| HEY after 1 relay                   |    46 |    9 |    9 |      11 |   12 |     5 |           24% |  608 ms |  805 ms |
| HEY after 4 relays                  |    97 |    9 |   36 |      35 |   12 |     5 |           36% | 1051 ms | 1247 ms |
| HN report, 3 entries                |    71 |   10 |    0 |      44 |   12 |     5 |           62% |  805 ms | 1001 ms |
| HN report, 8 entries                |   130 |   10 |    0 |     103 |   12 |     5 |           79% | 1346 ms | 1542 ms |
| gateway ACK (binary)                |    12 |    - |    - |       - |    - |     - |             - |  313 ms |  510 ms |

Fixed 17 bytes (metadata 12 + framing 5) cost about 150 ms at preamble 8 (marginal 8.85 ms per byte, section 6).
For a typical 40-byte group text with callsign and a group id, **28 of 68 bytes (41%) are not payload**; the
DM-ack of 16 payload bytes costs 58 bytes (72% overhead) and 707 ms. A HEY that is only `R3;` in 29 bytes is 90%
overhead, and grows with every relay because the path and signal group are appended (17 bytes per hop).

## 5. Redundancy observations

Each item is a candidate for MC5; the evidence is the source line, not a measurement of how often it occurs
(corpus statistics live in `02-corpus-stats.md`).

1. **The `{NNN` ack request duplicates msg_id.** `NNN` is `node_msgid` (P:5203), the same number whose low 10 bits are
   stored in msg_id (P:5157). 4 bytes of text per DM carry information already in bytes 1-4. The ack then repeats
   it a third time as `:ackNNN` (P:6191), in a 16-byte payload.
2. **Text ack repeats the destination callsign.** The 9-character padded call at the start of the ack payload
   (P:6191) is the frame's own destination field (P:6184); 9 of 16 payload bytes are the same call twice
   (doc 11 section 1.5 example shows `DK5EN-90 :ack063` addressed to `DK5EN-90`). The binary ack of 12 bytes does the
   same job with 4 bytes of acked id.
3. **Numbers as ASCII text.** Latitude/longitude as `ddmm.mm` take 7 + 8 chars plus hemisphere letters (and a 0.01'
   grid, about 18 m) where a binary encoding of the same grid is about 4 bytes in total; altitude `%06i` feet = 6 digits
   (binary 2 bytes), battery `%03d`, counts `%i`, group numbers `262;`, HEY signal groups `5,118,7;`, HN SNR values,
   and the 3-digit ack counter. `%.1f` sensor values carry the decimal point and a 3-char key each.
4. **Key names repeated per frame**: every tail value spends 3 key bytes (`/B=`, `/A=`); keys are in fixed order and
   mostly optional, so the order carries the presence information a bitmap could carry in 1-2 bytes.
5. **Constant per-node data in every frame**: HW (1), MOD (1), FW (1), FW sub (1), LASTHW (1) = 5 bytes, plus the 22-bit
   `gw_id` part of msg_id (about 2.75 bytes), none of which changes from one frame of a node to the next. The same
   node identity is also in its callsign.
6. **Callsigns as ASCII, repeated**: originator 4-9 bytes (callsign dictionary candidate), destination (`*`, group or
   callsign) and every relay's callsign appended with a comma. A relay callsign already appears in the neighbour
   matrix and in the HEY/HN reports of that node.
7. **Path duplication / growth**: path plus per-hop re-encoding means a frame grows by 8-10 bytes per hop (call +
   comma) while a hop counter byte also exists; the path is not used for routing (3.3), only for loop detection (L:2531)
   and topology learning.
8. **Separators**: `>` and the type-byte repeat exist only to delimit the destination; `0x00` ends the payload; `0x7E`
   is optional on receive (A:473-480). Together 4 bytes; with length fields they could be 1-2.
9. **FCS and PHY CRC are both on** (section 6); the FCS is a 2-byte byte-sum on top of a 16-bit hardware CRC.
   FW, LASTHW, FW sub and `0x7E` are outside the FCS, so they are carried without any integrity check at the app
   layer.
10. **Derivable fields**: msg_id counter (10 bits) is enough to dedup per node (22-bit node part is derivable from
    the call); MOD's country nibble equals the receiver's own country for any frame heard (the frame only gets
    through the radio when the profile matches); the HEY `H` / `HG` destination duplicates what the dedicated type byte
    `@` and gateway flag could carry; HEY payload `R<n>;` repeats `/N<n>` of the position tail (same quantity,
    P:6298 vs P:5702).
11. **Double ACK**: two identical 12-byte gateway ACKs per heard group text (GWACK-01), each flooded by relays.
12. **PN retry sends the full frame up to three times** (`pn_retry.h:10-12`), with changed msg_id bits 10-11; relays
    can not tell from the byte pattern that it is the same content.
13. **Payload filtering is lossy-free but not compressive**: `charset_filter_apply` removes illegal bytes only
    (A:1072-1074); there is no compression and no dictionary anywhere in the encoder.

## 6. Radio settings and time on air

Settings (source of the default values):

| parameter                  | default                                                                                                                                                    | source                                                                                                                         |
| -------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------ |
| frequency                  | 433.175 MHz (`RF_FREQUENCY`, EU8 profile)                                                                                                                  | `configuration_default.h:70-72`, `country_profile.cpp:90`                                                                      |
| spreading factor           | 11                                                                                                                                                         | `configuration_default.h:82-84`                                                                                                |
| bandwidth                  | 250 kHz (ESP32 stores kHz, nRF52 an index 1)                                                                                                               | `configuration_default.h:78-80`, `country_profile.cpp:90`                                                                      |
| coding rate                | 4/6 (`LORA_CR` = 6 is the ESP32 denominator form; nRF52 index 2); the "[1: 4/5 ..." comment is the nRF index scale                                         | `configuration_default.h:86-88`, `lora_setchip.cpp:279-280`, `country_profile.cpp:90`                                          |
| preamble                   | **8 symbols** in all country profile rows including EU8; **32** (`DEFAULT_PREAMPLE_LENGTH`) in the default row (codes 0, 3, 16) and in a fresh flash image | `country_profile.cpp:84-108`, G:259, `esp32_flash.cpp:598`                                                                     |
| sync word                  | 0x2B (MeshCom); 0x12 only for LoRa-APRS track mode                                                                                                         | G:656-657                                                                                                                      |
| header                     | explicit (no implicit-header call in the sources; SX126x-Arduino `LORA_FIX_LENGTH_PAYLOAD_ON` = false)                                                     | `lora_setchip.cpp:325,346` (RX/TX config); **unverified** for RadioLib builds beyond "no implicit call found"                  |
| payload CRC                | on (`true` / `setCRC(2)` for SX126x)                                                                                                                       | `lora_setchip.cpp:327,347,594-597`                                                                                             |
| IQ inversion               | off (`LORA_IQ_INVERSION_ON` = false)                                                                                                                       | `lora_setchip.cpp:330,350`; library README                                                                                     |
| low-data-rate optimisation | not set in repo code; library handles it; at SF11/BW250 the symbol time is 8.19 ms, below the 16 ms threshold, so off                                      | **unverified** per library, consistent with the earlier hand-check in `docs/lora-qrt-dk5en98-db0taw14-20261018-verdict.md:207` |
| TX power                   | 22 dBm default ceiling (bench limited to 2 dBm)                                                                                                            | `configuration_default.h:106-114`                                                                                              |

The fleet runs the EU8 profile (country nibble 8 in MOD, doc 11 section 1.6 example); I did not trace whether a node at
boot applies the profile or keeps `node_preamplebits` = 32 from flash defaults, so both preamble values are given
below. Existing docs differ: `campaign-gwack01-20261024.md:34` uses 32, `lora-qrt-dk5en98-db0taw14-20261018-verdict.md:207`
uses 8. The `TX_WATCHDOG_MS` comment (G:462) also assumes 32.

### Time on air (Semtech AN1200.13)

```
Tsym   = 2^SF / BW
Tpre   = (Npreamble + 4.25) * Tsym
Npay   = 8 + max( ceil( (8*PL - 4*SF + 28 + 16*CRC - 20*IH) / (4*(SF - 2*DE)) ) * (CR + 4), 0 )
ToA    = Tpre + Npay * Tsym
```

PL = frame length in bytes (the whole MC4 frame is the PHY payload), CRC = 1, IH = 0 (explicit header), DE = 0,
CR = 2 (4/6). SF11, BW 250 kHz: Tsym = 8.192 ms; Tpre = 100.4 ms (8 symbols) or 297.0 ms (32 symbols).

| PL (bytes) | symbols | payload part | ToA preamble 8 | ToA preamble 32 |
| ---------: | ------: | -----------: | -------------: | --------------: |
|         12 |      26 |     213.0 ms |       313.3 ms |        510.0 ms |
|         29 |      44 |     360.4 ms |       460.8 ms |        657.4 ms |
|         50 |      68 |     557.1 ms |       657.4 ms |        854.0 ms |
|        100 |     122 |     999.4 ms |      1099.8 ms |       1296.4 ms |
|        150 |     176 |    1441.8 ms |      1542.1 ms |       1738.8 ms |
|        200 |     230 |    1884.2 ms |      1984.5 ms |       2181.1 ms |
|        255 |     290 |    2375.7 ms |      2476.0 ms |       2672.6 ms |

Rows 12 and 29 are added for the gateway ACK and a bare HEY. Cross-checks: 12 bytes at preamble 32 = 510 ms
matches `campaign-gwack01-20261024.md:34`; the `TX_WATCHDOG_MS` comment (G:462) names about 2.7 s for 255 bytes,
which matches the preamble-32 value.

Consequences for byte savings (derived): the payload term goes up in steps of 6 symbols (49.2 ms) every time
`8*PL` crosses a multiple of 44 bits, i.e. every 5.5 bytes; the average marginal cost is 8.85 ms per byte
((1441.8 - 999.4) / 50). A saving smaller than the current step width may buy nothing. The preamble alone is
100 ms (8) or 297 ms (32), so a 12-byte ACK is 32% (8) or 58% (32) preamble.

## 7. Contradictions between doc 11 and the source

Numbered C1..C10. Doc 11 line numbers are `docs/architecture/11-wire-format.md`.

| #   | doc 11 says                                                                                                                                                                                                                                                                                                                                                              | source says                                                                                                                                                                                                                                                                                           |
| --- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| C1  | Anchors: decoder `aprs_functions.cpp:122` (l.45), encoder `1012-1122` (l.45-47), byte 5 `160-172` and `1025-1037` (l.115), FCS `417-428`, `1086-1097` (l.131), trailer `446-481` (l.69), `sendMessage` `loop_functions.cpp:3454` (l.163), ack `:4198` (l.169), gateway ack `lora_functions.cpp:1078-1095` (l.175), `PositionToAPRS` `4200-4495`, `msg_id` `3119` (l.104) | decoder A:172, encoder A:1007-1139, byte 5 A:208-221 / A:1020-1032, FCS A:417-421 / A:1104-1115, trailer A:449-484, `{NNN` P:5203, ack payload P:6191, gateway ack L:2336-2352, `PositionToAPRS` P:5481-5781, msg_id P:5157 (and nine sites). Every anchor in section 1 is stale by 50 to 2000 lines. |
| C2  | Maximum frame size 255 bytes (l.47-48)                                                                                                                                                                                                                                                                                                                                   | Encoder emits at most 254 bytes (A:1092-1131, section 1.1); decoder accepts up to 340 (A:12, 199) into 255-byte buffers                                                                                                                                                                               |
| C3  | ACK `[10]` ack level "0x00 node, 0x01 gateway" (l.183)                                                                                                                                                                                                                                                                                                                   | Only `gwAckFrame()` builds 0x41 frames and it writes 0x01 (`gw_ack_frame.h:45`); `ack_functions.h:18` lists "GW / Node" for 0x01; nothing writes 0x00                                                                                                                                                 |
| C4  | ACK is exactly 12 bytes, `[11]` terminator (l.184, 187)                                                                                                                                                                                                                                                                                                                  | `[11]` is an appendix length; receivers accept 3 and a 15-byte frame (`ack_attribution.h:40-68`); no sender in this repo                                                                                                                                                                              |
| C5  | LASTHW "bit7 = last sender is gateway/... flag" (l.64)                                                                                                                                                                                                                                                                                                                   | Bit 7 is "last hop is the sending station itself", set by every transmitter (A:159, L:2525, L:722-731); not a gateway flag                                                                                                                                                                            |
| C6  | Byte 5 bit 5 `msg_app_offline` "set by a gateway when re-emitting a server frame" (l.120)                                                                                                                                                                                                                                                                                | Set on the BLE copy when no phone is connected (L:2253-2271), by node feedback (P:1090) and BP notices (`bp_notice_frame.h:50`); the relayed frame restores the received value (L:2257-2260); no gateway re-emit setter in `src/`                                                                     |
| C7  | Source path "max 120 bytes" (l.57)                                                                                                                                                                                                                                                                                                                                       | `appendCallToPath` allows 119 characters (`MC_PATH_MAX_CHARS`, `aprs_structures.h:56`, A:1174-1185)                                                                                                                                                                                                   |
| C8  | HEY destination `H` / `HG`, weather shares type `0x40` (l.153-154)                                                                                                                                                                                                                                                                                                       | Third destination `HN` (hop 0 neighbour report, P:6387-6398, A:314-324); no sender of other `@` destinations found in `src/`                                                                                                                                                                          |
| C9  | "Destination: `*`, numeric group, or callsign" (l.141-143)                                                                                                                                                                                                                                                                                                               | A destination field may also be `VIA,DEST` (`checkVia`, `via_functions.cpp:143-153`; decode keeps the last comma element, A:291-297)                                                                                                                                                                  |
| C10 | MOD described without owner (l.61); HW "of the originating node"                                                                                                                                                                                                                                                                                                         | MOD is rewritten by every relay with the relay's own value (L:2526); only HW stays with the originator. A reader of l.61 would take MOD for an originator field                                                                                                                                       |

Doc 11 statements verified correct against source: byte-sum FCS covers offset 0 to MOD inclusive (A:419); FW 1..34
rejected (A:482); 0x00 and 0x7E in the FW-sub slot read back as `#` (A:456-466, 1125-1129); text ACK payload
`%-9.9s:ack%03i` (P:6191); binary ACK layout bytes 0-9 (`gw_ack_frame.h:35-44`); position tail order
(P:5741-5762).

## 8. Open questions and findings outside this document's scope

Open questions (unverified items collected):

- Q1: which preamble a node applies at boot (8 from the EU8 profile or 32 from the flash default); changes ToA by 197 ms per frame.
- Q2: whether the nRF52 scheduler uses the same trickle logic and the same HN rule as `esp32_main.cpp` (only the ESP32 file was read).
- Q3: low-data-rate optimisation and implicit/explicit header are decided inside RadioLib / SX126x-Arduino; the repo shows no override.
- Q4: how often `0x20`, `0x40`, VIA destinations, 15-byte ACKs and non-`H*` `@` frames occur in the field: needs the corpus.
- Q5: the full HW-id table (value to board) was not read; only 43 = Heltec V3 comes from doc 11.

Findings outside the file set (not edited, passed to the orchestrator):

- E1: After `encodeAPRS()` the relay clamps `size` to `UDP_TX_BUF_SIZE - 2` = 253 (L:2594-2595), which drops the final
  `0x7E` of a maximum-length (254-byte) frame. Tolerated by the decoder (optional marker, A:473-480), but the
  encoder/relay disagree on the maximum length.
- E2: Both the encoder clamp (A:1092-1093) and the relay clamp truncate the **payload tail** when path growth makes a
  long frame too big; there is no rule that keeps payload and drops a path element (`appendCallToPath` only refuses
  once the 119-character path limit is hit). A near-limit text silently loses its last bytes per hop. Edge case, only for
  long texts near 220 bytes of header plus payload.
- E3: A:1072-1074 copies the payload into `msg_buffer` before the 245-byte clamp is applied; callers use
  300-byte buffers, so no overflow today, but the clamp's safety depends on that.
- E4: Comments disagree on the CR scale: `configuration_default.h:86` documents `[1: 4/5, ..., 4: 4/8]` for a macro whose default 6
  is on the ESP32 denominator scale (5-8, `lora_setchip.cpp:279`).
- E5: `docs/campaign-gwack01-20261024.md:34` computes with preamble 32 while `lora-qrt-...-verdict.md:207` uses 8;
  one of them describes a different profile than the fleet runs.
