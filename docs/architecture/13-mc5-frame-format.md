# MeshCom 5 frame format, version 4

Status (2026-12-25): format sheet, implemented in `src/mc5_codec.h/.cpp` and `src/mc5_text.h/.cpp` with a Python
counterpart (`tools/lora_corpus/mc5_frame.py`, `mc5_text_table.py`) and vectors in `test/golden/mc5/`. The firmware sends
a MeshCom 5 copy after each MeshCom 4 frame; the format is not released and can still change. Reasons and alternatives:
[12-mc5-protokoll.md](12-mc5-protokoll.md). Where the two differ, this sheet is valid (list at the end).

## Rules

- Bits are written most significant bit first. Numbers are unsigned unless stated. `offset n` means: value + n is written.
- One frame is at most 255 bytes. No checksum field: the LoRa CRC covers the frame.
- **One valid encoding per content** (the frame; compressed text see type 0). The decoder rejects what the encoder would not produce: value out of range, padding bits
  not 0, wrong length.
- Types 1 to 5 have a fixed end: pad to a full byte, then the frame ends. More or fewer bytes: reject.
- Types 0 and 6 end with text: pad to a full byte, then the text runs to the end of the frame.
- Unknown version, types 7 to 15: drop, do not relay. Types 16 to 31: relay, do not display (see "Types 16 to 31"), except type 24, which is remote management (see "Type 24").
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
| 6     | Text part: one part of a long text (see type 6)                                            |
| 7     | Reserved: gateway ACK with path. Drop today                                                |
| 8-15  | Free. Drop, do not relay                                                                   |
| 24    | Remote management (RM1): a command or the reply to it (see type 24)                        |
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

## Header (types 0 to 4, 6 and 16 to 31)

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
| Priority      | 2             | 0 normal, 1 EMCOM, 2 EMCOM urgent, 3 reserved. Every value is valid; a relay never changes it and relays 3 as received. Type 3 has it too                   |
| Relay count   | 4             | 0 to 15. Targeted: hop must not be above the relay count                                                                                                    |
| Relay hashes  | 16 each       | flooded: relays passed so far. Targeted: the whole way                                                                                                      |

- **Targeted:** a relay forwards when hop is above 0 and its own hash is at index `relay count - hop`; it lowers the hop by 1.
  Relay count 0 with hop 0 is valid: a direct neighbour, nobody forwards.
- **Flooded:** a relay adds its hash and lowers the hop by 1. Hop 0 or relay count 15: not forwarded.
- **Priority:** the two bits sit directly after the hop and before the relay count. They only mark the frame; what a node does with
  them (queue order, caps) is not part of the frame format. Type 5 has no header and no priority.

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
| Text        | 8 n  | to the end of the frame, at most 195 bytes, so 15 relay hashes always fit (worst case exactly 255 bytes, see "Frame size"). Only kind 0 may be empty              |

A node that does not know the text kind relays the frame and does not display the text. The codec hands the coded bytes over
unchanged; compression is its own module and does the checks of table 1.

**Table 1:** order-1 byte model with a 32-bit arithmetic coder, message ended by its own end symbol, trailing zero bytes not
transmitted (the reader reads zeros past the end). Plain text is sent when the coded form is not shorter. The
reader rejects an empty coded text, a last byte 0x00, a text that is not longer than its coded form and a text of more than 195
bytes: the limit is the same for plain and compressed text. Coded text is not canonical: several last bytes can give the same
text and bytes after the end symbol are not detected, so nothing may compare coded bytes to find duplicates. Definition and test vectors:
`src/mc5_text_table.h`, `test/golden/mc5/text.txt`.

## Type 6: text part (long text)

One text that is longer than a frame is cut into 2 to 16 frames of this type; the receiver puts them back in order. The body is the
body of type 0 (destination, ACK request with the same rule, text kind), then two more fields before the padding:

| Field       | Bits | Content                                                                           |
| ----------- | ---- | --------------------------------------------------------------------------------- |
| Destination |      | as type 0                                                                         |
| ACK request | 1    | as type 0, only personal and service; the number is the counter of this part's id |
| Text kind   | 2    | as type 0; every part is coded on its own                                         |
| Part        | 4    | part number - 1, so 1 to 16 on the sheet; at most the total                       |
| Total       | 4    | number of parts - 1, so 2 to 16 on the sheet (1 would be a plain type 0)          |
| Padding     | 0-7  | zero                                                                              |
| Text        | 8 n  | to the end of the frame, 1 to 195 bytes, never empty (also not for text kind 0)   |

- **Counter:** the counter of every part (id AND 0x3FF) is at most 999, with or without an ACK request, so the parts can take
  consecutive numbers. The frame format does not say how the sender numbers them.
