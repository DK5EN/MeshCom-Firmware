# LORA-BYTES-01 / 04: outside research on carrying short messages in few bytes

Wave 1, track C. Date: 2026-11-29. Research only; no firmware change, no hardware, no corpus data
in this file. All callsigns and texts below are invented (DL0ABC-1 style).

## 0. How to read this document

Basis tags used in every table:

| Tag | Meaning                                                                                  |
| --- | ---------------------------------------------------------------------------------------- |
| S   | number or fact stated by a source (reference id in brackets, list in section 12)         |
| D   | derived by me by arithmetic from a sourced formula or sourced field sizes (method given) |
| E   | my estimate or recollection, not verified in a source; treat as a hypothesis to measure  |
| R   | observation of this repository (read only), not a literature fact                        |

Scope note: the MC4 byte layout is owned by `01-*.md` and the corpus statistics by `02-*.md`.
This file only says what outside work offers, with costs, and which candidates are worth a
prototype run against the real corpus (section 11).

Three structural facts frame everything below:

1. **Relays need a header, not the text.** A relay only forwards bytes. It needs destination,
   hop budget and a duplicate key. Only endpoints (display nodes, phone app, gateway) must decode
   text and telemetry. Heavy decoders therefore only matter where the message is consumed. [E]
2. **The PHY already checks the frame.** The repo sets the LoRa payload CRC on
   (`src/lora_setchip.cpp:62`, `:366`, `rf_crc = true`) [R]. The SX126x/SX127x payload CRC is
   16 bit [S: R33]. A frame with flipped bits never reaches the decoder, so "bit error
   propagation" of a compressed or bit-packed stream is only a concern for damage that happens
   after the PHY check (RAM faults, relay bugs). The MC4 trailer `FCS:` is then mostly redundant
   for corruption detection; whether it serves another purpose is a question for `01-*.md`. [E]
3. **Transition doubles the price of every byte.** With MC4 and MC5 both on air for 12 to 18
   months, an MC5 frame is pure extra airtime. Section 1 puts numbers on that.

## 1. Airtime and symbol granularity (item 7, first because it prices everything else)

### 1.1 Formula and parameters

Semtech time-on-air (AN1200.13) [S: R32, formula as reproduced by R34]:

- symbol time `Tsym = 2^SF / BW`
- preamble `(Npre + 4.25) * Tsym`
- payload symbols `8 + max(ceil((8*PL - 4*SF + 28 + 16*CRC - 20*IH) / (4*(SF - 2*DE))) * (CR + 4), 0)`
  where `CR` is 1..4 for 4/5..4/8, `IH` = 1 for implicit header, `DE` = 1 when low data rate
  optimisation (LDRO) is on.

Setting used here: SF11, BW 250 kHz, `Tsym = 8.192 ms`, payload CRC on, explicit header,
`Npre = 8` (the real MeshCom preamble length is an assumption; check `01-*.md`). LDRO is off:
Semtech turns it on when `Tsym > 16 ms`, which SF11 at BW125 (16.4 ms) triggers and BW250 does
not [D from S: R32, R34].

### 1.2 Time on air by payload length (D, computed with the formula above)

| Payload bytes | CR 4/5 (ms) | CR 4/6 (ms) | CR 4/8 (ms) |
| ------------: | ----------: | ----------: | ----------: |
|            10 |         248 |         264 |         297 |
|            20 |         330 |         363 |         428 |
|            30 |         412 |         461 |         559 |
|            40 |         494 |         559 |         690 |
|            50 |         576 |         657 |         821 |
|            60 |         616 |         707 |         887 |
|            80 |         780 |         903 |       1,149 |
|           100 |         944 |       1,100 |       1,411 |
|           128 |       1,149 |       1,346 |       1,739 |
|           150 |       1,313 |       1,542 |       2,001 |
|           200 |       1,681 |       1,985 |       2,591 |
|           255 |       2,091 |       2,476 |       3,246 |

The task brief quotes about 2.7 s for 255 bytes; my computed 2.48 s at 4/6 with an 8-symbol
preamble differs, so either the preamble is longer or the CR differs. Whichever it is, the
ratios below hold.

### 1.3 What a byte is worth

| Quantity                                           | Value                        | Basis |
| -------------------------------------------------- | ---------------------------- | ----- |
| Information per interleaving block, SF11, DE=0     | `4*SF` = 44 bit = 5.5 byte   | D     |
| Symbols per block at CR 4/6                        | `CR+4` = 6 symbols = 49.2 ms | D     |
| Marginal airtime per payload byte, CR 4/6          | about 9.0 ms (49.2 ms / 5.5) | D     |
| Fixed floor of an empty frame (preamble + 8 symb.) | about 166 ms                 | D     |
| Time on air of a 20 byte frame                     | 363 ms (floor is 46 percent) | D     |
| Block size at SF9 / SF10 / SF12 (DE=0)             | 4.5 / 5.0 / 6.0 byte         | D     |

Consequences:

- **Bytes only count in steps.** Airtime is a staircase: 5 to 6 bytes per 49 ms step at SF11
  and CR 4/6. Saving 3 bytes is worth 0 or 49 ms depending on where the frame sits on the
  staircase. Over a corpus the expectation is the linear 9 ms/byte; for a single message it is a
  step. Prototype scoring must therefore report **symbols**, not bytes (`ceil` per frame), and
  the distribution of "bytes to the next boundary" is worth printing. [D]
- **The fixed floor is large.** Each extra frame costs about 166 ms before any payload byte.
  Short MC5 frames (ACK, HEY) are dominated by the floor: a 10 byte MC5 frame is 264 ms, a 6 byte
  one is about 250 ms. Shrinking an already small frame below about 12 bytes buys almost nothing.
  Fewer frames (aggregation, section 8) beats fewer bytes there. [D]
- **Doubling rule.** If the MC5 frame has `b5` bytes and the MC4 frame `b4`, the transition cost
  is `T(b5)` on top of `T(b4)`. A 30 byte MC5 frame adds 461 ms, about 9 percent more than a
  255 byte MC4 frame costs. Every MC5 saving is compared against "MC5 off", not against MC4. [D]

### 1.4 Implicit header, CRC, coding rate

| Lever                    | Effect                                                                       | Basis | Verdict                                                               |
| ------------------------ | ---------------------------------------------------------------------------- | ----- | --------------------------------------------------------------------- |
| Implicit header (`IH=1`) | removes 20 bit from the numerator: at most one block (49 ms) per frame       | D     | not usable: receiver must know length and CR in advance [S: R38, R32] |
| Payload CRC off          | removes 16 bit: at most one block (49 ms), sometimes 0                       | D     | do not: the CRC is what makes bit errors a non-issue (section 0)      |
| Coding rate 4/6 to 4/5   | 255 byte frame: 2,476 to 2,091 ms (minus 16 percent); 100 byte: 1,100 to 944 | D     | strongest "free" lever, see below                                     |
| Coding rate 4/6 to 4/8   | plus 31 percent airtime                                                      | D     | the wrong direction                                                   |
| LDRO                     | block shrinks from 4*SF to 4*(SF-2) bit: plus 22 percent at SF11             | D     | only if BW125                                                         |

**Per-frame coding rate is a candidate in its own right.** In explicit header mode the header
carries payload length, coding rate and the CRC flag, and is always sent at the strongest code
[S: R38, SX1280 datasheet text; the SX126x uses the same scheme per the Semtech SX126x driver header, but the SX126x datasheet itself was not read]. A receiver configured for any CR therefore decodes a frame sent at another CR.
An MC5 frame could be sent at 4/5 while MC4 stays at 4/6: minus 16 percent airtime on the MC5 half
of the transition for zero bytes saved, in exchange for weaker forward error correction.
This needs a bench check of the radios used (the SX127x and SX126x paths in this repo) and a
packet-error-rate measurement; it is **not** verified. [E]

## 2. Serialization formats (item 1)

### 2.1 Overhead per field

| Format                     | Per-field overhead                                                                                                                                                                                                                        | Fixed frame overhead                                                             | Schema needed on air                                     | Basis                                                                                    |
| -------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | -------------------------------------------------------------------------------- | -------------------------------------------------------- | ---------------------------------------------------------------------------------------- |
| Protocol Buffers           | tag = `(field_no << 3) \| wire_type` as varint: 1 byte for field numbers 1 to 15; plus value                                                                                                                                              | none; sub-message adds 1 byte length                                             | no (schema compiled)                                     | S: R13 (tag formula), D (1 byte rule)                                                    |
| (protobuf values)          | varint 1 to 10 byte, 7 bit per byte; `150` = 2 byte; negative `int32` = 10 byte; `sint` zigzag keeps small negatives small; `fixed32`/`sfixed32` = 4 byte; absent field = 0 byte                                                          |                                                                                  |                                                          | S: R13                                                                                   |
| CBOR (RFC 8949)            | initial byte = 3 bit major type + 5 bit argument; 0 to 23 in the initial byte; 24 to 255 +1 byte; text/array/map of up to 23 items = 1 byte header; map keys cost their own encoding (integer keys 1 byte)                                | none; indefinite length +2 byte                                                  | no (self-describing)                                     | S: R14                                                                                   |
| MessagePack                | positive fixint 0 to 127 = 1 byte; fixstr up to 31 byte = 1 byte header; fixarray/fixmap up to 15 = 1 byte header; float32 = 5 byte; `str8` = 2 byte header                                                                               | none                                                                             | no                                                       | S: R15                                                                                   |
| FlatBuffers                | field offsets in a vtable of 16 bit entries (shared between equal tables); natural alignment padding (4 byte fields on 4 byte boundaries)                                                                                                 | root offset 4 byte + table/vtable headers; worked blog example about 2x protobuf | no                                                       | S: R16 for structure and the 2x example (anecdotal), E: for "minimum about 8 to 12 byte" |
| ASN.1 PER unaligned (UPER) | no tags, no field names; optional-field presence = 1 bit each; constrained integer = `ceil(log2(range))` bit; enumerations and CHOICE indices = minimum width; booleans 1 bit; unconstrained length = 1 byte determinant for short values | none                                                                             | **yes**, schema on both ends, uninterpretable without it | S: R17 (bit-level properties), E: exact length determinant details (X.691 not read)      |
| Hand bit-packing           | 0 overhead by construction; every field width chosen by hand                                                                                                                                                                              | a version/type byte if wanted                                                    | schema = the spec                                        | D                                                                                        |
| Cayenne LPP                | 1 byte channel + 1 byte type per reading; temp 2 byte (0.1 C), GPS 3+3+3 byte (lat/lon 0.0001 deg, alt 0.01 m): GPS reading = 11 byte                                                                                                     | none                                                                             | type table fixed                                         | S: R22                                                                                   |

