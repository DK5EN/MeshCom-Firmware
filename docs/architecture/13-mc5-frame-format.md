# MeshCom 5 frame format, version 4

Status: format sheet of campaign [MC5-CODEC-01](../campaign-mc5-codec-20261218.md), 2026-12-18. Nothing is transmitted yet; the
format can still change until the first node sends it. Reasons and alternatives: [12-mc5-protokoll.md](12-mc5-protokoll.md).
Where the two differ, this sheet is valid (list at the end).

## Rules

- Bits are written most significant bit first. Numbers are unsigned unless stated. `offset n` means: value + n is written.
- One frame is at most 255 bytes. No checksum field: the LoRa CRC covers the frame.
- **One valid encoding per content** (the frame; compressed text see type 0). The decoder rejects what the encoder would not produce: value out of range, padding bits
  not 0, wrong length.
- Types 1 to 5 have a fixed end: pad to a full byte, then the frame ends. More or fewer bytes: reject.
- Type 0 ends with text: pad to a full byte, then the text runs to the end of the frame.
- Unknown version, types 7 to 15: drop, do not relay. Types 16 to 31: relay, do not display (see "Types 16 to 31").
- A field without a stated range accepts every bit pattern, for example battery 101 to 127. Beyond the rules written here there
  are no cross-field checks: repeated groups or hashes, heard count against entries, report count against relay count, UTF-8
  validity and NUL bytes in text are all accepted.
- Rejected although not obvious: base-37 value 0 or from 37^6 up, an empty place before a character, a sender without a
  character or with more than 9, a byte outside A-Z and 0-9 before the SSID byte, group 0, name length 0, course above 359.

## Byte 0

3 bits version = 4, 5 bits type, so the byte is `0x80 + type`.

| Type  | Content                                                                                    |
| ----- | ------------------------------------------------------------------------------------------ |
| 0     | Text                                                                                       |
| 1     | Position                                                                                   |
| 2     | HEY (node) or HG (gateway)                                                                 |
| 3     | HN, neighbour report                                                                       |
| 4     | Text ACK                                                                                   |
| 5     | Gateway ACK                                                                                |
| 6     | Reserved (was: gateway ACK, wide id). Drop today                                           |
| 7     | Reserved: gateway ACK with path. Drop today                                                |
| 8-15  | Free. Drop, do not relay                                                                   |
| 16-31 | Extensions: standard header, then a body this version does not read. Relay, do not display |

## Callsign and SSID code

The base callsign is A-Z and 0-9. The SSID is a code from 0 to 110:

| Code    | Meaning                                      |
| ------- | -------------------------------------------- |
| 0       | no SSID                                      |
| 1-99    | `-1` to `-99`                                |
| 100-109 | `-00` to `-09` (written with a leading zero) |
| 110     | `-0`                                         |
| 111-127 | invalid                                      |

**Hash (16 bit):** FNV-1a 32 bit over: 1 byte salt (0-15), the base callsign in ASCII, 1 byte `0x80 + SSID number`. Then
`(h >> 16) XOR (h AND 0xFFFF)`. The SSID number is the numeric value: `-01` counts as 1; no SSID, `-0` and `-00` all count as 0.
Vectors: salt 0 DK5EN-98 `0x9B5C`, salt 1 DK5EN-98 `0x9930`, salt 0 DK5EN-1 and DK5EN-01 `0x85F5`, salt 0 DK5EN-14 `0x9B48`.

## Header (types 0 to 4)

| Field         | Bits          | Content                                                                                                                                                     |
| ------------- | ------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Version, type | 8             | byte 0                                                                                                                                                      |
| Sender        | 8 per char    | base callsign in ASCII, 1 to 9 characters                                                                                                                   |
| Sender SSID   | 8             | `0x80 + SSID code`; bit 7 ends the callsign                                                                                                                 |
| Id            | 32            | as in MC4: low 10 bits counter, above it 2 retry bits and the node part. Any value. ACK request (type 0) only when the counter (low 10 bits) is at most 999 |
| Server        | 1             | flag                                                                                                                                                        |
| Track         | 1             | flag                                                                                                                                                        |
| Mesh          | 1             | flag                                                                                                                                                        |
| App offline   | 1             | flag                                                                                                                                                        |
| Targeted      | 1             | 0 flooded, 1 only the listed relays forward                                                                                                                 |
| Hop           | 3, targeted 4 | hops left                                                                                                                                                   |
| Relay count   | 4             | 0 to 15. Targeted: hop must not be above the relay count                                                                                                    |
| Relay hashes  | 16 each       | flooded: relays passed so far. Targeted: the whole way                                                                                                      |

- **Targeted:** a relay forwards when hop is above 0 and its own hash is at index `relay count - hop`; it lowers the hop by 1.
  Relay count 0 with hop 0 is valid: a direct neighbour, nobody forwards.
