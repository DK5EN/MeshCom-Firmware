# X: integer overflow, wrap and time arithmetic

Source: census-intoverflow-time.md (48 rows). Siblings: C1-types-language.md (C1-12, C1-13, C1-14, C1-27), B2-timing.md (B2-21, B2-26 to B2-31, B2-34 to B2-36, B2-45). Census rows are live-code observations, not confirmed defects.

## Part 1: patterns

### X-01 Sum or difference formed in the narrow type that stores it, and integer promotion that hides the wrap on one platform
- Home: §4.4 Integer Overflow in Size Calculations
- Status: extends (§4.4 names BUG-07/08; it lacks the "judge the sum in the type that stores it" rule, the promotion difference between ESP32 and nRF52 and the live-tree census)
- Rows: 6 | Yield: high
- Evidence: JSN-01/UP-01: `uint8_t blelen + 2` wraps to 0/1 at 253+ chars, frame lost silently; BUG-08/N-04: `len+4` in one byte, then `blelen-4` copies about SIZE_MAX; APP-TEXTLEN-01: `setUint8(0, txt_len + 2)` cuts 254+ byte texts; census-A1: 355 `len|size - N` sites, 2 store into `uint8_t`, 0 hazardous; census-A1b: 3 live `blelen + 2` references now clamped by `BLE_JSON_PAYLOAD_MAX = 244`
- Draft:
  - **Arithmetic in the narrow type before widening:** `uint8_t n = len + k` wraps modulo 256, while the same line on nRF52 is promoted to `int` and works, so the bench board hid the ESP32 failure (JSN-01/UP-01, C02). The wrap sits two functions away from the clamp: `len` in 252..255 passes the clamp, `len + 4` wraps to 0..3, and the consumer's `memcpy(dst, src, blelen - 4)` promotes to negative `int` and converts to about `SIZE_MAX` (BUG-08/N-04). The same shape exists in the mobile app (`setUint8(txt_len + 2)`, APP-TEXTLEN-01). Census: after those fixes only 2 of 355 `len|size - N` sites store into `uint8_t` (ble_phone_frame.h:73 behind an `out_size` guard, bq27220.cpp:69 constant small), and the remaining `blelen + 2` sums are formed in a wider type and clamped (census-A1, census-A1b). *Check:* for every `uint8_t`/`uint16_t` destination, write the widest possible value of the right-hand side and prove it fits (`static_assert(MAX + HEADER <= 255)`); form the sum in `size_t`, clamp, then narrow once; clamps reserve the header bytes (`len > CAP - header`). Test at 0, 1, MAX-1, MAX, MAX+1 on both platforms. Remaining risk sits in files without a native test (t-deck, t-deck-pro, web_functions, esp32_main). See also C1-12 (same mechanism, wire-format view) and C1-27 (promotion classics).
- Grep:
  - grep -rnE "uint8_t\s+\w+\s*=\s*\w*(len|size)\w*\s*[-+]" src   # style regex; census found 2 sites
  - grep -rn "blelen *+ *2" src   # 3 live references at census time
- Flags/tools: -Wconversion (not enabled, census-A7); CBMC or a boundary test per frame builder

### X-02 Unsigned subtraction that goes below zero, and a missing minimum-length check, become a huge length
- Home: §19.2 Signed/Unsigned Comparison Mismatch (and §4.4 bullet "length-minus-header underflow")
- Status: extends (§19.2 lists `-1` and `snprintf`; it lacks the running-offset `sizeof(buf) - p` form, the `return -1` from an unsigned function and the displayed-countdown case)
- Rows: 10 | Yield: high
- Evidence: BUG-07: BLE 0xA0 length underflow made oversized messages; BUG-10/BUG-13/SEC-06/BUG-12: reads past received length, no minimum frame length; A-1..A-4: two `return -1` from an `unsigned long` function wrap to 4294967295; POSINFO-NEXT-01: `due - now` shows about 4,294,967 s at six sites; C02-strncat: `strncat(dst, src, sizeof(dst)-1)` bounds the source, 111 bytes into `char[100]`; census-A2: 209 `strlen|sizeof - N` sites, 2 running-offset forms guarded
- Draft:
  - **Subtraction of unsigned operands without a prior order check:** `len - header` with `len < header`, `due - now` after the due time passed (the NEXT counter showed about 4,294,967 s for the 30 s between due and send, POSINFO-NEXT-01), and `return -1` from a function returning `unsigned long`, which the caller's `> 0` test accepts as 4294967295 (A-1..A-4). Handlers that read a fixed number of bytes without a minimum-length gate are the same defect seen from the reader (BUG-10, BUG-13, SEC-06/BUG-12, BUG-07). *Check:* for every `a - b` on unsigned or `size_t` operands, find the dominating `a >= b` (or compare first and subtract after); countdowns clamp at zero (`posinfo_next.h` pattern); negative sentinel returns use a signed type; every parser has a minimum-length check before the first fixed-offset read. See also C1-14.
  - **Remaining-room arithmetic:** the running-offset form `snprintf(buf + p, sizeof(buf) - p, ...)` wraps if `p > sizeof(buf)`; census found 2 live sites (batt_function_old.cpp:887 with `int p`, instrument.cpp:616 with `size_t n`), both guarded by a loop condition (`p >= sizeof-8`, `n < sizeof-16`), so the wrap is unreachable but fails if the guard is removed (census-A2). `strncat(dst, src, sizeof(dst)-1)` limits the source, not the remaining room (C02-strncat, fixed 2026-09-02). *Check:* every bound passed to `strncat`/`snprintf` is computed from the space left, and the guard that keeps `p <= sizeof` is next to the call.