Reading of the table for MeshCom MC5:

- The self-describing formats (CBOR, MessagePack) pay for _structure_ (maps, strings) that a
  fixed protocol does not need. Used as arrays of small integers they come near protobuf, but
  they give nothing a hand layout does not already give. [E]
- Protobuf costs one byte of tag per present field, but gains cheap optional fields and forward
  compatibility (unknown tags are skipped). For a frame with 8 present fields that is 8 bytes of
  tags, more than a whole 5.5 byte block at SF11. [D]
- UPER and hand bit-packing differ only in tooling: UPER is the standardised version of "bit
  fields chosen by range", with presence bitmaps and extension markers for evolution. It is the
  reference design (3GPP RRC and ETSI V2X use it, per R17; not re-verified here).

### 2.2 The closest peer: Meshtastic protobuf, byte by byte

Wire layout [S: R1, R2]:

| Part                      |            Bytes | Notes                                                                                                                                                                        |
| ------------------------- | ---------------: | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Header (not protobuf)     |               16 | dest 4, sender 4, packet id 4, flags 1 (hop limit 3 bit, want-ack 1, via-MQTT 1, hop-start 3), channel hash 1, next-hop 1, relay-node 1                                      |
| Payload (protobuf `Data`) |        up to 239 | `portnum` field 1, `payload` bytes field 2, `want_response` 3, `dest` 4 (fixed32), `source` 5, `request_id` 6 (fixed32), `reply_id` 7, `emoji` 8, `bitfield` 9               |
| Text message overhead     |     about 4 to 6 | `portnum` tag+value 2 byte, `payload` tag+length 2 byte, optional `bitfield` 2 byte (derived from the schema in R2)                                                          |
| Total overhead of a text  |   about 20 to 22 | D                                                                                                                                                                            |
| `Position` message        | typical 25 to 35 | `latitude_i`, `longitude_i` are `sfixed32` = 5 byte each incl. tag, `time` fixed32 5 byte, altitude varint 2 to 3 byte, plus optional fields (sats, speed, precision bits) E |

Position uses `sfixed32` (1e-7 degree units) so each coordinate is 4 bytes regardless of value; a
`precision_bits` field is only a privacy truncation, it does not shrink the encoding [S: R2 for
the field list, D for the conclusion].

nanopb on MCUs: flash 2 to 10 kB (older docs say 5 to 20 kB), RAM about 300 byte plus message
structs, static allocation, options like `PB_BUFFER_ONLY` trim a few hundred bytes [S: R18]. The
Meshtastic firmware is itself nanopb-based on ESP32 and nRF52, so the cost class is proven on the
same MCU families [E, from general knowledge of the Meshtastic firmware].

### 2.3 Assessment

| Option                | Expected saving vs MC4 text/ASCII frame                       | CPU / RAM / flash (ESP32, nRF52)                    | Robustness                                                                   | Interop / versioning cost                                                                  | Maturity / licence                             | Basis |
| --------------------- | ------------------------------------------------------------- | --------------------------------------------------- | ---------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------ | ---------------------------------------------- | ----- |
| Protobuf + nanopb     | large vs ASCII (varints, no separators), but 1 byte tag/field | 2 to 20 kB flash, under 1 kB RAM [S: R18]           | tolerant of unknown fields; no cross-frame state                             | best: field numbers evolve, old readers skip                                               | very mature; BSD-3 (protobuf), zlib (nanopb) E | S/E   |
| CBOR (TinyCBOR/QCBOR) | about protobuf, plus map keys if used as map                  | 1 to 5 kB flash E                                   | self-describing, tolerant                                                    | easy                                                                                       | RFC 8949, MIT libs E                           | E     |
| MessagePack           | about CBOR                                                    | 1 to 5 kB flash E                                   | same                                                                         | easy                                                                                       | spec stable, MIT libs E                        | E     |
| FlatBuffers           | worse than protobuf for small messages (alignment, vtable)    | tiny reader, but buffer larger                      | zero-copy needs trusted bytes                                                | good                                                                                       | Apache-2.0 E                                   | S/E   |
| UPER (asn1c / hand)   | best generic: no tags, bit-exact ranges                       | generated code 5 to 20 kB E; hand code under 1 kB D | one bit flip desyncs the rest of that frame only (and the PHY CRC blocks it) | needs extension markers or a version nibble                                                | ITU-T X.691 standard; asn1c BSD-2 E            | S/E   |
| Hand bit-packing      | best possible: zero overhead                                  | under 1 kB flash D (bit reader/writer)              | same as UPER                                                                 | every layout change is a version bump; a fixed spec must be written down with test vectors | n/a, ours                                      | D     |

Survey note: R17b (arXiv 2201.02089) benchmarks JSON-compatible binary formats (CBOR,
MessagePack, BSON, UBJSON, ASN.1 PER and others) for size on real documents. The PDF exceeded the
fetch limit (10 MB) and was **not read**; its size tables are the first place to look for ratio
numbers on schema-less versus schema-based formats.

## 3. Address and callsign packing (item 2)

### 3.1 Schemes

| Scheme                      | Alphabet and length                                                  |     Bits | Notes                                                                                                                             | Basis                                                             |
| --------------------------- | -------------------------------------------------------------------- | -------: | --------------------------------------------------------------------------------------------------------------------------------- | ----------------------------------------------------------------- |
| M17 address                 | base-40 (space, A-Z, 0-9, `-`, `/`, `.`), up to 9 characters         |       48 | `40^9 - 1 = 262,143,999,999,999`; all-ones = broadcast; `#` prefix = extended hash address space                                  | S: R8 (summary via search; the GitHub spec page returned 404/503) |
| APRS438 "CCCCD"             | base-37 (space, 0-9, A-Z), 6 characters                              |       32 | `37^6 = 2.57e9 < 2^32`; one extra byte packs SSID (4 bit), path code (2 bit), data type (2 bit): 5 byte instead of about 12 ASCII | S: R10                                                            |
| FT8/FT4 standard call (c28) | structured: 37 x 36 x 10 x 27 x 27 x 27 = 262,177,560 standard calls |       28 | 6,257,896 spare codes for CQ, DE, QRZ; 4,194,304 (22 bit) codes reserved for hashed calls                                         | S: R9                                                             |
| FT8 hashed callsigns        | hash of the full call                                                | 10/12/22 | used for the second call in compound messages; receiver shows `<...>` if it has not seen the full call before                     | S: R9                                                             |
| AX.25 address               | 6 ASCII chars shifted left by one bit + SSID byte                    |       56 | no saving over ASCII except no separators                                                                                         | E (recollection, spec not fetched)                                |
| MeshCore node hash          | first 1 byte (default) to 3 bytes of the Ed25519 public key          |  8/16/24 | per hop in the path; 1-byte hashes collide quickly; hash size is a per-packet field                                               | S: R3, R5, R6                                                     |
| Meshtastic node id          | 32 bit from MAC/derived                                              |       32 | `from`/`to` are `fixed32`; `relay_node` and `next_hop` are the last 8 bit only                                                    | S: R1, R2                                                         |
| Reticulum destination hash  | SHA-256 truncated                                                    |      128 | 16 byte per address; 19 byte minimum header                                                                                       | S: R7                                                             |
| Disaster Radio              | 4 byte address from the last 4 bytes of the Wi-Fi MAC                |       32 | neighbour table keeps address plus link metrics                                                                                   | S: R34                                                            |

### 3.2 MeshCom sizing (D and E)

A callsign in the DL0ABC-12 style is up to 6 alphanumeric characters plus an SSID of 1 or 2 digits.

| Representation                              |              Bits | Bytes |   vs ASCII `DL0ABC-12` (9 byte) | Basis         |
| ------------------------------------------- | ----------------: | ----: | ------------------------------: | ------------- |
| ASCII with SSID                             |                72 |     9 |                               0 | D             |
| Base-37, 6 characters + 7 bit SSID 0..99    | 31.3 + 6.6 = 37.9 |     5 |                minus 44 percent | D from S: R10 |
| Base-40, 9 characters (M17), no SSID        |              47.9 |     6 | 7 bit SSID would make it 7 byte | D from S: R8  |
| 28 bit FT8-style standard call + 7 bit SSID |                35 |     5 |                minus 44 percent | D from S: R9  |
| 16 bit local hash (neighbour table)         |                16 |     2 |                minus 78 percent | D             |

Whole-call encodings are _lossless and stateless_; hashes are _lossy and stateful_. Rule of thumb
from FT8: use the exact encoding for the fields a receiver must always resolve (originator,
destination), hashes only for secondary fields where a miss is survivable [S: R9 for the practice].

Characters outside `[A-Z0-9]` or callsigns longer than 6 characters (club or special calls, `/P`,
`/M` portable suffixes) need an escape: either one flag bit plus a base-40 alternative or a
fallback ASCII form. Whether any such calls exist is a corpus question (section 11).

### 3.3 Hash collisions (D, birthday arithmetic)

Probability that at least one pair among `n` known stations collides, and that a _given_ station
collides with any of the other `n-1` (n = 50 / 200 / 1000):

| Hash bits | Any pair, n = 50 |      n = 200 | n = 1000 | One given vs others, n = 50 / 200 / 1000 |
| --------: | ---------------: | -----------: | -------: | ---------------------------------------: |
|         8 |           99.2 % |        100 % |    100 % |                 17.8 % / 54.3 % / 98.0 % |
|        12 |           25.9 % |       99.2 % |    100 % |                           (not computed) |
|        16 |            1.9 % |       26.2 % |  99.95 % |                 0.08 % / 0.30 % / 1.51 % |
|        24 |           0.01 % |       0.12 % |    2.9 % |     under 0.01 % / under 0.01 % / 0.01 % |
|        32 |     below 0.01 % | below 0.01 % |   0.01 % |                               negligible |