- **Flooded:** a relay adds its hash and lowers the hop by 1. Hop 0 or relay count 15: not forwarded.

## Destination (types 0 and 4)

| Kind (2 bits) | Meaning       | Then                                                                              |
| ------------- | ------------- | --------------------------------------------------------------------------------- |
| 0             | broadcast `*` | nothing                                                                           |
| 1             | group         | 17 bits, 1 to 131071                                                              |
| 2             | personal      | 32 bits base callsign (1 to 6 characters), 7 bits SSID code                       |
| 3             | name          | 1 bit service (0 hashtag, 1 service), 4 bits length 1 to 15, 6 bits per character |

- **Base callsign in 32 bits:** 6 places base 37, first character highest. Empty place 0, `0`-`9` = 1-10, `A`-`Z` = 11-36. Empty
  places only at the end.
- **Name characters:** `0`-`9` = 0-9, `A`-`Z` = 10-35, `-` = 36; 37 to 63 invalid. The `#` is not transmitted.
- **Service** carries names such as `APRS2SOTA` and callsigns with more than 6 characters. A name that kind 2 can hold (1 to 6
  characters A-Z and 0-9, optionally `-` and 1 or 2 digits) is invalid here.

## Type 0: text

| Field       | Bits | Content                                                                                                                                                           |
| ----------- | ---- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Destination |      | see above                                                                                                                                                         |
| ACK request | 1    | only present for personal and service destinations: the sender asks for a text ACK with the number = counter of the id. Not allowed when the counter is above 999 |
| Text kind   | 2    | 0 plain, 1 compressed with table 1, 2 and 3 reserved                                                                                                              |
| Padding     | 0-7  | zero, to the next full byte                                                                                                                                       |
| Text        | 8 n  | to the end of the frame, at most 195 bytes, so 15 relay hashes always fit. Only kind 0 may be empty                                                               |

A node that does not know the text kind relays the frame and does not display the text. The codec hands the coded bytes over
unchanged; compression is its own module and does the checks of table 1.

**Table 1:** order-1 byte model with a 32-bit arithmetic coder, message ended by its own end symbol, trailing zero bytes not
transmitted (the reader reads zeros past the end). Plain text is sent when the coded form is not shorter. The
reader rejects an empty coded text, a last byte 0x00, a text that is not longer than its coded form and a text of more than 195
bytes: the limit is the same for plain and compressed text. Coded text is not canonical: several last bytes can give the same
text and bytes after the end symbol are not detected, so nothing may compare coded bytes to find duplicates. Definition and test vectors:
`src/mc5_text_table.h`, `test/golden/mc5/text.txt`.

## Type 1: position

Always broadcast, no destination field.

| Field          | Bits   | Content                                                                                                        |
| -------------- | ------ | -------------------------------------------------------------------------------------------------------------- |
| Latitude       | 21     | 0.01 minutes, north positive, offset 540000, range -540000 to 540000                                           |
| Longitude      | 22     | 0.01 minutes, east positive, offset 1080000, range -1080000 to 1080000                                         |
| Other symbol   | 1      | 0: table `/`, symbol `#`. 1: 8 bits table, 8 bits symbol (0x21 to 0x7E each) follow. `/#` is only sent as 0    |
| Comment length | 5      | 0 to 31 bytes                                                                                                  |
| Name length    | 5      | 0 to 31 bytes, 0 = no name                                                                                     |
| Present        | 19     | one bit per field below, field 0 is the highest bit (the C++ API numbers them the other way: field 0 is bit 0) |
| Fields         |        | the present ones in this order                                                                                 |
| Padding        | 0-7    | zero                                                                                                           |
| Comment, name  | 8 each | bytes, UTF-8                                                                                                   |

| No  | Key | Content              | Bits        | Offset | Unit, rule                                                           |
| --- | --- | -------------------- | ----------- | ------ | -------------------------------------------------------------------- |
| 0   | B   | battery              | 7           | 0      | %                                                                    |
| 1   | A   | altitude             | 18          | 4000   | feet, as in MC4 `/A=`                                                |
| 2   | N   | neighbours           | 7           | 0      |                                                                      |
| 3   | P   | pressure             | 14          | 0      | 0.1 hPa                                                              |
| 4   | H   | humidity             | 10          | 0      | 0.1 %                                                                |
| 5   | T   | temperature          | 12          | 550    | 0.1 °C                                                               |
| 6   | O   | outside temperature  | 12          | 550    | 0.1 °C                                                               |
| 7   | F   | pressure altitude    | 14          | 500    | as in MC4 `/F=`                                                      |
| 8   | Q   | sea level pressure   | 14          | 0      | 0.1 hPa                                                              |
| 9   | G   | gas resistance       | 17          | 0      | 0.1 kOhm                                                             |
| 10  | C   | CO2                  | 16          | 0      | ppm                                                                  |
| 11  | R   | groups               | 3 + 17 each | 0      | 3 bits count - 1, count 1 to 6; each 1 to 131071                     |
| 12  | V   | sensor block version | 2           | 0      | 1 = `2`, 2 = `3`, 3 = `5`, 0 invalid. Not compared with other fields |
| 13  | U   | bus voltage          | 14          | 0      | 0.01 V                                                               |
| 14  | I   | current              | 19          | 262144 | 0.1 mA                                                               |
| 15  | D   | digital inputs       | 8           | 0      | bit pattern, first character highest                                 |
| 16  | Y   | flag                 | 0           |        | presence only                                                        |
| 17  | S   | UV index             | 8           | 0      | 0.1                                                                  |
| 18  | K   | course and speed     | 9 + 10      | 0      | course 0 to 359 degrees, then speed 0 to 1023 km/h                   |