- Grep:
  - grep -rnE "(strlen|sizeof)\([^)]*\) *- *[0-9a-zA-Z_]+" src   # 209 hits, mostly array minus one
  - grep -rnE "snprintf\([a-z_]+ *\+ *[a-z_]+, *sizeof\([a-z_]+\) *- *[a-z_]+" src   # running-offset form
- Flags/tools: -Wsign-conversion (not enabled), -Wtype-limits (in -Wextra, active); UBSan `-fsanitize=implicit-conversion` on clang host

### X-03 32-bit multiplication in unit conversions and missing UL/ULL
- Home: §4.4 Integer Overflow in Size Calculations (add bullet on unit conversion)
- Status: new
- Rows: 2 | Yield: medium
- Evidence: census-A3: 11 sites `x * 60 * 1000`, 6 judged, 0 hazardous, several lack `UL`; census-A3b: `interval_s * 1000u` in posinfoDue wraps at 4,294,967 s (49.7 days), setter range not checked here
- Draft:
  - **Seconds or minutes to milliseconds in 32 bits:** `minutes * 60 * 1000` and `interval_s * 1000u` overflow `uint32_t` at 4,294,967 s (49.7 days); a literal product without `UL` is `int` and overflows at 2^31 (24.8 days of seconds, 35 minutes of milliseconds). Census: 11 sites, worst case `node_parm_time` clamped 5..120 gives 7.2e6, literal products stay under 2^31, several lack `UL`; `posinfoDue` multiplies a setting by `1000u` and is safe only while the setter range is small (cause: inferred, census-A3b). `unsigned long` is 32-bit on both targets but 64-bit on the macOS/Linux test host, so a host test cannot see the wrap. *Check:* for every unit conversion list the maximum of the input (from the setter clamp, not from the default), compute the product, and require either a clamp at the setter, a `uint64_t` intermediate or a named constant with `UL`; add a test with the maximum input and with `uint32_t` types (see X-08).
- Grep:
  - grep -rnE "\* *60 *\* *1000|\* *1000 *\* *60" src   # census: 11 sites
  - grep -rnE "\* *1000u?\b" src/posinfo_timer.h
- Flags/tools: -Woverflow (in -Wall, constants only); -fsanitize=signed-integer-overflow on host with explicit `uint32_t`

### X-04 Loop counter narrower than its bound
- Home: §19.1 Implicit Narrowing Conversions (add bullet)
- Status: new
- Rows: 1 (census, 77 sites) | Yield: low
- Evidence: census-A4: 77 `for (uint8_t i...)` loops, 12 judged against their bound, 0 hazardous; safe only while the bound is itself `uint8_t` or a small constant (SPS_BINS=33, `s_nsent`, `s_nlog`, `s_action_ring_count`, BF_ATTACH_MAX)
- Draft:
  - **`for (uint8_t i = 0; i < n; i++)` loops forever when `n > 255`:** the counter wraps to 0 before `i < n` fails. Census: 77 sites, all 12 judged ones safe because the bound is a `uint8_t` field or a constant below 256 (src/ltr390.cpp:24, src/byte_fifo.cpp:258, src/msgstore.cpp:60,214, src/rm_format.h:574, src/spectral_sweep.h:27); the safety is a property of the bound's type, which a later widening of the bound silently breaks. *Check:* for every narrow loop counter, name the bound's type and maximum; if the bound is `size_t`, a constant that may grow or a value from a frame, widen the counter. Add `static_assert(BOUND <= 255)` beside constant bounds.
- Grep: grep -rnE "for *\((uint8_t|char|int8_t) +[a-z]+ *= *0 *; *[a-z]+ *<" src   # 77 hits; narrowed to len|size|count bounds -> 6
- Flags/tools: -Wtype-limits (comparison always true), -Wextra

### X-05 Counters and ids that wrap: what happens at the wrap
- Home: §19.1 Implicit Narrowing Conversions (add bullet) and §14.4 MeshCom Protocol Safety
- Status: new
- Rows: 3 | Yield: medium
- Evidence: census-A4b: `msgIdAdvance()` folds into 0..999, 6 call sites, 0 raw `node_msgid++`; ADR-M3: ids reappear, zombie detection treats spans over 1 h as wraps; BP-04: `msg_id = millis()` collides within one millisecond and hands out 0 at rollover
- Draft:
  - **Every counter or id has a width, a wrap point and a defined behaviour at the wrap:** the message id wraps at 999 by design, so ids reappear within hours on busy nodes, dedup keys `(gw_id<<10)|counter` repeat after 1000 frames and analysis must treat spans over 1 h as wraps, not as zombies (ADR-M3, census-A4b). One helper (`msgIdAdvance()`, signed-safe modulo, 6 call sites, 0 raw increments at census) is the only writer. An id taken from `millis()` collides for two frames in the same millisecond and returns 0 once per 49.7 days (BP-04). *Check:* grep every `++` and `= millis()` on an id or sequence field; require the single advance helper; write down what a reappearing id does to dedup, ACK matching and metrics; test the wrap value (999 to 0) and the first id after boot. See also B2-29.
- Grep:
  - grep -rnE "node_msgid *(\+\+|\+=)" src   # census: 0 live hits (one comment)
  - grep -rnE "msg_id *= *millis" src
- Flags/tools: none specific; wrap test at counter maximum