- **Which parts belong together** is the job of the reassembly, not of this codec: sender, destination, total and the counter
  minus the part index. Each part is an ordinary frame for the relays; they forward it like type 0 and do not look at part or total.
- **Size:** the header of type 6 is 8 bits longer than that of type 0. In one corner 195 text bytes no longer fit (see "Frame size").

## MeshCom 4 form of priority and long text

The converters (`src/mc5_from_mc4.cpp`, `src/mc4_from_mc5.cpp`) carry priority and text parts through MeshCom 4 as a prefix of the
message text. The form is frozen; each part is optional, in this order:

1. `[EMCOM] ` is priority 1, `[EMCOM!] ` priority 2. Exact, upper case, one space. Priority 0 and 3 write no marker.
2. `(2/3) ` is type 6, part 2 of 3. Decimal without leading zeros, total 2 to 16, part 1 to total, exactly one space.

- **MeshCom 4 to 5:** a prefix is cut off only when at least one byte of text is left behind it (for a personal message the
  ACK request tail `{NNN` does not count) and, for the part, the counter (id AND 0x3FF) is at most 999. Anything else stays text
  of a type 0 frame, byte for byte. Only the first marker and the first prefix are read: `(1/3) (1/3) x` is part 1 of 3 with the
  text `(1/3) x`; a marker behind the prefix is text. Text of special meaning (`{ping}`, `{CET}`, `RM1 `, `:ack`) does not start
  with a marker and is not touched. The 195 byte limit applies to the text behind the prefix. A type 6 frame always fits 255
  bytes here, because the MeshCom 4 frame has 254 at most.
- **MeshCom 5 to 4:** marker, then prefix, then text, then the ACK request tail, for type 0 and type 6. A rebuilt text that does
  not fit the MeshCom 4 frame is dropped (`long`), never cut.
- **Round trip:** every accepted MeshCom 4 frame comes back byte for byte, id included. A native type 0 frame with priority 0
  whose text itself starts with `(2/3) ` renders to the same MeshCom 4 text as the type 6 frame; that is harmless, because a
  MeshCom 4 reader cannot tell them apart anyway and the way back reads both as type 6.
- **Left out:** the priority of every type but 0 and 6, and the further position values, have no place in MeshCom 4 and are dropped.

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
| Further values | 1      | flag, directly after the 19 bits: 1 = a block of further values follows the fixed values (see below)           |
| Fields         |        | the present ones in this order                                                                                 |
| Further block  |        | only with the flag: count 4 bits (1 to 15), then per entry number 6, width 2, value                            |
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

### Further values

The 19 fields above are full; the 20th flag opens a second list so that new sensors need no new frame version. The 19 bits and their
wire order stay as they are. The block comes after the last fixed value and before the padding:

| Field  | Bits    | Content                                               |
| ------ | ------- | ----------------------------------------------------- |
| Count  | 4       | 1 to 15 entries (0 is invalid: no block means flag 0) |
| Number | 6       | 1 to 63                                               |
| Width  | 2       | bytes of the value minus 1: 1, 2, 3 or 4 bytes        |
| Value  | 8 to 32 | signed, two's complement of that width                |

- **Canonical form:** numbers strictly ascending (so none twice), count not 0, and the width is the smallest that holds the value:
  1 byte for -128 to 127, 2 for -32768 to 32767, 3 for -8388608 to 8388607, else 4. A wider form of the same value is rejected.
- **Unknown numbers** are normal entries, decoded and kept. A relay that re-encodes a frame writes them byte for byte; a node
  that does not know a number does not use the value.
- The C++ side keeps the flag in `extraCount` (above 0 = flag set), not in `present`; `present` above 19 bits stays an encoder error.

| No.      | Value                           | Unit              |
| -------- | ------------------------------- | ----------------- |
| 1, 2, 3  | wind mean, gust, direction      | 0.1 km/h, degree  |
| 4, 5     | rain last hour, last 24 h       | 0.1 mm            |
| 6        | illuminance                     | lux               |
| 7, 8     | power, shunt voltage            | mW, 0.01 mV       |
| 9, 10    | NTC temperature, analog input   | 0.1 degree, 0.001 |
| 11       | air quality index               | 1                 |
| 12, 13   | particulates PM2.5, PM10        | 0.1 ug/m3         |
| 14, 15   | soil temperature, soil moisture | 0.1 degree, 0.1 % |
| 16       | dose rate                       | nSv/h             |
| 17, 18   | second supply: voltage, current | 0.01 V, 0.1 mA    |
| 19, 20   | water level, snow depth         | mm                |
| 21 to 63 | free                            |                   |

The codec carries the numbers and values and does not check units or ranges. The firmware measures only 1, 2 and 7 to 10 today.
MeshCom 4 has no tag for any of these values, so a conversion to MeshCom 4 drops them.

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

Never relayed: targeted 0, hop 0 and relay count 0 are required. The priority bits are free.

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