Reading: 8 bit hashes (MeshCore default per hop [S: R3]) are only usable where a wrong match is
cheap (path display, reverse-path hint). 16 bit is borderline for exact routing in a network of
hundreds of heard stations; 24 bit and above is safe. MeshCore itself moved to optional 2 and 3
byte hashes with firmware 1.14 because 1-byte paths collide, and keeps the 1 byte default for
compatibility [S: R3, R6].

### 3.4 Learned callsign tables

Pattern (FT8, MeshCore): the full identity is sent once (beacon/advert), receivers key a table
by the short hash, later frames carry only the hash [S: R9, R4]. For MeshCom the natural carrier
is the HEY neighbour beacon. Costs and risks:

| Aspect                | Statement                                                                                                                                                                                | Basis |
| --------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ----- |
| RAM                   | table of `N` entries x (hash 2 + callsign 5 + age 2) = 9 byte x N; N = 200 gives 1.8 kB                                                                                                  | D     |
| Cold start            | a node that has not heard the beacon cannot resolve the hash: shows `<...>` in FT8 [S: R9]; a design must show a placeholder and keep the MC4 copy as ground truth during the transition | S/E   |
| Stale / collision     | two stations with equal hash: entry flips; mitigate by wider hash (section 3.3) or by a salted hash with a per-epoch seed carried in the beacon                                          | E     |
| Gateway / server side | a server sees all beacons and can keep a full table; phones can resolve via the gateway                                                                                                  | E     |
| Gain                  | 5 byte exact call to 2 byte hash: 3 byte per call field, about 27 ms (3 x 9 ms)                                                                                                          | D     |

## 4. Path and routing headers (item 3)

### 4.1 What peers do

| Protocol / mechanism | Path representation                                                                                                                                      |        Bytes per hop | Basis         |
| -------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------- | -------------------: | ------------- |
| MeshCom 4 (today)    | comma-separated ASCII callsigns growing per hop (see `01-*.md`)                                                                                          |        about 7 to 10 | task brief, E |
| Meshtastic           | no path in packet; 3 bit hop limit + 3 bit hop start; `relay_node` = last relay's 8 bit id, `next_hop` 8 bit since 2.6                                   |     0 (header fixed) | S: R1         |
| MeshCore             | per-hop hash appended while flooding; path length byte = 6 bit count + 2 bit hash size; max 64 path bytes; direct routing carries a sender-supplied path | 1 (default), 2, or 3 | S: R3, R5     |
| Reticulum            | 1 byte hop count; second 16 byte address only when transported                                                                                           |              0 or 16 | S: R7         |
| LoRaWAN              | none (star)                                                                                                                                              |                    0 | S: R33        |
| Disaster Radio       | hop count / TTL in header, next hop address                                                                                                              |     0 (header fixed) | S: R34        |
| goTenna Aspen Grove  | published only at high level: "zero control packet", routing information in data packets, hop limit 6, 235 byte max payload                              |        not published | S: R35        |

### 4.2 Techniques

