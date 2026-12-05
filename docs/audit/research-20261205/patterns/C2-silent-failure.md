# C2 Silent failures: pattern draft

Source: `/tmp/audit-research/w2/C2-silent-failure.rows.md` (438 rows). Each pattern block carries a `Row-lines` field
(line numbers in the row file, compressed ranges) so the orchestrator can verify assignment. Census rows are cited as
"census" with the counts they state. Where a grep line says "re-run", the count comes from a read-only run on the
fork-dev tree on 2026-12-05 and matches the census count unless noted.

Home for every block below is NEW SECTION "Silent Failures" (place after §26) unless a block says otherwise.

---

## Part 1: patterns

### C2-01 Unchecked create, allocation or task start; NULL handle used afterwards
- Home: NEW SECTION "Silent Failures" (place after §26), subsection "Ignored return values"; absorbs the allocation lines of §2.2 and §2.5 by reference
- Status: extends (§25.1 lists "begin() not checked", not create, alloc or new)
- Rows: 13 | Yield: high
- Row-lines: 67,70-71,200,206,226,274,296,298,305-307,414
- Evidence:
  - census (xTaskCreate): T-Deck-Pro/T5 ports ignore result, `vTaskSuspend(NULL-handle)` suspends caller
  - census-heap G08/CEN-6: `ps_malloc` fails, fallback `malloc` unchecked, NULL into `lv_disp_draw_buf_init`
  - NIMBLE-F1-01: failed copy, `memcpy(item, NULL, n)` faults in host task
  - lwip#4: `mem_malloc` unchecked in DHCP parse, one DISCOVER crashes tcpip task
  - topo_ui malloc (census): `if (buf == NULL) return;` with no log, SD save skipped for good
  - nimble#6 / NB-01: own patch wrote `m_attr_value[0]` after failed calloc
