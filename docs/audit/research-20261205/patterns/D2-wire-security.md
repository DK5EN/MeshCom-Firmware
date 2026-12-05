# D2 wire formats and security: failure patterns

Source: `/tmp/audit-research/w2/D2-wire-security.rows.md` (432 primary rows), wave-1 pattern notes, home sections of the checklist (§14.1, §14.2, §14.5, §20.2, §7.1, §7.3, §8, §9.2, §9.4, §10, §11, §19.4, M1, M7).
Decision-log rule applied: no encryption on amateur radio (§7.1), open access point, BLE compatibility (open BLE command channel, PIN 000000) are recorded exceptions and are not raised as findings. Rows that only restate them are in "Unassigned". Where a pattern below touches them (D2-23, D2-32) the draft says so and flags only the structural class.
Row references are the ids in the row file; where an id is shared by several rows the evidence clause names the site.

# Part 1: patterns

## A. Wire format, byte budgets, compatibility

### D2-01 Size limit that is checked is not the limit that applies
- Home: NEW SECTION "14.6 Wire Format, Byte Budgets and Frame Compatibility" (place after §14.5)
- Status: new
- Rows: 13 | Yield: high
- Evidence:
  - C03/C04: builders checked 298, real clamp was 245, wrap at 253; apps lost node identity
  - UP-05: BLE register 239 of 244-char budget, next key truncates mid-value
  - BAT-04-ble: worst-case I document 296 B against 244 clamp, trailing keys dropped
  - WIRE-ble-trunc: 245 B register clamp, 251 data ring, MTU 250 vs 255
  - up#1110: info JSON with build date exceeded 245-byte BLE frame, app display corrupted
  - EXTUDP msg datagram size: worst legal datagram 636 B, consumers with 512 B buffers lose frame
- Draft:
  - **Check the limit that applies, not the nearest one:** a payload crosses several nested limits (builder buffer, frame field, one-byte length, transport clamp, negotiated or guessed MTU, consumer buffer) and a guard that tests a different one never fires and passes review. (BLE register builders tested `MAX_MSG_LEN_PHONE-2` = 298 while the effective clamp was 245 and the length byte wrapped at 253, C03/C04; the I register grew to 247 chars after a `FWDATE` change and the app lost the whole register, UP-05; the clamps 245/251 were guessed and the negotiated MTU is never queried, so only a smaller-MTU peer shows it; EXTUDP datagrams of 636 B against consumers with 512 B buffers.) *Check:* list every limit on the path of each emitted frame, give the effective one a single named constant, and make every guard use it. For each builder add a test with the worst-case document (all optional keys, longest strings) against that constant, plus a control case with the old wrong bound to prove the test can fail.
  - **Optional fields are lost first and silently:** keys appended last disappear when the budget is hit (BAT-04-ble: adding CHG/BATI would be cut; SN JSON at 228 of 244 bytes had no room for TZ). *Check:* every new key or field states its worst-case bytes against the consuming clamp in the PR; when the budget is full the field moves to a new register, it is not squeezed in.
- Grep: `grep -rnE 'MAX_MSG_LEN|_PAYLOAD_MAX|BLE_JSON' src` (find every named limit, then diff against the clamp in the drain function)
- Flags/tools: native test with worst-case document per builder; `-Wformat-truncation`; `static_assert(sizeof(buf) >= WORST_CASE)`

### D2-02 Silent cut at a length limit inside a frame builder
- Home: NEW SECTION "14.6 Wire Format, Byte Budgets and Frame Compatibility"
- Status: new
- Rows: 14 | Yield: high
- Evidence:
  - LORABYTES-silent-truncation: rule "refuse at the sender with a visible error, never cut"
  - WIRE-pos-tail-trunc: tail, atxt and name share 100 B; 99-byte tag buffer cuts mid-tag
  - up#1040: `/N` appended last into `msg_start[150]`, silently cut, receiver reads 0
  - WIRE-sendMessage-limits: text over 160 chars dropped, debug log only
  - WIRE-02 sender: too-long text rejected silently; notice only to BLE, not via bpDeliver
  - SNF-D6/D7: truncated callsign names another station, so reject instead of truncate