| Technique                     | Idea                                                                                                                                                  | Saving vs ASCII path                                           | Cost and risk                                                                                                                                                                                                            | Basis                                      |
| ----------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------- | -------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ | ------------------------------------------ |
| Hop counter only              | carry origin + hop count; no path                                                                                                                     | all path bytes (7 to 10 per hop)                               | loses per-hop diagnostics (the MC4 path shows who relayed); loop control falls back to message-id dedup                                                                                                                  | E                                          |
| Last-relay byte (Meshtastic)  | 1 byte id of the last transmitter                                                                                                                     | all but 1 byte                                                 | enough for "heard direct vs relayed" and for next-hop ack; no full path                                                                                                                                                  | S: R1                                      |
| Per-hop hash (MeshCore)       | append 1 to 3 byte hash while relaying                                                                                                                | 6 to 9 of 7 to 10 per hop at 1 byte; 5 to 8 at 2 byte          | hash collision (section 3.3); relay must rewrite frame (it already does: it appends today); max 64 bytes                                                                                                                 | S: R3, R5 / D                              |
| Learned path (direct routing) | flood first, then send along a known path                                                                                                             | later frames carry a short path or next-hop only               | needs state, timeouts; MeshCore does it, Meshtastic 2.6 does it for direct messages [S: R1, R5]                                                                                                                          | S                                          |
| Bloom filter in the packet    | each relay inserts its id into a fixed-size bit array; hop count in the packet                                                                        | constant size                                                  | **cannot list the path**: only membership tests; false-positive rate with `m` bits, `n` inserts, `k` hashes = `(1 - e^(-kn/m))^k`; `m=32, n=4, k=2` gives 4.9 percent; order is lost (a patent adds hop order encodings) | S: R21 for the technique, D for the number |
| SCHC-style static context     | both ends hold a rule table; a rule id replaces whole header fields; actions: not-sent, value-sent, mapping-sent, LSB, compute                        | headers of fixed shape shrink to a rule id + residue           | needs the same context on every node (firmware table); unmatched packets go out uncompressed under a reserved rule id                                                                                                    | S: R19                                     |
| IPHC-like (6LoWPAN) idea      | dispatch bits say which fields are elided because they derive from the link layer (link-local case: IPv6 header to 2 byte per R20's secondary source) | similar to SCHC; stateless variant needs only the link context | the "context" must be shared state; RFC itself notes link-local-only value is limited                                                                                                                                    | S: R20                                     |

Notes on Bloom filters: the sensor-network and IP-traceback literature uses them to _verify_ that
a packet crossed a node, with false positives [S: R21]; MeshCom's MC4 path is used for display and
diagnostics, which a Bloom filter cannot provide. Rejected as a path replacement; at best a
compact loop-suppression aid, which message-id dedup already provides. [E]

SCHC in numbers: RFC 8724 gives no quantified gain, only "a small Rule identifier is enough to
represent the full IPv6/UDP headers" [S: R19]. In LoRaWAN a SCHC-compressed message is one rule id
(a few bits) plus residue, riding on 13 bytes of LoRaWAN framing [S: R19/R33, D]. The idea
transfers well to MeshCom HEY beacons and ACKs (fixed shape, repeated), see section 11.

### 4.3 What it is worth on MeshCom (E, with D arithmetic)

Path of `h` hops at 8 to 10 ASCII bytes per hop versus 2 byte hashes: saves about `6h` to `8h`
bytes, i.e. about 54 to 72 ms per hop of path at 9 ms/byte. At 2 to 4 hops this alone is
comparable to the whole saving of any text compressor on a 30 byte message. The corpus statistic
that decides it is the hop-count distribution (02).

## 5. Position and telemetry (item 4)

### 5.1 Encodings

| Encoding                       | Size                                                                                                         | Resolution                                          | Notes                                                                                         | Basis               |
| ------------------------------ | ------------------------------------------------------------------------------------------------------------ | --------------------------------------------------- | --------------------------------------------------------------------------------------------- | ------------------- |
| APRS uncompressed (`ddmm.mmN`) | 8 + 9 = 17 ASCII bytes                                                                                       | 0.01 arcmin = 18.5 m                                | the MC4 style per the brief                                                                   | D                   |
| APRS compressed position       | 13 byte fixed: symbol table 1, lat 4, lon 4, symbol 1, course/speed or altitude 2, type 1, all base-91 ASCII | `380926*(90-lat)`, `190463*(180+lon)`: about 0.29 m | altitude as `1.002^cs` feet; course/speed `1.08^s - 1` knots; type byte holds fix/source bits | S: R11 / D (0.29 m) |
| APRS Mic-E                     | latitude in the 6 chars of the destination address, lon/speed/course in 8 info bytes                         | position ambiguity supported                        | uses AX.25 address field as payload; only meaningful with AX.25 framing                       | S: R12              |
| CayenneLPP GPS                 | 2 byte channel+type + 3 lat + 3 lon + 3 alt = 11 byte                                                        | lat/lon 0.0001 deg (11 m), alt 0.01 m               | 3 byte for 0.0001 deg wastes range (needs 21 bit)                                             | S: R22 / D          |
| Meshtastic `Position`          | `sfixed32` lat/lon: 4 byte each + tags                                                                       | 1e-7 deg (1.1 cm)                                   | plus time fixed32                                                                             | S: R2               |
| MeshCore advert                | int32 lat/lon x 1e6: 4 + 4 byte                                                                              | 1e-6 deg (0.11 m)                                   | with 32 byte public key, 4 byte timestamp, 64 byte signature                                  | S: R4               |

### 5.2 Quantization: bits vs resolution (D)

Latitude over 180 degrees, longitude over 360 degrees, equator metre equivalent 111.32 km/deg:

| Bits lat / lon | Lat step (m) | Lon step at equator (m) | Total bits | Whole bytes | Note                                                             |
| -------------- | -----------: | ----------------------: | ---------: | ----------: | ---------------------------------------------------------------- |
| 20 / 21        |         19.1 |                    19.1 |         41 |         5.1 | about equal to APRS ddmm.mm                                      |
| 22 / 23        |          4.8 |                     4.8 |         45 |         5.6 | pedestrian / vehicle map use                                     |
| 24 / 25        |         1.19 |                    1.19 |         49 |         6.1 | 1 m class; one byte-aligned 6 byte pair at 24 / 24 is 2.39 m lon |
| 26 / 27        |         0.30 |                    0.30 |         53 |         6.6 | = APRS compressed                                                |
| 32 / 32        |        0.005 |                    0.01 |         64 |           8 | Meshtastic/MeshCore class precision                              |

Longitude needs one more bit than latitude for equal resolution; at 50 degrees north the
longitude metre step shrinks by cos(50) = 0.64, so equal-resolution packing wastes about half a
bit there. All of this is D arithmetic; whether 4.8 m or 1.2 m is the right product choice is an
operator decision, not a literature fact.

### 5.3 Delta against the last beacon

Idea: the sender keeps its last transmitted position; a beacon carries signed offsets in
units of the chosen step plus a periodic full position (anchor) every `N` beacons or on request.
The receiver needs the previous anchor: **stateful**. Cost: the receiver that missed an anchor
cannot place the node until the next anchor; a lost frame between beacons breaks the chain unless
each delta is against the last _anchor_, not the last beacon. [E]

Rough sizing (E): a walking tracker at one beacon per minute moves up to 100 m: at 4.8 m steps
the offset needs 5 bit per axis (10 bit total) instead of 45 bit. A fixed station has a zero
delta: one flag bit "same as anchor". Savings of 4 bytes of the 5.6 byte position field for
mobile nodes and 5 bytes for fixed nodes; ~36 to 45 ms per beacon. Worth only if the corpus shows
many repeated beacons from the same nodes with small deltas (02).

### 5.4 Altitude, battery, sensors

| Field              | Options                                                                                                                          |        Bits | Basis |
| ------------------ | -------------------------------------------------------------------------------------------------------------------------------- | ----------: | ----- |
| Altitude           | APRS log scale `1.002^cs` ft in 2 byte [S: R11]; linear 10 m units, 12 bit = 0 to 40.9 km; 0 to 4,095 m with 1 m steps in 12 bit |    12 to 16 | S/D   |
| Battery            | percent 0 to 100 in 7 bit; or voltage 3.0 to 4.3 V in 20 mV steps in 6 bit                                                       |      6 to 7 | D     |
| Temperature        | -40 to +85 C in 0.5 C steps, 8 bit; Cayenne uses 2 byte at 0.1 C [S: R22]                                                        |     8 to 16 | S/D   |
| Humidity, pressure | 0 to 100 percent in 0.5 steps, 8 bit; 850 to 1,100 hPa in 0.1 steps, 12 bit                                                      |       8, 12 | D     |
| Presence flags     | one bit per optional field instead of tag bytes (UPER presence bitmap idea [S: R17])                                             | 1 per field | S/D   |

LoRaWAN payload codecs (Cayenne, TTN payload formatters) pay 2 bytes of channel/type per reading,
which is about 50 to 100 percent overhead on a 2 byte value; a fixed-layout frame with a
presence bitmap avoids that [D from S: R22].

## 6. Short text compression (item 5, the hard part)

Premise: texts of 20 to 150 bytes. Adaptive compressors (gzip, zstd without dictionary, LZ-family)
start with an empty model and expand or barely shrink such inputs [S: R23 Unishox2 README; R28
RocksDB]. Everything useful here is a _pre-trained, static_ model.

### 6.1 Survey of candidates

Claims are the ones published by the authors; none is measured on ham-radio chat in German.

| Technique                                                                         | Claim by source                                                                                                                                                                                                                                                                                                                           | Basis                                                                                                   | Licence          | MCU cost (ESP32 / nRF52)                                                                                                                                                                         |
| --------------------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------- | ---------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| smaz (antirez)                                                                    | "40 to 50 percent in the average case" on English; examples 50, 58, 34, 49, 39 percent; 10 percent on numbers; enlarges odd strings by 15 percent; Italian only 28 to 37 percent                                                                                                                                                          | S: R23a                                                                                                 | BSD-3            | static 254-entry codebook, KB-scale flash, no RAM state                                                                                                                                          |
| smaz2 (antirez)                                                                   | 256-word table (words of 4+ letters) + 128 bigram table (256 byte); "compression ratio" 44.44 and 54.72 percent on two English samples (the README does not say whether this is remaining size or saving; read as remaining size, i.e. 45 to 56 percent saved: unverified), Italian 66.95 percent; under 2 KB RAM; made for LoRa          | S: R23b                                                                                                 | MIT              | under 2 KB RAM, scans tables per position (slow but fine for short messages)                                                                                                                     |
| shoco                                                                             | entropy coder on character successor tables; average 33 percent on a word list (smaz 28 percent), max 50 percent; plain ASCII never expands; non-ASCII does; trainable on own corpus with a script; 2x faster than smaz                                                                                                                   | S: R23c                                                                                                 | MIT              | tiny, model compiled into a header; model must match on both ends                                                                                                                                |
| Unishox2                                                                          | hybrid entropy + dictionary + delta coder for UTF-8 short strings; Meshtastic forum test: 23 B to 15 B, 58 B to 40 B, 43 B to 30 B, "hello" 5 B to 4 B (SMAZ: 23 B to 30 B, 58 B to 43 B); not guaranteed to shrink                                                                                                                       | S: R23d, R24 (via search summary; the thread itself could not be fetched) / D (percent: 35, 31, 30, 20) | Apache-2.0       | C, a few kB, in Meshtastic as portnum `TEXT_MESSAGE_COMPRESSED_APP` (7) [S: R24b]                                                                                                                |
| Unishox3 (planned)                                                                | adds multi-level static dictionaries "greatly improving" ratios; no numbers                                                                                                                                                                                                                                                               | S: R23d                                                                                                 | Apache-2.0       | not released at time of reading                                                                                                                                                                  |
| static Huffman, shared table                                                      | SMS studies: 28.7 percent average with a static table (J2ME phones); 7-bit GSM alphabet is only 12.5 percent below 8 bit                                                                                                                                                                                                                  | S: R30; E for GSM 12.5                                                                                  | n/a              | trivial: table 100 to 300 byte, decoding with a small tree                                                                                                                                       |
| word-dictionary + Huffman code (JS8 JSC style)                                    | JS8Call codeword = chunks of 4 bit (7 terminal + 9 continuation values) + 1 separator bit on the last chunk: 7 words cost 5 bit, next 63 cost 9 bit, next 567 cost 13 bit, next 5,103 cost 17 bit; greedy longest-match; Latin-1 map                                                                                                      | S: R36 for the scheme, D for the bit costs; dictionary size not confirmed in the source I could read    | GPLv3 E          | dictionary in flash (size depends: 4,096 words x about 7 byte = 28 kB E)                                                                                                                         |
| zstd with trained dictionary                                                      | vendor claim: ratio "improves dramatically" on 1 KB records, gains "mostly effective in the first few KB"; training needs > 100 samples; guidance 100x dictionary size as training data                                                                                                                                                   | S: R28 (no numbers in text; charts are images)                                                          | BSD/GPL dual E   | zstd decoder 30+ kB flash and tens of kB RAM E; frame header overhead several bytes: poor fit for 30 byte messages                                                                               |
| brotli with built-in dictionary                                                   | 122,784 byte static dictionary (RFC 7932), words of 4 to 24 letters; RFC 9841 allows custom shared dictionaries "specially useful to compress short input"                                                                                                                                                                                | S: R29                                                                                                  | MIT E            | decoder plus 120 kB dictionary: too heavy for nRF52, borderline ESP32 E                                                                                                                          |
| arithmetic coding with fixed context model (order-1/2/3 character model, trained) | no published number for this exact use; theory: order-0 about 4.1 bit/char, order-2 about 3.0 to 3.5 bit/char on English [E, from standard text-compression results, not re-verified]; the shortest-message trick in `ts_sms`: use a padding scheme "compatible with arithmetic coding" so that no length field is needed                 | S: R26b for the padding trick; E for bit/char                                                           | n/a              | model table 10 to 60 kB E; encoder/decoder 1 to 2 kB; stateless per message                                                                                                                      |
| 5-bit / 6-bit alphabets                                                           | 6 bit/char: minus 25 percent; 5 bit/char with a shift code: about minus 37 percent for lower-case text (36 symbols need escapes); GSM 7-bit: minus 12.5 percent                                                                                                                                                                           | D                                                                                                       | n/a              | trivial                                                                                                                                                                                          |
| LLM-based (LLMZip, ts_zip, L3TC, ts_sms)                                          | LLMZip: 0.709 bit/char on 1 MB of text8, 0.84 bit/char on 100 KB with LLaMA-7B; ts_zip: 1.1 to 1.4 bit/byte on 150 KB to 1 GB texts with RWKV-169M int8; ts_sms (small messages): a 136 character sentence to about 16 bytes, brotli 72 bytes; L3TC: 48 percent bit saving vs gzip, "50x fewer parameters" than other learned compressors | S: R25, R26, R26b, R27                                                                                  | ts_*: not stated | **ts_zip needs at least 4 GB RAM and a GPU for 1 MB/s** [S: R26]; a 169M parameter model at 8 bit = about 169 MB of weights (D), versus 4 to 16 MB flash on these boards: infeasible on the node |

Anything above that is derived from an author claim keeps that claim's limits: smaz and smaz2 are
tuned for English; Italian already loses 10 to 20 points, German will land between. [S: R23a, R23b; E for German]

### 6.2 What the numbers say

| Observation                                                                                                                                                                                                                     | Basis                         |
| ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ----------------------------- |
| Tiny messages (under 10 bytes) barely benefit: "hello" 5 B to 4 B with Unishox2, and smaz expanded a 23 byte GPS string 23 B to 30 B                                                                                            | S: R24                        |
| Realistic general-purpose gain on 40 to 60 byte English: 30 to 45 percent (Unishox2 forum test); this is about 12 to 27 bytes, 108 to 243 ms                                                                                    | S: R24 / D                    |
| Pre-trained static models beat adaptive ones by a wide margin on short inputs: ts_sms 136 chars to 16 bytes (88 percent) vs brotli 72 bytes (47 percent)                                                                        | S: R26b / D                   |
| The gap between 30 to 45 percent (generic) and 88 percent (LLM prior) is the headroom a domain-trained model could close partly. A trained order-2 model plus a ham/German word list sits in between; the corpus must say where | E                             |
| Umlauts and emoji: UTF-8 costs 2 bytes for `ä ö ü ß` and 3 to 4 for emoji; a custom code page (5/6 bit alphabet plus an escape for umlauts) avoids this; Unishox2 and the JSC map are Latin-1/UTF-8 aware                       | S: R23d (Unicode support) / E |
| Numbers, coordinates, callsigns inside text compress badly (smaz: 10 percent on numbers)                                                                                                                                        | S: R23a                       |

### 6.3 Static dictionaries and code tables for ham text

Candidate content (E, no corpus used): `73`, `QTH`, `QRZ`, `QRV`, `CQ`, `Hallo`, `Danke`, `Gruss`,
`WX`, `Wetter`, `Test`, `ok`, `bitte`, common German function words (`und`, `der`, `die`, `das`,
`ist`, `nicht`), month/day names, and frequent group names. Mechanism options:

| Mechanism                        | Details                                                                                                                                                                   | Cost                                     |
| -------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ---------------------------------------- |
| Single-byte word codes           | like smaz2: 128 to 256 words each as 1 byte, rest passes through                                                                                                          | 1 to 2 kB flash [S: R23b for the scheme] |
| Variable-length word ranks       | JSC-style 5/9/13/17 bit codes by frequency rank [S: R36 for the structure, D for costs]                                                                                   | 20 to 100 kB flash for 4k to 16k words E |
| Trained character model + escape | arithmetic coder, order-2, word list only for rare long words                                                                                                             | 20 to 60 kB E                            |
| Versioned model id               | 4 bit in the frame selects model/dictionary version; unknown id: message shown as "not decodable on this firmware"; MC4 copy still carries the text during the transition | 0.5 byte                                 |

### 6.4 Where the decoder has to run

| Place                               | Needs text decoder?                                                                        |
| ----------------------------------- | ------------------------------------------------------------------------------------------ |
| Relay node                          | no (forward bytes) [E]                                                                     |
| Node with display / serial / T-Deck | yes, light                                                                                 |
| Node without display, BLE to phone  | optional: could pass the compressed bytes to the app, which decodes with a heavy model [E] |
| Gateway / server                    | any model, including an LLM prior [E]                                                      |

This is the only route to a heavy model (LLM prior): decoding in the phone app or server, with
display nodes showing a placeholder or the MC4 text. Encoding still has to happen at the sender,
so the sender (a node typing on a T-Deck, or the phone app) must run the model: the phone app can.
Whether the app sends the message to the node already encoded is an app/BLE design question
outside this research. [E]

### 6.5 Robustness of compressed text

| Property                       | Huffman / dictionary / arithmetic                                                                                                                                                     |
| ------------------------------ | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Cross-frame state              | none if the model is static (all candidates above); adaptive coders (zstd without dictionary, LZW) restart per frame anyway                                                           |
| Bit error inside a frame       | garbage from the error to the end of the frame (no resync); prevented in practice by the PHY CRC (section 0) [E]                                                                      |
| Length termination             | arithmetic: end-of-message symbol or `ts_sms` style padding trick [S: R26b]; Huffman: byte length from the LoRa header plus pad bits ambiguity (at most 7 bit): reserve an end symbol |
| Decoder desync across versions | model id in frame; a wrong model decodes to nonsense, so a 1 byte check or the id must reject it                                                                                      |
| Worst case expansion           | must be bounded: keep a "stored" mode flag (1 bit) like shoco's ASCII guarantee [S: R23c] and Unishox2 warns it is not guaranteed [S: R23d]                                           |

## 7. Peer LoRa mesh wire formats (item 6)

| Protocol            | Header / framing (bytes)                                                                                                                 | Addressing                                | Minimum useful frame (D unless S)                                                          | Payload cap          | Source                |
| ------------------- | ---------------------------------------------------------------------------------------------------------------------------------------- | ----------------------------------------- | ------------------------------------------------------------------------------------------ | -------------------- | --------------------- |
| Meshtastic          | 16 fixed (dest 4, src 4, id 4, flags 1, channel hash 1, next hop 1, relay 1) + protobuf `Data`                                           | 32 bit node ids                           | about 20 to 22 byte overhead for a text; 0 byte text = 18 byte                             | 239 [S]              | R1, R2                |
| MeshCore            | 1 header byte (2 route + 4 payload type + 2 version bits) + optional 4 transport codes + 1 path-length byte + path (1 to 3 byte per hop) | 1 byte dest/src hash; 1 byte channel hash | TXT_MSG: 1 + 1 + path + (1 dest + 1 src + 2 MAC) + 4 timestamp + 1 type = 11 + path + text | 184 payload, 64 path | R3, R4                |
| MeshCore ACK        | 4 byte checksum payload                                                                                                                  | n/a                                       | 1 + 1 + path + 4 = 6 + path                                                                |                      | R4                    |
| MeshCore advert     | 32 byte public key + 4 timestamp + 64 signature + flags 1 + lat 4 + lon 4 + name                                                         | public key                                | at least 105 byte + name                                                                   |                      | R4                    |
| Reticulum           | 2 byte header + 16 (or 32) byte destination + 1 context = 19 (35)                                                                        | 128 bit hashes                            | link keepalive 20 byte; path request 51; announce 167; link request 83                     | 465 data (500 MTU)   | R7                    |
| LoRa APRS           | TNC2 text; 3 byte marker (`<`, 0xFF, 0x01) before the text is my recollection and not confirmed in R10/R11 sources                       | callsign text                             | text frames: tens of bytes                                                                 | 255                  | R10, E                |
| Disaster Radio      | total length, 4 byte sender, 4 byte receiver, sequence counter, 4 byte source, hop count, next hop 4 byte (offsets not read)             | 4 byte MAC-derived                        | about 20 byte header E                                                                     | 239 datagram         | R34                   |
| LoRaWAN             | MHDR 1 + DevAddr 4 + FCtrl 1 + FCnt 2 + FPort 1 + MIC 4                                                                                  | 32 bit DevAddr                            | 13 byte (derived from the field sizes)                                                     | per data rate        | R33, D                |
| goTenna Aspen Grove | not published at byte level; 235 byte max payload, 6 hop limit                                                                           | n/a                                       | n/a                                                                                        | 235                  | R35                   |
| Jebel (hobby)       | 5 byte header, 1 byte addresses                                                                                                          | 1 byte                                    | 5 byte                                                                                     |                      | R34b (search snippet) |
| FT8 (not LoRa)      | 77 bit message payload + 14 bit CRC, LDPC (174,91)                                                                                       | 28 bit call                               | 77 bit information total                                                                   | 77 bit               | R9                    |

Take-aways (E):

- The leanest published headers are MeshCore's (about 3 bytes + 1 to 3 per hop) and Reticulum's
  minimum of 19 bytes is the richest for its cryptographic addressing. Meshtastic's 16 bytes are the
  price of 32 bit end-to-end addressing and no path.
- Nobody publishes callsign-aware compact addressing for ham use; M17 (48 bit) and APRS438
  (32 bit) are the radio-amateur precedents [S: R8, R10].
- Meshtastic has a compressed-text port number, so "compress only the text field, keep the header
  uncompressed" is the established precedent [S: R24, R24b].

## 8. Reliability versus size (item 7, continued)

### 8.1 CRC and FEC

| Layer                    | Mechanism                                                                                        |              Bytes | Comment                                                                                | Basis      |
| ------------------------ | ------------------------------------------------------------------------------------------------ | -----------------: | -------------------------------------------------------------------------------------- | ---------- |
| LoRa PHY header          | explicit header: length, CR, CRC flag, always at the strongest code, with its own checksum       |     0 (in symbols) | implicit header removes it (section 1.4)                                               | S: R38 / D |
| LoRa PHY payload CRC     | 16 bit, optional; on in this firmware                                                            |                  2 | repo observation                                                                       | R          |
| LoRa FEC (CR 4/5 to 4/8) | Hamming-type code on 4-bit nibbles; 4/5 detects, 4/6 detects more, 4/7 and 4/8 can correct a bit |                n/a | CR choice dominates every byte-saving trick (section 1.4)                              | S/D: R32   |
| Application FCS (MC4)    | 4 hex chars `FCS:` + label in the trailer (per brief)                                            | about 9 text bytes | redundant with PHY CRC for line errors; keep a 1 byte check only if relays can corrupt | E          |

If the PHY CRC is trusted, the MC5 frame needs no FCS at all. A 1 byte (or zero) end-to-end check
remains optional for relay RAM faults. [E]

### 8.2 ACK compaction

| Technique                                | Mechanism                                                                                                                    | Bytes on air                                | Basis                                            |
| ---------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------- | ------------------------------------------------ |
| Short ack id (MeshCore)                  | 4 byte CRC of timestamp + text + sender key                                                                                  | 6 + path total                              | S: R4                                            |
| Echo of a 32 bit message id (Meshtastic) | `request_id` is a `fixed32`; ack travels as a normal packet with 16 byte header                                              | about 25 to 30 [E]                          | S: R2 / E                                        |
| Shorter id with local scope              | id unique per (originator, destination) pair: 12 to 16 bit instead of 32                                                     | 1.5 to 2 byte id                            | E                                                |
| Aggregated / bitmap ack                  | one frame acknowledges several ids: `highest id + 8 bit bitmap`; SCHC's ACK-on-error and ACK-always modes use window bitmaps | 3 byte id + 1 byte map for 8 messages       | S: R19 (bitmap fragmentation modes) / E          |
| Piggyback in the next beacon or message  | ack ids ride in an outgoing HEY or text instead of an own frame                                                              | 0 extra frame, so it saves the 166 ms floor | E                                                |
| Implicit ack (hearing the relay)         | sender treats the relay's rebroadcast as ack; Meshtastic's managed flood and next-hop logic use the same observation         | 0 bytes                                     | S: R1 (next-hop learning from relay delivery); E |

At 166 ms floor per frame, the bytes of one ACK (about 8 to 16 byte) cost 80 to 140 ms _on top of_
the floor. A single aggregated ack for four messages saves three floors (about 500 ms) and a
CAD/CSMA cycle each. That is more than any byte trimming of the ack itself. [D from section 1]

## 9. Versioning and coexistence (item 8)

### 9.1 What other protocols do

| Protocol / standard | Mechanism                                                                                                                                                                                                                                                                                                | Safe-ignore property                           | Basis                                                 |
| ------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ---------------------------------------------- | ----------------------------------------------------- |
| MeshCore            | 2 version bits in the 1 byte header; payload version 0 = 1-byte hashes + 2 byte MAC, 1 to 3 reserved; path-length byte hash-size code 3 "MUST reject"; firmware 1.12 and older only know 1-byte hashes and **drop** packets with path over 64 bytes; 1.14 added multi-byte hashes, "backward compatible" | old firmware drops what it does not understand | S: R3, R5, R6                                         |
| Reticulum           | flag bits in the 2 byte header (header type, propagation, destination type, packet type, IFAC flag)                                                                                                                                                                                                      | by flag combination                            | S: R7                                                 |
| 6LoWPAN             | dispatch byte: reserved "NALP" pattern (first two bits 00) marks "not a LoWPAN frame", defined as escape for non-6LoWPAN payloads; RFC 8025 adds page switching; RFC 8066 an ESC dispatch that old implementations may not process                                                                       | pattern chosen so legacy parsers drop it       | S: R40 (RFC 8066 snippet), E for the "00" rule detail |
| Protobuf            | unknown fields are skipped by design                                                                                                                                                                                                                                                                     | forward compatible within a message            | S: R13 (field tags and wire types)                    |
| LoRa PHY            | sync word: SX126x 16 bit (0x3444 public, 0x1424 private), SX127x 8 bit; receiver only decodes packets whose sync word matches; but forum reports show unwanted reception and 500 kHz incompatibilities                                                                                                   | separation at the radio, weak guarantee        | S: R37                                                |
| FT8 / WSJT          | message type field (`i3`) selects layout inside the 77 bit payload                                                                                                                                                                                                                                       | by type number                                 | S: R9                                                 |

### 9.2 The MC4 side (repo observation, not an audit)

| Fact                                                                                                                                      | Location                               | Basis |
| ----------------------------------------------------------------------------------------------------------------------------------------- | -------------------------------------- | ----- |
| the printable-dump helper only decodes frames whose first byte is `0x21`, `0x3A`, `0x40` or `0x41` and logs "no decode" for anything else | `src/loop_functions.cpp:4016`          | R     |
| the RX path calls `decodeAPRS` and, if it returns 0, only logs `[LORA-ERROR]` and does not relay or display                               | `src/lora_functions.cpp:1069`, `:1503` | R     |
| sync word `0x2B` for MeshCom, `0x12` for LoRa APRS                                                                                        | `src/configuration_global.h:656-657`   | R     |

Not audited: everything between receive and the `decodeAPRS` branch (ring/dedup bookkeeping,
the topology feed, statistics) and gateway forwarding of unknown frames. An unknown frame must be
tested to be inert on **every** MC4 build in the field before MC5 goes on air; this is a
firmware audit item for wave 2, not something the literature can settle.

### 9.3 Design options

| Option                                                                                                          | How MC4 receivers behave                                                                                                                                                                             | Cost / risk                                                                                                                                                                        | Basis                          |
| --------------------------------------------------------------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------ |
| A. MC5 frame starts with a byte outside `{0x21,0x3A,0x40,0x41}`, preferably non-printable and with version bits | `decodeAPRS` rejects, frame ignored (to be audited)                                                                                                                                                  | 0 extra bytes; consumes part of the first byte; need a version/type layout inside it (3 bit version, 3 bit type, 2 spare, like MeshCore's header)                                  | R / S: R3 / E                  |
| B. Different sync word for MC5                                                                                  | radio-level rejection, MC4 receivers never see the frame                                                                                                                                             | breaks "one radio, both formats": an MC5-aware node needs to listen on two sync words, which a single SX126x/SX127x cannot do at once (it needs time-slicing or a second receiver) | S: R37 for sync word facts / E |
| C. Different coding rate or header mode for MC5                                                                 | MC4 radios in explicit mode can decode any CR (section 1.4) but would still hand the bytes to firmware; implicit header would hide it from MC4 receivers but also from MC5 receivers set to explicit | not a separation mechanism, a bandwidth lever                                                                                                                                      | S: R38 / E                     |
| D. Append an MC5 section to the MC4 frame (one frame)                                                           | MC4 would see trailing bytes after the `FCS`/`LH` trailer; depends on the MC4 parser; MC4 relays rewrite the path text so offsets and any covering check move                                        | saves the 166 ms floor and one channel-access cycle per message, but couples the formats: high risk, **not validated**, noted for completeness only                                | E                              |
| E. Capability flag in MC4 HEY and MC5 only to MC5 neighbours                                                    | MC5 frames go only where a neighbour announced support; MC4 nodes see unchanged traffic                                                                                                              | extra bytes in MC4 HEY; neighbours learn over time; MC5 reach is then a subset                                                                                                     | E                              |

Option A is the standard pattern in the table of peers (MeshCore, Reticulum, 6LoWPAN NALP): the
first byte or bits carry version and type, legacy parsers drop what they do not recognise. Option
E (capability signalling) pairs well: it avoids sending MC5 where no one listens, which cuts
the transition airtime cost. The doubling cost of section 1 would then apply only to the links that
have an MC5-capable neighbour. [E]

## 10. Per-technique summary matrix

All "expected saving" cells are against the MC4 frame as described in the brief; `S` figures are
claims from the cited sources on _their_ data; `E` figures are hypotheses for the prototype run.

| #   | Technique                                                        | Saving (basis)                                                                    | CPU / RAM / flash cost                      | Robustness / state                                                                                          | Interop / versioning                        | Maturity / licence                               |
| --- | ---------------------------------------------------------------- | --------------------------------------------------------------------------------- | ------------------------------------------- | ----------------------------------------------------------------------------------------------------------- | ------------------------------------------- | ------------------------------------------------ |
| 1   | Hand bit-packed or UPER-style binary frame                       | removes ASCII separators, labels, trailer text; E 40 to 60 % of header + metadata | under 1 kB flash                            | stateless, PHY CRC protects                                                                                 | needs first byte version/type, test vectors | n/a, ours                                        |
| 2   | Base-37 callsigns (32 bit + 7 bit SSID)                          | 9 byte ASCII to 5 byte: minus 44 % (D)                                            | trivial                                     | stateless, lossless                                                                                         | escape for odd calls                        | precedent APRS438, M17, FT8 [S]                  |
| 3   | Path as hop count + 1 to 2 byte hashes                           | 6 to 8 byte per hop (D)                                                           | table 9 byte x N                            | stateful (hash table), collisions section 3.3                                                               | MeshCore does the same [S: R3]              | precedent MeshCore                               |
| 4   | Quantized lat/lon (22/23 or 24/25 bit) + altitude/battery fields | 17 ASCII byte to 5.6 to 6.1 byte (D)                                              | trivial                                     | stateless                                                                                                   | resolution is a product decision            | precedent APRS compressed, Cayenne, MeshCore     |
| 5   | Delta position against an anchor                                 | 4 to 5 byte on top of 4 (E)                                                       | small state                                 | stateful; loses chain on missed anchor                                                                      | needs periodic full position                | no precedent measured                            |
| 6   | Pre-trained text model (word ranks + char order-2 + escape)      | E 40 to 55 % on 20 to 150 byte text; generic tools S 30 to 45 %                   | 20 to 100 kB flash; encode/decode 1 to 2 kB | stateless, versioned model id                                                                               | model id in frame, stored mode              | JS8 JSC, shoco, smaz2 are the closest precedents |
| 7   | Unishox2 as is                                                   | S 20 to 45 % on English forum samples                                             | a few kB flash                              | stateless                                                                                                   | none beyond a flag                          | Apache-2.0, in Meshtastic                        |
| 8   | smaz2 / shoco with a German model                                | S 33 to 55 % English; German unknown                                              | under 2 kB RAM / compile-time table         | stateless                                                                                                   | model must match on both ends               | MIT                                              |
| 9   | zstd or brotli with dictionary                                   | not usable at 30 byte messages: frame header and decoder size                     | 30+ kB flash and RAM                        | stateless                                                                                                   | dictionary versioning                       | mature                                           |
| 10  | LLM priors (ts_sms / LLMZip / L3TC)                              | S up to 88 % on a 136 char sentence; 0.7 to 1.4 bit/char on long text             | not on node (169 MB weights, 4 GB RAM)      | deterministic only with identical model and numerics [S: R26 says results are reproducible across hardware] | model distribution by app/server only       | research, ts_* licence unstated                  |
| 11  | SCHC-style static-context rule for fixed-shape frames (HEY, ACK) | S: "a small rule id replaces whole headers"; E: HEY/ACK to 2 to 6 byte            | rule table in flash                         | stateless once rules are static                                                                             | rule-set version in the frame               | RFC 8724 / 9011                                  |
| 12  | Aggregated / piggy-backed ACKs                                   | saves the 166 ms floor per saved frame (D)                                        | small state                                 | stateful (pending ids)                                                                                      | none                                        | peer precedent: SCHC bitmaps, MeshCore ACK [S]   |
| 13  | CR 4/5 for MC5 frames                                            | minus 16 % airtime at the same bytes (D)                                          | none                                        | weaker FEC; header always at 4/8                                                                            | needs bench confirmation                    | not verified                                     |
| 14  | Protobuf + nanopb                                                | 1 byte tag per field: worse than 1; large improvement on ASCII                    | 2 to 20 kB flash [S]                        | tolerant to unknown fields                                                                                  | best forward evolution                      | mature, BSD-3 / zlib E                           |
| 15  | CBOR / MessagePack                                               | about protobuf                                                                    | 1 to 5 kB E                                 | self-describing                                                                                             | easy                                        | mature                                           |
| 16  | FlatBuffers                                                      | worse than protobuf on tiny messages (alignment) [S: R16]                         | small reader                                | needs trusted bytes                                                                                         |                                             | mature                                           |
| 17  | Bloom filter path                                                | constant size, cannot list hops                                                   | trivial                                     | false positives (4.9 % at m=32, n=4, k=2, D)                                                                |                                             | not useful here                                  |
| 18  | Implicit header                                                  | at most 49 ms (D)                                                                 | none                                        |                                                                                                             | breaks variable length                      | not usable                                       |

## 11. Ranked shortlist for prototyping (wave 2) and what to measure

The ranking is by expected airtime saving per implementation effort and risk on a typical
mixed MeshCom corpus. It **depends on the message-type mix** that `02-*.md` will report: if
positions and HEY beacons dominate the frame count, ranks 1 to 4 outweigh text; if TXT dominates
airtime, rank 3 rises. Rank is E; every "claimed saving" is the source claim or my arithmetic
labelled above.

| Rank | Candidate                                                                                                                                                                                            | Claimed saving                                                                                  | What to measure on the corpus                                                                                                                                                                                                                                                                              | Kill criterion                                                                               |
| ---- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | -------------------------------------------------------------------------------------------- |
| 1    | Binary bit-packed MC5 frame (UPER-style ranges, presence bits, 1 byte version/type) replacing ASCII headers, labels and trailer, with base-37 callsigns and a hop counter or 1 to 2 byte hash path   | D: callsign minus 44 %; path 6 to 8 byte per hop; E: 40 to 60 % overall on POS/HEY/ACK          | per message type: bytes of MC4 vs bytes of the same fields in packed form; symbols (ceil) not bytes; distribution of hop count and path length; callsign charset and length (any outside `[A-Z0-9]` or over 6 chars, share needing the escape); SSID range; msg-id entropy                                 | less than one block (5.5 byte) average saving on a type: skip it for that type               |
| 2    | Position field: quantized lat/lon 22/23 vs 24/25 bit, altitude 12 bit, battery 6 bit, optional-field bitmap                                                                                          | D: 17 ASCII byte to 5.6 to 6.1 byte; E: further 4 byte via anchor delta                         | share of POS frames; alt/battery/sensor presence; for the delta variant, per-node inter-beacon displacement histogram (how many within 5 m and 25 m of the last beacon); repeats from fixed nodes                                                                                                          | fewer than about 30 % of beacons repeating within 25 m: drop the delta                       |
| 3    | Pre-trained short-text model: word-rank dictionary (JSC style) + order-2 character model + escape, with a stored mode, vs Unishox2, smaz2, shoco, trained shoco, zstd/brotli dictionary as baselines | S: Unishox2 20 to 45 %, smaz 40 to 50 %, shoco 33 % on English; E: 40 to 55 % on in-domain text | bits per message by length bucket (10, 20, 40, 80, 150 byte); share of messages that expand; share of non-ASCII (umlauts, emoji) and numbers; language mix; share of repeated phrases; model size vs gain curve (dictionary 256, 1k, 4k, 16k words); train/test split by day or by sender to avoid leakage | under 25 % average saving on TXT above 20 byte, or any tail of expansions: keep UTF-8 stored |
| 4    | Fixed-shape frames (HEY, ACK) as a SCHC-like rule id + residue, aggregated acks, piggy-backed ids                                                                                                    | S: whole header replaced by a rule id; D: each avoided frame saves about 166 ms floor           | share of frames and airtime taken by HEY and ACK; distinct field value combinations (how few rules cover 95 % of HEY); ACK latency tolerance; ack batching opportunities (acks per originator per minute)                                                                                                  | HEY/ACK under about 10 % of airtime: low priority                                            |
| 5    | Per-frame coding rate 4/5 for MC5 frames, and capability signalling so MC5 is sent only where an MC5 neighbour exists                                                                                | D: minus 16 % airtime; E: signalling removes the doubling on pure-MC4 links                     | bench-only: packet error rate at CR 4/5 vs 4/6 over the real links; per-link share of MC5-capable neighbours from HEY analysis; both need new data, not corpus statistics                                                                                                                                  | any PER worsening of more than a few points on marginal links                                |

Not shortlisted, with reasons: LLM compression (not decodable on a node; only a possible
app/server-side extra, section 6.4); FlatBuffers (alignment waste); zstd/brotli (frame header and
decoder size on 30 byte inputs); Bloom filter paths (cannot list hops); implicit header and
payload CRC removal (at most one 49 ms step, section 1.4); protobuf/CBOR as the _final_ format
(one byte tag per field costs more than a bit-packed layout; useful only if forward evolution
without a version bump matters more than the bytes, a decision for `00-*.md`).

Scoring conventions for the prototype (so results are comparable):

1. Report **symbols and ms** from the Semtech formula (section 1.1), not bytes, per frame and
   summed per corpus; report also bytes.
2. Report cost **over MC4-only**, i.e. the MC5 frame's own airtime, since MC4 stays on air.
3. Always give the baseline "MC5 = MC4 bytes" and "MC5 = zero-saving header only" to anchor.
4. Decode round trip on every corpus message is mandatory; count undecodable messages.
5. Give flash and RAM of the encoder/decoder for ESP32 and nRF52 builds only after the size result
   is promising (one `pio` process at a time; no hardware needed for size).
6. Do not use real message texts in committed outputs; aggregate numbers only (campaign rule).

## 12. References

Access note: **S** = fetched and read; **Sx** = search-result summary only (page not read in full);
**Fx** = not accessible (see section 13).

| Id   | Source (title, URL)                                                                                                                                                                                                                                                                                                                            | Access                                | Used for                                                               |
| ---- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------- | ---------------------------------------------------------------------- |
| R1   | Meshtastic, Mesh Broadcast Algorithm. https://meshtastic.org/docs/overview/mesh-algo/                                                                                                                                                                                                                                                          | S                                     | 16 byte header, flags, next-hop                                        |
| R2   | Meshtastic protobufs, `mesh.proto`. https://github.com/meshtastic/protobufs (raw: https://raw.githubusercontent.com/meshtastic/protobufs/master/meshtastic/mesh.proto)                                                                                                                                                                         | S                                     | `MeshPacket`, `Data`, `Position` field lists                           |
| R3   | MeshCore, Packet Format. https://docs.meshcore.io/packet_format/ (source: https://github.com/meshcore-dev/MeshCore/blob/main/docs/packet_format.md)                                                                                                                                                                                            | S                                     | header byte, path length, limits                                       |
| R4   | MeshCore, Payloads. https://github.com/meshcore-dev/MeshCore/blob/main/docs/payloads.md                                                                                                                                                                                                                                                        | S                                     | TXT_MSG, GRP_TXT, ACK, ADVERT layouts                                  |
| R5   | MeshCore Protocol Specification (community), path chapter. https://swaits.github.io/meshcore-spec/latest/03-path.html                                                                                                                                                                                                                          | S                                     | path encoding, per-hop append                                          |
| R6   | MeshCore blog, Path Diagnostics Improvements, 2026-03-06. https://blog.meshcore.io/2026/03/06/path-diagnostics-improvements                                                                                                                                                                                                                    | Sx                                    | multi-byte hashes, v1.14 compatibility                                 |
| R7   | Reticulum Manual, Understanding Reticulum. https://reticulum.network/manual/understanding.html                                                                                                                                                                                                                                                 | S                                     | packet layout, sizes of announce, link frames                          |
| R8   | M17 Protocol Specification, Address Encoding. https://m17-protocol-specification.readthedocs.io/en/latest/address_encoding.html ; spec PDF https://m17project.org/wp-content/uploads/2025/11/M17_spec.pdf                                                                                                                                      | Sx                                    | base-40, 48 bit                                                        |
| R9   | Franke, Somerville, Taylor, "The FT4 and FT8 Communication Protocols", QEX, July/August 2020. https://wsjt.sourceforge.io/FT4_FT8_QEX.pdf                                                                                                                                                                                                      | S (PDF text extracted locally)        | 77 bit payload, c28, hashes, CRC14, LDPC(174,91)                       |
| R10  | APRS 438, Callsign, SSID, Path and Data Type Compression (CCCCD). https://aprs438.readthedocs.io/en/latest/ccccd.html                                                                                                                                                                                                                          | S                                     | base-37 6 characters in 4 byte                                         |
| R11  | APRS Protocol Reference APRS101, chapter 9 compressed position (mirror of the spec text). https://aprs-protocol-specification.pages.dev/doctly/14-compressed-position ; original http://www.aprs.org/doc/APRS101.PDF (403) ; TAPR copy https://web.tapr.org/software_library/aprs/aprsspec/spec/aprs101g/APRS101g.pdf                          | S (mirror) / Fx (original)            | 13 byte format, base-91 formulas                                       |
| R12  | TAPR, APRS Mic Encoder Message Formats. https://web.tapr.org/product_docs/Mic-E/mic-edev/software/mic-e-proto.html                                                                                                                                                                                                                             | Sx                                    | Mic-E layout                                                           |
| R13  | Protocol Buffers, Encoding. https://protobuf.dev/programming-guides/encoding/                                                                                                                                                                                                                                                                  | S                                     | varint, zigzag, tags, fixed32                                          |
| R14  | RFC 8949, CBOR. https://www.rfc-editor.org/rfc/rfc8949.html                                                                                                                                                                                                                                                                                    | S (first 100k chars)                  | initial byte, small ints, deterministic encoding                       |
| R15  | MessagePack specification. https://github.com/msgpack/msgpack/blob/master/spec.md                                                                                                                                                                                                                                                              | S                                     | fixint, fixstr, fixarray                                               |
| R16  | FlatBuffers internals: https://github.com/dvidelabs/flatcc/blob/master/doc/binary-format.md ; blog survey https://cloudstreet-dev.github.io/Binary-Serialization-Survey/ch12-flatbuffers.html                                                                                                                                                  | Sx                                    | vtable, padding, 2x example                                            |
| R17  | ASN.1 PER/UPER: ITU-T X.691 (not read); survey chapter https://cloudstreet-dev.github.io/Binary-Serialization-Survey/ch20-asn1.html                                                                                                                                                                                                            | Sx                                    | bit-level properties                                                   |
| R17b | Viotti, Kinderkhedia, "A Survey of JSON-compatible Binary Serialization Specifications", arXiv:2201.02089, https://arxiv.org/abs/2201.02089                                                                                                                                                                                                    | Fx (too large to fetch)               | pointer to size benchmarks                                             |
| R18  | nanopb documentation. https://jpa.kapsi.fi/nanopb/docs/ ; older copies https://bazel.googlesource.com/bazel/+/66693e77d0df7ab3ea1f4e8a3b7b66fabbc2af77/third_party/nanopb/docs/index.rst, https://codex.ac6.fr/Zephyr/xref/nanopb-3.4.0/docs/index.md                                                                                          | Sx                                    | 2 to 10 kB / 5 to 20 kB flash, RAM                                     |
| R19  | RFC 8724, SCHC. https://www.rfc-editor.org/rfc/rfc8724.html ; RFC 9011, SCHC over LoRaWAN. https://www.rfc-editor.org/rfc/rfc9011.html                                                                                                                                                                                                         | S (8724 first 100k chars) / Sx (9011) | rules, actions, bitmap fragmentation, LoRaWAN profile                  |
| R20  | RFC 6282, 6LoWPAN IPHC. https://www.rfc-editor.org/rfc/rfc6282.html ; "LSCHC: Layered Static Context Header Compression for LPWANs", arXiv:1708.05209 https://arxiv.org/abs/1708.05209                                                                                                                                                         | Sx                                    | stateless/context compression idea, 2 byte figure from the LSCHC paper |
| R21  | "In-packet Bloom filters: Design and networking applications", arXiv:0908.3574 https://arxiv.org/abs/0908.3574 ; Cisco patent US 9,455,903 https://patents.justia.com/patent/9455903                                                                                                                                                           | Sx                                    | Bloom filter path recording                                            |
| R22  | Cayenne Low Power Payload. https://developers.mydevices.com/docs/lorawan/cayenne-lpp ; https://github.com/myDevicesIoT/CayenneLPP                                                                                                                                                                                                              | Sx                                    | per-type sizes, GPS 3+3+3                                              |
| R23a | antirez, smaz. https://github.com/antirez/smaz                                                                                                                                                                                                                                                                                                 | S                                     | ratios, limits, BSD-3                                                  |
| R23b | antirez, smaz2. https://github.com/antirez/smaz2                                                                                                                                                                                                                                                                                               | S                                     | design, ratios, LoRa use, MIT                                          |
| R23c | shoco. https://ed-von-schleck.github.io/shoco/                                                                                                                                                                                                                                                                                                 | S                                     | 33 %, 50 % max, training, MIT                                          |
| R23d | Unishox2. https://github.com/siara-cc/Unishox2 , https://siara-cc.github.io/Unishox2/index.html ; Ramanathan, "Unishox: A hybrid encoder for Short Unicode Strings", JOSS, DOI 10.21105/joss.03919 (https://joss.theoj.org/papers/10.21105/joss.03919.pdf; figures are images and could not be read); spec DOI 10.6084/m9.figshare.17056334.v2 | S (README) / Fx (benchmark figures)   | design, Apache-2.0, no numbers on the page                             |
| R24  | Meshtastic forum, "Amazing results with compression". https://meshtastic.discourse.group/t/amazing-results-with-compression/4711 ; "SMAZ - compression for very small strings" https://meshtastic.discourse.group/t/smaz-compression-for-very-small-strings/862                                                                                | Sx (direct fetch failed: DNS)         | Unishox2 vs SMAZ examples                                              |
| R24b | Meshtastic port number registry (third party), portnum 7 `TEXT_MESSAGE_COMPRESSED_APP`. https://d-central.tech/meshtastic-portnum-registry/                                                                                                                                                                                                    | Sx                                    | compressed-text port exists                                            |
| R25  | Valmeekam et al., "LLMZip: Lossless Text Compression using Large Language Models", arXiv:2306.04050. https://arxiv.org/abs/2306.04050                                                                                                                                                                                                          | Sx                                    | 0.709 and 0.84 bit/char                                                |
| R26  | Bellard, ts_zip. https://bellard.org/ts_zip/                                                                                                                                                                                                                                                                                                   | S                                     | RWKV 169M int8, 4 GB RAM, bpb table                                    |
| R26b | Bellard, ts_sms. https://bellard.org/ts_sms/                                                                                                                                                                                                                                                                                                   | S                                     | 136 chars to about 16 byte, padding trick, brotli comparison           |
| R27  | "L3TC: Leveraging RWKV for Learned Lossless Low-Complexity Text Compression", arXiv:2412.16642 (AAAI 2025). https://arxiv.org/abs/2412.16642                                                                                                                                                                                                   | S (abstract)                          | 48 % bit saving vs gzip                                                |
| R28  | zstd README, small data and dictionaries. https://github.com/facebook/zstd ; RocksDB, Dictionary Compression. https://rocksdb.org/blog/2021/05/31/dictionary-compression.html                                                                                                                                                                  | S (zstd) / Sx (RocksDB)               | dictionary guidance, no numbers                                        |
| R29  | RFC 7932, Brotli. https://datatracker.ietf.org/doc/rfc7932/ ; RFC 9841, Shared Brotli. https://www.rfc-editor.org/rfc/rfc9841                                                                                                                                                                                                                  | Sx                                    | 122,784 byte static dictionary, shared dictionaries                    |
| R30  | Sarker, Rahman, "A Huffman based short message service compression technique using adjacent distance array", arXiv:2312.12495 https://arxiv.org/abs/2312.12495 ; Arif, arXiv:0909.0247 https://arxiv.org/abs/0909.0247 ; Affandi et al. 2011, Jurnal Generic (static Huffman SMS, 28.73 %)                                                     | Sx                                    | static Huffman SMS numbers                                             |
| R31  | "Data Compression in LoRa Networks: A Compromise between Performance and Energy Consumption", J. Internet Serv. Appl. 14(1), DOI 10.5753/jisa.2023.3000. https://journals-sol.sbc.org.br/index.php/jisa/article/view/3000 ; MDPI Sensors 2026, 26(5), 1414 https://www.mdpi.com/1424-8220/26/5/1414                                            | S (JISA abstract) / Fx (MDPI body)    | compression about 70 %, energy minus 22 % on sensor data               |
| R32  | Semtech AN1200.13, LoRa Modem Designer's Guide, Rev. 1, July 2013. https://www.mouser.com/pdfdocs/semtech-lora-modem-design.pdf                                                                                                                                                                                                                | Sx (equations via R34)                | time-on-air formula                                                    |
| R33  | The Things Network, LoRa PHY format. https://thethingsnetwork.org/docs/lorawan/lora-phy-format ; LoRaWAN 1.0.2 MAC message formats https://haoyongping1.gitbooks.io/lorawan-102-en-withindex/content/4_mac_message_formats                                                                                                                     | Sx                                    | explicit/implicit header, MIC 4, DevAddr 4                             |
| R34  | LoRa airtime calculator and formula transcription. https://d-central.tech/lora-airtime-calculator/ ; TTN airtime thread https://www.thethingsnetwork.org/forum/t/time-on-air-calculation/16728 ; Disaster Radio wiki, Protocol https://github.com/sudomesh/disaster-radio/wiki/Protocol                                                        | Sx                                    | formula, 4 byte addresses                                              |
| R34b | Jebel off-grid communications, "What protocol does Jebel use". https://hackaday.io/project/166311-jebel-off-grid-communications/log/166465-what-protocol-does-jebel-use                                                                                                                                                                        | Sx (snippet)                          | 5 byte header                                                          |
| R35  | goTenna, Our Mesh Protocol (Aspen Grove). https://gotenna.com/pages/aspen-grove                                                                                                                                                                                                                                                                | Sx                                    | no byte-level spec; 235 byte, 6 hops                                   |
| R36  | JS8Call, `jsc.cpp`. https://sources.debian.org/src/js8call/2.2.0%2Bds-2/jsc.cpp                                                                                                                                                                                                                                                                | S                                     | codeword scheme                                                        |
| R37  | Semtech forum, sync word for SX1262 https://forum.lora-developers.semtech.com/t/sync-word-for-sx1262/183 ; SX126x/127x at 500 kHz https://forum.lora-developers.semtech.com/t/sx126x-127x-interoperability-at-500khz/1568/6 ; RadioLib discussion https://github.com/jgromes/RadioLib/discussions/1665                                         | Sx                                    | sync word widths, limits                                               |
| R38  | Semtech SX1280 datasheet, LoRa packet (explicit/implicit header text). https://manualzz.com/doc/o/15k27w/semtech-sx1280-2.4-ghz-transceiver-datasheet-7.4-lora%C2%AE-packet ; SX126x library header https://os.mbed.com/teams/Semtech/code/SX126xLib//file/4ff11ea92fbe/sx126x.h                                                               | Sx                                    | header carries length, CR, CRC flag                                    |
| R39  | Shannon, "Prediction and Entropy of Printed English", Bell System Technical Journal 30(1), 1951, DOI 10.1002/j.1538-7305.1951.tb01366.x                                                                                                                                                                                                        | Fx (cited from memory, not fetched)   | context for bit/char estimates only                                    |
| R40  | RFC 4944 (6LoWPAN, NALP dispatch), RFC 8025, RFC 8066. https://www.rfc-editor.org/rfc/rfc8066.html ; https://datatracker.ietf.org/doc/html/rfc8025                                                                                                                                                                                             | Sx                                    | escape/page dispatch                                                   |
| R41  | This repository, read only: `src/lora_setchip.cpp`, `src/lora_functions.cpp`, `src/loop_functions.cpp`, `src/configuration_global.h`                                                                                                                                                                                                           | R                                     | PHY CRC, sync word, first-byte gate                                    |

Count: 48 table entries, of which 47 are external sources (R41 is this repository); R17b, R23a to R23d, R24b, R26b and R34b are counted separately. Fully read: about 22; search summary only: about 20; not reachable: 5.

## 13. Sources not reached and known gaps

| Item                                                                 | Problem                                 | Effect                                                                        |
| -------------------------------------------------------------------- | --------------------------------------- | ----------------------------------------------------------------------------- |
| APRS101.PDF at aprs.org                                              | HTTP 403                                | used a mirror of the chapter text (R11); Mic-E numbers only from TAPR snippet |
| M17 spec (GitHub, readthedocs page text)                             | 404 / 503 on fetch                      | base-40 and 48 bit taken from a search summary of the spec (R8)               |
| Unishox2 JOSS paper PDF                                              | text is images, not extractable         | no Unishox2 benchmark table; only forum numbers (R24)                         |
| Meshtastic forum threads                                             | fetch failed (DNS); search summary only | the four Unishox2/SMAZ sizes come second-hand                                 |
| arXiv 2201.02089 (binary serialization survey)                       | exceeds 10 MB fetch limit               | no sourced size comparison between CBOR/MessagePack/PER/protobuf              |
| X.691 (PER), AX.25 spec, LoRaWAN spec, SX126x datasheet              | not fetched                             | UPER details, AX.25 address size, LoRa header CRC width are E                 |
| ts_sms speed, memory, licence                                        | page gives none                         | feasibility of small LM priors on devices is argued, not measured             |
| MDPI Sensors 2026 LoRa compression paper, JISA per-algorithm results | abstract only                           | no algorithm-level numbers                                                    |
| goTenna Aspen Grove wire format                                      | not published                           | only 235 byte / 6 hop limit                                                   |
| Disaster Radio header offsets                                        | wiki page not read in full              | header size E                                                                 |
| MeshCom 2.0 protocol page at icssw.org (search result)               | not read                                | left to `01-*.md`                                                             |
| zstd and brotli small-data benchmark numbers                         | charts are images                       | no number for dictionary gain at 30 to 150 byte                               |
| German-language results for every text compressor                    | none exist in the sources               | all text ratios are English; German is an open measurement                    |

Not covered by any source: compression ratios on ham-radio short messages in German with
callsigns, numbers and Q-codes; PER of mixed coding rates on the real SX126x/SX127x pair; MC4
receiver behaviour on arbitrary first bytes across the installed firmware base. These are the
three measurements in section 11 that no amount of literature can replace.