- Draft:
  - **Create, allocate or start without checking the result:** `xQueueCreate`, `xTaskCreate`, `malloc`/`calloc`/`ps_malloc`, plain `new` and library constructors return NULL or a handle that is only logged inside the library; the code then uses the handle, or returns quietly so the feature is gone with no sign (MeshCom: T-Deck-Pro and T5 task creates with `vTaskSuspend(handle)`, `ps_malloc` then unchecked `malloc` fallback into the LVGL buffer init, G08, CEN-6, PTR-01/02/03, ESP32-BLE-QUEUE-CREATE, NIMBLE-F1-01, lwip#4, F3-25 failed `String` assignment relaying an empty path). *Check:* for every create/alloc site, answer three questions: is the NULL tested, does the failure branch log or count (not just `return`), and is the handle ever dereferenced or suspended before the test. On `-fno-exceptions` targets a plain `new` never returns NULL, so a later `if (!x)` is dead (CEN-7, see C2-10) and `new (std::nothrow)` is required. A JSON document whose pool allocation failed still serialises to a short object that is then sent (CEN-18, inferred from API): check `overflowed()` or `memoryUsage()` before send.
- Grep:
  - `grep -rnE '^\s*xTaskCreate[A-Za-z]*\s*\(' src` (re-run: 7 statement-form sites whose result is dropped; census: 12 non-vendor xTaskCreate, 5 of 6 judged hazardous)
  - `grep -rnE '\b(malloc|calloc|ps_malloc|ps_calloc|heap_caps_malloc)\s*\(' src` (census: 91 malloc-family sites, 22 judged, 3 hazardous)
  - `grep -rnE '\bnew [A-Za-z_]+' src | grep -v nothrow` (census: about 12 new sites, 1 uses nothrow)
  - `grep -rnE 'vTaskSuspend|vTaskDelete' src` next to each `xTaskCreate` to see handle use

### C2-02 Queue send, semaphore take or FIFO write result ignored; drop not counted
- Home: NEW SECTION "Silent Failures" (place after §26), "Ignored return values"; cross-reference §3.5 and §17.1
- Status: extends (§3.5 names `xQueueSend` return values but gives no remedy, no semaphore case)
- Rows: 13 | Yield: high
- Row-lines: 12,68-69,89,116,119-120,145,203,225,370,398,421
- Evidence:
  - BLE-QDROP-01: `xQueueSend` ignored, full 5-slot queue dropped phone frame silently
  - up#1115 4.8: ring-enqueue return discarded, typed messages vanished yet showed as sent
  - ping-ring: `addTxRingEntry` result discarded, display showed SENT for a frame never queued
  - acc07d31-F2: lost writes (no copy, queue full, queue missing) not counted
  - census (xQueueSend to bleQueue): result feeds `bleQueueOnSend(g_bleQ, ok)`, reference pattern
  - census (xSemaphoreTake): 29 sites, none runs its section on timeout; only a deliberate prime ignores result
- Draft:
  - **Result of a send, take or enqueue is the only evidence of loss and is discarded:** `xQueueSend(..., 0)` on a full queue, `xSemaphoreTake(s, timeout)` that timed out, a ring write that refused, a FIFO whose bytes were consumed before the enqueue (nRF52 BLE) all fail without effect elsewhere, so the producer reports success and the frame is gone (BLE-QDROP-01, BLE-STALE-01, up#1115 4.8, ping-ring, NB-F2). *Check:* every `xQueueSend*`, `xQueueSendFromISR`, ring-add and `xSemaphoreTake` has its result stored and either branched on or passed to a counter; a bare statement is a finding. The accepted shape is the project's own: `ok = xQueueSend(...); bleQueueOnSend(q, ok)` (counts a NULL queue too, the loop logs once per pass) and `if (!s || xSemaphoreTake(s, 0) != pdTRUE) return -1;`. A `(void)` cast on a rejecting call is acceptable only when a compensating notice exists (census: five `(void)sendMessage(...)` sites covered by the back-pressure notice, BP-01).
- Grep:
  - `grep -rnE '^\s*xQueueSend(ToBack|ToFront|FromISR)?\s*\(' src` (re-run: 0 bare statements today; the BLE sites assign `ok`)
  - `grep -rnE 'xSemaphoreTake' src` (census 29; re-run 29); inspect every one not guarded by `== pdTRUE` or `portMAX_DELAY`
  - `grep -rnE '\(void\)\s*[A-Za-z_]+\s*\(' src` (census: 17 `(void)call()` casts; re-run `(void)sendMessage`: 5)
- Flags/tools: `__attribute__((warn_unused_result))` on project enqueue helpers; clang `-Wunused-result`; model-check property "NoSilentDrop with counted drops" (BLE queue, TLA+).

### C2-03 Flash, NVS or filesystem write result ignored; caller reports "saved"
- Home: NEW SECTION "Silent Failures" (place after §26); cross-reference §16.2
- Status: extends (§16.2 covers persistence safety; no rule on checking and reporting the write result)
- Rows: 16 | Yield: high
- Row-lines: 24,72-73,126,186,188,190,247,253,264,275,291,351,399,411,443
- Evidence:
  - save-rename-failed: `settingsStoreSave` false twice after reflash, 234 call sites ignore return
  - census (save_settings): `Preferences.begin` and every `put*` ignored, handlers answer as if saved
  - OPT-07: store 4036 B in 4096 B buffer, overflow silent, `DO_DEBUG 0` hides message
  - RM-NVS-01: RM "remember password" answered "store", NVS put/begin failures not logged
  - census (msgstoreSavePlatform): nRF52 removes file, write result ignored, no temp+rename, nothing logged
  - W3-newlib-nano: `%lld` printed `ld` literally, store well-formed, every number lost at reboot
- Draft:
  - **Persist call result never reaches the user:** `Preferences::begin/put*`, `File::write`, `rename`, `settingsStoreSave`, `save_settings()` fail (NVS full, rename false negative, buffer too small, encode overflow) while the command handler sets `bReturn = true` and the phone, web page and console say the setting is saved (MeshCom: 234 `save_settings()` call sites ignore the bool; 5 of 8 judged Preferences put sites hazardous; W3-1, OPT-07, RM-NVS-01, BLK-01, D1-04, neo-16/17, bce95db5). *Check:* make the persist function return a status, make the handler's reply depend on it (`FAIL` plus a visible `[SETST];save;<reason>` line), and keep the old state on failure (temp file plus checked write plus rename; encode all-or-nothing). Compare platforms: one store checked step by step (nRF52 `settings_store_nrf52.cpp`, `[SETST];save;rename_failed`) next to one unchecked (ESP32 Preferences, `msgstoreSavePlatform` nRF52) is the typical shape; copy the checked recipe. Treat a "false negative" return as real too: verify content before declaring failure (neo-16/17 `fileHasExactContent`).
  - **Round-trip proof, not call proof:** a save is verified by reading it back after a reboot, not by `--info` from RAM (W3-newlib-nano: nano printf lacks `%ll`; the boot sanitiser then repaired six radio fields so the loss looked partial, W3-sanitize-masks). *Check:* the test compares the full field export before and after a reboot; a sanitiser that repairs fields must not run before the comparison.
- Grep:
  - `grep -rnE '^\s*save_settings\s*\(' src` (re-run: 237 bare calls; census: 234 call sites ignore the return)
  - `grep -rnE 'preferences?\.(begin|put[A-Za-z]*)\s*\(' src | grep -vE '(=|if\s*\(|return)'` (census: 20 Preferences put sites, 8 judged, 5 hazardous)
  - `grep -rnE 'InternalFS\.(remove|open)|\.flush\(\)|\.rename\(' src` and check each result

### C2-04 Bus transaction or driver `begin()` result ignored; dead bus reads as data
- Home: NEW SECTION "Silent Failures" (place after §26); cross-reference §6.2
- Status: extends (§25.1 names SPI/I2C returns and `begin()`; the "returns 0xFF as a value" consequence and the library-rejects case are new)
- Rows: 8 | Yield: high
- Row-lines: 14,43,74,135,152,268,314,406
- Evidence:
  - census (Wire helpers): `readRegister` returns `Wire.read()`, 0xFF on dead bus, calibrated as real
  - census-bus-init: 26 endTransmission and 9 requestFrom sites, 8 of 13 judged ignore result
  - BLE-SET-01: `setFixedLen(2001)` above 510, `begin()` fails, return ignored, characteristic dead
  - up#1326 / INA226-CAL-01: library refuses shunt/imax pair, writes no calibration, reads 0 mA
  - CA-BEGIN: SPI/Wire/BLE service/ETH `begin()` unchecked at five files
- Draft:
  - **Bus or driver result dropped:** `Wire.endTransmission()`, `requestFrom()`, `SPI.begin`, `*.begin()` and library setters that refuse a value (RobTillaart `setMaxCurrentShunt`, Bluefruit `setFixedLen`) return an error code; the caller reads `Wire.read()` anyway (-1 cast to 0xFF or 0) and builds a measurement, a calibration or a characteristic from nothing (bmx280 `readRegister`, INA226, BLE-SET-01, CA-BEGIN). *Check:* for each `endTransmission` (0 = ok), `requestFrom` (count), `begin()` and setter in sensor/display/BLE init, the result is stored and tested; a failure disables the device at runtime and prints one tagged line (`ltr390.cpp` is the in-tree model). A library that can reject an argument must be called with the same limit check the library applies, and the rejection logged (`ina226_cal.h` pair rule).
- Grep:
  - `grep -rnE '^\s*[A-Za-z0-9_>.-]*\.endTransmission\s*\(' src` (re-run: 10 bare; census: 26 endTransmission, 9 requestFrom, 8 of 13 judged ignore)
  - `grep -rnE '^\s*(Wire1?|SPI|[a-z_]+)\.begin\s*\(' src` and check the unassigned ones
  - `grep -rn 'Wire.read()' src` where no preceding `requestFrom` count is tested

### C2-05 Presence or identity inferred from an ACK, a constructor or a flag, not from a valid read
- Home: NEW SECTION "Silent Failures" (place after §26); cross-reference §6.2
- Status: new
- Rows: 20 | Yield: high
- Row-lines: 42,66,130,140,223,262-263,270-271,288,290,324,343,346-347,356,360,367,377,405
- Evidence:
  - N-27: I2C ACK at 0x76 taken as BME680; BME280 reported BME680, failed reads every cycle
  - DHT-PROBE-01: "DHTxx found" set from library name compare and `begin()` with no bus traffic
  - SENS-01/02: BME280 enabled via `--bmp` reported humidity "not fitted", presence from flag only
  - up#875: no GPS attached, baud 38400 "detected", nonsense debug printed
  - DHT-DS18: `init_onewire_ds18` sets `one_found=true` right after `ds.begin()`
  - R3-03: `OneWire_GPIO 99` taken unchecked, DS18 branch set `one_found=true`
- Draft:
  - **"Found" is a guess:** a sensor, GPS or peripheral is declared present from a bus ACK (three chips share 0x76/0x77), a driver constructor, an enabled flag or a baud argmax without minimum, so a missing or different chip prints "found", claims fields (`t`, `p`, `h`) and reads garbage forever (N-27, DHT-PROBE-01, SENS-01/02/03, up#166, up#875, up#1302, DHT-DS18, R3-03, C17). *Check:* detection requires positive evidence (chip-ID register, a CRC-valid or in-range first reading, a valid NMEA frame) and a bounded retry; every reported field is gated by `flag && found && chip type`; test on a board with the hardware absent and on a board with the sibling chip. A setter that enables an absent sensor must say so (`up#238` `--onewire on`).
- Flags/tools: bench check with the peripheral absent; `grep -rnE '_found\s*=\s*(true|1)' src` and read the line above each hit.

### C2-06 Radio, network, BLE or library call result discarded after init
- Home: NEW SECTION "Silent Failures" (place after §26); cross-reference §25.1
- Status: extends (§25.1 names "SPI, I2C, radio operations" and "UDP send"; not the check-at-init-forget-at-runtime shape)
- Rows: 15 | Yield: high
- Row-lines: 80-81,108,110,148,221,257,297,309,337,348,368,373,420,430
- Evidence:
  - census (RX re-arm): 12 of 15 `radio.startReceive()` checked, 3 bare; failed re-arm leaves SX126x deaf
  - BLE-N1 / neo-120: frame popped before send, notify result ignored, frame lost
  - 7424f241 / up#1355: `esp_wifi_set_max_tx_power` rejected (int8_t)60*4 = -16, unchecked
  - DR-24/25: checked `write()` (buffers only) instead of `endPacket()`, real send failure invisible
  - census (UDP send helpers): `beginPacket` and per-byte `write` ignored, only `endPacket` returned
  - D1-01f: `decodeAPRS()` return checked on nRF52 only, ESP32 processes undecodable frames
- Draft:
  - **Config calls checked, runtime calls not:** init and `setFrequency/setBandwidth` results are tested everywhere, but the RX re-arm after TX or timeout, `esp_wifi_set_max_tx_power`, UDP `beginPacket/write/endPacket`, BLE `notify()`, `WiFi.config()` and mbedTLS bignum helpers are bare statements (census: 3 of 15 `startReceive`; 3 hazardous of 12 judged UDP sites; mbedtls#5 `mpi_lset`). The failure is deaf radio, dropped frame or an unapplied power level with no line. *Check:* grep for bare `radio.` and `Udp.` statements; require the result captured and a counter plus a tagged line on failure; where two platforms share a signature, check on both (D1-01f). For "pop then send" loops, peek, send, pop on success, bounded retry, counted drop (BLE-N1 `ble_phone_drain.h`). A library call whose success value means something unexpected (`write()` returns bytes buffered, not delivered) must be read at the call that can fail (`endPacket`).
- Grep:
  - `grep -rnE '^\s*radio\.(startReceive|standby|sleep|setDio1Action)\s*\(' src` (re-run: 3 bare `radio.startReceive`; census: same 3)
  - `grep -rnE '^\s*[A-Za-z_]*[Uu]dp[A-Za-z_]*\.(beginPacket|write|endPacket)\s*\(' src`
  - `grep -rnE 'esp_wifi_set_[a-z_]+\s*\(' src | grep -vE '(=|if\s*\(|ESP_ERROR_CHECK)'`

### C2-07 `snprintf` or string-append truncation not detected
- Home: NEW SECTION "Silent Failures" (place after §26); cross-reference §4.1
- Status: extends (§4.1 covers `sprintf` without bounds; the truncated-but-bounded case is missing)
- Rows: 4 | Yield: medium
- Row-lines: 13,87,230,241
- Evidence:
  - CA-BND02: 559+ `snprintf` sites, return never checked, used as offset though can be negative
  - census (snprintf): 1042 sites, 119 (11 %) assign or test the return; 4 of 25 judged hazardous
  - PT-01-5: `snprintf(val,160,":{%s}%s")` needs 162 at maxima, last 3 chars vanish
- Draft:
  - **Bounded write that silently cuts:** `snprintf(buf, N, ...)` never overflows, so it passes the sprintf audit, but a result `>= N` means the text is cut and a negative result used as an offset corrupts the next write (CA-BND02; census: only 11 % of 1042 sites look at the return, 4 of 25 judged hazardous because the output goes on the wire or into the store). *Check:* where the output is a frame, a stored setting or a command echo, require `n >= 0 && n < sizeof buf` and a visible failure (`[POS];txtdrop` in `pos_text_budget.h` is the model); verify the buffer against the sum of the separately checked field maxima (PT-01-5: 9 + 150 checked, format needs 162). UI and log `snprintf` ("%-1.1s") is mostly harmless: judge by sink.
- Grep:
  - `grep -rnE '\bsnprintf\s*\(' src` (census 1042; re-run 1043)
  - `grep -rnE '^\s*snprintf\s*\(' src` for bare statements, then keep the ones whose buffer goes to LoRa, UDP, BLE or flash
- Flags/tools: `-Wformat-truncation=2` (reports only when the compiler can prove it); clang-tidy `bugprone-not-null-terminated-result`.

### C2-08 `sscanf`/`atoi` parse failure leaves the old value and the handler answers success
- Home: NEW SECTION "Silent Failures" (place after §26); cross-reference §4.3
- Status: new
- Rows: 3 | Yield: high (remote-reachable setters; classic)
- Row-lines: 82-83,149
- Evidence:
  - census (sscanf): 85 sites, 24 of 40 judged do not check count; non-numeric text keeps old value, `save_settings()` runs, handler reports success
  - census (shortVERSION): `int iversion;` uninitialised, unchecked `sscanf`, stack garbage returned as version byte
  - up#1201: decimal comma, -0,5 stored as 0.0, page reported success
- Draft:
  - **Field count not checked:** `sscanf(msg_text+15, "%d", &x)` returns 0 on "abc" and leaves `x` as it was (or uninitialised), the setter saves and echoes success; `atoi` turns garbage into 0 or 1; `%f` stops at a decimal comma (census: 24 of 40 judged `sscanf` sites unchecked; `--maxv`, `--softser`, `--button gpio`; shortVERSION; up#1201). *Check:* every `sscanf` result is compared with the expected field count and the failure replies with an error; locals are initialised; number parsing goes through the checked helpers (`cmdArgInt`, `cmdArgNotNumber`, `mcParseInt`, `cmdDecimalComma`). Test each setter with `abc`, empty, `1,5`, max+1.
- Grep:
  - `grep -rnE '^\s*sscanf\s*\(' src` (census: 43 unchecked of 79; re-run 43 of 79)
  - `grep -rnE '\b(atoi|atol|atof|toInt\(\)|toFloat\(\))' src` on command and web setter paths
- Flags/tools: `-Wunused-result` on a project wrapper; `-Wmaybe-uninitialized` (does not catch the sscanf case on the pinned toolchains, census-bus-init).

### C2-09 Function always returns the same value while callers branch on it
- Home: NEW SECTION "Silent Failures" (place after §26), "Checks that cannot fail"; cross-reference §18.4
- Status: new
- Rows: 12 | Yield: high
- Row-lines: 46,55,92-93,95-99,101,176,210
- Evidence:
  - census-A1a: `bq27220` status getters always `return true`, callers' retry/log branch dead
  - census-A1b/A1c: `touch_gt911_init` and `ink_screen_init` always true, peripheral table says OK
  - census-A3a: `mcRandomFill` ESP32 always true, three auth-nonce callers discard the bool
  - BP-07 / BP onRefuse: `onRefuse()` constant `BP_NOTICE_NONE`, provably dead, test stayed green
  - G14: `parseTimestamp` wants 19 chars, producer emits 14, always returns 0
  - HB-EMPTY: `sendExternHeartbeat()` has an empty body
- Draft:
  - **Status function that cannot report failure:** a `bool`/`int` init or status function whose every return is one constant (census: 34 sites, 9 hazardous; the rest are platform stubs), or a function whose output disagrees with its input producer (G14), feeds a table or branch that then looks guarded: `peri_buf[E_PERI_TOUCH] = touch_gt911_init()`, `if (!getOperationStatus(...)) retry`. The failure branch exists and is dead; a dead gauge looks healthy. *Check:* script-scan bodies for single-constant returns on `bool`/`int` functions, then for each hazardous one require the underlying driver result to be returned and a native test with a faulty fake bus that reaches the failure branch. Where platforms share a signature, check the platform that can fail (nRF52 `mcRandomFill` returns `i == n`, ESP32 always true: callers must check on every platform). Test that a reported event can occur at all: assert a nonzero count from a real producer, not from a different call (BP onRefuse).
- Grep:
  - script (`/tmp/audit-research/boolscan.py` style): for each function typed `bool|int|esp_err_t`, collect `return` expressions; report when the set has one literal
  - `grep -rnE '\{\s*\}$' src/*.cpp | grep -E '^[^ ]+:[0-9]+:(bool|int)\s'` for empty bodies (HB-EMPTY)
- Flags/tools: `-Wunused-result` on status functions after the fix; native test with fake bus.

### C2-10 Guard that cannot fire, or always fires, because of API semantics
- Home: NEW SECTION "Silent Failures" (place after §26), "Checks that cannot fail"; cross-reference §18.4
- Status: new
- Rows: 17 | Yield: medium
- Row-lines: 7,20,49,111,113,137,146,251-252,254,273,278,280,316,359,423,428
- Evidence:
  - BP-refuted-json: `json_len == 0` is a sham guard, ArduinoJson truncates silently and returns bufferSize
  - N-34 / pos_tag_nan: eight NaN guards compared `cpress`, NaN went on air as `/H=nan`
  - CEN-7: `if (!x) return;` after plain `new`, which never returns NULL, failure aborts
  - RING-OVERFLOW-FALSE: `iWrite == iRead` is also the empty ring, fired on every message
  - up#1148: `|0x20` masked by `max_hop & 0x0F`, flag never reached the BLE frame
  - WEB-TEMPOFF-01: copy-paste second branch retests `tempoffsetindoor`, getter dead
- Draft:
  - **A condition that is constant by construction:** the guard tests the wrong variable (N-34), a value the API cannot return (plain `new`, `setDio1Action` void: audit#84 refuted an "unchecked return" claim on a void function), a quantity another operation already masked or zeroed (`csma_reset()` before logging `cad=`; `|0x20` then `& 0x0F`), a state shared with the empty case (`iWrite == iRead`), or a duplicated branch (WEB-TEMPOFF-01). Either the failure is never caught, or a false alarm trains operators to ignore the line (RING-OVERFLOW-FALSE misdirected a day of work). *Check:* for each guard on a failure path, write the input that must trip it and run it (native test, or bench injection); verify the API's real return contract in the vendor source before accepting or filing an "unchecked return" finding; for nulls from allocation see C2-01. A mutation that flips the guard must turn a test red.
- Grep:
  - `grep -rnE 'if\s*\(\s*!\s*[a-z_]+\s*\)\s*return' src` next to `= new ` with no `nothrow`
  - `grep -nE 'else if\s*\((.*)\)' file` for duplicated conditions (`-Wduplicated-cond` is not enabled; census-tautology recommends it with `-Wduplicated-branches`, `-Wlogical-op`)
- Flags/tools: `-Wduplicated-cond -Wduplicated-branches -Wlogical-op` (census: not enabled today).

### C2-11 Error branch logs, then falls through to the success path
- Home: NEW SECTION "Silent Failures" (place after §26), "Checks that cannot fail"; cross-reference §25.1
- Status: new
- Rows: 14 | Yield: high
- Row-lines: 48,75,94,106,112,114,133-134,144,187,199,215,272,383
- Evidence:
  - EXT-02: `begin()` returned 0, code logged "listening" and latched `hasExternIPaddress`
  - up#1163/up#664: radio init code -2, boot then prints "All settings successfully changed"
  - census-A1b: "Failed to find GT911" printed, then `return true`
  - census (loopBMX280): retry branch does not return, reads stale/NaN data anyway
  - CEN-6: prints "FATAL" then uses the NULL buffer from the `malloc` fallback
  - up#1102 5.7 / audit#58: radio init failure left node running without radio, or `while(true);` dead and unreported
- Draft:
  - **Detected, reported, not acted on:** the code notices the error (prints "Failed", "FATAL", or only a retry counter) and then continues on the success path: sets the ready flag, returns true, reads the data, prints "listening" or "All settings successfully changed" (EXT-02/EXT-02a, up#664-b, census-A1b, CEN-6, NET-03, mbedtls handshake continuing after allocation failure). A `while(true);` after a radio-init error is the same defect in terminal form: the node is dead and unreported (audit#58, A2). *Check:* read every log line containing fail/error/FATAL and confirm the next statement leaves the function or sets the failed state; no success state (flag, latch, table entry, "on" log) may be set before the result is known; unrecoverable init errors log the cause and reboot or enter a visible degraded state. A rejected input must leave the model byte-identical (no half-applied update; MC5-W1).
- Grep:
  - `grep -rnE -A2 'printf?\(.*([Ff]ail|FATAL|[Ee]rror)' src | grep -E 'return (true|1)|=\s*true'`
  - `grep -rnE 'while\s*\(\s*(true|1)\s*\)\s*;' src` (dead-end halts; audit#58 had 8 sites on ESP32)

### C2-12 Success reply, echo or log is sent before, or regardless of, the work
- Home: §26.2 and §26.3 (extends, and the new section holds the rule) | NEW SECTION "Silent Failures" (place after §26)
- Status: extends (§26.3 has one line "optimistic 200"; §26.2 covers stubs. Missing: echo-before-enqueue, log-before-callee-decides, handler status independent of outcome, and the reverse false failure)
- Rows: 20 | Yield: high
- Row-lines: 11,28-29,31-33,51,57,100,103-104,109,129,136,147,153,174,177,242,255
- Evidence:
  - BP-08: app echo and gateway uplink ran before ring write, dropped message looked sent and reached server
  - ping-track: scheduler printed "send Ping" and decremented budget, `sendPing` returned silently
  - AUUX-2: `updapply` answers OKAY on a failed apply
  - BP-09: web JS cleared fields after `xhttp.send()` without reading response, text lost
  - census-A4: setparam reads setting back to choose OKAY or FAIL, the sound pattern
  - up#1150: web setlat/setlon on nRF52 reported false "Value could not be set"
- Draft:
  - **Reply precedes the outcome:** the status line, echo to the phone, gateway uplink, display "SENT" or caller's log are produced before the callee decides, or without looking at its result (BP-08, ping-track, P2 sendHey, ping-ring, AUUX-2, `bReturn = true` after unchecked saves). The user, the app and the central server then act on a message or setting that does not exist. The mirror image is a false failure (up#1150). *Check:* for every command, endpoint and send path, find the line that decides the outcome and confirm the reply and every side effect (echo, uplink, counter, budget decrement, "armed" flag) comes after it and depends on it; callees that can refuse return a status type (`BpSendResult`, `PingResult`) and the caller branches on it; clients (T-Deck, web JS) clear input only on an `ok` status. Where the callee is void and cannot be changed, read the setting back to choose OKAY or FAIL (census-A4). A handler that reboots before sending the HTTP header cannot answer (AUUX-1).
  - **Rule:** a handler returning OK must have performed the side effect (REVIEW.md H-08); a stub or TODO in a reachable handler is a finding.
- Grep:
  - `grep -rnE 'sendMessage\s*\(' src | grep -v '='` for callers that drop the status (re-run `(void)sendMessage`: 5, covered by the notice)
  - `grep -rnE 'bReturn\s*=\s*true' src/command_functions.cpp` and read what precedes each

### C2-13 Setter stores or parses a value but nothing applies it
- Home: §26.1 Persist vs. Apply (extends) | NEW SECTION "Silent Failures" (place after §26), by reference
- Status: extends (§26.1 covers NVS-without-apply; new instances: parse-without-apply, dead path, unreachable branch, doc/help promising an off switch)
- Rows: 16 | Yield: high
- Row-lines: 40-41,50,53,88,208,240,256,285,289,321,329,332,358,363,381
- Evidence:
  - CONF-01: nRF52 CONF handler parsed callsign/coords into local Strings, never applied, saved or rebooted
  - TLM-03: periodic timer passes `SOFTSER_APP_ID`, `sendTelemetry(1)` returns, `--parm/--unit/--values` never on air
  - RAK-DNS-P0154: `--setowndns` accepted, stored, rebooted, ignored (DNS hard-coded)
  - 45d6ef14: configured temperature offsets had no effect on AHT20, SHT21, BME680
  - N-28: help promises `--bmx off` but it cannot switch off the BME680
  - CS-04: `getparam()` read half dead, wrong search string
- Draft:
  - **Accepted, stored, never consumed:** a parser populates locals and returns (CONF-01), a setter writes a variable no consumer reads (offsets, `--setowndns`), a compile-time constant makes a branch unreachable (TLM-03), a help line promises a switch that cannot switch (`--bmx off`, N-28), or a getter's condition is wrong so the read half is dead (CS-04). `GET` and the console echo the value, which proves storage not effect. *Check:* for each setter, name the consumer function and read it; trace from the setter to the line that reads the value on the running path (or the documented reboot); add a test that sets the value and observes the effect (frame on air, offset in the reading, DNS used). Send changed settings to the phone after the setter (`sendNodeSetting()`, ce4407b3, e31c31e1 export gap).
- Grep:
  - for each `node_*` setting in `settings_*`: `grep -rn node_xxx src | grep -v 'settings\|command_functions'` must show a consumer
  - `grep -rnE 'TODO|FIXME|stub|not implemented' src` (census: 25 TODO/FIXME total, 7 on behaviour paths judged, e.g. `bme680.cpp:81`, `command_functions.cpp:1328`)

### C2-14 Clamp or default substitution instead of reject
- Home: NEW SECTION "Silent Failures" (place after §26); cross-reference §16.1
- Status: new
- Rows: 7 | Yield: medium
- Row-lines: 84,172,182,234,248-249,340
- Evidence:
  - census (--postime): `prodClampPostime` stores the clamped value, echoes original `msg_text` to BLE
  - RF-04: guard band `/100.0` made 868 window unsatisfiable, operator frequency silently overwritten with the 70 cm default
  - NET-02: fixed IP with empty `node_owndns` silently falls back to 8.8.8.8
  - boot clamp corrections: six radio params repaired through `sanitize_log_fn` only, no error at upload
  - up#57: invalid RF power stored, then node unreachable
- Draft:
  - **Out-of-range input is corrected, not refused:** a setter clamps (`--postime`, `--contrast`), a boot sanitiser rewrites six radio registers, a validator written in the wrong units overwrites the operator value with a default (RF-03, RF-04), or a missing DNS falls back to 8.8.8.8 (NET-02); the reply echoes the input, not the stored value, and nothing says a different value took effect. The converse, storing an invalid value, bricks the node (up#57). *Check:* range rules live in one place, in the units of the stored field (both platforms); out-of-range input gets an error reply and leaves the old value; if a clamp is kept it echoes the stored value and logs once. Test each range with min-1, min, max, max+1 on both platforms.

### C2-15 Failure line printed only under a debug flag
- Home: §25.4 Logging Safety (extends) | NEW SECTION "Silent Failures" (place after §26)
- Status: extends (§25.4 asks "can verbose logging be disabled in production?" and has the opposite worry; the rule that failure lines must not be gated is missing)
- Rows: 5 | Yield: high
- Row-lines: 9,78-79,143,238
- Evidence:
  - census (debug-flag class): 387 `bDEBUG/bLORADEBUG/...` guards, 11 of 18 judged failure messages hazardous in production
  - up#1102 3.16: length-invariant rejection logged only under `bLORADEBUG`
  - N-25-dbg: baud-scan debug gated on `GPS_BAUDS_RX>0`, no-GPS board shows only "Init GPIO"
  - SILENT-NODE-LOG-GATE: `[LOG] RX` gated on `bDisplayLog`, node written up as "hears nothing"
  - census (bmp390/DHT/DS18): read failure printed only when `bWXDEBUG`, function returns old value
- Draft:
  - **The failure line sits inside the flag that turns the detail on:** APRS callsign decode errors (`bLORADEBUG`), `Received udp message without indicator` (`bDEBUG`), `i2s_write` failure, sensor read errors (`bWXDEBUG`), RING_REJECT. In production the fault leaves no trace, and one off-by-default setting makes a healthy node look dead (SILENT-NODE-LOG-GATE). *Check:* grep the debug guards (census: 92 `bDEBUG`, 145 `bLORADEBUG`, 38 `iGPSDEBUG`, 39 `bWXDEBUG`, 36 `bBLEDEBUG`, 30 `bSOFTSERDEBUG`, 7 `bNBRDEBUG`) and for each failure message inside, split it: an unconditional, rate-limited tagged line (`[GW];rx;type;OTHER`, `[AUDIO];err;queue`) outside, detail inside. Before a hardware verdict ("no RX, antenna off") check the log gates and the counters.
- Grep:
  - `grep -rnE 'if\s*\(\s*(bDEBUG|bLORADEBUG|bWXDEBUG|iGPSDEBUG|bBLEDEBUG|bSOFTSERDEBUG|bNBRDEBUG)' src` (census 387 total across guards; re-run for five of them: 381)
  - then `-A3` and keep hits with `fail|error|invalid|reject|drop` in the body

### C2-16 Diagnostic or feature compiled out; flag silently ineffective
- Home: NEW SECTION "Silent Failures" (place after §26); cross-reference §20.5 and §25.4
- Status: extends (§20.5 compile-time drift; the "image answers wrong command / diagnostic absent" consequence is new)
- Rows: 18 | Yield: high
- Row-lines: 183,197,214,267,279,336,352,369,374,376,382,402,434-437,442,445
- Evidence:
  - TM-31: `DO_DEBUG` 0 compiles every `DEBUG_MSG` away; "UDP never reaches the Mac" parked a day
  - extudp-stack-cfg: `-D CONFIG_ARDUINO_LOOP_STACK_SIZE` overridden by framework `sdkconfig.h`, build green, value 8192
  - INS-01b / INS-04: INSTRUMENT guard removed four gateway-operator switches from release images
  - F2-18: `LORA_ISR_DEBUG` defined nowhere, five traces and collision counter dead
  - lvgl-assert-silent: `LV_USE_LOG 0` with `LV_ASSERT_HANDLER while(1)`, failed assert is a silent hang
  - HAS_NRF_ETH: RAK4631 compiled web, UDP and Ethernet out without the flag, no message
- Draft:
  - **Present in source, absent in the image:** a macro defined nowhere (census: 40 of 661 guard macros never defined), a `-D` flag shadowed by a later header (`CONFIG_` names vs sdkconfig), `#if X` placed above the `#include` that defines X (DM store), a feature guard that swallows unrelated commands (INSTRUMENT), `DO_DEBUG 0`, `LV_USE_LOG 0`. The build is green and the tests (native) do not see it. *Check:* for each field-relevant diagnostic and command, confirm in the built image (strings scan of the `.elf` on nRF52, `--info`, ELF literal pool for numeric flags) that it is present or absent as intended; grep every guard macro for a definition in src, variants, platformio.ini and tools; make instrument lines raw `Serial.printf` when they must survive `DO_DEBUG 0`; print "no ethernet in this build" instead of compiling a command to nothing. Verify the artefact, not the config dump.
- Grep:
  - `grep -rnoE '#(if|ifdef|ifndef) [A-Z_0-9]+' src | sort -u` then diff against `grep -rnE '(-D|#define) *[A-Z_0-9]+' src variants platformio.ini` (census: 661 macros, 40 never defined)
  - `grep -rnE 'DEBUG_MSG' src | wc -l` next to `DO_DEBUG` default
- Flags/tools: `-Wundef`; artefact check after every guard change (strings scan).

### C2-17 Ring, queue or FIFO overflow drops without a named counter
- Home: §3.5 Queue Overflow and Lost Messages (extends) | NEW SECTION "Silent Failures" (place after §26), "Silent loss"
- Status: extends (§3.5 asks "what happens when buffer is full?"; the counter-per-ring rule and the eviction-generation case are new)
- Rows: 17 | Yield: high
- Row-lines: 15,19,38,54,91,115,117,141,173,237,292,300,313,334,339,422,424
- Evidence:
  - audit#65 / CA-RINGOVF: RX ring overflow drops silently; later logged under `bLORADEBUG` only
  - NB-F10: Bluefruit RX FIFO (256 B) truncates a write, overflow callback unset, log compiled out
  - rxParkPush: counters visible on ESP32, nRF52 has no reader of `rxParkOverflow`
  - UDP-INGRESS: socket drops 87 of 140 datagrams before the firmware reads, invisible to counters
  - 9696a3ba-extq: writer copied before checking slot, drops uncounted
  - INSTR-SLOTS: 16-slot table for 42 section names, silently returns when full
- Draft:
  - **Every bounded buffer owns a named drop counter and a status line:** rings (RX, TX, phone, UDP out, ack mirror), BLE queues, FIFOs, fixed tables (instrument slots, `own_msg_id[20]`) drop or overwrite when full; where the drop is uncounted the symptom shows up later as "message loss", "RX/TX stops after weeks" (up#504) or a table that omits new entries and reads as "never ran". The convention that worked: `stat_drop_count[prio]++` in the TX ring, `BleQueueCounters.dropped`, `extQueueWrite(..., drops, ...)`, `g_overflow/g_clamped`, one tagged line (`RING_OVERFLOW buf=<name> lost=N`) that names the buffer. *Check:* for each ring, queue, FIFO and fixed table, find the full branch and confirm it increments a counter that a status line prints on every platform (not only ESP32); an eviction of unread data raises a generation counter so a consumer that peeked notices (`byte_fifo` `tail_gen`); the check "full" tests occupied slots, not index span (QRT-F5). Counters that sit under a debug flag fall under C2-15. External drops (kernel socket buffer) need a throughput soak with a known sender and a reconciliation (UDP-INGRESS).
- Grep:
  - `grep -rnE 'RING_OVERFLOW|RING_DROP|drop(ped)?\+\+|_drop_count|qdrop' src` to list counted rings; any ring without a hit is a finding
  - `grep -rnE 'if\s*\(.*(full|MAX_RING|_SIZE).*\)\s*return' src`
- Flags/tools: model-check property "NoSilentDrop" with counted drops (`bletask.tla`, `extqueue.tla`).

### C2-18 Frame, text or JSON cut at a limit without a marker or refusal
- Home: NEW SECTION "Silent Failures" (place after §26), "Silent loss"; cross-reference §19.1 and §14.4
- Status: extends (M7 covers a narrow length field; the "cut at relay or builder, no marker" class is new)
- Rows: 23 | Yield: high
- Row-lines: 22,25,44,85-86,198,212,227,266,282,293-294,301,303,361,365,379-380,386-387,404,417,429
- Evidence:
  - WIRE-02: encoder clamp at 245 B cuts payload tail per hop, path kept; fix refuses at sender
  - APRS-TXT-03 / WIRE-pos-tail-trunc: tags+texts over 100 B drop comment then name, 99-byte tag buffer cuts last tags
  - nbr-L1: `--neighbours` output truncated by snprintf buffer; fix 300 B plus " ..." marker
  - census (mcAppend): all-or-nothing, 17 of 20 callers ignore result, path hop lost without counter
  - F10 (kiss): on EAGAIN `kissRawSend` drops rest of chunk, later chunks and FEND still sent, hole delivered as valid
  - MHEARD-PP-OVERFLOW: `uint8_t blelen+2` wraps at 253, frame lost with no log
- Draft:
  - **Silent cut at a limit:** builders and relays clamp to the buffer, the field budget or the byte limit and carry on: `encodeAPRS` caps at 245 and appends the end bytes (payload cut mid-text), `PositionToAPRS` drops optional tags last-first, a path field of 51 characters holds five callsigns, `queueExtern` clamps `buflen>500` before `memcpy`, BLE builders clamp raw bytes mid-JSON, a mid-frame error still sends the later chunks and the closing FEND (census: 6 of 9 judged clamp sites count nothing; WIRE-02, R4-clamp, LORABYTES-silent-truncation). Optional fields appended last are lost first and nobody sees it. *Check:* every length limit has one owner and a reject path: refuse at the sender with a visible error (WIRE-FIX-01: text over `hops x 10` reserve, 160-byte limit, `aprsFrameFits()`); skip at a relay with a `toolong` line; never cut at a relay; truncate only on a code-point boundary (`charset_utf8_safe_truncate`); a truncating print has a marker (`" ..."`, `[POS];txtdrop`); an append helper is all-or-nothing (`mcAppend`) and its caller reacts or counts; a frame that failed mid-write is abandoned entirely. Every input path (web, app, console, T-Deck, EXTUDP `msg<=150`, remote commands) enforces the same byte limit as `sendMessage()` (R4-allpaths). Check the limit that applies, not the visible one (commit "260 chars, reserve under 298" was wrong; real clamp 245).
- Grep:
  - `grep -rnE '^\s*mcAppend\s*\(' src` (re-run: 14 bare; census: 17 of 20 callers ignore); `grep -rnE '^\s*mcSet\s*\(' src` (re-run: 97; census: 97 of about 100)
  - `grep -rnE 'min\(|if\s*\(.*(size|len|ilng|sendlng)\s*>\s*[A-Z_]+' src/aprs_functions.cpp src/udp_frame.cpp src/lora_functions.cpp` for clamp-and-continue sites
  - `grep -rnE 'strncat|strncpy' src` with no length-result use (WIRE-pos-tail-trunc)

### C2-19 Decoder, encoder or display fold drops fields or glyphs silently
- Home: NEW SECTION "Silent Failures" (place after §26), "Silent loss"; cross-reference §14.5 and §17.6
- Status: new
- Rows: 12 | Yield: medium
- Row-lines: 211,222,229,231,277,295,304,317-319,364,401
- Evidence:
  - N-32 / APRS-DRIFT-212: encoder emits 17 `/X=` keys, decoder knows 14; `/R=`, `/U=`, `/I=` dropped on receive
  - PT-01-4: literal "none" doubles as no-payload sentinel, message "none" dropped
  - PT-01-6: embedded `\u0000` truncates the C-string pipeline, frame ships shortened
  - e3d916e8 / 61789ead / 6eda5f8a: 12pt pages dropped the degree sign, 9pt fonts dropped Polish letters
  - DISC-1319: `--ina226 on` drops all weather fields from the position frame
  - FwJsonScan (secondary evidence): NUL in `browser_download_url` made an asset with empty URL; fix fails closed
- Draft:
  - **Round trip loses what the other side emits:** the decoder scans a subset of the encoder's keys; a sentinel string doubles as a legitimate value; NUL, control bytes or a glyph outside the font table are dropped by the parser or the display fold and the rest of the message is accepted as complete. *Check:* round-trip every key the encoder can emit through the decoder (a table-driven test that fails when the two key lists differ); no in-band sentinel; reject (fail closed) on NUL and control bytes rather than truncate; a text fold has one table for every display and substitutes a visible placeholder, never drops (`text_fold`, glyph table).

### C2-20 Fallback value turns a failed read into plausible data
- Home: NEW SECTION "Silent Failures" (place after §26), "Fallback values"; cross-reference §19.3
- Status: new
- Rows: 12 | Yield: high
- Row-lines: 76-77,155,196,250,258,276,286-287,323,426,444
- Evidence:
  - census (loopBMX280 NaN): NaN replaced by 0.0, BMP280 reports humidity 0.0; downstream `fPress == 0.0` is the "no data" sentinel
  - census (AHT20/SHT21/DS18): `getEvent()` result unused, SHT21 returns true with previous value, DS18 CRC error only under `bWXDEBUG`
  - GPS-02: spliced RMC with lon 0.0 and date 2015.14.00 committed to settings and clock
  - W3-DECODE-ACCEPT: truncated store leaves defaults and reports a normal read
  - WEB-01/02: battery shown as 0.000V (100 %) without battery
  - W3-sanitize-masks: boot sanitiser made six repaired fields look intact
- Draft:
  - **Failure converted to a number:** a failed or NaN read is replaced by 0.0, the previous value, a struct default or a repaired value, and then sent, shown or persisted as real (0 degC, 0 hPa, 0 mA, lat/lon 0, 100 % battery, "none"). Downstream code cannot tell a fault from a valid zero (equator, 0 degC). A decoder that "never fails as a whole" accepts a truncated store. *Check:* every getter returning a measurement has a validity flag or an out-of-band marker next to the value (none of the WX getters has one today); on read failure the field is omitted from the frame (`/B=` written only when hardware present and read valid), not zeroed; a boot-time loader accepts a store only when `fields_set > 0` and key fields are non-empty; plausibility gates (null island, date, altitude) sit before commit to settings or clock. Compare against the full unsanitised export in tests.
- Grep:
  - `grep -rnE '\b(f[A-Za-z0-9_]*|node_[a-z_]*|[a-z_]*lat|[a-z_]*lon|[a-z]*temp[a-z]*)\s*(==|!=)\s*-?[0-9]+\.[0-9]*f?\b' src` (census-numeric: 31 hits)
  - `grep -rnE 'isnan\s*\(.*\)\s*\)?\s*[A-Za-z_]+\s*=\s*0' src`

### C2-21 A failure leaves no trace: reset reason, crash, forensic gaps
- Home: §13.2 Crash Recovery and Logging (extends) | NEW SECTION "Silent Failures" (place after §26), "Diagnostics"
- Status: extends (§13.2 exists; missing items: reset reason in boot banner, largest-free-block in STAT, reason of disconnect, coredump partition capacity)
- Rows: 23 | Yield: high
- Row-lines: 8,16,47,132,154,156,158,169,180,184,235,261,265,281,342,345,354,384-385,390,392,394,396
- Evidence:
  - TM-51: no reset reason ever printed; field reboot diagnosed only from millis and heap watermark
  - CDC-02 (core dump): 4 KB partition never holds an ELF dump, every crash logs "Not enough space", no post-mortem
  - OTA-LOWHEAP-01: STAT lacks largest internal block, gate margin invisible, no aged-heap test
  - BLC-nrf: nRF52 discards BLE disconnect reason (ESP32 prints it), no counters
  - TM-34 (hostByName): up to 31 s on loopTask with no log line, LoRa RX not serviced
  - F6-stab: no `esp_reset_reason()`, no crash counter, WDT registered for 1 of 9 tasks
- Draft:
  - **The first field failure needs new instrumentation:** the node reboots, stalls or loses a link and nothing in the log says why: no reset reason (`esp_reset_reason`, `NRF_POWER->RESETREAS`), a coredump partition too small to hold a dump, disconnect reasons discarded on one platform, heap telemetry that shows total free but not the largest block, a blocking call (DNS 31 s, web write with 10x `select`) with no stall line, an unreproducible "LoRa stops after weeks" with no state to inspect. *Check:* the boot banner prints the reset cause and the last loop section (`[BOOT] RESET_REASON`, breadcrumb in `RTC_NOINIT_ATTR` with magic and a real-power-on clear); a deliberate reboot clears the breadcrumb so a false forensic signal does not appear; coredump partition size is checked against the image; each disconnect, stall and give-up prints a reason code on both platforms; STAT carries the largest free block and stack high-water marks; every task is on the watchdog. Ask for each new subsystem: what is the one line that tells us why it failed, and is it in the release build?

### C2-22 Counter or log on one path only, or read after reset; the metric lies
- Home: NEW SECTION "Silent Failures" (place after §26), "Diagnostics"
- Status: new
- Rows: 17 | Yield: medium
- Row-lines: 21,23,62,139,157,159,161-163,165-167,201,217,322,325-326
- Evidence:
  - SOAK0928-F1: DM `ack=`/`rtt=` counted only on LoRa ACK path, 8 of 14 acked DMs missing, 12 s recorded as 57 s
  - QRT-F9: `cad_attempt` printed after `csma_reset()` zeroed it, 78 of 78 lines `cad=0`
  - ONRX-01: ACK and HN early exits skip `onrxdone_max_ms/warn_count`, STATS undercounts
  - UDP-03: datagram without indicator refreshes heartbeat watchdog, LAN noise hides server-silence log
  - soak0928-2: `printfdeb("")` writes nothing, 771 of 771 CRC dumps glued to next line
  - dm-s1-F4: give-ups did not increment `dmstat_giveup`, tooling under-reports
- Draft:
  - **Instrument covers some of the paths:** a counter is incremented on one of N paths (LoRa ACK but not server ACK; early exits of `OnRxDone`; gateway-injected frames missing from `newid`), is read after the state it measures was reset, or a log helper silently emits nothing (`printfdeb("")`, a mirror macro not applied in a file). The numbers then drive wrong conclusions and the analysis tool inherits them. *Check:* list every exit of the function that owns the metric (early returns, error branches, both platforms, gateway and non-gateway paths) and confirm each updates it; capture a value before any reset in the same function; a new log line is checked once in the actual capture (net console, serial, tool parse) before a long run; a balance equation (rx = relay + drop + dup + ...) is closed by a test, not by inspection.

### C2-23 Status vocabulary blurs: queued, sent, heard, acknowledged, delivered
- Home: NEW SECTION "Silent Failures" (place after §26), "Status definitions"
- Status: new
- Rows: 8 | Yield: high
- Row-lines: 168,185,204,233,236,410,432,440
- Evidence:
  - ACK-01: heard and gateway-ACK frames sent to phone for foreign msg_ids, McApp booked ~150 false `send_success` rows per day
  - DM-17: `:rej` reply for own DM counted as `ack=` and RTT sample
  - SOAK0928-F4: `att=` counts every text TX, not DM attempts (434 vs 20 own DM TX)
  - DM4-F2: `giveup` incremented before the held test, "disjoint" counters overlap
  - TD-21: station `WL_CONNECTED` while IP path dead
  - "Mesh active": receiving alone is not mesh; defined as relaying unique packets (note, unverified)
- Draft:
  - **One word, two meanings:** "sent" can mean enqueued, on air or heard by a neighbour; "ack" can mean the destination's ACK, a server `:ack`, a `:rej`, or a gateway echo; "connected" can mean associated or routable; "mesh active" can mean received or relayed. Counters, phone status frames and log tools then mix them (ACK-01, DM-17, SOAK0928-F4, DM4-F2, TD-21). *Check:* write the status ladder once (queued, on air, heard, acknowledged by destination, failed, given up), name the event that sets each rung and the origin check that gates it (`ackMsgIdFromNode()`), and make every counter, status frame and log tool name its rung; test with foreign msg_ids, `:rej` and server ACKs. Where counters are said to be disjoint, assert the partition in a test.

### C2-24 Refusal or give-up with no status to the sender
- Home: NEW SECTION "Silent Failures" (place after §26), "Status definitions"; cross-reference §15.1
- Status: new
- Rows: 21 | Yield: high
- Row-lines: 5,18,27,30,34,37,45,105,107,127,178-179,202,205,219,246,302,333,355,357,425
- Evidence:
  - TM-37 / BP-01: three quick messages overflow the 20-slot TX ring, dropped message silent; fix Q-code notices QRS/QRT/QTA/QRV
  - DM give-up (`RETRANSMIT_GIVEUP`): debug line only, app never learns a DM failed; fix BLE status 0x03 for user DMs
  - WIRE-sendMessage-limits: text over 160 dropped, destination over 9 chars turns DM into public broadcast
  - RM-lostreply: RM reply dropped on full ring, sender sees `noanswer` after 171 s though command executed
  - RM_REJ_RATE: silent drop, sender cannot know receiver enforces 10 s spacing; fix status `rs=0|1`
  - RM-GWRELAY: node behind a gateway silently dropped every command
- Draft:
  - **The sender is the one party who must be told:** a send refused by back-pressure, a text over the byte limit, a DM that exhausted its retries, a reply evicted from a full ring, a command rejected by a rate rule or a gate, an EXTUDP peer that never learns the msg_id: each is dropped with a debug line at best (m1: `sendMessage` returned void). *Check:* for every drop and give-up site decide who must be told and what they see: refuse at the sender with a visible error in every client (BLE, web, T-Deck, EXTUDP, console), a status frame with the msg_id for give-ups scoped to user DMs (ACKs and broadcasts give up legitimately), a receiver-side rejection the sender can model (RM `rs=`); the dropped text stays in the input field; a destination that does not parse is an error, never a broadcast (TD-26: 1-9 chars is a DM). The central server must not be told "reached" for a frame no neighbour heard (BP-08).

### C2-25 Error reason collapsed, misattributed or wrong-typed
- Home: NEW SECTION "Silent Failures" (place after §26), "Status definitions"
- Status: new
- Rows: 16 | Yield: high
- Row-lines: 6,52,61,63,121,124,128,138,160,189,220,312,349,388-389,400
- Evidence:
  - BP-H2 / QRT-F5: `addTxRingEntry` returns -1 for callsign, length and ring-full; read as backpressure, false QTA on fresh node
  - db9c4495 / SB-REASON: every `Update.end(true)` failure reported as `md5_mismatch`; real text only on serial
  - f6c6acd7 / McTlsClient: positive `mc_ssl_connect` return (socket fd) stored as error, log "tls 51/52"
  - c100451a / AU-21: allocation failure during TLS reported as "No connection to GitHub", mbedTLS -9984 as cert failure
  - 878ebef4-B: copied `ssl_client` returned stale success on failed certificate verify
  - AU-16 RCA: `md5_mismatch` label mislabels all `Update.end` errors; first closed without root cause
- Draft:
  - **Several causes, one code:** a function returns -1 for three reasons and a caller picks one meaning (BP-H2: 67 call sites tested `== -1`); an error variable stores a positive success value (fd) and prints it as an error; a wrapper maps every failure of `Update.end()` to "md5_mismatch"; a resource failure (heap) is reported as a network error. The operator or retry logic then reacts to the wrong cause (an infinite 10-minute retry on S3; a hypothesis hunt on the transfer path). *Check:* enumerate the distinct causes behind each non-zero return and give each its own code or string (`RING_ENQUEUE_FULL -2`, `lowheap_tls <code>`, per-reason abort strings with no partition switch); test call sites with `< 0` not `== -1` (QRT-F5: audit 67 call sites); error variables store only negative codes; copied library code that returns stale success after a failed verify is a security finding (§7, §11).

### C2-26 Silent early return, latched failure or half-dead service
- Home: NEW SECTION "Silent Failures" (place after §26), "Diagnostics"; cross-reference §15.1
- Status: new
- Rows: 23 | Yield: high
- Row-lines: 26,65,90,142,209,216,218,232,243,260,284,335,353,362,391,395,397,403,408-409,418,427,441
- Evidence:
  - UDP-02 / NET-04: one 255-byte datagram leaves `rx_buffer` partly consumed, `parsePacket()` returns 0 forever, all later datagrams ignored until reboot
  - BL-07: heartbeat watchdog arms only after first BEAT; node with no BEAT never warns (8.5 h silent downlink)
  - UDP-01-SILENT / N-23b: RAK EXTUDP on with gateway and webserver off, W5100S never initialised, dead both directions, no message
  - up#784: guard `if(!connected && !bWEBSERVER) return;` dropped all messages, offline messages never buffered
  - NTP-0831 / TM-45: NTP reply never read on non-gateways, 0 of 545 replies in 9.1 h
  - census (silent early return): 247 one-line `if (...) return` sites, 20 judged, 7 hazardous
- Draft:
  - **A service is down and says nothing:** a precondition is unmet (hardware not initialised, no BEAT yet, no IP, hostname peer on a node without resolver), a failure latches (`hasExternIPaddress`, `iWlanWait=0`, 1-wire found flag) so no retry happens, one malformed input wedges the receive path, or a guard returns early on the one persistence or allocation path that matters (census: 7 of 20 judged). The node looks alive; the feature is dead; the fault is found by log analysis weeks later. *Check:* for each service, list the preconditions and print one tagged line when the service is skipped because of one (`no ethernet in this build`, `EXTUDP off: no socket`); watchdogs arm at boot, not at the first event; after a failure the latch is not set and a retry is scheduled with back-off (one log per 30 s); every receive path drains or flushes oversize input and counts it (`flush()` when `packetExtSize > len`); a "never received" condition is also a state with a timeout.
- Grep:
  - `grep -rnE 'if\s*\(.*\)\s*return\s*(false|-1|0|NULL)\s*;' src` (census: 247 sites, 20 judged, 7 hazardous)
  - `grep -rnE 'last_[a-z_]*timer\s*>\s*0' src` (watchdogs armed by the first event)

### C2-27 Failure line without rate limit floods and hides the real fault
- Home: §25.4 Logging Safety (extends) | NEW SECTION "Silent Failures" (place after §26)
- Status: extends (§25.4 asks only about format and ISR safety)
- Rows: 7 | Yield: low
- Row-lines: 102,150,171,175,213,239,245
- Evidence:
  - ADC-01: `--analog on` with unset GPIO 99, `analogReadRaw` every 2 ms, "Pin 99 is not ADC pin" hundreds of times per second
  - TM-21: with `--debug` and no IP, `[WEB] no ip set` at about 125 lines/s
  - WEB-STOP-01: "WEBServer stopped" flood without IP address
  - kissSetup retry: persistent bind failure retries every loop with a log line each time
- Draft:
  - **Unbounded error line is the same defect as no line:** a failure that fires every loop pass (2 ms to 8 ms) floods the console, starves the serial FIFO and buries the line that matters; the fix is not to remove the line. *Check:* each failure line on a periodic path prints once per state change or at most every N seconds, and the failing source is paused (sampling off, retry back-off) with the state shown in `--info` and the web page.

### C2-28 Tool or instrument exits 0 with no data, or measures the wrong thing
- Home: §18.4 Tests That Cannot Fail (extends) | NEW SECTION "Silent Failures" (place after §26), "Instruments"
- Status: extends (§18.4 covers tests; analysis tools, loggers and bench harness are not named)
- Rows: 19 | Yield: high
- Row-lines: 10,58-60,122-123,125,164,194-195,207,228,283,308,311,327-328,330,438
- Evidence:
  - TOOL-04: one non-UTF-8 byte aborts macOS awk at record 71 % with exit code 0, downstream sections truncated
  - d042a5a5: script matched `MH-LoRa:` only, firmware prints no colon since c78adcc5, every packet section reported 0; fixtures carried old form so tests stayed green
  - cac8c024: meshlogger lost a night's heap curves when disk filled
  - TM-50: router reboot killed console session without FIN; logger sat 2.4 h on recv timeouts
  - F1 / test_aprs_corpus: `APRS_GOLDEN_UPDATE` regenerates golden and compares it with itself
  - tdeck `--screencrc`: `tft.readRect` returns a constant, readback evidence void
- Draft:
  - **A verdict from an instrument that was never red:** analysis scripts, loggers, bench harnesses and corpus loaders exit 0 on empty input, a truncated pass, a lost session or a changed log format, and report "healthy" or 0 (LOGAN-F-list, TOOL-04, d042a5a5, 6921ee50, 093e99a8 `FAIL` ignored by three console clients, 6273dbec). *Check:* every tool exits non-zero and prints `n/a` instead of a verdict when its input is empty, when it saw fewer records than expected, when a login or read fails, or when a loader hits `MAX_FRAMES`; run each tool against a known-bad fixture in CI and require red; a golden-update mode writes then fails; a logger has a silence watchdog, keepalive and a disk-space floor; a measurement primitive is proved sensitive before use (readRect on a panel whose MISO is not driven).
  - **A fixture must carry the current format:** tests for log parsers use lines copied from the current firmware, and the parser's grep is anchored on the tag, not the punctuation.
- Flags/tools: run tools with `LC_ALL=C` and `set -euo pipefail`; verify captures are non-empty before counting zero as pass (`verify_captures`).

### C2-29 Merge, patch or CI step skips work and the pipeline stays green
- Home: NEW SECTION "Silent Failures" (place after §26), "Instruments"; cross-reference §20.4
- Status: new
- Rows: 5 | Yield: medium
- Row-lines: 35-36,64,315,433
- Evidence:
  - AU-28: patch marker present but block text changed, patch skipped, changed patch never applied; stale marker now raises
  - 6b409949: CI "Rename Files" ran `mv` with `&` and bare `wait`, a failing `mv` did not fail the job
  - F4 (neo merge): "ours" resolution dropped upstream's KISS server-relay tap, carved function misaligned
  - F5: upstream `--via on/off` BLE answer lost in the fork's hoisted table
- Draft:
  - **Idempotence checks that accept a stale state:** a patch step considers itself done when a marker exists, a CI step backgrounds work and waits without status, a merge resolves to "ours" on a function the fork restructured. *Check:* a patch step asserts the exact current block (raise or upgrade a stale marker); CI shell steps run `set -e` and sequentially; after an upstream merge or cherry-pick, a stub-counter test per ported behaviour fails without it; lint rules forbid the old form (`TG_BLE_ECHO`).

---

## Top patterns

**Reply or echo before the work (C2-12, with C2-24).** `sendMessage()` returned void; the app echo and the gateway uplink ran before `addTxRingEntry()`, so a message dropped from a full ring looked sent on the phone and still reached the central server without any neighbour hearing it (BP-08, BP-L3, up#1115 4.8). T-Deck and the web JS cleared the input right after `send()` and lost the text (BP-09). The same shape: the scheduler printed "send Ping" and decremented the budget while `sendPing()` returned silently in TRACK mode (ping-track), and `updapply` answered OKAY on a failed apply (AUUX-2). *Check:* for each command, endpoint and send path find the line that decides the outcome; the reply, echo, uplink, counter and "armed" flag come after it and depend on it; the callee returns a status type and the client clears input only on `ok`; for void callees read the setting back. → §26.2/§26.3, new section "Silent Failures"

**Persist result never reaches the user (C2-03).** 234 `save_settings()` call sites ignore the return; on ESP32 `Preferences::begin` and every `put*` are unchecked while the handlers set `bReturn = true` and answer as if saved; the checked sibling (`settings_store_nrf52.cpp`: temp file, checked write, rename, `[SETST];save;rename_failed`) shows the recipe. A store at 98.5 % of its buffer overflowed silently with `DO_DEBUG 0` hiding the message (OPT-07, w3-1), and `%lld` on nano printf lost every number at reboot (W3-newlib-nano). *Check:* every persist function returns a status the handler turns into FAIL plus a tagged line, state is kept on failure, and the test compares the full export across a reboot. → §16.2, new section

**Every bounded buffer owns a named drop counter (C2-17, C2-02).** An ignored `xQueueSend` dropped phone frames (BLE-QDROP-01; on nRF52 the FIFO bytes were already consumed), the Bluefruit RX FIFO truncated writes with the overflow callback unset (NB-F10), a table of 16 slots for 42 sections silently omitted probes (INSTR-SLOTS), the socket dropped 87 of 140 datagrams below the firmware (UDP-INGRESS). The fixed form is a counter per ring plus one always-on tagged line, visible on every platform (rxParkPush counters are ESP32-only). *Check:* for each ring, queue, FIFO and fixed table, the full branch increments a named counter that a status line prints; unread eviction raises a generation. → §3.5, new section

**Silent cut at a limit (C2-18).** `encodeAPRS` clamps at 245 B and appends the end bytes (payload cut mid-text, WIRE-02), optional position tags and text are dropped last-first (APRS-TXT-03), `uint8_t blelen+2` wraps at 253 and the frame vanishes with no log (MHEARD-PP-OVERFLOW), the `mcAppend` hop loss has no counter (17 of 20 callers ignore the result). The project's rule: refuse at the sender with a visible error, skip at a relay with `toolong`, never cut. *Check:* each limit has one owner and a reject path; truncation only on code points; truncating prints carry a marker; every input path enforces the same limit as `sendMessage()`. → §19.1, §14.4, new section

**A status function that cannot fail, or a guard that cannot fire (C2-09, C2-10).** `bq27220` getters always `return true` and their retry branches are dead; `touch_gt911_init` prints "Failed" and then returns true into the peripheral table; `onRefuse()` returned a constant for months and its test counted a report from another call; eight NaN guards compared the wrong buffer (N-34). Census: 34 bool/int functions return one constant, 9 hazardous. *Check:* script-scan single-constant returns, then force the failure in a native test with a fake bus; for every guard write the input that must trip it. → §18.4, new section

**Fallback value as data (C2-20, C2-04, C2-05).** A dead I2C bus returns 0xFF from `Wire.read()` and is calibrated as a real reading; NaN becomes 0.0 and a BMP280 reports humidity 0.0; SHT21 returns true with the previous value; a BME280 at 0x76 is "found" as BME680 from an I2C ACK. 0.0 is a plausible value, so downstream cannot tell. *Check:* bus results are tested (`endTransmission`, `requestFrom`, `begin`); presence needs positive evidence (chip ID, valid first read); every getter has a validity flag; failed fields are omitted from frames, not zeroed. → §6.2, §25.1, new section

**The failure line is behind the debug flag (C2-15, C2-16).** 387 debug-flag guards, 11 of 18 judged failure messages hazardous in production (callsign decode errors under `bLORADEBUG`, i2s_write under `bDEBUG`, sensor errors under `bWXDEBUG`); `DEBUG_MSG` compiles away with `DO_DEBUG 0` and "UDP never reaches the Mac" was parked a day as a network fault; a `-D CONFIG_...` flag overridden by sdkconfig.h left the value at 8192 with a green build. *Check:* failure line unconditional, rate-limited and tagged, detail inside the flag; guard macros defined; the artefact scanned for what must be present. → §25.4, §20.5, new section

**A verdict from an instrument that was never red (C2-28).** One non-UTF-8 byte aborted awk at 71 % of the file with exit 0; a log parser matched `MH-LoRa:` after the firmware dropped the colon so every packet section read 0 and the fixtures still passed; the meshlogger lost a night of heap curves when the disk filled. *Check:* a tool exits non-zero with `n/a` on empty or short input, runs against a bad fixture in CI, carries the current log format in its fixtures. → §18.4, new section

---

## Part 3: Proposed new sections

### NEW SECTION "27. Silent Failures" (place after §26)
- Scope: every way a failure of the firmware, or of a tool that watches it, can occur without a log line, counter, error reply or status, or can be reported as success.
- Intro (checklist tone): "The project rule is no silent fails: every failure must be visible (a log line, a counter, an error reply) and never be reported as success. The audits that found most defects in this family did so by asking, at each fallible call, who learns that it failed. The subsections follow the call, the reply, the counter and the instrument in that order."
- Subsections and P-ids:
  - 27.1 Ignored return values of fallible calls: C2-01, C2-02, C2-03, C2-04, C2-06, C2-07, C2-08 (C2-05 detection as 27.1b "Detection by guess")
  - 27.2 Checks that cannot fail: C2-09, C2-10, C2-11
  - 27.3 Success reported without the work: C2-12, C2-13, C2-14
  - 27.4 Failures invisible by construction: C2-15, C2-16, C2-26, C2-27
  - 27.5 Silent loss: C2-17, C2-18, C2-19
  - 27.6 Fallback values as data: C2-20 (with C2-05)
  - 27.7 Status definitions and sender feedback: C2-23, C2-24, C2-25
  - 27.8 Diagnostics and instruments: C2-21, C2-22, C2-28, C2-29
  - 27.9 The remedy set (state the rule positively; see below)
- Absorb or reference:
  - §25.1 Error Handling Completeness: keep as the short entry point, replace its body with "see §27.1" and keep the grep lines; add the begin()/create/alloc/radio-runtime split.
  - §26.2 Stub and No-Op Handlers: stays in §26 (it is a behaviour rule); add one sentence pointing to §27.3 for echo-before-work and status-independent replies. §26.3 "Response sent before the operation is confirmed" moves to §27.3 by reference.
  - §3.5 Queue Overflow: keep the FreeRTOS facts, add "every full branch has a counter, see §27.5".
  - §25.4 Logging Safety: add the rule "failure lines are never gated by a debug flag, see §27.4".
  - §18.4 Tests That Cannot Fail: add "instruments and tools that exit 0 with no data, see §27.8".
  - §16.2 NVS/Flash Persistence Safety: add "write results are checked and surfaced, see §27.1".
  - Highest-Yield block: H1 gains "see §27.3 for echo-before-work", H2 gains "see §27.3 for parse-without-apply", add one new entry for C2-03 and one for C2-17 (counts as M-series candidates).

#### 27.9 The remedy set the project converged on (text to insert)
- **Named drop counter plus an always-on tagged status line.** Every ring, queue and FIFO has a counter incremented at the full branch (`stat_drop_count[prio]`, `BleQueueCounters.dropped`, `extQueueWrite(..., drops, ...)`, `g_overflow`, `g_clamped`) and every failure prints `[TAG];event;detail;k;v` that is not behind a debug flag (`[BLE ];tx_bad`, `[AUDIO];err;queue_full`, `[SETST];save;rename_failed`, `[POS];txtdrop`, `[GW];rx;type;OTHER`, `[WEB];tx;nobuf`). Census counts of that line shape: `;err;` 66, `;drop` 30, `;fail` 35, truncated/_trunc 80, `;nobuf|;nomem` 9, QDROP 6.
- **Refuse at the sender with a visible error.** Length and budget limits are enforced where the text enters (`sendMessage()`, setters, every input path); relays skip with a `toolong` line, never cut. The refusal travels to the client as a status the client acts on (`BpSendResult`, receipts QRS/QRT/QTA/QRV, `PingResult`).
- **All-or-nothing helpers.** `mcAppend` returns false and changes nothing on overflow; encode of the settings store fails as a whole; `aprsFrameFits()` decides before the encode; the caller must count the refusal.
- **Checked store on one platform, unchecked on the other.** Where two platforms implement one function, copy the checked one (`settings_store_nrf52.cpp`: temp file, checked write, rename, one retry, filesystem inventory on failure) over the unchecked one (ESP32 `Preferences`, `msgstoreSavePlatform`).
- **Checked parse helpers.** `cmdArgInt`, `cmdArgNotNumber`, `mcParseInt`, `cmdDecimalComma` replace bare `sscanf`/`atoi`; sites that predate the helper keep the old form, so grep for the old form.
- **Read back to decide OKAY or FAIL** when the callee is void (`web_functions.cpp` setparam for `tdecktheme`); status types where the callee can change.
- **Positive evidence for presence** (chip-ID register, CRC-valid or in-range first read, valid NMEA frame) and a bounded retry; the result recorded so a failed detection is not repeated at every boot.
- **Instruments prove they can be red:** a mutation or fixture of the defect turns the tool red; `n/a` instead of a healthy verdict on empty input.

---

## Unassigned

- 17 (from: archive-defects-1) CA-dio1: claims `radio.setDio1Action` return unchecked; contradicted by row 20 audit#84 (RadioLib returns void). Orchestrator: treat as refuted, row 20 is placed in C2-10 as the evidence.
- 39 (from: backlog-1) LDBG-01 and 393 (from: rca-2) `--loradebug on` also enables and persists `bDisplayInfo/bDisplayRetx`: hidden side effect of a toggle, not a silent failure in the sense of this topic; may belong to C-settings topic.
- 56 (from: backlog-journal-3) ETH-03-SPI-LEAD: hypothesis refuted, nothing silent.
- 118 (from: gitlog-1) ea425785-F3: ack rings filled on boards without socket (inferred); performance, partly covered by 137 (C2-10).
- 131 (from: issues-1) up#284: debug output prints binary garbage; log readability, no failure hidden.
- 151 (from: prs-2) up#1328 QA-RX-03: noise frame ended a repeat; logic defect.
- 170 (from: release) #1327: `--postime` without GPS position misbehaved (cause not stated).
- 181 (from: rest-2) #1053: wrong comments on a cause; documentation drift.
- 224 (from: backlog-2 2nd) SEC-DUMP-01: secrets printed on serial; belongs to §11 / §25.4 (security of logging).
- 244 (from: backlog-journal-2 2nd) E22-01: no low-voltage TX inhibit; power topic.
- 259 (from: catalogue 2nd) N-09: severity withdrawn, dead code in a comment block; the live-code form is C2-11 (`audit#58`, row 199).
- 269 (from: census-bus-init 2nd) census-A17: not traced, inferred; I2C user in vendor tasks (concurrency topic).
- 299 (from: formal-libs 2nd) NB-F6: notify-only characteristic with WRITE property; BLE attack-surface topic.
- 310 (from: gitlog-1 2nd) 3139a4d6-ble: "queued empty items" with no detail.
- 320 (from: gitlog-2 2nd) d7848735: RAK auto-ping unlimited, decision open; not silent.
- 331 (from: gitlog-2 2nd) bfb427a2: wrong mask clears neighbouring bits; type/bitmask topic.
- 338 (from: gitlog-2 2nd) up#1272: INA226 disabled with undocumented cause; unverified.
- 341 (from: issues-1 2nd) up#103 (inferred): debug print lacks first 7 chars.
- 344 (from: issues-1 2nd) up#333: ISR service log, cause not stated.
- 350 (from: plans 2nd) bulk-F1: retry-cap key hash; protocol logic.
- 366 (from: prs-2 2nd) up#1316 1.13: manual OTA did not check Safeboot version; OTA topic.
- 371 (from: prs-2 2nd) SER-JUNK-01: input validation topic.
- 372 (from: quality 2nd) D2-02: shadowed `--softser app0`; belongs to existing §26.5.
- 375 (from: quality 2nd) D5-01: missing `const` on OTA page; memory topic.
- 378 (from: quality 2nd) R3-empty: empty-after-sanitising rule; could join C2-18/C2-19 as a rule (the rule is "drop on every path"); left out because it states a requirement, not a defect.
- 407 (from: release 2nd) CMD-DASH-CAUSE: unicode dash makes a command "wrong"; input validation (maybe C2-24: user sees "wrong command").
- 412 (from: rest-1 2nd) BP-11: receipt loop blocked silently by design; protocol.
- 413 (from: rest-2 2nd) mcapp command routing (external project).
- 415 (from: review-dir-2 2nd) DM3-F8: stranded store entries; state topic.
- 416 (from: review-dir-2 2nd) DRY-R05: duplicated send helpers, intent unclear; DRY topic.
- 419 (from: suites-1 2nd) BLE-IOS-NAME-01: advertising name; not silent failure.
- 431 (from: suites-4 2nd) FORMAL-02-W7b: differential web test; test method.
- 439 (from: workflow-rules/notes 2nd) EXT-01 `--extudpip` stale buffer (note, unverified).

Spot-check candidates (inside patterns):
- 57 and 136 (AUUX-2, au-ux#2) are the same defect from two gatherers; 31 vs 11 (ping-track) and 12 vs 32 (ping ring) and 28/51/103 (BP-08) and 29/104/242 (BP-09) are duplicate reports of one defect; counted as separate rows as given. Pattern evidence cites each defect once.
- 6 BP-H2 vs 52 BP-10-H1H2H3 vs 61/138/160 QRT-F5: one root cause family (-1 collapse), distinct fixes (BP-10 vs QRT).
- 274 CEN-18 is marked "(inferred from API)": it supports C2-01 only as a sub-point, never as sole evidence.
- 3 rows with weak "silent" content assigned for lack of a better home: 173 UART-TX-RING (cause not stated, C2-17), 342 up#154 (cause not stated, C2-21), 345 up#562 (inferred, C2-21).
- 100 census-A4 and 69/68 census (clean) rows are positive examples; they are evidence for the remedy, not defects. They are counted in C2-12, C2-02.
- Counts quoted from rows that look inconsistent: sscanf total 79 (census-bus-init, re-run) vs 85 (census-numeric, includes tools); snprintf 1042 (census-silent) vs 1043 (re-run).

## Coverage ledger

rows in topic file: 438; assigned: 404; unassigned: 34; patterns: 29 (new 14, extends 15, covered 0)