## Type 24: remote management

The command and the reply of RM1 ([rm1-hmac.md](../rm1-hmac.md), [rm1-commands.md](../rm1-commands.md)). Standard header, then padding
to a full byte (as for every type 16 to 31, so a relay that does not know the type carries the body as an opaque block), then:

| Field       | Bits | Content                                                                                                                                                                                        |
| ----------- | ---- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Destination | 41   | coded as for type 0, a station only (kind 2: 6 characters and SSID code): the node for a command, the asker for a reply                                                                        |
| Reply       | 1    | 0 command, 1 reply                                                                                                                                                                             |
| Counter     | 32   | the counter of the command, as a number (RM1 text: decimal, no leading zeros). A reply carries the counter of its command                                                                      |
| Command     | 8    | number of the command (table below). 0 is invalid in a command and means "not given" in a reply                                                                                                |
| Result      | 2    | reply: 0 `ok`, 1 `err`. In a command always 0; 2 and 3 do not exist                                                                                                                            |
| Text kind   | 2    | as type 0 (0 plain, 1 table 1, 2 and 3 reserved)                                                                                                                                               |
| Padding     | 0-7  | zero, to the next full byte                                                                                                                                                                    |
| Tag         | 64   | the 8 bytes of the RM1 tag (HMAC-SHA256, shortened), as in the RM1 text; carried, never computed or checked on the way                                                                         |
| Text        | 8 n  | command: the arguments (empty without arguments, at most 39 characters). Reply: the result text after `ok ` or `err ` (1 to 105 characters). Only a command with text kind 0 may have it empty |

- **The tag covers the same canonical string as RM1 today**, so the node verifies it exactly as before. The converters never touch it.
- **A reply does not name its command**: the RM1 text of a reply has no command, so the converter cannot know the number. It writes 0.
  A node that sends type 24 itself may fill the number; the reader accepts 0 and any number of the list in a reply and writes the
  same text either way.
- **Numbers:** the place of the command in `RM_COMMAND_LIST` (`src/rm_commands.h`), counted from 1 (`reboot` 1 ... `gpio` 28; the
  table is in [rm1-commands.md](../rm1-commands.md)). A new command is appended and gets the next number; a number is never
  reused or moved, reordering the list fails the pinned tables of `test/test_mc5_codec` and `tools/tests/test_mc5_frame.py`. 29 to
  254 are free, 255 is kept for a later extension. The codec carries every number 1 to 255; the converter back to MeshCom 4 drops a
  number of no known command.
- **Reader (codec):** destination other than a station, number 0 in a command, a result above 1 or other than 0 in a command, padding
  bits, text kind other than 0 without text and a reply without text are errors. The codec does not know the commands.
- **MeshCom 4 form:** the direct message `RM1 <ctr> <cmd>[ <args>] <tag>` or `RM1 <ctr> ok|err <result> <tag>` without `{NNN` tail,
  exactly as in rm1-hmac.md: counter in decimal without leading zeros (0 only for `sync`), one space between the parts, `<tag>`
  16 lower-case hex digits, command name of the list in lower case, arguments and result printable ASCII without a space at the
  start or the end and without a double space. `mc5FromMc4()` writes type 24 for exactly that text, to a station (not to all, a
  group, a service name or a name the 6 character form cannot hold); anything else stays a type 0 text, byte for byte (unknown
  command, leading zero, upper-case hex, double space, no tag, counter 0 for another command, more than 39 characters of
  arguments or 105 of result, marker `[EMCOM]` or part prefix in front, ACK request tail). `mc4FromMc5()` writes the same text back,
  so MeshCom 4 to 5 to 4 is the identity; the message id stays. No type 24 frame carries priority text: the header priority is left
  out like on every type but 0 and 6, and a text with `[EMCOM] ` in front is a type 0 text.
- **Drop on receive (MeshCom 5 to 4):** number of no known command, counter 0 in a command but `sync`, a destination that is no
  station, a text off the grammar (control byte, double space, space at an end, too long). The frame is dropped with the reason `rm`, never
  guessed. Type 24 is delivered to the normal receive path; the other types 16 to 31 stay extensions.
- **Size:** header 47 bytes at most with 15 relays, body 11 bytes plus the 8 byte tag, so a command and the longest reply (105
  characters of result) always fit. `reboot` from `DK5EN-1` to `DK5EN-90`, hop 2, no relays: 32 bytes (61 as MeshCom 4);
  `ok rebooting`: 41 bytes (67); a `status` reply of 48 characters: 80 bytes plain (106).

Example, the `reboot` command of the vectors (`98444B35454EE20000000724008F0EBE922D0000000040400102030405060708`): byte 0 `98`, sender
`DK5EN`, SSID byte `E2`, id, flags and padding, destination `8F0EBE922D00` (kind 2, `DK5EN`, SSID code 90), reply 0, counter 1,
number 1, result 0, kind 0, tag `0102030405060708`.

