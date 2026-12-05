# A1 memory safety: out-of-bounds, lifetime, uninitialised data, stack

Source: /tmp/audit-research/w2/A1-memory-safety.rows.md (424 primary, 189 secondary rows). A row can sit under more than one pattern (cross-listed); the `Rows` count of a pattern counts every row listed under it, the ledger counts unique rows. Census rows (from `census-*`) are live-code observations, marked "census".

## Part 1: patterns

### A1-01 Loop or gate bound is not the write index or the real destination capacity

- Home: §4.1 sprintf Without Bounds Checking / §4.3 Unbounded Input from External Interfaces (M8 lives only in the Highest-Yield block)
- Status: extends (§4.3 has no entry for decoupled loop counters, for a size gate that admits more than the destination holds, or for a zero-fill loop whose start index is biased by the packet length)
- Rows: 20 | Yield: high
- Evidence:
  - SEC-04 (loop counted by unused `iu` while source and destination cursors jump; writes 48 B past `msg_text_checked[200]`; also F3-5, up#1102 1.7)
  - N-03 (CONF zero-fill loop starts at `packetSize-ind`, writes up to 251 B past a 255-byte stack buffer, one RF/UDP datagram)
  - R1-06 (copy loop bounded by MAX_APRS_FRAME_SIZE 340, destination `cConcat1` is 255 B; ASan stack-buffer-overflow)
  - F3-7 (decodeAPRS gate 340 vs 255-byte buffer, FCS checked after the loop; latent because callers clamp at 255)
  - R2-04-1 (loop bounded only by `rsize`; SIGABRT stack smashing on a 340-byte frame)
  - W2-01 (audit proposed shrinking two 255 B scratch buffers to 24 B, copy loops had no per-token cap; refused)
- Draft:
  - **The loop counter, the size gate and the buffer are three different numbers:** a decode or copy loop is bounded by an iteration counter, a frame-size constant or the source length, while the destination write index advances at a different rate (multi-byte `%XX` escapes, paired bytes, header offsets). The overrun is then sized by attacker input (MeshCom SEC-04/F3-5, N-03/F3-1, F3-7/R1-06/R2-04-1). _Check:_ in every loop that writes a buffer, the condition must contain the **write index and the destination capacity** (`out + k < cap`), not a parallel counter and not an upstream constant; validate the length **before** decoding, not after; for each size gate (`MAX_FRAME`, `rsize`) grep the destination array it protects and prove `gate <= sizeof(dest)` with `static_assert`; before shrinking a scratch buffer prove a per-token cap exists (W2-01).
  - **Redundant zero-fill and index arithmetic biased by packet length:** `buf[packetSize - ind + i]` style loops are typically dead code (the buffer is already zeroed) and the first thing to overrun (N-03). _Check:_ delete the loop, or start at 0 and bound by `sizeof(buf)`.
- Grep:
  - `for\s*\([^;]*;[^;]*;[^)]*\)` then read the body for a second index (`ii`, `in`, `out`) that is not in the condition
  - `static_assert\s*\(.*sizeof` (absence next to a `MAX_*` gate is the finding)
- Flags/tools: ASan/UBSan native env with a fuzz corpus; CBMC/ESBMC on the extracted pure decoder (`cbmc/aprs`, `cbmc/url_decode` proved no OOB and found the mutations).

### A1-02 Terminator written at [len] after a read that can return the full buffer size

- Home: §4.3 Unbounded Input from External Interfaces (M9)
- Status: covered (only new evidence)
- Rows: 8
- Evidence: SEC-05/06/BUG-12 (UDP read(buf,255) then buf[255]=0); F3-9/SEC-05,06 (two UDP paths, BSS array); up#1102 1.8 (incomingPacket is unsigned char[255]); H-03 (REVIEW.md rule); C05 (read N-1 side effect: arduino-esp32 WiFiUdp keeps the unread datagram, later datagrams ignored until reboot, so flush or size the buffer to the datagram).

### A1-03 Off-by-one in loop bounds and indices (`<=` vs `<`, `i+=2` with `[i+1]`, increment before store, index -1, ring wrap start)

- Home: §19.5 Pointer Arithmetic Safety
- Status: extends (§19.5 has no boundary-condition checklist; the stride-2 scan and the "ring walk starts one slot late" classes are absent)
- Rows: 29 | Yield: high
- Evidence:
  - G02 (`ic <= MAX_MAP` over `String strMaps[5]`; sibling uses `<`; T-Deck)
  - audit#38 / CA-ISR-gps (ISR increments `pulseIndex` before storing, bound checked before increment: `pulseTimes[SAMPLE_COUNT]`)
  - BUG-12 / F3-16 (zero-scan `i+=2` reads `buf[i+1]` on odd sizes; true OOB with exact-size array, needed fixing in two copies)
  - SEC-05-nRF52 (same scan read one past an odd datagram, a poisoned byte reset `zerocount`, frame wrongly accepted; 2 of 14 cases failed on the old bound)
  - DISP-PAGE-01 (boot click makes `pagePointer=-1`, reads and writes `pageLast*[-1]`; walk stops at ring slot 5)
  - N-30 (printfdeb: leading `;` reads `uformat[in-1]` with `in==0`; `%%` handled twice)
  - up#1154 (RX log page starts one slot after the oldest line)
- Draft:
  - **Boundary arithmetic:** `<=` against an element count, increment before the bounds check, stride-2 loops that dereference `[i+1]`, `buf[idx-1]` with `idx` possibly 0, ring "oldest" start offsets and wrap values that differ between sibling functions (ring wraps to 1 in one function and 0 in its sibling, F1/K2) (MeshCom G02, audit#38, BUG-12/F3-16, SEC-05-nRF52, DISP-PAGE-01, N-30, K2, up#1154, bae97fd1 active-tab index not adjusted after an earlier tab was removed). _Check:_ for each array loop write the first and last iteration by hand; flag `<= N` where `N` is a count (`MAX_`, `_COUNT`, `_SIZE`), every `i += 2` / `i + 1` access, every `x[i-1]`, and every ISR that does `arr[idx++]`; for rings list the empty, one-element, full and wrapped states and test them with 0/1/max/max+1 boundaries; if the same loop exists on two platforms fix and test both (DRY-21).
- Grep:
  - `<=\s*(MAX|[A-Z_]*COUNT|[A-Z_]*SIZE|[A-Z_]*LEN)`
  - `\+=\s*2`
  - `\[[A-Za-z_]+\s*-\s*1\]`
  - `\[[A-Za-z_]+\+\+\]`
- Flags/tools: `-Warray-bounds`, `-fsanitize=bounds,address` on native envs, cppcheck `arrayIndexOutOfBounds` (found strMaps[5] and `dzeile[6]`, CPP-E01..E07, CPP-W02/W07).

### A1-04 Clamp or copy bound ignores the bytes already consumed (header, offset, trailer) or the end marker

- Home: §4.4 Integer Overflow in Size Calculations (extends the M7 clause "clamp reserves the header bytes")
- Status: extends (§4.4 names the clamp for a length prefix only; copy-at-offset, strncat remaining-room and "clamp too tight loses the end marker" are missing)
- Rows: 24 | Yield: high
- Evidence:
  - F3-8 (`encodeStartAPRS`: clamp 254, copy starts at `msg_buffer+6`, 5 B past every 255-byte target; also up#1338/up#1346 1.2, 9696a3ba-enc)
  - CQ2-C02a / up#1125 (`strncat(dst,src,sizeof(dst)-1)` bounds the source, not the room left; ~111 B into `strconcat[100]`)
  - WIRE-01 / 6ce07aa5-W01 (relay clamp 253 drops the 0x7E end marker of a 254-byte frame)
  - HEY-UP-01b (path cap accepts 120 chars, decoder finds `>` only up to 119; relay append leaves a stray comma)
  - WIRE-07 (36-byte DATA header prepended, ring clamp 255: every frame over 219 bytes loses trailer and FCS)
  - UDP-E3 (payload copied into `msg_buffer` before the 245-byte clamp; safe only because callers use 300 B)
- Draft:
  - **Clamp compares the wrong end of the buffer:** the bound is `sizeof(dst)` or `SIZE-1` although the write starts at `dst+6`, after a header, or after existing content; or it is `SIZE-2` although the frame needs `SIZE` bytes (MeshCom F3-8, CQ2-C02a, WIRE-01, HEY-UP-01b, WIRE-07, UDP-E3). _Check:_ for every clamp, compute `remaining = capacity - offset_of_first_write - reserved_trailer` and compare to that; `strncat` and `snprintf(dst+n, ...)` take the room **left**, never `sizeof(dst)`; the clamp must run before the copy, and a frame that does not fit is rejected and counted, not cut (`aprsFrameFits()` skip, WIRE-02), because cutting forwards a corrupt frame; add a `static_assert(HEADER + MAX_PAYLOAD <= sizeof(buf))` at the declaration.
- Grep:
  - `strncat\s*\(`
  - `memcpy\s*\(\s*\w+\s*\+\s*[0-9]+`
  - `snprintf\s*\(\s*\w+\s*\+`
- Flags/tools: `-Wstringop-overflow`, `-Wformat-truncation=2`; CBMC mutation on encoder (`enc_mut_widepath` mutation exposed F3-8).

### A1-05 Copy length taken from the wrong quantity (sizeof(dest), frame total, other array's sizeof, bytes vs pixels)

- Home: §4.3 Unbounded Input from External Interfaces (extends the memcpy bullet) and §B.3 BND-01
- Status: extends (checklist says "validate length before memcpy"; REVIEW rule H-01/C-01 "length comes from the producer, validated against the destination" is not in the checklist)
- Rows: 30 | Yield: high
- Evidence:
  - N-05 (`updateHeyPath` memcpy length is `sizeof(dest)=50`, not the source length; ~44 B of heap rebroadcast on RF)
  - CONVBUF-01 / F3-17 (APRS length `msg_len-36` instead of total; 292 B read from a 275 B ring row)
  - P11 / OPT-D11 / up#1033 (`snprintf(node_pingcall, sizeof(node_call))`, `sizeof(cset)` for `clfd`: other array's size)
  - G12 (memcmp of 64-byte `cNewPassword` against `node_passwd[15]` reads 49 B of adjacent settings)
  - G07 (`lv_disp_draw_buf_init` wants pixels, bytes passed: ~150 kB overflow if partial rendering is enabled)
  - C01 (quality condenser: nine instances of "copy bound from destination sizeof, frame total or measureJson instead of producer")
  - WF-01 (`addUdpOutBuffer` copies `len+1`, one byte past the caller payload)
- Draft:
  - **Length comes from the consumer's buffer or a neighbour, not from the producer:** the copy count is `sizeof(dest)`, the total frame length, a sibling array's `sizeof`, a unit-confused size (bytes for pixels) or `len+1` (MeshCom N-05, CONVBUF-01, F3-17, P11/OPT-D11, G12, G07, WF-01, C01/H-01). It over-reads the source (information leak onto the air) or overruns the destination. _Check:_ for every `memcpy`/`memcmp`/`snprintf` list three numbers: bytes valid in the source, bytes free in the destination, the count passed; the count must be `min(valid, free)`; grep `sizeof(` inside copies and confirm each names the array actually written; for library calls check the unit (bytes, pixels, words).
- Grep:
  - `memcpy\s*\([^;]*sizeof\s*\(`
  - `memcmp\s*\(`
  - `snprintf\s*\([^;]*sizeof\s*\(\s*\w+\s*\)` (compare the two names)
- Flags/tools: `-Wsizeof-pointer-memaccess`, `-Wsizeof-array-argument`, ASan with a differential test (frame padded with 0x00 vs 0xFF must decode identically: `test_aprs_fuzz`).

### A1-06 JSON or text document bounded by itself, not by the buffer (and by a limit larger than the effective one)

- Home: §4.1 sprintf Without Bounds Checking (extends the truncation bullet) and §14.4 MeshCom Protocol Safety
- Status: extends (§4.1 covers snprintf truncation but not `serializeJson(doc, buf, measureJson(doc))`, escaping growth or the framing budget lower than the visible check)
- Rows: 20 | Yield: high
- Evidence:
  - UP-01 (`serializeJson` bound is `measureJson(doc)+1`, not `sizeof(bleBuffer)-1`; 284 of 299 B worst case; canary test)
  - F3-18 / JSN-01 (13 BLE register builders; unterminated if exact fit; reachable from an unauthenticated LoRa peer, JSN-01b)
  - BP-07 (text full of quotes doubles on JSON escaping and overflows the datagram; `c_json 300` left 21 B)
  - FWDATE-I-REG (FWDATE string +14 chars pushed the `I` register past the 244-char effective clamp; whole object unparsable, 59 dropped registers in 9.5 h)
  - up#388 (new settings made the SN JSON exceed the max string length)
  - BUF-02 (`serializeJson` then `memcpy(msg_buffer+1,...)` with no cap, 4 sites)
- Draft:
  - **Document size passed as buffer size:** `serializeJson(doc, buf, measureJson(doc))` (or `+1`) bounds the write by the document, so a longer document overruns, and the unterminated result feeds `strlen`; escaping can double the size; a post-hoc clamp on raw bytes cuts the JSON mid-string and the phone cannot parse it (MeshCom UP-01, F3-18, JSN-01, BP-07, FWDATE-I-REG, BUF-02, up#388). _Check:_ grep `measureJson` in every `serializeJson`; the bound is `sizeof(buf)` and the return value is compared with it; the budget check uses the **effective** limit (BLE payload 244, not 298; `uint8_t blelen+2` wraps at 253); test the worst-case document (all optional keys, maximum strings, escaping-heavy text) against it; on overflow drop whole fields and keep the JSON valid (fail-soft), never cut.
- Grep:
  - `serializeJson\s*\([^;]*measureJson`
  - `measureJson\s*\(`
- Flags/tools: native canary test with a guard band after the buffer (`test_ble_json_frame`); `-Wformat-truncation` for the snprintf fallbacks.

### A1-07 Unterminated or mismatched-width strings (`strncpy` with n==sizeof, memcpy without NUL, write-then-bound)

- Home: §4.3 Unbounded Input from External Interfaces / §B.3 BND-02
- Status: extends (checklist recommends `strncpy` as the safe variant; it does not say that `strncpy(dst, src, sizeof(dst))` leaves no terminator)
- Rows: 15 | Yield: medium
- Evidence:
  - F3-22 / BUF-05 / BUF-07 (`strncpy` with n==sizeof leaves `cMH` and SSID unterminated; `buf[text_len-4]=0` then writes out of bounds)
  - neo-55 / F3-19 (`strText[iTxtPos]` written before the capacity check; 600 non-NUL bytes, `strlen` runs into BSS; fixed on one platform copy only)
  - BUF-03 (`memcpy(msg_detail, msg_text+inext, strlen-inext)` unbounded and unterminated)
  - F3-24e (`memcpy(cpasswd, cset+12, 5)` into `char[6]`, `[5]` uninitialised)
  - TM-32 (nRF52 settings loaded as a raw struct, missing NUL let `strlen`/`printf` over-read; NUL-terminate 35 fields)
  - dm-s21-F4 (callsign stored with `strncpy` 9 chars but compared over 10, 10-char callsigns never match)
- Draft:
  - **A string copy that does not guarantee the NUL:** `strncpy(d, s, sizeof d)` leaves `d` unterminated when `s` is as long as `d`; `memcpy` of a fixed width does not copy the NUL; a write-then-bound order lets the last slot hold a non-NUL; a raw settings struct read from flash has no NUL guarantee (MeshCom F3-22, BUF-05/07, neo-55/F3-19, BUF-03, F3-24e, TM-32). _Check:_ every `strncpy`/`memcpy` into a char array is followed by `d[sizeof d - 1] = 0` (or replaced by `snprintf(d, sizeof d, "%s", s)`); capacity is checked **before** the store; after loading a persisted struct sanitize every char field; store and compare use the same width constant (dm-s21-F4).
- Grep:
  - `strncpy\s*\(`
  - `str(len|cpy)\s*\(\s*\w+(Buffer|buf)\b`
- Flags/tools: `-Wstringop-truncation`, `-Wformat-overflow`, cppcheck; ASan on the native envs.

### A1-08 Unbounded `strcpy`/`strcat`/`sprintf`/`memcpy` into a fixed buffer (the BND-01/02 sweep)

- Home: §4.3 Unbounded Input from External Interfaces / §B.3 BND-01, BND-02
- Status: covered (only new evidence)
- Rows: 31
- Evidence: CA-BND01 (77+ unbounded `sprintf` incl. AT_PRINTF macro into 255 B); CA-BND03 / audit#12-18 (memcpy without validation on BLE/LoRa/UDP/Ethernet/flash paths); up#775 (strcpy/strcat sites: `node_ossid[40]` into `node_ssid[33]`, `strcpy(vmsg[100], msg)`, `msg_text[600]`); BUF-RCV (ESP32 RcvBuffer memcpy has no size clamp, nRF52 has one); BND-02 (clamp silently truncates and forwards, no log; reject instead); #358,#250,#119 (user reports: 48 emoji reboot loop, long multi-command line "stack smashing", UDP msg >= 125 chars reboot; cause not stated for two); up#1019 (vendor TinyGsm sprintf).

### A1-09 Destination smaller than the minimum or maximum formatted output (silent truncation)

- Home: §4.1 sprintf Without Bounds Checking
- Status: covered (only new evidence)
- Rows: 16
- Evidence: PR1103 / up#1103 (`cfwdate[20]` for `__DATE__ " " __TIME__` needs 21 B; found by `-Wformat-truncation`, not in default level); F3-24c/BUG-11 (`cnewMsg[10]` for a 13+ byte format); PT-01-5 (`val` 160 B vs 162 needed at maxima, last 3 chars vanish); DM4-F3 (`--mbox line[128]` overrun after weeks of counters, snprintf drops the newly added field); up#1040 (`msg_start[150]`, `/N<count>` appended last is silently cut); CA-BND02 (559+ `snprintf` sites, return never checked).

### A1-10 Length wraps or underflows before it reaches `memcpy` (narrow field, `len-N` on unsigned, `strlen()-1` on empty, signed to size_t)

- Home: §4.4 Integer Overflow in Size Calculations (M7)
- Status: extends (§4.4 has the `len-2` and `len+4` cases; the empty-string `strlen-1` index, the signed-promotion conversion at `memcpy`, the "lost frame without a log line" at `blelen+2` and the choke point trusting its caller are not listed)
- Rows: 28 | Yield: high
- Evidence:
  - N-04 / BUG-08 (`len+4` in one byte: 252..255 wraps to 0..3; consumer `blelen-4` promotes to int then size_t, `memcpy` ~SIZE_MAX; one 252..255-byte RF frame)
  - BUG-07 / F3-21 (0xA0 BLE text path: `msg_len-2` as `uint8_t` wraps 0/1 to 254/255)
  - F3-11 (`uint16` json_len 256 truncates to 0 in a byte, `blelen-1` becomes `(size_t)-1`)
  - F3-14 / QA-CMD-01 / DRY-R02 (`strlen(_owner_c)-1` on an empty argument indexes SIZE_MAX or -1; reachable over BLE without PIN)
  - UDP-NRF52-GAT (nRF52 negative memcpy length on a 3-byte "GAT" datagram plus a stale byte crashed the node)
  - NET-09 (`web_ip_passwd_time[webid]` with `webid==-1`, write before the array)
  - F3 / AUD-F3 (`addTxRingEntry` stores length in a `uint8` slot and trusts the caller; len>255 would overrun the neighbour slot)
- Draft:
  - **Length arithmetic done in a type narrower than the value, or subtracting before checking:** `uint8_t blelen = len + 4`, `txt_len = msg_len - 2`, `strlen(s) - 1`, `webid == -1` index, a `size_t` argument fed from a promoted negative `int` (MeshCom N-04/BUG-08, BUG-07, F3-11, F3-14/QA-CMD-01, NET-09, UDP-NRF52-GAT, T3-4). A wrap on the producer side makes the consumer `memcpy` gigabytes and hard-faults; reachable from one RF frame. _Check:_ for every length stored in a field, the field type holds `max_payload + header`; clamp **before** adding the header; at the consumer test `len >= header` **before** the subtraction; reject `strlen==0` before `[strlen-1]`; reject a negative index (`>= 0`) before an array write; add tests for 0, 1, header-1, max, max+1; choke points (`addTxRingEntry`) reject `len==0 || len > MAX` and log.
- Grep:
  - `\b(len|length|msg_len|blelen|json_len)\w*\s*[-+]\s*[0-9]+`
  - `strlen\s*\([^)]*\)\s*-\s*1`
  - `uint8_t\s+\w*len\w*\s*=`
- Flags/tools: `-Wconversion`, `-Wsign-conversion` on the framing files, `-fsanitize=unsigned-integer-overflow` (clang) in the native envs.

### A1-11 Parser that is never told the real received length

- Home: §4.3 Unbounded Input from External Interfaces (H8 in the Highest-Yield block) and §14.4 MeshCom Protocol Safety
- Status: extends (§4.3 says validate the width of a field; it does not say that an API taking only a pointer cannot be made safe and the length must be a parameter)
- Rows: 25 | Yield: high
- Evidence:
  - PHONE-OVERREAD-01 / 3139a4d6-phone (`readPhoneCommand` had no length parameter; 6,030 of 109,564 swept frames read past the received bytes; fix `readPhoneCommand(buf,len)` via pure `phone_frame.h`)
  - ACK-SIZE0-01 / 3139a4d6-ack (`handleACK` read `payload[0]` of a size-0 frame; both callers knew the real length and discarded it; fix pure `ackRxDecide`)
  - BUG-10 / F3-15 (12-byte `memcpy` after a type-byte-only gate; 1-byte frame reads stale RX bytes and can forge a `msg_id` that cancels an unrelated retransmit)
  - UDP-D5 / UDP-decodeAPRS (4-byte GATE datagram reads a type byte that is 0 only because the caller NUL-terminates on ESP32, stale scratch on nRF52)
  - TM-39/N-03 (CONF frame with a lying `<len>` byte writes far past a 255 B stack buffer; bounded pure parser)
  - F3-21 (no length parameter: every check trusts the attacker byte `conf_data[0]/[2]`)
- Draft:
  - **A function that parses attacker bytes takes `(ptr)` and not `(ptr, len)`:** every check then trusts a length byte inside the frame, callers that know the real length throw it away, and a fixed-offset read lands on stale buffer bytes (MeshCom PHONE-OVERREAD-01, ACK-SIZE0-01, BUG-10/F3-15, UDP-D5, TM-39/N-03, F3-21). _Check:_ grep every parser entry point (`readPhoneCommand`, `handleACK`, `decodeAPRS`, `getUDP`) and confirm a length parameter and that **no** read touches index `>= len`; gate on the minimum frame size before the first dereference (`size == 0`, `size < 12`); a short frame is dropped with a log; prove it by extracting the decision into a pure header and differential-testing it with stale vs zeroed tails (guard fill A5 vs 5A) and a bounded model checker.
- Grep:
  - `\w+\s*\(\s*(const\s+)?(uint8_t|unsigned char|char)\s*\*\s*\w+\s*\)` (parser prototypes without a length)
  - `payload\[0\]|conf_data\[[0-9]\]` before any size check
- Flags/tools: CBMC harness per parser (`cbmc/ack_rx`, `cbmc/phone_frame`, `cbmc/conf_frame`, `cbmc/udp_frame`) with a mutation that drops the check; ASan fuzz of the pure core.

### A1-12 Fixed-offset, TLV, option or compression-pointer walk without proving the whole field fits (first-byte check only)

- Home: §4.3 Unbounded Input from External Interfaces (H8) / §14.4 MeshCom Protocol Safety / §24.2 Library-Specific Issues
- Status: extends (H8 covers the position field; the library parsers (mDNS, lwIP ND6, DHCP server option walk, mbedTLS counter offset) and the offset-derived-from-wrong-flag variants are not in §24.2)
- Rows: 34 | Yield: high
- Evidence:
  - BUG-13 / F3-24d (trailer and FCS read at fixed offsets; `bPayloadEndOk` proves a NUL exists, not that 4 bytes remain within `rsize`)
  - lwip#8 (nd6 option length 0 passes `p->len >= hdr + (length<<3)` then a 6-byte MEMCPY reads past the data)
  - lwip#9 (mDNS compression pointer as last packet byte: second pointer byte read unchecked)
  - lwip#7 (mDNS TXT item without `=` skips the next length byte; parse pass yields more items than the count pass allocated, heap overflow)
  - DS-02 / IDF-2 (ESP-IDF DHCP server option walker reads past the buffer, GHSA-g764-gwc3-75m5)
  - PT-01-1/2/3 (position, MHeard and `<VT>` decoders: any byte accepted as hemisphere; NUL padding read into the date field)
  - 304414f1-rej / DM-18 (`:rej` without `:ack` takes the id from the wrong offset)
- Draft:
  - **Walk without remaining-length proof:** each step of a TLV, option, address or pointer walk must check `remaining >= header + declared_len` for the field it is about to read, including the zero-length and last-byte cases (MeshCom BUG-13, PT-01, KISS address walk F11, offset errors 304414f1/DM-18; vendor libs lwip#7/#8/#9, DS-02, mbedtls#8 `nc_off` unchecked as index). The pass that counts items and the pass that stores them must agree (lwip#7). _Check:_ for every parser write `remaining` after each field and assert it never goes negative; test lengths 0, 1, exactly-fits, one-over and a record that ends mid-field; for pinned vendor libraries (IDF 4.4.7 mdns/dhcpserver, nd6, mbedtls port code) grep the released advisories and check the pinned version for the same walks.
- Grep:
  - `\bp\s*\+=\s*[0-9]+`
  - `MEMCPY\s*\(|memcpy\s*\(.*\+\s*[0-9]+`
  - `data_ptr|start\[index\+\+\]`
- Flags/tools: CBMC/ESBMC over the extracted walker; mutation tests that remove the length check; ESP-IDF advisory list per pinned version.

### A1-13 Stack array or VLA sized by an untrusted length

- Home: §4.3 Unbounded Input from External Interfaces (VLA bullet) / §2.3 Stack Overflow in FreeRTOS Tasks
- Status: covered (only new evidence)
- Rows: 16
- Evidence: SEC-03 / F3-4 / F3-6 (BLE 0x55 and nRF CONF: `ssid_arr[ssid_len+1]`, `call_len`/`short_len` drive VLAs and memcpy offsets up to 259 into a 255 B buffer); F3-23 (BLE 0x50 VLA `call_arr[msg_payload_len+1]` uninitialised, length 0 persists stack bytes as callsign); nimble#1 / NB-VLA (`uint8_t buf[maxLen]` with default 512 on a 3072 B NimBLE host stack, unpaired peer; fork bound the characteristic to 300 B, margin unmeasured); 3139a4d6-phone / C13 (VLAs from BLE bytes removed, `-Wvla` added); also new: a bounded const-size replacement is only a mitigation until the stack headroom is measured.

### A1-14 Array index derived from an external byte or a failed lookup without a range check

- Home: §B.3 BND-03 / §4.3 Unbounded Input from External Interfaces
- Status: covered (only new evidence)
- Rows: 8
- Evidence: N-06 (web `charAt(1)-48` as index, 0xFF gives 215, 16 B written ~3.4 kB past `node_mcp17t`, then `save_settings`; CLI path had the bound, web path bypassed it); F5-4 (same, `t_io>15` reject proposed); mbedtls#8 (`nc_off` used unchecked to index `stream_block[n]`); NET-09 (`iwebid==-1` index); 32684e24 (`web_ip_passwd_time[webid]` write with unchecked webid, fixed with the guard hardening).

### A1-15 One buffer or slot, two writers (or a later writer overwrites data still in use)

- Home: §21.3 Ring Buffer Slot Reuse Safety (and §3.1 Race Conditions on Shared Data)
- Status: extends (§21.3 covers producer/consumer overlap; it lacks the multi-writer slot, the retransmit-holder slot that the ring writes over, eviction that orphans a slot, and "write the new entry before checking it is free")
- Rows: 24 | Yield: high
- Evidence:
  - N-14 / N-14-SCOPE (two writers shared the same ring slot, timer-service task and loop interleave mid-`memcpy`; eleven callers write ring slots themselves, not through `addTxRingEntry`)
  - dm-6 T2b (retransmit-holding slot sits behind `iRead`, `addTxRingEntry` writes unconditionally at `iWrite` so the parked message is overwritten after 20 enqueues)
  - N-24 (priority eviction moved the read-pointer entry; occupied slot orphaned, never-sent CRITICAL message invisible)
  - up#1337 / F2-14 (EXTUDP writer copies into the slot before checking `used`; torn or duplicated frame; full queue drops uncounted)
  - d1768680 (`lastReply[64]` overrun by a 108-char result overwrote the lockout state; dependent buffers now sized from constants with `static_assert`)
  - nbr-M1 (full table, equal ages: each unknown token evicts row 1 and overwrites the earlier token of the same frame)
  - TD-31 (T-Deck `setup_name`/`setup_comment` field padding shared and overwritten)
- Draft:
  - **Aliasing between users of one buffer:** two producers pick the same slot (index loaded three times, atomic indices are not mutual exclusion), a holder (retransmit, in-flight, parked) is not visible to the allocator and is overwritten, a victim chosen by eviction is the entry just assigned, or a buffer shared between two features is sized for one (MeshCom N-14, dm-6 T2b, N-24, F2-14/up#1337, d1768680, nbr-M1, TD-31). _Check:_ list every writer of each ring/pool (grep the index name, not only the "add" function; N-14-SCOPE found eleven direct writers); the slot is claimed (state READY/INFLIGHT/DONE) under one lock or critical section **before** the payload is written and released after; the allocator skips every held slot and the victim of an eviction is excluded from the current operation; sibling buffers that sit next to each other are sized from constants with `static_assert`; stress-test with random distinct-slot enqueues and an injected eviction.
- Grep:
  - `iWrite|iRead|toPhoneWrite|udpWrite` (every writer, not only the add function)
  - `occupied\s*=|in_use\s*=|\bused\s*=`
- Flags/tools: TLA+ models of the small lock cores (`extqueue`, `txring`, `bytefifo`: NoSharedSlot, NoSplice, SlotConsistent); native random stress test.

### A1-16 Ring or queue overrun overwrites unread data (capacity smaller than the burst or the drain interval)

- Home: §3.5 Queue Overflow and Lost Messages / §21.3 Ring Buffer Slot Reuse Safety
- Status: extends (§3.5 covers lost messages; the config-burst-versus-ring-size and UART-ring-versus-drain-interval sizing checks are missing)
- Rows: 8 | Yield: medium
- Evidence:
  - up#1147 / PRM-04 (config frames and full 12-h MHeard list written into a 20-slot command ring in one pass; read pointer unchanged, empty settings in the app after hours; ring shrink 30 to 20 moved a latent overflow into normal operation)
  - RING_BYTES_PHONECOM (ring 1024-2048 B could not hold 12 x 246 B config burst; 3072 B plus `static_assert`)
  - GPS-01 (GPS UART 256 B ring drained every 3 s while ~140 B/s arrive; sentences spliced, 1 in 256 passes the 8-bit checksum)
  - BLE-RING-1157 (command ring did not hold a whole config burst; history iterator read without ring lock)
  - test_capture_ring (modulo ring with variable record length: off-by-one risk surfaces after hours on hardware)
- Draft:
  - **Capacity versus worst-case burst:** a ring or hardware FIFO is sized for the average and overflows on a connect burst or a slow drain; the overflow wraps only the write pointer, so a consumer reads spliced or stale records (MeshCom up#1147, RING_BYTES_PHONECOM, GPS-01). _Check:_ for each ring compute `max burst bytes` (frames x size) against `capacity` and add `static_assert`; compare the producer rate with the drain interval for UART/FIFO rings (`rate x interval < buffer`); the overflow path advances the **read** pointer (drop oldest) or drops the new item and counts it; a resumable cursor replaces writing a whole list in one pass; never shrink a ring without re-running the burst case.
- Grep:
  - `RING_BYTES|MAX_RING|static_assert\s*\(.*RING`
  - `setRxBufferSize|setTxBufferSize`
- Flags/tools: native ring tests with burst, wrap and full states; drop counters exported to the status page.

### A1-17 Reused buffer keeps the tail of the previous message (stale tail)

- Home: NEW SECTION "2.6 Uninitialised Data and Stale Buffers" (place after §2.5)
- Status: new
- Rows: 32 | Yield: high
- Evidence:
  - BUG-10 / up#1306 (short frame keeps the tail of the older one in the RX copy buffer; five junk bytes with a matching message id released a TX ring slot so retransmission stopped)
  - BL-02 / 7e99ad40 (RAK RX double-buffer copy tail not zeroed after `memcpy`)
  - TXRING-CLEARSLOT-GAP / up#1102 3.15 (`clearSlotFirst` memset 256 of a 260-byte slot; last 4 bytes stale into the next use)
  - EXT-01 / 9d82ab5d (`--extudpip` without argument reads `msg_text+11` past the NUL; "EXT IP 5 t=219029" from the previous buffer content)
  - F3-24a / F3-24b (`%s` on unterminated `RcvBuffer` leaks the previous frame into the log; `memcpy` of a whole `cBuffer[60]` persists stack bytes to the SD card)
  - UDP-D5 (type byte read from shared stale scratch `RcvBuffer[0]` can run `decodeAPRS`/`sendExtern` on a stale 0x3A/0x21/0x40)
  - test_aprs_fuzz (10k real CRC-failed frames: result must be identical when padded with 0x00 vs 0xFF)
- Draft:
  - **Stale tail:** a buffer reused across messages is filled with `memcpy(buf, src, n)`; bytes beyond `n` still hold the previous message, an old log string or stack residue. Any read past the real length (a fixed-width copy, `%s` without NUL, an argument-less command reading past the terminator, a type byte at index `n`) then acts on stale data and can forge ids, relay or persist garbage (MeshCom BL-02, BUG-10, up#1306, EXT-01, F3-24a/b, UDP-D5, TXRING-CLEARSLOT-GAP). _Check:_ for every shared RX/TX/scratch buffer find the reader that is not bounded by the stored length; zero the tail after each fill or hand out `(copy, len)` and never `(ptr, len)` views into the live buffer; `clearSlot` clears `sizeof(slot)`, not a hand-written count; commands with an optional argument test `strlen(arg)` before indexing past the command literal; add the fill-differential test (decode with 0x00 padding and with 0xFF padding, results must match).
- Grep:
  - `memcpy\s*\(\s*(RcvBuffer|rxPayloadCopy|\w*[Bb]uf\w*)\s*,`
  - `memset\s*\([^;]*(\+\s*1|\+\s*[0-9])\s*\)`
  - `msg_text\s*\+\s*[0-9]+`
- Flags/tools: fill-differential fuzz (0x00 vs 0xFF), ASan with a poisoned tail, MSan on the native env where available.

### A1-18 Output parameter not written on failure (library or own code), and a by-value length that never comes back

- Home: NEW SECTION "2.6 Uninitialised Data and Stale Buffers"
- Status: new
- Rows: 10 | Yield: high
- Evidence:
  - PT-01-7 / PARSE-8 (tinyxml2 `QueryFloatText()` does not write its output on failure: empty `<VT>` telemetry formatted an uninitialised stack float and relayed it; four reports of the same defect)
  - N-29 / RX-255 (`radio.readData(buf, 255)` takes the length by value and never writes the real length back; every ESP32 receive booked 255 B, channel load 1.8-4.1x too high, ~190 B of uninitialised stack after each frame)
  - WIFI-SCAN / TM-34 (`wifi_scan_config_t config;` never memset, `home_chan_dwell_time` handed to the driver uninitialised)
- Draft:
  - **The callee did not write what the caller reads:** parse and read helpers leave the output untouched on failure (`sscanf`, `strtol` endptr, `QueryFloatText`, `readData` length, `getString` default); the caller declared the variable without an initialiser and uses it on the error path, or passes a struct with indeterminate fields to a driver (MeshCom PT-01-7/PARSE-8, N-29/RX-255, WIFI-SCAN/TM-34). _Check:_ for each call that has an output parameter look up whether it writes on failure; initialise the output before the call and check the return before use; ask the radio/chip for the real length first (`getPacketLength()`), then read; `memset`/`= {}` every config struct passed to a driver; a native test for the failure branch (empty element, short reply) with the output pre-filled with a sentinel.
- Grep:
  - `Query\w+Text\s*\(|getPacketLength|readData\s*\(`
  - `\w+_config_t\s+\w+;`
- Flags/tools: `-Wmaybe-uninitialized` (needs optimisation), cppcheck `uninitvar`, MSan/valgrind on the native env.

### A1-19 `sscanf`/parse target left uninitialised, then persisted or sent

- Home: NEW SECTION "2.6 Uninitialised Data and Stale Buffers"
- Status: new
- Rows: 14 | Yield: high
- Evidence:
  - D2-07 (about 54 numeric setters: `int iVar;` uninitialised, `--txpower abc` answered 16711680; five setters had no range check and stored the garbage; first fix `iVar=0` made junk storable since txpower 0 is in range)
  - census-B1 (79 `sscanf` sites in 10 files, 43 as bare statements; 14 judged: 3 hazardous, 3 benign, 8 fine)
  - census-B1a (`softser` clock: `unsigned int year..second;` then `MyClock.setCurrentTime(...)` from stack garbage on a short reply)
  - census-B1b (`setRTCNow(String)`: `rtc.adjust(DateTime(...))` from unchecked `sscanf`)
  - G13 / census-B1c (T-Deck `int iNewPower; sscanf(cNew,"%i",&iNewPower);` then `node_power = iNewPower`; unverified in the current tree, listed open)
  - F3-20 (~40 `sscanf` sites with unchecked results; garbage reaches pin numbers and `parm_time`)
- Draft:
  - **Parse result unchecked:** `sscanf`/`atoi`-style parsing into an uninitialised local, no check of the return count, then assignment into settings, a clock or a pin (MeshCom D2-07, census-B1a/b/c, G13, F3-20). `sscanf` leaves the target untouched on a mismatch, so stack garbage is stored, sent over BLE and persisted. _Check:_ `grep -rn sscanf src`: each site compares the return with the expected count, targets are initialised (`int v = 0`), range-checked **after** the parse, and a failed parse must not touch the destination; use one helper that writes only on success (`cmdArgInt/cmdStoreInt`, `mcParseInt`), pin the NaN-vs-range order; test with `abc`, empty and overlong arguments and with leading zeros (`%i` octal vs `%d`).
- Grep:
  - `sscanf\s*\(`
  - `grep -rnE 'sscanf' src | grep -vE '(if|=|while)\s*\(?\s*sscanf'` (bare statements, result discarded)
  - `\b(atoi|atol|atof|strtol|toInt\(\))\b`
- Flags/tools: `-Wunused-result` (not effective for `sscanf` in the pinned gcc, inferred), cppcheck `uninitvar`; native command-setter test suite.

### A1-20 Local, array, member or struct read before it is ever written

- Home: NEW SECTION "2.6 Uninitialised Data and Stale Buffers"
- Status: new
- Rows: 35 | Yield: high
- Evidence:
  - census-B2a / CPP-E04 (`char nodetype[5];` never assigned, printed once a day; cppcheck found it, still open; census-B2 counts 657 `char x[N];` without `={0}`, 1 hazardous array judged of 16)
  - F3-13 (`char msg_text[300]` uninitialised; nine of 217 command arms read at an offset past the NUL into stack garbage)
  - N-33 (four buffers `csfpegel*`, `csftemp`, `csfbatt` concatenated into the frame but never written)
  - T5-01 / CPP-E08 (`j`/`len2` uninitialised in `line_full_format` because the pad loop of the t-deck-pro twin was missing; also `if(e->code = LV_EVENT_CLICKED)`)
  - NEO-83 / neo-21 (`memcpy(node_update, ctemp, 21)` after `snprintf` filled 20 bytes: 21st byte uninitialised stack into a settings field)
  - census-B4 / CPP-W06 (class members `Clock::boAlarmValid_m`, `MatchState` six members, `BQ27220::bat_st` not initialised in constructors)
  - nbr-L2 (free-slot branch did not zero row and column of the neighbour matrix)
  - up#1277 1.8 (`lv_style_init(&tr_style)` missing)
- Draft:
  - **Never-initialised data:** scalar and array locals declared without initialiser and assigned on only some paths, class members without default member initialisers, `new T;` without `()`, reused slots without clear, copies that are one byte longer than what was formatted (MeshCom census-B2a, F3-13, N-33, T5-01, NEO-83, census-B4, nbr-L2). _Check:_ turn on `-Wall -Wextra -Werror` including `-Wuninitialized -Wmaybe-uninitialized` per environment (not only `src/`; vendored UI code hid T5-01); run cppcheck `uninitvar` and `uninitMemberVar`; give every `char buf[N]` that is read by offset `= {0}`; every member a default initialiser or constructor entry; every ring/matrix "free slot" branch clears the whole entry; `memcpy(dst, src, n)` where `src` was filled by `snprintf` uses the returned length.
- Grep:
  - `\bchar\s+\w+\[[A-Z0-9_]+\]\s*;`
  - `\bnew\s+[A-Za-z_:]+\s*;`
  - `-Wno-missing-field-initializers` in `platformio.ini`
- Flags/tools: `-Wuninitialized -Wmaybe-uninitialized -Wmissing-field-initializers`, `-ftrivial-auto-var-init=zero` (gcc >= 12; the pinned ESP32/nRF52 gcc is older, inferred), cppcheck `--enable=warning` via `pio check`.

### A1-21 Decoder scratch or parse state not reset between scans, frames or calls

- Home: NEW SECTION "2.6 Uninitialised Data and Stale Buffers"
- Status: new
- Rows: 15 | Yield: medium
- Evidence:
  - N-33 / N-34 / up#1142 / WIRE-decodeY (the `/Y=` scan did not `memset` `decode_text` and reset `ipt`, so it appended to the `/V=` digits; "/V=3/Y=1" read telemetry 31; the only loop that did not reset; found independently in four reviews)
  - R2-04-2 (`initAPRS()` never cleared `msg_source_call`: harmless as `String`, kept the previous frame's callsign after the `String` to `char[]` migration, test corpus f008)
  - MH-03 (absent optional trailing fields keep the receiver's hw/fw)
  - PT-01-2 (`mh_payload_type` overwritten on every scanned byte; a truncated record loses it to zero padding)
  - LORABYTES-pos-shortform (head-only POS leaves every field at the init value 0; an MC4 receiver shows battery 0)
- Draft:
  - **Sibling loops, one forgot the reset:** a decoder with N similar scan loops resets scratch in N-1 of them; the odd one inherits the previous key's value. A type migration (`String` to `char[]`) silently removes an implicit clear (MeshCom N-33/N-34, R2-04-2, MH-03, PT-01-2). _Check:_ list the scan loops of each decoder and confirm each starts with the same reset (diff the copies, H6); decode a frame with keys in every order and with absent keys; after changing a type check every place that relied on constructor semantics; absence of an optional field must set a defined "unknown" value, not keep the previous frame's or the receiver's own.
- Grep:
  - `memset\s*\(\s*decode_text` (compare the count with the number of scan loops)
  - `init\w*APRS\w*\s*\(`
- Flags/tools: corpus test per key combination, differential against the frozen reference decoder.

### A1-22 Persisted or blitted struct image: partial initialisation, padding, layout change, unvalidated load

- Home: NEW SECTION "2.6 Uninitialised Data and Stale Buffers" (cross-reference §16.2 NVS/Flash Persistence Safety, §19.4)
- Status: new
- Rows: 14 | Yield: high
- Evidence:
  - bce95db5-SETTINGS (own commit called `save_settings()` inside `init_flash()`'s open Preferences handle and reset about half of ESP32 settings on every boot; never reached hardware)
  - W3-STRING-BLIT (merging structs while nRF52 blits raw: ESP32-only `String` members would write a heap pointer to flash and dereference garbage on reload)
  - D1-06 (frozen `s_meshcomcompat_settings` snapshot drifted; a field added to the live struct is copied from uninitialised memory on migration; ~700 B stack local)
  - F8-2d (`getString()` without default overwrites in-class defaults with empty string on first boot, incl. `node_call`)
  - TM-32 (load paths checked marker and size, never content; nRF52 raw struct lets `strlen`/`printf` over-read; sanitize 35 char fields)
  - nRF52 BLE settings write (a `memcpy` of the whole converted scratch over `meshcom_settings` replaced the live `node_msgid` with 0 or a stale value, replaying msg_ids into neighbour dedup rings)
  - PATHBUF-52 (buffer grew 50 to 52 B per slot; old `/mhpath.dat` discarded by size check; mheard.dat of a different size loaded after MAX_MHEARD 20 to 120 corrupted the table, release_lora_trx row)
  - census-B9 (nRF52 stores a raw struct image: version field and `static_assert` on size/alignment guard it; `-Wno-missing-field-initializers` is on)
- Draft:
  - **A struct that is written to flash or copied wholesale carries more than its fields:** padding, uninitialised members, heap pointers (`String`), fields added since the writer's build, and fields owned by someone else (live counters). A load reads whatever the file contains (MeshCom bce95db5, W3-STRING-BLIT, D1-06, F8-2d, TM-32, PATHBUF-52, census-B9). _Check:_ persisted structs are POD with a version and `static_assert(sizeof)`; zero the struct before filling it; no non-trivial members (`String`) in a blitted struct; on load validate size, version, then content (range of every number, NUL of every char field) and delete a foreign or wrong-size image; a restore that overwrites a struct must keep fields that the image does not own; a layout change must bump the version and be tested with an old image.
- Grep:
  - `FLASH_STRUCT_VERSION|static_assert\s*\(\s*sizeof\s*\(\s*(meshcom_)?settings`
  - `getString\s*\(\s*"[^"]*"\s*\)` (no default argument)
- Flags/tools: `-Wpadded` review on the persisted structs; load-path fuzz with a random image; migration test from the previous release image.

### A1-23 Boot-state assumptions: retained RAM, static-init order, "last seen = 0" timestamps, sentinel values, unseeded RNG

- Home: NEW SECTION "2.6 Uninitialised Data and Stale Buffers"
- Status: new
- Rows: 8 | Yield: medium
- Evidence:
  - census-B5 (8 sites with `RTC_NOINIT_ATTR`/`RTC_DATA_ATTR`: `s_rtc`, `g_loopCrumb` with check field, `battUvloArmedMagic`; 6 judged, 0 hazardous; each validated by magic/check or initialised)
  - census-B6 (global objects with constructors: 7 judged, 0 hazardous, none reads `Serial`, `Wire` or settings at construction; u8g2 "no pins in ctor" rule TM-09)
  - census-B7 (80 file-scope `unsigned long ...timer/last... = 0`; judged 4, 0 hazardous: `millis()|1` sentinel, subtraction idiom; timers at 0 fire at the first loop pass by design)
  - MH-CLOCK (without NTP/GPS the wall clock is not valid; ageing compared entries to it, every entry looked expired, `getMheardCount()` was 0; same comparison at nine sites)
  - ADC-01 (unset GPIO sentinel 99 used as a real pin: "Pin 99 is not ADC pin!" storm)
  - ETH-04 / 708b5091 (nRF52 `randomSeed` never called, DHCP transaction id repeated every boot)
- Draft:
  - **First-use values:** retained RAM (`RTC_NOINIT_ATTR`) survives a soft reset with the previous run's content and is random after power-on; globals with constructors run in unspecified order across translation units; a timestamp of 0 or a clock that is not yet valid makes everything look old or fires at boot; a sentinel pin/value is consumed as a real one; a PRNG without seed repeats (MeshCom census-B5/B6/B7, MH-CLOCK, ADC-01, ETH-04). _Check:_ every `RTC_NOINIT_ATTR` variable carries a magic and a checksum validated on boot and is cleared on a power-on reset reason; no constructor reads another global object or hardware (`Serial`, `Wire`, settings); "last seen" variables use `(uint32_t)(millis()-t)` and an explicit "never" flag, not 0; an age computed from a wall clock first checks the clock is valid; sentinels are checked at the single place that converts them to hardware; call `randomSeed()` from a hardware source before the first `random()`.
- Grep:
  - `RTC_NOINIT_ATTR|RTC_DATA_ATTR`
  - `randomSeed\s*\(|\brandom\s*\(`
  - `=\s*99\b|\b(none|unset)\b.*=\s*(0|99|-1)`
- Flags/tools: `-Winit-self`, `-Wreorder`; a cold-boot and a soft-reset test that checks the first loop pass for spurious timers.

### A1-24 Large locals on a small task stack (nRF52 4 KB loop, 1 KB timer, NimBLE 3 KB host, ESP32 8 KB loop)

- Home: §2.3 Stack Overflow in FreeRTOS Tasks
- Status: extends (§2.3 says "large local arrays"; it has no per-platform stack table, no "same fix on one platform only" check, and no first-check rule "watermark 0 means stack, before link/ring/RF theories")
- Rows: 36 | Yield: high
- Evidence:
  - N-22 (nRF52 loop task 4 KB, `checkSerialCommand`->`sendMessage`->`sendExtern`; `uxTaskGetStackHighWaterMark` == 0; reboot 2-4 s after every own message with `--extudp on`)
  - ETH-03 (one inbound EXTUDP datagram reset the RAK, RESETREAS 0x4; `aprsMessage` ~590 B inline twice plus 381 B frame buffer exceeded 956 B headroom; earlier theories "socket never opened, unstable link" refuted)
  - extudp-stack (`sendExtern` `c_json[500]+c_tjson[500]`; deepest chain 8672 B on ESP32 vs 8192 B default; foreign-destination message reset the node 4 of 4)
  - OPT-D10 (`char msg_buffer[600]` made static on nRF52 only, ESP32 keeps it on the loop stack)
  - neo-40b (`sizeof(mheardLine)` 112 to 584 B on the 4 KB loop task; frames of 728/1184 B measured)
  - BF-W2stack (`work_webpage` frame 2536 B on RAK, 2160 B on T-Beam)
  - nimble#1 (512 B VLA on the 3072 B host-task stack per write)
  - STAB-03 (`printfdeb` 300+600 B buffers called unconditionally in NimBLE host callbacks on a lowered 3 KB host stack)
  - W2-01 (shrinking scratch buffers refused; bound first)
- Draft:
  - **Locals sized for the desktop, tasks sized for the MCU:** the nRF52 loop task is 4 KB (hard `LOOP_STACK_SZ`, later an own 8 KB task), the timer task 1 KB, the NimBLE host 3 KB, the ESP32 Arduino loop 8 KB; a single function with 500-byte arrays, a 590-byte message struct passed by value or two `char[600]` buffers on a call path leaves no headroom, and the overflow corrupts the neighbouring RAM silently with a reset seconds later (MeshCom N-22, ETH-03, extudp-stack, OPT-D10, neo-40b, BF-W2stack, STAB-03, up#809). _Check:_ make a table of every task (name, stack bytes, which callbacks run in it, e.g. `OnRxDone` runs in the 16 KB LORA task or the 1 KB timer task depending on the path); list all locals over 256 B (`-fstack-usage`, `-Wframe-larger-than=`) and move them to static/BSS or a pool, **on every platform**; a fix applied under `#ifdef NRF52_SERIES` only is a drift row (OPT-D10, D1-03); a parser that currently needs a big scratch buffer is bounded first, then shrunk (W2-01); when a node resets right after a feature is enabled, read `uxTaskGetStackHighWaterMark` first.
- Grep:
  - `char\s+\w+\[\s*[0-9]{3,}\s*\]\s*;` (inside function bodies; compare with `static`)
  - `JsonDocument|StaticJsonDocument<\s*[0-9]{3,}`
  - `xTaskCreate\w*\s*\(`
- Flags/tools: `-fstack-usage` with a per-function limit, `-Wframe-larger-than=512`, `-Wvla`, `tools/stack_budget.py`-style call-graph gate, runtime `uxTaskGetStackHighWaterMark` log.

### A1-25 Stack depth along a call chain, from a callback or an interrupt-adjacent context, is not measured

- Home: §2.3 Stack Overflow in FreeRTOS Tasks and §B.6 Stack Safety
- Status: extends (B.6 asks for `-fstack-usage` and a watermark; it does not require a worst-case chain per entry point, a margin after every addition, nor a statement of the gate's blind spots)
- Rows: 18 | Yield: high
- Evidence:
  - extudp-stack-margin (worst gateway UDP-to-LoRa path leaves 276 of 4096 B free (6.7%); N-22 was watermark 0; any few-hundred-byte addition recreates it)
  - UDP-01-STACK (inbound EXTUDP path never stack-measured on the 4 KB loop task; 424 B left)
  - N-22-DIAG (each added `printfdeb` frame costs ~900 B of the 4 KB; diagnosis took several wrong rounds before watermark and RESETREAS)
  - SB-blind (`stack_budget.py` sees direct calls only: indirect `callx*` make the total a lower bound, ISR frames approximated, a cycle stops the walk, unknown root must be a hard error)
  - L-15 (headroom of `OnRxDone` asserted without running the budget tool)
  - 93 (raw-frame dump from the radio callback needs ~900 B; fix: capture ring drained from the loop)
  - CA-STK (no stack-overflow check level 2, no watermark use, no `-fstack-usage`)
- Draft:
  - **Peak depth is the sum along the deepest chain, not the largest frame:** the chain `loop -> getExternUDP -> getExtern -> sendMessage -> sendExtern -> decodeAPRS -> printfdeb -> lwIP` crossed 8 KB only after unrelated RAM work, and a logging call in a radio callback adds ~900 B (MeshCom extudp-stack, UDP-01-STACK, N-22-DIAG, 93). _Check:_ per task compute the worst chain with a static call-graph tool and treat its result as a **lower bound** (indirect calls, ISR nesting and recursion are invisible; an unknown root must fail, never print 0 B PASS); confirm on hardware with the high-water mark under load; state the remaining margin in the PR; re-measure after every change on the path; keep print/log calls and flash writes out of the radio callback (defer to the loop); do not put recursion or `printfdeb` in an ISR-adjacent context.
- Grep:
  - `uxTaskGetStackHighWaterMark|configCHECK_FOR_STACK_OVERFLOW|vApplicationStackOverflowHook`
  - `printfdeb\s*\(` inside `OnRxDone`/callbacks
- Flags/tools: `-fstack-usage`, `-fcallgraph-info`, `configCHECK_FOR_STACK_OVERFLOW=2`, build-time stack gate in CI.

### A1-26 Stack-size or priority setting silently overridden or clamped

- Home: §2.3 Stack Overflow in FreeRTOS Tasks and §20.5 Compile-Time Configuration Drift
- Status: extends (§20.5 covers drifting constants; the "framework header redefines the macro after the command line" and "priority above configMAX_PRIORITIES clamps silently" cases are missing)
- Rows: 7 | Yield: high
- Evidence:
  - BF-loopstack / up#1157 1 (`CONFIG_ARDUINO_LOOP_STACK_SIZE` is redefined to 8192 by framework `sdkconfig.h` and wins silently; the working name is `ARDUINO_LOOP_STACK_SIZE`; verified through `getArduinoLoopTaskStackSize`)
  - up#1102 4.4 (nRF52 loop task stack 4 KB `LOOP_STACK_SZ` is not overridable)
  - tdeck-C1 (audio task created at priority 50 where `configMAX_PRIORITIES` is 25: clamped to 24, the highest in the system)
  - C-01b (library `#ifndef TASK_PRIO_NORMAL` cannot see an enum, macro 1 wins over the enum 2; LORA task same priority as loop)
- Draft:
  - **A tuning flag that compiles and is ignored:** the build accepts `-DCONFIG_X=n` but a framework header redefines it afterwards (the redefinition warning is not fatal when `-Werror` is `src/`-only); `xTaskCreate` clamps an out-of-range priority without a message; a library macro guard cannot see an enum (MeshCom BF-loopstack, tdeck-C1, C-01b). _Check:_ for every stack/priority/heap setting read the **effective** value from the built artefact at runtime and log it (`getArduinoLoopTaskStackSize()`, `uxTaskPriorityGet`), compare with the intended number in CI; grep the framework for the macro name you set and for `#define`/`#ifndef` of it; keep `-Werror` for redefinition warnings on the whole environment.
- Grep:
  - `ARDUINO_LOOP_STACK_SIZE|CONFIG_ARDUINO_LOOP_STACK_SIZE|LOOP_STACK_SZ`
  - `configMAX_PRIORITIES|TASK_PRIO_\w+`
- Flags/tools: `-Wmacro-redefined`/`-Wno-builtin-macro-redefined` off, `-Werror=cpp`; runtime assertion of the effective value.

### A1-27 Recursion without a depth cap, and call cycles a stack gate cannot bound

- Home: §2.3 Stack Overflow in FreeRTOS Tasks
- Status: extends (§2.3 lists "recursive functions reachable from tasks" without a check)
- Rows: 3 | Yield: medium
- Evidence: IDF-1 (mDNS name decompression recursion without depth cap, GHSA-7fpr-vjw5-2c86, LAN DoS without auth; patched with depth cap 8, MD-01); SB-blind / stack gate (a cycle has no static bound, the walk stops with a warning); and the VLA/`alloca` family in A1-13.
- Draft:
  - **Recursion fed by the packet:** a decompression pointer, nested structure or an option chain recursing per level lets one packet choose the stack depth (MeshCom IDF-1; vendor mdns). _Check:_ grep each recursive function (and mutual recursion, which a call-graph gate reports as a cycle); require an explicit depth parameter with a small cap or convert to a loop with a visited bound; for pinned vendor libraries (IDF 4.4.7 mdns) check the advisory list for recursion CVEs and the patched object in the link map.
- Grep:
  - `-Wstack-usage=` and the call-graph cycle report of the stack tool
- Flags/tools: `-Wstack-usage=`, `-fstack-protector-strong` (turns an overflow into a visible reset, up#250).

### A1-28 Object deleted but the slot pointer is not set to NULL (UI widgets, tabs, markers, early return after delete)

- Home: §21.1 Session/Slot Lifetime Violations (and §2.4)
- Status: extends (§21.1 covers session and TCP slots; GUI-object lifetimes, delete callbacks and "delete then early return" are missing)
- Rows: 10 | Yield: high
- Evidence:
  - G01 / up#1115 8.6 (T-Deck `add_map_point` `lv_obj_del()`s a station's objects, returns early for an off-screen station without NULLing; next refresh deletes the freed object: LoadProhibited at zoom-out; LVGL allocator is `ps_malloc` so PSRAM is corrupted; "reboot in PSRAM heap")
  - UP-04 (upstream fixed the same `map_point` pointers with the same intent)
  - TD-22 (tab eviction delete callback: review rework found use-after-free in the delete callback, render on removal, active-index off after removal)
  - C21 (six rows: double delete after zoom, `[&]` capture of a dead frame, list bubbles not trimmed, i2s uninstall)
  - C-17 (review-fork rule: delete without NULL, dangling captures, model trim without view counterpart)
- Draft:
  - **`delete`/`lv_obj_del` without clearing the owner:** the owning array or member keeps the old pointer; any later path (early return, second refresh, destruction callback) deletes or draws it again, and on an allocator backed by PSRAM the damage appears far away (MeshCom G01, UP-04, TD-22, C21, C-17). _Check:_ every `lv_obj_del`/`delete`/`free` is followed on the same line by `ptr = NULL`, on **every** path including the early return; the object's delete callback frees its user data exactly once and no code touches the widget afterwards; model and view stay in step (trim both); for a list or tab removal adjust the active index (bae97fd1).
- Grep:
  - `lv_obj_del\s*\(|lv_obj_clean\s*\(`
  - `\bdelete\s+\w+;|\bfree\s*\(\s*\w+\s*\)\s*;` (next line must NULL it)
- Flags/tools: ASan on the native LVGL harness; poison-on-free in the LVGL allocator in the debug build.

### A1-29 Reference or pointer to a stack object escapes its frame (return by reference, async callback)

- Home: §21.4 Stack Object Escape
- Status: covered (only new evidence)
- Rows: 5
- Evidence: BUF-04 (`web_commonServer.h available()` returned a reference to a stack `WiFiClient c` cast to `CommonWebClient`; use-after-free; Ethernet branch same; fix return by value); AE-03 / up#1331 (arduino-esp32 `hostByName` hands `&aResult` of the caller's stack to lwIP; after the 15 s wait times out a late callback writes the freed stack slot; patch uses a static slot with request id, residual window documented); C21 (`onDisconnect [&]` lambda captured a dead stack frame, TM-46); WEB-WDT-risk (`CommonWebClient` created by `static_cast` from a `WiFiClient`, any added data member is UB).

### A1-30 Handle, socket or fd slot reused by another owner while a stale index is still held

- Home: §21.1 Session/Slot Lifetime Violations
- Status: extends (§21.1 covers pools you own; it lacks "the slot is owned by a hardware/library pool shared with other users", fd-number reuse and "library returns an out-of-range sentinel on exhaustion")
- Rows: 11 | Yield: high
- Evidence:
  - AppLink-sockslot / ce05f38c (a CLOSED W5100S session slot can be taken by `Ethernet.socketBegin()` for web, UDP, DHCP, NTP; AppLink then closed or wrote another user's socket; stale index survived a chip reset; fix: RAM ownership claim `alOwnsSock()` gates every chip access)
  - ETH-07 / up#1335 (`socketBegin` returns `MAX_SOCK_NUM` (8) when no socket is free, the chip has 4; callers index `state[]` unchecked; possible endless `execCmdSn` loop to WDT reset; 20 guards ported)
  - FORMAL-NETCON-FOREIGNSHUT (a holder that closed its socket but not the slot was preempted; `accept()` reused the fd number so `shutdown()` hit the new connection)
  - FORMAL-NETCON-DEADINSTALL (a preempted verified holder installed its shut-down socket as session and closed the previous good session)
  - F2-10 (`recv(s_fd)` unlocked while `authTask` closes and reassigns the fd; fd reuse may hit a UDP mesh socket)
  - F8 (shrinking the message-store slot count stranded live slots above the new count)
- Draft:
  - **A handle number is not an identity:** a file descriptor, socket index or pool slot is reissued as soon as it is freed; code that kept the number acts on the new owner (MeshCom AppLink-sockslot, FORMAL-NETCON-FOREIGNSHUT/DEADINSTALL, F2-10); a library that returns `MAX_SOCK_NUM` on exhaustion turns a later `state[s]` into an out-of-range write (ETH-07). _Check:_ hold the handle together with a generation or ownership flag and test it before every close/write/read (slot-generation guard); close and free the slot as one step under the lock; after a chip or driver reset invalidate all held indices; every call that can fail to allocate a handle is followed by `s < MAX` before the first use; on resize or shrink free or migrate the entries above the new count and count them.
- Grep:
  - `socketBegin|MAX_SOCK_NUM|\bclose\s*\(\s*s_fd|shutdown\s*\(`
  - `accept\s*\(`
- Flags/tools: TLA+ model of the slot protocol (`netconsole_was_foreignshut`, `_deadinstall` were found by the model).

### A1-31 Teardown order at a library boundary (deinit frees what the stack still references; late callbacks; ISR before the ring exists)

- Home: §21.2 Callback Dangling Reference
- Status: extends (§21.2 covers app callbacks; library host-task, deinit, ISR-before-allocation and "sync object released before the guarded work runs" are missing)
- Rows: 19 | Yield: high
- Evidence:
  - NB-04 / nimble#2 (`NimBLEDevice::deinit(clearAll)` deleted server, advertising and characteristics although `nimble_port_stop()` failed; GATT table keeps dangling callback args; next phone write crashes; fix: free only when `rc == 0`)
  - NB-06 (`nimble_port_freertos_deinit` deletes the library-global `host_task_h`; a quick deinit/init lets the old task delete the new one; S3 panic of AU-19; fix `vTaskDelete(NULL)`)
  - CDC-02 (HWCDC `begin()` enables the `SERIAL_IN_EMPTY` ISR, later `setTxBufferSize(4096)` deletes and recreates the ring: ring NULL in between; 9 of 30 port opens crashed, 0 of 80 after sizing the ring before first `begin()`)
  - tdeck-C2/C3/C5 / TM-03 (audio semaphore given right after task creation so it guards setup, not playback: `connecttoFS` frees decoder buffers under the running reader; `i2s_driver_uninstall` from the LVGL handler while the task sits in `i2s_write`)
  - up#1238 1.1 (BLE pause hit a timer with a deleted callback; classic ESP32 crashed in 2 of ~35 pauses)
  - mbedtls#4 (`mpi_mult_mpi_overlong`: if Z aliases Y the realloc frees the buffer `Ypp` still reads; no call site found)
  - up#1336 (AsyncTCP 3.2.14 use-after-free advisories in the pinned version)
- Draft:
  - **Teardown that runs while the other side is alive:** a library deinit or a driver uninstall frees objects that the host task, a GATT table, an ISR or a worker task still uses; the stop call failed or is asynchronous; a lock is released before the guarded work starts; a second init races the first teardown (MeshCom NB-04, NB-06, CDC-02, tdeck-C2/C3/C5, up#1238). _Check:_ for every `deinit/stop/uninstall/vTaskDelete` ask: has the consumer really stopped (return value checked, join/handshake, not a delay), who else holds a pointer, can an ISR fire between the free and the re-allocation (allocate before enabling the interrupt, once-flag for a second `begin()`); a task ends itself with `vTaskDelete(NULL)`; a semaphore is taken for the whole playback or I/O, not for the setup; for vendored libraries run the pinned version against the advisory list and keep the patch in a version-gated script with a regression test.
- Grep:
  - `deinit\s*\(|nimble_port_stop|vTaskDelete\s*\(|i2s_driver_uninstall|setTxBufferSize`
  - `xSemaphoreGive\s*\(` directly after `xTaskCreate`
- Flags/tools: native/host harness for the teardown sequence; bench loop of 30+ open/close cycles with a pass criterion (0 of 80).

### A1-32 Library or callee failure ignored: NULL source with a live length, capacity raised before realloc, result of a prepend dropped, allocation not checked

- Home: §2.5 Null Pointer Dereference (and §21)
- Status: extends (§2.5 says check `malloc` NULL; it lacks "length from one object and data from a copy that can fail" and "bookkeeping updated before the operation succeeded")
- Rows: 25 | Yield: high
- Evidence:
  - NIMBLE-F1-01 / NB-F1 / acc07d31-F1 (`onWrite` takes the length from the live value but the data from a heap copy; failed copy gives NULL source with live length, `memcpy(item, NULL, n)` faulted in the host task; fix `bleItemFromWrite()` takes pointer and length from one copy)
  - NB-02 (`NimBLEAttValue::append` raised `m_capacity` before `realloc` succeeded, a later append wrote past the heap block; `setValue` ran `memcmp(len)` over a 21 B block)
  - NB-01 (own patch cleared `m_attr_value[0]` without a NULL check; zero-length write also left old content readable)
  - NB-F7 / F7-nimble (result of `os_mbuf_prepend` ignored; safe only while the head mbuf has >= 9 B leading space; latent; expected-red model job)
  - ETH-07 (`socketBegin` out-of-range sentinel used as index)
  - G08/G10/G11 (unchecked `malloc` fallback after `ps_malloc` failure gives NULL to `lv_disp_draw_buf_init`)
  - NB-F8 (signed write: `malloc` unchecked and `PKTLEN-12` underflows on a short PDU; reachable only with a stored peer CSRK)
- Draft:
  - **State advanced before the operation succeeded, or two parts of one value taken from different objects:** a wrapper keeps the old length with a new (NULL) pointer, or raises capacity before `realloc` returns; a result code (`os_mbuf_prepend`, `malloc`, `ps_malloc`, `socketBegin`) is dropped (MeshCom NIMBLE-F1-01, NB-02, NB-01, F7, ETH-07, G08). _Check:_ in each library or seam that copies a value, pointer and length come from **one** snapshot; update `len/capacity/state` only after the call returned success; every allocation, `prepend`, `socketBegin` and `realloc` result is checked; write the failure case as a test (null source with non-zero length, failed realloc) or a model-checking harness (`cbmc/nimble_attvalue`, `nimble_gatts_write`: mutation reverting the fix must go red); patches to pinned vendor sources are version-gated and tested.
- Grep:
  - `= (malloc|calloc|ps_malloc|realloc)\s*\(` then a NULL test within 3 lines
  - `os_mbuf_prepend|realloc\s*\(`
- Flags/tools: CBMC with a `malloc` that may fail; `-Wnull-dereference`, `-fanalyzer` on the native envs; fault-injection of allocation failure.

### A1-33 printf-family argument mismatch (Arduino `String` passed to `%s`, wrong count or type)

- Home: §4.2 Format String Vulnerabilities
- Status: extends (§4.2 covers format-string injection; argument/specifier mismatch as undefined behaviour is missing)
- Rows: 4 | Yield: medium
- Evidence: up#430 (`printf %s` receives a `String` object instead of `c_str()` in loop_functions lines 442..3088 and web_functions, UB in log lines); up#438 (`printBuffer_aprs` argument list does not match the format, `char*` for `%i`, `int` for `%s`; reporter says it triggers a crash); T5-01 / 9d82ab5d (info text passed as format string, IP label missing `.c_str()`; found by compiler warnings).
- Draft:
  - **Varargs are not type checked:** a `String` object passed through `...` is copied as raw bytes and `%s` reads garbage; a count or type mismatch reads the stack (MeshCom up#430, up#438, T5-01). _Check:_ build with `-Wformat=2 -Werror=format -Wformat-security` per environment; mark custom logging functions `__attribute__((format(printf,N,M)))` so the compiler checks them; grep `printf(` with a `String` variable.
- Grep:
  - `printf\s*\(\s*[A-Za-z_]+\s*\)` (first argument a variable)
  - `\.c_str\(\)` absence next to `%s` with a `String`
- Flags/tools: `-Wformat=2 -Werror=format`, `__attribute__((format))` on `printfdeb`.

### A1-34 Pointer into a `String`/`std::string` buffer that is later modified; iterator invalidation (classic, no instance in MeshCom history)

- Home: §2.4 Use-After-Free and Double Free (Basic)
- Status: new
- Rows: 0 | Yield: medium
- Evidence: none in MeshCom history; general C/C++/embedded knowledge. Near misses: BUF-04 and WEB-WDT-risk (A1-29) are reference-lifetime defects of the same family; up#863 (`NMEAline = NMEAline + char(c)` grows without bound in the GPS loop, crash in `String::copy`; unassigned, belongs to the heap topic).
- Draft:
  - **A `c_str()`/`data()` pointer or iterator outlives the object it points into:** any non-const call on the `String` (`+=`, `concat`, assignment, `reserve`, `remove`) may reallocate and invalidate the pointer, and a temporary's `c_str()` dies at the end of the full expression (`const char* p = String(x).c_str();`). Erasing from a container while iterating invalidates iterators the same way. _Check:_ grep `c_str()` / `.data()` stored in a variable, member or passed to an asynchronous call (queue, callback, task); the owner must outlive the use and not be modified in between; copy into a fixed buffer at the boundary; in loops that call `erase`/`remove`/`push_back` use the returned iterator or index.
- Grep:
  - `=\s*\w+(\(\))?\.c_str\s*\(\s*\)\s*;` (pointer kept)
  - `String\s*\([^)]*\)\s*\.c_str\s*\(\s*\)` (temporary)
- Flags/tools: `-Wdangling-pointer` (gcc 12), clang-tidy `bugprone-dangling-handle`, ASan `detect_stack_use_after_scope`.

### A1-35 Double free, `sizeof` of a pointer as a buffer size, overlapping `memcpy`, address of a local returned (classics, no instance in MeshCom history)

- Home: §2.4 Use-After-Free and Double Free (Basic) / §19.5 Pointer Arithmetic Safety
- Status: new
- Rows: 0 | Yield: medium
- Evidence: none in MeshCom history; general C/C++/embedded knowledge. Closest rows: P11/OPT-D11/up#1033 (A1-05, `sizeof` of the wrong array) and G01 (A1-28, double delete).
- Draft:
  - **Classic slips to rule out:** `free`/`delete` twice on the same pointer (no NULL after the first, or two owners); `sizeof(p)` where `p` is a pointer parameter (gives 4 or 8, or silently the array size in one scope and the pointer size in a callee); `memcpy` with overlapping source and destination (use `memmove`); returning the address of a local array or a pointer into a temporary. _Check:_ `-Wsizeof-pointer-memaccess -Wsizeof-array-argument -Wreturn-local-addr -Wuse-after-free=3`; grep `memcpy` calls where source and destination are the same buffer at different offsets (ring compaction, in-place shifting, path append) and replace with `memmove`; every `free` is followed by `= NULL`, and ownership of each allocation is stated once.
- Grep:
  - `memcpy\s*\(\s*(\w+)\s*(\+[^,]*)?,\s*\1\b`
  - `sizeof\s*\(\s*\w+\s*\)` in a function whose parameter `\w+` is a pointer
- Flags/tools: `-Wsizeof-pointer-memaccess`, `-Wsizeof-array-argument`, `-Wreturn-local-addr`, `-Wuse-after-free`, ASan, `valgrind --tool=memcheck` on the native envs.

### A1-36 Prove memory safety of untrusted-input code by extracting a pure core and testing the boundary

- Home: §18.2 Fuzz Testing Readiness
- Status: extends (§18.2 asks for fuzz readiness; it does not describe extraction of the decision into a pure header, the fill-differential test, guard-fill proof, a bounded-model-checker harness with a mutation, or the sanitizer env)
- Rows: 37 | Yield: high
- Evidence:
  - cbmc/aprs, cbmc/ack_rx, cbmc/phone_frame, cbmc/udp_frame, cbmc/conf_frame, cbmc/url_decode (bounded model checker: no OOB read or write, NUL-terminated fields; each mutation that removes the length check goes red)
  - test_aprs_fuzz (10k real CRC-failed frames from field logs under ASan/UBSan; identical result when the buffer is padded with 0x00 vs 0xFF)
  - FORMAL-02-w1 test_phone_frame (old parser result depends on the bytes behind `len`: guard fill A5 vs 5A)
  - FORMAL-02-W7a body (request body accumulator compared for every Content-Length 0..17, caps 4/8/261/6145 incl. exact-cap under ASan)
  - R2-04 test_mc_text (all-or-nothing append/slice helpers pin exact fit, one byte over, unterminated buffer)
  - GLD-02 (a twin test stayed green when `aprs_len = msg_len-36` was mutated back: the overrun landed in zero padding; needs an ASan env)
  - 96cd34be-det (code with unbounded `memcmp`/`strlen` over variable length cannot be proven by the bounded checker; rewritten with bounded loops)
- Draft:
  - **How to prove it, not only read it:** move each parser's decision into a header with explicit `(buf, len)` and constant bounds, test it with 0/1/max/max+1 lengths, a guard band around the buffer, the **fill-differential** (0x00 vs 0xFF tail), random chunking for stream parsers, and a bounded model checker harness whose **mutation** (drop the check) must fail; run the suite under ASan/UBSan, because a test whose overrun lands in padding stays green (GLD-02). _Check:_ every parser of RF/BLE/UDP/web/flash bytes has such a core and such a test; the mutation list is part of the suite; a job that is too big for the checker is a reason to restructure the code (bounded loops, one reject path), not to skip it.
- Grep:
  - `test_\w*(fuzz|parse|frame|decode)\w*` (map each parser to its suite)
- Flags/tools: `-fsanitize=address,undefined` native env, CBMC/ESBMC harnesses with mutations, libFuzzer/AFL on the pure cores.

### A1-37 Compiler and analyser warnings that found real memory defects were off, partial or `src/`-only

- Home: §18.3 Build Warning Audit / §25.3 Compiler Warnings
- Status: extends (§18.3 audits warnings; the list of which flags caught which memory defect and the "-Werror for all code, per environment" point are missing)
- Rows: 12 | Yield: high
- Evidence:
  - FWDATE-BUF / up#1103 (`-Wformat-truncation` found `cfwdate[20]` needing 21 B; not in the default warning level)
  - BF-t5 / T5-01 (`-Wall -Wextra` on the t5 env found uninitialised `j`, `=` in a condition, format-string misuse, missing `.c_str()`; `-Werror` on afterwards)
  - census-B10 (`-Wall -Wextra -Wformat=2 -Werror` for `src/` only; `-Wno-missing-field-initializers` on; no `-ftrivial-auto-var-init`; `nodetype` passes because gcc 8 does not flag varargs; only cppcheck/`pio check` found the earlier uninitvar cases)
  - CPP-E01..E07 / F6-4 (cppcheck `bufferAccessOutOfBounds`/`arrayIndexOutOfBounds` found `snprintf(value,100,...)` on `char value[40]`; 42 more sites pass a literal bound instead of `sizeof(dst)`, invisible to the scanner)
  - CQ2-fixed (`strncat` bound wrong; new CQ2 detectors found it)
  - CA-STK (no stack-overflow check, no `-fstack-usage`)
- Draft:
  - **Turn the analysers on before reading code:** `-Wformat-truncation=2`, `-Wformat=2`, `-Wstringop-overflow`, `-Warray-bounds`, `-Wuninitialized -Wmaybe-uninitialized`, `-Wvla`, `-Wsizeof-pointer-memaccess`, `-Wframe-larger-than=`, plus cppcheck (`pio check`) and ASan/UBSan on the native envs. A warning that is only enabled for `src/` or only for one board hides the defects in vendored UI code and other environments (MeshCom FWDATE-BUF, BF-t5, census-B10, CPP-E01..E07). _Check:_ diff the warning set across every environment; `grep -c Wuninit platformio.ini` must be non-zero; a CI step fails on new warnings; list which memory defects each flag would have caught and record the result; a clean run of the compiler is not proof (gcc 8 does not flag varargs), so keep cppcheck.
- Grep:
  - `build_src_flags|build_flags` with `-Werror`
  - `Wno-\w+` (each suppression needs a reason)
- Flags/tools: as listed.

### A1-38 Buffer sizes, field widths and types restated by hand in several places

- Home: §25.2 Magic Numbers and Buffer Size Constants
- Status: extends (§25.2 asks for consistent constants; it has no check that the **effective** limit equals the visible one nor that wire offsets are witnessed by a struct)
- Rows: 22 | Yield: high
- Evidence:
  - BUF-MAGIC (wire offsets +6/+10/+36 rediscovered as magic numbers in three files, no layout witness struct)
  - F3-b (`MAX_CALL_LEN 20` and `LONGNAME_MAXLEN 20` referenced nowhere, real field is `node_call[10]`; `MAX_RING` board-dependent with no `static_assert` tying consumer arrays; 4 of 5 size-ladder branches dead)
  - neo-33 (`source_call`/`destination_call` `char[20]` one byte short, visible once GCC checked fixed width; `MC_CALL_LEN_Z` 21)
  - neo-105 (`getExtern()` reply buffer hand-computed as 163 B assuming path 9 and payload 150; now derived from `MC_PATH_LEN/MC_PAYLOAD_LEN`)
  - UP-05 / FWDATE-I-REG (visible check 298 B, effective BLE clamp 244 B; named limits needed)
  - UP-06 (callsign regex `[0-9]+` accepts 119-char callsigns that reach consumers assuming `MAX_CALL_LEN 20`)
  - PATHBUF-52 / via-path-trunc (buffer grew 50 to 52, path text cut at 51 instead of 37; silently truncated 5-callsign chain)
  - MHEARD-EXTERN (arrays re-declared by hand as `extern` with a different type or width link silently and read the wrong width)
- Draft:
  - **The same limit written in several places drifts:** the producer, consumer, storage and checker each carry their own number (bytes versus characters versus NUL, 9 vs 10 vs 20, 255 vs 340 vs 300, 298 vs 244); hand `extern` redeclarations hide a width change. The shortest one wins, silently (MeshCom BUF-MAGIC, F3-b, neo-33, neo-105, UP-05, UP-06, PATHBUF-52, MHEARD-EXTERN). _Check:_ every buffer size is a named constant derived from the protocol maxima in one header (`buffer_sizes.h`), with `static_assert`s relating storage, frame and gate constants; grep unreferenced `MAX_*` macros (dead constants are a warning sign); wire offsets are witnessed by a packed struct and `static_assert(sizeof)`; `extern` declarations come from the header that defines the object, not typed by hand (an extern-lint over all files); test the worst case at the **effective** limit.
- Grep:
  - `^\s*extern\s+\w+[^;]*\[`
  - `#define\s+MAX_\w+\s+[0-9]+`
  - `\+\s*(6|10|36)\b` near `memcpy`
- Flags/tools: `-Wodr` with LTO, extern-lint script, `static_assert` suite.

## Top patterns

**1. A loop whose bound is not the write index (M8, widened).** SEC-04: the URL-decode loop was counted by an unused `iu` while multibyte `%`-escapes advanced the source cursor by up to 12 and the destination by up to 4, the length gate ran after the loop, and 48 bytes landed past `msg_text_checked[200]`. The same shape recurs in the nRF52 CONF zero-fill (N-03, 251 bytes past a 255 B stack buffer from one UDP datagram on port 1990) and in `decodeAPRS`, where a gate of 340 admits frames into a 255-byte buffer (R1-06, ASan stack-buffer-overflow). _Check:_ the write index and the destination capacity are in every loop condition; every size gate has a `static_assert(gate <= sizeof(dest))`; validate before decoding. → §4.3 (A1-01)

**2. A length that wraps before it reaches `memcpy` (M7, widened).** `len+4` stored in a `uint8_t` wraps for 252..255 to 0..3; the consumer subtracts 4, promotes to int and converts to `size_t`, and `memcpy` copies ~SIZE_MAX bytes (N-04, hard fault from one 252..255-byte RF frame). The same family: `msg_len-2` (BUG-07), `strlen(s)-1` on an empty argument (F3-14, reachable over BLE without PIN), a `-1` array index (NET-09). _Check:_ the framing field is wider than payload plus header; clamp before adding the header; check `len >= header` before the subtraction; reject empty strings and negative indices; test 0, 1, header-1, max, max+1. → §4.4 (A1-10)

**3. A parser that is never told how many bytes arrived.** `readPhoneCommand` and `handleACK` took only a pointer and trusted length bytes inside the frame; 6,030 of 109,564 swept phone frames read past the received bytes, and a 1-byte ACK read stale RX bytes that could forge a `msg_id` and cancel an unrelated retransmission. Both callers knew the real length and discarded it. _Check:_ every parser entry takes `(ptr, len)` and gates on the minimum size before the first dereference; extract the decision into a pure header and prove it with a bounded model checker plus the 0x00/0xFF fill-differential. → §4.3 (A1-11, A1-36)

**4. Reused buffers keep the tail of the previous message.** The RX copy buffer was not cleared after the `memcpy`; five junk bytes with a matching id released a TX ring slot so a retransmission stopped (up#1306), `clearSlotFirst` cleared 256 of 260 bytes, and an argument-less `--extudpip` read past the NUL into "EXT IP 5 t=219029". _Check:_ for every shared RX/TX/scratch buffer find the reader not bounded by the stored length; zero the tail or pass `(copy, len)`; clear slots with `sizeof(slot)`; decode with 0x00 and 0xFF padding and require equal results. → new §2.6 (A1-17)

**5. `sscanf` targets left uninitialised and then persisted.** About 54 numeric setters declared `int iVar;`, `sscanf` left it untouched on a mismatch and `--txpower abc` answered 16711680 (D2-07); 43 of 79 `sscanf` sites discard the return count, and three hazardous census sites set the node clock or RTC from stack garbage. A library that does not write on failure does the same (tinyxml2 `QueryFloatText`, RadioLib `readData` length by value). _Check:_ initialise outputs, check the return count, range-check after the parse, write the destination only on success; test with `abc`, empty and overlong input. → new §2.6 (A1-19, A1-18)

**6. Large locals on a 4 KB task stack, and the same fix on one platform only.** `sendExtern` carried two 500-byte buffers under `checkSerialCommand` on the nRF52 4 KB loop task; `uxTaskGetStackHighWaterMark` read 0 and the node rebooted 2-4 s after every own message (N-22); the ESP32 8 KB loop was exceeded by the chain `getExternUDP -> sendExtern -> decodeAPRS -> printfdeb` (extudp-stack), and the 600-byte `msg_buffer` stayed on the ESP32 stack (OPT-D10). _Check:_ a per-task stack table, `-fstack-usage` and a call-graph budget with its blind spots stated, the high-water mark read first when a node resets after a feature is enabled, the fix applied on every platform. → §2.3 (A1-24, A1-25)

**7. A stack-size flag that compiles and is ignored.** `CONFIG_ARDUINO_LOOP_STACK_SIZE` is redefined to 8192 by the framework `sdkconfig.h` after the command line and wins silently; only `ARDUINO_LOOP_STACK_SIZE` works, and `-Werror` was `src/`-only so the redefinition warning was not fatal. A priority of 50 against `configMAX_PRIORITIES` 25 is clamped to 24 without a message. _Check:_ read the effective value from the built image at runtime and compare it in CI. → §2.3, §20.5 (A1-26)

**8. `delete` without NULL, and teardown while the other side is alive.** `add_map_point` deleted the LVGL objects, returned early without clearing the slots, and the next refresh deleted them again (PSRAM heap reboot; G01). `NimBLEDevice::deinit` freed the server although `nimble_port_stop()` failed and the GATT table kept dangling callback arguments (NB-04). _Check:_ every `del`/`free`/`delete` is followed by `= NULL` on every path; before a deinit confirm the consumer has stopped (return code, join) and nothing holds a pointer. → §21.1, §21.2 (A1-28, A1-31)

**9. Two parts of one value from different objects.** `onWrite` took the length from the live `NimBLEAttValue` and the data from a heap copy; a failed copy gave a NULL source with a live length and `memcpy(item, NULL, n)` faulted in the host task (NIMBLE-F1-01); `append` raised the capacity before `realloc` succeeded (NB-02). _Check:_ pointer and length from one snapshot; state advances only after success; write the failure case as a test or model-checking mutation. → §2.5 (A1-32)

## Proposed new sections

- **2.6 Uninitialised Data and Stale Buffers** (place after §2.5). Scope: values read before they are written: stale tails of reused buffers, output parameters not set on failure, `sscanf` targets, locals/members without initialiser, decoder scratch not reset, persisted struct images, boot-time state. P-ids: A1-17, A1-18, A1-19, A1-20, A1-21, A1-22, A1-23. Intro: "Uninitialised data is the memory-safety class that tests rarely see, because the stack and the RX buffer happen to hold harmless bytes. On MeshCom every hazardous instance was found by a bench oddity (`--txpower abc` answering 16711680), a corpus (CRC-failed frames padded with 0x00 vs 0xFF) or a warning, not by review; audit each variable that is read after an error path, and each buffer that is reused."
- No other new section. A1-24 to A1-27 extend §2.3; A1-28 to A1-32 extend §21 and §2.5; A1-34 and A1-35 extend §2.4.

## Unassigned

- lv_obj_functions.cpp:2922,2946 row, no id (from: archive-other-2): -> A2 (heap): HeaderEventData freed only in the event callback, leak if the widget is destroyed first
- NB-09/10 (from: formal-repo): -> security (bond deleted before identity proof, getPeerInfo wrong index); not reachable (bonding off), no memory mechanism
- 73c0bd04 (from: gitlog-2): -> A2: AU task stack larger than needed (heap budget)
- b7d4774a (from: gitlog-2): -> OTA/boot: safeboot image 112 bytes from slot limit; MEM-OOB tag looks incidental
- up#1102 (from: gitlog-2): umbrella row (82 changes), details not listed; cannot be placed
- up#863 (from: issues-2): -> A2: unbounded `String` growth in the GPS loop (heap exhaustion)
- CONFLICT-FWDATE (from: release): process row (squash replay loses history), no code mechanism; tag MEM-OOB looks wrong
- CA-webclient (from: archive-defects-1 (2nd)): web_client.stop() without resetting web_header, session table cleared by broken millis pattern; -> web/state condenser
- rm-pw-leaks (from: archive-defects-2 (2nd)): -> security (secrets left in web_header, config export); related to stale-buffer family
- MEM-03/MEM-04 (from: archive-other-2 (2nd)): -> build/A2: upstream revert on IRAM/DRAM overflow
- F7 (from: archive-other-2 (2nd)): -> build/A2: DRAM headroom gate
- ttgo_tbeam/E22 headroom row, no id (from: archive-other-2 (2nd)): -> build/A2: IRAM/DRAM headroom on T-Beam and E22
- WEB-WIPE-COPIES-01 (from: backlog-2 (2nd)): -> security (secrets left in freed handler copies); related to A1-17
- WEB-TX-01 (from: campaigns-1 (2nd)): cause unconfirmed (failure did not reappear in 60/60 loads)
- FH-heap (from: campaigns-1 (2nd)): -> A2: ring free race, AU task stack
- QRT-F5 (from: campaigns-1 (2nd)): -> queue/ring condenser: ring full by index span, -1 for three causes
- WF-01 (from: catalogue (2nd)): web flasher parser, no memory mechanism; MEM-OOB tag looks wrong
- WEB-WIPE-COPIES-01 (from: formal-repo (2nd)): -> security (request bytes left in buffers, 1,826 of 4,988 corpus runs); related to A1-17
- 77b655be (from: gitlog-1 (2nd)): -> security (decoded secrets left unwiped in by-value copies); related to A1-17
- 616850e2 (from: gitlog-1 (2nd)): -> A2: task stack landing in the biggest heap block
- f79edaed-stab04 (from: gitlog-1 (2nd)): -> A2: String copies in RX hot path (heap churn)
- b7e99ffc (from: gitlog-1 (2nd)): -> OTA: inflated length not verified, battery floor
- e34ca88b/WIFI-HEAP-01 (from: gitlog-2 (2nd)): -> A2: esp_ping session held a 3 KB task stack
- 6b1d886e/AU-07/08 (from: gitlog-2 (2nd)): -> OTA: overflow-safe bounds in staging plan
- up#802/#803 (from: gitlog-2 (2nd)): cause not stated (race plus ring alignment, PR title only)
- up#582 (from: issues-2 (2nd)): cause not stated (hang after first send; not reproducible)
- up#1325 (from: issues-2 (2nd)): -> A2: AU download heap and WDT starvation
- heap-2 (from: plans (2nd)): -> A2: FWNET task stack 12 KB, high-water mark < 3 KB
- up#1257 1.2 (from: prs-2 (2nd)): -> dedup condenser: new msg_id not entered in dedup ring
- RX_IRQ_STALE_EARLY row, no id (from: rca-2 (2nd)): -> RX gate/threshold condenser: RSSI gate unreachable; STACK/HW-BUS tags look wrong
- HARDEN-W3 (from: release (2nd)): -> A2: phone rings allocated without BLE, byte_fifo without portMUX, update task stack
- commit 5efa2171 row, no id (from: rest-2 (2nd)): -> protocol/msg-id condenser: mask clears bits 30-31 of msg_id (commit disabled)
- D2-ACK-PLAUS (from: suites-1 (2nd)): -> protocol condenser: ACK plausibility gate
- MC5-W1 test_nbr_matrix (from: suites-3 (2nd)): -> time/ring condenser: minute counter wrap in neighbour matrix aging

Rows to spot-check (assigned, but doubtful or contradictory):

- up#119 / #358,#250,#119 (from: issues-1, archive-other-2 (2nd)): UDP message >= 125 characters reboot and 48-emoji reboot loop have no stated cause; cited only as user reports under A1-08/A1-25, not as evidence.
- 61789ead/N-22 (from: gitlog-2): cause inferred from the subject line; used only as a cross-reference under A1-24.
- G12/G13 (from: archive-defects-2, archive-other-2, backlog-2, quality): fix state 'open' or 'unverified' in the older gatherers; census-B1c lists the T-Deck TX-power branch as open in the live tree; the BLE 0x50 VLA row F3-23 is marked stale by census-bus-init (code now uses `fr.u.data`), the catalogue still says OPEN.
- WF-01 (two meanings): `addUdpOutBuffer` over-read (in A1-05) and 'web flasher parseInfo' (unassigned above); same id, different defects.
- SEC-05/06 fix 'read size-1' created UDP-02 (arduino-esp32 WiFiUdp keeps a partially consumed datagram, later datagrams ignored until reboot; EthernetUDP discards the rest): quality row C05; verify before recommending `read(buf, SIZE-1)` without a flush.
- GLD-02 (quality/journal-2): a twin test stayed green after mutating the length back; claim needs an ASan env to confirm.
- Counts that differ between gatherers: sscanf sites 79 (census-B1) vs 85 (notes line on grep recipes); 14 judged. Used 79.
- NIMBLE-F1 fix statuses: F1/F2/F6/F10 patch ids differ between rows (acc07d31, 71705b36); not material to the pattern.

## Coverage ledger

rows in topic file: 613; assigned: 579; unassigned: 34; patterns: 38 (new 9, extends 23, covered 6). Pattern `Rows` counts include cross-listed rows; the ledger counts unique rows.