### X-06 Signed overflow and lossy conversions, including a negative float converted to an unsigned type
- Home: §19.1 Implicit Narrowing Conversions (add bullet)
- Status: extends (C1-27 states the classics without an instance; here is a live open site)
- Rows: 3 | Yield: medium
- Evidence: census-S3: `unsigned long ot = (unsigned long)(node_utcoff * 3600.0)` at loop_functions.cpp:1013 and lv_obj_functions.cpp:5309-5313, negative offset is UB; ADVISOR-L2: fixed at 5 sites by an `int32_t` detour, this one not changed; census-A5: 25 `(int8_t)` casts and 6 `abs()/labs()` sites, 0 hazardous
- Draft:
  - **Float-to-unsigned conversion of a negative value is undefined behaviour:** `(unsigned long)(node_utcoff * 3600.0)` with `node_utcoff = -5.0` saturates to 0 on ARM and is implementation-defined on Xtensa, so a node in America may return local time as UTC (cause: inferred, census-S3). The project fixed five sites with `(uint32_t)(int32_t)(x)` (ADVISOR-L2) and left the sixth; the code comment in the fixed files already names the rule. *Check:* grep every cast of a `float`/`double` to `unsigned`/`uint32_t`/`unsigned long` and require an `int32_t` detour (or a range check) when the value can be negative; when one site is fixed, sweep the whole family (one helper for "offset seconds", see X-14). Census of the other lossy forms: `(int8_t)` stores of SNR/elevation narrow from `int` and are in range (gps_skyplot.cpp:77-79, capture_functions.cpp:176), `labs(cn - cp)` is on signed values (pos_grid_hold.cpp:48), no `abs()` of an unsigned difference (census-A5). Also list `(int8_t)(dbm*4)`-style scaled stores: census found none.
- Grep:
  - grep -rnE "\((unsigned long|uint32_t)\) *\(.*(utcoff|\* *3600)" src
  - grep -rnE "\(int8_t\) *[(a-z]" src   # census: 25 hits
  - grep -rnE "\babs\(|labs\(" src   # census: 6 hits
- Flags/tools: -fsanitize=float-cast-overflow (clang host, not in any env); -Wconversion (not enabled)

### X-07 Shift and mask slips
- Home: §19.1 Implicit Narrowing Conversions (add bullet; cross-ref C1-27 shifts)
- Status: extends (C1-27 names shifts as a classic; this adds the live byte-assembly slip)
- Rows: 1 (census) | Yield: low
- Evidence: census-A6: 13 `1 << x` sites, 9 judged, 1 hazardous: `tbuffer[0] << 24` at web_functions.cpp:3601 promotes `uint8_t` to `int` and shifts a value >= 0x80 into the sign bit
- Draft:
  - **Byte-assembly shifts promote to `int`:** `tbuffer[0] << 24` with `tbuffer[0] >= 0x80` is signed-overflow UB before C++20 and then lands in an `unsigned long`; gcc happens to produce the right bits, but another compiler or UBSan need not (census-A6, open). Other sites were safe: `nbr_mask.h` uses `(uint64_t)1 <<`, `1 << zoom` is bounded, `uint16_t bitmask = 1 << t_io` with `t_io` 0..15 fits (web_setup.cpp:778). *Check:* every `byte << n` with `n >= 8` casts the operand first (`(uint32_t)b << 24`); every `1 << n` uses a literal as wide as the target (`1UL`, `(uint64_t)1`) and a proven `n < width`; a mask stored in `uint16_t` is checked against the highest bit used. See also C1-22 and C1-27.
- Grep:
  - grep -rnE "[^a-zA-Z_0-9u]1 *<< *[a-zA-Z_(]" src   # census: 13 hits
  - grep -rnE "\[[0-9]\] *<< *(8|16|24)" src
- Flags/tools: -Wshift-negative-value (in -Wextra); -Wshift-overflow=2 (not enabled); UBSan shift

### X-08 Compiler and sanitizer coverage per environment, and a 64-bit host that cannot see a 32-bit wrap
- Home: Appendix B.9 Compile-Time Safety (add rule) and §19.1 (cross-ref)
- Status: extends (B.9 mandates `-Wall -Wextra -Werror`; it does not say which integer warnings and sanitizers that actually enables)
- Rows: 2 | Yield: high
- Evidence: census-A7: `-Wall -Wextra -Wformat=2 -Werror` in `build_src_flags`; 0 hits for `-Wconversion`, `-Wsign-conversion`, `-Wshift-overflow=2`, `-fwrapv`, `-ftrapv`; UBSan with ASan in 32 of 157 `[env:native*]` envs and no board env; C02: `unsigned long` 4 bytes on target and 8 on host, rollover test passed on host and failed on the node
- Draft:
  - **State which integer checks each build environment really has:** MeshCom builds `src/` of the nRF52 and ESP32 envs with `-Wall -Wextra -Wformat=2 -Werror` (vendor code carved out). `-Wall` brings `-Wsign-compare` and `-Woverflow`, `-Wextra` brings `-Wtype-limits` and `-Wshift-negative-value`. Not present: `-Wconversion`, `-Wsign-conversion`, `-Wshift-overflow=2`, `-fwrapv`, `-ftrapv` (0 hits in platformio.ini). Sanitizers: UBSan with ASan runs in 32 of 157 native envs (aprs, parsers, conf_frame, dedup, web_*, xml), in no board env; the neighbour matrix, clock_tick, uptime_min, posinfo and tz suites are not sanitised (census-A7). Narrowing is therefore found by review and wire tests only. *Check:* list per env which of these flags and sanitizers are active; run a one-off `-Wconversion -Wsign-conversion` build of `src/` and triage the delta (code-quality-2.0 measured 425 `-Wconversion` warnings); put every suite that does integer or time arithmetic into a sanitised env.
  - **A 64-bit host cannot test a 32-bit wrap:** `unsigned long` is 8 bytes on the macOS/Linux test host and 4 on both targets, so a rollover test that uses `unsigned long` passes on the host and fails on the node, and `blelen+2` promotes differently per platform write overload (C02). *Check:* host tests and shims use `uint32_t`/`int32_t`, the native `millis()` returns `uint32_t`, and every state-machine and timer test adds a case at `UINT32_MAX - 100` (teleport tests such as test_nbr_matrix, test_millis_rollover). See also C1-13.