- Draft:
  - **Never cut: refuse at the sender, skip at the relay, log both:** a builder that hits its limit and carries on with `strncat`/`snprintf`/clamp produces a frame that is valid-looking but wrong (position beacon without `/N`, comment cut mid-tag, a callsign that now names another station). The project rule is: the originating sender refuses with a visible error on the transport the user used; a relay or gateway skips the frame with a logged reason (`toolong`); nothing cuts. (WIRE-pos-tail-trunc, up#1040, up#1293, APRS-TXT-03 `txtdrop` marker, WIRE-sendMessage-limits, SNF-D6/D7 reject-not-truncate.) *Check:* grep every `strncat`, `snprintf(buf, sizeof` and `if (len > MAX) len = MAX` in frame builders; each must have a refusal path with a counter or a visible message, not a clamp. The size check runs before any side effect (a message id is not consumed by a refused text, WIRE-02 sender), and the notice reaches the originating transport, not only BLE.
  - **Dropped optional content must be reported once and be test-pinned:** where content has a priority (comment, then name), the drop order and a marker line are part of the contract. *Check:* a test fills the budget with every optional tag and asserts the marker; INA226/weather frames hit this silently (INA226-frame).
- Grep: `grep -rnE 'strncat\(|if *\(.*len *> *[A-Z_]+\) *len *= ' src` (candidate silent clamps; judge by hand)
- Flags/tools: `-Wformat-truncation=2`; native "fits" sweep test that must match the encoder over the whole range

### D2-03 Relay, gateway or header re-encode pushes a full frame over the limit
- Home: NEW SECTION "14.6 Wire Format, Byte Budgets and Frame Compatibility"
- Status: new
- Rows: 32 | Yield: high
- Evidence:
  - WIRE-01: relay clamp 253 dropped end marker of a 254-byte frame
  - WIRE-02: growing path pushed encoder clamp into payload tail at each hop
  - WIRE-07: 36-byte DATA header plus 255 clamp, frames over 219 B reach server without trailer and FCS
  - HEY-UP-01: gateway appended report but not own call, 44 % of reports unattributable
  - R4-path: source path grows by up to 10 B per hop, text fitting hop 1 clips at hop 4
  - up#1348: field report, relays shortened frames; fix PR #1349 forwards up to 254 B unchanged
- Draft:
  - **A relay must never change the payload; re-encode is a budget event:** every hop appends to the path (`,<CALL>`, up to 10 B), a gateway prepends a header (36 B DATA) or appends a signal report, and the encoder then clamps. When the frame is already near the limit the clamp bites the payload tail, the trailer or the end marker, and is re-checksummed so the receiver cannot tell. (Relay clamp 253 vs frame 254 B, WIRE-01; encoder clamp at 245 before trailer, WIRE-02; gateway server-to-LoRa re-encode without payload check, WIRE-02/419; server upload copy cut over 219 B, WIRE-07; `msgstore` re-encode with rebuilt path not checked, 109.) *Check:* for every site that decodes then re-encodes (relay, gateway in both directions, HEY upload, mailbox delivery) answer: what is the maximum growth, who checks `fits` before encoding, and what happens on no-fit (skip with a reason, never cut). Frames at exactly the maximum must pass unchanged.
  - **Sender reserve:** the origin must leave room for the growth of the worst route: 10 B per hop plus 4 B for the DM `{NNN` suffix (9cd95435; text of 160 B vs worst case about 175 B, R4-path). *Check:* a sweep test over payload sizes and hop counts proves the sender refuses exactly the texts that would be cut downstream (`aprsFrameFits(reserve)`), and a byte-identity golden captures on-air bytes at origin and after 1 and 4 relays before any clamp is touched (WIRE-FIX-01-W0).
  - **Appended report fields need their own bound:** HEY signal report and PP chain grow per hop (HEY-report, 267, 224); the append stops at its cap and never cuts mid-group.
- Grep: `grep -rnE 'UDP_TX_BUF_SIZE *- *[0-9]|aprsFrameFits|MAX_APRS_FRAME' src`
- Flags/tools: golden byte-identity vectors at origin, +1 and +4 hops; fits-vs-encoder sweep test

### D2-04 Byte length versus character length
- Home: NEW SECTION "14.6 Wire Format, Byte Budgets and Frame Compatibility"
- Status: new
- Rows: 5 | Yield: medium
- Evidence:
  - TD-25: input path cut at byte 150, split UTF-8 emoji, ignored DM `{call}` overhead
  - 45732840-txt: wire cut and atxt clip split a UTF-8 sequence
  - R4-clamp: encoder clamp cuts payload without UTF-8 boundary, receiver gets half a character
  - APRS-TXT-01: Track beacon cut comment at 16 bytes while mesh position keeps 25
  - RM1 text commands: ASCII only, umlauts are 2 bytes, track gets first 25 bytes
- Draft:
  - **Limits are in bytes, UI limits in characters, and they disagree:** a character limit in the UI (HTML `maxlength`, T-Deck input) or a setter that counts chars lets a multi-byte text exceed the byte budget, and a byte cut splits a sequence. (TD-25 input budget of 149 B minus `strlen(call)+2`; two frame builders with different text limits, 16 vs 25 B, APRS-TXT-01.) *Check:* every length constant states its unit; one limit per field is shared by setter, builders and UI (`maxlength` equals server limit in bytes); every cut goes through one UTF-8-safe helper; add a test with a multi-byte character straddling the limit.

### D2-05 Decoder accepts more than its buffer, or validates after it has parsed
- Home: §14.2 AX.25 Frame Validation (extends: same rule for the MeshCom/APRS decoder)
- Status: extends (§14.2 has "FCS before field parsing"; §14.4 has M7/H8; missing: contract mismatch between decoder cap and receive buffer, length passed by value, appendix and TLV parsers)
- Rows: 21 | Yield: high
- Evidence:
  - D4/Nr 86 and audit#86: FCS checked after parse loops, carried through four audits
  - WIRE-decoder-340: decoder accepts 340 B, every receive buffer is 255 B
  - N-29: `readData` length preset 255 by value, every RX 255 B with stack garbage
  - F8-5b: BLE 0x55 `ssid_len/pwd_len` drive memcpy past 300-byte buffer
  - F5-4: web `t_io = charAt(1)-48` gives index up to 255, write past table
  - WIRE-CONF-tlv: offset arithmetic, omitting an optional TLV shifts every later field
- Draft:
  - **Parser contract: decoder cap equals receive buffer, caller supplies (ptr, len):** a decoder that accepts up to 340 B while all callers have 255 B buffers is safe only because every caller clamps; the contract is self-contradictory (WIRE-decoder-340) and proofs cover only 0..255. A parser that takes only a buffer cannot check a length the caller knows (N-29: real packet length never read, every frame billed as 255 B and compared with garbage). *Check:* every decoder takes an explicit length and a maximum no larger than the smallest caller buffer (`static_assert`); the real length comes from the radio or socket API, not a preset; zero length is rejected.
  - **Validate before parse, and the whole field:** FCS and length are checked before any field loop; if the end offset is only known mid-parse (D4) restructure with a length-determination pass rather than deferring (this row stayed open four audits). TLV and appendix parsers check `header + n <= size` before any access, and a bad optional appendix discards only the appendix (ACK appendix parser: n>10, bad chars, `12+n>size`). A frame classified by one discriminator byte pollutes with fragments when the check is weakened (isPlausibleAckFrame, 506 foreign frames in 32.7 h). A web or BLE path that bypasses the CLI bound is a second parser (F5-4, F8-5b).
  - **Streams are not messages:** a byte FIFO merges two writes into one callback and the second reads 0 bytes (NIMBLE-nRF52-STREAM), a zero-length write must not leave the old value (NB-01-orig), the TCP stream parser fails closed on bad magic/version/length without resynchronising. *Check:* feed every parser byte by byte and split at every offset.
- Grep: `grep -rnE 'readData\(|getPacketLength' src` ; `grep -rnE '(uint8_t|int8_t|uint16_t)\s+\w+\s*=\s*(strlen|strnlen)\(' src` (3 hits at census)
- Flags/tools: ESBMC/CBMC harness over the decoder (opt-in; a job over 15 GB means refactor the code); fuzz corpus must carry real accepted frames, not CRC-failed hex (F1-3)

### D2-06 Encoder and decoder are not symmetric
- Home: NEW SECTION "14.6 Wire Format, Byte Budgets and Frame Compatibility"
- Status: new
- Rows: 9 | Yield: medium
- Evidence:
  - WIRE-pos-keys-14of17 / N-32: encoder emits 17 `/X=` keys, decoder scans 14
  - APRS-DRIFT-212 is the same defect found by review (see N-32 rows)
  - WIRE-ack-format: 15-byte binary ack form has receivers but no sender
  - N-35 / up#1142: encoder appends `#name`, decoder reads comment to first space or `/`, 25 B
  - WIRE-pos-scan-quirks: each key an independent forward scan, `/D=` needs exactly 8 chars
  - mheard MH builders (266): two builders emit TYP "MH" with different schemas
- Draft:
  - **Every emitted key has a reader and every accepted frame form has a writer:** keys emitted but not decoded (`/R=`, `/U=`, `/I=` dropped on receive for months), a comment region that ends at the first space while the encoder appends `#name` after the comment, an ack form that only receivers know. *Check:* diff the key set of the encoder against the decoder mechanically (table or X-macro both sides); a round-trip test with every optional field populated; two builders of one frame type share one schema or the divergence is documented. Round-trip tests with the same stub struct on both sides pass symmetric bugs, so add hand-written literal bytes (see D2-15).
  - **Decoders that scan the whole payload per key break `split('/')` consumers:** document the consumer rules (keys are optional and unordered, unknown tags ignored) so downstream tools do not hard-code positions.

### D2-07 Length sent differs from bytes copied (pad bytes)
- Home: NEW SECTION "14.6 Wire Format, Byte Budgets and Frame Compatibility"
- Status: new
- Rows: 7 | Yield: medium
- Evidence:
  - WF-01-1: BLE senders transmit `blelen+2` but branches copy 1+blelen, blelen, blelen-1
  - BLE-FRAME-DRAIN: two drains copy different counts, always send `blelen+2`; refusal path stalls ring
  - WF-01 (udp): `addUdpOutBuffer` copies `len+1` into ring, one-byte over-read
  - R1-02-TRAPS: helper returning a length would shrink every BLE frame 1-3 B
  - test_ack_phone_frame: empty callsign must stay byte-identical to the legacy 7-byte frame
- Draft:
  - **Declared length and copied length must agree, or the difference is a documented wire pad:** 1 to 3 trailing bytes after the payload ("why do we need to add 2 bytes??") were frozen because the app depends on the frame length. The trap is twofold: the unequal copy reads or sends stale bytes, and a "cleanup" that shrinks the frame breaks the app. (WF-01, WF-01-1, BLE-FRAME-DRAIN.) *Check:* for each sender compare the length written in the header with the byte count copied in every branch; where the pad is intentional, mark it (see D2-12) and pin the exact frame length in a test; unify the two drains behind one helper with a bool result and have a refusal path advance the ring cursor (a first refusal returned early and stalled the ring).

### D2-08 Flag bit set in a field that the encoder masks, or ORed into a numeric field
- Home: NEW SECTION "14.6 Wire Format, Byte Budgets and Frame Compatibility"
- Status: new
- Rows: 5 | Yield: medium
- Evidence:
  - WIRE-05 (catalogue): `max_hop |= 0x20` masked by encoder, app-offline marker never reaches phone
  - WIRE-05 (udp_frame.cpp): first fix unconditional, advisor rework: only while no phone connected
  - test_udp_app_offline: marker must be in the BLE copy only, never in the LoRa-ring frame
  - MH-01: `| 0xF0` "not from last hop" overwrites country nibble, 0xF is PL
  - WIRE-05 (formal-libs): same defect, fix `msg_app_offline = true` only while no phone connected
- Draft:
  - **A flag set on the struct must be the flag the encoder writes:** the caller ORed `0x20` into `max_hop`, the encoder takes only `max_hop & 0x0F` and reads bit 5 from `msg_app_offline`, so the signal never leaves the node. The inverse trap (wave-1 notes, rows not in this file: maxhop-wrap, up#1148): a flag ORed into a numeric field with a narrower counter makes the hop guard pass at 0 and the decrement borrow; a marker value inside a nibble collides with a legal value (0xF = PL, MH-01). *Check:* for every flag, trace set site, struct field, encoder, wire bit, decoder, consumer; guards mask the field they test; a regression test asserts the wire byte, and a second asserts that the flag does not leak into the frame it must not be in (LoRa ring vs BLE copy).

### D2-09 Identifier bits overloaded for a second job
- Home: NEW SECTION "14.6 Wire Format, Byte Budgets and Frame Compatibility"
- Status: new
- Rows: 12 | Yield: medium
- Evidence:
  - 5efa2171: masking bits 30-31 of msg_id while ack reconstruction re-adds them, own PN lost for 3 of 4 nodes
  - PN XOR counter bits (41): 9 callsign pairs collide, MAC blocks of 4 make estimate 4x optimistic
  - fork-main dm_outbox_glue (43): fresh id from `millis()` destroys `msg_id>>10` as node id
  - msg_id layout (326): 20-bit node id, 2 repeat bits, 10-bit counter wraps in under an hour
  - GWACK-01-id: ack ids are bare uptime ms, two gateways collide
  - tools lora_corpus MC5 ack (429): ack identified by 12-bit counter alone, foreign ack accepted
- Draft:
  - **A message id that carries node id, counter and retry bits has many compare sites:** one id used for loop suppression, ack matching and retry sequencing; every change to its bit layout must be applied at every site (ack reconstruction, `ackMsgIdFromNode`, own-TX lookup, dedup ring, server counters) or the sender stops finding its own message. Wrap and collision rates must be measured on production data, not computed (the cost estimate was about 4x too optimistic because ESP32 MAC allocation makes the low 2 bits 00 for 97 % of nodes). Repeat bits derive from the ORIGINAL id, never the previous copy (stepwise XOR gives 01, 11, 00 and the third repeat equals the original), and FCS is recomputed. *Check:* list all readers of the id; compare on a defined core (30-bit) everywhere; ids never derive from `millis()`; an ack must name the originator, not only a counter; measure the collision count with the real fleet.
  - **Wire changes need server-first rollout and a byte-identical first send.**

### D2-10 Old nodes in the field truncate, drop or mis-relay a new or longer frame
- Home: NEW SECTION "14.6 Wire Format, Byte Budgets and Frame Compatibility" (cross-ref §20.2)
- Status: new
- Rows: 19 | Yield: high
- Evidence:
  - relays re-encode (40): counter in an appended byte is stripped by the first old relay
  - gateway ACK / handleACK relay (284, 285): old relays copy a fixed 12 bytes, appendix cut
  - M4: probe frame renders as junk DM on old destinations
  - F8-1: decode discards firmware < 35 silently, cuts old firmware off the network
  - LORABYTES-mc4-timebeacon: dropping MC4 time beacons strands every MC4 node without time source
  - 2de4fdcc: `--aprswx` second `!` frame doubled relayed frames (reverted upstream)
- Draft:
  - **Mixed fleets: design for the oldest relay:** old nodes decode and re-encode, so any in-band marker that is not in a field they preserve is stripped at the first hop, a fixed-width field is truncated to the width they know, unknown destinations are dropped and not relayed, unknown frame types have an unverified reaction, and repeat copies are displayed again. (Counter in extra byte works only if every hop has new firmware, 31 % fleet share at the time; ACK appendix cut by old relays; a custody notice must look like a short DM to old firmware: no `:ack`, `:rej` or `{`.) *Check:* for every new field or frame type state the behaviour of the oldest firmware in the field for each hop role (receiver, relay, gateway, app); add a length byte before the first extension of a fixed-width field; the parser tolerates absence and an unknown extension and never drops the base frame for a bad extension (byte 10/11 differ on 0.4 % of valid ACKs so they cannot be a reject reason); new information goes into an optional trailing tag, unknown tags are ignored.
  - **A decoder cutoff is a compatibility decision:** a silent `fw < 35` discard needs a wire spec and a note (F8-1). *Check:* grep decoder early returns for version or type cutoffs and require a documented reason.
  - **Savings that depend on removing legacy frames hold only after every receiver updates** (time beacons, short-form POS leaving fields at 0, longer ack): state the transition condition in the design.

### D2-11 Compatibility constant that can change only fleet-wide, or never
- Home: §20.2 Protocol Version Negotiation (extends: frame format versioning)
- Status: extends (§20.2 asks whether a version field exists; missing: radio constants and magic bytes as compatibility contracts)
- Rows: 6 | Yield: medium
- Evidence:
  - SYNC-NRF-01: nRF52 wrote 0x242B, second sync symbol at wrong bin, LR2012 drops frames
  - LoRa sync word net-wide (316): different sync words do not hear each other, needs one cut-over date
  - up#1349 3: EU used 32 preamble symbols, frames about 0.2 s longer at SF11
  - AU-tbeam-compat: honest zlib header 0x58 would break the 0x78 sniff of field Safeboots
  - K-23: version bytes land as `%-4.4s%-1.1s`; tag format `v<VER>.MM.DD` only; same-day `.N` unreadable
- Draft:
  - **Radio and format constants are contracts with silicon and with deployed code:** the sync word, preamble length, bandwidth/CR index scale, a zlib header byte sniffed by deployed bootloaders, a version string parsed by the auto-update. Changing them has no gradual path (nodes with different sync words never hear each other; only words with both nibbles <= 7 are sent identically by all chips; a different chip family drops frames with a header CRC error). *Check:* list each constant that a deployed peer sniffs or parses (grep magic bytes in tools, web flasher, bootloader); changes need a cut-over plan and a bench with every chip family (SX127x, SX126x, LR2012); signal a changed property in an unused field rather than correcting the sniffed byte (window size in FLEVEL bits, 78 5e).

### D2-12 Inconsistency frozen on purpose without a "do not fix" marker
- Home: NEW SECTION "14.6 Wire Format, Byte Budgets and Frame Compatibility"
- Status: new
- Rows: 8 | Yield: medium
- Evidence:
  - WIRE-PLT-numeric: PLT carries raw byte, text elsewhere, frozen on purpose (contract DR-29)
  - WIRE-fw7e / OPT-D15: sub-version 0x7E written verbatim, lossy round trip pinned
  - test_aprs_epilogue: characterization pinned, collision documented
  - K-10: no repair of patterns the fleet shares (byte-sum FCS, 0x7E, trailer gap)
  - WIRE-call-slash: callsigns with `/` refused by design, pinned by test
  - SL-01: DUP/level tail is the only change allowed on the RX log line
- Draft:
  - **Mark the inconsistencies that must survive cleanups:** a known wire quirk shared by the fleet (byte-sum instead of CRC, a reserved sub-version value, numeric PLT, pad bytes, callsign charset) looks like a bug to the next reader, and a "fix" breaks clients silently. *Check:* each frozen quirk has (a) a comment `FROZEN: do not fix, reason, consumers` at the code site, (b) a characterization test that pins the lossy behaviour and names the decision, (c) a line in the wire doc. Audit rule: a finding on a frozen item is reported as "documented, not changed", never as a patch.

### D2-13 Character or prefix with protocol meaning inside a free-text field
- Home: NEW SECTION "14.6 Wire Format, Byte Budgets and Frame Compatibility"
- Status: new
- Rows: 18 | Yield: high
- Evidence:
  - P15 / dm_text_escape: escaping every `{` in DM text broke `{ping}` and `{SET}` tags
  - up#1249 1.3: any `{` cut off the rest of the message text
  - BP-L5: notices recognisable only by text prefix "QRT - ", user message indistinguishable
  - BP-11: back-pressure receipt accepted by `getExtern()` as send command, loops forever
  - F5 (kiss destination): destination cut at first comma, `via` makes the client see wrong addressee
  - N-35: node_name allowed `#`, split from comment ambiguous
- Draft:
  - **In-band signalling in a text field:** brace, comma, `#`, `:ack`, `;`, `/` or a prefix such as "QRT - " carry meaning inside user text. Three failure modes recur: user text containing the marker is misread (a leading `{ping}` turned into `(ping}`; any `{` truncating a message; a notice prefix typed by a user); the field separator appears inside the field (destination `VIA,DEST`, `#` in the name, `;` in a call list); a client echoes a receipt that the next node accepts as a command (EXTUDP bridge loop with growing prefix stack). *Check:* for each special character list every parser that interprets it (the `{NNN` ack grammar exists in several parsers and must be one shared rule); escape or reject at the entry (setter, `--setname` strips `#`), only an exact leading tag is exempt; prefer a typed field over a text prefix; receipts must carry a reference key, a rejected message with no msg_id has none (BP).
  - **Delimiter-style appendices are ambiguous when the payload alphabet overlaps:** a callsign appendix after time bytes cannot be told from `DK5EN-98A` plus shifted time (287); use a length byte.
  - **Command and token vocabulary is an API:** renaming a command, changing a reply, an error token that collides with an existing meaning (`err tag`, `err busy`) or an argument form (`--setinet` to `--setinet on`) breaks apps, web UI and scripts; keep a before/after console comparison and a lint on token sets (K-18, F-08, RM1 error tokens).

### D2-14 Struct layout, `sizeof` or endianness as wire or flash format
- Home: §19.4 Struct Packing and Alignment (extends)
- Status: extends (§19.4 covers packing for parsing; missing: layout witnesses, host vs target size, byte-order claims, offset-addressed markers)
- Rows: 8 | Yield: medium
- Evidence:
  - BUF-MAGIC: wire offsets +6/+10/+36 rediscovered as magic numbers, no layout witness struct
  - BLE-SET-V1: frozen byte image, host struct 2008 vs 2000 bytes on ARM (double alignment)
  - CONF-endianness: claimed big-endian, refuted: little-endian on both MCUs
  - F4-1a test_mc_board_id: 128-byte marker at offset 0x120 read by offset by host tools
  - node_fwversion: `char[8]` filled with 5 chars at 15 sites, BLE struct offset 1284 pinned
  - app MessageHandler (28): app reads msg_id big-endian, firmware and proxy little-endian
- Draft:
  - **A struct that is sent, stored or read by offset is a wire format:** its size and offsets differ between host and target (double alignment 2008 vs 2000 B), a changed `sizeof` or version constant wipes settings, a `String` member writes a heap pointer, and a magic offset is read by host tools. *Check:* for each persisted or phone-visible struct add `static_assert(offsetof(...))` and `sizeof` on the target (guard host builds explicitly; the host golden pins only the host layout), a `packed` layout witness for each wire header instead of `+6/+10/+36`, and one normative field table shared by firmware, proxy and app. Byte-order claims are verified from the code before they go into a finding (a "missing `htonl`" claim was refuted: both MCUs are little-endian and the `htons` calls are socket ports); every multi-byte field names its endianness in the doc, and consumers are tested with a non-palindromic value.
  - **Weak integrity checks:** a 16-bit byte-sum FCS lets corruption before the encoder survive both PHY CRC and FCS (E22-01); it is frozen for compatibility (D2-12), so add an instrumented canary between ring, TX buffer and SPI write instead of changing it.
- Grep: `grep -rnE 'static_assert\([^;]*sizeof' src` (22 at census); `grep -rnE '__attribute__\s*\(\(\s*(packed|__packed__)|#pragma pack' src` (0 at census, so layout witnesses do not exist)
- Flags/tools: `-Wcast-align`, `-Waddress-of-packed-member`, `-Wpadded` (none enabled at census)

### D2-15 Byte-exact golden vectors and twin tests as the remedy for wire contracts
- Home: NEW SECTION "14.6 Wire Format, Byte Budgets and Frame Compatibility"
- Status: new
- Rows: 12 | Yield: high
- Evidence:
  - #1040: beacon field order fixed by reordering, nothing pins order in tests
  - test_aprs_reencode: re-encode 42,110 logged field vectors, compare length and FCS with foreign sender
  - test_aprs_spec: spec-derived frames built by an independent third-party builder
  - WIRE-FIX-01-W0: byte-identity golden at origin and after 1 and 4 relays before clamps change
  - RM-02 / test_remote_cmd: C and Python agree on HMAC vectors byte for byte
  - EXTUDP-HWID: key order pinned, worst-case air frame must fit buffer
- Draft:
  - **Pin the wire with literal bytes from an independent oracle:** encode-then-decode tests with the same stub pass symmetric bugs; an oracle generated by the code under test only finds regressions. Use hand-written literal bytes, a second implementation (Python builder, third-party frames), captured foreign-node frames with hand-read expected values, and field logs as vectors (interop oracle). *Check:* every frame type and every JSON contract with an external peer (app, proxy, EXTUDP consumer) has (a) a byte-exact golden of the origin frame and of the relayed frames, (b) a worst-case-size test against the consuming buffer, (c) a differential test between the two platform twins, (d) a control case with the old wrong behaviour to prove it can fail. Golden update mode must never be green and the baseline is never regenerated from new code.
- Flags/tools: golden diff gate, twin differential harness, `tools/remote_cmd.py`-style second implementation

### D2-16 Absent or unknown value encoded as zero or as the local default
- Home: NEW SECTION "14.6 Wire Format, Byte Budgets and Frame Compatibility"
- Status: new
- Rows: 4 | Yield: medium
- Evidence:
  - BAT-ZERO: `/B=` written only if percent > 0, empty pack indistinguishable from no battery
  - /B= tag in PositionToAPRS (90): PMU failure zeroed values without marking unmeasurable
  - up#1214: `msg_source_fw_version` holds own version when frame has no FW byte
  - test_nbr_report: truncated neighbour list without `+` read as "not heard"
- Draft:
  - **Unknown must be distinguishable from zero:** a decoder that initialises fields to 0 or to the local value shows battery 0, altitude 0 or "own firmware" for a frame that carried nothing; an encoder that omits a field when it is zero hides "empty" behind "absent"; a truncated list without a continuation mark reads as "missing stations are not heard" (HN report). *Check:* every decoded field has a presence flag (`msg_source_fw_on_air`); encoders write the tag whenever the hardware exists and mark failure explicitly; a list that may be cut carries a `+`; short-form frames that leave fields at 0 (LORABYTES-pos-shortform, MC4 receivers) are listed as a compatibility cost.

### D2-17 Wire key means something different from its name, or a producer branch drops other fields
- Home: NEW SECTION "14.6 Wire Format, Byte Budgets and Frame Compatibility"
- Status: new
- Rows: 18 | Yield: medium
- Evidence:
  - TLM-04 (several rows): `qfe` carried pressure altitude in metres instead of `/P=` hPa
  - up#1130: one key `qfe` with two meanings, `/P=` parsed but never written
  - up#309: altitude `/A=` in feet, 6 digits, while docs say metres
  - RX-12: 8-bit bitstring `00000101` parsed as float 101.0
  - INA226 (305): `if(bINA226ON)` emits power fields and skips the whole weather branch
  - TLM-03: no `T#` on air unless a parameter set by a soft-serial path
- Draft:
  - **Key name, unit and producer must agree end to end:** a JSON/APRS key whose content differs per source (own sensor in hPa, relayed node in metres) or per consumer (docs say metres, firmware sends feet) produces plausible wrong dashboards. *Check:* one normative table (key, unit, range, source, absent-behaviour) shared by firmware, proxy and app; a test per key from the frame to the consumer value; a new key never re-uses an old name; counter-examples go into the table (qfe, `/F=`, `/D=` digit count).
  - **A producer branch that skips the rest:** an `if(sensorOn) emit; else emit-weather` ladder drops fields (INA226 drops every weather field; setting telemetry parameters stops all `/B=` `/A=` values in reports). *Check:* for each frame builder, enumerate which fields are emitted under each hardware/setting combination; unfinished alternation left only in commented-out code is a finding.

### D2-18 One output channel lacks a field, status or version that its siblings carry
- Home: NEW SECTION "14.6 Wire Format, Byte Budgets and Frame Compatibility"
- Status: new
- Rows: 5 | Yield: medium
- Evidence:
  - EXTUDP-getExtern: result and msg_id dropped, peer cannot correlate status to message
  - EXTUDP delivery status: statuses 0x00, 0x02, 0x03, 0x04 never reach EXTUDP, app drops status > 2
  - DR-18: planned gate shipped nothing, `sendExtern()` has no 0x41 branch
  - extern UDP text frames (32): `hw_id`, `lora_mod`, `max_hop` absent though known to the node
  - EXTUDP hw_id/lora_mod/max_hop keys (303): no protocol version field, clients detect by presence
- Draft:
  - **Channel parity matrix:** the same event (accepted, held, failed, acked) is mirrored to BLE, web, EXTUDP, KISS and server by separate code, and one channel silently lacks a status or key. A gate written for four frame types saw none of the fifth. *Check:* build the matrix event x channel from the code; each cell has a sender or an explicit "not applicable"; no version field on a link means every new key is optional and detected by presence, and the consumer guide says so.

### D2-19 Wire documentation drifts from the source
- Home: NEW SECTION "14.6 Wire Format, Byte Budgets and Frame Compatibility"
- Status: new
- Rows: 5 | Yield: medium
- Evidence:
  - WIRE-03: doc 11 contradicted source in 10 places (max 255 vs 254, path 120 vs 119, ack level)
  - WIRE-04: `LORA_CR` comment on index scale while value is 4/N denominator
  - 0x41 phone ACK frame vs APRS ACK type: guide pointed a UDP-only client to the wrong frame
- Draft:
  - **Doc and comment are an input hazard:** a wire doc with stale line anchors, a comment with the wrong scale or a client guide naming the wrong frame lead to wrong code (the CR comment misled later code). *Check:* verify each stated constant (max length, path limit, ack level, header size) against the source with a command before using the doc as a spec; anchor docs to function names, not line numbers; a doc test extracts constants from the source and compares.

## B. Authentication, spoofing, secrets

### D2-20 Security gate that defaults to allow, passes on empty input, or is not an equality
- Home: §7.3 Packet Injection and Spoofing (extends M1)
- Status: extends (M1 and §7.3 carry `bpass = true`; missing: character-set membership as the compare, space-padded secret, fail-closed empty-secret rule, default-refuse pin policy)
- Rows: 12 | Yield: high
- Evidence:
  - F5-1 / N-01: password check is character-set membership, five spaces pass on every node
  - SEC-01: empty password path bypass, proposed fix does not close membership test
  - RX-01 (qa-20261025): empty/blank/NUL passwords pass; counter checked against attacker's own msg_id
  - H-06: security flags default to deny; reject path runs unconditionally
  - cbmc/remote_cmd: empty or space-only secret never dispatches (proved)
  - GPIO-01: no pin policy, a stored pin setting bricked a board; default-refuse master switch
- Draft:
  - **Membership is not equality:** `strchr(cpasswd, c)` per received character accepts any string made of characters of the secret; the secret is stored space-padded to 14 so a run of spaces passes; empty or NUL received bytes leave the flag at its allow default; a second gate is derived from the attacker's own `msg_id`. (F5-1, SEC-01, RX-01; N-01 is recorded as accepted risk by the maintainer, 2026-08-18, but the class stays a finding for sibling projects.) *Check:* secret compare is `memcmp`/constant-time over the full configured length against a non-empty configured value; received empty, blank or NUL secret is rejected explicitly before the compare; the flag defaults to deny; the reject path runs unconditionally, not inside a loop over attacker-sized data; a test table runs empty, spaces, NUL-leading, prefix, longer, and padded values.
  - **Fail closed on every unavailable dependency:** a TCP transport requiring auth without a password, an HMAC backend failure, an empty stored or current callsign, an unreviewed board's pin table all refuse (extern-radio TCP, gw registration, pin policy default-refuse). *Check:* grep for `if (!configured) allow` shapes.
- Grep: `grep -rnE 'bool +b?pass[a-z]* *= *true|strchr\(.*pass' src` (obviously correct; judge by hand)
- Flags/tools: bounded model checker property "dispatch implies verified" with empty-secret case (opt-in)

### D2-21 Identifier or unauthenticated source used as authenticator
- Home: §7.3 Packet Injection and Spoofing
- Status: new
- Rows: 12 | Yield: high
- Evidence:
  - F5-5: `msg_id` = MAC and counter, forged ACK cancels retransmission, pre-injected ids drop real messages
  - RX-10: HN neighbour report runs before dedup, unauthenticated, writes edges, fakes gateway flag
  - m7: spoofed `{prb}` source reflects prb-ack floods and gives presence tracking
  - F5-10: clock set from unauthenticated `{CET}` broadcast, fields not range-checked
  - up#1231: UDP frames classed OTHER refresh watchdog, spoofed datagrams mask server silence
  - RM1 path rule (295): acceptance keyed on server flag that a gateway sets on every relayed frame
- Draft:
  - **A callsign, message id, source address or path flag is a claim, not proof:** ack acceptance by id alone, dedup by id only, special-callsign whitelist applied to the source, neighbour reports before dedup, unauthenticated clock set, presence replies to any source, factory callsign accepted as a real station (every unconfigured node collapses into one phantom station, RX-01/TX-01), a bond deleted before the peer proves identity (nimble#9, not reachable with bonding off). *Check:* for every decision driven by a received identifier (stop retry, mark delivered, dedup, rate-limit key, admin allow, liveness refresh, topology edge) ask what an attacker who forges that identifier gains; bind acks and dedup to source plus destination; key rate limits and lockouts on proven identity; reply to unauthenticated probes only with a floor, a global budget and for already-heard sources (m7 fix: 30 s floor); only the frame types that prove the peer may refresh a liveness timer (GATE/CONF/BEAT).
  - **A flag with several meanings cannot authenticate:** the server flag means "a gateway touched this", not "server injected"; rules keyed on it silently dropped every command behind a gateway (RM1 path rule). *Check:* write what each flag means at each hop; authenticate by tag and counter, not by path flags.
- Flags/tools: spoof test per decision: replay a captured frame with one field forged

### D2-22 Unauthenticated RF, LAN or serial input reaches a persisted setting or the transmitter
- Home: §7.3 Packet Injection and Spoofing
- Status: new
- Rows: 11 | Yield: high
- Evidence:
  - F5-2 / N-02: broadcast `{SET}0;0;` stops relaying on every node in range, persisted
  - RX-02: `{SET}4;2;` with fresh msg_id toggles value, blocking `save_settings` on every node
  - FH-SET: `{SET}` not password-gated, `--stor on` settable in production; prod_lock gate
  - PT-01: unauthenticated LAN JSON writes sensor values into settings and triggers position send
  - ETH-03-DOS: any host reaching UDP 1799 can reboot node with four small datagrams
  - F5-16: spoofed GATE datagram transmits on LoRa under operator callsign
- Draft:
  - **Every input that can change state or key the transmitter needs an authenticity rule, a range check and a rate floor:** RF `{SET}` accepts hop 0..7 with no range check (0 cuts nodes from the mesh, 7 floods) and writes flash per frame; EXTUDP/UDP/serial input drives beacons and TX under the operator's callsign; line noise starting with `::` or `--` on the UART was sent as text or executed (SER-JUNK-01); an extern UDP target of broadcast sent every heard frame to the whole LAN (EXT-03). `{SET}` is an approved security exception in production (2026-10-18, range 1..6 only); the class remains. *Check:* enumerate all ingress (RF, server UDP, EXTUDP, KISS TCP, serial, BLE), for each: who may send, what it can write, whether it persists, whether it triggers TX, rate floor, and a source-address check on UDP; clamp before persist; do not save on every frame; drop the whole line unless it is printable.

### D2-23 Guard covers some actions or entry points only
- Home: §9.2 Missing Authentication and Authorization (extends)
- Status: extends (§9.2 lists CSRF presence; missing: enumeration of every path into the gated function, owner-only data gates, PIN or session check on first message only)
- Rows: 16 | Yield: high
- Evidence:
  - AUUX-10 / au-ux#10: `upd*` open to CSRF because `MC_WEB_GUARD` defaults to 0
  - AUUX-W1xmc: manualcommand was not the only path into `commandAction()`; ~40 other names reached it
  - NET-03: X-MC covers only `upd*`; `otaupdate` and `reboot` open, CSRF to Safeboot to firmware upload chain
  - rm-sec-cors: `GET /setparam/?manualcommand=<--cmd>` works cross-site, ACAO `*`
  - NET-01: app PIN hash only sets `isPhoneReady`; `readPhoneCommand` executes 0x50/0x55/0x70-90/0xA0 without Hello
  - dm-store-F13: heard mode shows third-party DM metadata without owner-only gate
- Draft:
  - **Enumerate every entry point to a gated function before judging the gate:** the first advisor approved the `manualcommand` gate; a second found about 40 other `/setparam` names reaching `commandAction()`, update source changing without the header. A guard keyed by name (upd* only) leaves `otaupdate`, `reboot`, `gpio` and chained commands open; any one open path makes the others exploitable as a chain. A PIN or session checked on the first message (Hello) while the dispatcher executes commands before it, or a BLE disconnect check done only in the RX callback (BLE-N4), is the same class. (The open BLE command channel itself is a recorded compatibility exception, N-07; flag only the dispatch-before-ready ordering.) *Check:* grep every call site of the sensitive function (`commandAction`, `Update.begin`, `save_settings`), list the route or transport of each, and test each with and without the credential; the gate sits on the first chunk before any copy or state write (H4); data gates (owner-only views, metadata of third-party DMs, DMs forwarded to the external peer, PM-01) are listed beside action gates.
  - **A secure default off means the guard is off:** `MC_WEB_GUARD` defaulting to 0, ACAO `*` on config downloads, `web_cors_ok = true`. *Check:* default build flags of every security switch in the shipped env; never rely on an opt-in.

### D2-24 Guard and executor parse the same string differently
- Home: §9.2 Missing Authentication and Authorization
- Status: new
- Rows: 7 | Yield: high
- Evidence:
  - WEB-GUARD-DASH-01 / c22944b2: executor folds look-alike dashes to `--`, guard saw only ASCII `--`
  - 7d2cecaa: setter transforms (trim, lower-case, CR/LF) happen after the guard; `tz=%0D<dash>reboot` passed
  - RM1 allowlist (322): arguments with `;`, `{`, `%`, `--` refused; closed 26-command list
  - RM1 lower-case call (427): tag over upper-case canonical text, lower-case dst rejected by node
  - WEB-GUARD-DASH-01 (270): guard did not recognise substitute hyphens before commands
- Draft:
  - **Parser differential:** a guard that scans the raw string and an executor that normalises first (dash folding, trim, case, URL decode, CR/LF, `&&` chaining) disagree, and the disagreement is the bypass. *Check:* the guard runs on the same normalised string the executor uses, or uses one shared table (`command_dash.h`) and over-approximates; inputs are refused after the setter transforms (422) and values over a length cap are refused; signer and verifier build the canonical string with one function; test with look-alike dashes (en/em dash, minus, fullwidth hyphen), `%0D`, `&&`, doubled separators. Commands reachable from a signed remote channel come from a closed allowlist, arguments with separators are refused, and dangerous commands (flash erase, OTA, password set) are never reachable.

### D2-25 Security guard removed wholesale after false positives
- Home: §9.2 Missing Authentication and Authorization
- Status: new
- Rows: 5 | Yield: medium
- Evidence:
  - WEB-GUARD-OFF-01: Host allowlist, Origin and X-MC guard refused DynDNS, proxies, scripts; removed
  - up#1323: Host allowlist rejects public DNS names with 403
  - up#1328 #1323: `--webhost` exact name accepted as fix
  - up#1349 2.4: removal means a foreign page in the same LAN can set settings without web password (decided knowingly)
  - 5ac4f1f5: guard and public web host setting removed (operator decision)
- Draft:
  - **A guard that blocks legitimate remote access gets deleted, not tuned:** the allowlist of host names was too narrow for DynDNS and reverse proxies, so the whole request guard went, leaving CSRF and DNS rebinding open (three attacks had been demonstrated: `<img src=.../setparam/?manualcommand=--passwd x>`, rebinding, cross-site state change). *Check:* when a guard has false positives, the fix is a configurable allow (an exact configured host name) and a narrower rule, with a test that curl/urllib clients still work; if a guard is removed, the decision record names the residual attack and what still defends (login kept), and the finding is reported once as "decided", not re-raised.

### D2-26 Web login design: IP as session, secret in the URL, no throttle
- Home: §9.2 Missing Authentication and Authorization (extends: "IP-based session tracking")
- Status: extends (§9.2 mentions IP sessions as spoofable; missing: NAT sharing, password in GET line and logs, session invalidation on password change, throttle semantics)
- Rows: 16 | Yield: high
- Evidence:
  - WEB-AUTH-01: password sent unencoded in URL; login unlocked client IP for 4 h behind NAT
  - up#1245 2.2: random 128-bit HttpOnly SameSite cookie replaces IP-keyed session
  - NET-08: no lockout or delay, non-constant-time compare, JS login does not URL-encode
  - CA-WEBAUTH: password optional, in URL query, 10 slots without LRU, no mutex on session table
  - WEB-PWD-01: password change drops the old session, rejected change does not
  - web login accepted residual (101): sniffer steals cookie, LAN client can lock login with 5 bad attempts/min
- Draft:
  - **The session credential is a random token, never the network address:** an IP-keyed table logs every device behind one NAT in (4 h), spoofable and shared; a password in the GET line lands in browser history, proxy logs, serial echo and the heap. The fix pattern: nonce challenge plus HMAC-SHA256 (the node never receives the password), a random 128-bit cookie (HttpOnly, SameSite), LRU eviction, expiry with wrap-safe time, throttle of 5 failures per 60 s (unknown nonce counts, malformed does not), legacy plaintext route answers 403. *Check:* no secret in a URL or request line; the session id is unguessable and not derived from a client address; a password change or clear ends sessions, a rejected change does not; session table access is locked; the throttle itself is not a LAN lockout tool (accepted residual: plain HTTP means a sniffer can steal the cookie, which is recorded; TLS is needed). `crypto.subtle` is unavailable on non-secure origins, so JS needs its own SHA-256.

### D2-27 Weak legacy path left beside the strong authentication
- Home: §9.2 Missing Authentication and Authorization
- Status: new
- Rows: 5 | Yield: high
- Evidence:
  - audit#51: HMAC check had a `memcmp` plaintext-bypass shortcut, making the HMAC ineffective
  - PR 1102 net console (33): plaintext password branch before HMAC compare; password logged
  - 14 (changelog): legacy plaintext-comparison fallback in authentication removed
  - up#1102 1.16 D1/D2/D5: plaintext bypass, unmasked log, no upper bound on frame length
  - RM1 MAC design (328): precedent of a silent fallback to a legacy scheme (CVE-2025-53627)
- Draft:
  - **Downgrade by fallback:** a challenge-response was added but the old `memcmp(password)` branch was left in front of it, so the strong scheme was optional for the attacker. *Check:* grep every auth function for a second compare path ("legacy", "plaintext", "if password == ..."); the old path is removed or returns 403; a negative test sends the plaintext form and expects refusal; a version or capability field never lets the peer choose the weaker scheme.

### D2-28 HMAC, nonce and compare handling: random source, single use, constant time
- Home: §11.2 Weak or Missing Random Number Generation (extends)
- Status: extends (§11.2 names `rand()`; missing: RNG failure that goes unnoticed, nonce single use, truncated compare)
- Rows: 3 | Yield: high
- Evidence:
  - web login nonce / RNG (102): fallback to `micros()` on nRF52 would make nonces predictable
  - WEB-AUTH-01 test_web_auth: nonce single use even on failed attempt; failing RNG neither issues nonce nor session
  - RM-01 hmac_sha256.h: pinned to FIPS 180-4 and RFC 4231 vectors, constant-time compare
- Draft:
  - **A failing random source must fail closed:** the platform RNG wrapper returns bool on one platform and cannot fail on another, callers discard it, and a fallback to `micros()` makes nonces predictable. *Check:* the RNG result is checked at every caller on every platform and a failure refuses to issue the nonce or session; a nonce is single use even when the attempt fails and expires with wrap-safe arithmetic; the compare is constant-time over the full length and a test proves a truncated compare does not pass (only the last hex char differs); own SHA-256/HMAC are pinned to published vectors, split at every boundary, and wipe context on final; secret compare via `memcmp` on a secret is a finding (the project has 147 `memcmp(` sites at census to triage).
- Grep: `grep -rnE 'memcmp\(|strcmp\(' src | grep -iE 'pass|pwd|tag|mac|hash'` (triage by hand)

### D2-29 Self-inflicted lockout fed by silent rejects
- Home: NEW SECTION "7.5 Signed Remote Commands: Lockout, Replay and Key Sharing" (place after §7.4)
- Status: new
- Rows: 17 | Yield: high
- Evidence:
  - rm-protocol-2: rejects silent on air, GUI retries cause self-inflicted lockout of 5 min
  - a262b304: one global lockout; junk under other calls locked the operator out
  - 063ea819: valid-tag frame with stale counter counted, reordered frames locked target in 70 s
  - RM-D: unauthenticated rejects count toward lockout, three junk DMs per 5 min keep it unavailable
  - CR-01: lockout keyed on claimed sender, 6-slot table, 7+ rotating callsigns never lock
  - F5-8: per-recv timeout, one idle connection dribbling a byte per 29 s blocks the console about 34 min
- Draft:
  - **Lockout accounting is a design with three constraints:** (1) count only what is a key-guess signal (wrong tag), not stale counters, reordered frames, blocked-but-valid commands or relayed copies of an executed frame; (2) key by proven identity, not a claimed callsign (a table of 6 claimed senders is evicted by rotation, a global state is a DoS tool); (3) the receiver rejects silently, so the sender cannot tell a lost frame from a lockout and its retry budget must model the receiver's window (at most 2 unanswered sends per target per window, 10 after a verified reply, ladder longer than reject window + 60 s, `static_assert`). Not counting unauthenticated rejects at all removes the brute-force limit on a 64-bit tag, so the trade-off is recorded (RM-D, accepted). *Check:* simulate sender policy against the real receiver in virtual time; every reject class has a counted/uncounted decision in a table with a test; lockout timers use `(uint32_t)(now - t)` across wrap; the lockout cannot survive half a `millis()` turn untouched.
  - **Single-slot network logins:** a login slot held by a silent or byte-dribbling peer needs a whole-session deadline and a rule for taking the slot over (silent holder 3 s, 10 s total, generation counter) (F5-8, up#1346 1.6). Brute-force lockouts of an application link test the wrap boundary and an empty password is refused (AppLink-auth).

### D2-30 Replay window, counters and time-based schemes in signed commands
- Home: NEW SECTION "7.5 Signed Remote Commands: Lockout, Replay and Key Sharing"
- Status: extends §7.2 (§7.2 asks "what does dedup check"; missing: sync frames outside the counter, replay amplification, counter persistence, reboot with lost cache)
- Rows: 7 | Yield: high
- Evidence:
  - de6a7caa: sync carries ctr 0 and skips replay check, captured sync verified forever
  - RM-amp: sniffed authentic sync re-injected with fresh msg ids earns one reply per copy
  - RM1 relay copies (298): after reboot a relayed copy of an executed command counts as replay reject
  - RM1 (319): strictly increasing counter, client must persist before sending
  - adr-totp-remote-led (344): TOTP code authenticates time not the command, NACKs amplify
  - remote admin design (291): TOTP rejected, needs trusted clock, 6-digit guessable
- Draft:
  - **Every frame type needs a replay rule, including the exempt ones:** a handshake or sync frame that skips the counter is replayable forever and each replay is answered (airtime amplifier 1:1) and stamps the command rate limiter; give it its own limiter (60 s) independent of the command limiter and a silent uncounted reject. A time-based code authenticates the time, not the command (replay within the window with a different command, needs a clock nodes may not have, wrong clock silently locks the operator out); a counter plus HMAC over the canonical command has none of those. *Check:* list every frame type of the protocol with its replay rule; a counter is persisted before the command executes and before it is sent; the high-water mark and reply cache survive reboot or the reboot case is a tested non-counted reject; relayed copies of one command (same command on server and RF) execute once.

### D2-31 One secret reused across surfaces, weak derivation, key class missing from the threat record
- Home: NEW SECTION "7.5 Signed Remote Commands: Lockout, Replay and Key Sharing"
- Status: new
- Rows: 3 | Yield: medium
- Evidence:
  - RM-D1: one key shared by net console, KISS challenge and RM1; unsalted single SHA-256
  - RX-09: key is unsalted SHA-256(password), 64-bit tag, cleartext command, offline guessing
  - rm-protocol-12: saved derived keys are a new secret class absent from the ADR; `--passwd none` opens console and KISS
- Draft:
  - **Key hygiene:** one `node_passwd` serving console, KISS challenge, RM1 and `{MCP}` means a weak password falls to offline search from one sniffed frame (unsalted hash, 64-bit tag, cleartext command) and one leak opens every surface; a truncated HMAC works only with a shared secret, so every verifier can forge. *Check:* inventory every secret and every derived key stored (new secret classes must reach the threat record); one key per purpose; salt or a slow KDF if the secret is a human password; document what an eavesdropper gets from one frame; "password none" must not silently open the console.

### D2-32 Secrets shown in diagnostics, dumps, logs, web pages or characteristics
- Home: §11.1 Credentials in Plaintext (extends)
- Status: extends (§11.1 covers storage; missing: output channels and the fail-closed mask)
- Rows: 26 | Yield: high
- Evidence:
  - SEC-DUMP-01: nRF52 `--dumpsettings` printed five secrets unmasked; fixed with line-wise mask, over-long lines fail closed
  - N-31: `--info` printed WLAN PSK, web and console passwords to the unauthenticated console port
  - audit#52 / PR 1102: password printed to serial log as plaintext
  - de18074d (QA-NET-02): BLE settings characteristic exposed four secrets; mask on read, keep stored secret on masked write
  - EXTUDP register (380): denylist by key name must hit start, middle, end, escaped, nested, overlong, fail closed
  - adr-totp-remote-led: TOTP secret shown in clear on the web page
- Draft:
  - **Enumerate every output channel of a secret, then mask by list and fail closed:** a secret reaches serial, the unauthenticated network console (which mirrors serial), BLE characteristics and app JSON, web pages, EXTUDP register queries, logs of failed WiFi connects and of the received frame, and `--dumpsettings` which streams the file raw. A first fix masked four of five secrets (`node_pwd` is a member named `node_opwd`; `bt_code` missed). Masking by key-name pattern needs review for each new field. *Check:* one table of secret fields shared by every output path (`--info`, dump, BLE settings, EXTUDP, web); streaming masks are line-wise and an over-long or malformed line is withheld, not passed; the mask does not reveal length; a masked value written back keeps the stored secret (a round trip must not overwrite it with `***`); a test per channel plants a distinct canary and asserts it never appears, with a positive control; compare `--info` and dump outputs for the same fields. (A BLE PIN printed by design is recorded as an accepted decision, CQ-01; flag only secrets beyond it.)
  - **A debug print of a credential is a vulnerability when the console is a network port:** check what the log sink reaches (TCP console, web log ring).
- Grep: `grep -rnE 'printf.*(passwd|webpwd|node_pwd|bt_code|psk)' src`
- Flags/tools: canary test per output channel with positive control

### D2-33 Network service or export open whenever no password is configured
- Home: §9.4 Open Debug/Diagnostic Services (extends)
- Status: extends (§9.4 lists open services; missing: "empty password means open", config export, debug commands in release)
- Rows: 6 | Yield: high
- Evidence:
  - CS-03: `/config.json` returns five secrets in clear whenever `node_webpwd` is empty
  - DOC-04-NOLOGIN: export includes WLAN, web, BLE and console passwords, two of five undocumented
  - F5-6: empty `node_passwd` (shipping default) grants immediate auth on TCP 2323; space-only password strips to empty
  - F8 (kiss port 8001): no authentication, no idle timeout, one squatting connection locks out the client
  - OI-W2: console `--wifi/--ble` must be INSTRUMENT only
- Draft:
  - **An optional password makes the whole surface open:** with the default empty password the console, the config export with cleartext secrets and the KISS/TCP port answer anyone on the network, and a password of only spaces is stripped to empty. *Check:* for each network service and export, state behaviour with an empty password in the shipped build; refuse to start the console without a password, or at least never include secrets in an export when no login exists; strip then re-check emptiness; one idle connection must not hold the single slot (idle timeout); debug and field commands are compiled only into instrument builds and verified by a string scan of the release image. Recorded exceptions (open AP, open BLE by decision) are not raised.

### D2-34 Secret residue: request copies, echoed commands and unwiped buffers
- Home: §11.1 Credentials in Plaintext
- Status: new
- Rows: 6 | Yield: medium
- Evidence:
  - WEB-WIPE-COPIES-01: handler copies freed unwiped; `/setparam/?setpwd=` leaves HMAC copies in freed heap
  - 77b655be: handlers kept by-value copies of header and decoded secrets
  - rm-pw-leaks: manual command puts `--passwd` in GET line and serial echo; unauthenticated `GET /rmsend` leaves password in `web_header`
  - RM-GUI-W2a: no error token may contain the password; canary leak test with positive control
  - test_mc_console: wrong password never echoed, `.env` syntax error must not print the line
- Draft:
  - **Wipe on every exit and keep secrets out of echoes:** request bytes (1,826 of 4,988 corpus runs left request bytes in buffers), decoded parameters and error tokens carry the password; parse in place from spans and wipe by caller. *Check:* every handler wipes its header and decoded copies on every return path (`web_wipe_request`); no error text, log line or echo contains the secret; the leak test has a positive control (otherwise it can never fail); host tools never print the offending `.env` line, files are private and gitignored.

### D2-35 Over-the-air text rendered into HTML or hand-built JSON unescaped
- Home: §9.3 Input Validation on Web Endpoints (extends)
- Status: extends (§9.3 names XSS; missing: RF payload as the untrusted source, "authenticated page" amplification, lint over every print site, JSON built by printf)
- Rows: 11 | Yield: high
- Evidence:
  - WEB-03 / N-30(XSS): message payload, source and path printed raw, client injects via `innerHTML`
  - F5-3: credential is source IP with ACAO `*`, so injected JS is already authenticated
  - up#1208 1.1: settings and texts unescaped into HTML, mailbox buttons put callsigns into JS strings
  - C27: three endpoints built `{"%s":"%s"}` from query strings; 13 BLE builders clamped raw bytes mid-string
  - test_web_escape_lint: lint scans every page print call
  - up#1115 1.1: `encodeURI` instead of `encodeURIComponent` broke queries with `&`, `#`, `+`
- Draft:
  - **Any mesh sender can run script in the operator's browser:** received texts, callsigns, paths, `node_name`, `atxt` (writable over the air), RX log ring, neighbour callsigns and mailbox src/dst were printed into pages; the page session reaches `/config.json` with secrets, so one RF frame is a takeover chain. The "web shows only local data" exception is void once received packets are rendered. *Check:* every print site that takes a field from a frame or setting goes through one escape helper (HTML text, attribute, JS string, URL component); a lint (`test_web_escape_lint`) scans every page print call and every bypass shape that a reviewer found stays a must-stay-red test; hand-built JSON uses one escaper or `serializeJson` to the client, never `printf("{\"%s\":\"%s\"}")`; HTML `maxlength` equals the server limit in bytes.

### D2-36 Received text re-parsed as a format string
- Home: §4.2 Format String Vulnerabilities (M2)
- Status: covered
- Rows: 8
- Evidence:
  - SEC-02 (several rows): `Serial.printf(temp)` re-parses substituted payload, `%s%n` over the air
  - up#1102 1.1: remote format-string injection, fixed with `Serial.printf("%s", temp)`
  - H-05 / C-07: format strings are literals, a second emit of a formatted buffer re-parses `%`
  - SEC-02 (formal note): found retroactively by `-Wformat=2`; the fix introduced N-18 (malloc per log line starved BLE mbufs), so use `Serial.write(buf, len)` on hot paths

### D2-37 Update chain: unauthenticated trigger, unsigned image, erase before validate, publish before verify
- Home: §10 OTA Update Security (extends §10.1, §10.3)
- Status: extends (§10.1 has signature; missing: image identity checks, trigger paths in web/BLE, CI inputs and publish order, fail-closed completion)
- Rows: 8 | Yield: high
- Evidence:
  - F5-13: OTA unauthenticated, unsigned, plain HTTP, AP forced by deauth, only 0xE9 magic and optional MD5
  - AU-R-02/03: `otaupdate` outside the upd* guard, `/ota/start` is a GET state change, `mode=fs` overwrites SPIFFS
  - AU-R-06/07: no signature (TLS plus API digest only), CI floating inputs, any `v*` tag publishes
  - AU-INTEGRITY: no secure boot or signature, sha256 from release JSON, CDN download may run unverified
  - SB-06: verify gate (non-app file, wrong chip refusal) entangled with unrelated hunks
  - D14: source pin keeps `AU_AUTO_INSTALL` at 0 with `#error` guard
- Draft:
  - **Update chain review order:** (1) who can trigger (web, BLE, serial, DFU, a forced AP): a Nordic DFU service unauthenticated lets anyone in range flash the node (NRF-BLEDFU, accepted risk documented); (2) is the image identified (board marker, chip, magic, hash mandatory, not optional and client-supplied); (3) is the bytes-to-flash path validated before the boot pointer moves (Update.end moved the boot pointer before the identity check; upload abort reached the completion handler); (4) rollback and crash counter; (5) the CI that publishes: pinned inputs, assets verified before publish, tag rules. (Notes from review-dir-2 also record erase-before-validate and no rollback, AU-R-01, AU-R-08.) *Check:* each step above has an answer or a recorded decision; completion handlers fail closed; auto-install stays fenced off at compile time (`#error`) until verified; GET must not change state.

### D2-38 TLS client verification silently weakened
- Home: NEW SECTION "10.4 TLS Client Verification" (place after §10.3)
- Status: new
- Rows: 9 | Yield: high
- Evidence:
  - mbedtls#1 / MBED-1: `CONFIG_MBEDTLS_HAVE_TIME_DATE` off, expiry checks stubbed to 0, expired certs accepted
  - IDF-7 / mbedtls-defaults: TLS 1.0, RSA kx, CBC allowed by library defaults
  - 878ebef4-B: copied `ssl_client` returned stale success on failed certificate verify
  - 9696a3ba-tls: verify callback with date floor, min TLS 1.2, no retry on date failure
  - up#1334 / up#1346 1.7: prebuilt library never checked validity dates, version followed defaults
- Draft:
  - **Check what the compiled library no longer does:** a security feature compiled out by a config macro (time and date support, bonding) turns a check into a no-op without a warning; a copied client keeps library defaults (TLS 1.0, RSA key exchange) and can return success after a failed verify. *Check:* read the effective sdkconfig of the prebuilt library; test that an expired certificate is refused; the minimum TLS version is set explicitly; the verify callback uses max(node UTC, build epoch floor) so a stale RTC cannot accept expired certs, and gate TLS on time sync; a failed verify returns failure (negative test with a bad certificate); a date failure must not trigger bundle retry. Verify image identity by hash and signature in addition to TLS (see D2-37).

### D2-39 Restore, import or another surface flips a security or production-locked setting
- Home: §9.2 Missing Authentication and Authorization (new bullet; see also §16.1)
- Status: new
- Rows: 3 | Yield: medium
- Evidence:
  - test_prod_lock: before the lock, console, BLE, web, config import, boot load and nRF52 BLE blob could change protocol-tuning settings
  - test_command_toggles: prod lock gate precedes toggle apply; nRF52 BLE blob apply path stays removed
  - QA-NET-02: round trip must not overwrite stored secret with the mask
- Draft:
  - **The command gate is not the only door to settings:** RF `{SET}`, JSON import, the BLE settings blob, boot load and a web page write the same struct. A lock or clamp applied in the command handler is bypassed. *Check:* apply the lock and the clamp at the storage boundary (one normaliser per surface plus a per-surface regression test); a restore or import can never flip a security setting (remote-management enable, strict mode, auto-update mode, passwords); a masked secret on import keeps the stored value; a bit above the import range (clamp at 65535) must not turn into "all flags on" after a downgrade.

# Part 2: Top patterns

**1. A relay that re-encodes a full-size frame cuts the payload and nobody sees it. (WIRE-01/02, up#1348, field-reported)**
Relay clamp 253 dropped the end marker of a 254-byte frame, the encoder clamp at 245 cut the payload tail before the trailer on every hop that appended `,<CALL>` (up to 10 B), and a gateway re-encode and a 36-byte DATA header cut server frames over 219 B; each cut was re-checksummed, so the receiver could not tell, and the sender had accepted text that no longer fit after four hops. *Check:* list every decode-then-re-encode site, compute the maximum growth, and require `fits` before encoding; relays skip with a logged `toolong` reason, the sender reserves 10 B per hop and refuses with a visible error; pin origin, +1 and +4 hop bytes with goldens before touching any clamp. → §14.6 (D2-03, D2-02)

**2. The limit that is checked is not the limit that applies. (C03/C04, UP-05)**
Builders tested 298, the real clamp was 245, a one-byte length wrapped at 253, and a `FWDATE` format change pushed the I register to 247 chars so apps lost the node identity for a day; the guard was present, reviewed and never fired. *Check:* one named constant for the effective limit; worst-case document test per builder plus a control case with the old bound; every new key states its worst-case bytes. → §14.6 (D2-01)

**3. Authentication that is not a comparison. (SEC-01 / F5-1, RX-01)**
The RF remote-GPIO password check is character-set membership: five spaces pass on every node (the secret is stored space-padded), an empty or NUL secret leaves the allow flag untouched, and a second gate is derived from the attacker's own `msg_id`. *Check:* deny default, reject empty/blank received secrets before the compare, `memcmp` over the full length, test table of empty, spaces, NUL, prefix and padded values; fail closed on every missing dependency. → §7.3 (D2-20, with M1)

**4. An identifier is not an authenticator. (F5-5, RX-10, m7)**
`msg_id` is MAC plus counter and unauthenticated: a forged ACK cancels retransmission and shows false delivery, pre-injected future ids make neighbours drop the victim's real messages, HN reports edit the topology before dedup, and spoofed probe sources reflect replies at a third party. *Check:* for each decision driven by a received identifier ask what forging it buys; bind ack and dedup to source plus destination; floor and budget replies to unauthenticated probes; refresh liveness only on frames that prove the peer. → §7.3 (D2-21, D2-22)

**5. Silent rejects plus a lockout counter lock the legitimate operator out. (rm-protocol-2, a262b304, 063ea819)**
Wrong key, stale counter and reordered frames counted toward a 3-in-90 s lock of 5 min; rejects are silent on air, so the GUI retried and locked its own target; one global state let junk under other callsigns lock the operator; a claimed-sender table of 6 never locked against rotating callsigns. *Check:* table of reject classes with a counted/uncounted decision, key by proven identity, sender policy simulated against the real receiver in virtual time with wrap-safe timers. → §7.5 (D2-29)

**6. Secrets leave through the output you did not mask. (SEC-DUMP-01, N-31, QA-NET-02)**
`--info` printed the WLAN PSK and passwords to an unauthenticated console port, the nRF52 `--dumpsettings` streamed five secrets raw (the first fix masked four), the BLE settings characteristic exposed them and accepted a write-back of the mask. *Check:* one secret table for all channels (serial, network console, BLE JSON, web, EXTUDP register, logs), line-wise fail-closed masking, mask on read and keep-stored on masked write, a canary test per channel with a positive control. → §11.1 (D2-32, D2-34)

**7. A guard that covers some actions only is no guard. (AUUX-W1xmc, NET-03, NET-01)**
The first review approved the `manualcommand` gate; a second found about 40 other `/setparam` names reaching `commandAction()`, `otaupdate` and `reboot` outside the `upd*` guard, the guard defaulting to off, and a guard that scanned ASCII `--` while the executor folded look-alike dashes. *Check:* enumerate every call site of the sensitive function and test each route with and without the credential; share the normaliser between guard and executor; read shipped build defaults of every security switch. → §9.2 (D2-23, D2-24)

**8. TLS and update chain weakened without a warning. (MBED-1, IDF-7, AU-INTEGRITY)**
The prebuilt mbedTLS had time and date support compiled out, so expired certificates were accepted for firmware download; library defaults allowed TLS 1.0; a copied client returned success after a failed verify; the image is checked only by a hash from the release JSON. *Check:* read the effective library config, test an expired and a wrong-chain certificate, set the minimum TLS version explicitly, gate on time sync, identify the image by board marker and hash, and keep auto-install fenced at compile time. → §10.4 (D2-38, D2-37)

# Part 3: Proposed new sections

- **14.6 Wire Format, Byte Budgets and Frame Compatibility** (after §14.5). Scope: frame layout, nested length limits, relay and gateway growth, encodings, encoder/decoder symmetry, compatibility with old nodes, frozen quirks, golden vectors. P-ids: D2-01, D2-02, D2-03, D2-04, D2-06, D2-07, D2-08, D2-09, D2-10, D2-12, D2-13, D2-15, D2-16, D2-17, D2-18, D2-19 (D2-05 stays in §14.2, D2-11 in §20.2, D2-14 in §19.4, with cross-references). Intro: "A LoRa frame crosses several length limits and several implementations, old and new, and the bug is usually the limit that was checked instead of the one that applies, or the node that re-encodes what it should have forwarded. Audit each frame by its worst case, its oldest relay and an independent byte-exact vector."
- **7.5 Signed Remote Commands: Lockout, Replay and Key Sharing** (after §7.4). Scope: authenticated remote management over a lossy broadcast medium: reject accounting, replay and sync rules, key sharing. P-ids: D2-29, D2-30, D2-31. Intro: "A remote command over a mesh is rejected silently, relayed in copies and replayed from a sniffed capture. Check what counts as a failure, who is locked out, and what a captured frame still does."
- **10.4 TLS Client Verification** (after §10.3). Scope: certificate validity, minimum version, verify callback, library config compiled out. P-ids: D2-38. Intro: "A TLS client is only as strict as its compiled library. Read the effective config and prove with a bad certificate that the check can fail."

# Part 4: Unassigned

- 7 CA-OPENAP (from: archive-defects-1): recorded exception (open access point, safeboot AP); not raised.
- 8 CA-BLE (from: archive-defects-1): recorded exception (open BLE, PIN 000000, BLE compatibility); structural dispatch-ordering part is in D2-23.
- 14 audit#19-22 (from: archive-defects-2): recorded exception (amateur radio, open BLE/web by decision).
- 22 tag-clash (from: archive-defects-2): release process, upstream tag name clash; not D2.
- 79 AppLink-W2 (from: campaigns-1): session ownership reset by BLE callbacks; state machine topic.
- 84 BULK-A2-kiss (from: campaigns-1): rate-limit budget semantics (wait 0, retry key); belongs to mesh/flow-control topic.
- 117 WF-01 web flasher (from: catalogue): tool parses env from info string; tagged MEM-OOB but is a host-tool matching bug, id WF-01 collides with the BLE WF-01 rows (spot-check).
- 130 gwflood replay (from: changelog): bench workflow, replay of third-party source path; process topic.
- 188 DEF-GWLINK (from: gitlog-2): INTERLINK attribution, mesh topic.
- 211 up#1304 (from: issues-2): RM reply dropped when ring is full of ACKs; TX ring topic.
- 272 WEB-GRID-01 (from: release): tagged SEC but is a layout fix, cause not stated; wrong tag likely.
- 275 TRACK-ON-UNKNOWN (from: release): production gateway lines not traceable, cause open; no mechanism.
- 311 external-radio TX_RESULT (from: rest-1): delivery-stage semantics, mesh/state topic.
- 381 EXTUDP register extraction (from: suites-2): testability refactor only.
- 400 test_nbr_replay (from: suites-3): differential replay harness, topology topic.
- 404 test_pos_grid_hold (from: suites-3): GPS hysteresis, not wire/security.
- 408 test_rf_pa (from: suites-3): PA configuration, platform topic.
- 409 test_rm_client_cmd (from: suites-3): pending-reply table; borders D2-29, no distinct mechanism stated.
- 433 UDP gate frame injection recipe (from: workflow-notes): bench recipe.
- 434 pr-no-public-weakness (from: workflow-rules): process rule for PR text.
- 435 EXT-01 (from: workflow-rules): failed write triggers full socket teardown per frame; performance/network topic.
- Spot-check: D2-12 is partly evidenced by test rows (370, 415) rather than by defects; D2-17 rows 199, 202, 203, 204 have "cause not stated" and only support the pattern, they are not its evidence; D2-08 draws a hop-guard-wrap remark from wave-1 notes (archive-defects-1 maxhop-wrap, up#1148), those rows are not in this file; rows 5/62 and 30/62 share ids WF-01 across gatherers (same defect found by three gatherers); N-01/N-02/N-07 are "accepted/WONTFIX" by the maintainer (rows 61, 110, 124, 317): kept as class evidence, flagged accepted in the drafts.

# Part 5: Coverage ledger

rows in topic file: 432; assigned: 411; unassigned: 21; patterns: 39 (new 26, extends 12, covered 1)