The order of the tags in an MC4 text is not information and is not transmitted.

## Type 2: HEY

| Field            | Bits | Content                                                                                                                   |
| ---------------- | ---- | ------------------------------------------------------------------------------------------------------------------------- |
| Gateway          | 1    | 0 H, 1 HG                                                                                                                 |
| Hardware         | 8    | hardware id                                                                                                               |
| Firmware         | 8    | version number                                                                                                            |
| Firmware sub     | 8    | letter, ASCII 0x21 to 0x7E                                                                                                |
| Salt             | 4    | salt of the sender's hash, default 0                                                                                      |
| Neighbours known | 1    | 1: 7 bits neighbour count follow                                                                                          |
| Report count     | 4    | 0 to 15                                                                                                                   |
| Reports          |      | each: 1 bit count known, 7 bits neighbour count if known, 8 bits RSSI (positive number), 6 bits SNR offset 32 (-32 to 31) |

## Type 3: HN, neighbour report

Never relayed: targeted 0, hop 0 and relay count 0 are required.

| Field       | Bits    | Content                                                                                                                 |
| ----------- | ------- | ----------------------------------------------------------------------------------------------------------------------- |
| Heard       | 7       | number of stations heard                                                                                                |
| Truncated   | 1       | 1: more stations were heard than listed                                                                                 |
| Entry count | 4       | 0 to 8                                                                                                                  |
| Entries     | 25 each | 16 bits hash of the heard station, 8 bits SNR offset 128 (-128 to 127 dB), 1 bit collision (two senders with this hash) |

## Type 4: text ACK

Destination (personal or service only), 1 bit (0 ack, 1 rej), 10 bits number 0 to 999. Other numbers travel as plain text.

## Type 5: gateway ACK

No header, no sender, as in MC4. One form, 6 bytes: 3 bits hop, 32 bits id of the acknowledged frame, 5 bits padding (zero). Any id is valid.

| Bits | Content                                                        |
| ---- | -------------------------------------------------------------- |
| 8    | `0x85`                                                         |
| 3    | hop                                                            |
| 32   | id of the acknowledged frame, as in the MC4 ACK (bytes 6 to 9) |
| 5    | padding, zero                                                  |

Type 6 (the former form with a wide id) is reserved and dropped like type 7.

## Types 16 to 31: extensions

Standard header, padding to a full byte, then bytes this version does not read, at most 195. A node relays them like any other frame
and does not display them. Without this range every new frame type would need an update of all relays first: the presence bits
of type 1 are all used and types 1 to 5 have no spare bit.

## Differences to 12-mc5-protokoll.md

- HN is its own type 3; the HEY keeps 1 bit for H or HG. The old type 3 ("other `@`", 18 of 613,495 captured frames) is gone.
- No raw text form for positions and HEY, no tag order. Frames of the own firmware always fit the typed form.
- Text compression from the start, hashtag and service names as destination, UV index, course and speed.
- Text starts on a full byte; this costs nothing, the padding only moves.
- Unknown types are not all dropped: 16 to 31 are relayed (4.6 drops every unknown type).
- The id is always 32 bits, unchanged from MC4 (decision of 2026-12-18, replaces 12-mc5-protokoll.md 4.2): no wide bit, no 12-bit form, one gateway ACK form of 6 bytes, no callsign hash in the ACK. Type 6 is reserved.
- The hash uses the SSID number, so `-01` and `-1` give the same hash (4.9 says so, the byte values of 4.3 did not).

## Encoder input

The encoder returns an error instead of changing a value. Error: ACK request with another destination, hop above the limit, HN with
targeted, hop or relays, presence bits 19 and up, any value that does not fit. Ignored: fields of other types and values whose
"known" flag is 0. The caller clamps RSSI, SNR and sensor values.

## Not carried over from MC4

MOD, LASTHW, via lists in the destination, positions to a destination other than `*`.