- Grep:
  - grep -nE "Wconversion|Wsign|Wtype-limits|Wshift|Woverflow|fwrapv|ftrapv" platformio.ini   # census: 0 hits
  - grep -c fsanitize platformio.ini   # census: 32 mentions in 32 envs
  - grep -rnE "unsigned long" test src/meshcom_settings.h   # 4 B target, 8 B host
- Flags/tools: -Wconversion, -Wsign-conversion, -Wshift-overflow=2, -fsanitize=undefined,integer (clang), `-fsanitize=signed-integer-overflow,shift`

### X-09 Wrap-unsafe millis() comparisons, the helpers that exist, and the sites that bypass them
- Home: §17.5 millis() Wraparound Safety
- Status: extends (§17.5 gives the rule and the 33-site field failure; it lacks the reversed spelling that escaped two sweeps, the census counts and the absent shared helper)
- Rows: 6 | Yield: high
- Evidence: census-S1: `lastsavePOSPersistence + 30000 > millis()` at t-deck/lv_obj_functions.cpp:4464, the last live reversed form; N-08: about 25 comparisons rewritten, reversed `(X) < millis()` escaped the first grep with 4 more sites; C12-a: T-Deck map timer `timer + 30000 < millis()` latched after 49.7 days; census-B1: 974 `millis()`, 214 `millis() - x`, 67 `(int32_t)` deadline shapes, 1 unsafe; census-B1d: no project-wide elapsed helper; TXRING-AGE: stale-drop age compare must survive the wrap, 13 stale drops and 0 stuck rings in the 2026-09-01 soak
- Draft:
  - **Additive deadline compared with `millis()`:** `last + N > millis()` and `X < millis()` become true for a long time once the sum wraps, so the action is skipped or fires every pass. The first sweep (N-08) missed the reversed spelling, a second sweep missed the T-Deck map timer (C12-a), and a third left the T-Deck SD-position save (census-S1, open): the sweeps were per-site patches and each missed a copy. Census at fork-dev: 974 `millis()` occurrences, 214 `millis() - x`, about 119 plain `(millis()-x) >= N`, 67 `(int32_t)(a-b)` deadline shapes, 1 unsafe shape. Every wrap defect in the record came from a second, unconverted copy of an idiom (N-08, C12-a, NC-01/02, uptime-min). *Check:* run both greps (reversed and forward); every hit must be `(uint32_t)(now - t) >= N` for an interval or `(int32_t)(now - deadline) >= 0` for a deadline; assignments `X = millis() + N` are safe only if every consumer uses the signed delta (read the consumer, 5 such assignments in census). Back the fix with a scanner that must return zero and a wrap test (`test_millis_rollover`).
  - **Central helpers exist but there is no general one:** `clockTickDue/Step` (clock_tick.h), `uptimeMin16` (46 references, 0 raw `(uint16_t)(millis()/60000)` left), `msgIdAdvance`, `posinfoDue`, `rtcRefreshDue`, `reached()` (fw_update.h:541), `tzReanchor`. Every other module writes its own `(int32_t)(millis()-x) >= 0` or `(uint32_t)(millis()-x) >= N`, and esp32_main.cpp:4811 mixes forms (`(int32_t)(millis() - (lTELE_TIMER + 15*60*1000)) > 0`). The spelling `> 0` versus `>= 0` differs between sites, so a deadline fires one tick later in the `> 0` form (census-B1d). *Check:* one `timeReached(now, deadline)` and one `elapsedMs(now, since)` in a shared header, a scanner for raw forms, and a decision whether `>` or `>=` is the project convention.
- Grep:
  - grep -rnE "millis\(\) *[<>]=? *[A-Za-z_>.]+ *\+|[A-Za-z_>.\]]+ *\+ *[A-Za-z_0-9>.]+ *[<>]=? *millis\(\)" src   # census: 1 hit (lv_obj_functions.cpp:4464)
  - grep -rnE "millis\(\) *- *" src   # 214
  - grep -rnE "\(int32_t\) *\(.*(millis|now)" src   # 67
  - grep -rnE "(Deadline|until|At|expire|next)[A-Za-z_]* *= *millis\(\) *\+" src   # 5 (safe if consumer signed)
- Flags/tools: scanner CQ2-C12a style (must return zero); test_millis_rollover; native clock at 0xFFFFFFF0

### X-10 Absolute-uptime tests `millis() > N` that mean "shortly after boot"
- Home: §17.5 millis() Wraparound Safety
- Status: new
- Rows: 1 (census, 5 sites) | Yield: low
- Evidence: census-B1b: 5 sites `millis() > 30000`, `>= 120000UL`, `millis() > 100000 && millis() < 130000 && bPosFirst` (esp32_main.cpp:5290, nrf52_main.cpp:2330, loop_actions_esp32.cpp:170); 1 minor
- Draft:
  - **A comparison of `millis()` with a constant is a boot-window test, and it is wrong at the wrap:** `millis() > 100000 && millis() < 130000` means "the first fix window after boot"; after the 49.7-day wrap on nRF52 it re-opens for 30 s (ESP32 does not wrap there, per uptime_min.h:15-17, not verified in the project core), and `millis() > 30000` is false for a day-scale uptime after the wrap. *Check:* grep `millis() *[<>]`; each hit must be a boot-settle gate with a boot-time stamp (`bootDone` flag set once) rather than an absolute uptime compare, or must be documented as boot-only.