## Types 16 to 31: extensions

Standard header, padding to a full byte, then bytes this version does not read, at most 195 (type 24 is no extension any more, see
above). A node relays them like any other frame A node relays them like any other frame
and does not display them. Without this range every new frame type would need an update of all relays first: the presence bits
of type 1 are all used and types 1 to 5 have no spare bit.

## Frame size

Bits before the text of the longest header: byte 0 (8), sender of 9 characters and SSID byte (80), id (32), five flags (5), targeted
hop (4), priority (2), relay count (4), 15 relay hashes (240) = 375 bits. With the longest destination (a 15 character name: 97
bits) and the ACK request bit (1, service only):

| Type | Fixed part after the destination | Bits before the text | Bytes | Text of 195 bytes   |
| ---- | -------------------------------- | -------------------- | ----- | ------------------- |
| 0    | text kind 2                      | 475                  | 60    | 255 bytes, fits     |
| 6    | text kind 2, part 4, total 4     | 483                  | 61    | 256 bytes, too long |

- **Type 0** still fits exactly: the two priority bits moved into padding. `MC5_TEXT_MAX` stays 195.
- **Type 6** is one byte over only in the corner of a 9 character sender, 15 relay hashes and a 15 character destination name
  (a name of 14 characters or a personal destination fits). There the encoder returns the length error, never a shortened frame;
  with 194 text bytes the frame is exactly 255 bytes. A sender that splits text should cut by the real header length.
- **Position** with all 19 values, 6 groups, 15 further values of 4 bytes, comment and name of 31 bytes each, 15 relays and the
  longest header takes 236 bytes.
- Typical frames (hop 4, no relays, short text): group text 21 bytes (unchanged), direct message 25 (unchanged), text ACK 19 to
  20, position with 6 values 43 to 44. The three new bits (priority and flag) are absorbed by the padding in most frames.

## Differences to 12-mc5-protokoll.md

- HN is its own type 3; the HEY keeps 1 bit for H or HG. The old type 3 ("other `@`", 18 of 613,495 captured frames) is gone.
- No raw text form for positions and HEY, no tag order. Frames of the own firmware always fit the typed form.
- Text compression from the start, hashtag and service names as destination, UV index, course and speed.
- Text starts on a full byte; this costs nothing, the padding only moves.
- Unknown types are not all dropped: 16 to 31 are relayed (4.6 drops every unknown type).
- The id is always 32 bits, unchanged from MC4 (decision of 2026-12-18, replaces 12-mc5-protokoll.md 4.2): no wide bit, no 12-bit form, one gateway ACK form of 6 bytes, no callsign hash in the ACK. Type 6 is now the text part of a long text.
- Priority bits (2, after the hop) in every header, a text part type 6 for long texts and a 20th position flag with a list of further
  values (campaign MC5-FORMAT-01, 2026-12-18; the version stays 4, the format was not released).
- The hash uses the SSID number, so `-01` and `-1` give the same hash (4.9 says so, the byte values of 4.3 did not).

## Encoder input

The encoder returns an error instead of changing a value. Error: ACK request with another destination, hop above the limit, HN with
targeted, hop or relays, presence bits 19 and up, a priority above 3, a text part with total below 2, part 0 or above total, no text or a counter above 999, further values with a number outside 1 to 63, not ascending or more than 15, any value that does not fit. Ignored: fields of other types and values whose
"known" flag is 0. The caller clamps RSSI, SNR and sensor values.

## Not carried over from MC4

MOD, LASTHW, via lists in the destination, positions to a destination other than `*`.

## Before MeshCom 5 goes on air

Open:

1. Bench measurement of MeshCom 4 reception with and without the MeshCom 5 copy, and a 24 h run (planned 2026-12-26).
2. Bench, own nodes, group 9999, 2 dBm: the lower spreading factor against the MeshCom 4 one on weak links; released
   firmware v4.35p, v4.40a and v4.41a next to MeshCom 5.
3. Official firmware: after a received frame, a node whose own frame has waited over 60 s holds only briefly
   (`CSMA_AGE_STAGE2_MS`), while the longest MeshCom 5 frame takes 1,127 ms. To be settled with Kurt.
4. Server and apps: `#NAME` destinations, and the rule for MeshCom 4 nodes.
5. Decisions: readiness threshold for switching MeshCom 4 off; rules on 868 and 915 MHz.

## Test data and privacy

- The text table holds only byte statistics, no messages or callsigns. The training messages stay outside the repository.
- Captured frames and records made from them stay outside the repository; failure output and summaries carry counts and
  frame numbers, never callsigns or text.
- Vectors use DK5EN and Q-prefix callsigns.
