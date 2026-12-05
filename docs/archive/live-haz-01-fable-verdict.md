# LIVE-HAZ-01 — Fable Verdict

> **Status: resolved 2026-12-05 in wave W7.** Findings 1-4 fixed with fail-before tests; the accepted low items
> below are either hardened in W7 or recorded in BACKLOG `LIVE-FU-02` / `LIVE-FU-03`.

Review of the campaign diff `2bac29d4~1..b1f85a82` (W1-W5), 2026-12-05. Six finders (correctness, concurrency, security,
test-suite audit, reuse/altitude, platform), about 40 candidates; four adversarial verifiers (Opus). Survivors below;
fixes in wave W7 of [campaign-live-haz-01-20261205.md](../campaign-live-haz-01-20261205.md).

## Finding 1: UTC offset clamped in one place, raw in two others (campaign regression)

- **File:** `src/loop_functions.cpp` `getUnixClock()` vs `src/mh_phone.cpp:72`, `src/command_functions.cpp:8221`
- **Severity:** medium (reachable only with an offset outside -12..+14 h)
- **Failure scenario:** `--utcoff 20` (no range check, `command_functions.cpp:1358`) or a station file timezone
  `+99:00` (`tinyxml_functions.cpp:308`) is stored; `getUnixClock()` clamps to +14 h, the MHeard epoch adds back
  20 h: MHeard times off by 6 h.
- **Fix:** both inputs accept only -12..+14 (the `config_json.h` range).

## Finding 2: `--settime` and phone time write the RTC without a gate (old)

- **File:** `src/command_functions.cpp:1480-1496`, `src/phone_commands.cpp:457-473`
- **Severity:** medium (local console or authenticated phone only, not LoRa)
- **Failure scenario:** on an RTC board, a phone time of 0 or a wrong field writes year 1970 (the RTC library wraps it to 2178) or month 13 into the chip; the node keeps a bad clock across reboots. The D2 gate covered only boards
  without an RTC.
- **Fix:** build-year floor, year <= 2099 and field ranges before `setRTCNow`; field ranges on the non-RTC branch too.

## Finding 3: ESP32 web send erases a pending phone text (old, backlog lead)

- **File:** `src/web_functions/web_functions.cpp:4554-4558`, order `applinkLoop` (`esp32_main.cpp:5801`) before
  `loopWebserver` (`:5876`)
- **Severity:** low
- **Failure scenario:** an AppLink text and a web GUI send in the same loop pass: the web send clears
  `hasMsgFromPhone`, the AppLink text is never sent, no log line. nRF52 and BLE are not affected.
- **Fix:** save and restore the flag around the web send.

## Finding 4: six source pins pass with their fix reverted

- **File:** `test/test_live_haz_{cmd,auth,clocka,clockb,aprs,serial}`, `tools/tests/test_applink_glue_pins.py`
- **Severity:** low (tests only)
- **Failure scenario:** for example a discarded `cmdArgInt(...)` for `--blink` passes because the 700-character window
  reaches the checked `sscanf` of `--disptest`; swapping the negation between two clock gates keeps every count pin
  green; the ESP32 A1 hold condition `else if (!hasMsgFromPhone)` reverted to `else` passes.
- **Fix:** windows bounded by the next handler, polarity per site, explicit hold-condition pin.

## Accepted, low (recorded, small hardening in W7)

- Held AppLink remainder dropped on close without a log line (log line added).
- Read hint not cleared by `bf_reset`/`bf_attach`/`bf_detach` (cleared; stale use needs about 32768 detach cycles).
- While one AppLink slot holds data, BLE and the other ESP32 slots are not read (needs an authenticated client that
  keeps sending; net better than the old overwrite). Not changed.
- Non-numeric APRS lat/lon decodes as 0.0; overlong `/A=` is cut at 7 characters (old, characterised by tests).
- NITs for the upstream port: one-argument macro for the 34 `mcClockYearValid(x, mcBuildYear(__DATE__))` sites, shared
  lat/lon parse helper, `BYTE_FIFO_INIT_EMPTY` instead of 14 spelled-out zeros.

## Refuted claims (do not re-investigate)

- LoRa `{CET}` sets the clock without the gate — refuted: year, field range, source rank and forward-only checks; RTC
  nodes hold it.
- Softser reject advancing its state machine is new — refuted: old behaviour, the data request does not use the clock.
- Held bytes leak to the next session on a slot — refuted: every close clears them (`applink_esp32.cpp:93`,
  `applink_nrf52.cpp:258`).
- nRF52 hold block lacks the ESP32 guard — refuted: every engine close runs alFinish, alIoClose, alCloseSocket.
- `alHttpRx` ignoring `alWsRx`'s result is reachable — refuted: a hold needs a logged-in session.
- `mcBuildYear(__DATE__)` costs time in hot loops — refuted: constexpr, folded at -Os on every board env.
- `cmdArgInt` truncation — refuted on the boards (32-bit `long`); host only.
- extudp `INSTRUMENT_ENABLED` is a drive-by edit — refuted: it is the LIVE-17 fix.
- Two `[SETST]` fail-line formats break a parser — refuted: no tool parses both.
- `softserRxPush` overflow — refuted: the gap is in the last 5 bytes, parsed fields sit at the start.