- Grep: grep -rnE "millis\(\) *[<>]" src   # census: 5 hits
- Flags/tools: none

### X-11 Elapsed time in signed or narrow types, "last event = 0" initialisation, and cross-task deltas
- Home: §17.5 millis() Wraparound Safety
- Status: extends (see also B2-27, B2-28; census adds the live sentinel inventory)
- Rows: 2 | Yield: medium
- Evidence: census-B1c: 27 `uint32_t|unsigned long last/prev/start* = 0` initialisers, 6 judged, deadlines use `!= 0` guards, `rtc_offset.h` stores `millis() | 1`; TM-46: unsigned delta of two stamps written by different tasks wrapped to about 2^32 and aborted a healthy OTA upload
- Draft:
  - **Sentinel zero and the cross-task stamp:** a `last = 0` initialiser with `(now - last) >= N` fires at boot (intended in all 6 judged census sites, e.g. `lastPosSave == 0 ||` at gps_functions.cpp:1280), but with `(now - last) < N` it reads as "just happened" for the first window (see B2-28). Deadline sentinels use `!= 0` and fail only if the deadline equals 0 (1 in 2^32); `rtc_offset.h` avoids this with `millis() | 1`. A delta between a stamp written by another task and a `now` read earlier underflows to about 2^32 (TM-46, fixed with signed deltas and `volatile`). *Check:* for each static timestamp state what the test returns at boot and at `now = 0`; use `| 1` or a valid flag; elapsed values are `uint32_t` (or `int32_t` by intent, never `int` or `int16_t`), read `now` after the stamp or tolerate negative deltas, and mark cross-task stamps `volatile`/atomic.
- Grep:
  - grep -rnE "(uint32_t|unsigned long) +(last|prev|start)[A-Za-z_]* *= *0" src   # census: 27 hits
- Flags/tools: ThreadSanitizer not available on target; native test with `now = 0` and `now = 0xFFFFFFFF`

### X-12 Tick versus millisecond confusion
- Home: §17.5 millis() Wraparound Safety (add bullet; cross-ref §3.4)
- Status: extends (B2-21 covers the unit rule; this adds the census counts and the platform difference of one tick)
- Rows: 1 (census) | Yield: low
- Evidence: census-B2: 26 `vTaskDelay(` calls and 23 `pdMS_TO_TICKS` uses; all raw `vTaskDelay(N)` are 1 or 2 (yield); raw `xSemaphoreTake(g_task_sem, 10)` at nrf52_main.cpp:1144 is 10 ms on nRF52 and would be 100 ms on ESP32; 12 judged, 0 hazardous
- Draft:
  - **A raw number passed to a FreeRTOS call is a tick count, not milliseconds:** the tick is 1 ms on nRF52 and 10 ms on ESP32 at the default 100 Hz, so `vTaskDelay(1)` yields 1 ms or 10 ms and `xSemaphoreTake(sem, 10)` waits 10 ms or 100 ms (census-B2). Census: every raw `vTaskDelay` is 1 or 2 with a comment naming ticks (esp32_audio.cpp:551-552 notes the 10 ms); one raw timeout remains (nrf52_main.cpp:1144). *Check:* grep `vTaskDelay(`, `xSemaphoreTake(`, `xQueueReceive(`, `ulTaskNotifyTake(`; any argument that is not `pdMS_TO_TICKS(...)`, `portMAX_DELAY`, 0 or a commented yield gets converted; confirm `configTICK_RATE_HZ` per platform.
- Grep:
  - grep -rnE "vTaskDelay\(" src   # census: 26
  - grep -rn pdMS_TO_TICKS src   # census: 23
- Flags/tools: none

### X-13 Narrow or scaled time fields, and derived intervals with no lower clamp
- Home: §17.5 millis() Wraparound Safety (and §19.1)
- Status: extends (see also B2-29; adds the "2^32 ms is not a multiple of 65536 min" mechanism as a general rule and the zero-latching interval)
- Rows: 2 | Yield: high
- Evidence: BUG-uptime-min (CHANGELOG-neo 121): `(uint16_t)(millis()/60000)` jumps 6046 to 0 at the 49.7-day wrap and the next `nbrSweep()` aged every row, wiping the matrix; 8-bit stamps were off by 98 min; fix `uptimeMin16()` at 39 sites; hey-storm trickle floor: `min(trickle_interval_ms*2, MAX)` has no lower clamp and latches at 0
- Draft:
  - **A scaled or truncated time field has its own wrap point, which is not the millis wrap:** 2^32 ms is not a multiple of 65536 minutes, so a 16-bit minute stamp jumps from 6046 to 0 at the millis wrap and an aging sweep sees every entry as old; an 8-bit stamp is wrong by 98 minutes (BUG-uptime-min). The fix counts the wraps in one helper and all 46 references now go through it (0 raw casts left, census-B1d). A doubling interval with only an upper clamp (`min(x*2, MAX)`) never recovers from 0 (hey-storm trickle floor, fix `max(..., MIN)`). *Check:* for each stored time field give width, unit, wrap period and the comparison used; require a helper that handles the millis wrap; clamp derived intervals on both sides; test both wraps independently.
- Grep: grep -rnE "\(uint16_t\) *\(?millis|\(uint8_t\) *\(?millis" src   # census: 0 raw casts left
- Flags/tools: native test with clock at 2^32 - 100 and a 16-bit field at its maximum

### X-14 Wall-clock arithmetic: mktime with tm_isdst unset, UTC offset maths, static buffers, duplicated offset expression
- Home: NEW SECTION "Clock, Time Zone and DST"
- Status: extends (B2-34 covers offset-applied-twice; this adds the struct tm, rounding, static buffer and duplication sites)
- Rows: 5 | Yield: medium
- Evidence: census-S2: `tm_isdst` never assigned anywhere in `src` (0 hits), locals filled field by field before `mktime` at loop_functions.cpp:1001-1012, clock.cpp:560-569; census-S4: `getUnixClock() + (uint32_t)(int32_t)(utcoff*3600.0)` repeated at 4 sites plus 2 other roundings; census-S5: `gmtime` at web_functions.cpp:3603 and `localtime` at time_functions.cpp:95 use the static buffer; census-B4b: 88 `node_utcoff` references, `TimeSpan(utcoff*60*60)` truncates; census-B4c: 62 time-API hits, reentrant forms at clock.cpp:119, mh_phone.cpp:94
- Draft:
  - **`struct tm` filled by hand and passed to `mktime`:** `tm_isdst` (and `tm_wday/tm_yday`) stay stack garbage because the locals are assigned field by field; with libc TZ unset it is usually harmless, but a positive value can shift the epoch by one hour (cause: inferred, census-S2). *Check:* every `struct tm` is `= {}` and sets `tm_isdst = 0` (or -1 by intent) before `mktime`; prefer the project's days-from-civil helpers (1970 epoch everywhere, no 1980/2000 bases) over `mktime` in firmware.
  - **Offset maths written in many places:** the UTC-to-node-epoch expression `getUnixClock() + (uint32_t)(int32_t)(utcoff*3600.0)` is repeated at mh_phone.cpp:71, topo_ui.cpp:245, lv_obj_functions.cpp:5313, ui_deckpro.cpp:1286, with other rounding in cet_age.h:191 (+-0.5) and loop_functions.cpp:3247; `rtcOffsetSec` uses `lroundf`; `TimeSpan(utcoff*60*60)` truncates a non-whole-second offset (phone_commands.cpp:453, command_functions.cpp:1455). Half-hour (5.5, -3.5) and quarter-hour (0.75) offsets are the test values. *Check:* one `offsetSeconds()` helper, a test with -5.5, -3.5, 0, 0.75, 5.5, and a grep that returns the helper only.
  - **Static-buffer time conversions:** `gmtime(&t)` (web push path, web_functions.cpp:3603) and `localtime(&t)` into `strftime` (time_functions.cpp:95) share one buffer between tasks (inferred: web task versus loop); the project uses `gmtime_r/localtime_r` elsewhere. *Check:* grep `gmtime\(|localtime\(` and require the `_r` form. Day and year rollover: test 23:59:59 on 31 December, 29 February and a DST day with the helpers.
- Grep:
  - grep -rnE "mktime|gmtime\(|localtime\(" src   # census: 12 hits
  - grep -rn tm_isdst src   # census: 0 hits
  - grep -rnE "node_utcoff *\* *(3600|60)" src   # 12 of 88 node_utcoff references
  - grep -rnE "time_t|mktime|gmtime|localtime|strftime" src   # 62 hits (non-t-deck-pro)
- Flags/tools: -Wmaybe-uninitialized (partial); cppcheck uninitvar; native tz and clock suites with offset table

### X-15 32-bit epoch overflow in stamp assembly (2038)
- Home: §17.5 millis() Wraparound Safety (epoch bullet; see B2-45)
- Status: extends (B2-45 has no MeshCom instance; the census gives two)
- Rows: 1 | Yield: low
- Evidence: census-S6: `unix_time + (long)(node_utcoff*60*60)` stays 32-bit on nRF52 and ESP32, a stamp above 2^31 overflows in 2038 (web_functions.cpp:3595-3602, mh_phone.cpp:60-70); mh_phone.cpp:60 documents the 32-bit `time_t` overflow of `mktime` for an unset clock
- Draft:
  - **RX timestamp assembled in `unsigned long` plus a signed offset:** the result is 32-bit on both targets and `time_t` may be 32-bit on nRF52, so a stamp past 2^31 (2038-01-19) overflows and `gmtime` returns a 1901 date (census-S6, open, low). The same mechanism with an unset clock gives the immediate case: `mktime` of year 0 returns an overflow value on 32-bit `time_t` (see X-16). *Check:* list every epoch field in settings, on-air frames and logs with its width and signedness; test with epoch 2^31 and 2^32 - 1 and with a date in 2040.
- Grep: grep -rnE "int32_t.*(epoch|time)|\(long\) *time|\(int\) *time|unix_time *\+" src
- Flags/tools: `-Wconversion` for `time_t` narrowing; host test with `-D_TIME_BITS=64` versus 32-bit

### X-16 Clock validity: several "year is plausible" thresholds, and time used before it is set
- Home: NEW SECTION "Clock, Time Zone and DST"
- Status: extends (B2-30 covers wall-clock ageing; this adds the missing predicate, the threshold inventory and the unset-clock arithmetic)
- Rows: 4 | Yield: high
- Evidence: census-B4a: `node_date_year` compared with `< 2025`, `>= 2025`, `> 2023`, `< 2024` at 18 sites, only fw_tls_time.h is stricter; NC-01/NC-02: epoch garbage without NTP/GPS made every mheard entry expire, NCNT 0, nine sites over three rounds; ADVISOR-R1: unset clock gives `node_date_year` 0, `mktime` overflows on 32-bit and passes `>= 2025` on ESP32; census-S6 (mh_phone.cpp:60 documents the same)
- Draft:
  - **One validity predicate, used before any maths:** `node_date_year` is tested against 2023, 2024 and 2025 at 18 sites (mh_phone.cpp:69, topo_ui.cpp:82,200,222, command_functions.cpp:8078, lora_functions.cpp:744, rm_runtime.cpp:463, lv_obj_functions.cpp:5296, ui_deckpro.cpp:1267, esp32_main.cpp:4633,4690,4717, fw_update_net.cpp:2372), so a clock set to 2024 passes some gates and fails others (census-B4a). Time used while the clock is unset is garbage: `mktime` of year 0 returns an overflow value on 32-bit `time_t` and a far-future year on ESP32 that passes the `>= 2025` test (ADVISOR-R1); wall-clock ageing declared every mheard entry expired (NC-01/02, fixed with millis stamps, epoch for display only). *Check:* one `clockValid()` (floor taken from the build epoch, as `fw_tls_time.h` does) and a grep that finds no raw year literal; every function that builds an epoch tests it first (`mhNodeEpoch()` pattern); ageing never reads wall time (see B2-30). Test with no clock set, with 2024, and with the clock jumping forward.
- Grep: grep -rnE "node_date_year *(<|>|>=|<=) *[0-9]+" src   # census: 18 hits (2023/2024/2025)
- Flags/tools: none

### X-17 Drift from counting ticks or re-arming on "now", and timers reset every pass
- Home: NEW SECTION "Timers, Holds and Rate Limits"
- Status: extends (see also B2-35, B2-36; one MeshCom instance plus the general rule)
- Rows: 1 | Yield: medium
- Evidence: CLK-01 F3: `Clock::CheckEvent()` counted exactly one second per call and dropped late ticks, a free-running node lost 11-17 s per hour, invisible while NTP/GPS reset the clock; fix `clockTickStep` counts whole elapsed seconds and keeps the remainder (test_clock_tick)
- Draft:
  - **Periodic work that re-arms with `last = millis()` or counts calls drifts by the loop latency:** `last = now` after a late pass loses the lateness every period, so a 1 s task on a loop with 5 ms jitter runs slow and a blocked pass drops ticks (CLK-01 F3: 11-17 s per hour). *Check:* for every periodic action choose the semantics: fixed-rate (`last += period` while `(now - last) >= period`, with a catch-up cap) or fixed-delay (`last = now`, documented); clocks and counters carry the remainder; a timer stamp is written on the event branch, not on every pass, and the comparison direction is tested at the first pass and after a 3 s block (B2-35). Test with blocked passes and 3,600 late ticks.
- Grep: grep -rnE "clockTick|CheckEvent|[a-z_]+ *= *millis\(\); *$" src/esp32/esp32_main.cpp src/nrf52/nrf52_main.cpp
- Flags/tools: native test_clock_tick

### X-18 GPS week rollover, leap seconds and RTC power loss (classics)
- Home: NEW SECTION "Clock, Time Zone and DST"
- Status: new
- Rows: 1 | Yield: low
- Evidence: FORMAL-01 mbedTLS #1: prebuilt mbedTLS has HAVE_TIME_DATE off so certificate dates are never checked; the node clock may be 2014 (RTC chip without power, `bRTCON` still set) or a GPS week rollover in the past; fix `fw_tls_time.h` uses a build-epoch floor and `max(node UTC, floor)`. No census instance of week arithmetic: gps_filter and `gpsStampFromSentence` (cet_restamp.h) were not read
- Draft:
  - **A clock that is wrong by a known step must not silently pass a time-dependent check:** a GPS receiver with a 10-bit week number rolls back 1024 weeks (19.7 years) at each rollover (1999, 2019, 2038) and old receivers then report a date in the past; an RTC chip that lost power returns its reset date (2014 in the MeshCom case, FORMAL-01); UTC leaps by one second occasionally and GPS time is ahead of UTC by the leap-second count. *Check:* list every place a date is derived from GPS (NMEA date, week number) and test with a week-rollover date; require a floor taken from the build date for every validity decision (`max(node UTC, floor)`, `fw_tls_time.h`), reject an RTC value below the floor, and treat a one-second step as normal for any interval logic (use `millis()` for intervals).
- Grep: grep -rnE "week|GPS_WEEK|1024|bRTCON|HAVE_TIME_DATE" src
- Flags/tools: native test with GPS dates 1999-08-21, 2019-04-06 and an RTC value of 2014

### X-19 Two clock domains and clock steps that break intervals
- Home: NEW SECTION "Clock, Time Zone and DST"
- Status: covered (only new evidence; B2-30 and B2-31 carry the pattern)
- Rows: 1 | Yield: medium
- Evidence: CLK-01 F4: T-Deck and RTC boards with a working RTC never ran free and never took `{CET}`, fixed by a source rank in time_rank.h (NTP>GPS>MANUAL>RTC>CET>NONE, holdover 1 h / 6 h)

## Part 2: Top patterns

**1. A narrow-type sum or difference wraps on one platform and works on the other.** `uint8_t blelen + 2` wrapped to 0/1 at 253+ characters on ESP32 while nRF52 promoted to `int`, so the frame was dropped silently on one board only (JSN-01/UP-01); `len + 4` in one byte then `blelen - 4` copied about SIZE_MAX from one 255-byte RF frame (BUG-08/N-04). The live tree is clean after the fixes (2 of 355 `len|size - N` sites store into `uint8_t`, census), but the risk sits in files without a native test. *Check:* prove the widest right-hand side fits the destination, form sums in `size_t`, clamp, narrow once; test 0, 1, MAX-1, MAX, MAX+1 on both platforms. → §4.4 (X-01, X-02)

**2. A reversed or additive `millis()` deadline latches after 49.7 days, and one sweep never finds every copy.** `(start + timeout) < millis()` at about 33 sites froze nodes (audit#68); N-08 rewrote about 25 comparisons and a reversed spelling escaped; C12-a escaped again; the census still finds `lastsavePOSPersistence + 30000 > millis()` at t-deck/lv_obj_functions.cpp:4464 (1 hit, 214 `millis() - x` sites, 67 signed deadline shapes). There is no shared elapsed helper, and `>` versus `>=` differs between sites. *Check:* run both greps, require `(uint32_t)(now - t) >= N` or `(int32_t)(now - dl) >= 0`, add one shared helper and a scanner that must return zero, and test at 0xFFFFFFF0. → §17.5 (X-09, X-10, X-11)

**3. A host test cannot see a 32-bit wrap.** `unsigned long` is 8 bytes on the test host and 4 on both targets, so a rollover test passed on the host and failed on the node (C02); UBSan covers 32 of 157 native envs and no board env, and `-Wconversion`/`-Wsign-conversion` are not enabled (0 hits). *Check:* tests and shims use `uint32_t`, every timer and counter suite has a case at `UINT32_MAX - 100`, suites that do integer or time arithmetic sit in a sanitised env, and a one-off `-Wconversion` build is triaged. → Appendix B.9 (X-08)

**4. A narrow scaled time field wraps earlier than the system and wipes state.** `(uint16_t)(millis()/60000)` jumps 6046 to 0 at the millis wrap because 2^32 ms is not a multiple of 65536 min; the next sweep aged every neighbour row (BUG-uptime-min, 39 sites fixed, now 46 references to `uptimeMin16()`). *Check:* for each stored time field give width, unit, wrap period and comparison, route it through one helper, test both wraps. → §17.5 (X-13, X-05)

**5. Wall-clock time is used before it is valid, with several different thresholds.** `node_date_year` is compared with 2023, 2024 and 2025 at 18 sites; without NTP/GPS every mheard entry looked expired (NC-01/02, nine sites, three rounds); `mktime` of year 0 overflows on 32-bit `time_t` (ADVISOR-R1). *Check:* one `clockValid()` with a build-epoch floor, checked before every epoch computation, ageing on `millis()` stamps only, tests with no clock, with 2024 and with a forward step. → Clock, Time Zone and DST (X-16, X-18)

**6. Negative float offset converted to an unsigned type is undefined behaviour, and a fix at five sites left the sixth.** `(unsigned long)(node_utcoff * 3600.0)` at loop_functions.cpp:1013 and the T-Deck copy (census-S3, ADVISOR-L2), next to `tm_isdst` never set before `mktime` (0 hits) and `gmtime`/`localtime` static buffers. *Check:* one `offsetSeconds()` helper, no raw float-to-unsigned cast, `struct tm = {}`, `_r` variants, tests with -5.5, -3.5, 0.75. → Clock, Time Zone and DST (X-06, X-14)

**7. Unsigned countdowns and remaining-room arithmetic go negative and show or copy 4 billion.** `due - now` displayed 4,294,967 s at six sites (POSINFO-NEXT-01); `return -1` from an `unsigned long` function was accepted by `> 0` (A-1..A-4); the running-offset `snprintf(buf+p, sizeof(buf)-p)` is guarded only by the loop condition (2 census sites). *Check:* every unsigned `a - b` has a dominating `a >= b`, negative sentinels use signed types, countdowns clamp at zero. → §19.2 (X-02)

## Part 3: Proposed new sections

### NEW SECTION "Integer Overflow, Wrap and Promotion"
- Scope: arithmetic that exceeds its type (narrow sums, unit conversions, counters, shifts, lossy casts) and the build and test setup that can or cannot detect it.
- P-ids: X-03, X-04, X-05, X-07, X-08 (X-01, X-02, X-06 stay in their existing homes and are cross-referenced).
- Intro: Every integer in the firmware has a width and a range, and the audit asks what happens at both ends. Look at the type that stores the result, the platform that runs it (4-byte `unsigned long` on the targets, 8-byte on the host) and the warning or sanitizer that would have caught it.

### NEW SECTION "Clock, Time Zone and DST"
- Scope: wall-clock time, offsets, calendar conversion, validity and clock sources.
- P-ids: X-14, X-16, X-18, X-19 (X-15 lives in §17.5).
- Intro: Wall-clock time is not monotonic, may be unset, and exists in several domains. The audit checks one validity predicate, one offset helper, UTC in storage, and that no interval or age depends on it.

### NEW SECTION "Timers, Holds and Rate Limits"
- Scope: periodic actions, stamps, drift, inverted or reset-every-pass timers.
- P-ids: X-17.
- Intro: A timer is correct only if it is stamped on the event it measures, compared in the right direction and re-armed without drift. Test the first pass after boot, a late pass and the wrap.

## Part 4: Unassigned

- FLASH_VERSION wipe (from: census-intoverflow-time): a release date used as a settings layout version is a versioning defect, not arithmetic; belongs under settings schema versioning (§20.1), not placed here.
- Spot-check: census-S3 and census-S2 mark their consequences "(inferred)"; X-06 and X-14 keep that wording. The claim that ESP32 `millis()` does not wrap (census-B1b) is unverified per the census gaps; X-10 repeats it as unverified.
- Spot-check: census-A3b (`posinfoDue`) setter range was not checked.

## Part 5: Coverage ledger

rows in topic file: 48; assigned: 47; unassigned: 1; patterns: 19 (new 5, extends 13, covered 1)
